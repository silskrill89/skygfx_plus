// main_scene.cpp - role "scene", split out of main.cpp.
// Function bodies unchanged; only file placement and, where a symbol
// crosses a TU, its linkage changed. Shared declarations:
// main_internal.h.
#include "main_internal.h"
#include "../race/race_modes.h"
#include "../race/race_markers.h"
#include "../race/race_route.h"
#include "../race/race_hud.h"

WRAPPER void _rwD3D9RenderStateFlushCache(void) { EAXJMP(0x7FC200); }

// SAMP fucks with the render states directly instead of using RW. Synching the fog states
// before and after rendering and using SAMP graphics restore seems to make things work.
void
fixSAMP(void)
{
	static D3DCAPS9 *Caps=(D3DCAPS9*)0xC9BF00;
	static int *FogConvTable=(int*)0x8848FC;
	if(fixingSAMP){
		if(!d3d9device){
			if(dbglog_first("samphinull"))
				dbglog("[SAMP] fixSAMP skipped: no D3D9 device");
			return;
		}
		// Pre-seed both Gets: a failed RwRenderStateGet leaves the out-param
		// untouched (uninitialised stack / out-of-range FogConvTable index).
		int fog = TRUE, fogtype = rwFOGTYPELINEAR;
		RwRenderStateGet(rwRENDERSTATEFOGENABLE, &fog);
		RwRenderStateGet(rwRENDERSTATEFOGTYPE, &fogtype);
		// 0x8848FC maps the four RW fog types (0..3) to D3DFOG_*; anything
		// else is rw-NA/garbage and must not index past the table.
		if(fogtype < (int)rwFOGTYPENAFOGTYPE || fogtype > (int)rwFOGTYPEEXPONENTIAL2)
			fogtype = (int)rwFOGTYPELINEAR;
		fog = fog ? TRUE : FALSE;
		_rwD3D9RenderStateFlushCache();
		RwD3D9SetRenderState(D3DRS_FOGENABLE, fog);
		d3d9device->SetRenderState(D3DRS_FOGENABLE, fog);
		int table, vertex;
		if((Caps->RasterCaps & D3DPRASTERCAPS_FOGTABLE) && (Caps->RasterCaps & D3DPRASTERCAPS_WFOG)){
			table = FogConvTable[fogtype];
			vertex = D3DFOG_NONE;
		}else{
			table = D3DFOG_NONE;
			vertex = FogConvTable[fogtype];
		}
		RwD3D9SetRenderState(D3DRS_FOGTABLEMODE, table);
		RwD3D9SetRenderState(D3DRS_FOGVERTEXMODE, vertex);
		d3d9device->SetRenderState(D3DRS_FOGTABLEMODE, table);
		d3d9device->SetRenderState(D3DRS_FOGVERTEXMODE, vertex);
	}
}

void
D3D9Render(RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData)
{
	if(!resEntryHeader || !instanceData){
		if(dbglog_first("d3d9render_null"))
			dbglog("[RENDER] D3D9Render: null resEntryHeader/instanceData - draw skipped");
		return;
	}
	fixSAMP();
	if(resEntryHeader->indexBuffer)
		RwD3D9DrawIndexedPrimitive(resEntryHeader->primType, instanceData->baseIndex, 0, instanceData->numVertices, instanceData->startIndex, instanceData->numPrimitives);
	else
		RwD3D9DrawPrimitive(resEntryHeader->primType, instanceData->baseIndex, instanceData->numPrimitives);
}

void
setAlphaTestTwoLayer(RwUInt32 rwFunc, int ref)
{
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwFunc);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)ref);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(rwFunc));
	RwD3D9SetRenderState(D3DRS_ALPHAREF, (RwUInt32)ref);
	if(d3d9device){
		d3d9device->SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(rwFunc));
		d3d9device->SetRenderState(D3DRS_ALPHAREF, (DWORD)ref);
	}
}

void
setZWriteTwoLayer(RwBool on)
{
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)on);
	RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, on ? TRUE : FALSE);
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, on ? TRUE : FALSE);
}

void
D3D9RenderDual(int dual, RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData, TexInfo *texInfo)
{
	RwBool hasAlpha = FALSE;
	int alphafunc = rwALPHATESTFUNCTIONGREATEREQUAL;
	int alpharef = 1;
	int zwrite = TRUE;
	// this also takes texture alpha into account
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &hasAlpha);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &zwrite);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &alphafunc);
	// Read the ref up-front: the !zwrite branch below also restores it, and a
	// failed Get must never leave an uninitialised value on the device.
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &alpharef);
	// Sanitize the saved state before any restore write: a failed Get (out-
	// param untouched) or a stale rw-NA(0) cache slot must not push garbage
	// ALPHAFUNC/ALPHAREF to the raw device — that parks the device on a
	// geometry-rejecting alpha test (all alpha-tested outdoor geometry
	// vanishes). Same convention as CSkidmarks__Render below.
	if(alphafunc < rwALPHATESTFUNCTIONNEVER || alphafunc > rwALPHATESTFUNCTIONALWAYS)
		alphafunc = rwALPHATESTFUNCTIONGREATEREQUAL;
	if(alpharef < 0) alpharef = 0;
	if(alpharef > 255) alpharef = 255;
	if (texInfo && !texInfo->dualPass) {
		dual = false;
	}
	if (dual && hasAlpha && zwrite) {
		int zwriteThreshold = config ? config->zwriteThreshold : 128;
		if (texInfo && texInfo->zwriteThreshold > 0) {
			zwriteThreshold = texInfo->zwriteThreshold;
		}
		// Clamp to 254: at 255 leg 1 (GREATEREQUAL@255) rejects nothing but
		// leg 2 (LESS@255) also rejects fully-opaque texels (alpha==255 fails
		// LESS) — a latent blank-everything mode. Cheap insurance; INI
		// default is 128.
		if(zwriteThreshold > 254) zwriteThreshold = 254;
		setAlphaTestTwoLayer(rwALPHATESTFUNCTIONGREATEREQUAL, zwriteThreshold);
		setZWriteTwoLayer(TRUE);
		D3D9Render(resEntryHeader, instanceData);
		setAlphaTestTwoLayer(rwALPHATESTFUNCTIONLESS, zwriteThreshold);
		setZWriteTwoLayer(FALSE);
		D3D9Render(resEntryHeader, instanceData);
		setZWriteTwoLayer(zwrite);
		setAlphaTestTwoLayer((RwUInt32)alphafunc, alpharef);
	}else if(!zwrite){
		setAlphaTestTwoLayer(rwALPHATESTFUNCTIONALWAYS, alpharef);
		D3D9Render(resEntryHeader, instanceData);
		setAlphaTestTwoLayer((RwUInt32)alphafunc, alpharef);
	}else
		D3D9Render(resEntryHeader, instanceData);
}

// Add a dual pass to the PC pipeline, the lazy way
void
D3D9RenderBlack_DUAL(RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData)
{
	if(!resEntryHeader || !instanceData){
		if(dbglog_first("dual_null"))
			dbglog("[RENDER] D3D9RenderBlack_DUAL: null resEntryHeader/instanceData - draw skipped");
		return;
	}
	RwD3D9SetPixelShader(NULL);
	RwD3D9SetVertexShader(instanceData->vertexShader);
	D3D9RenderDual(config ? config->dualPassVehicle : 0, resEntryHeader, instanceData);
}

// Stage-0 combine normalise after a default-pipeline mesh draw
// (PedStage0Combine parity). The untextured branch builds its own draw on
// SELECTARG2(DIFFUSE), but that combine ignores any texture bound later:
// fixed-function consumers drawn next (ped skin pipeline, props) have no
// combine repair and rasterise flat diffuse (gray/white mannequin while
// world/cars use shaders). Restore the canonical textured-diffuse chain with
// the write-on-diff park->target L2 + raw L3 pin idiom. legacyFaithful keeps
// the vanilla path untouched.
static void
sceneStage0RestoreCanonical(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	if(config && config->legacyFaithful)
		return;
	static const D3DTEXTURESTAGESTATETYPE type[6] = {
		D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2,
		D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2
	};
	static const DWORD want[6] = {
		(DWORD)D3DTOP_MODULATE, (DWORD)D3DTA_TEXTURE, (DWORD)D3DTA_DIFFUSE,
		(DWORD)D3DTOP_MODULATE, (DWORD)D3DTA_TEXTURE, (DWORD)D3DTA_DIFFUSE
	};
	DWORD got[6];
	bool ok[6];
	bool anyDiff = false;
	for(int i = 0; i < 6; i++){
		got[i] = 0xFFFFFFFFu;	// failed-read sentinel: never canonical
		ok[i] = SUCCEEDED(dev->GetTextureStageState(0, type[i], &got[i]));
		if(!ok[i] || got[i] != want[i])
			anyDiff = true;
	}
	if(!anyDiff)
		return;
	for(int i = 0; i < 6; i++){
		if(ok[i] && got[i] == want[i])
			continue;
		DWORD park;
		if(type[i] == D3DTSS_COLOROP || type[i] == D3DTSS_ALPHAOP)
			park = (want[i] == (DWORD)D3DTOP_DISABLE)
			     ? (DWORD)D3DTOP_MODULATE : (DWORD)D3DTOP_DISABLE;
		else
			park = ((want[i] & (DWORD)D3DTA_SELECTMASK) == (DWORD)D3DTA_TEXTURE)
			     ? (DWORD)D3DTA_DIFFUSE : (DWORD)D3DTA_TEXTURE;
		RwD3D9SetTextureStageState(0, (RwUInt32)type[i], park);
		RwD3D9SetTextureStageState(0, (RwUInt32)type[i], want[i]);
		dev->SetTextureStageState(0, type[i], want[i]);
	}
}

void
D3D9RenderDefault_DUAL(RxD3D9ResEntryHeader *resEntryHeader, RxD3D9InstanceData *instanceData, RwUInt8 flags, RwTexture *texture)
{
	if(!resEntryHeader || !instanceData){
		if(dbglog_first("dual_null"))
			dbglog("[RENDER] D3D9RenderDefault_DUAL: null resEntryHeader/instanceData - draw skipped");
		return;
	}
	if(flags & (rxGEOMETRY_TEXTURED2 | rxGEOMETRY_TEXTURED)){
		RwD3D9SetTexture(texture, 0);
		RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
		RwD3D9SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
		RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
		RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
		RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
		RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
	}else{
		RwD3D9SetTexture(NULL, 0);
		RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
		RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
		RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
		RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
	}
	RwD3D9SetPixelShader(NULL);
	RwD3D9SetVertexShader(instanceData->vertexShader);
	D3D9RenderDual(config ? config->dualPassVehicle : 0, resEntryHeader, instanceData);
	// Never leave the untextured SELECTARG2 combine behind for later
	// fixed-function draws (see sceneStage0RestoreCanonical).
	sceneStage0RestoreCanonical();
}

