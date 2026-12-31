#include "coronaShield.h"
#include "corona_internal.h"
#include "spriteFlushShield.h"
#include "spriteWindow.h"
#include "statecontract.h"
#include <excpt.h>

// legacyFaithful (docs/reports/legacy-faithful-plan.md §2.4, W2): skip the
// canonical exit/close state replay so vanilla's additive leak stands.
static inline bool lf_win(void)
{
	return config != NULL && config->legacyFaithful != 0;
}

// Defined in spriteflush_state.cpp. Releases the geometry AddRef pair and the
// camera snapshot of a FLUSH capture that never reached its Close. Called ONLY
// from the frame boundary when SPRITE_WIN_FLUSH is still open (a leak: both
// hook pairs close synchronously in __finally, so no live bracket can cross
// the boundary). Kept out of the public header on purpose - the flush lane's
// header surface is unchanged.
void SpriteFlushShield_ReleaseLeakedCapture(void);

// NOTE: the flush-shield latch is owned by spriteFlushShield.cpp (file-scope
// static) and consumed through SpriteFlushShield_IsOpen(). A second global of
// the same name used to live here, unwritten, so the gate leg below was
// permanently false - do not reintroduce one.
// Camera snapshot for the frame boundary (state-integrity lane): taken at the
// FIRST producer window open of the frame and consumed by CoronaWindow_Close.
// Scene.camera (0xC1703C) is the 3D authority; RWSRCGLOBAL(curCamera)
// (0xC9BCC0) is the camera RW has begun - RwCameraEndUpdate clears it to NULL,
// so a 2D/ortho span that begins a camera and never ends it leaves IT current
// for every later 3D draw ([CamSwap] type=2). POD, render thread only.
static RwCamera *s_coronaWinCurCam = NULL;
static RwCamera *s_coronaWinSceneCam = NULL;
static bool      s_coronaWinCamValid = false;


// ===========================================================================
// Window state family: ONE table drives capture, exit restore and close
// ===========================================================================
// The CCoronas window touches four state families. The entry capture and the
// exit/close restores used to be written out by hand at each end, so they
// could drift apart (the AN9 audit row: entry canonicalises only some states
// while the exit repairs more). Each family is now one row of
// s_coronaWinFamily: capture() fills the pre-window snapshot, restoreExit()
// runs at the CCoronas exit and restoreClose() at the frame-boundary close.
// A family cannot exist on one end only - parity is structural.
//
// RESTORE POLICY per family (why not every row is a verbatim replay):
//   blend     - ALPHABLENDENABLE replays the capture at exit; SRCBLEND /
//               DESTBLEND / BLENDOP are pinned CANONICAL at exit and close:
//               the capture can itself be a REPLACE (blend=0) snapshot and
//               replaying it re-installs the black-quad signature.
//   depth     - ZWRITEENABLE replays (exit: canonical TRUE, close: capture);
//               ZENABLE / ZFUNC are the canonical depth contract, never the
//               capture (it could be a screen-space ZENABLE=FALSE/ALWAYS
//               block).
//   alphaTest - ALPHATESTENABLE, ALPHAFUNC and ALPHAREF replay the capture.
//   raw       - SEPARATEALPHABLENDENABLE / COLORWRITEENABLE replay the capture.
// Values captured only for diagnostics/validity (g_coronaPreSrcBlend & co.)
// are printed by the exit log; they are never replayed.

// ---- capture (window entry; g_coronaPreValid is armed by the caller) ----
static void
coronaCaptureBlendState(void)
{
	g_coronaPreBlend    = coronaGetRS(D3DRS_ALPHABLENDENABLE, TRUE);
	g_coronaPreSrcBlend = coronaGetRS(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
	g_coronaPreDstBlend = coronaGetRS(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
	g_coronaPreBlendOp  = coronaGetRS(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
}

static void
coronaCaptureDepthState(void)
{
	g_coronaPreZWrite     = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
	s_coronaPreZEnableDev = coronaGetRS(D3DRS_ZENABLE, TRUE);
	s_coronaPreZFuncDev   = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	// ZWRITE per-layer capture for the close replay: L2 has no error channel
	// (RwD3D9GetRenderState returns void), so it is pre-seeded with the
	// device value; L1 is pre-seeded the same way and only overridden by a
	// successful read. A failed read therefore never fabricates a
	// cross-layer disagreement.
	s_coronaPreZWriteDrv = g_coronaPreZWrite;
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &s_coronaPreZWriteDrv);
	s_coronaPreZWriteDrv = s_coronaPreZWriteDrv ? TRUE : FALSE;
	{
		RwUInt32 rwZw = (RwUInt32)(g_coronaPreZWrite ? TRUE : FALSE);
		RwUInt32 v = rwZw;
		if(RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &v))
			rwZw = v;
		s_coronaPreZWriteRw = rwZw ? TRUE : FALSE;
	}
}

static void
coronaCaptureAlphaTestState(void)
{
	s_coronaPreAtestDev = coronaGetRS(D3DRS_ALPHATESTENABLE, TRUE);
	g_coronaPreFuncDev  = coronaGetRS(D3DRS_ALPHAFUNC, (DWORD)D3DCMP_GREATEREQUAL);
	g_coronaPreRefDev   = coronaGetRS(D3DRS_ALPHAREF, 0);
	{
		DWORD v = (DWORD)rwALPHATESTFUNCTIONGREATEREQUAL;
		if(RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &v))
			g_coronaPreFuncRw = (int)v;
		else
			g_coronaPreFuncRw = rwALPHATESTFUNCTIONGREATEREQUAL;
	}
	{
		DWORD v = 0;
		if(RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &v))
			g_coronaPreRefRw = (int)v;
		else
			g_coronaPreRefRw = 0;
	}
}

