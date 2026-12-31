#include "skygfx.h"
#include "chars.h"
#include "../render/zstate.h"
#include "chars_shared.h"
#include "chars_contract.h"
#include "chars_ambient.h"
#include "chars_texture.h"
#include "diagnostics.h"	// g_diagLevel for the bounded [PedCutLight] edge receipt

// ============================================================
// W4 ped-pipe contract
// ============================================================
// Backport of the expIV ped span contract (peds/skin.cpp):
//   pedOpaqueContract  -> chars_opaqueCapture/Enforce/Restore below
//   pedAlphaTestEnable -> S5 test-off lane inside chars_opaqueEnforce
//   pedCullMode        -> explicit 3-layer cull set in the entry contract
//   pedTexResync       -> chars_PedStage0Resync (park/set bind repair)
//
// Wiring: this module takes ownership of the ped span by chaining the
// already-installed AtomicDefaultRenderCallBack hook (0x7491C0). The
// span body is a verbatim port of main.cpp's myDefaultCallback ped
// branch (entry/exit contract, ambient override, dual pass) so the
// existing fixes stay in force; the four config levers are layered on
// exactly where the expIV lineage puts them. Non-ped atomics are
// delegated untouched to the callback that was live before this module.
// ============================================================

// buildingPipe.cpp - layer-3 alpha/blend repair (main.cpp:939 idiom).
extern void pipeForceAlphaBlock(void);
// pipelinecommon.cpp - rw alpha-func -> D3DCMP (main.cpp:169 idiom).
extern RwUInt32 pipeAlphaFuncToD3D(RwUInt32 rwFunc);

// --- opaque-state triplet (SkinOpaqueState idiom, expIV peds_pipe.h) ---
struct CharsOpaqueState
{
	// L1 rw render-state cache
	RwUInt32 rwVtxAlpha, rwZWrite, rwZTest, rwAlphaFunc, rwAlphaRef;
	// L2 RW D3D9 driver cache
	DWORD drvBlend, drvZWrite, drvZEnable, drvZFunc, drvAlphaTest, drvAlphaFunc, drvAlphaRef;
	// L3 raw device
	DWORD devBlend, devZWrite, devZEnable, devZFunc, devAlphaTest, devAlphaFunc, devAlphaRef;
};

// Pre-seeded with the canonical scene block (never zero, same rule as
// main_ped.cpp's savedAlpha): if pipeExitAlphaMode is ever reached without a
// completed pipeEnterAlphaMode capture, colorWrite=0 would blank every RGB
// channel and blendOp=0 is not a valid D3DBLENDOP.
static const PipeAlphaState kCharsAlphaSeed = {
	FALSE, rwBLENDSRCALPHA, rwBLENDINVSRCALPHA,
	rwALPHATESTFUNCTIONGREATEREQUAL, 0,
	FALSE, D3DCOLORWRITEENABLE_ALL,
	D3DBLENDOP_ADD, TRUE
};
static CharsOpaqueState s_opCap;
static PipeAlphaState   s_savedAlpha = kCharsAlphaSeed;
static RwUInt32         s_savedCull = (RwUInt32)rwCULLMODECULLBACK;
static RwBool           s_zwriteRw = TRUE;
static DWORD            s_zwriteDrv = TRUE;
static DWORD            s_zwriteDev = TRUE;
static bool             s_contractOn = true;
static bool             s_alphaTestOn = true;
static bool             s_zwriteWasDesync = false;
static bool             s_depthWasDesync = false;
static int              s_contractDepth = 0;
// Entry-capture balance bits (all reset at the outermost entry, set once the
// matching capture/enter actually completed). The exit only replays a block
// whose entry leg ran, so an SEH fault part-way through the entry contract
// can never push an uninitialised or stale snapshot back to the device (and a
// partial pipeEnterAlphaMode still gets the pre-seeded canonical seed above).
static bool             s_opCapValid = false;
static bool             s_alphaTouched = false;
static bool             s_cullTouched = false;

// --- ped span (clump-scoped contract) --------------------------------------
// Entry/exit is owned by the outermost span for one clump, not by each atomic:
// a ped is ~10-15 atomics and the contract is 19 GetRenderState + ~20 sets per
// call. The span opens on the first ped-pipe atomic of a clump and closes when
// that clump's RpClumpRender returns (or at the frame boundary / on a fault).
// The per-atomic body keeps only its own alpha-test save/restore around the
// dual pass.

// Z-state contract (chars_PedEntryContract/Exit): ONE capture for the whole
// span, taken before the first depth force and handed back at the exit. The
// zstate module owns the device triple (ZENABLE / ZFUNC / ZWRITEENABLE), so
// this file issues no raw write of those ids in the span. s_pedZCapValid is
// the balance bit: set by the outermost entry, cleared only by the restore, so
// the hand-back runs exactly once no matter which path (normal close, early
// return, SEH abort) reaches the exit.
static ZState s_pedZCap;
static bool   s_pedZCapValid = false;


