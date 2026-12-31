// ===========================================================================
// transparency.cpp - ped/entity transparency park-restore (W7 backport)
//
// Lineage: E:/dev/dave/skygfx_plus_expIV/src/render/transparency.cpp (39
// lines) held only the depth-triple convenience writers - the depth-state
// subsystem, not a draw-path feature. Its Transparency_SetZEnabled is the
// call mirrorPass.cpp still names at :59-61 / :417. The config field
// transparencyEnable was never consumed by a feature ("dead config even
// there", docs/plans/imgui-full-recovery.md:34).
//
// This port implements the doctrine: a park-and-restore window around the
// alpha-entity render pass. Everything below is POD state, no allocation.
//
// LAYERS (same doctrine as pipeDeviceStateSet / spriteFlushShield):
//   L1 rw cache        - RwRenderStateGet / RwRenderStateSet
//   L2 RW driver cache - RwD3D9GetRenderState / RwD3D9SetRenderState
//   L3 raw device      - IDirect3DDevice9::Get/SetRenderState
//
// HOOK SITE (verified at install, never assumed; addresses are absolute VAs,
// resolved through DynBaseAddress so a relocated image still resolves):
//   0x553213: E9 xx xx xx xx -> 0x733F10
//   0x733F10: 56 8B 35 40 81 C8 00
//             push esi; mov esi, [0xC88140]  (m_alphaEntityList.next)
//   0x733F10 walks m_alphaEntityList calling each visibility callback, then
//   tail-jumps to 0x733EC0 (m_alphaBoatAtomicList walker), which ends in a
//   plain ret - so a `call 0x733F10` from the hook returns normally.
// (An earlier revision used the module-relative values 0x153213/0x333F10 as if
// they were absolute; both are below the 0x400000 image base, so with
// transparencyEnable=1 the install-time verification read unmapped memory.)
//
// PARK ORDER (skygfx.h:1330-1339): per state, L1 park->target, then L2
// park->target, then the L3 raw pin. Park always differs from the target so
// a cache hit can never swallow the transition.
//
// CAPTURE-LAYER DISAGREEMENT: replayed verbatim (a split is never
// re-published into the caches), except the reference ZWRITE guard
// (spriteFlushShield.cpp SpriteRestoreZWrite): caches agree ON and the device
// is OFF -> the device leg is healed to the cache consensus.
// ===========================================================================

#include "../skygfx.h"
#include "transparency.h"
#include <excpt.h>

// ---------------------------------------------------------------------------
// File-scope POD (render thread only). s_captured is the SEH latch: Begin sets
// it, End clears it, IsOpen reports the depth.
// ---------------------------------------------------------------------------
struct TransparencyState
{
	// ---- L3 raw device (what the rasteriser actually used) ----
	DWORD devZEnable, devZWrite, devBlendEn;
	DWORD devSrcBlend, devDstBlend, devBlendOp, devZFunc;

	// ---- L2 RW D3D9 driver cache ----
	DWORD drvZEnable, drvZWrite, drvBlendEn;
	DWORD drvSrcBlend, drvDstBlend, drvBlendOp, drvZFunc;

	// ---- L1 rw cache (only states with an rw twin) ----
	RwUInt32 rwZTest, rwZWrite, rwVtxAlpha, rwSrcBlend, rwDstBlend;
};

static TransparencyState s_state;
static int  s_depth = 0;		// nested Begin/End balance
static bool s_captured = false;	// a capture is owned by the outermost pair
static uintptr_t s_target = 0;	// resolved alpha-entity list renderer (set at install)

// ---------------------------------------------------------------------------
// Bounded routing receipt. This file routes exactly one pass class (class 0 =
// alpha-entity list, installed at 0x553213) in two window modes (mode 0 = keep
// depth test on, mode 1 = force Z disabled). One receipt per (mode, class)
// pair, 32 slots total, never reused. POD, render thread only.
//
// Routing map (what transForce applies; nothing else in this file touches
// alpha state): alpha test = untouched/pass-through (reported as observed),
// blend = ON, src = SRCALPHA, dst = INVSRCALPHA, blendop = ADD, ZWRITE = OFF,
// ZENABLE = !forceZDisabled, ZFUNC = LESSEQUAL, culling = untouched.
// ---------------------------------------------------------------------------
static unsigned char s_routeDone[32];