static void
coronaCaptureRawState(void)
{
	g_coronaPreSepAlpha   = coronaGetRS(D3DRS_SEPARATEALPHABLENDENABLE, 0);
	g_coronaPreColorWrite = coronaGetRS(D3DRS_COLORWRITEENABLE, 0xF);
}

// ---- exit restore (CCoronas body exit; g_coronaPreValid may be FALSE) ----
static void
coronaRestoreBlendExit(void)
{
	DWORD preBlendDev = g_coronaPreBlend ? (DWORD)TRUE : (DWORD)FALSE;
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)preBlendDev);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, preBlendDev);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	RwD3D9SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	if(d3d9device){
		pipeL3Set(D3DRS_ALPHABLENDENABLE, preBlendDev);
		pipeL3Set(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
		pipeL3Set(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		pipeL3Set(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	}
}

// Exit receipt: the live device pair next to the entry capture, so a capture
// that was itself a screen-space block is readable as such instead of looking
// like a restore failure. `captureReplayed` tells the receipt which pair is
// the expected one (the capture or the canonical contract). Throttled under
// its own tag.
static void
coronaDepthExitReceipt(const char *where, bool captureReplayed)
{
	if(!d3d9device)
		return;
	DWORD zen = 0, zf = 0;
	if(FAILED(d3d9device->GetRenderState(D3DRS_ZENABLE, &zen)) ||
	   FAILED(d3d9device->GetRenderState(D3DRS_ZFUNC, &zf)))
		return;
	if(!dbglog_throttle("corona_depth_exit"))
		return;
	const DWORD wantZen = captureReplayed
		? (s_coronaPreZEnableDev ? (DWORD)TRUE : (DWORD)FALSE) : (DWORD)TRUE;
	const DWORD wantZf  = captureReplayed
		? s_coronaPreZFuncDev : (DWORD)D3DCMP_LESSEQUAL;
	const char *verdict = (zen == wantZen && zf == wantZf) ? "OK" : "DRIFT";
	if(g_coronaPreValid)
		dbglog("[CoronaDepthExit] %s dev zen=%u zf=%u expect zen=%u zf=%u "
		       "capture zen=%u zf=%u replayed=%d %s",
		       where, (unsigned)zen, (unsigned)zf, (unsigned)wantZen,
		       (unsigned)wantZf, (unsigned)s_coronaPreZEnableDev,
		       (unsigned)s_coronaPreZFuncDev, captureReplayed ? 1 : 0, verdict);
	else
		dbglog("[CoronaDepthExit] %s dev zen=%u zf=%u expect zen=%u zf=%u "
		       "capture=consumed %s",
		       where, (unsigned)zen, (unsigned)zf, (unsigned)wantZen,
		       (unsigned)wantZf, verdict);
}

static void
coronaRestoreDepthExit(void)
{
#if CORONA_HAS_ZSTATE
	// Canonical ZWRITE through the module (pipeL3Set, write-on-diff).
	ZState_ForceZWrite(TRUE, "CCoronas_exit");
#else
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
	RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	if(d3d9device)
		pipeL3Set(D3DRS_ZWRITEENABLE, TRUE);
	pipeDeviceStateSet(D3DRS_ZENABLE, TRUE);
#endif
	// N2 residual: ZENABLE is pushed TRUE above but ZFUNC is never
	// re-asserted - a zfunc=8 (ALWAYS) device survives the corona exit and
	// dead-depth-tests the next consumer. UNIFY: reuse the single
	// depth-contract helper (it re-checks both and pins the canonical pair).
	spriteEnforceDepthContract("CCoronas_exit");
	// Capture/replay of the depth pair: hand the captured state back ONLY when
	// it is a real 3D depth-testing pair. A screen-space capture
	// (ZENABLE=FALSE or ZFUNC=ALWAYS) keeps the canonical contract above -
	// replaying it would re-install the very block the contract clears. NEVER
	// is the same class of degenerate compare (rejects every fragment), so it
	// is excluded too: "<= ALWAYS" alone let it through.
	bool captureReplayed = false;
	if(g_coronaPreValid && s_coronaPreZEnableDev != 0 &&
	   s_coronaPreZFuncDev != (DWORD)D3DCMP_ALWAYS &&
	   s_coronaPreZFuncDev != (DWORD)D3DCMP_NEVER){
#if CORONA_HAS_ZSTATE
		// Explicit pair through the module (pipeL3Set, write-on-diff).
		ZState_Force(NULL, s_coronaPreZEnableDev ? TRUE : FALSE,
			s_coronaPreZFuncDev, "CCoronas_exit");
#else
		RwUInt32 zenRw = s_coronaPreZEnableDev ? (RwUInt32)TRUE : (RwUInt32)FALSE;
		DWORD zenDev = s_coronaPreZEnableDev ? (DWORD)TRUE : (DWORD)FALSE;
		coronaParkSet(D3DRS_ZENABLE, rwRENDERSTATEZTESTENABLE,
			zenRw ? (RwUInt32)FALSE : (RwUInt32)TRUE, zenRw,
			zenDev ? (DWORD)D3DZB_FALSE : (DWORD)D3DZB_TRUE, zenDev);
		DWORD parkZf = (s_coronaPreZFuncDev == (DWORD)D3DCMP_LESSEQUAL)
			? (DWORD)D3DCMP_ALWAYS : (DWORD)D3DCMP_LESSEQUAL;
		pipeL2ParkSet(D3DRS_ZFUNC, parkZf, s_coronaPreZFuncDev);
		pipeL3Set(D3DRS_ZFUNC, s_coronaPreZFuncDev);
#endif
		captureReplayed = true;
	}
	coronaDepthExitReceipt("CCoronas_exit", captureReplayed);
}

static void
coronaRestoreAlphaTestExit(void)
{
	// Validity FIRST: s_coronaPreAtestDev is a capture leg like the func/ref
	// pair below - replaying it from an invalid snapshot installs a stale
	// enable bit (the previous window's, or the canonical seed) at the exit.
	if(!g_coronaPreValid)
		return;
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, s_coronaPreAtestDev);
	if(d3d9device)
		pipeL3Set(D3DRS_ALPHATESTENABLE, s_coronaPreAtestDev);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)g_coronaPreFuncRw);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)g_coronaPreRefRw);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, g_coronaPreFuncDev);
	RwD3D9SetRenderState(D3DRS_ALPHAREF, g_coronaPreRefDev);
	if(d3d9device){
		pipeL3Set(D3DRS_ALPHAFUNC, g_coronaPreFuncDev);
		pipeL3Set(D3DRS_ALPHAREF, g_coronaPreRefDev);
	}
}