// Leg writers for the dual pass (main.cpp setAlphaTestTwoLayer /
// setZWriteTwoLayer lineage). The alpha pair keeps its two-layer shape; the
// ZWRITE leg is owned by zstate (device authority, see below).
void chars_setAlphaTestTwoLayer(RwUInt32 rwFunc, int ref)
{
	if(chars_lf())
		return;	// P5: legacyFaithful skips the dual-pass alpha leg
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)(uintptr_t)rwFunc);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)(uintptr_t)ref);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(rwFunc));
	RwD3D9SetRenderState(D3DRS_ALPHAREF, (RwUInt32)ref);
	if(d3d9device){
		pipeL3Set(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(rwFunc));
		pipeL3Set(D3DRS_ALPHAREF, (DWORD)ref);
	}
}

// Dual-pass ZWRITE leg. The device is the authority: zstate owns the write
// (pipeL3Set, write-on-diff, its own receipt) and the rw / RW-driver caches are
// deliberately left untouched - the span capture at chars_PedEntryContract is
// the single hand-back, so a leg that faults mid-pass is still balanced by
// chars_PedExitContract via the span's __finally.
void chars_setZWriteTwoLayer(RwBool on)
{
	if(chars_lf())
		return;	// P5/P4: legacyFaithful skips the dual-pass z leg
	ZState_ForceZWrite(on ? TRUE : FALSE, "ped_dual_zwrite");
}


// ---------------------------------------------------------------------------
// PedOpaqueState idiom: capture / diverged / enforce / restore.
// Transcribed from expIV skin.cpp skinOpaque* (main.cpp:1083-1249).
// ---------------------------------------------------------------------------
static void chars_opaqueCapture(CharsOpaqueState *s)
{
	if(chars_lf())
		return;	// P3: no opaque capture under legacyFaithful
	if(!s)
		return;
	// Pre-seed canonical values: a failed Get leaves the out-param
	// untouched, and a restore must never push garbage to the device.
	s->rwVtxAlpha = FALSE;
	s->rwZWrite = TRUE;
	s->rwZTest = TRUE;
	s->rwAlphaFunc = rwALPHATESTFUNCTIONGREATEREQUAL;
	s->rwAlphaRef = 1;
	s->drvBlend = s->devBlend = FALSE;
	s->drvZWrite = s->devZWrite = TRUE;
	s->drvZEnable = s->devZEnable = TRUE;
	s->drvZFunc = s->devZFunc = D3DCMP_LESSEQUAL;
	s->drvAlphaTest = s->devAlphaTest = TRUE;
	s->drvAlphaFunc = s->devAlphaFunc = D3DCMP_GREATEREQUAL;
	s->drvAlphaRef = s->devAlphaRef = 1;

	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)&s->rwVtxAlpha);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, (void*)&s->rwZWrite);
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, (void*)&s->rwZTest);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, (void*)&s->rwAlphaFunc);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)&s->rwAlphaRef);

	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &s->drvBlend);
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &s->drvZWrite);
	RwD3D9GetRenderState(D3DRS_ZENABLE, &s->drvZEnable);
	RwD3D9GetRenderState(D3DRS_ZFUNC, &s->drvZFunc);
	RwD3D9GetRenderState(D3DRS_ALPHATESTENABLE, &s->drvAlphaTest);
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &s->drvAlphaFunc);
	RwD3D9GetRenderState(D3DRS_ALPHAREF, &s->drvAlphaRef);

	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &s->devBlend);
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &s->devZWrite);
		d3d9device->GetRenderState(D3DRS_ZENABLE, &s->devZEnable);
		d3d9device->GetRenderState(D3DRS_ZFUNC, &s->devZFunc);
		d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &s->devAlphaTest);
		d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &s->devAlphaFunc);
		d3d9device->GetRenderState(D3DRS_ALPHAREF, &s->devAlphaRef);
	}

	// Range-sanitize whatever the Gets actually returned.
	if(s->rwVtxAlpha > 1) s->rwVtxAlpha = FALSE;
	if(s->rwZWrite > 1) s->rwZWrite = TRUE;
	if(s->rwZTest > 1) s->rwZTest = TRUE;
	if(s->rwAlphaFunc > rwALPHATESTFUNCTIONALWAYS) s->rwAlphaFunc = rwALPHATESTFUNCTIONGREATEREQUAL;
	if(s->rwAlphaRef > 255) s->rwAlphaRef = 1;
	if(s->drvZEnable > D3DZB_USEW) s->drvZEnable = TRUE;
	if(s->devZEnable > D3DZB_USEW) s->devZEnable = TRUE;
	if(s->drvZFunc < D3DCMP_NEVER || s->drvZFunc > D3DCMP_ALWAYS) s->drvZFunc = D3DCMP_LESSEQUAL;
	if(s->devZFunc < D3DCMP_NEVER || s->devZFunc > D3DCMP_ALWAYS) s->devZFunc = D3DCMP_LESSEQUAL;
	if(s->drvAlphaFunc < D3DCMP_NEVER || s->drvAlphaFunc > D3DCMP_ALWAYS) s->drvAlphaFunc = D3DCMP_GREATEREQUAL;
	if(s->devAlphaFunc < D3DCMP_NEVER || s->devAlphaFunc > D3DCMP_ALWAYS) s->devAlphaFunc = D3DCMP_GREATEREQUAL;
	if(s->drvAlphaRef > 255) s->drvAlphaRef = 1;
	if(s->devAlphaRef > 255) s->devAlphaRef = 1;
}