static bool
alphaBlockDriverCanonical(void)
{
	// ---- (1) rw cache must already hold the repaired tuple ----
	// Same pre-seed / repair rules as pipeForceAlphaBlock: a failed Get
	// leaves the out-param untouched, and the pin writes a repaired value
	// back rw-side, so a raw (unrepaired) tuple is NOT a skip candidate.
	int fnRaw  = rwALPHATESTFUNCTIONGREATEREQUAL;
	int refRaw = 1;
	int srcRaw = rwBLENDSRCALPHA;
	int dstRaw = rwBLENDINVSRCALPHA;
	int vtxRaw = 0;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &fnRaw);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &refRaw);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &srcRaw);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &dstRaw);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &vtxRaw);

	int fn  = (fnRaw < rwALPHATESTFUNCTIONNEVER || fnRaw > rwALPHATESTFUNCTIONALWAYS)
	          ? rwALPHATESTFUNCTIONGREATEREQUAL : fnRaw;
	int ref = refRaw < 0 ? 0 : (refRaw > 255 ? 255 : refRaw);
	if(ref == 0 && fn != rwALPHATESTFUNCTIONNEVER)
		ref = 1;
	int src = (srcRaw <= rwBLENDNABLEND || srcRaw > rwBLENDSRCALPHASAT)
	          ? rwBLENDSRCALPHA : srcRaw;
	int dst = (dstRaw <= rwBLENDNABLEND || dstRaw > rwBLENDSRCALPHASAT)
	          ? rwBLENDINVSRCALPHA : dstRaw;
	int vtx = vtxRaw ? 1 : 0;
	if(fn != fnRaw || ref != refRaw || src != srcRaw || dst != dstRaw || vtx != vtxRaw)
		return false;

	// ---- (2) raw-only block must be canonical on the driver cache ----
	if(!pipeAlphaRawBlockClean())
		return false;

	// ---- (2) five rw-twin slots must be canonical on the driver cache ----
	// This is the half pipeAlphaRawBlockClean cannot see. Pre-seed each
	// out-param with a sentinel no wanted value can equal: RwD3D9GetRenderState
	// is void and leaves the out-param untouched on failure, so pre-seeding
	// the wanted value would fabricate a match. A sentinel leaves a failed Get
	// unequal to every wanted value, so the check returns false and the pin
	// repairs rather than skipping.
	RwUInt32 v;
	v = 0xFFFFFFFFu;
	RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &v);
	if(v != pipeAlphaFuncToD3D((RwUInt32)fn)) return false;
	v = 0xFFFFFFFFu;
	RwD3D9GetRenderState(D3DRS_ALPHAREF, &v);
	if(v != (RwUInt32)ref) return false;
	v = 0xFFFFFFFFu;
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &v);
	if(v != (RwUInt32)src) return false;
	v = 0xFFFFFFFFu;
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &v);
	if(v != (RwUInt32)dst) return false;
	v = 0xFFFFFFFFu;
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &v);
	if(v != (vtx ? (RwUInt32)TRUE : (RwUInt32)FALSE)) return false;
	return true;
}

// Epoch at which the alpha block was last verified canonical (our own pin or
// a passing pre-check). A raw device write bumps the epoch, so a changed
// epoch invalidates the "device still mirrors L2" assumption the skip needs.
static unsigned s_alphaBlockVerifiedEpoch = 0;
static bool s_alphaBlockVerified = false;

static void
pinAlphaBlock(void)
{
	if(!d3d9device){
		// No device: the pin repairs L1/L2 only and never reaches L3, so
		// there is no "device mirrors the driver cache" fact to remember.
		if(dbglog_first("alpha_pin_nodev"))
			dbglog("[FxAlpha] pinAlphaBlock without D3D9 device - rw/driver pin only");
		pipeForceAlphaBlock();
		return;
	}
	unsigned epoch = pipeRawEpoch();
	if(s_alphaBlockVerified && s_alphaBlockVerifiedEpoch == epoch &&
	   alphaBlockDriverCanonical())
		return;	// every write the pin would issue is already a no-op
	pipeForceAlphaBlock();
	s_alphaBlockVerifiedEpoch = pipeRawEpoch();
	s_alphaBlockVerified = true;
}

// Debug raster-signature probe helper (defined with the effects-section
// hooks below; forward-declared for the earlier pre-world call sites here).
static void probePreWorldPass(const char *tag, int *seq);
void CSkidmarks__Render(void)
{
	// Alpha-forced draw (see docs/obsidian/Hook Architecture.md
	// "0x53E175: CSkidmarks__Render (alpha test fix)").
	//
	// The original version of this hook pushed rwALPHATESTFUNCTIONALWAYS
	// through the rw cache ONLY and restored it the same way — a one-layer
	// write, exactly what the three-layer state rule forbids:
	//   - a state the driver cache already holds is a no-op, so a DEVICE
	//     that drifted (postfx Save/RestoreRawGeomStates raw-restores
	//     ALPHABLENDENABLE/SRCBLEND/DESTBLEND/BLENDOP, DepthHook raw
	//     ZENABLE) never sees either the force or the restore;
	//   - the states this draw actually DEPENDS on — D3DRS_ALPHATESTENABLE
	//     and D3DRS_ALPHAREF — have no rw render state at all, so an
	//     rw-only force could never touch them: the draw ran with whatever
	//     the previous pass left (test OFF → every transparent texel of the
	//     mark's cutout texture accepted; blending OFF → RGB=0 lands
	//     unmodulated = solid black pool).
	// Force and restore now go through rw cache + driver cache + raw device
	// via pipeForceAlphaBlock, so what the next consumer reads (rw cache) and
	// what the device is actually using agree on both sides of the call.
	int alphafunc = rwALPHATESTFUNCTIONGREATEREQUAL;
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &alphafunc);
	// rw NA(0)/garbage must not reach the device (same rule as
	// pipelinecommon pipeAlphaFuncToD3D).
	if(alphafunc < rwALPHATESTFUNCTIONNEVER || alphafunc > rwALPHATESTFUNCTIONALWAYS)
		alphafunc = rwALPHATESTFUNCTIONGREATEREQUAL;

	// INI skidmarkAlphaFix: force AND restore are gated by the SAME
	// expression (the orig draw always runs) so they can never get out of
	// pair - same convention as renderMoonMaskBody's moonMaskAlpha.
	if(config && config->skidmarkAlphaFix){
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
		pinAlphaBlock();
	}

	if(CSkidmarks__Render_orig){
		// SEH fence: if the original faults, the forced alpha block must still
		// be restored (the next consumer would otherwise inherit ALWAYS).
		static DWORD s_skidFaultCode;
		__try {
			CSkidmarks__Render_orig();
		} __except((s_skidFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)) {
			if(dbglog_throttle("skid_fault"))
				dbglog("CSkidmarks__Render: FAULT code=0x%08X inside original - alpha states restored", s_skidFaultCode);
		}
	}
	probePreWorldPass("skidmarks", NULL);

	if(config && config->skidmarkAlphaFix){
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)alphafunc);
		pinAlphaBlock();
	}
}

uint32_t RenderScene_A;
void
RenderScene_A_missing(void)
{
	if(dbglog_first("renderscene_orig_null"))
		dbglog("[RENDER] RenderScene: RenderScene_A target is NULL - draw skipped");
}
WRAPPER void RenderScene(void)
{
	_asm {
		mov eax, dword ptr [RenderScene_A]
		test eax, eax
		jz missing
		jmp eax
	missing:
		call RenderScene_A_missing
		ret
	}
}
static RwRaster *camRasterAdopted = NULL;
static unsigned camRasterAdoptGen = 0;

// Interior sun bracket latch: set by CTimeCycleUpdate_InteriorSunHook() and
// cleared when the bracket closes at RenderScene entry, so the enter/leave
// halves stay paired even if the mode changes mid-frame.
static bool s_interiorSunBracketed = false;

// Original CTimeCycle::Update target, captured by InterceptCall.
static void (*s_origCTimeCycleUpdate)(void) = NULL;

// [CutsceneLight] (intro-flash lane 3, main_lights.cpp): per-tick canonical
// cutscene light derive + frame-start pin. Cross-TU contract documented in
// main_lights.cpp; declared here (no shared header in this lane's scope).
extern void CutsceneLight_FrameBegin(void);
extern void CutsceneLight_Enforce(const char *writer);

// Runs immediately after CTimeCycle::Update() returns (0x53C0DA in
// CGame::Process): Update has just rewritten the current m_VectorToSun entry
// and its six basis fields, so this overrides them (FrameEnter saves + writes
// all 16 entries) instead of being rewritten by it. The matching FrameLeave()
// runs at RenderScene entry, after every consumer of the basis: the stencil
// latch 0x53C163, CStencilShadows::Process 0x711D90, the ped/cutscene decals
// (0x5B1F81/0x5E6900) and CRealTimeShadowManager::Update 0x53EA0D.
static void
CTimeCycleUpdate_InteriorSunHook(void)
{
	// A latch still set here means the previous bracket never reached its
	// RenderScene_before leave (skipped scene). Close it BEFORE Update rewrites
	// the tables: restoring the old snapshot after Update would clobber the
	// fresh timecyc values, and only clearing the latch (e.g. on a shadow-mode
	// flip to Off) would strand the override in game memory.
	if(s_interiorSunBracketed){
		if(dbglog_first("intsun_latch"))
			dbglog("[IntSun] closing pending bracket before CTimeCycle::Update (previous leave skipped)");
		InteriorShadows_FrameLeave();
		s_interiorSunBracketed = false;
	}
	if(s_origCTimeCycleUpdate)
		s_origCTimeCycleUpdate();
	else if(dbglog_first("intsun_orig_null"))
		dbglog("[IntSun] original CTimeCycle::Update pointer missing - original call skipped");
	// Gated by the shadow mode: Off forbids the override (shadows.h).
	if(Shadows_InteriorSunActive() != 0){
		s_interiorSunBracketed = true;
		InteriorShadows_FrameEnter();
	}
	// [CutsceneLight] derive the canonical cutscene light state once per
	// CTimeCycle::Update tick, AFTER the interior-sun bracket decided (or
	// skipped) its m_VectorToSun override: the derive consumes that output
	// for the per-frame heading and never writes the ring itself.
	CutsceneLight_FrameBegin();
}