static void
coronaRestoreRawExit(void)
{
	if(!g_coronaPreValid)
		return;
	RwD3D9SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, g_coronaPreSepAlpha);
	RwD3D9SetRenderState(D3DRS_COLORWRITEENABLE, g_coronaPreColorWrite);
	if(d3d9device){
		pipeL3Set(D3DRS_SEPARATEALPHABLENDENABLE, g_coronaPreSepAlpha);
		pipeL3Set(D3DRS_COLORWRITEENABLE, g_coronaPreColorWrite);
	}
}

// ---- frame-boundary close ----
static void
coronaRestoreBlendClose(void)
{
	if(!g_coronaPreValid)
		return;
	DWORD canonBlend = stateProfileValue(SP_Faded, SC_BlendEnable);
	DWORD canonSrc   = stateProfileValue(SP_Faded, SC_SrcBlend);
	DWORD canonDst   = stateProfileValue(SP_Faded, SC_DestBlend);
	DWORD canonOp    = stateProfileValue(SP_Faded, SC_BlendOp);
	// ALPHABLENDENABLE: park FALSE -> canonical.
	coronaParkSet(D3DRS_ALPHABLENDENABLE, rwRENDERSTATEVERTEXALPHAENABLE,
		FALSE, TRUE, FALSE, canonBlend);
	// SRCBLEND / DESTBLEND: park ZERO (guaranteed different) -> canonical.
	coronaParkSet(D3DRS_SRCBLEND, rwRENDERSTATESRCBLEND,
		coronaRwBlendFromD3D(D3DBLEND_ZERO), coronaRwBlendFromD3D(canonSrc),
		D3DBLEND_ZERO, canonSrc);
	coronaParkSet(D3DRS_DESTBLEND, rwRENDERSTATEDESTBLEND,
		coronaRwBlendFromD3D(D3DBLEND_ZERO), coronaRwBlendFromD3D(canonDst),
		D3DBLEND_ZERO, canonDst);
	// BLENDOP: no rw twin - L2 park -> target, then raw L3.
	pipeL2ParkSet(D3DRS_BLENDOP, D3DBLENDOP_REVSUBTRACT, canonOp);
	pipeL3Set(D3DRS_BLENDOP, canonOp);
}

static void
coronaRestoreDepthClose(void)
{
	// Complete the depth contract on EVERY close, capture or not: the
	// effects-exit close consumes the snapshot, so the LAST close before the
	// 2D/HUD tail runs with g_coronaPreValid already FALSE - it must not
	// return before the repair.
	spriteEnforceDepthContract("CoronaWindow_Close");
	coronaDepthExitReceipt("CoronaWindow_Close", false);
	if(!g_coronaPreValid)
		return;
	DWORD preZw  = g_coronaPreZWrite ? (DWORD)TRUE : (DWORD)FALSE;
#if CORONA_HAS_ZSTATE
	// ZWRITEENABLE: replay the captured value; the module owns the device set
	// (pipeL3Set, write-on-diff) and its own receipt.
	ZState_ForceZWrite((BOOL)preZw, "CoronaWindow_Close");
#else
	// ZWRITEENABLE: park the boolean inverse, then replay the captured value
	// through the shared helper (cross-layer heal + L1/L2/L3).
	DWORD parkZw = preZw ? (DWORD)FALSE : (DWORD)TRUE;
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)parkZw);
	RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, parkZw);
	spriteRestoreZWrite(preZw, s_coronaPreZWriteDrv, s_coronaPreZWriteRw);