static bool chars_opaqueDiverged(const CharsOpaqueState *s)
{
	if(chars_lf())
		return false;	// P3
	if(!s)
		return false;
	return s->rwVtxAlpha != FALSE ||
	       s->drvBlend != FALSE || s->devBlend != FALSE ||
	       !s->rwZWrite || !s->drvZWrite || !s->devZWrite ||
	       !s->rwZTest || !s->drvZEnable || !s->devZEnable ||
	       s->drvZFunc != D3DCMP_LESSEQUAL || s->devZFunc != D3DCMP_LESSEQUAL ||
	       !s->drvAlphaTest || !s->devAlphaTest ||
	       s->rwAlphaFunc != rwALPHATESTFUNCTIONGREATEREQUAL ||
	       s->drvAlphaFunc != D3DCMP_GREATEREQUAL ||
	       s->devAlphaFunc != D3DCMP_GREATEREQUAL ||
	       s->rwAlphaRef != 1 || s->drvAlphaRef != 1 || s->devAlphaRef != 1;
}

// pedAlphaTestEnable lever: 1 = canonical cutout test (GE@1, blend OFF,
// vertex alpha OFF); 0 = S5 test-off lane (alpha test OFF, blend by the
// texel's own alpha so chroma-green transparent texels are not painted
// solid). ZWRITE/ZTEST/ZFUNC are forced in both lanes through zstate.
static void chars_opaqueEnforce(int alphaTestEnable)
{
	if(chars_lf())
		return;	// P3: no opaque enforce under legacyFaithful
	// Net-cost rule: the canonical lane already holds the signature.
	if(alphaTestEnable && !chars_opaqueDiverged(&s_opCap))
		return;

	int vtx = alphaTestEnable ? FALSE : TRUE;
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(uintptr_t)vtx);
	if(!alphaTestEnable){
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	}
	// Depth family through the single owner: zstate writes the device (its
	// own receipt) and no raw L1/L2/L3 write remains here. The matching
	// hand-back is the span restore in chars_PedExitContract.
	ZState_ForceZWrite(TRUE, "ped_opaque_enforce");
	ZState_ForceDepthTest("ped_opaque_enforce");
	if(alphaTestEnable){
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONGREATEREQUAL);
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)1);
	}

	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, vtx ? TRUE : FALSE);
	if(!alphaTestEnable){
		RwD3D9SetRenderState(D3DRS_SRCBLEND, rwBLENDSRCALPHA);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, rwBLENDINVSRCALPHA);
	}
	if(alphaTestEnable){
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
		RwD3D9SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
		RwD3D9SetRenderState(D3DRS_ALPHAREF, 1);
	}else
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);

	if(d3d9device){
		pipeL3Set(D3DRS_ALPHABLENDENABLE, vtx ? TRUE : FALSE);
		if(!alphaTestEnable){
			pipeL3Set(D3DRS_SRCBLEND, rwBLENDSRCALPHA);
			pipeL3Set(D3DRS_DESTBLEND, rwBLENDINVSRCALPHA);
		}
		if(alphaTestEnable){
			pipeL3Set(D3DRS_ALPHATESTENABLE, TRUE);
			pipeL3Set(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
			pipeL3Set(D3DRS_ALPHAREF, 1);
		}else
			pipeL3Set(D3DRS_ALPHATESTENABLE, FALSE);
	}
}