// Byte-verified install on the CTimeCycle::Update call inside CGame::Process.
// Idempotent; deferred to the first RenderScene_before so every hook in
// installDeferredHooks() has already claimed its site. The first frame after
// load runs without the enter hook, from the second frame on the bracket is
// active.
static void
InteriorSun_InstallFrameHooks(void)
{
	static bool s_installed = false;
	if(s_installed)
		return;
	s_installed = true;

	// gta_sa.exe 1.0 US: 0x53C0DA: E8 81 56 02 00  call 0x561760 CTimeCycle::Update
	const DWORD site = 0x53C0DA;
	const DWORD expectTarget = 0x561760;	// CTimeCycle::Update
	if(!HookIsExecutable(site) || !HookSpanCommitted(site, 5)){
		dbglog("[IntSun] hook site 0x%08X not committed executable memory - intercept SKIPPED", (unsigned)site);
		return;
	}
	const BYTE op = *(const BYTE *)site;
	DWORD target = 0;
	if(op == 0xE8)
		target = *(const DWORD *)(site + 1) + site + 5;
	if(op != 0xE8 || target != expectTarget){
		dbglog("[IntSun] hook site 0x%08X op=%02X orig=%08X MISMATCH (expect op=E8 orig=%08X CTimeCycle::Update) - intercept SKIPPED",
		       (unsigned)site, (unsigned)op, (unsigned)target, (unsigned)expectTarget);
		return;
	}
	InterceptCall(&s_origCTimeCycleUpdate, CTimeCycleUpdate_InteriorSunHook, site);
	dbglog("[IntSun] hook installed at 0x%08X (CTimeCycle::Update call, orig=%08X verified); bracket leaves at RenderScene entry",
	       (unsigned)site, (unsigned)target);
}