static void
transRouteReceipt(int mode, int cls)
{
	if(mode < 0) mode = 0;
	if(mode > 1) mode = 1;
	if(cls < 0) cls = 0;
	if(cls > 15) cls = 15;
	const int idx = mode * 16 + cls;
	if(idx < 0 || idx >= (int)sizeof(s_routeDone))
		return;
	if(s_routeDone[idx])
		return;
	s_routeDone[idx] = 1;

	DWORD atest = 0, blend = 0, src = 0, dst = 0;
	IDirect3DDevice9 *dev = d3d9device;
	if(dev){
		dev->GetRenderState(D3DRS_ALPHATESTENABLE, &atest);
		dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
		dev->GetRenderState(D3DRS_SRCBLEND, &src);
		dev->GetRenderState(D3DRS_DESTBLEND, &dst);
	}
	dbglog("[TranspRoute] mode=%d class=%d atest=%d blend=%d src=%d dst=%d",
	       mode, cls, (int)atest, (int)blend, (int)src, (int)dst);
}

// ---------------------------------------------------------------------------
// Capture. Every field is pre-seeded with the world-canonical signature first,
// so a failed Get can never replay garbage (spriteFlushShield convention).
// ---------------------------------------------------------------------------
static void
transCapture(void)
{
	TransparencyState &s = s_state;

	s.devZEnable = TRUE;
	s.devZWrite = TRUE;
	s.devBlendEn = TRUE;
	s.devSrcBlend = (DWORD)D3DBLEND_SRCALPHA;
	s.devDstBlend = (DWORD)D3DBLEND_INVSRCALPHA;
	s.devBlendOp = (DWORD)D3DBLENDOP_ADD;
	s.devZFunc = (DWORD)D3DCMP_LESSEQUAL;

	s.drvZEnable = s.devZEnable;
	s.drvZWrite = s.devZWrite;
	s.drvBlendEn = s.devBlendEn;
	s.drvSrcBlend = s.devSrcBlend;
	s.drvDstBlend = s.devDstBlend;
	s.drvBlendOp = s.devBlendOp;
	s.drvZFunc = s.devZFunc;

	s.rwZTest = (RwUInt32)TRUE;
	s.rwZWrite = (RwUInt32)TRUE;
	s.rwVtxAlpha = (RwUInt32)TRUE;
	s.rwSrcBlend = (RwUInt32)rwBLENDSRCALPHA;
	s.rwDstBlend = (RwUInt32)rwBLENDINVSRCALPHA;

	// ---- L1 rw cache ----
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &s.rwZTest);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &s.rwZWrite);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s.rwVtxAlpha);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &s.rwSrcBlend);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &s.rwDstBlend);

	// ---- L2 RW D3D9 driver cache ----
	RwD3D9GetRenderState(D3DRS_ZENABLE, &s.drvZEnable);
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &s.drvZWrite);
	RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE, &s.drvBlendEn);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &s.drvSrcBlend);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &s.drvDstBlend);
	RwD3D9GetRenderState(D3DRS_BLENDOP, &s.drvBlendOp);
	RwD3D9GetRenderState(D3DRS_ZFUNC, &s.drvZFunc);

	// ---- L3 raw device ----
	IDirect3DDevice9 *dev = d3d9device;
	if(dev){
		dev->GetRenderState(D3DRS_ZENABLE, &s.devZEnable);
		dev->GetRenderState(D3DRS_ZWRITEENABLE, &s.devZWrite);
		dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &s.devBlendEn);
		dev->GetRenderState(D3DRS_SRCBLEND, &s.devSrcBlend);
		dev->GetRenderState(D3DRS_DESTBLEND, &s.devDstBlend);
		dev->GetRenderState(D3DRS_BLENDOP, &s.devBlendOp);
		dev->GetRenderState(D3DRS_ZFUNC, &s.devZFunc);
	}
}