static void chars_opaqueRestore(const CharsOpaqueState *s)
{
	// No legacyFaithful gate here: this replay is only reached from the exit
	// of a span whose entry ran outside legacyFaithful (the depth check in
	// chars_PedExitContract returns at 0 when legacyFaithful was on at
	// entry). A live mid-span toggle must still hand the captured state back
	// instead of leaking it for the rest of the session.
	if(!s)
		return;
	// The depth family (ZWRITE, ZENABLE, ZFUNC and their rw twin
	// rwRENDERSTATEZTESTENABLE) is deliberately absent: it is handed back by
	// the span's single ZState restore (chars_PedExitContract), which owns the
	// device triple. Nothing in the span writes the rw/L2 z caches any more,
	// so their captured values are already in place and a local replay would
	// be a no-op at best.
	// ALPHATESTENABLE is deliberately absent too: this snapshot is taken
	// BEFORE pipeEnterAlphaMode (chars_PedEntryContract), so a raw leftover
	// FALSE captured there would be re-installed verbatim over the
	// canonical TRUE that pipeExitAlphaMode (the owner of this state, run
	// first in the exit) has just set. The alpha-test FUNCTION restored
	// below is the authority; D3D ignores the enable under D3DCMP_ALWAYS,
	// so TRUE is always visually safe.
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(uintptr_t)s->rwVtxAlpha);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)(uintptr_t)s->rwAlphaFunc);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)(uintptr_t)s->rwAlphaRef);

	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, s->drvBlend ? TRUE : FALSE);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, s->drvAlphaFunc);
	RwD3D9SetRenderState(D3DRS_ALPHAREF, s->drvAlphaRef);

	if(d3d9device){
		pipeL3Set(D3DRS_ALPHABLENDENABLE, s->devBlend ? TRUE : FALSE);
		pipeL3Set(D3DRS_ALPHAFUNC, s->devAlphaFunc);
		pipeL3Set(D3DRS_ALPHAREF, s->devAlphaRef);
	}
}

// Depth-only probe for a span running with the opaque contract OFF:
// chars_opaqueCapture (which normally supplies these fields) is skipped, but
// the depth guard below still needs to know whether the three layers already
// disagree so the exit can decide between handing the entry value back and
// sticky-repairing to TRUE. Range-sanitized like the capture: a failed Get
// must not read as a desync, and garbage ZFUNC must never be pushed back.
static bool chars_depthProbeDesync(void)
{
	RwUInt32 rwZTest = TRUE;
	DWORD drvZEnable = TRUE, drvZFunc = D3DCMP_LESSEQUAL;
	DWORD devZEnable = TRUE, devZFunc = D3DCMP_LESSEQUAL;
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, (void*)&rwZTest);
	RwD3D9GetRenderState(D3DRS_ZENABLE, &drvZEnable);
	RwD3D9GetRenderState(D3DRS_ZFUNC, &drvZFunc);
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZENABLE, &devZEnable);
		d3d9device->GetRenderState(D3DRS_ZFUNC, &devZFunc);
	}
	if(rwZTest > 1) rwZTest = TRUE;
	if(drvZEnable > D3DZB_USEW) drvZEnable = TRUE;
	if(devZEnable > D3DZB_USEW) devZEnable = TRUE;
	if(drvZFunc < D3DCMP_NEVER || drvZFunc > D3DCMP_ALWAYS) drvZFunc = D3DCMP_LESSEQUAL;
	if(devZFunc < D3DCMP_NEVER || devZFunc > D3DCMP_ALWAYS) devZFunc = D3DCMP_LESSEQUAL;
	return !rwZTest || !drvZEnable || !devZEnable ||
	       drvZFunc != D3DCMP_LESSEQUAL || devZFunc != D3DCMP_LESSEQUAL;
}