// R10 race wiring: read the player world position through the in-tree
// FindPlayerPed wrapper (gta.cpp EAXJMP 0x56E210; same source as sunShadow /
// PC_GrassRenderer) under an SEH + finite guard. Returns 1 on success,
// 0 when there is no ped / a fault / non-finite data (caller passes NULL to
// RaceModes_Tick, which advances no timers and logs one bounded skip).
static int
sceneRaceReadPlayerPos(float* outX, float* outY, float* outZ)
{
	CPlaceable *ped = NULL;
	float x = 0.0f, y = 0.0f, z = 0.0f;
	if(!outX || !outY || !outZ) return 0;
	__try {
		ped = FindPlayerPed(-1);
		if(ped){
			if(ped->m_pCoords){
				x = ped->m_pCoords->matrix.pos.x;
				y = ped->m_pCoords->matrix.pos.y;
				z = ped->m_pCoords->matrix.pos.z;
			}else{
				x = ped->placement.pos.x;
				y = ped->placement.pos.y;
				z = ped->placement.pos.z;
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ped = NULL;
		x = y = z = 0.0f;
	}
	if(!ped) return 0;
	if(!(x == x) || !(x > -1e30f) || !(x < 1e30f)) return 0;
	if(!(y == y) || !(y > -1e30f) || !(y < 1e30f)) return 0;
	if(!(z == z) || !(z > -1e30f) || !(z < 1e30f)) return 0;
	*outX = x;
	*outY = y;
	*outZ = z;
	return 1;
}

bool
RenderScene_before(void*)
{
	crashHangHeartbeat();	// hang watchdog: per-frame heartbeat (crashhandler.h)
	// [CutsceneLight] frame-start pin (intro-flash lane 3): the game's
	// SetLightsWithTimeOfDayColour rewrote pDirect colour/flags/heading and
	// pAmbient once this frame before render; pin the canonical state before
	// the first draw so even no-setup draws (RenderOneRoad, direct atomic
	// effects) observe it. Compare-before-write: steady state = zero writes.
	CutsceneLight_Enforce("frame");
	// Interior/garage shadows: install the enter hook once, then the leave at
	// the bottom of this function closes the bracket from the previous
	// CTimeCycle::Update. Self-healing if either half is doubled or lost.
	InteriorSun_InstallFrameHooks();
	static int callCount = 0;
	if(callCount++ < 5)
		dbglog("RenderScene_before: frame %d", callCount);

	// Weather pass on the engine's own timecycle result (m_CurrentColours is
	// the single source of truth: CTimeCycle::CalcColoursForPoint already ran
	// this frame from the game dir's timecyc.dat, vanilla smog blend
	// included). Restores ONLY the Dir column the game drops + runs the
	// gated A1 overcast sky lift; never overwrites the colour set. The
	// exp-19 weathers2.dat blend was removed (atmosphere-unification.md).
	Weather_Update();

	// Apply sun config multipliers (corona, core, streaks) to m_CurrentColours.
	// Must run AFTER CTimeCycle::Update() (already done at this point in the frame)
	// but BEFORE any rendering reads the values.
	Weather_ApplySunConfig();

	// Deferred normal-map plugin attach: polls until the RW engine is up,
	// then attaches once. No-op after success (guarded by normalmapInitialized).
	// Kept in RenderScene_before (not RenderScene_hook) so it also runs under
	// Underground_Core, which replaces RenderScene_hook with its own events.
	normalmap_tryAttach();

	// Per-material stage-0 invariant for skinned peds: the skin pipeline
	// rebinds stage 0 per material inside RxPipelineExecute, so a stale/white
	// bind can survive our entry-state pin. Chains the skin node's mesh
	// render callback; idempotent, retries until skinPipe exists.
	SkinNode_InstallHook();

	// Deferred SMAA raster init: force-create D3D9 surfaces for CAMERATEXTURE
	// rasters. Must run OUTSIDE the main camera's BeginUpdate because RW 3.6's
	// D3D9 driver crashes when creating render-target textures mid-frame.
	// NOTE (2026-09-14 crash fix #3): trace proves ForwardPlus_CullAndUpload
	// completes fully (all 5 steps incl. tile upload) and the crash at
	// 0x7FBD4A (+0x60) happens downstream. Prime suspect is the scratch-camera
	// SMAA raster init leaving D3D render-target state behind. Disabled until
	// save/restore of device state is added. SMAA degrades to skip path.
	// NOTE (2026-09-14): re-enabled — SMAATryInitRasters now detaches the
	// scratch raster and restores the backbuffer render target (crash fix #3).
	SMAATryInitRasters();

	// NOTE (2026-09-14 crash fix): EndUpdate on a camera that hasn't begun
	// corrupts RW state -> READ crash at 0x7F98DF accessing 0x60 on the
	// next BeginUpdate. Under MoonLoader this hook now actually runs for the
	// first time (previously dead), exposing the latent bug. The far/fog
	// refresh dance is skipped until a safe begin-state query exists.
	// RwCameraEndUpdate(Scene.camera);
	// RwCameraBeginUpdate(Scene.camera);

	// Forward+ tiled light culling (before scene render)
	ForwardPlus_CullAndUpload();

	// One-shot: confirm FP cull completed on frame 1 (crash diagnostics)
	static bool s_fpCullLogOnce = false;
	if(!s_fpCullLogOnce) {
		s_fpCullLogOnce = true;
		dbglog("RenderScene_before: frame1 FP cull complete");
	}

	// Blank-world root-cause probe (m0170/m0171): a mid-frame
	// RwCameraSetRaster(Scene.camera, ...) swap makes the SCENE render into a
	// non-screen raster — the screen never receives the world (gray/white
	// void, only effects-phase sprites on top). Observed live: geometry-phase
	// reads alternated 2048x1024 / 1920x1080 twice per frame (IBL texture
	// 512x256 == 2048x1024/4, classify RT recreated at 2048x1024) while the
	// real screen is 1920x1080. Log the raster POINTER + size at scene entry
	// (throttled, mismatch only): correlating the pointer against the known
	// rasters in the same log (camRas=0488EFC0 pRasFB=04890A38 envFB=048911C8
	// ...) names the pass that owns the swap.
	if(dbglog_throttle("camras")){
		RwRaster *rs = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
		int scrW = RsGlobal ? RsGlobal->MaximumWidth : 0;
		int scrH = RsGlobal ? RsGlobal->MaximumHeight : 0;
		if(rs && scrW > 0 && (rs->width != scrW || rs->height != scrH))
			dbglog("[RENDER] scene-entry camRas=%p %dx%d != screen %dx%d — camera-raster swap active",
				(void*)rs, rs->width, rs->height, scrW, scrH);
	}

	// camRasterRepair: the probe above only REPORTS a non-screen camera
	// raster; this repairs it. Adoption cache: a screen-sized raster the
	// camera is seen on is the intended target, so a later mismatch is
	// swapped back onto it (RwCameraSetRaster is the same inline
	// camera->frameBuffer write the offending pass used). The cache is
	// dropped when the INTZ generation moves (device Reset, see the statics
	// above) so a recreated raster is re-adopted instead of reused.
	if(config && config->camRasterRepair){
		unsigned gen = DepthHook_IntzGeneration();
		if(gen != camRasterAdoptGen){
			camRasterAdopted = NULL;
			camRasterAdoptGen = gen;
		}
		RwRaster *rs = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
		int scrW = RsGlobal ? RsGlobal->MaximumWidth : 0;
		int scrH = RsGlobal ? RsGlobal->MaximumHeight : 0;
		if(rs && scrW > 0 && scrH > 0){
			if(rs->width == scrW && rs->height == scrH){
				camRasterAdopted = rs;	// screen-sized: (re)adopt
			}else if(camRasterAdopted && camRasterAdopted != rs){
				RwCameraSetRaster(Scene.camera, camRasterAdopted);
				if(dbglog_throttle("camras_fix"))
					dbglog("[RENDER] camRasterRepair: camRas=%p %dx%d -> adopted %p %dx%d",
						(void*)rs, rs->width, rs->height,
						(void*)camRasterAdopted, camRasterAdopted->width, camRasterAdopted->height);
			}
		}
	}

	// update wind
	float freq = 0.01f;
	float modifierX = freq + (freq * CWeather__WindDir.x);
	float modifierY = freq + (freq * CWeather__WindDir.y);
	windPos.x += modifierX * CTimer__ms_fTimeStep;
	windPos.y += modifierY * CTimer__ms_fTimeStep;

	// Frame boundary (RenderScene entry): canonical three-layer world baseline
	// right before the scene render, after FP cull / SMAA init / camRasterRepair
	// have had their way with device state, so the world span starts clean.
	if(config && config->stateBaselineEnable)
		pipeApplyWorldBaseline("[Frame]");

	probePreWorldPass("rs_before", NULL);

	// Close the interior-sun bracket as the last thing before RenderScene()
	// runs. Every consumer of m_VectorToSun / the six basis arrays has already
	// run by now; restoring here keeps the override out of the scene render.
	if(s_interiorSunBracketed){
		InteriorShadows_FrameLeave();
		s_interiorSunBracketed = false;
	}

	// R10 race modes: per-frame dispatch tick + R07/R08/R09 Prepare snapshots.
	// dt from CTimer::ms_fTimeStep (ms -> s, 0 while paused); player position
	// from FindPlayerPed under SEH + finite guards. RaceModes_Tick is a cheap
	// no-op when no race is active and enforces the config gate internally.
	{
		float raceDt = CTimer__ms_fTimeStep * 0.001f;
		RaceVec3 racePos;
		int haveRacePos;
		racePos.x = 0.0f;
		racePos.y = 0.0f;
		racePos.z = 0.0f;
		haveRacePos = sceneRaceReadPlayerPos(&racePos.x, &racePos.y, &racePos.z);
		RaceModes_Tick(raceDt, haveRacePos ? &racePos : NULL);
		if(config && config->raceEnable != 0 && config->legacyFaithful == 0 &&
		   RaceModes_IsActive()){
			static double s_raceAnimSec = 0.0;
			if(raceDt > 0.0f && raceDt <= 1.0f){
				s_raceAnimSec += (double)raceDt;
				if(s_raceAnimSec >= 3600.0) s_raceAnimSec -= 3600.0;
			}
			float raceTime = (float)s_raceAnimSec;
			RaceMarkers_Prepare(raceTime);
			RaceRoute_Prepare(raceTime);
			RaceHud_Prepare(raceTime);
		}
	}

	return true;
}

static void
effectsForceAlphaBlock(const char *tag)
{
	// ---- INI bisect lever (effectsAlphaBlock, default 1 = ON) ----
	// 0 = run NONE of this function at any of its call sites (RenderEffects
	// enter + exit, CPostEffects::Render exit, both CCoronas reflection
	// hooks, CClouds::Render): no canonical alpha sweep and no stale-Im2D
	// override sweep. Default 1 is the compiled always-on behaviour.
	if(config && !config->effectsAlphaBlock)
		return;
	// ---- producer gate (coronaShield window) ----
	// While a glow producer owns the sprite batch, do NOT force the canonical
	// world alpha block: the producer's own per-draw shield
	// (coronaDrawRawShield in coronaShield.cpp) has already placed the
	// authored additive block (blend ON, ONE/ONE, ALPHAREF 0) on all three
	// layers immediately before its rasterisation. Forcing the canonical
	// block in between un-modulates the sprite's RGB=0 surround -> the
	// opaque tan/brown quad, the dark cone and the giant glow blob. The
	// window closes at the first post-body sprite flush
	// (spriteWindowCloseResync), so every non-producer caller still gets the
	// canonical force. g_inCoronasRender is folded into the predicate but is
	// kept explicit: it is the documented minimum contract.
	if(spriteProducerWindowActive() || g_inCoronasRender){
		// P5 (fx_alpha_gate): is the canonical sweep deferred for this caller?
		if(dbglog_throttle("fx_alpha_gate"))
			dbglog("[FxAlphaGate] DEFER tag=%s corona=%d clouds=%d pl=%d flush=%d",
				tag, g_inCoronasRender?1:0, g_inCloudsRender?1:0,
				g_inPointLightsRender?1:0, SpriteFlushShield_IsOpen()?1:0);
		return;
	}

	// ---- throttled three-layer evidence, sampled BEFORE the repair ----
	// (1) rw cache, (2) RW driver cache, (3) raw device. Reads only happen
	// while the throttle window is open, so this is ~free per frame.
	if(dbglog_throttle("fx_alpha")){
		RwUInt32 rSrc = rwBLENDSRCALPHA, rDst = rwBLENDINVSRCALPHA, rVtx = FALSE;
		RwUInt32 rFn = rwALPHATESTFUNCTIONGREATEREQUAL, rRef = 1;
		RwRenderStateGet(rwRENDERSTATESRCBLEND, (void*)&rSrc);
		RwRenderStateGet(rwRENDERSTATEDESTBLEND, (void*)&rDst);
		RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)&rVtx);
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, (void*)&rFn);
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)&rRef);

		RwUInt32 pSrc = 0, pDst = 0, pVtx = 0, pFn = 0, pRef = 0;
		RwD3D9GetRenderState(D3DRS_SRCBLEND, &pSrc);
		RwD3D9GetRenderState(D3DRS_DESTBLEND, &pDst);
		RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &pVtx);
		RwD3D9GetRenderState(D3DRS_ALPHAFUNC, &pFn);
		RwD3D9GetRenderState(D3DRS_ALPHAREF, &pRef);

		DWORD dSrc = 0, dDst = 0, dVtx = 0, dFn = 0, dRef = 0, dOp = 0;
		if(d3d9device){
			d3d9device->GetRenderState(D3DRS_SRCBLEND, &dSrc);
			d3d9device->GetRenderState(D3DRS_DESTBLEND, &dDst);
			d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &dVtx);
			d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &dFn);
			d3d9device->GetRenderState(D3DRS_ALPHAREF, &dRef);
			d3d9device->GetRenderState(D3DRS_BLENDOP, &dOp);
		}
		// drift = any layer pair disagreeing, or a non-ADD blend op (a leaked
		// SUBTRACT/REVSUBTRACT turns an additive glow into a black quad too)
		bool drift = (rSrc != pSrc) || (rDst != pDst) || (rVtx != pVtx) ||
		             (rFn != pFn) || (rRef != pRef) ||
		             (dSrc != pSrc) || (dDst != pDst) || (dVtx != pVtx) ||
		             (dFn != pFn) || (dRef != pRef) ||
		             (dOp != (DWORD)D3DBLENDOP_ADD);
		if(drift)
			dbglog("[FxAlpha] %s: layer drift BEFORE repair — "
			       "rw(src=%u dst=%u vtx=%u fn=%u ref=%u) "
			       "d3d(src=%u dst=%u vtx=%u fn=%u ref=%u) "
			       "dev(src=%u dst=%u vtx=%u fn=%u ref=%u op=%u)",
			       tag,
			       (unsigned)rSrc, (unsigned)rDst, (unsigned)rVtx, (unsigned)rFn, (unsigned)rRef,
			       (unsigned)pSrc, (unsigned)pDst, (unsigned)pVtx, (unsigned)pFn, (unsigned)pRef,
			       (unsigned)dSrc, (unsigned)dDst, (unsigned)dVtx, (unsigned)dFn, (unsigned)dRef,
			       (unsigned)dOp);

		// Camera-raster probe (blank-world hunt, m0171): effects-phase sites
		// run at the FIRST scene draw (CClouds) and around the frame's
		// postfx — a mismatch here names WHEN the non-screen raster swap is
		// live; the POINTER correlates against known rasters in this log
		// (camRas=0488EFC0 pRasFB=04890A38 envFB=048911C8 ...). Mismatch only.
		RwRaster *fxRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
		if(fxRas && RsGlobal && fxRas->width > 0 &&
		   (fxRas->width != RsGlobal->MaximumWidth || fxRas->height != RsGlobal->MaximumHeight))
			dbglog("[FxAlpha] %s camRas=%p %dx%d != screen %dx%d — non-screen raster live",
			       tag, (void*)fxRas, fxRas->width, fxRas->height,
			       (int)RsGlobal->MaximumWidth, (int)RsGlobal->MaximumHeight);
	}

	// ---- stale Im2D override sweep (see block comment above) ----
	if(overrideIm2dPixelShader || overrideColorMod >= 0 || overrideAlphaMod >= 0){
		dbglog("[FxAlpha] %s: clearing stale Im2D override ps=%p colMod=%d alphaMod=%d",
		       tag, overrideIm2dPixelShader, overrideColorMod, overrideAlphaMod);
		overrideIm2dPixelShader = nil;
		overrideColorMod = -1;
		overrideAlphaMod = -1;
	}

	// ---- the repair itself: layers (1)->(2)->(3) to one canonical block ----
	// (test ON, BLENDOP ADD, colour-write ALL, separate-alpha OFF, ref bumped;
	//  SRCBLEND/DESTBLEND/ALPHABLENDENABLE derived from the rw cache, so the
	//  game's own RwRenderStateSet calls after this always transition.)
	// PA6 #10: pinAlphaBlock skips the pin when the driver cache already
	// holds that block and no raw device write moved since the last pin.
	pinAlphaBlock();
}
void
RenderEffects_hook(void)
{
	effectsForceAlphaBlock("RenderEffects.enter");
	if(RenderEffects_orig)
		RenderEffects_orig();
	else if(dbglog_first("rendereffects_orig_null"))
		dbglog("[FxAlpha] RenderEffects_hook: original pointer is NULL - original call skipped");
	// R10 race overlay render (R07 markers, R08 route line, R09 HUD) inside the
	// begun main-scene camera context: RenderEffects runs inside RenderScene
	// after the scene render and before the HUD/radar sprites. Gated on config +
	// an active race + not on the front-end/pause menu map; the frame-exit
	// state sweep below still runs afterwards.
	if(config && config->raceEnable != 0 && config->legacyFaithful == 0 &&
	   RaceModes_IsActive() && !CMenuManager__m_bMenuActive){
		RaceMarkers_RenderScene();
		RaceRoute_RenderScene();
		RaceHud_RenderScene();
	}
	// Re-align after postfx (CPostEffects::Render is the last state writer
	// of the frame): HUD/radar/dialog sprites draw after this and would
	// otherwise inherit whatever layer split postfx left behind.
	//
	// Frame boundary: expire any producer window that never reached its
	// sprite flush BEFORE the sweep - a latched window makes
	// effectsForceAlphaBlock return early and would suppress this sweep
	// indefinitely. CoronaWindow_Close is cheap and idempotent when no
	// window is open (depth net + flag clears only).
	CoronaWindow_Close();
	effectsForceAlphaBlock("RenderEffects.exit");
	// Frame boundary (RenderEffects exit): canonical baseline is the boundary's
	// last word, so HUD/radar sprites and the next frame start from world state.
	if(config && config->stateBaselineEnable)
		pipeApplyWorldBaseline("[Frame]");
}
void
CPostEffects__Render_hook(void)
{
	if(CPostEffects__Render_orig)
		CPostEffects__Render_orig();
	effectsForceAlphaBlock("PostFx.exit");
	// Frame boundary (CPostEffects::Render exit): postfx is the frame's last
	// state writer, so re-pin the canonical baseline on all three layers here.
	if(config && config->stateBaselineEnable)
		pipeApplyWorldBaseline("[Frame]");
}
static void
probePreWorldPass(const char *tag, int *seq)
{
	if(!config || !config->postfxDumpDebug)
		return;
	if(seq){
		char buf[32];
		snprintf(buf, sizeof(buf), "%s_%d", tag, (*seq)++ & 1);
		PostFX_ProbeCameraRaster(buf);
	}else{
		PostFX_ProbeCameraRaster(tag);
	}
}
void
CCoronas__RenderReflections_hook(void)
{
	if(gRenderingSpheremap)
		return;
	effectsForceAlphaBlock("Coronas.Reflections");
	if(CCoronas__RenderReflections_orig)
		CCoronas__RenderReflections_orig();
	static int s_probeSeq = 0;
	probePreWorldPass("coronas_refl", &s_probeSeq);
}
void
CCoronas__RenderSunReflection_hook(void)
{
	if(gRenderingSpheremap)
		return;
	effectsForceAlphaBlock("Coronas.SunReflection");
	if(CCoronas__RenderSunReflection_orig)
		CCoronas__RenderSunReflection_orig();
	probePreWorldPass("coronas_sun", NULL);
}