#endif
}

static void
coronaRestoreAlphaTestClose(void)
{
	if(!g_coronaPreValid)
		return;
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)g_coronaPreFuncRw);
	RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)g_coronaPreRefRw);
	RwD3D9SetRenderState(D3DRS_ALPHAFUNC, g_coronaPreFuncDev);
	RwD3D9SetRenderState(D3DRS_ALPHAREF, g_coronaPreRefDev);
	pipeL3Set(D3DRS_ALPHAFUNC, g_coronaPreFuncDev);
	pipeL3Set(D3DRS_ALPHAREF, g_coronaPreRefDev);
	// ALPHATESTENABLE: captured at entry and restored at exit; replayed here
	// too so a close that lands without a completed exit cannot latch the
	// body's alpha-test enable (the frame boundary is the last net).
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, s_coronaPreAtestDev);
	pipeL3Set(D3DRS_ALPHATESTENABLE, s_coronaPreAtestDev);
}

// One row per family; the SAME row is the only way a state enters or leaves
// the window snapshot. capture/restoreExit/restoreClose are never NULL, but
// the loops still test them so a future row can opt out explicitly.
struct CoronaWinFamily {
	void (*capture)(void);
	void (*restoreExit)(void);
	void (*restoreClose)(void);
};
static const CoronaWinFamily s_coronaWinFamily[] = {
	{ coronaCaptureBlendState,     coronaRestoreBlendExit,     coronaRestoreBlendClose     },
	{ coronaCaptureDepthState,     coronaRestoreDepthExit,     coronaRestoreDepthClose     },
	{ coronaCaptureAlphaTestState, coronaRestoreAlphaTestExit, coronaRestoreAlphaTestClose },
	{ coronaCaptureRawState,       coronaRestoreRawExit,       coronaRestoreRawExit        },
};
#define CORONA_WIN_FAMILIES (sizeof(s_coronaWinFamily) / sizeof(s_coronaWinFamily[0]))

// ---------------------------------------------------------------------------
// Camera net at the frame boundary - the state-integrity half of the window.
// The effects phase this window spans (CCoronas / CPointLights / the sprite
// flushes, plus the whole postfx chain that follows them inside RenderEffects)
// can begin a 2D/ortho camera and never end it. Left current, every later 3D
// draw composes its WVP against that projection ([CamSwap] type=2 followed by
// [WVP] ortho projection repaired). Repair rule, deliberately ONE-directional:
//   * only move the current camera BACK to the 3D scene camera - re-beginning
//     a foreign camera would break whatever 3D pass is running;
//   * the snapshot's scene camera must still be the live authority (a
//     reflection/capture swap during the window invalidates it -> no restore);
//   * the begin happened inside this window, so ending the camera that is
//     current now is its balanced pair. A NULL curCamera (EndUpdate without a
//     matching begin) needs no end - only the re-begin.
// POD-only body (pointers + int): no C++ objects, no allocation.
// ---------------------------------------------------------------------------
static void
coronaWindowCameraRestore(void)
{
	if(!s_coronaWinCamValid)
		return;
	RwCamera *was = s_coronaWinCurCam;
	RwCamera *scene = Scene.camera;
	RwCamera *now = (RwCamera*)RWSRCGLOBAL(curCamera);
	RwCamera *want = was ? was : scene;
	int restored = 0;
	if(now != want && want && want == scene && want == s_coronaWinSceneCam){
		if(now)
			RwCameraEndUpdate(now);
		restored = RwCameraBeginUpdate(want) ? 1 : 0;
	}
	if(now != was && dbglog_throttle("corona_cam"))
		dbglog("[CoronaCam] was=%p now=%p restored=%d", (void*)was, (void*)now,
		       restored);
	s_coronaWinCurCam = NULL;
	s_coronaWinSceneCam = NULL;
	s_coronaWinCamValid = false;
}

// ===========================================================================
// Window lifecycle
// ===========================================================================
// SAFETY-CLEAR (stuck-flag guard) + ARM. Expires ANY window that never
// reached a flush - e.g. the previous frame's producer faulted (bodyDone
// unset) or no sprite consumer flushed since. Plain POD writes on the render
// thread; no flush draw can interleave here.
void
CoronaWindow_Open(void)
{
	// No clear-then-set on g_inCoronasRender: both writes are on the render
	// thread with nothing in between, so the clear is a dead store. Only the
	// final values matter: body-done disarmed, window armed.
	g_coronaBodyDone = false;
	g_inCoronasRender = true;
	// Camera snapshot: the FIRST open of the frame wins - a nested
	// CPointLights open must not overwrite the frame's entry state. Consumed
	// by CoronaWindow_Close (coronaWindowCameraRestore).
	if(!s_coronaWinCamValid){
		s_coronaWinSceneCam = Scene.camera;
		s_coronaWinCurCam = (RwCamera*)RWSRCGLOBAL(curCamera);
		s_coronaWinCamValid = true;
	}
}