// ---------------------------------------------------------------------------
// Entry contract (expIV SkinEntryContract): cull lever -> alpha guard ->
// ZWRITE 3-layer guard -> depth trio -> alpha block -> captured pair ->
// opaque contract. Span-scoped state is static (depth-counted).
//
// Gating: pedOpaqueContract=0 skips the opaque capture and the opaque enforce
// (and the exit's opaque restore). The depth trio and the alpha block stay:
// they are canonical repairs of leaked state that the span's own draws (and
// the dual-pass ZWRITE gate further down) depend on, and each is paired with
// its exit hand-back. pedAlphaTestEnable only selects the enforce lane.
// ---------------------------------------------------------------------------
void chars_PedEntryContract(void)
{
	if(chars_lf())
		return;	// P2/P3/P4/P7: legacyFaithful runs vanilla ped draws untouched
	if(s_contractDepth++ > 0)
		return;	// nested ped span: the outermost owns the contract

	// Reset the entry-capture balance bits + snapshot seeds for THIS span
	// FIRST, before any faultable call below (ZState_Save, the opaque
	// capture, pipeEnterAlphaMode/pipeEnterCullMode). The exit replays only
	// blocks whose entry leg ran this span; a fault in the entry window used
	// to leave the previous span's bits live, and the exit then replayed the
	// previous span's alpha/cull/opaque snapshot into the device. The
	// desync bits default to false (unknown = no force ran yet this span, so
	// the exit hands the raw capture back - balanced by definition).
	s_opCapValid      = false;
	s_alphaTouched    = false;
	s_cullTouched     = false;
	// The Z balance bit belongs to the same rule as the three above: only a
	// capture THIS span completed may be handed back. Without the reset a
	// stale `true` from a faulted previous exit survives into the window
	// before ZState_Save and would push the pre-seeded canonical triple (or
	// the previous span's snapshot) back over a caller baseline this span
	// never captured.
	s_pedZCapValid    = false;
	s_savedAlpha      = kCharsAlphaSeed;
	s_savedCull       = (RwUInt32)rwCULLMODECULLBACK;
	s_zwriteWasDesync = false;
	s_depthWasDesync  = false;

	// Z-state contract: capture the live device triple BEFORE any force in
	// this span (the opaque capture below only reads; pipeEnterAlphaMode
	// touches alpha only). The exit replays this capture - or the canonical
	// pair when the entry was already desynced - through ZState_Restore.
	// s_pedZCapValid is the balance bit the exit checks. Pre-seed the
	// canonical D3D9 defaults first: ZState_Save is a no-op under a live
	// legacyFaithful toggle, and a stale/zero capture must never be handed
	// back if legacyFaithful turns off again before the exit.
	static const ZState kPedZSeed = {
		(DWORD)D3DZB_TRUE, (DWORD)D3DCMP_LESSEQUAL, (DWORD)TRUE
	};
	s_pedZCap = kPedZSeed;
	ZState_Save(&s_pedZCap);
	s_pedZCapValid = true;

	s_contractOn  = (!config || config->pedOpaqueContract != 0);
	s_alphaTestOn = (!config || config->pedAlphaTestEnable != 0);

	static int alphaTestLogged = -2;
	if(alphaTestLogged != (s_alphaTestOn ? 1 : 0)){
		alphaTestLogged = s_alphaTestOn ? 1 : 0;
		dbglog("[PedAlphaTest] enabled=%d", alphaTestLogged);
	}

	// The capture exists only to feed chars_opaqueRestore (contract on) and
	// the depth-desync test below; with the contract off nothing consumes it,
	// so it is skipped and the depth test uses the probe instead.
	if(s_contractOn){
		chars_opaqueCapture(&s_opCap);
		s_opCapValid = true;
	}

	// ===== pedCullMode lever + explicit CULL set (3-layer paired) =====
	// -1 = keep the span mode pipeEnterCullMode enforced (current
	// behaviour). 1/2/3 force CULLNONE/CULLBACK/CULLFRONT.
	s_cullTouched = true;
	s_savedCull = pipeEnterCullMode();
	int pedCullMode = config ? config->pedCullMode : -1;
	if(pedCullMode < -1 || pedCullMode == 0 || pedCullMode > 3)
		pedCullMode = -1;
	s_cullDraw = s_savedCull;
	if(pedCullMode != -1){
		s_cullDraw = (RwUInt32)rwCULLMODECULLNONE;
		if(pedCullMode == 2)
			s_cullDraw = (RwUInt32)rwCULLMODECULLBACK;
		else if(pedCullMode == 3)
			s_cullDraw = (RwUInt32)rwCULLMODECULLFRONT;
		pipeForceCullMode(s_cullDraw);
	}

	s_alphaTouched = true;
	s_savedAlpha = pipeEnterAlphaMode();

	// ZWRITE three-layer guard (pre-seeded TRUE).
	s_zwriteRw = TRUE;
	s_zwriteDrv = TRUE;
	s_zwriteDev = TRUE;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, (void*)&s_zwriteRw);
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &s_zwriteDrv);
	if(d3d9device)
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &s_zwriteDev);
	s_zwriteWasDesync = (!s_zwriteRw || !s_zwriteDrv || !s_zwriteDev);

	// Depth-test contract: ZTEST ON + ZFUNC LESSEQUAL + ZWRITE ON.
	// Unconditional by design (it is not part of the opaque contract): the
	// span draws peds that must be depth-tested against the world and the
	// dual-pass gate below reads ZWRITE back, so a leaked depth state would
	// corrupt every following draw. The exit hands the entry value back when
	// the layers agreed and sticky-repairs to TRUE only when they did not.
	bool depthDesync = s_contractOn
		? (!s_opCap.rwZTest || !s_opCap.drvZEnable || !s_opCap.devZEnable ||
		   s_opCap.drvZFunc != D3DCMP_LESSEQUAL || s_opCap.devZFunc != D3DCMP_LESSEQUAL)
		: chars_depthProbeDesync();
	s_depthWasDesync = (s_zwriteWasDesync || depthDesync);
	// Device authority: zstate forces the canonical depth triple. The rw and
	// RW-driver caches are not written here (zstate has no cache leg); the
	// span capture above is what the exit hands back.
	ZState_ForceZWrite(TRUE, "ped_entry");
	ZState_ForceDepthTest("ped_entry");

	// Layer-3 alpha/blend repair, then put the caller's captured pair back.
	// Unconditional by design too: pipeEnterAlphaMode above canonicalised the
	// alpha block and this is the matching layer-3 pin (invalid func, ref==0,
	// raw-only members). It repairs leaked state rather than imposing a ped
	// look, and pipeExitAlphaMode hands the block back at exit.
	pipeForceAlphaBlock();
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)(uintptr_t)s_savedAlpha.alphaFunc);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)(uintptr_t)s_savedAlpha.alphaRef);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(s_savedAlpha.alphaFunc));
	RwD3D9SetRenderState(D3DRS_ALPHAREF, s_savedAlpha.alphaRef);
	if(d3d9device){
		pipeL3Set(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(s_savedAlpha.alphaFunc));
		pipeL3Set(D3DRS_ALPHAREF, (DWORD)s_savedAlpha.alphaRef);
	}

	// Opaque contract, last writer before the draw.
	// pedOpaqueContract=0 turns it off completely: no enforce here, no restore
	// at exit (the exit falls back to the canonical alpha-test reset).
	// pedAlphaTestEnable selects the enforce lane (canonical cutout GE@1 vs
	// the S5 test-off lane) and only matters while the contract is on.
	if(s_contractOn)
		chars_opaqueEnforce(s_alphaTestOn ? 1 : 0);
}