// ============================================================
// DEBUG-ONLY: hardware write-watchpoint on &Scene.camera->frameBuffer
// ============================================================
// RwCameraSetRaster is an RW 3.6 SDK INLINE MACRO (external/d3d9/rwcore.h:
// 4525 -> camera->frameBuffer = raster) so the mystery mid-frame swap to a
// 2048x1024 raster (see "camras" log above) cannot be hooked as a call.
// Instead: claim DR0 as a 4-byte WRITE watchpoint on the frameBuffer field
// itself, armed from the first outdoor scene entry (CClouds__Render_hygiene
// below), and let a dedicated VEH report the writer's EIP + owning module +
// static offset, then clear DR7.L0 so the re-executed store completes and
// each offender logs once (next outdoor frame re-arms).
//
// Gate: config->postfxDumpDebug — the existing debug switch that already
// gates the camera-raster dump diagnostics. Release users never install the
// VEH and never touch the DR registers.
//
// Exception safety: every Scene deref and DR-register access is
// __try/__except wrapped; any failure (AddVectoredExceptionHandler,
// OpenThread denied, Get/SetThreadContext rejected, DR0 owned by a
// debugger, too many fires) latches the probe off and logs one receipt.
// All locals are POD — no destructible objects in any __try scope, so
// C2712/C2713 cannot fire (same frame-SEH style as InitialiseGame_hook
// :2067 and the cleanup guards at :4097+).
// ============================================================

// DR7 bits for a DR0 dword-write watchpoint, locally enabled:
//   L0        = bit 0        (local enable)
//   RW0  (01) = bits 17:16   (write)
//   LEN0 (10) = bits 19:18   (4 bytes)
#define FBWP_DR7_MASK 0x000F0001u
#define FBWP_DR7_ARM  0x00090001u

enum { FBWP_OFF = 0, FBWP_ARMED = 1, FBWP_FIRED = 2, FBWP_UNAVAILABLE = 3 };
static volatile LONG s_fbWpState;         // FBWP_*
static int s_fbWpVehInstalled;            // our VEH is on the chain
static int s_fbWpFireCount;               // total fires (hard cap below)
static DWORD s_fbWpTarget;                // linear address actually armed in DR0
static DWORD s_fbWpSeenEip[8];            // offenders already logged
static int s_fbWpSeenCount;

// Address of the watched field, 0 if Scene/camera unusable.
static DWORD
fbWp_TargetAddr(void)
{
	DWORD a = 0;
	__try {
		if(Scene.camera)
			a = (DWORD)&Scene.camera->frameBuffer;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		a = 0;
	}
	return a;
}

static LONG WINAPI
fbWp_veh(EXCEPTION_POINTERS *ep)
{
	if(!ep || !ep->ExceptionRecord || !ep->ContextRecord)
		return EXCEPTION_CONTINUE_SEARCH;
	if(ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP)
		return EXCEPTION_CONTINUE_SEARCH;   // not ours — existing VEH chain proceeds
	if(s_fbWpState != FBWP_ARMED)
		return EXCEPTION_CONTINUE_SEARCH;

	// Verify the trap fired on our watched address when the record carries
	// the info ([0]=access type, [1]=address); skip foreign single-steps.
	DWORD hitAddr = 0, hitType = 0xFFFFFFFF;
	__try {
		if(ep->ExceptionRecord->NumberParameters >= 2){
			hitType = (DWORD)ep->ExceptionRecord->ExceptionInformation[0];
			hitAddr = (DWORD)ep->ExceptionRecord->ExceptionInformation[1];
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return EXCEPTION_CONTINUE_SEARCH;
	}
	// Compare against the address that was actually written to DR0; the
	// current Scene.camera field could have moved/died since arming.
	DWORD target = s_fbWpTarget ? s_fbWpTarget : fbWp_TargetAddr();
	if(target && hitAddr && hitAddr != target)
		return EXCEPTION_CONTINUE_SEARCH;

	CONTEXT *ctx = ep->ContextRecord;
	DWORD eip = ctx->Eip;

	// Module owning the EIP (range check via GetModuleHandleEx, same
	// pattern as crashhandler.cpp selfDir) + static offset for RE lookup.
	char modName[64] = "?";
	DWORD modOff = 0;
	__try {
		HMODULE mod = NULL;
		if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
				GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			(LPCSTR)(uintptr_t)eip, &mod) && mod){
			modOff = eip - (DWORD)(DWORD_PTR)mod;
			char full[MAX_PATH];
			if(GetModuleFileNameA(mod, full, sizeof(full))){
				char *slash = strrchr(full, '\\');
				strncpy(modName, slash ? slash + 1 : full, sizeof(modName) - 1);
				modName[sizeof(modName) - 1] = 0;
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) { /* keep "?" */ }

	// Log once per unique offender EIP
	int seen = 0;
	for(int i = 0; i < s_fbWpSeenCount; i++)
		if(s_fbWpSeenEip[i] == eip){ seen = 1; break; }
	if(!seen){
		void *rasterNow = NULL;
		__try {
			if(Scene.camera)
				rasterNow = (void*)Scene.camera->frameBuffer;
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			rasterNow = NULL;
		}
		if(s_fbWpSeenCount < 8)
			s_fbWpSeenEip[s_fbWpSeenCount++] = eip;
		dbglog("[FBWP] WRITE to Scene.camera->frameBuffer addr=%p by EIP=%08X in %s+0x%X (access=%u, raster=%p)",
			(void*)target, eip, modName, modOff, hitType, rasterNow);
	}

	// Clear L0 so the re-executed store completes without re-trapping;
	// fires once per offender (fbWp_ArmOnce re-arms next outdoor entry).
	__try {
		ctx->Dr7 &= ~1u;
	} __except(EXCEPTION_EXECUTE_HANDLER) {}
	s_fbWpState = FBWP_FIRED;
	if(++s_fbWpFireCount >= 64){
		s_fbWpState = FBWP_UNAVAILABLE;   // persistent writer: stop paying dispatch cost
		dbglog("[FBWP] fire cap 64 reached (last EIP=%08X) - watchpoint probe disabled", eip);
	}
	return EXCEPTION_CONTINUE_EXECUTION;
}

// Install VEH (once) and (re-)arm DR0. Called from outdoor scene entry only.
static void
fbWp_ArmOnce(void)
{
	if(s_fbWpState == FBWP_UNAVAILABLE)
		return;

	if(!s_fbWpVehInstalled){
		// Priority 1 like diag_installVEH (diagnostics.cpp:374); ours lands
		// first on the chain but consumes ONLY our own single-steps — every
		// other exception is CONTINUE_SEARCH, so the existing pass-through
		// VEH behavior is untouched.
		if(!AddVectoredExceptionHandler(1, fbWp_veh)){
			s_fbWpState = FBWP_UNAVAILABLE;
			dbglog("[FBWP] AddVectoredExceptionHandler failed - watchpoint probe disabled");
			return;
		}
		s_fbWpVehInstalled = 1;
		dbglog("[FBWP] frameBuffer watchpoint probe active (postfxDumpDebug=1)");
	}

	if(s_fbWpState == FBWP_ARMED)
		return;

	DWORD target = fbWp_TargetAddr();
	if(!target){
		s_fbWpState = FBWP_UNAVAILABLE;
		dbglog("[FBWP] Scene.camera unavailable - watchpoint probe disabled");
		return;
	}
	s_fbWpTarget = target;

	// Handle outlives the __try so a fault between OpenThread and CloseHandle
	// (or a fault in a debug API call) cannot leak the thread handle.
	HANDLE hThread = NULL;
	__try {
		hThread = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT,
			FALSE, GetCurrentThreadId());
		if(!hThread){
			s_fbWpState = FBWP_UNAVAILABLE;
			dbglog("[FBWP] OpenThread failed (%lu) - watchpoint probe disabled", GetLastError());
		}else{
			CONTEXT ctx;
			memset(&ctx, 0, sizeof(ctx));
			ctx.ContextFlags = CONTEXT_DEBUG_REGISTERS;
			int ok = GetThreadContext(hThread, &ctx) != 0;
			if(ok){
				// Only claim DR0 — never steal a slot a debugger owns at another
				// address, and never touch DR1-3. The ownership check runs BEFORE
				// the DR7 shape test: a DR7 that already matches ARM could belong
				// to a watchpoint on another address.
				if((ctx.Dr7 & 1u) && ctx.Dr0 != target){
					dbglog("[FBWP] DR0 owned by another address (%08X) - watchpoint probe disabled",
						(unsigned)ctx.Dr0);
					ok = 0;
				}else if((ctx.Dr7 & FBWP_DR7_MASK) == FBWP_DR7_ARM && ctx.Dr0 == target){
					// already armed exactly as wanted; no context write needed
				}else{
					ctx.Dr0 = target;
					ctx.Dr7 = (ctx.Dr7 & ~FBWP_DR7_MASK) | FBWP_DR7_ARM;
					ctx.ContextFlags = CONTEXT_DEBUG_REGISTERS;
					ok = SetThreadContext(hThread, &ctx) != 0;
					if(!ok)
						dbglog("[FBWP] SetThreadContext failed (%lu) - watchpoint probe disabled", GetLastError());
				}
			}else{
				dbglog("[FBWP] GetThreadContext failed (%lu) - watchpoint probe disabled", GetLastError());
			}
			s_fbWpState = ok ? FBWP_ARMED : FBWP_UNAVAILABLE;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		s_fbWpState = FBWP_UNAVAILABLE;
		dbglog("[FBWP] exception while arming watchpoint (0x%08X) - probe disabled", GetExceptionCode());
	}
	if(hThread)
		CloseHandle(hThread);
}

// Stage-0 texture-raster restore (R5, 2026-11-09): CClouds binds its
// cloud/sprite texture into stage 0 and the old restore never put the raster
// back, so the rw cache and the raw device could stay on the cloud atlas past
// the sky pass (peds then sampled it as a flat texel at some camera angles).
// Park-and-set through the rw cache so a cache-hit cannot no-op, then the raw
// device texture captured before the original ran (GetTexture AddRef'd; the
// caller Releases).
static void
restoreStage0Tex(RwRaster *savedTexRaster, IDirect3DTexture9 *savedDevTex0, const char *onceToken)
{
	RwRaster *whiteRas = gpWhiteTexture ? gpWhiteTexture->raster : NULL;
	RwRaster *texPark = (savedTexRaster == whiteRas) ? (RwRaster*)NULL : whiteRas;
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)texPark);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)savedTexRaster);
	if(d3d9device)
		d3d9device->SetTexture(0, savedDevTex0);
	if(savedTexRaster && savedTexRaster != whiteRas && dbglog_throttle(onceToken))
		dbglog("[CloudShield] restored stage-0 raster=%p dev=%p",
			(void*)savedTexRaster, (void*)savedDevTex0);
}

void (*CClouds__RenderBottomFromHeight_orig)(void);