// ---------------------------------------------------------------------------
// Force. pipeDeviceStateSet is the L1+L2+L3 chokepoint (pipelinecommon.cpp):
// a cache hit on L1/L2 is harmless there because the unconditional L3 pin
// re-syncs the device. No draw happens between these writes.
// ---------------------------------------------------------------------------
static void
transForce(bool forceZDisabled)
{
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, TRUE);
	pipeDeviceStateSet(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
	pipeDeviceStateSet(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
	pipeDeviceStateSet(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
	pipeDeviceStateSet(D3DRS_ZWRITEENABLE, FALSE);
	pipeDeviceStateSet(D3DRS_ZENABLE, forceZDisabled ? (DWORD)D3DZB_FALSE : (DWORD)D3DZB_TRUE);
	pipeDeviceStateSet(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
}

// ---------------------------------------------------------------------------
// Restore helpers. One state at a time, the park order of skygfx.h:1330-1339.
// ---------------------------------------------------------------------------
static void
transRestoreBoolean(RwRenderState rwState, RwUInt32 rwValue,
                    D3DRENDERSTATETYPE d3dState, DWORD drvValue, DWORD devValue)
{
	const RwUInt32 rwTarget = rwValue ? (RwUInt32)TRUE : (RwUInt32)FALSE;
	const RwUInt32 rwPark = rwValue ? (RwUInt32)FALSE : (RwUInt32)TRUE;
	pipeRwParkSet(rwState, rwPark, rwTarget);

	const DWORD drvTarget = drvValue ? TRUE : FALSE;
	const DWORD drvPark = drvValue ? FALSE : TRUE;
	pipeL2ParkSet(d3dState, drvPark, drvTarget);
	pipeL3Set(d3dState, devValue);
}

static void
transRestoreFactor(RwRenderState rwState, RwUInt32 rwValue,
                   D3DRENDERSTATETYPE d3dState, DWORD drvValue, DWORD devValue)
{
	// rw blend values are index-identical to D3DBLEND 1..11 (the
	// pipeDeviceStateSet mapping), so the same inverse park serves both.
	const RwUInt32 rwPark = (rwValue == (RwUInt32)rwBLENDSRCALPHA)
	                      ? (RwUInt32)rwBLENDINVSRCALPHA : (RwUInt32)rwBLENDSRCALPHA;
	pipeRwParkSet(rwState, rwPark, rwValue);

	const RwUInt32 drvPark = (drvValue == (DWORD)D3DBLEND_SRCALPHA)
	                       ? (RwUInt32)D3DBLEND_INVSRCALPHA : (RwUInt32)D3DBLEND_SRCALPHA;
	pipeL2ParkSet(d3dState, drvPark, (RwUInt32)drvValue);
	pipeL3Set(d3dState, devValue);
}

// ---------------------------------------------------------------------------
// Restore. Source order (spriteFlushShield Close): blend enable, src, dst,
// blend op, zwrite, zenable, zfunc.
// ---------------------------------------------------------------------------
static void
transRestore(void)
{
	const TransparencyState &s = s_state;

	transRestoreBoolean(rwRENDERSTATEVERTEXALPHAENABLE, s.rwVtxAlpha,
	                    D3DRS_ALPHABLENDENABLE, s.drvBlendEn, s.devBlendEn);
	transRestoreFactor(rwRENDERSTATESRCBLEND, s.rwSrcBlend,
	                   D3DRS_SRCBLEND, s.drvSrcBlend, s.devSrcBlend);
	transRestoreFactor(rwRENDERSTATEDESTBLEND, s.rwDstBlend,
	                   D3DRS_DESTBLEND, s.drvDstBlend, s.devDstBlend);

	// BLENDOP has no rw twin: L2 park pair + L3 pin.
	pipeL2ParkSet(D3DRS_BLENDOP,
	              s.drvBlendOp == (DWORD)D3DBLENDOP_ADD
	                  ? (RwUInt32)D3DBLENDOP_REVSUBTRACT : (RwUInt32)D3DBLENDOP_ADD,
	              (RwUInt32)s.drvBlendOp);
	pipeL3Set(D3DRS_BLENDOP, s.devBlendOp);

	// ZWRITE: replay with the reference guard - caches agree ON and the
	// device is OFF means the split would survive the applied[]-gated flush,
	// so the device leg is healed to the cache consensus. Every other
	// combination is replayed verbatim.
	DWORD devZWrite = s.devZWrite;
	if(s.rwZWrite && s.drvZWrite && !devZWrite)
		devZWrite = TRUE;
	transRestoreBoolean(rwRENDERSTATEZWRITEENABLE, s.rwZWrite,
	                    D3DRS_ZWRITEENABLE, s.drvZWrite, devZWrite);

	transRestoreBoolean(rwRENDERSTATEZTESTENABLE, s.rwZTest,
	                    D3DRS_ZENABLE, s.drvZEnable, s.devZEnable);

	// ZFUNC has no rw twin: L2 park pair + L3 pin.
	pipeL2ParkSet(D3DRS_ZFUNC,
	              s.drvZFunc == (DWORD)D3DCMP_ALWAYS
	                  ? (RwUInt32)D3DCMP_LESSEQUAL : (RwUInt32)D3DCMP_ALWAYS,
	              (RwUInt32)s.drvZFunc);
	pipeL3Set(D3DRS_ZFUNC, s.devZFunc);
}

// ---------------------------------------------------------------------------
// Depth-triple convenience writers (lineage surface). Explicit calls, so they
// are not gated on transparencyEnable - mirrorPass-style callers own the
// decision. No rw twin skips the L1 leg inside pipeDeviceStateSet.
// ---------------------------------------------------------------------------
void
Transparency_SetZEnabled(bool enabled)
{
	if(!d3d9device)
		return;
	pipeDeviceStateSet(D3DRS_ZENABLE, enabled ? (DWORD)D3DZB_TRUE : (DWORD)D3DZB_FALSE);
}

void
Transparency_SetZWrite(bool write)
{
	if(!d3d9device)
		return;
	pipeDeviceStateSet(D3DRS_ZWRITEENABLE, write ? TRUE : FALSE);
}

void
Transparency_SetZFunc(DWORD func)
{
	if(!d3d9device)
		return;
	pipeDeviceStateSet(D3DRS_ZFUNC, func);
}

// ---------------------------------------------------------------------------
// Window open/close
// ---------------------------------------------------------------------------
void
Transparency_BeginDraw(bool forceZDisabled)
{
	if(s_depth > 0){
		s_depth++;	// nested: the outermost pair owns the capture
		return;
	}
	if(!config || !config->transparencyEnable)
		return;
	if(!d3d9device)
		return;

	transCapture();
	s_captured = true;
	s_depth = 1;
	transForce(forceZDisabled);
	transRouteReceipt(forceZDisabled ? 1 : 0, 0);

	if(dbglog_first("transparency_capture"))
		dbglog("[Transparency] window OPEN dev(zen=%u zw=%u blend=%u src=%u "
		       "dst=%u op=%u zfunc=%u) - 3-layer capture, restore on close",
		       (unsigned)s_state.devZEnable, (unsigned)s_state.devZWrite,
		       (unsigned)s_state.devBlendEn, (unsigned)s_state.devSrcBlend,
		       (unsigned)s_state.devDstBlend, (unsigned)s_state.devBlendOp,
		       (unsigned)s_state.devZFunc);
}

void
Transparency_EndDraw(void)
{
	if(s_depth <= 0)
		return;
	s_depth--;
	if(s_depth > 0 || !s_captured)
		return;
	s_captured = false;
	transRestore();
}

bool
Transparency_IsOpen(void)
{
	return s_depth > 0;
}

// ---------------------------------------------------------------------------
// Hook entry: 0x553213 (tail jmp) -> 0x733F10 (alpha-entity list renderer).
// The hook is a plain cdecl function: it receives the tail jmp's caller
// return address and returns to it. The orig draw is fenced with
// __try/__finally so EndDraw runs on the faulted path too (POD-only locals,
// no C2712).
// ---------------------------------------------------------------------------
static void
Transparency_RenderEntityList_hook(void)
{
	Transparency_BeginDraw(false);
	__try{
		if(s_target)
			((void (*)(void))s_target)();
	}__finally{
		Transparency_EndDraw();
	}
}

// SEH-safe byte read: install-time verification must never fault the process
// on a bad site. POD-only, no unwinding objects (no C2712).
static bool
transReadBytes(const void *addr, void *dst, size_t n)
{
	__try{
		const BYTE *src = (const BYTE *)addr;
		BYTE *out = (BYTE *)dst;
		for(size_t i = 0; i < n; i++)
			out[i] = src[i];
	}__except(EXCEPTION_EXECUTE_HANDLER){
		return false;
	}
	return true;
}

// ---------------------------------------------------------------------------
// Install: idempotent, prologue-verified, gated on transparencyEnable.
// A site/prologue mismatch skips the intercept (vanilla path kept) and is
// latched so a wrong exe region logs once instead of every frame.
// ---------------------------------------------------------------------------
void
Transparency_InstallHooks(void)
{
	static bool s_installed = false;
	static bool s_siteBad = false;
	if(s_installed || s_siteBad)
		return;
	if(!config || !config->transparencyEnable)
		return;	// retried later: a menu toggle can still install

	const uintptr_t site = DynBaseAddress((uintptr_t)0x553213);
	const uintptr_t target = DynBaseAddress((uintptr_t)0x733F10);

	// Every read below goes through transReadBytes: a bad site must fail
	// closed (vanilla path kept) instead of raising an AV at install.
	BYTE op = 0;
	int32_t rel32 = 0;
	uintptr_t jmpTarget = 0;
	bool siteRead = transReadBytes((const void *)site, &op, 1);
	if(siteRead && op == 0xE9){
		if(transReadBytes((const void *)(site + 1), &rel32, sizeof(rel32)))
			jmpTarget = site + 5 + (uintptr_t)rel32;
		else
			siteRead = false;
	}

	// Prologue: push esi; mov esi, [0xC88140] (m_alphaEntityList.next).
	BYTE pro[7];
	const bool proRead = transReadBytes((const void *)target, pro, sizeof(pro));
	const DWORD proList = proRead ?
		((DWORD)pro[3] | ((DWORD)pro[4] << 8) | ((DWORD)pro[5] << 16) | ((DWORD)pro[6] << 24)) : 0;
	const bool proOk = proRead && pro[0] == 0x56 && pro[1] == 0x8B && pro[2] == 0x35 &&
	                   proList == 0xC88140;
	const bool siteOk = siteRead && op == 0xE9 && jmpTarget == target;

	dbglog("[Transparency] install site=%08X target=%08X op=%02X jmp=%08X%s "
	       "prologue=%s (expect E9->%08X, 56 8B 35 40 81 C8 00; MISMATCH = "
	       "intercept SKIPPED, vanilla path kept)",
	       (unsigned)site, (unsigned)target, (unsigned)op, (unsigned)jmpTarget,
	       siteOk ? " OK" : " MISMATCH", proOk ? "OK" : "MISMATCH",
	       (unsigned)target);

	if(!siteOk || !proOk){
		s_siteBad = true;
		return;
	}

	// Default InjectHook mode: only the rel32 changes, the E9 stays.
	s_target = target;
	InjectHook(site, Transparency_RenderEntityList_hook);
	s_installed = true;
}