// ---------------------------------------------------------------------------
// Exit contract (expIV SkinExitContract): alpha guard hand-back, cull
// hand-back, opaque restore (or canonical GE@1 reset), Z-family hand-back
// (sticky policy preserved per field).
//
// With pedOpaqueContract=0 there is no opaque capture to restore, so the
// canonical GE@1 reset below is the whole alpha-test hand-back (repair, not
// re-creation of a known leak); the Z hand-back still runs from the span
// capture and the flags the entry contract set.
// ---------------------------------------------------------------------------
void chars_PedExitContract(void)
{
	// Balance rule instead of a legacyFaithful early return: an entry that
	// ran (non-legacyFaithful) incremented s_contractDepth and must be
	// paired here even if legacyFaithful was toggled on mid-span (a live
	// menu toggle otherwise stranded the depth count, the Z/alpha/cull/opaque
	// overrides and the stage-0 hand-back for the rest of the session). When
	// legacyFaithful was on at entry the depth is 0 and this returns
	// immediately: no gate state was ever written.
	if(s_contractDepth <= 0)
		return;
	if(--s_contractDepth > 0)
		return;	// nested span: only the outermost restores

	// Z-family hand-back FIRST: ONE owner (the span capture at entry), so it
	// is balanced on every path - this contract runs only at depth 0 and is
	// reached from the span's normal close or its SEH abort. Running it
	// before the rest of the exit means a fault in any later hand-back
	// cannot strand a forced depth state. The sticky policy is preserved per
	// field: an entry that was already desynced is repaired to the canonical
	// pair instead of being re-installed verbatim (never faithfully restore a
	// known leak). The zstate module re-reads the live device and writes only
	// on a diff.
	if(s_pedZCapValid){
		ZState hand = s_pedZCap;
		if(s_zwriteWasDesync)
			hand.zwrite = (DWORD)TRUE;
		if(s_depthWasDesync){
			hand.zen = (DWORD)D3DZB_TRUE;
			hand.zfunc = (DWORD)D3DCMP_LESSEQUAL;
		}
		ZState_Restore(&hand,
			(s_zwriteWasDesync || s_depthWasDesync) ? "ped_exit_sticky" : "ped_exit");
		s_pedZCapValid = false;
	}

	// Each block is replayed only if its entry leg ran (balance bits above);
	// a fault before the capture leaves the device untouched instead of
	// receiving an uninitialised snapshot. s_savedAlpha/s_savedCull are
	// pre-seeded canonical so a fault INSIDE the enter call still hands back
	// a safe canonical block.
	if(s_alphaTouched)
		pipeExitAlphaMode(s_savedAlpha);

	if(s_cullTouched)
		pipeExitCullMode(s_savedCull);

	if(s_contractOn && s_opCapValid){
		chars_opaqueRestore(&s_opCap);
	}else{
		// Sticky rule: never faithfully re-create a known leak. Reset the
		// canonical pair through all three layers instead.
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONGREATEREQUAL);
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)1);
		RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(rwALPHATESTFUNCTIONGREATEREQUAL));
		RwD3D9SetRenderState(D3DRS_ALPHAREF, 1);
		if(d3d9device){
			pipeL3Set(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(rwALPHATESTFUNCTIONGREATEREQUAL));
			pipeL3Set(D3DRS_ALPHAREF, 1);
		}
	}

	// P7: stage-0 hand-back, last so it wins over everything above. Gated by
	// the same lever as the resync: pedTexResync=0 leaves stage 0 untouched.
	if(!chars_lf() && (!config || config->pedTexResync))
		chars_PedStage0HandBack();

	// Idempotence: consume the replay balance bits after handing them back,
	// so a defensive second exit (abort -> close chains, faulted depth
	// bookkeeping) can never replay the same snapshot twice.
	s_opCapValid   = false;
	s_alphaTouched = false;
	s_cullTouched  = false;
}