void
CClouds__RenderBottomFromHeight_hygiene(void)
{
	// The 28-quad Im3D cloud layer (0x7154B0, caller 0x53E121) draws before the
	// cloud sprite flush and inherits a leaked SELECTARG2(DIFFUSE) stage-0
	// combine (cop=3 aop=3) from the untextured shadow composite -> flat
	// pale-blue cloud rectangles instead of masked clouds. Restore the
	// canonical textured-diffuse chain before the original runs.
	static DWORD s_bottomFaultCode;
	__try {
		sceneStage0RestoreCanonical();
	} __except((s_bottomFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)) {
		if(dbglog_throttle("cloudbottom_hyg"))
			dbglog("[CloudShield] RenderBottomFromHeight hygiene FAULT code=0x%08X - skipped", s_bottomFaultCode);
	}

	// Authored alpha cut for the cloudmasked deck (fog-cloud blend, 2027-01-01):
	// the layer's crisp WHITE outline IS the GREATER@100 alpha cut - verified
	// receipts `atest=1 afunc=5 aref=100` (angel-night-cloud-band-verify.md §3,
	// blockgrid-receipts.md) - but live drift showed the flush inheriting
	// ALWAYS@0 (no cut -> soft/no outline; the CClouds hygiene's ALWAYS/ref0
	// force replaying through its capture). Pin the authored cut on all three
	// layers (rw cache + driver cache + raw device via setAlphaTestTwoLayer)
	// around the body and hand the caller's exact state back afterwards.
	// legacyFaithful keeps the vanilla inherited state (same convention as
	// sceneStage0RestoreCanonical). All locals POD (SEH-safe).
	RwUInt32 sCutFn = rwALPHATESTFUNCTIONGREATEREQUAL;
	RwUInt32 sCutRef = 1;
	DWORD sCutDevFn = (DWORD)D3DCMP_GREATEREQUAL;
	DWORD sCutDevRef = 1;
	bool cutPinned = false;
	if(!(config && config->legacyFaithful) && d3d9device){
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &sCutFn);
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &sCutRef);
		if(sCutFn < rwALPHATESTFUNCTIONNEVER || sCutFn > rwALPHATESTFUNCTIONALWAYS)
			sCutFn = rwALPHATESTFUNCTIONGREATEREQUAL;
		if(sCutRef > 255) sCutRef = 1;
		d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &sCutDevFn);
		d3d9device->GetRenderState(D3DRS_ALPHAREF, &sCutDevRef);
		if(sCutDevFn < (DWORD)D3DCMP_NEVER || sCutDevFn > (DWORD)D3DCMP_ALWAYS)
			sCutDevFn = (DWORD)D3DCMP_GREATEREQUAL;
		if(sCutDevRef > 255) sCutDevRef = 1;
		setAlphaTestTwoLayer(rwALPHATESTFUNCTIONGREATER, 100);
		cutPinned = true;
	}
	if(CClouds__RenderBottomFromHeight_orig){
		__try {
			CClouds__RenderBottomFromHeight_orig();
		} __except((s_bottomFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)) {
			if(dbglog_throttle("cloudbottom_hyg"))
				dbglog("[CloudShield] RenderBottomFromHeight FAULT code=0x%08X inside 0x7154B0 - alpha cut restored", s_bottomFaultCode);
		}
	}
	if(cutPinned){
		setAlphaTestTwoLayer(sCutFn, (int)sCutRef);
		if(d3d9device){
			// Raw device leg replays the device's OWN captured pair (it may
			// legitimately differ from the rw cache - preserve it verbatim).
			d3d9device->SetRenderState(D3DRS_ALPHAFUNC, sCutDevFn);
			d3d9device->SetRenderState(D3DRS_ALPHAREF, sCutDevRef);
		}
	}
}