// Frame-boundary safety close. SilentPatchSA defers the corona batch past
// CCoronas::Render's return, so a window can legitimately outlive the hook.
// Any window still open at a frame boundary is stale (the deferred flush
// never came) and would shield unrelated sprites next frame. Hard-clear the
// flags and, when the entry capture ran, put the pre-window ALPHAFUNC/
// ALPHAREF back through L1+L2+L3. The BLEND block is NOT replayed from the
// capture: it is pinned to the canonical world normal-alpha state, because
// the entry capture can itself be a REPLACE (blend=0) snapshot and replaying
// it re-installs the black-quad signature.
void
CoronaWindow_Close(void)
{
	// Frame boundary. Producer depths are manager-owned now (SPRITE_WIN_*):
	// a value still set HERE is a leak (faulted or skipped body), never a
	// nesting witness - the only caller is the RenderEffects exit, after every
	// body returned. The frame net below (SpriteWindow_FrameClose) is the ONE
	// force-release; the mirror booleans are re-derived below so the shared
	// flags cannot stay latched across frames. SPRITE_WIN_CORONAS is tracked
	// here like POINTLIGHTS (one level per producer body), so the mirror is
	// derived from the manager depth after the frame net.
	g_coronaBodyDone = false;
	// Re-arm the [ConeReceipt] latch: this is the frame boundary, so the next
	// cone draw is the first of the next frame.
	s_coneReceiptDone = false;
	// A FLUSH capture still open at the frame boundary is a LEAK, never a
	// live bracket: both hook pairs (0x70CF20 draw sites and 0x701FE9) close
	// synchronously in __finally and Capture/Close are same-invocation. Left
	// un-released, its geometry AddRef pair is unreachable (no outer close
	// will ever arrive) and every later Capture/Close pair balances AROUND
	// the leaked level, so the latch can never return to 0 across frames.
	// Release the snapshot's geometry refs + camera snapshot FIRST, then the
	// frame net zeroes EVERY counter (same policy as the flush kind's row in
	// docs/reports/sprite-windows-unified.md: force-release + geometry
	// Release).
	const int leakedFlushDepth = SpriteWindow_Depth(SPRITE_WIN_FLUSH);
	if(leakedFlushDepth > 0){
		if(dbglog_first("corona_frameclose_flush"))
			dbglog("[CoronaExit] frame-boundary close: leaked flush capture "
			       "(flush=%d) - releasing snapshot geometry refs and "
			       "force-closing all window counters", leakedFlushDepth);
		SpriteFlushShield_ReleaseLeakedCapture();
	}
	if(g_inPointLightsRender || SpriteWindow_IsOpen(SPRITE_WIN_POINTLIGHTS)){
		if(dbglog_first("corona_close_stuck_pl"))
			dbglog("[CoronaExit] frame-boundary close: stuck point-light window "
			       "(flag=%d depth=%d) - force-released by the frame net",
			       g_inPointLightsRender?1:0,
			       SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS));
	}
	g_inPointLightsRender = false;
	// Cloud producer window: body-scoped in main.cpp's CClouds hygiene. The
	// manager depth is force-released by the frame net; the mirror is cleared
	// here regardless so it cannot stay latched across frames.
	g_inCloudsRender = false;
	// Every family captured at the CCoronas entry is repaired here through
	// the SAME table the entry/exit use. Per-family policy is documented at
	// the table: the depth contract runs even without a capture; the blend
	// family is pinned canonical (never replayed - the capture can be a
	// REPLACE snapshot); ZWRITEENABLE and the alpha-test/raw families replay
	// the capture.
	// P4 fault containment: the WHOLE state section (timeline reads, the
	// per-family restore loop, the snapshot disarm and the camera net) sits
	// in one fence so a device/camera fault can never skip the frame net
	// below - SpriteWindow_FrameClose is the ONE leak policy for every
	// producer window, and a close that died before it ran would leave
	// windows open across frames (shielding the HUD / next-frame sprites).
	// The handler re-arms the disarms the faulted section may not have
	// reached; everything is POD state in this TU.
	__try{
		coronaZTimeline("close_before_restore", true);
		if(!lf_win()){
			// W2: legacyFaithful skips the canonical close replay; flag clears,
			// camera restore and the frame net below stay (crash guards, §4).
			for(size_t i = 0; i < CORONA_WIN_FAMILIES; i++)
				if(s_coronaWinFamily[i].restoreClose)
					s_coronaWinFamily[i].restoreClose();
		}
		coronaZTimeline("close_after_restore", true);
		// End of the instrumented frame: disarm (the timeline is one frame only).
		s_zTimelineArmed = false;
		s_zTimelineDone = true;
		if(g_coronaPreValid && dbglog_first("corona_window_close"))
			dbglog("[CoronaExit] frame-boundary close: canonical-blend restore "
			       "(captured blend=%d src=%d dst=%d op=%d -> forced blend=1 "
			       "src=SRCALPHA(5) dst=INVSRCALPHA(6) op=ADD; zwrite=%d captured)",
			       (int)g_coronaPreBlend, (int)g_coronaPreSrcBlend,
			       (int)g_coronaPreDstBlend, (int)g_coronaPreBlendOp,
			       (int)(g_coronaPreZWrite ? TRUE : FALSE));
		// Snapshot consumed: the next corona window captures afresh at its entry
		// hook. Without this the FIRST-EVER snapshot would be replayed at every
		// frame boundary, overwriting pipeApplyWorldBaseline.
		g_coronaPreValid = false;
		// Camera net LAST among the state writers: BeginUpdate leaves the
		// camera's own projection/view driver state authoritative, so nothing
		// above may undo it. No-op when no producer window opened this frame.
		coronaWindowCameraRestore();
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// close containment: re-run every disarm the fault may have skipped
		// so no stale snapshot / timeline / camera latch survives the frame.
		s_zTimelineArmed = false;
		s_zTimelineDone = true;
		g_coronaPreValid = false;
		s_coronaWinCurCam = NULL;
		s_coronaWinSceneCam = NULL;
		s_coronaWinCamValid = false;
		if(dbglog_throttle("corona_close_fault"))
			dbglog("[CoronaExit] frame-boundary close FAULT code=0x%08X - "
			       "disarms re-run, camera net dropped, frame net still runs",
			       GetExceptionCode());
	}
	// Unified sprite-window frame net - the ONE leak policy for the migrated
	// producer kinds. Truly LAST and counter-only (no D3D state), so it cannot
	// undo the camera net above. Any leaked FLUSH capture was already drained
	// and its geometry refs released above, so the net always runs and every
	// counter is back at 0 for the next frame.
	SpriteWindow_FrameClose();
	// Mirror derived from the manager depth AFTER the frame net (never
	// hand-cleared by the producers): with the net run, this is FALSE unless
	// a producer re-opened between the net and here (none can on this thread).
	g_inCoronasRender = SpriteWindow_IsOpen(SPRITE_WIN_CORONAS);
}