// ---------------------------------------------------------------------------
// Clump-scoped ped span. The entry/exit contract is paid once per clump
// instead of once per atomic; the ambient owner above is span-scoped too.
// ---------------------------------------------------------------------------

// Bounded [PedOwnerOrder] receipt: first 16 open/close transitions (order and
// balance of Contract <-> Ambient pairs per span) plus first 8 anomalies
// (replace inside an open span, orphan close, SEH abort). Quiet after that.
static int s_orderLogged = 0;
static int s_orderAnomalyLogged = 0;

// --- cutscene light no-op gate (intro-flash lane) ---------------------------
// While the game runs a cutscene (CCutsceneMgr__ms_running), the per-entity
// light churn the game writes around every draw (SetLightColoursForPedsCars
// AndObjects / DeActivateDirectional, see docs/reports/intro-flash-lighting-
// plan.md) PLUS this span's Enter/Leave save+restore of that churn is the
// "crazy flashing lights" strobe: every span close reinstates the previous
// entity's per-entity pDirect colour/flags/heading and pAmbient, i.e. a
// per-span ping-pong against the game's own per-draw writes (hundreds to
// thousands of spans per second during the intro).
//
// Cutscene -> the span takes NO light debt at open: ambOverridden stays
// false, so chars_pedSpanClose / chars_pedSpanAbort skip chars_PedAmbientLeave
// through their existing guards (the debt flag IS the balance - a span opened
// in gameplay and closed in a cutscene still owes and runs its Leave, and a
// span opened in a cutscene never owes one). Assert-only: one bounded edge
// receipt, zero light mutation, cost = this flag read. Enforcement of the
// canonical cutscene light state is the main_lights.cpp choke point (sibling
// lane); this file only stops the span from fighting it.
//
// Gameplay (flag false) is byte-identical: debt mark + Enter + paired Leave
// unchanged. legacyFaithful never reaches here (chars_pedSpanOpen returns
// above). Raw sticky-free flag, the same probe the rest of the project uses
// (no dependency on other lanes' postfx_state helper).
static bool s_cutLightPrev = false;
static int  s_cutLightLog  = 0;
static bool chars_cutsceneLightNoop(void)
{
	bool cs = (CCutsceneMgr__ms_running != 0);
	if(cs && !s_cutLightPrev && s_cutLightLog < 8 && g_diagLevel < 2){
		s_cutLightLog++;
		dbglog("[PedCutLight] path=span engage ambNoop=1 pin=0");
	}
	s_cutLightPrev = cs;
	return cs;
}

static void chars_pedSpanOpen(void *key)
{
	if(chars_lf())
		return;	// P1/P7: no span, no ambient owner under legacyFaithful
	// P5: the stage-0 pair is span-scoped. It holds no reference, so across
	// spans it may name a raster of a mesh/TXD that has since been destroyed
	// (allocator reuse can then make the change guard's pointer compare
	// succeed and skip a needed repair). A new span starts with no pair.
	s_resyncLastRaster = NULL;
	s_resyncLastTex = NULL;

	chars_PedEntryContract();

	// Ambient, once per span. The value is cached per frame and re-derived
	// when the m_CurrentColours signature changes (interior flag included),
	// not only at chars_drawSSSBlur's frame boundary. ambOverridden means
	// "this span owes a Leave", not "we wrote pAmbient": a nested Enter is a
	// no-op but still pairs with its Leave. Mark the debt BEFORE the Enter
	// call: a fault inside Enter must still be released by chars_pedSpanAbort
	// via chars_PedAmbientLeave (which itself no-ops at depth 0), otherwise
	// s_pedAmbDepth / pAmbient stay overridden for the rest of the session.
	// Cutscene (intro-flash): NO debt, NO Enter - the span becomes
	// assert-only (bounded [PedCutLight] edge receipt, zero light mutation).
	// The debt flag is the balance, so close/abort skip their Leave through
	// the existing ambOverridden guards; a span opened before the cutscene
	// flag rose still owes and releases normally.
	if(!chars_cutsceneLightNoop()){
		s_pedSpan.ambOverridden = true;
		chars_PedAmbientEnter();
	}

	s_pedSpan.key = key;
	s_pedSpan.open = true;
	if(s_orderLogged < 16){
		s_orderLogged++;
		dbglog("[PedOwnerOrder] ev=open key=%p cdepth=%d frame=%u pAmb=%.3f",
			key, s_contractDepth, s_pedAmbFrame,
			pAmbient ? pAmbient->color.red : 0.0f);
	}
}