void
CClouds__Render_hygiene(void)
{
	static int s_cloudProbeSeq = 0;	// debug probe: alternates the two call-site tags
	// 2026-12-31 (docs/reports/cloud-system.md §Fix-node removal): the old
	// cloudRenderFix master + six cloud*Fix sub-keys are GONE. Every repair in
	// this function is the system's unconditional behaviour — there is nothing
	// left to half-enable. cloudsEnable is the only on/off (off = the minimal
	// leak-repair path below, i.e. vanilla inherited states) and
	// cloudStyle/cloudBlend are the only look switches. The repairs are
	// resolved here, upstream of the draw, so no late patch can desync them.
	const bool cloudsActive = !config || config->cloudsEnable != 0;
	// One receipt per master/style/blend change (init log, not per-frame).
	{
		int styleNow  = config ? config->cloudStyle : 1;
		float blendNow = config ? config->cloudBlend : 1.0f;
		int sig = (cloudsActive ? 1 : 0) * 10000 + styleNow * 100 +
			(int)(blendNow * 100.0f + 0.5f);
		static int s_lastCloudSig = -1;
		if(sig != s_lastCloudSig){
			s_lastCloudSig = sig;
			dbglog("[Clouds] master=%d style=%d blend=%.2f (fix nodes baked in)",
				cloudsActive ? 1 : 0, styleNow, blendNow);
		}
	}
	static DWORD s_cloudFaultCode;

	// Sun corona / moon / streaks / lens flare draw inside this call and are
	// the FIRST sprites of the scene pass (before any pipe entry can repair
	// device drift) — align layers (1)/(2)/(3) first. CClouds::Render only
	// sets SRCBLEND/DESTBLEND/VERTEXALPHA through the rw cache, so a device
	// parked on SRCALPHA/INVSRCALPHA behind an unchanged cache turns the
	// additive sun glow into a black square (see effectsForceAlphaBlock).
	// Runs before the cloudsEnable gate: the corona draw does not depend on
	// that INI flag.
	effectsForceAlphaBlock("Clouds");

	// DEBUG probe: CClouds::Render only runs outdoors, so this is the
	// first-outdoor-scene-entry hook point for the frameBuffer write
	// watchpoint. No-op unless postfxDumpDebug=1; idempotent per frame.
	if(config && config->postfxDumpDebug)
		fbWp_ArmOnce();

	if(!cloudsActive || !CClouds__Render_orig){
		// cloudsEnable=0 path (the only off switch left): the full repair block
		// below is skipped, but CClouds' own leaks are still undone. CClouds::
		// Render rw-sets ZTEST=FALSE, ZWRITE=FALSE and additive ONE/ONE, and
		// binds its cloud/sprite texture on stage 0; vanilla restores none of
		// it, so cloud/corona billboards would draw over walls and the cloud
		// atlas would stay sampled by later draws.
		if(CClouds__Render_orig){
			void *savedTexRasterRawNF = NULL;
			RwRaster *savedTexRasterNF = NULL;
			IDirect3DTexture9 *savedDevTex0NF = NULL;
			RwUInt32 sZTestNF = TRUE;
			DWORD sZEnNF = TRUE, sZFuncNF = D3DCMP_LESSEQUAL;
			RwUInt32 sZWriteNF = TRUE, sVtxAlphaNF = TRUE;
			RwUInt32 sSrcNF = rwBLENDSRCALPHA, sDstNF = rwBLENDINVSRCALPHA;

			RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &savedTexRasterRawNF);
			if(savedTexRasterRawNF == (void*)0xFFFFFFFF)
				savedTexRasterRawNF = NULL;
			savedTexRasterNF = (RwRaster*)savedTexRasterRawNF;
			RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &sZTestNF);
			RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &sZWriteNF);
			RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &sVtxAlphaNF);
			RwRenderStateGet(rwRENDERSTATESRCBLEND, &sSrcNF);
			RwRenderStateGet(rwRENDERSTATEDESTBLEND, &sDstNF);
			if(d3d9device){
				IDirect3DBaseTexture9 *baseTexNF = NULL;
				d3d9device->GetTexture(0, &baseTexNF);
				savedDevTex0NF = (IDirect3DTexture9*)baseTexNF;
				d3d9device->GetRenderState(D3DRS_ZENABLE, &sZEnNF);
				d3d9device->GetRenderState(D3DRS_ZFUNC, &sZFuncNF);
			}
			if(sZEnNF > D3DZB_USEW) sZEnNF = TRUE;
			if(sZFuncNF < D3DCMP_NEVER || sZFuncNF > D3DCMP_ALWAYS) sZFuncNF = D3DCMP_LESSEQUAL;
			if(sSrcNF == rwBLENDNABLEND || sSrcNF > rwBLENDSRCALPHASAT) sSrcNF = (RwUInt32)rwBLENDSRCALPHA;
			if(sDstNF == rwBLENDNABLEND || sDstNF > rwBLENDSRCALPHASAT) sDstNF = (RwUInt32)rwBLENDINVSRCALPHA;

			// Producer window: the cloud/sun-corona sprites own the batch
			// while the body runs, so effectsForceAlphaBlock must not force
			// the canonical block in between. Balanced clear right after -
			// including a fault inside the body (same fence as the fix path).
			spriteProducerWindowClouds(true);
			__try {
				CClouds__Render_orig();
			} __except((s_cloudFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)) {
				if(dbglog_throttle("clouds_fault"))
					dbglog("CClouds__Render_hygiene: FAULT code=0x%08X inside CClouds::Render (no-fix path) - window closed",
						s_cloudFaultCode);
			}
			spriteProducerWindowClouds(false);
			probePreWorldPass("clouds", &s_cloudProbeSeq);

			// Restore CClouds-owned state leaks (3-layer where available).
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)(sZTestNF ? TRUE : FALSE));
			RwD3D9SetRenderState(D3DRS_ZENABLE, sZEnNF);
			RwD3D9SetRenderState(D3DRS_ZFUNC, sZFuncNF);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)(sZWriteNF ? TRUE : FALSE));
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(sVtxAlphaNF ? TRUE : FALSE));
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)sSrcNF);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)sDstNF);
			pipeDeviceStateSet(D3DRS_ZWRITEENABLE, sZWriteNF ? TRUE : FALSE);
			pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, sVtxAlphaNF ? TRUE : FALSE);
			pipeDeviceStateSet(D3DRS_SRCBLEND, (DWORD)sSrcNF);
			pipeDeviceStateSet(D3DRS_DESTBLEND, (DWORD)sDstNF);
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ZENABLE, sZEnNF);
				d3d9device->SetRenderState(D3DRS_ZFUNC, sZFuncNF);
			}
			restoreStage0Tex(savedTexRasterNF, savedDevTex0NF, "cloud_texraster_nofix");
			if(savedDevTex0NF){
				savedDevTex0NF->Release();
				savedDevTex0NF = NULL;
			}
		}
		return;
	}

	// ---- stage-0 texture raster save (W5-L2 parity) ----
	// Captured BEFORE the original runs (ref clouds.cpp:163-177 captures before
	// any gate). L1 value + L3 texture (GetTexture AddRefs; Released after the
	// restore, always).
	void *savedTexRasterRaw = NULL;
	RwRaster *savedTexRaster = NULL;
	IDirect3DTexture9 *savedDevTex0 = NULL;
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &savedTexRasterRaw);
	// Failed-Get sentinel: 0xFFFFFFFF must never be pushed back into the
	// rw cache by the restore below.
	if(savedTexRasterRaw == (void*)0xFFFFFFFF)
		savedTexRasterRaw = NULL;
	savedTexRaster = (RwRaster*)savedTexRasterRaw;
	if(d3d9device){
		// GetTexture wants IDirect3DBaseTexture9**; stage 0 is a 2D texture.
		IDirect3DBaseTexture9 *baseTex = NULL;
		d3d9device->GetTexture(0, &baseTex);
		savedDevTex0 = (IDirect3DTexture9*)baseTex;
	}

	// ---- save (pre-seeded so a failed Get restores sane values) ----
	RwUInt32 sFilter  = rwFILTERLINEAR;
	RwUInt32 sAlphaFn = rwALPHATESTFUNCTIONGREATEREQUAL;
	RwUInt32 sAlphaRf = 1;
	RwUInt32 sFog     = FALSE;
	RwRenderStateGet(rwRENDERSTATETEXTUREFILTER, &sFilter);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &sAlphaFn);
	RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &sAlphaRf);
	RwRenderStateGet(rwRENDERSTATEFOGENABLE, &sFog);
	// Sanitize the saved rw values before any restore write: a failed Get or a
	// stale rw-NA cache slot must never be pushed back to the device.
	if(sAlphaFn < rwALPHATESTFUNCTIONNEVER || sAlphaFn > rwALPHATESTFUNCTIONALWAYS)
		sAlphaFn = rwALPHATESTFUNCTIONGREATEREQUAL;
	if(sAlphaRf > 255) sAlphaRf = 255;
	sFog = sFog ? TRUE : FALSE;

	DWORD sMinF = D3DTEXF_LINEAR, sMagF = D3DTEXF_LINEAR, sMipF = D3DTEXF_LINEAR;
	DWORD sFogDev = FALSE;
	if(d3d9device){
		d3d9device->GetSamplerState(0, D3DSAMP_MINFILTER, &sMinF);
		d3d9device->GetSamplerState(0, D3DSAMP_MAGFILTER, &sMagF);
		d3d9device->GetSamplerState(0, D3DSAMP_MIPFILTER, &sMipF);
		d3d9device->GetRenderState(D3DRS_FOGENABLE, &sFogDev);
	}

	// ---- Z-test/Z-func save ----
	// CClouds::Render only rw-cache-sets ZTEST=FALSE, so raw D3DRS_ZENABLE/
	// ZFUNC drift (DepthHook raw writes, foreign raw writes) is invisible to a
	// cache-only restore and leaks into the sky draw. Save all layers
	// (pre-seeded, a failed Get never reaches the device) — ZTEST has an rw
	// state, ZFUNC does not (raw layers only). The L2 driver-cache legs tell a
	// device-only drift apart from a genuine entry state.
	RwUInt32 sZTest = TRUE;
	DWORD sZEn = TRUE, sZFunc = D3DCMP_LESSEQUAL;
	DWORD sZEnDrv = TRUE, sZFuncDrv = D3DCMP_LESSEQUAL;
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &sZTest);
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZENABLE, &sZEn);
		d3d9device->GetRenderState(D3DRS_ZFUNC, &sZFunc);
	}
	RwD3D9GetRenderState(D3DRS_ZENABLE, &sZEnDrv);
	RwD3D9GetRenderState(D3DRS_ZFUNC, &sZFuncDrv);

	// ---- blend/write save (W5-L2 parity, ref clouds.cpp:220-253) ----
	// CClouds draws with ZWRITE=FALSE, ALPHABLEND ON, SRC/DEST=ONE/ONE; vanilla
	// restores none of it. Left live, the following reflection/env/mirror
	// sub-passes inherit ZWRITE off + additive ONE/ONE (the "ZWRITE
	// off/desynced" poison). The rw capture is the single restore source
	// (pipeDeviceStateSet derives L2/L3 from it); the rw twin of
	// D3DRS_ALPHABLENDENABLE is rwRENDERSTATEVERTEXALPHAENABLE.
	RwUInt32 sZWriteRw = TRUE, sVtxAlphaRw = TRUE;
	RwUInt32 sSrcRw = rwBLENDSRCALPHA, sDstRw = rwBLENDINVSRCALPHA;
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &sZWriteRw);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &sVtxAlphaRw);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &sSrcRw);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &sDstRw);

	// stage-0 color/alpha ops: CClouds NEVER sets them, so whatever the
	// previous pass left (SELECTARG1/SELECTARG2 from an Im2D pass) would govern
	// the clouds. The repair is the canonical stage-0 force below plus
	// sceneStage0RestoreCanonical() at exit — no captured copy is replayed (an
	// untextured SELECTARG2(DIFFUSE) combine must never come back).

	// ---- force (both layers; flush first so the rw sets are real
	// transitions instead of no-ops against a desynced cache) ----
	_rwD3D9RenderStateFlushCache();
	// ENTRY neutralize: CClouds::Render draws fixed-function (it binds no
	// shaders of its own), but in D3D9 a still-bound pixel/vertex shader runs
	// anyway, so anything the previous frame's post chain left armed would
	// execute over the whole sky. Nulling is strictly safe: there is no game
	// shader to preserve on this path.
	RwD3D9SetPixelShader(NULL);
	RwD3D9SetVertexShader(NULL);
	if(d3d9device){
		d3d9device->SetPixelShader(NULL);
		d3d9device->SetVertexShader(NULL);
	}
	// Fixed cloud/sprite batch draw state: LINEAR filtering (hard alpha edges
	// otherwise), alpha test neutralised (the soft fringe survives), fog off
	// (far clouds must not dissolve), stage-0 MODULATE + shader sanitised (the
	// 28-quad Im3D layer and later FFP consumers must not inherit an untextured
	// SELECTARG2 combine). Baked in — there are no per-fix gates.
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONALWAYS);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	if(d3d9device){
		d3d9device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		d3d9device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
		RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(rwALPHATESTFUNCTIONALWAYS));
		RwD3D9SetRenderState(D3DRS_ALPHAREF, 0);
		d3d9device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_ALWAYS);
		d3d9device->SetRenderState(D3DRS_ALPHAREF, 0);
		RwD3D9SetRenderState(D3DRS_FOGENABLE, FALSE);
		d3d9device->SetRenderState(D3DRS_FOGENABLE, FALSE);
		d3d9device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
		d3d9device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
	}

	// cloudStyle render switch (cloud-system.md §clash resolution):
	//   0=vanilla — no CloudsPS bind; the batch keeps its fixed-function
	//      MODULATE shading (pure vanilla look, hygiene states still applied).
	//   1=skygfx  — bind with the full noise drive (shipped default, today's
	//      enhancement-over-vanilla look).
	//   2=blend   — bind with the drive scaled by cloudBlend toward vanilla;
	//      cloudBlend=0 falls back to the vanilla no-bind path exactly.
	// Scaling the c49.w/c51.w knobs through pipeBindNoise is enough: at
	// drive 0 CloudsPS degrades to an exact vanilla MODULATE pass-through.
	const int   cloudStyleNow = config ? config->cloudStyle : 1;
	const float cloudBlendNow = config ? config->cloudBlend  : 1.0f;
	float cloudDriveScale = 1.0f;
	if(cloudStyleNow == 0)
		cloudDriveScale = 0.0f;
	else if(cloudStyleNow == 2)
		cloudDriveScale = (cloudBlendNow < 0.0f) ? 0.0f :
			((cloudBlendNow > 1.0f) ? 1.0f : cloudBlendNow);
	// The SkyGFX noise layer IS the default cloud look (the old cloudNoiseFix
	// name is gone): only the style switch can turn it off. pipeBindNoise owns
	// the s9 tile + c49-c52; CloudsPS draws over the vanilla sprite batch.
	if(cloudDriveScale > 0.0f && GetCloudsPS()){
		pipeBindNoise(9, cloudDriveScale);
		RwD3D9SetPixelShader(GetCloudsPS());
		if(d3d9device) d3d9device->SetPixelShader((IDirect3DPixelShader9*)GetCloudsPS());
	}

	// SEH guard (same frame-SEH precedent as InitialiseGame_hook): if the
	// cloud/sun-corona draw faults mid-call, the 3-layer restore below MUST
	// still run — letting the fault escape leaves ALPHAFUNC=ALWAYS /
	// ALPHAREF=0 armed for the rest of the frame, i.e. every later
	// alpha-cutout mesh accepts all texels (black sprites/decals covering
	// the screen — the "whole screen covered outdoors" symptom). All locals
	// in this function are POD (RwUInt32/DWORD/pointers), so __try/__except
	// compiles without C2712/C2713.
	// Producer window around the body only: opened before the SEH fence and
	// cleared after it, so even a faulted body (caught below) is balanced.
	spriteProducerWindowClouds(true);
	__try {
		CClouds__Render_orig();
	} __except(
		(s_cloudFaultCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER)
	) {
		if(dbglog_throttle("clouds_fault"))
			dbglog("CClouds__Render_hygiene: FAULT code=0x%08X inside CClouds::Render — forcing 3-layer restore",
				s_cloudFaultCode);
	}
	spriteProducerWindowClouds(false);
	probePreWorldPass("clouds", &s_cloudProbeSeq);

	// ---- restore: rw cache first (so later Gets agree), then the raw force
	// closes the gap where the cache already read the saved value ----
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)sFilter);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)sAlphaFn);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)sAlphaRf);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(sAlphaFn));
	RwD3D9SetRenderState(D3DRS_ALPHAREF, sAlphaRf);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)sFog);
	RwD3D9SetRenderState(D3DRS_FOGENABLE, sFogDev ? TRUE : FALSE);
	// Z-test/Z-func restore — three-layer (rw cache + driver cache + raw
	// device). CClouds rw-sets ZTEST=FALSE and vanilla restores nothing.
	// Sanitize the saved values first: a failed Get must never push garbage
	// Z state onto the device.
	if(sZEn > D3DZB_USEW) sZEn = TRUE;
	if(sZFunc < D3DCMP_NEVER || sZFunc > D3DCMP_ALWAYS) sZFunc = D3DCMP_LESSEQUAL;
	{
		// Disagreement guard: the depth legs are captured per layer, so a
		// device-only drift at window entry (raw dev says zen=0 zfunc=8 while
		// rw/drv claim canonical) must NOT be replayed verbatim — that would
		// cement the drift into all three layers. When the legs disagree, or
		// any leg holds a non-canonical value, restore the canonical world
		// baseline (ZENABLE=TRUE, ZFUNC=LESSEQUAL) instead. A capture whose
		// legs all hold the canonical pair replays verbatim.
		bool depthLegsCanonical = ((sZTest ? TRUE : FALSE) == TRUE) &&
			(sZEnDrv == (DWORD)TRUE) &&
			(sZFuncDrv == (DWORD)D3DCMP_LESSEQUAL) &&
			(sZEn == (DWORD)TRUE) &&
			(sZFunc == (DWORD)D3DCMP_LESSEQUAL);
		if(!depthLegsCanonical){
			if(dbglog_throttle("cloud_depthguard"))
				dbglog("[CloudShield] ZFUNC guard: captured dev zfunc=%d zen=%d → canonical",
					(int)sZFunc, (int)sZEn);
			sZTest = TRUE;
			sZEn = TRUE;
			sZFunc = D3DCMP_LESSEQUAL;
		}
	}
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)(sZTest ? TRUE : FALSE));
	RwD3D9SetRenderState(D3DRS_ZENABLE, sZEn);
	RwD3D9SetRenderState(D3DRS_ZFUNC, sZFunc);
	if(d3d9device){
		d3d9device->SetRenderState(D3DRS_ZENABLE, sZEn);
		d3d9device->SetRenderState(D3DRS_ZFUNC, sZFunc);
	}
	// ---- blend/write restore (W5-L2 parity, ref clouds.cpp:374-404) ----
	// Replay the capture through pipeDeviceStateSet so L1 (rw cache), L2
	// (RW driver cache) and L3 (raw device) move together: CClouds itself
	// rw-sets ZWRITE=FALSE and additive ONE/ONE, so a raw-only restore would
	// no-op against a cache that already holds the cloud values and the
	// poison would ride into the next reflection/env/mirror sub-pass.
	// Sanitize the blend values first (rw NA / out-of-domain must never
	// reach the device; D3DBLEND 1..11 == rw 1..11, see pipeBlendToD3D).
	{
		RwUInt32 srcRw = (sSrcRw == rwBLENDNABLEND || sSrcRw > rwBLENDSRCALPHASAT)
			? (RwUInt32)rwBLENDSRCALPHA : sSrcRw;
		RwUInt32 dstRw = (sDstRw == rwBLENDNABLEND || sDstRw > rwBLENDSRCALPHASAT)
			? (RwUInt32)rwBLENDINVSRCALPHA : sDstRw;
		// L1 rw twins (explicit cache sets, as in the source).
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)(sZWriteRw ? TRUE : FALSE));
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(sVtxAlphaRw ? TRUE : FALSE));
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)srcRw);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)dstRw);
		// L1+L2+L3 (pipeDeviceStateSet maps the rw twins internally).
		pipeDeviceStateSet(D3DRS_ZWRITEENABLE, sZWriteRw ? TRUE : FALSE);
		pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, sVtxAlphaRw ? TRUE : FALSE);
		pipeDeviceStateSet(D3DRS_SRCBLEND, (DWORD)srcRw);
		pipeDeviceStateSet(D3DRS_DESTBLEND, (DWORD)dstRw);
	}
	if(d3d9device){
		d3d9device->SetSamplerState(0, D3DSAMP_MINFILTER, sMinF);
		d3d9device->SetSamplerState(0, D3DSAMP_MAGFILTER, sMagF);
		d3d9device->SetSamplerState(0, D3DSAMP_MIPFILTER, sMipF);
		d3d9device->SetRenderState(D3DRS_ALPHAFUNC, pipeAlphaFuncToD3D(sAlphaFn));
		d3d9device->SetRenderState(D3DRS_ALPHAREF, sAlphaRf);
		d3d9device->SetRenderState(D3DRS_FOGENABLE, sFogDev ? TRUE : FALSE);
		// Never replay a captured untextured SELECTARG2(DIFFUSE) combine:
		// the 28-quad Im3D cloud layer and later FFP consumers inherit it
		// (pale-blue cloud rectangles). Force canonical stage-0 instead.
		sceneStage0RestoreCanonical();
	}
	// EXIT neutralize: a leaked pixel/vertex shader or the s5 cluster texture
	// would ride the clouds' raw state into the next draw. RW API + raw device
	// both, so raw-set drift can't hide behind RW's shader cache.
	RwD3D9SetPixelShader(NULL);
	RwD3D9SetVertexShader(NULL);
	if(d3d9device){
		d3d9device->SetPixelShader(NULL);
		d3d9device->SetVertexShader(NULL);
		d3d9device->SetTexture(5, NULL);
	}
	// Stage-0 tex restore: CClouds binds its cloud/sprite raster and vanilla
	// never puts it back (the dev tex is AddRef'd/Released here) — leaves the
	// cloud atlas leaking into later draws otherwise.
	restoreStage0Tex(savedTexRaster, savedDevTex0, "cloud_texraster_normal");
	if(savedDevTex0){
		savedDevTex0->Release();
		savedDevTex0 = NULL;
	}
}