// ===========================================================================
// CCoronas::Render (0x6FAEC0) entry blend shield + exit probe
// ===========================================================================
// Black-quad symptom: every light sprite/corona draws as a BLACK QUAD - the
// signature of coronas blending with normal alpha (SRCALPHA/INVSRCALPHA)
// instead of vanilla additive (ONE/ONE): the glow texture's RGB=0 background
// must add nothing, while a 5/6 pair writes the opaque-alpha black surround.
//
// The entry point is hooked through a 20-byte trampoline: the stolen prologue
// (sub esp,0xB8 / mov eax,[0xC1703C] / mov ecx,[eax+0x60] / mov eax,[ecx+0xC] /
// mov ecx,[ecx+0x10] - all position-independent, verified against the 1.0 US
// exe) runs from an RWX copy and jmps back to 0x6FAED4, so the original body's
// ret lands back in this hook.
void (*CCoronas__Render_trampoline)(void);
void
CCoronas__Render_blendprobe_hook(void)
{
	// The window snapshot is file-scope (g_coronaPre* + the s_coronaPre*
	// legs) because the exit restore and the frame-boundary close consume it.
	// Two SEH fences: the first wraps shield + trampoline + probe, the second
	// wraps ONLY the exit restore - a fault inside the first (e.g. the
	// trampoline) is swallowed there and can no longer skip the restore.
	CoronaWindow_Open();
	// CCoronas window, depth-counted: one level per producer body - the same
	// pairing as the CPointLights body (coronaShield.cpp), so the deferred
	// CCoronas tail flush (0x6FB621) evaluates the flush-boundary additive
	// re-assert predicate with SPRITE_WIN_CORONAS open. The level is NOT
	// closed at this exit: SilentPatchSA defers the batch past the return, so
	// the flush-lane hand-off (spriteWindowCloseResync, armed by
	// g_coronaBodyDone) consumes ONE level and the frame net is the leak
	// policy. Mirror derived from the manager depth, never hand-set.
	SpriteWindow_Open(SPRITE_WIN_CORONAS);
	g_inCoronasRender = SpriteWindow_IsOpen(SPRITE_WIN_CORONAS);
	coronaZTimelineArm();
	coronaZTimeline("corona_enter", true);
	// Nesting guard (local decision, same idiom as the point-light body
	// hook's local snapshot/bodyOwned pair): a re-entered CCoronas::Render must
	// NOT overwrite the outer window's snapshot - the outer exit restore and
	// the frame-boundary close still replay it. A valid snapshot already
	// means an outer window owns the g_coronaPre* globals.
	const bool captureOwned = !g_coronaPreValid;
	// W2: legacyFaithful skips the entry capture/pins (vanilla's own entry
	// block at 0x6FAEF6 stands); window bookkeeping stays live (§4).
	if(lf_win()){
		static bool s_lfWinLogged = false;
		if(!s_lfWinLogged){
			s_lfWinLogged = true;
			dbglog("[LegacyFaithful] windows gates active (W2/W4-W6/W8/W9/W11-W14: state replay/pins skipped, window bookkeeping kept)");
		}
	}
	__try{
		if(d3d9device && captureOwned && !lf_win()){
			// ONE capture pass over the family table (the same table the
			// exit and the frame-boundary close restore from). A failed
			// GetRenderState keeps the canonical seed (coronaGetRS) instead
			// of leaving 0, which would replay as FALSE at the exit restore
			// (blend off / alpha test off).
			g_coronaPreValid = false;	// a fault mid-capture must never leave a stale snapshot valid
			for(size_t i = 0; i < CORONA_WIN_FAMILIES; i++)
				if(s_coronaWinFamily[i].capture)
					s_coronaWinFamily[i].capture();
			g_coronaPreValid = true;
			// Broken normal-alpha signature: blend live with
			// DESTBLEND=INVSRCALPHA, or blend disabled entirely.
			// Already-additive (dst=ONE) is left untouched.
			DWORD broken = g_coronaPreBlend ?
				(g_coronaPreDstBlend == (DWORD)D3DBLEND_INVSRCALPHA) : TRUE;
			// ZTEST target from the coronaZtest config (clamped [-1..1] at
			// INI load): 0 = PS2 (z-test off), 1/-1 = PC vanilla (on).
			int ztTarget = (config && config->coronaZtest == 0) ? FALSE : TRUE;
			int ztestDrift = ((int)s_coronaPreZEnableDev != ztTarget);
			// NORMALIZE (always): blend-op only. ALPHAFUNC/ALPHAREF/
			// SEPARATEALPHABLENDENABLE/COLORWRITEENABLE moved to
			// coronaDrawRawShield (per draw, restored at exit). BLENDOP has no
			// rw render state, so it rides L2+L3; the additive blend FACTORS
			// are not touched here.
			RwD3D9SetRenderState(D3DRS_BLENDOP, stateProfileValue(SP_AdditiveGlow, SC_BlendOp));
			pipeL3Set(D3DRS_BLENDOP, stateProfileValue(SP_AdditiveGlow, SC_BlendOp));
			if(broken){
				// PARK-AND-SET through all three layers so a cache-hit skip
				// cannot leave the device on REPLACE for this body. Values come
				// from the AdditiveGlow profile.
				DWORD addBlend = stateProfileValue(SP_AdditiveGlow, SC_BlendEnable);
				DWORD addSrc   = stateProfileValue(SP_AdditiveGlow, SC_SrcBlend);
				DWORD addDst   = stateProfileValue(SP_AdditiveGlow, SC_DestBlend);
				DWORD addZw    = stateProfileValue(SP_AdditiveGlow, SC_ZWrite);
				pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, addBlend ? FALSE : TRUE);
				pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, addBlend);
				pipeDeviceStateSet(D3DRS_SRCBLEND,
					addSrc == (DWORD)D3DBLEND_INVSRCALPHA ? (DWORD)D3DBLEND_ZERO
					                                     : (DWORD)D3DBLEND_INVSRCALPHA);
				pipeDeviceStateSet(D3DRS_SRCBLEND, addSrc);
				pipeDeviceStateSet(D3DRS_DESTBLEND,
					addDst == (DWORD)D3DBLEND_ZERO ? (DWORD)D3DBLEND_ONE
					                               : (DWORD)D3DBLEND_ZERO);
				pipeDeviceStateSet(D3DRS_DESTBLEND, addDst);
#if CORONA_HAS_ZSTATE
				// Additive ZWRITE: module-owned (pipeL3Set, write-on-diff).
				// The old park transient has no ZState twin; no draw sits
				// between the writes, so the pin alone is the contract.
				ZState_ForceZWrite((BOOL)addZw, "CCoronas_entry");
#else
				pipeDeviceStateSet(D3DRS_ZWRITEENABLE, addZw ? FALSE : TRUE);
				pipeDeviceStateSet(D3DRS_ZWRITEENABLE, addZw);
#endif
				// Depth contract: the "additive drift" log used to print ztest
				// as "0->1" without enforcing it. When the corona z-test is
				// enabled (PC vanilla), pin ZENABLE/ZFUNC at entry so a
				// screen-space block (zen=0/zf=ALWAYS) cannot leak into the
				// corona body before per-draw shields run. Respect PS2 mode
				// (coronaZtest==0) and legacyFaithful (handled inside helper).
				if(ztTarget != FALSE)
					coronaForceDepthTest("CCoronas_entry");
				if(dbglog_first("corona_shield_first") || dbglog_throttle("corona_shield"))
					dbglog("[CoronaShield] additive drift (forced), was src=%d dst=%d blend=%d op=%d zw=%d atest=%d ztest=%d->%d enforced=%d",
					       (int)g_coronaPreSrcBlend, (int)g_coronaPreDstBlend,
					       (int)g_coronaPreBlend, (int)g_coronaPreBlendOp,
					       (int)g_coronaPreZWrite, (int)s_coronaPreAtestDev,
					       (int)s_coronaPreZEnableDev, ztTarget, (ztTarget != FALSE) ? 1 : 0);
			}else if(ztestDrift){
				if(ztTarget != FALSE){
					// Depth-only drift: blend was already additive but depth
					// test was disabled/wrong (screen-space leak). Enforce the
					// canonical depth contract; this is the provable fix for
					// coronas drawing through buildings when no blend drift is
					// present to take the broken branch.
					coronaForceDepthTest("CCoronas_entry_depth");
					if(dbglog_throttle("corona_ztest"))
						dbglog("[CoronaZ] ztest drift repaired target=%d was=%d (coronaZtest=%d)",
						       ztTarget, (int)s_coronaPreZEnableDev, config ? config->coronaZtest : -99);
				}else if(dbglog_throttle("corona_ztest")){
					// PS2 mode (coronaZtest==0): drift is expected/desired.
					dbglog("[CoronaZ] ztest drift (PS2 mode, not forced) target=%d was=%d (coronaZtest=%d)",
					       ztTarget, (int)s_coronaPreZEnableDev, config ? config->coronaZtest : -99);
				}
			}
		}
		coronaZTimeline("corona_after_capture", true);
		if(CCoronas__Render_trampoline)
			CCoronas__Render_trampoline();
		coronaZTimeline("corona_after_body", true);
		// Body complete - arm the flush hook's window-close. Left FALSE if the
		// trampoline faulted, so a fault path still closes the window at the
		// next flush (POD write, SEH-safe).
		g_coronaBodyDone = true;
		// Probe AFTER orig: this is the state the corona quads actually drew
		// with (vanilla sets its blend right before drawing).
		if(d3d9device){
			DWORD blendEn = coronaGetRS(D3DRS_ALPHABLENDENABLE, TRUE);
			DWORD srcB = coronaGetRS(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
			DWORD dstB = coronaGetRS(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
			if(dbglog_throttle("corona_probe2"))
				dbglog("[CoronaBlend] dev blend=%d src=%d dst=%d (D3DBLEND: 1=ZERO 2=ONE 4=INVSRCALPHA 5=SRCALPHA 6=INVSRCALPHA; REPLACE = src=ONE dst=ZERO blend=0)",
					(int)blendEn, (int)srcB, (int)dstB);
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// shield + trampoline + read-only probe diagnostics - never propagate
		// a fault into the corona render path. The exit restore below sits in
		// its OWN fence, so a fault here still runs it.
	}
	__try{
		// EXIT RESTORE: vanilla CCoronas::Render exits restoring NOTHING - it
		// leaves the corona additive block (ONE/ONE + VERTEXALPHA TRUE +
		// ZWRITE FALSE) live in every layer, and the next consumer without an
		// entry contract of its own drew with it. Mirror the restore vanilla
		// CCoronas::RenderReflections performs: canonical normal-alpha +
		// depth-on + blend-op ADD + alpha-test back to the pre-hook value,
		// through L1 (rw cache) + L2 (driver cache). The blend family is ALSO
		// pinned raw on L3: relying on the L2 set alone fails when applied[]
		// ALREADY holds the canonical values - pending[] == applied[], the
		// flush value-compares into a no-op, and the additive ONE/ONE
		// survives on L3 under caches claiming blend-off. ALPHATESTENABLE has
		// no rw twin, so it takes the same L2 + raw L3 treatment.
		{
			static bool coronaExitLogged = false;	// zero-init POD
			// ONE restore pass over the family table - the same rows that
			// captured at entry, so nothing can be repaired here that was
			// never captured (and nothing captured can be missed here).
			coronaZTimeline("corona_exit_before_restore", true);
			if(!lf_win()){
				// W2: legacyFaithful leaves vanilla's additive ONE/ONE +
				// ZWRITE-off + fog-on exit leak untouched.
				for(size_t i = 0; i < CORONA_WIN_FAMILIES; i++)
					if(s_coronaWinFamily[i].restoreExit)
						s_coronaWinFamily[i].restoreExit();
			}
			coronaZTimeline("corona_exit_after_restore", true);
			// One-shot, UNTHROTTLED: the first [CoronaExit] of the run must
			// always be visible.
			if(!lf_win() && !coronaExitLogged){
				coronaExitLogged = true;
				dbglog("[CoronaExit] restored normal-alpha "
				       "(src=SRCALPHA dst=INVSRCALPHA op=ADD zwrite=1 "
				       "ztest=1 zfunc=LESSEQUAL) + pre-window blend=%d vtxalpha=%d src=%d "
				       "dst=%d op=%d zw=%d ztest=%d zfunc=%d atest=%d fn=%d ref=%d "
				       "sepA=%u cwr=0x%X after CCoronas::Render",
				       (int)g_coronaPreBlend,
				       (int)(g_coronaPreBlend ? (DWORD)TRUE : (DWORD)FALSE),
				       (int)g_coronaPreSrcBlend, (int)g_coronaPreDstBlend,
				       (int)g_coronaPreBlendOp, (int)g_coronaPreZWrite,
				       (int)s_coronaPreZEnableDev, (int)s_coronaPreZFuncDev,
				       (int)s_coronaPreAtestDev, (int)g_coronaPreFuncRw,
				       (int)g_coronaPreRefRw,
				       (unsigned)g_coronaPreSepAlpha,
				       (unsigned)g_coronaPreColorWrite);
			}
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// exit-restore containment - the restore is best-effort; a fault
		// inside it must not propagate into the corona render path either.
	}
	// NOTE: g_inCoronasRender and the SPRITE_WIN_CORONAS level are
	// deliberately NOT closed at this exit. With SilentPatchSA loaded the
	// corona batch is flushed AFTER this function returns, so the window must
	// survive the return. The flush hook consumes the manager level ONLY at a
	// flush that actually draws a non-empty buffered batch (spriteBatch > 0;
	// spriteWindowCloseResync(spriteBatch > 0), g_coronaBodyDone) and
	// re-derives the mirror. An empty flush or the post-drain second draw site
	// (0x70CF9B) leaves the level open so the deferred batch flush still sees
	// SPRITE_WIN_CORONAS open and gets the additive re-assert. The frame net
	// (SpriteWindow_FrameClose) stays the last-resort leak policy for a level
	// that never reaches any batch flush - it is not moved past the frame
	// boundary because a window left open across frames would shield the HUD
	// / next-frame sprites.
}