void chars_pedSpanClose(void)
{
	// No legacyFaithful early return: spans only open outside legacyFaithful
	// (chars_pedSpanOpen gates on it), so a persistent legacyFaithful never
	// reaches here with anything to unwind - but a live mid-span toggle must
	// still close the open span, release the ambient/pDirect debt and run the
	// exit contract instead of latching s_pedSpan.open forever.
	// P5: drop the span's stage-0 pair on the way out (also on the frame-
	// boundary call from chars_drawSSSBlur with no span open, so no raw
	// texture pointer survives into the next frame). The device probe in the
	// resync stays; only the remembered pair is discarded.
	s_resyncLastRaster = NULL;
	s_resyncLastTex = NULL;
	if(!s_pedSpan.open){
		// Defensive: an ambient debt without a published span (only reachable
		// if a fault escaped the open path outside chars_pedSpanAbort). Release
		// it here rather than leaking pAmbient for the rest of the session.
		if(s_pedSpan.ambOverridden){
			if(s_orderAnomalyLogged < 8){
				s_orderAnomalyLogged++;
				dbglog("[PedOwnerOrder] ev=orphan_close key=%p ambOver=%d",
					s_pedSpan.key, 1);
			}
			chars_PedAmbientLeave();
			s_pedSpan.ambOverridden = false;
		}
		// Fault hardening: chars_pedSpanOpen runs the entry contract BEFORE it
		// marks the ambient debt, so a span can own a live s_contractDepth
		// while open is still false. chars_pedSpanAbort already balances that
		// case, but a frame-boundary close reaching this orphan branch with a
		// depth > 0 would strand the depth count and every forced Z / alpha /
		// cull / opaque state for the rest of the session. The exit is a
		// no-op at depth 0, so calling it unconditionally is free.
		chars_PedExitContract();
		return;
	}
	void *closedKey = s_pedSpan.key;
	s_pedSpan.open = false;
	// Restore the ambient before the contract exit (same order as the old
	// per-atomic body).
	if(s_pedSpan.ambOverridden)
		chars_PedAmbientLeave();
	s_pedSpan.ambOverridden = false;
	chars_PedExitContract();
	s_pedSpan.key = NULL;
	if(s_orderLogged < 16){
		s_orderLogged++;
		dbglog("[PedOwnerOrder] ev=close key=%p cdepth=%d frame=%u pAmb=%.3f",
			closedKey, s_contractDepth, s_pedAmbFrame,
			pAmbient ? pAmbient->color.red : 0.0f);
	}
}

// Fault path: the SEH fence runs this when the span body did not complete.
// Releases the ambient owner even if the fault hit before the span was
// published as open, and balances s_contractDepth if the entry contract had
// already incremented it.
void chars_pedSpanAbort(void)
{
	// No legacyFaithful early return (same balance rule as the close path):
	// an abort is only reached from a span body that ran outside
	// legacyFaithful, so there is always a debt to release even if the flag
	// flipped mid-span. With legacyFaithful on from the start no span/abort
	// pair is ever opened.
	// P5: same pair drop as the close path - a faulted span must not leave a
	// raw raster/texture pointer in the stage-0 change guard (allocator reuse
	// could make the next pointer compare succeed and skip a needed repair).
	s_resyncLastRaster = NULL;
	s_resyncLastTex = NULL;
	if(s_orderAnomalyLogged < 8 &&
	   (s_pedSpan.open || s_pedSpan.ambOverridden || s_contractDepth > 0)){
		s_orderAnomalyLogged++;
		dbglog("[PedOwnerOrder] ev=abort open=%d ambOver=%d cdepth=%d key=%p",
			s_pedSpan.open ? 1 : 0, s_pedSpan.ambOverridden ? 1 : 0,
			s_contractDepth, s_pedSpan.key);
	}
	if(s_pedSpan.ambOverridden){
		chars_PedAmbientLeave();
		s_pedSpan.ambOverridden = false;
	}
	if(s_pedSpan.open)
		chars_pedSpanClose();
	else if(s_contractDepth > 0)
		chars_PedExitContract();	// decrements; restores only at depth 0
}

void chars_pedSpanEnsure(RpAtomic *atomic)
{
	if(!atomic)
		return;	// null guard: no atomic -> no ped draw -> no span
	if(chars_lf())
		return;	// P1: no span ensure under legacyFaithful
	void *key = atomic->clump ? (void*)atomic->clump : (void*)atomic;
	if(s_pedSpan.open && s_pedSpan.key == key)
		return;
	if(s_pedSpan.open){
		if(s_orderAnomalyLogged < 8){
			s_orderAnomalyLogged++;
			dbglog("[PedOwnerOrder] ev=replace old=%p new=%p", s_pedSpan.key, key);
		}
		chars_pedSpanClose();
	}
	chars_pedSpanOpen(key);
}