bool
RenderScene_after(void*)
{
	// Debug dump: capture camera raster after scene render (INI-gated)
	PostFX_DumpSceneCamera();

	// Render sphere env map for pipelines that use CCustomCarEnvMapPipeline__CustomPipeRenderCB_Env
	// (CAR_ENV, CAR_MODERN) or CarPipe::RenderCallback (CAR_NEO).
	// NOTE: For CAR_ENV and CAR_MODERN, the env map is already rendered by
	// RenderSphereReflections (hooked on CRenderer__ConstructRenderList at 0x53E9F9,
	// envmap.cpp:652), which runs BEFORE the main scene render. That path handles
	// camera state properly (save/restore raster, view window, far/fog planes).
	// The redundant CarPipe::RenderEnvTex call here was corrupting D3D9 state
	// mid-frame (causing stretched/missing vehicle geometry and broken reflections).
	// CAR_NEO uses a different env map pipeline that needs RenderEnvTex.
	if(config && config->vehiclePipe == CAR_NEO)
		CarPipe::RenderEnvTex();
	else if(config && (config->vehiclePipe == CAR_LCS || config->vehiclePipe == CAR_VCS))
		RenderReflectionMap_leeds();
	return true;
}
void
RenderScene_hook(void)
{
	// Frame counter for crash correlation
	static int s_renderFrame = 0;
	s_renderFrame++;

	// Ctrl+4 to toggle debug menu
	static bool s_f4Prev = false;
	bool ctrlHeld = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
	bool f4Now = ctrlHeld && (GetAsyncKeyState('4') & 0x8000) != 0;
	if(f4Now && !s_f4Prev && config){
		if(config->debugMenuOpen){
			config->debugMenuOpen = 0;
		}else{
			config->debugMenuOpen = 1;
		}
		dbglog("Debug menu toggled: %d (config=%p, &debugMenuOpen=%p)",
			config->debugMenuOpen, config, &config->debugMenuOpen);
	}
	s_f4Prev = f4Now;

	// Log first few frames for crash correlation
	if(s_renderFrame <= 3)
		dbglog("[RENDER] frame=%d world=%p camera=%p", s_renderFrame, Scene.world, Scene.camera);

	RenderScene_before(nil);
	RenderScene();
	RenderScene_after(nil);
}

void* RwIm3DTransform(RwIm3DVertex* pVerts, RwUInt32 numVerts, RwMatrix* ltm, RwUInt32 flags) {
	return ((void* (__cdecl*)(RwIm3DVertex*, RwUInt32, RwMatrix*, RwUInt32))0x7EF450)(pVerts, numVerts, ltm, flags);
}

RwBool RwIm3DEnd(void) {
	return ((RwBool(__cdecl*)(void))0x7EF520)();
}

RwBool RwIm3DRenderIndexedPrimitive(RwPrimitiveType primType, RwImVertexIndex* indices, RwInt32 numIndices) {
	return ((RwBool(__cdecl*)(RwPrimitiveType, RwImVertexIndex*, RwInt32))0x7EF550)(primType, indices, numIndices);
}
// Vanilla forwarder: renders AND empties the water temp buffer. Used by every
// fallback path so a refused/failed InterceptCall can never leave the hook
// silently skipping the draw (which would also leak TempBufferVerticesStored).
static void
waterVanillaRenderAndEmpty(void)
{
	if(CWaterLevel__RenderAndEmptyRenderBuffer)
		CWaterLevel__RenderAndEmptyRenderBuffer();
	else
		((void (__cdecl *)(void))0x6E7680)();
}
void
CWaterLevel__RenderAndEmptyRenderBuffer_hook(void)
{
	// F20 primary-gate fallback (docs/reports/legacy-faithful-plan.md §2.2):
	// the four InterceptCall installs are skipped in main_hooks.cpp when
	// legacyFaithful=1, so the game normally never reaches this hook. If a
	// foreign/previous install still lands here, never bare-return: forward
	// to the vanilla body (pointer captured by InterceptCall, else the
	// verified vanilla target 0x6E7680), which renders AND empties the buffer.
	if(config && config->legacyFaithful){
		if(dbglog_first("LegacyFaithful_water_hook"))
			dbglog("[water] legacyFaithful=1 hook reached -> vanilla 0x6E7680");
		waterVanillaRenderAndEmpty();
		return;
	}

	// Safety gate: only take over the water draw when the water pipe can
	// actually run (INI-enabled AND the style-selected shader compiled).
	// Otherwise fall through to the game's original draw — rendering the
	// water TempBuffer with stale PBR VS/PS left bound from a previous pipe
	// was producing garbage water.
	void *waterPS = waterPipe_pixelShader();
	bool canUseWaterPipe = TempBufferVerticesStored != 0 &&
	                       config && config->waterParallaxEnable &&
	                       waterPS && Water_VS;
	if(!canUseWaterPipe){
		if(TempBufferVerticesStored && dbglog_throttle("water_fallthru"))
			dbglog("[water] gate failed (enable=%d vs=%p ps=%p) -> original draw",
			       (config && config->waterParallaxEnable) ? 1 : 0, waterPS, Water_VS);
		// Original function renders AND empties the buffer (vanilla behaviour)
		waterVanillaRenderAndEmpty();
		return;
	}

	_rwD3D9RenderStateFlushCache();

	// Set water pipe render state (our VS/PS/constants)
	waterPipe_setRenderState();

	if(g_waterParallaxActive){
		// VERTEXALPHAENABLE is set inside waterPipe_setRenderState() — keep
		// set/restore paired inside this branch so an early-out can't leak it.
		// D3D9 primitive enum, NOT the RW one: this maps to
		// IDirect3DDevice9::DrawIndexedPrimitiveUP (rwcore.h
		// _rwD3D9DrawIndexedPrimitiveUPMacro forwards primitiveType raw), so
		// rwPRIMTYPETRILIST(3) lands on D3DPT_LINESTRIP(3) — the water quads
		// drew as one connected polyline ("blue wireframe streaks" bug).
		// D3DPT_TRIANGLELIST = 4. The 4th arg is a PRIMITIVE count (D3D9
		// convention), not an index count (RwIm3DRenderIndexedPrimitive's
		// convention): tri-list primitives = numIndices/3.
		RwD3D9DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, TempBufferVerticesStored,
		                            TempBufferIndicesStored / 3,
		                            TempBufferRenderIndexList, TempVertexBuffer, sizeof(RwIm3DVertex));

		// Restore previous state
		waterPipe_restoreRenderState();
		TempBufferVerticesStored = 0;
		TempBufferIndicesStored = 0;
	}else{
		// Setup failed mid-way (device lost / refraction RT unavailable) —
		// hand the buffer to the vanilla draw instead of drawing half-configured.
		if(dbglog_throttle("water_setup_fallthru"))
			dbglog("[water] waterPipe_setRenderState not active (vertices=%lu indices=%lu) -> original draw",
			       (unsigned long)TempBufferVerticesStored, (unsigned long)TempBufferIndicesStored);
		waterVanillaRenderAndEmpty();
		return;
	}
}
