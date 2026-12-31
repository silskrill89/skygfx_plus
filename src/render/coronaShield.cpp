#include "coronaShield.h"
#include "corona_internal.h"
#include "spriteWindow.h"
#include "spriteFlushShield.h"
#include "statecontract.h"
#include "main_exports.h"
#include <injector\hooking.hpp>
#include <excpt.h>
#include <string.h>

// legacyFaithful (docs/reports/legacy-faithful-plan.md §2.4, W4/W5/W6):
// skip the superset entry pins, the pre-body snapshot replay and the added
// depth-contract repairs; vanilla's own 0x7002E7 entry block and its leak
// stand. Window flags / depth bookkeeping stay live (§4).
static inline bool lf_win(void)
{
	return config != NULL && config->legacyFaithful != 0;
}


// ===========================================================================
// Window flags (POD, render thread only)
// ===========================================================================
bool g_inCoronasRender = false;   // SHARED: read by effectsForceAlphaBlock
bool g_inCloudsRender = false;    // SHARED: derived mirror of SPRITE_WIN_CLOUDS
bool g_inPointLightsRender = false;	// SHARED: body-scoped mirror of SPRITE_WIN_POINTLIGHTS
bool g_coronaBodyDone = false;
// The CClouds / CPointLights / CCoronas producer depths are owned by the
// unified sprite-window manager (spriteWindow.h, SPRITE_WIN_CLOUDS /
// SPRITE_WIN_POINTLIGHTS / SPRITE_WIN_CORONAS): the hand-rolled
// s_cloudsWindowDepth / s_pointLightWindowDepth witnesses are gone. The g_in*
// booleans stay as the shared mirrors the other TUs read (main.cpp,
// spriteFlushShield.cpp) and are re-derived from the manager depth at their
// writers - never hand-cleared.
//
// SPRITE_WIN_CORONAS pairing: BOTH producer entries open one level per body -
// the CCoronas::Render entry hook (corona_window.cpp) and the CPointLights
// body below - so the deferred CCoronas tail flush (0x6FB621) evaluates the
// flush-boundary additive re-assert predicate with CORONAS open. The flush
// lane's window-close hand-off (spriteWindowCloseResync, spriteFlushShield.cpp)
// consumes ONE level when it takes the body-done arm, and the frame net
// (SpriteWindow_FrameClose, called from CoronaWindow_Close) force-releases a
// window that never reached a flush. The mirror keeps the deferred-batch
// window alive past the body return; it is re-derived from the depth at each
// writer and after the frame net, never hand-cleared.
// Per-frame latch for the [ConeReceipt] line at the unwrapped cone draw
// (0x700817): one receipt per frame, re-armed at the frame boundary in
// CoronaWindow_Close (runs at every RenderEffects exit). Bounded by
// construction - the latch, not a throttle, is what caps the volume.
bool s_coneReceiptDone = false;
// ZFUNC inherited at the OUTERMOST CPointLights body entry, captured BEFORE
// any force of this module. The 0x700817 cone/pool site restores it per draw:
// the pool is a flat ground-projected quad and keeps vanilla's compare (the
// full per-site policy, and why no z bias, is documented in the block before
// the cone receipt below).
DWORD s_poolInheritedZf = (DWORD)D3DCMP_LESSEQUAL;
// Pre-window state captured at the CCoronas hook entry. func/ref are captured
// on both layers (rw cache + device); the raw-only states have no rw twin, so
// the device value is their only snapshot.
bool  g_coronaPreValid = false;
int   g_coronaPreFuncRw = rwALPHATESTFUNCTIONGREATEREQUAL;
int   g_coronaPreRefRw = 0;
DWORD g_coronaPreFuncDev = (DWORD)D3DCMP_GREATEREQUAL;
DWORD g_coronaPreRefDev = 0;
DWORD g_coronaPreSepAlpha = 0;
DWORD g_coronaPreColorWrite = 0xF;
DWORD g_coronaPreBlend = TRUE;
DWORD g_coronaPreSrcBlend = (DWORD)D3DBLEND_SRCALPHA;
DWORD g_coronaPreDstBlend = (DWORD)D3DBLEND_INVSRCALPHA;
DWORD g_coronaPreBlendOp = (DWORD)D3DBLENDOP_ADD;
DWORD g_coronaPreZWrite = TRUE;
// Per-layer ZWRITE snapshot captured at the same entry, consumed by
// CoronaWindow_Close's spriteRestoreZWrite replay. g_coronaPreZWrite is the L3
// (device) leg; these are its L2 (RW driver cache) and L1 (rw cache) twins.
// Passing the device value three times made the helper's cross-layer heal
// (rw && drv && !dev) structurally dead - these are the real values. File-local:
// the flush lane only reads the device leg through the header.
DWORD    s_coronaPreZWriteDrv = TRUE;	// L2
RwUInt32 s_coronaPreZWriteRw  = TRUE;	// L1
// Pre-window ZTEST snapshot, captured at the same entry. Like the BLEND family
// (g_coronaPreBlend & co.) it is captured for diagnostics/validity, while the
// exit/close RESTORE is the canonical depth contract (ZENABLE=TRUE,
// ZFUNC=LESSEQUAL) enforced by spriteEnforceDepthContract - never a replay of
// the capture, which could itself be a screen-space ZENABLE=FALSE/ALWAYS block.
// ZENABLE's rw twin is rwRENDERSTATEZTESTENABLE; ZFUNC has no rw twin.
DWORD s_coronaPreZEnableDev = TRUE;			// L3
DWORD s_coronaPreZFuncDev   = (DWORD)D3DCMP_LESSEQUAL;	// L3 (no rw twin)
// ALPHATESTENABLE snapshot (no rw twin), captured at the same entry. It used
// to be a hook local, so CoronaWindow_Close could not replay it; it is
// file-scope now because the exit AND the frame-boundary close both restore it.
DWORD s_coronaPreAtestDev = TRUE;			// L3 (no rw twin)

// ===========================================================================
// CPointLights::Render (0x7002D0) shield hook
// ===========================================================================
// CPointLights::Render draws the street-lamp FOG CONES + warm glow dots
// through the SAME buffered sprite flush 0x70CF20 the corona batch rides.
// Re-arm the SAME window here: every CPointLights flush is then inside the
// shield. Its tail flush (0x700BCD routes through 0x70CF20) fires DURING the
// orig call, so g_coronaBodyDone is armed BEFORE the call.
static void (*CPointLights__Render_orig)(void);

// Replay the pre-body snapshot on body exit. Mirrors the CCoronas entry capture
// family (blend enable/src/dst/op, the depth triple, alpha-test/raw states) -
// exactly the states the body-entry additive block below touches. The depth
// family goes through zstate.h (pipeL3Set, write-on-diff): ZWRITE always
// returns to its capture, and ZENABLE/ZFUNC replay only when the captured pair
// is a real 3D depth pair - otherwise the canonical contract is enforced (same
// policy as coronaRestoreDepthExit). The blend family goes through
// coronaParkSet (guaranteed cache transition + raw L3 pin); BLENDOP has no rw
// twin -> L2 park -> target + raw L3.
// POD snapshot of the point-light body's pre-state. A struct (not a growing
// parameter list) so every state the body touches has exactly one capture site
// and one replay site.
struct CoronaPtLightSnapshot {
	DWORD    blend, src, dst, op;
	DWORD    zw, zwDrv;
	RwUInt32 zwRw;
	DWORD    zen, zf;
#if CORONA_HAS_ZSTATE
	ZState   depth;		// ZENABLE / ZFUNC / ZWRITEENABLE (module-owned)
#endif
	DWORD    aFunc, aRef;
	RwUInt32 aFuncRw, aRefRw;
	DWORD    sepAlpha, colorWrite;
};

static void
coronaReplayPointLightSnapshot(const CoronaPtLightSnapshot &pre)
{
	if(!d3d9device)
		return;
	// ALPHABLENDENABLE: park the boolean inverse -> captured.
	DWORD blendTgt = pre.blend ? TRUE : FALSE;
	coronaParkSet(D3DRS_ALPHABLENDENABLE, rwRENDERSTATEVERTEXALPHAENABLE,
		blendTgt ? FALSE : TRUE, blendTgt,
		pre.blend ? FALSE : TRUE, pre.blend);
	// SRCBLEND / DESTBLEND: park a guaranteed-different value -> captured.
	DWORD parkSrc = (pre.src == (DWORD)D3DBLEND_ZERO) ? (DWORD)D3DBLEND_ONE : (DWORD)D3DBLEND_ZERO;
	coronaParkSet(D3DRS_SRCBLEND, rwRENDERSTATESRCBLEND,
		coronaRwBlendFromD3D(parkSrc), coronaRwBlendFromD3D(pre.src),
		parkSrc, pre.src);
	DWORD parkDst = (pre.dst == (DWORD)D3DBLEND_ZERO) ? (DWORD)D3DBLEND_ONE : (DWORD)D3DBLEND_ZERO;
	coronaParkSet(D3DRS_DESTBLEND, rwRENDERSTATEDESTBLEND,
		coronaRwBlendFromD3D(parkDst), coronaRwBlendFromD3D(pre.dst),
		parkDst, pre.dst);
	// BLENDOP: no rw twin -> L2 park -> target, raw L3.
	DWORD parkOp = (pre.op == (DWORD)D3DBLENDOP_ADD) ? (DWORD)D3DBLENDOP_REVSUBTRACT : (DWORD)D3DBLENDOP_ADD;
	pipeL2ParkSet(D3DRS_BLENDOP, parkOp, pre.op);
	pipeL3Set(D3DRS_BLENDOP, pre.op);
#if CORONA_HAS_ZSTATE
	// Depth family: same replay policy as the CCoronas exit
	// (coronaRestoreDepthExit). Only a real 3D depth pair is handed back; a
	// captured ZENABLE=FALSE / ZFUNC=ALWAYS is a screen-space block and
	// replaying it would leave the next consumer - including a
	// SilentPatch-deferred sprite batch that flushes after this body - with
	// dead depth testing (the glow-over-geometry bleed). ZWRITE always
	// returns to its capture (the body forced it off).
	if(pre.depth.zen != 0 && pre.depth.zfunc != (DWORD)D3DCMP_ALWAYS &&
	   pre.depth.zfunc != (DWORD)D3DCMP_NEVER){
		ZState_Restore(&pre.depth, "CPointLights_exit");
	}else{
		ZState_ForceZWrite((BOOL)pre.depth.zwrite, "CPointLights_exit");
		ZState_ForceDepthTest("CPointLights_exit");
		if(dbglog_throttle("corona_pl_exit_depth"))
			dbglog("[CoronaExit] CPointLights_exit: captured depth "
			       "zen=%u zf=%u is not a 3D contract - enforced "
			       "ZTEST=1 ZFUNC=LESSEQUAL (zwrite=%u replayed)",
			       (unsigned)pre.depth.zen, (unsigned)pre.depth.zfunc,
			       (unsigned)pre.depth.zwrite);
	}
#else
	// ZWRITE: captured per-layer replay (heals a cache/device split).
	spriteRestoreZWrite(pre.zw, pre.zwDrv, pre.zwRw);
	// ZENABLE: rw twin -> park-and-set.
	RwUInt32 zenRw = pre.zen ? TRUE : FALSE;
	coronaParkSet(D3DRS_ZENABLE, rwRENDERSTATEZTESTENABLE,
		zenRw ? FALSE : TRUE, zenRw,
		pre.zen ? (DWORD)D3DZB_FALSE : (DWORD)D3DZB_TRUE, pre.zen);
	// ZFUNC: no rw twin -> L2 park -> target, raw L3.
	DWORD parkZf = (pre.zf == (DWORD)D3DCMP_LESSEQUAL) ? (DWORD)D3DCMP_ALWAYS : (DWORD)D3DCMP_LESSEQUAL;
	pipeL2ParkSet(D3DRS_ZFUNC, parkZf, pre.zf);
	pipeL3Set(D3DRS_ZFUNC, pre.zf);
#endif
	// ALPHAFUNC / ALPHAREF: the per-draw shield normalises both (GREATEREQUAL
	// @0), so the body exit must put the pre-body pair back or the next
	// consumer inherits the normalisation. rw twin -> park-and-set + raw L3.
	DWORD parkFunc = (pre.aFunc == (DWORD)D3DCMP_GREATEREQUAL)
		? (DWORD)D3DCMP_ALWAYS : (DWORD)D3DCMP_GREATEREQUAL;
	RwUInt32 rwParkFunc = (pre.aFuncRw == (RwUInt32)rwALPHATESTFUNCTIONGREATEREQUAL)
		? (RwUInt32)rwALPHATESTFUNCTIONALWAYS : (RwUInt32)rwALPHATESTFUNCTIONGREATEREQUAL;
	coronaParkSet(D3DRS_ALPHAFUNC, rwRENDERSTATEALPHATESTFUNCTION,
		rwParkFunc, pre.aFuncRw, parkFunc, pre.aFunc);
	DWORD parkRef = (pre.aRef == 0) ? 0xFF : 0;
	RwUInt32 rwParkRef = (pre.aRefRw == 0) ? 0xFF : 0;
	coronaParkSet(D3DRS_ALPHAREF, rwRENDERSTATEALPHATESTFUNCTIONREF,
		rwParkRef, pre.aRefRw, parkRef, pre.aRef);
	// SEPARATEALPHABLENDENABLE / COLORWRITEENABLE: no rw twin -> L2 park ->
	// target, raw L3 pin.
	DWORD parkSep = (pre.sepAlpha == 0) ? 1 : 0;
	pipeL2ParkSet(D3DRS_SEPARATEALPHABLENDENABLE, parkSep, pre.sepAlpha);
	pipeL3Set(D3DRS_SEPARATEALPHABLENDENABLE, pre.sepAlpha);
	DWORD parkCw = (pre.colorWrite == 0xF) ? 0 : 0xF;
	pipeL2ParkSet(D3DRS_COLORWRITEENABLE, parkCw, pre.colorWrite);
	pipeL3Set(D3DRS_COLORWRITEENABLE, pre.colorWrite);
}

// SEH guard for the body-exit replay. It runs from the body hook's __finally,
// i.e. also while an exception unwinds: an unguarded fault there (device lost
// mid-replay) would terminate the process. Same containment idiom as the
// flush shield's replay, which also runs from a __finally.
static void
coronaReplayPointLightSnapshotGuarded(const CoronaPtLightSnapshot &pre)
{
	__try{
		coronaReplayPointLightSnapshot(pre);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// exit-replay containment - best effort, never propagate.
	}
}

// Reads-only capture of the pre-body snapshot, split out of the body hook so
// the CALL can sit in its own SEH fence (P4 fault-path hardening). Every leg
// is pre-seeded canonical by the caller (the seed block before the hook's
// body), so a fault anywhere inside leaves a SAFE snapshot - unread legs keep
// their seeds - instead of propagating a device fault into
// CPointLights::Render with no exit replay armed. POD in, no allocation,
// single render thread.
static void
coronaCapturePointLightSnapshot(CoronaPtLightSnapshot *pre)
{
	// Capture first (reads only), then apply - so a fault can never leave
	// the device changed without an owning snapshot.
	pre->blend = coronaGetRS(D3DRS_ALPHABLENDENABLE, TRUE);
	pre->src   = coronaGetRS(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
	pre->dst   = coronaGetRS(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
	pre->op    = coronaGetRS(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
#if CORONA_HAS_ZSTATE
	// Depth family: one module capture; the receipt mirrors keep the
	// [PtLightBody] columns unchanged.
	ZState_Save(&pre->depth);
	pre->zw  = pre->depth.zwrite;
	pre->zen = pre->depth.zen;
	pre->zf  = pre->depth.zfunc;
#else
	pre->zw    = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
	pre->zen   = coronaGetRS(D3DRS_ZENABLE, TRUE);
	pre->zf    = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
#endif
	// Per-draw states the shield normalises inside the body: ALPHAFUNC /
	// ALPHAREF / SEPARATEALPHABLENDENABLE / COLORWRITEENABLE. Without them
	// in the snapshot the body exit cannot undo the normalisation.
	pre->aFunc = coronaGetRS(D3DRS_ALPHAFUNC, (DWORD)D3DCMP_GREATEREQUAL);
	pre->aRef  = coronaGetRS(D3DRS_ALPHAREF, 0);
	pre->sepAlpha   = coronaGetRS(D3DRS_SEPARATEALPHABLENDENABLE, 0);
	pre->colorWrite = coronaGetRS(D3DRS_COLORWRITEENABLE, 0xF);
	// ALPHAFUNC / ALPHAREF rw legs (rw twin exists): pre-seed with the
	// device leg, override only by a successful read - same idiom as
	// ZWRITE below.
	pre->aFuncRw = pre->aFunc;
	{
		DWORD v = pre->aFuncRw;
		if(RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, &v))
			pre->aFuncRw = v;
	}
	pre->aRefRw = pre->aRef;
	{
		DWORD v = pre->aRefRw;
		if(RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, &v))
			pre->aRefRw = v;
	}
#if !CORONA_HAS_ZSTATE
	// ZWRITE per-layer capture, same idiom as the CCoronas entry:
	// L2 has no error channel (pre-seed with the device value), L1 is
	// overridden only by a successful read. Only the local 3-layer
	// replay needs the cache legs; the module restore is device-authoritative.
	pre->zwDrv = pre->zw;
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &pre->zwDrv);
	pre->zwRw = (RwUInt32)(pre->zw ? TRUE : FALSE);
	{
		RwUInt32 v = pre->zwRw;
		if(RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &v))
			pre->zwRw = v ? TRUE : FALSE;
	}
#endif
}

// ===========================================================================
// [PtLightDiag] bounded read-only body receipt
// ===========================================================================
// The Dec 22-23 logs showed [PtLightBody]/[PtLightWin] firing every frame but
// ZERO cone/glow draw receipts ([ConeReceipt]/[HaloDraw]/[CoronaDraw]/
// [CoronaDrawPost]/[PtLightCol]) because CPointLights::Render's loop issued no
// 0x700817/0x700B6B call at all in those sessions (in-game time 6:30-10:16,
// registry empty/skipped). This line names which gate is responsible before
// the body runs, so a capture never has to infer it from silence:
//   n       = *(int*)0xC3F0D0 CPointLights::NumOfLights (cap 32; -1/-2 read fail)
//   cutscene= *(byte*)0xB5F851 CCutsceneMgr::ms_running (body returns at 0x7002E1)
//   fog1/2  = entries with fogType 1/2 (the loop only enters for these)
//   cone    = fogType 1 & type 1 (the 0x700817 branch)
//   glow    = remaining fogType 1/2 entries (the 0x700B6B branch)
//   win     = producer window flags + depths.
// Read-only, SEH-guarded, own 2 s throttle tag; no state is written.
static void
coronaPtLightDiagReceipt(const char *where)
{
	if(!dbglog_throttle("ptlight_diag"))
		return;
	int n = -1, fog1 = -1, fog2 = -1, cone = -1, glow = -1;
	DWORD cutscene = 0xFFFFFFFFu;
	__try{
		n = *(const int *)0xC3F0D0;
		if(n < 0 || n > 32)
			n = -1;
		cutscene = (DWORD)*(const unsigned char *)0xB5F851;
		int f1 = 0, f2 = 0, c = 0, g = 0;
		if(n > 0){
			const unsigned char *base = (const unsigned char *)0xC3F0E0;
			for(int i = 0; i < n; i++){
				const unsigned char type = base[i * 0x30 + 0x2C];
				const unsigned char fog  = base[i * 0x30 + 0x2D];
				if(fog == 1 || fog == 2){
					if(fog == 1) f1++; else f2++;
					if(fog == 1 && type == 1) c++; else g++;
				}
			}
		}
		fog1 = f1; fog2 = f2; cone = c; glow = g;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		n = -2; cutscene = 0xFFFFFFFFu;
		fog1 = fog2 = cone = glow = -2;
	}
	dbglog("[PtLightDiag] %s n=%d cutscene=%u fog1=%d fog2=%d "
	       "coneBranch=%d glowBranch=%d win(corona=%d pl=%d plDepth=%d flush=%d) "
	       "(n=0 -> no point light registered this frame, no 0x700817/0x700B6B "
	       "draw exists to receipt)",
	       where ? where : "?", n, (unsigned)cutscene, fog1, fog2, cone, glow,
	       g_inCoronasRender ? 1 : 0, g_inPointLightsRender ? 1 : 0,
	       SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS),
	       SpriteFlushShield_IsOpen() ? 1 : 0);
}

static void
CPointLights__Render_shield_hook(void)
{
	// Body-entry block: CPointLights::Render draws the street-lamp fog
	// CONES + glow dots. Verified against gta_sa.exe: it calls the sprite
	// primitive 0x70E780 DIRECTLY at 0x700817 (type==1 branch - the fog
	// cone) and at 0x700B6B (types 0/3/4 - the glow dots); only 0x700B6B is
	// extended by the CSprite shield above, so the cone never reaches the
	// per-draw path (the live capture has zero [ConeCol] lines across 10
	// point-light bodies). The cone's own DEPTH policy lives at its intercept
	// (coronaPoolDepthPolicy); this block still owns the additive state for
	// both sites. Apply the SP_AdditiveGlow block through pipeDeviceStateSet (L1+L2+L3,
	// L3 unconditional) plus the canonical depth contract at body entry, and
	// replay the pre-body snapshot at body exit.
	//
	// NO "already open" GUARD: the outer CCoronas window is typically still
	// open here ([PtLightWin] enter corona=1 in every sampled body), and its
	// state is consumed mid-way by the first buffered flush
	// (spriteWindowCloseResync pushes the canonical normal-alpha signature),
	// so an open window never implied "still additive" for the cone. The
	// snapshot below is local, so the exit replay hands the outer window's
	// state back untouched - skipping the block because "the outer window
	// owns it" is exactly how the cone kept drawing unshielded.
	// POD-only snapshot. Deliberately LOCALS, not the g_coronaPre* globals:
	// those are the CCoronas entry capture that CoronaWindow_Close and the
	// CCoronas exit restore still consume - overwriting them here would
	// replay this body's snapshot there. Canonical seeds so a failed read
	// never replays 0.
	CoronaPtLightSnapshot pre;
	pre.blend = TRUE;
	pre.src = (DWORD)D3DBLEND_SRCALPHA;
	pre.dst = (DWORD)D3DBLEND_INVSRCALPHA;
	pre.op = (DWORD)D3DBLENDOP_ADD;
	pre.zw = TRUE;
	pre.zwDrv = TRUE;
	pre.zwRw = TRUE;
	pre.zen = TRUE;
	pre.zf = (DWORD)D3DCMP_LESSEQUAL;
	pre.aFunc = (DWORD)D3DCMP_GREATEREQUAL;
	pre.aRef = 0;
	pre.aFuncRw = (RwUInt32)rwALPHATESTFUNCTIONGREATEREQUAL;
	pre.aRefRw = 0;
	pre.sepAlpha = 0;
	pre.colorWrite = 0xF;
#if CORONA_HAS_ZSTATE
	// ZState family seed: ZState_Save below overwrites these with the live
	// device values (and leaves them at the D3D9 defaults on a failed
	// readback), but a fault BEFORE it ran must never hand the exit replay
	// an uninitialised struct - the seeds are the canonical pair.
	pre.depth.zen = (DWORD)D3DZB_TRUE;
	pre.depth.zfunc = (DWORD)D3DCMP_LESSEQUAL;
	pre.depth.zwrite = (DWORD)TRUE;
#endif
	bool bodyOwned = false;

	// Inherited compare for the 0x700817 cone/pool site: captured at the
	// OUTERMOST body entry, i.e. before this module forces anything on the
	// depth pair (nested bodies only save/restore the outer value). The cone
	// policy restores it per draw - see the block before the cone receipt.
	const DWORD poolInheritedZfAtEntry = s_poolInheritedZf;
	if(!SpriteWindow_IsOpen(SPRITE_WIN_POINTLIGHTS))
		s_poolInheritedZf = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);

	CoronaWindow_Open();
	// CCoronas window, depth-counted: one level per producer body. The close
	// is the flush-lane resync (one level, guarded so a body-done without a
	// tracked open cannot underflow) or the frame net. The shared mirror is
	// re-derived from the depth here and at that close, never hand-cleared -
	// the deferred batch needs the window alive past the body return.
	SpriteWindow_Open(SPRITE_WIN_CORONAS);
	g_inCoronasRender = SpriteWindow_IsOpen(SPRITE_WIN_CORONAS);
	coronaZTimeline("pl_enter", true);
	g_coronaBodyDone = true;	// body START: the tail flush runs inside orig
	// Body-scoped gate leg: spans the WHOLE orig call so every flush that can
	// rasterise cone quads evaluates window=1. The deferred hand-off (keep the
	// leg set past body exit for a SilentPatch-deferred batch) belongs to the
	// flush-hook lane, which owns g_pointLightBodyDone; without that consumer
	// the leg is cleared at body exit here.
	g_inPointLightsRender = true;
	// Depth arm: the shield gate reads SPRITE_WIN_POINTLIGHTS instead of the
	// shared POD, which the first NON-EMPTY flush inside the body clears
	// (spriteWindowCloseResync consumes g_coronaBodyDone only when the flush
	// actually draws a buffered batch - an empty flush / the post-drain second
	// draw site no longer consumes the hand-off). The manager caps the depth
	// itself; released at body exit below.
	const int pointLightDepthAtEntry = SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS);
	SpriteWindow_Open(SPRITE_WIN_POINTLIGHTS);

	// Body block. W4/W5: legacyFaithful skips the whole snapshot/pin block,
	// so no pre snapshot is captured and no replay is armed (bodyOwned stays false).
	// coronaBlendShield gates ONLY the additive blend/ZWRITE/BLENDOP pin (the
	// black-quad repair) - NOT the depth contract. Depth must be enforced even
	// when blend shield is off, otherwise point-light sprites can draw with
	// ZTEST disabled and show through buildings.
	if(d3d9device && !lf_win()){
		const bool doBlend = (!config || config->coronaBlendShield);
		// Arm the exit replay BEFORE the capture: every seed above is
		// canonical, so a fault inside the capture fence still hands the
		// body exit a safe snapshot to replay (unread legs keep their
		// seeds). Previously the arm sat after the reads, so a faulting read
		// escaped the hook with the windows already open and nothing armed
		// to undo the block the writes below are about to apply.
		bodyOwned = true;
		__try{
			coronaCapturePointLightSnapshot(&pre);
		}__except(EXCEPTION_EXECUTE_HANDLER){
			// capture containment: canonical seeds stand for the unread
			// legs; the write block below still runs, and the exit replay
			// in the body's __finally hands the snapshot back on every path.
		}
		__try{
			if(doBlend){
				pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, stateProfileValue(SP_AdditiveGlow, SC_BlendEnable));
				pipeDeviceStateSet(D3DRS_SRCBLEND, stateProfileValue(SP_AdditiveGlow, SC_SrcBlend));
				pipeDeviceStateSet(D3DRS_DESTBLEND, stateProfileValue(SP_AdditiveGlow, SC_DestBlend));
				pipeDeviceStateSet(D3DRS_BLENDOP, stateProfileValue(SP_AdditiveGlow, SC_BlendOp));
#if CORONA_HAS_ZSTATE
				// ZWRITE: module-owned (pipeL3Set, write-on-diff).
				ZState_ForceZWrite((BOOL)stateProfileValue(SP_AdditiveGlow, SC_ZWrite),
					"CPointLights_body");
#else
				pipeDeviceStateSet(D3DRS_ZWRITEENABLE, stateProfileValue(SP_AdditiveGlow, SC_ZWrite));
#endif
			}
			// Depth contract: ZENABLE=TRUE, ZFUNC=LESSEQUAL (same helper as
			// the per-draw shield, read-back gated). Always enforced (even when
			// coronaBlendShield==0) so lights don't draw through buildings.
			coronaForceDepthTest("CPointLights_body");
			if(dbglog_throttle("ptlight_body"))
				dbglog("[PtLightBody] body entry: doBlend=%d was blend=%u "
				       "src=%u dst=%u op=%u zw=%u zen=%u zf=%u afunc=%u aref=%u sepA=%u cwr=0x%X",
				       doBlend ? 1 : 0,
				       pre.blend, pre.src, pre.dst, pre.op, pre.zw, pre.zen, pre.zf,
				       pre.aFunc, pre.aRef, pre.sepAlpha, pre.colorWrite);
		}__except(EXCEPTION_EXECUTE_HANDLER){
			// body-entry containment - never propagate a fault into the
			// point-light render path.
		}
	}

	coronaZTimeline("pl_after_force", true);
	// P3 enter probe: is the window still open when the body starts?
	// Distinct throttle tags for enter and exit: a shared tag let the enter
	// line consume the 2 s slot, so the EXIT signature (corona=0 body=0 while
	// calls kept coming inside the body) was never logged (0 exit lines vs 47
	// enter lines in the capture log).
	if(dbglog_throttle("ptlight_win_enter"))
		dbglog("[PtLightWin] enter corona=%d pl=%d body=%d flush=%d depth=%d",
		       g_inCoronasRender?1:0, g_inPointLightsRender?1:0,
		       g_coronaBodyDone?1:0, SpriteFlushShield_IsOpen()?1:0,
		       SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS));
	// Body call, fenced with __finally (NOT __except): the window legs are
	// body-scoped, and __finally runs on BOTH the normal return and the
	// unwind path. A fault inside the game body can therefore never leave
	// g_inPointLightsRender set with the depth arm still up - the state that
	// made CoronaWindow_Close treat the window as a live body forever.
	coronaPtLightDiagReceipt("CPointLights_body");
	coronaZTimeline("pl_before_body", true);
	__try{
		if(CPointLights__Render_orig)
			CPointLights__Render_orig();
	}__finally{
		coronaZTimeline("pl_exit_before_replay", true);
		// Body exit: matching close of the depth arm. Close releases ONE level
		// (the one this body opened); in the normal nested case that lands
		// exactly on the entry depth. If the frame net already force-released
		// the kind mid-body, the depth sits BELOW the entry value and Close
		// cannot resurrect it (decrement only) - the frame net's release
		// stands, so the level is only closed while it is still there.
		// g_inCoronasRender is NOT cleared here - a SilentPatch-deferred
		// batch may still flush after the body, and that flush owns the
		// shared POD's close.
		if(SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS) > pointLightDepthAtEntry)
			SpriteWindow_Close(SPRITE_WIN_POINTLIGHTS);
		s_poolInheritedZf = poolInheritedZfAtEntry;
		// Derived mirror, never hand-cleared: a nested point-light body that
		// closes its own level must leave the outer body's leg TRUE
		// (file-header contract; g_inCloudsRender does the same).
		g_inPointLightsRender = SpriteWindow_IsOpen(SPRITE_WIN_POINTLIGHTS);
		// Body exit: replay the pre-body snapshot so the additive block
		// cannot leak past the body - on the NORMAL and the FAULT path. A
		// __finally runs during unwinding, but the code after the
		// __try/__finally would not, so the replay lives here (SEH-guarded)
		// instead of after the fence.
		if(bodyOwned && !lf_win())
			coronaReplayPointLightSnapshotGuarded(pre);
		coronaZTimeline("pl_exit_after_replay", true);
	}
	// P3 exit probe: corona=0 body=0 while calls kept coming inside the body
	// is exactly the window-consumed signature (plan mode 8). Own throttle tag
	// so the enter line can never suppress it.
	if(dbglog_throttle("ptlight_win_exit"))
		dbglog("[PtLightWin] exit corona=%d pl=%d body=%d flush=%d depth=%d",
		       g_inCoronasRender?1:0, g_inPointLightsRender?1:0,
		       g_coronaBodyDone?1:0, SpriteFlushShield_IsOpen()?1:0,
		       SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS));
}

// ===========================================================================
// [HaloDraw] bounded receipt + depth-contract repair (both halo draw sites)
// ===========================================================================
// The halo-over-geometry symptom (lamp/light sprites painting over walls,
// worst in cutscenes) is decided by the DEPTH state a sprite rasterises with,
// not by its colour. Both CPointLights draw sites feed this receipt:
//   site=glow0x700B6B - the CSprite shield entry (state BEFORE the shield and
//                       the site's strict-LESSEQUAL policy run)
//   site=cone0x700817 - the cone intercept (state BEFORE the inherit-vanilla
//                       policy runs)
// Bounded to the first 10 draws of a RW render frame. There is no
// frame-boundary hook in this file, so the budget re-arms on the RW frame
// number (RWSRCGLOBAL(renderFrame)), not in CoronaWindow_Close.
//
// Fields: sprite size (w,h), colour rgb + intensity f, texture name+dims,
// the depth family read live (zt = rw cache ZTESTENABLE; zen/zf/zw = device),
// depth-stencil bound (ds), cutscene flag (CCutsceneMgr::ms_running) and the
// verdict v. ds=1 is the "should be occluded" witness: only a bound depth
// buffer can reject a fragment; the per-pixel verdict itself is not
// observable here without reading the depth buffer.
//
// REPAIR: when a receipt shows zt/zen off or zf=ALWAYS, the canonical
// contract (ZENABLE=TRUE, ZFUNC=LESSEQUAL) is forced for that draw.
// ZState_ForceDepthTest is the L3 (device) owner; the rw cache (L1) and the
// RW driver cache (L2) are repaired only when the receipt showed them off,
// through the module's park-set helpers - a stale cache would otherwise
// re-push the bad value at the deferred flush and undo a device-only repair
// (coronaForceDepthTest documents the same mechanism).
static const char *kHaloSiteGlow = "glow0x700B6B";
static const char *kHaloSiteCone = "cone0x700817";

// Per-frame receipt budget: first 10 draws of a RW render frame, SHARED by
// both sites. Silent past the cap (the state is still repaired below).
static unsigned s_haloFrame = 0xFFFFFFFFu;
static int      s_haloDraws = 0;

static bool
haloReceiptAllowed(void)
{
	const unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(frame != s_haloFrame){
		s_haloFrame = frame;
		s_haloDraws = 0;
	}
	if(s_haloDraws >= 10)
		return false;
	s_haloDraws++;
	return true;
}

// Texture identity at the draw: same shape as corona_draw.cpp's
// coronaTextureTag (kept local - this file may not reach that static). The
// point-light producer binds ONE texture for both the cone and the glow dots
// (cloud1, see the note in corona_draw.cpp), so naming the raster separates
// "square because cloud1" from "square because something else was bound".
// Game-global reads are SEH-guarded; the raster header read needs no lock.
static void
haloTextureTag(RwUInt32 texRas, char *out, size_t cap)
{
	const char *name = texRas ? "other" : "null";
	long w = -1, h = -1, depth = -1, fmt = -1;
	__try{
		const RwRaster *ras = (const RwRaster*)texRas;
		if(ras){
			w = (long)ras->width;
			h = (long)ras->height;
			depth = (long)ras->depth;
			fmt = (long)ras->cFormat;
		}
		const RwTexture *cloud1 = *(const RwTexture *const *)0xC6AA78;
		const RwTexture *cloudMasked = *(const RwTexture *const *)0xC6AA7C;
		if(cloud1 && cloud1->raster == ras)
			name = "cloud1";
		else if(cloudMasked && cloudMasked->raster == ras)
			name = "cloudmasked";
	}__except(EXCEPTION_EXECUTE_HANDLER){
		name = "readfault";
	}
	snprintf(out, cap, "%s %ldx%ld d=%ld f=%ld", name, w, h, depth, fmt);
}

// Is a depth-stencil surface bound right now? 1 = a fragment CAN be rejected
// (the only witness available without reading the depth buffer).
static int
haloDepthBound(void)
{
	int bound = 0;
	// AddRef'd surface released OUTSIDE the SEH fence so a fault in the Get
	// cannot leak the reference.
	IDirect3DSurface9 *ds = NULL;
	__try{
		if(d3d9device && SUCCEEDED(d3d9device->GetDepthStencilSurface(&ds)))
			bound = ds ? 1 : 0;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		bound = 0;
	}
	if(ds)
		ds->Release();
	return bound;
}

// Force the canonical depth contract for ONE draw. L3 through ZState (the
// owner); L1/L2 only when the live legs are off, because ZState cannot see
// them. The park values are the guaranteed-opposite of the target so a cache
// that already holds the target still sees a transition.
static void
haloRepairDepthContract(const char *site, DWORD zen, DWORD zf, DWORD ztRw)
{
	if(lf_win())
		return;	// W6: legacyFaithful skips the added per-draw depth repair
	if(!d3d9device)
		return;
#if CORONA_HAS_ZSTATE
	ZState_ForceDepthTest(site);
#else
	coronaForceDepthTest(site);
#endif
	if(ztRw == 0)
		coronaParkSet(D3DRS_ZENABLE, rwRENDERSTATEZTESTENABLE,
			FALSE, TRUE, D3DZB_FALSE, D3DZB_TRUE);
	if(zf != (DWORD)D3DCMP_LESSEQUAL){
		pipeL2ParkSet(D3DRS_ZFUNC, (DWORD)D3DCMP_ALWAYS, (DWORD)D3DCMP_LESSEQUAL);
		pipeL3Set(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	}
	if(dbglog_throttle("halo_repair"))
		dbglog("[HaloDraw] repair site=%s was zt=%u zen=%u zf=%u -> "
		       "ZENABLE=TRUE ZFUNC=LESSEQUAL (ZState%s)", site,
		       (unsigned)ztRw, (unsigned)zen, (unsigned)zf,
		       (ztRw == 0 || zf != (DWORD)D3DCMP_LESSEQUAL) ? "+L1L2" : "");
}

// One bounded receipt line. zen/zf/zw/zt are the pre-repair values the caller
// read, so the line shows what the draw WOULD have rasterised with and
// repair= names the contract that was forced instead.
static void
haloDrawReceipt(const char *site, float w, float h,
	RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, RwUInt8 alpha,
	DWORD zen, DWORD zf, DWORD zw, DWORD zt, bool repaired)
{
	if(!haloReceiptAllowed())
		return;
	RwUInt32 texRas = 0;
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &texRas);
	char texTag[48];
	haloTextureTag(texRas, texTag, sizeof(texTag));
	const char *verdict = (zen == 0) ? "NOTEST"
		: (zf == (DWORD)D3DCMP_ALWAYS) ? "ALWAYS" : "TESTED";
	// CCutsceneMgr::ms_running (0xB5F851): the intro cutscene is the reported
	// hot spot, so the flag is on every line.
	const bool cutscene = CCutsceneMgr__ms_running;
	dbglog("[HaloDraw] site=%s n=%d/10 sprite=(%.2f,%.2f) col=(%u,%u,%u) "
	       "f=%d texA=%u tex=%s zt=%u zen=%u zf=%u zw=%u ds=%d cs=%d v=%s "
	       "repair=%s",
	       site, s_haloDraws, w, h, (unsigned)r, (unsigned)g, (unsigned)b,
	       (int)f, (unsigned)alpha, texTag, (unsigned)zt, (unsigned)zen,
	       (unsigned)zf, (unsigned)zw, haloDepthBound(), cutscene ? 1 : 0,
	       verdict, repaired ? "ZState" : "none");
}

// ---- glow shape/intensity inputs ----------------------------------------
// Sprite size reaching 0x700B6B, proved from gta_sa.exe 1.0 US:
//   w = (70/45) * screenW / z * FogSizes[hash>>1]
//   h = (70/45) * screenH / z * FogSizes[hash>>1] * 0.7
// CalcScreenCoors (0x70CE30) scales the w/h pointers by screen dims / z
// (0x70CEAD-0x70CF0E, using RsGlobal width/height at 0xC17044/48);
// CPointLights::RenderFogEffect samples the fog disc on a 2-unit grid
// (0x700934-0x700A9C) and scales each puff by the table at 0x8D5068
// {1.3,2.0,1.7,2.0,1.4,2.1,1.5,2.3} (w at 0x700B65, h at 0x700B36) and the 0.7
// aspect at 0x858CB0. The disc radius is the fixed 9.0 (fogType 1) / 3.0
// (fogType 2), NOT the light's registry radius; that is the game's design and
// is not re-tuned here. z is the puff's view depth and w/h have NO upper cap:
// as z approaches the near plane one puff covers the viewport many times and
// contributes a flat wash instead of a radial falloff. The cap below bounds
// each axis at one viewport - it can never shrink a puff that already fits on
// screen, and only the degenerate near case changes.
//
// The intensity the inner wrapper actually uses is NOT what s_coronaSrcEbp
// suggests: main_lights.cpp reads mult from [ebp+0x48] of ITS frame, which is
// the saved ebp slot of this shield, i.e. the raw bits of the ebp live at the
// 0x700B6B call. CPointLights::Render keeps ebp as a GPR (lea ebp,[eax+2] at
// 0x7008EF, mov bp,ax at 0x70096F), so those bits are the integer part of a
// world coordinate with the low 16 bits replaced by the puff hash - a
// denormal (~0) for positive x, NaN for negative x - never a light
// multiplier. The [HaloMult] line below
// records the value so a capture can confirm it; the source fix belongs to
// main_lights.cpp, outside this file's scope.
static RwUInt32 s_haloMultBits = 0;	// raw ebp at the 0x700B6B call

// ===========================================================================
// [CoronaWhite] bounded receipt + viewport extent clamp (both draw sites)
// ===========================================================================
// Whiteout audit (huge yellow/orange glow blobs, giant cones/ovals over a flat
// grey scene): the point-light sprite primitive 0x70E780 takes w/h in pixels
// that the game computes through CalcScreenCoors (screen/z) with NO upper
// bound, so a puff/cone near the viewport plane covers the screen many times.
// The cap below bounds each axis in MAGNITUDE at one viewport (NaN/inf safe);
// it is applied at BOTH draw sites - the glow-dot site 0x700B6B (stack args
// through `wh`, so the shield and the inner wrapper see the capped values) and
// the unwrapped fog-cone site 0x700817 (by-value args, capped before the
// receipt chain and the real draw). It can never shrink a sprite that already
// fits on screen.
//
// [CoronaWhite] records the draws that can be a whiteout source - clamped or
// giant extents, a draw made while the producer window is QUIET (no coronas /
// point-light window open, so the per-draw shield gate skips every repair), or
// a non-canonical blend / stage-0 / depth state that no repair will touch
// (coronaBlendShield=0 / spriteStateShield=0 arms). Bounded by construction:
// at most CORONA_WHITE_MAX lines per RW render frame, shared by both sites and
// re-armed on renderFrame. legacyFaithful keeps vanilla sizes/state; the state
// verdict is skipped there (bad=0), only size/quiet still print.
enum { CORONA_WHITE_MAX = 4 };
static unsigned s_cwFrame = 0xFFFFFFFFu;
static int      s_cwCount = 0;

static bool
coronaWhiteShieldActive(void)
{
	return g_inCoronasRender || g_inPointLightsRender ||
	       SpriteWindow_IsOpen(SPRITE_WIN_POINTLIGHTS);
}

static void
coronaClampSpriteSize(const char *site, float *w, float *h)
{
	if(!w || !h || !RsGlobal)
		return;
	const float capW = (float)RsGlobal->MaximumWidth;
	const float capH = (float)RsGlobal->MaximumHeight;
	const float rawW = *w, rawH = *h;
	// NaN/inf-safe magnitude bound: a finite value inside [-cap, cap] is left
	// untouched; NaN, +/-inf and out-of-range values become +/-cap.
	if(capW > 0.0f && !(*w >= -capW && *w <= capW))
		*w = (*w > 0.0f || *w != *w) ? capW : -capW;
	if(capH > 0.0f && !(*h >= -capH && *h <= capH))
		*h = (*h > 0.0f || *h != *h) ? capH : -capH;
	if(*w != rawW || *h != rawH){
		// Per-site throttle tags (one shared tag lets a glow clamp suppress a
		// cone clamp line in the same interval).
		const char *tag = (site == kHaloSiteCone) ? "halo_cap_cone" : "halo_cap_glow";
		if(dbglog_throttle(tag))
			dbglog("[HaloCap] %s clamped to viewport: was (%.1f,%.1f) "
			       "now (%.1f,%.1f) cap=(%.0f,%.0f)",
			       site ? site : "?", rawW, rawH, *w, *h, capW, capH);
	}
}

// State + size verdict at the draw, BEFORE the per-draw shield (the shield is
// what repairs blend/stage-0/depth when the window is open; when the window is
// quiet it returns false and none of it runs). Read-only, SEH-free field
// reads through coronaGetRS, bounded by CORONA_WHITE_MAX per render frame.
static void
coronaWhiteReceipt(const char *site, float rawW, float rawH,
	float w, float h, bool clamped, bool quiet,
	RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, RwUInt8 alpha)
{
	if(!d3d9device)
		return;
	const DWORD blend = coronaGetRS(D3DRS_ALPHABLENDENABLE, TRUE);
	const DWORD src   = coronaGetRS(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
	const DWORD dst   = coronaGetRS(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
	const DWORD op    = coronaGetRS(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
	const DWORD zw    = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
	const DWORD zen   = coronaGetRS(D3DRS_ZENABLE, TRUE);
	const DWORD zf    = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	DWORD cop = (DWORD)D3DTOP_MODULATE, aop = (DWORD)D3DTOP_MODULATE;
	DWORD ca1 = (DWORD)D3DTA_TEXTURE, aa1 = (DWORD)D3DTA_TEXTURE;
	DWORD ca2 = (DWORD)D3DTA_DIFFUSE, aa2 = (DWORD)D3DTA_DIFFUSE;
	DWORD tf  = 0xFFFFFFFFu;
	d3d9device->GetTextureStageState(0, D3DTSS_COLOROP, &cop);
	d3d9device->GetTextureStageState(0, D3DTSS_ALPHAOP, &aop);
	d3d9device->GetTextureStageState(0, D3DTSS_COLORARG1, &ca1);
	d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG1, &aa1);
	d3d9device->GetTextureStageState(0, D3DTSS_COLORARG2, &ca2);
	d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG2, &aa2);
	d3d9device->GetRenderState(D3DRS_TEXTUREFACTOR, &tf);
	const bool additive = blend != 0 && src == (DWORD)D3DBLEND_ONE &&
	                      dst == (DWORD)D3DBLEND_ONE &&
	                      op == (DWORD)D3DBLENDOP_ADD;
	const bool s0ok = cop == (DWORD)D3DTOP_MODULATE &&
	                  aop == (DWORD)D3DTOP_MODULATE &&
	                  ca1 == (DWORD)D3DTA_TEXTURE &&
	                  aa1 == (DWORD)D3DTA_TEXTURE &&
	                  ca2 == (DWORD)D3DTA_DIFFUSE &&
	                  aa2 == (DWORD)D3DTA_DIFFUSE;
	const bool depthOk = zen != 0 && zf == (DWORD)D3DCMP_LESSEQUAL;
	// Giant / clamped: one axis at or beyond half the viewport long side
	// (NaN fails the comparison and counts as giant).
	const float aw = rawW < 0.0f ? -rawW : rawW;
	const float ah = rawH < 0.0f ? -rawH : rawH;
	float awm = aw > ah ? aw : ah;
	float capMax = 1.0f;
	if(RsGlobal){
		const float mw = (float)RsGlobal->MaximumWidth;
		const float mh = (float)RsGlobal->MaximumHeight;
		capMax = mw > mh ? mw : mh;
	}
	if(capMax < 1.0f) capMax = 1.0f;
	const bool huge = !(awm < 0.5f * capMax);
	// A bad state only matters when no repair will touch it: quiet window
	// (shield gate skips) or the INI lever that owns that repair is off.
	// legacyFaithful keeps vanilla untouched - no state verdict there.
	const bool lf = lf_win();
	const bool blendFixOn = !lf && (!config || config->coronaBlendShield);
	const bool stateFixOn = !lf && (!config || config->spriteStateShield);
	const bool bad = !lf && ((!additive && !blendFixOn) ||
	                         (!s0ok && !stateFixOn) ||
	                         (!depthOk && !blendFixOn));
	const bool candidate = clamped || huge || quiet || bad;
	if(!candidate)
		return;
	const unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(frame != s_cwFrame){
		s_cwFrame = frame;
		s_cwCount = 0;
	}
	if(s_cwCount >= CORONA_WHITE_MAX)
		return;
	s_cwCount++;
	RwUInt32 texRas = 0;
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &texRas);
	char texTag[48];
	haloTextureTag(texRas, texTag, sizeof(texTag));
	dbglog("[CoronaWhite] site=%s n=%d/%d quiet=%d clamped=%d huge=%d "
	       "sz=(%.1f,%.1f)->(%.1f,%.1f) cap=%.0f col=(%u,%u,%u) f=%d a=%u "
	       "additive=%d blend=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u "
	       "s0ok=%d s0(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) "
	       "tf=(%u,%u,%u) tex=%s win(corona=%d pl=%d plDepth=%d flush=%d)",
	       site ? site : "?", s_cwCount, (int)CORONA_WHITE_MAX,
	       quiet ? 1 : 0, clamped ? 1 : 0, huge ? 1 : 0,
	       rawW, rawH, w, h, capMax,
	       (unsigned)r, (unsigned)g, (unsigned)b, (int)f, (unsigned)alpha,
	       additive ? 1 : 0, (unsigned)blend, (unsigned)src, (unsigned)dst,
	       (unsigned)op, (unsigned)zw, (unsigned)zen, (unsigned)zf,
	       s0ok ? 1 : 0, (unsigned)cop, (unsigned)ca1, (unsigned)ca2,
	       (unsigned)aop, (unsigned)aa1, (unsigned)aa2,
	       (unsigned)((tf >> 16) & 0xFF), (unsigned)((tf >> 8) & 0xFF),
	       (unsigned)(tf & 0xFF), texTag,
	       g_inCoronasRender ? 1 : 0, g_inPointLightsRender ? 1 : 0,
	       SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS),
	       SpriteFlushShield_IsOpen() ? 1 : 0);
}

// Glow-dot entry body (0x700B6B): receipt + repair + viewport cap, then the
// naked entry below tail-jumps into the shield. Runs BEFORE the shield's
// policy, so it sees the inherited state. `wh` points at the two size args on
// the caller's stack (a4, a5), so the cap is visible to the shield and to the
// buffered draw.
static void
haloGlowReceiptAndRepair(float x, float y, float z, float w, float h,
	RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, int a10, float a11,
	RwUInt8 alpha, float *wh)
{
	(void)x; (void)y; (void)z; (void)a10; (void)a11;
	DWORD zen = coronaGetRS(D3DRS_ZENABLE, TRUE);
	DWORD zf  = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	DWORD zw  = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
	RwUInt32 zt = (RwUInt32)TRUE;
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &zt);
	bool repaired = false;
	if(d3d9device && !lf_win() && (zen == 0 || zf == (DWORD)D3DCMP_ALWAYS || zt == 0)){
		haloRepairDepthContract(kHaloSiteGlow, zen, zf, (DWORD)zt);
		repaired = true;
	}
	haloDrawReceipt(kHaloSiteGlow, w, h, r, g, b, f, alpha, zen, zf, zw,
		(DWORD)zt, repaired);
	// Quiet-window verdict + bounded [CoronaWhite] receipt BEFORE the shield:
	// reads the state the draw inherits when the producer window is quiet.
	const float rawW = wh ? wh[0] : w;
	const float rawH = wh ? wh[1] : h;
	const bool quiet = !coronaWhiteShieldActive();
	// Viewport cap (see the block above): magnitude bound on both axes of the
	// stack-passed w/h so the shield and the inner wrapper see the capped pair.
	if(wh)
		coronaClampSpriteSize(kHaloSiteGlow, &wh[0], &wh[1]);
	const float clampedW = wh ? wh[0] : w;
	const float clampedH = wh ? wh[1] : h;
	coronaWhiteReceipt(kHaloSiteGlow, rawW, rawH, clampedW, clampedH,
		(clampedW != rawW || clampedH != rawH), quiet, r, g, b, f, alpha);
	// mult source receipt (see the block above): the float bits the inner
	// wrapper reads from [ebp+0x48].
	if(dbglog_throttle("halo_mult")){
		float msrc;
		memcpy(&msrc, &s_haloMultBits, sizeof(msrc));
		dbglog("[HaloMult] inner-wrapper mult source raw=0x%08X asFloat=%.6g "
		       "(expected a light multiplier, measured a GPR leftover)",
		       (unsigned)s_haloMultBits, msrc);
	}
}

// The shield as a function pointer (link-time constant, same idiom as
// s_coronaInnerSprite) and the receipt body the naked entry calls.
static void (*s_haloShieldTarget)(float, float, float, float, float,
	RwUInt8, RwUInt8, RwUInt8, RwInt16, int, float, RwUInt8) =
	CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_shield;
static void (*s_haloGlowReceipt)(float, float, float, float, float,
	RwUInt8, RwUInt8, RwUInt8, RwInt16, int, float, RwUInt8, float *) =
	haloGlowReceiptAndRepair;

// Naked entry installed at 0x700B6B in front of the shield. The shield's
// register contract (documented in corona_draw.cpp) reads esi (registry byte
// offset) and ebp at ITS entry, so the receipt must hand both over untouched:
// pushad saves everything, the cdecl arguments are pushed for the C receipt,
// and after popad the stack and registers are exactly as at entry - the tail
// jmp makes the shield see the original caller, not this entry.
//
// Argument offsets: after pushad the return address sits at [esp+32] and the
// arguments start at [esp+36] (x at 36 ... alpha at 80, w at 48, h at 52).
// Pushing them right-to-left keeps the next argument at [esp+84] on every
// push once the extra `float *wh` argument (= &w) was pushed first (each push
// moves esp down 4 while the next argument sits 4 higher).
static void __declspec(naked)
CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_haloentry(void)
{
	__asm{
		pushad
		mov dword ptr [s_haloMultBits], ebp	// [HaloMult] source
		lea eax, [esp+48]	// &w (a4); a5 is the next dword
		push eax		// 13th arg: float *wh
		push dword ptr [esp+84]	// alpha
		push dword ptr [esp+84]	// a11
		push dword ptr [esp+84]	// a10
		push dword ptr [esp+84]	// f
		push dword ptr [esp+84]	// b
		push dword ptr [esp+84]	// g
		push dword ptr [esp+84]	// r
		push dword ptr [esp+84]	// h (a5)
		push dword ptr [esp+84]	// w (a4)
		push dword ptr [esp+84]	// z
		push dword ptr [esp+84]	// y
		push dword ptr [esp+84]	// x
		call dword ptr [s_haloGlowReceipt]
		add esp, 52
		popad
		jmp dword ptr [s_haloShieldTarget]
	}
}

// Cone intercept entry (0x700817): the receipt runs BEFORE cone_receipt, i.e.
// on the inherited state the policy is about to consume. The cone bypasses the
// main_lights wrapper and the glow site's viewport cap, so the same magnitude
// cap + quiet-window [CoronaWhite] receipt are applied here (raw w/h kept for
// the receipts; the clamped pair is what the shield chain draws with).
static void
CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_halocone(float x, float y,
	float z, float w, float h, RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f,
	int a10, float a11, RwUInt8 alpha)
{
	const float rawW = w, rawH = h;
	const DWORD zen = coronaGetRS(D3DRS_ZENABLE, TRUE);
	const DWORD zf  = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	const DWORD zw  = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
	RwUInt32 zt = (RwUInt32)TRUE;
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &zt);
	const bool quiet = !coronaWhiteShieldActive();
	haloDrawReceipt(kHaloSiteCone, rawW, rawH, r, g, b, f, alpha, zen, zf, zw,
		(DWORD)zt, false);
	coronaClampSpriteSize(kHaloSiteCone, &w, &h);
	coronaWhiteReceipt(kHaloSiteCone, rawW, rawH, w, h,
		(w != rawW || h != rawH), quiet, r, g, b, f, alpha);
	CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_receipt(
		x, y, z, w, h, r, g, b, f, a10, a11, alpha);
}

// Chained into cone_orig at install time: cone_receipt calls cone_orig right
// before the real 0x70E780 draw, i.e. AFTER the per-site policy. That is the
// only position where the repair cannot be overridden by inherit-vanilla
// re-pinning the inherited compare.
static void (*s_haloConeRealOrig)(float, float, float, float, float,
	RwUInt8, RwUInt8, RwUInt8, RwInt16, int, float, RwUInt8) = NULL;

// Live additive ONE/ONE witness for the cone premultiply: a failed read is
// never additive (the old path is kept, never a guess).
static bool
coronaConeLiveAdditive(void)
{
	if(!d3d9device)
		return false;
	DWORD blendEn = 0, srcB = 0, dstB = 0;
	if(FAILED(d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &blendEn)) ||
	   FAILED(d3d9device->GetRenderState(D3DRS_SRCBLEND, &srcB)) ||
	   FAILED(d3d9device->GetRenderState(D3DRS_DESTBLEND, &dstB)))
		return false;
	return blendEn != 0 && srcB == (DWORD)D3DBLEND_ONE &&
	       dstB == (DWORD)D3DBLEND_ONE;
}

static void
haloConeDrawRepair(float x, float y, float z, float w, float h,
	RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, int a10, float a11,
	RwUInt8 alpha)
{
	const DWORD zen = coronaGetRS(D3DRS_ZENABLE, TRUE);
	const DWORD zf  = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	RwUInt32 zt = (RwUInt32)TRUE;
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &zt);
	if(d3d9device && (zen == 0 || zf == (DWORD)D3DCMP_ALWAYS || zt == 0))
		haloRepairDepthContract(kHaloSiteCone, zen, zf, (DWORD)zt);
	// Match main_lights.cpp's ABI intensity clamp on the glow path: f is an
	// RwInt16 but a valid sprite intensity is a byte. Negative keeps the old
	// opaque fallback; >255 saturates instead of letting the primitive wrap
	// it into an arbitrary byte (white-hot cone). 0..255 pass bit-identically.
	// legacyFaithful W6 still forwards the caller's f verbatim.
	const RwInt16 fPass = lf_win() ? f :
		(f < 0 ? (RwInt16)0xFF : (f > 255 ? (RwInt16)255 : f));
	// Cone-site additive premultiply (mirror of main_lights.cpp's glow fix;
	// legacyFaithful W6 passes the caller's ftol colour verbatim). 0x700817
	// bypasses the 0x700B6B wrapper, so under ONE/ONE the game's ftol colour
	// reaches the blender at full strength and the intensity f / vertex alpha
	// gradient is ignored by the additive RGB sum -> flat saturated cone.
	// RAGE ptfx_sprite parity (color.xyz = opacity*color) as on the glow path:
	// premultiply after clamping the intensity factor to [0,1].
	if(!lf_win() && coronaConeLiveAdditive()){
		float inten = (float)fPass * (1.0f / 255.0f);
		if(inten > 1.0f) inten = 1.0f;
		const RwUInt8 pr = (RwUInt8)((float)r * inten + 0.5f);
		const RwUInt8 pg = (RwUInt8)((float)g * inten + 0.5f);
		const RwUInt8 pb = (RwUInt8)((float)b * inten + 0.5f);
		if(dbglog_throttle("cone_premul"))
			dbglog("[ConePremul] additive ONE/ONE cone premultiply "
			       "in=(%u,%u,%u) f=%d fA=%d a=%.3f out=(%u,%u,%u)",
			       (unsigned)r, (unsigned)g, (unsigned)b, (int)f,
			       (int)fPass, inten, (unsigned)pr, (unsigned)pg,
			       (unsigned)pb);
		r = pr; g = pg; b = pb;
	}
	if(s_haloConeRealOrig)
		s_haloConeRealOrig(x, y, z, w, h, r, g, b, fPass, a10, a11, alpha);
}

// ===========================================================================
// Producer predicate (cross-TU gate)
// ===========================================================================
bool
spriteProducerWindowActive(void)
{
	return g_inCoronasRender || g_inCloudsRender || g_inPointLightsRender ||
	       SpriteFlushShield_IsOpen();
}

void
spriteProducerWindowClouds(bool on)
{
	// Depth-counted through the unified manager: the CClouds body is the
	// only opener, and SpriteWindow_FrameClose at the frame boundary is the
	// force-release, so a lost clear can never leave the window latched into
	// the next frame.
	if(on)
		SpriteWindow_Open(SPRITE_WIN_CLOUDS);
	else
		SpriteWindow_Close(SPRITE_WIN_CLOUDS);
	// Derived mirror for the other TUs (main.cpp reads it): the manager
	// depth is the authority, the bool only mirrors it.
	g_inCloudsRender = SpriteWindow_IsOpen(SPRITE_WIN_CLOUDS);
}

// ===========================================================================
// [CoronaFlush] bounded receipt at the producer tail flush
// ===========================================================================
// Both glow producers end by tail-jumping to the buffered-sprite flush
// 0x70CF20: CPointLights::Render at 0x700BCD (`jmp 0x70CF20`) and
// CCoronas::Render at 0x6FB621. The existing [FlushDraw] probe in
// spriteFlushShield.cpp logs the flush's prim/nv/ni/blend/stage-0 ops but NOT
// the bound texture raster, so a null/1x1/foreign s0 bind is invisible. This
// receipt is installed on the two tail jumps (verified E9 -> 0x70CF20) and
// logs the stage-0 texture raster pointer/size/format, the buffered sprite
// count and the blend/depth state that the flush is about to rasterise with.
//
// Quad count: 0x70CF20 reads 0xC6A158 as the sprite count and derives
// vertices = count*4 and indices = count*6 (0x70CF43-0x70CF5B / 0x70CF81-
// 0x70CF99), so 0xC6A158 IS the quad count; it is read at the tail jump,
// before the flush clears it at 0x70CF76. Read-only: no state is changed and
// no bind is forced (the bind fix is not applied - cloud1 is the authored
// 64x64 light texture, not a proven null/1x1 bind; the receipt decides).
//
// Bounded: one dbglog_throttle tag per site (the file's enter/exit lesson:
// a shared tag lets one site suppress the other). The naked wrapper only
// saves registers, calls the receipt, restores and tail-jumps to 0x70CF20 -
// stack and registers are exactly as the tail jump left them.
static void (*s_coronaSpriteFlushTarget)(void) = (void (*)(void))0x70CF20;

// Quiet-window bound + tf histogram (Q22 capture: 181 [CoronaFlush] lines in
// 9 min, s0=cloud1 carrying leaked tf= garbage bit patterns). The receipt's
// per-site throttle stays the first gate, untouched; this is the second gate:
// at most CORONA_FLUSH_WIN_MAX sample lines per CORONA_FLUSH_WIN_MS window,
// plus ONE [CoronaFlushSum] line per ACTIVE window listing the distinct tf=
// bit patterns seen (cap CORONA_FLUSH_TF_MAX) with their counts, so a pattern
// the sample budget never prints is still counted. Read-only: no state/bind
// change, no new game-global read (the receipt's SEH guards are untouched).
enum { CORONA_FLUSH_WIN_MS = 5000, CORONA_FLUSH_WIN_MAX = 16,
       CORONA_FLUSH_TF_MAX = 8 };
static double   s_cfWinStartMs = 0.0;   // perfNow() at window open
static unsigned s_cfWinSeen = 0;        // receipts in the open window
static unsigned s_cfWinLogged = 0;      // [CoronaFlush] lines emitted in it
static DWORD    s_cfTfKey[CORONA_FLUSH_TF_MAX];
static unsigned s_cfTfCnt[CORONA_FLUSH_TF_MAX];
static int      s_cfTfNum = 0;          // distinct patterns stored
static unsigned s_cfTfOvf = 0;          // distinct patterns beyond the cap

// One compact [CoronaFlushSum] line for the closing window; silent when the
// window was idle (quiet-window rule: no line without activity).
static void
coronaFlushWindowClose(void)
{
	if(s_cfWinSeen == 0)
		return;
	char line[320];
	int off = snprintf(line, sizeof(line),
	    "[CoronaFlushSum] seen=%u log=%u/%u ovf=%u",
	    s_cfWinSeen, s_cfWinLogged, (unsigned)CORONA_FLUSH_WIN_MAX,
	    s_cfTfOvf);
	if(off < 0)
		off = 0;
	if(off > (int)sizeof(line) - 1)
		off = (int)sizeof(line) - 1;
	for(int i = 0; i < s_cfTfNum; i++){
		int w = snprintf(line + off, sizeof(line) - off, " tf%08X=%u",
		                 (unsigned)s_cfTfKey[i], s_cfTfCnt[i]);
		if(w <= 0)
			break;
		off += w;
		if(off > (int)sizeof(line) - 1)
			off = (int)sizeof(line) - 1;
	}
	dbglog("%s", line);
}

// Count one tf= bit pattern toward the open window's histogram (first
// CORONA_FLUSH_TF_MAX distinct keys keep their count; beyond that only the
// overflow counter moves, so the line length is bounded either way).
static void
coronaFlushTallyTf(DWORD tf)
{
	for(int i = 0; i < s_cfTfNum; i++){
		if(s_cfTfKey[i] == tf){
			s_cfTfCnt[i]++;
			return;
		}
	}
	if(s_cfTfNum < CORONA_FLUSH_TF_MAX){
		s_cfTfKey[s_cfTfNum] = tf;
		s_cfTfCnt[s_cfTfNum] = 1;
		s_cfTfNum++;
	}else{
		s_cfTfOvf++;
	}
}

static void
coronaFlushTailReceipt(DWORD site)
{
	// Per-site throttle tag; silent without touching the device on a miss.
	const char *tag = (site == 0x700BCD) ? "corona_flush_pl" : "corona_flush_cor";
	if(!dbglog_throttle(tag))
		return;
	// Second gate: first 16 sample lines per 5 s window. Rollover closes the
	// previous window (its histogram is already complete: tallies happen on
	// every receipt that clears the throttle, sampled or not) and resets it;
	// the first call only opens the window, no summary for an empty one.
	const double cfNow = perfNow();
	if(s_cfWinStartMs == 0.0 ||
	   cfNow - s_cfWinStartMs >= (double)CORONA_FLUSH_WIN_MS){
		coronaFlushWindowClose();
		s_cfWinStartMs = cfNow;
		s_cfWinSeen = 0;
		s_cfWinLogged = 0;
		s_cfTfNum = 0;
		s_cfTfOvf = 0;
	}
	s_cfWinSeen++;
	const bool cfEmit = (s_cfWinLogged < (unsigned)CORONA_FLUSH_WIN_MAX);
	if(cfEmit)
		s_cfWinLogged++;
	// Buffered sprite (quad) count at the flush, before it is drained. SEH-
	// guarded like every other game-global read in this file.
	int quads = -1;
	__try{
		quads = *(const int *)0xC6A158;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		quads = -1;
	}
	// L1 texture raster (the cache the flush will commit). Pre-seeded 0 so
	// a failed read logs null, never an uninitialised pointer.
	RwUInt32 texRas = 0;
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &texRas);
	char texTag[48];
	haloTextureTag(texRas, texTag, sizeof(texTag));
	// Explicit raster size/format (the task's size/format columns). Kept in
	// its own SEH block; haloTextureTag reads the same header but prints a
	// compact tag, and the fields must be visible by name in the receipt.
	long w = -1, h = -1, depth = -1, fmt = -1;
	__try{
		const RwRaster *ras = (const RwRaster *)texRas;
		if(ras){
			w = (long)ras->width;
			h = (long)ras->height;
			depth = (long)ras->depth;
			fmt = (long)ras->cFormat;
		}
	}__except(EXCEPTION_EXECUTE_HANDLER){
		w = h = depth = fmt = -2;
	}
	const DWORD blend = coronaGetRS(D3DRS_ALPHABLENDENABLE, TRUE);
	const DWORD src   = coronaGetRS(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
	const DWORD dst   = coronaGetRS(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
	const DWORD op    = coronaGetRS(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
	const DWORD zw    = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
	const DWORD zen   = coronaGetRS(D3DRS_ZENABLE, TRUE);
	const DWORD zf    = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	// Stage-0 ops + TEXTUREFACTOR (class-F/E black-cone / flat-corona
	// discriminate). Reads only; a failed/absent device read keeps the
	// canonical fallback, never an uninitialised value.
	DWORD cop = (DWORD)D3DTOP_MODULATE, aop = (DWORD)D3DTOP_SELECTARG1;
	if(d3d9device){
		DWORD v = 0;
		if(FAILED(d3d9device->GetTextureStageState(0, D3DTSS_COLOROP, &v)))
			v = (DWORD)D3DTOP_MODULATE;
		cop = v;
		v = 0;
		if(FAILED(d3d9device->GetTextureStageState(0, D3DTSS_ALPHAOP, &v)))
			v = (DWORD)D3DTOP_SELECTARG1;
		aop = v;
	}
	const DWORD tf    = coronaGetRS(D3DRS_TEXTUREFACTOR, 0);
	// Histogram first, sample second: a line the window budget refuses still
	// contributes its tf= pattern to the next [CoronaFlushSum].
	coronaFlushTallyTf(tf);
	if(!cfEmit)
		return;
	dbglog("[CoronaFlush] site=0x%X s0=%p tex=%s size=%ldx%ld fmt=0x%lX d=%ld "
	       "quads=%d blend=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u "
	       "cop=%u aop=%u tf=%08X body=%d "
	       "win(corona=%d pl=%d flush=%d cordep=%d)",
	       (unsigned)site, (void *)texRas, texTag, w, h,
	       (unsigned long)fmt, depth, quads,
	       (unsigned)blend, (unsigned)src, (unsigned)dst, (unsigned)op,
	       (unsigned)zw, (unsigned)zen, (unsigned)zf,
	       (unsigned)cop, (unsigned)aop, (unsigned)tf,
	       g_coronaBodyDone ? 1 : 0,
	       g_inCoronasRender ? 1 : 0, g_inPointLightsRender ? 1 : 0,
	       SpriteFlushShield_IsOpen() ? 1 : 0,
	       SpriteWindow_Depth(SPRITE_WIN_CORONAS));
}

static void (*s_coronaFlushReceiptFn)(DWORD) = coronaFlushTailReceipt;

static void __declspec(naked) coronaFlushTailHook_Corona(void)
{
	__asm{
		pushad
		push 0x6FB621
		call dword ptr [s_coronaFlushReceiptFn]
		add esp, 4
		popad
		jmp dword ptr [s_coronaSpriteFlushTarget]
	}
}

static void __declspec(naked) coronaFlushTailHook_PointLights(void)
{
	__asm{
		pushad
		push 0x700BCD
		call dword ptr [s_coronaFlushReceiptFn]
		add esp, 4
		popad
		jmp dword ptr [s_coronaSpriteFlushTarget]
	}
}

// ===========================================================================
// Install
// ===========================================================================
// Byte-verified installs, gated on Config.rwFixesEnable (default 1). 0 = skip
// every install (the vanilla path remains; nothing is patched). MISMATCH skips
// only that machine - InterceptCall/InjectHook are silent on a bad site and a
// blind install would rewrite whatever instruction sits there.
void
CoronaWindow_InstallHooks(void)
{
	// One-shot latch (SI8 #9): this function owns a trampoline over
	// 0x6FAEC0's prologue. InjectHook rewrites the entry with an E9 jump, so
	// a second call would memcpy the INSTALLED jump into a fresh trampoline
	// and recurse into the hook. Same idiom as
	// SpriteFlushShield_InstallHooks and Transparency_InstallHooks.
	static bool s_installed = false;
	if(s_installed)
		return;
	s_installed = true;
	if(!config || !config->rwFixesEnable){
		if(dbglog_first("corona_install_skipped"))
			dbglog("[coronaShield] install SKIPPED (rwFixesEnable=0)");
		return;
	}

	// ---- (1) CCoronas::Render entry: trampoline + jump ----
	{
		const DWORD coronaEntry = 0x6FAEC0;
		const DWORD coronaStolen = 20;	// 6+5+3+3+3 prologue bytes
		// The RWX trampoline copies these 20 prologue bytes VERBATIM and jumps
		// back to entry+20 (0x6FAED4), so a drifted exe would execute foreign
		// bytes from the copy and/or land the jump-back mid-instruction. Bytes
		// read from gta_sa.exe 1.0 US:
		//   81 EC B8 00 00 00   sub  esp, 0xB8
		//   A1 3C 70 C1 00      mov  eax, ds:[0xC1703C]
		//   8B 48 60            mov  ecx, [eax+0x60]
		//   8B 41 0C            mov  eax, [ecx+0x0C]
		//   8B 49 10            mov  ecx, [ecx+0x10]
		static const BYTE s_coronaEntryExpect[20] = {
			0x81, 0xEC, 0xB8, 0x00, 0x00, 0x00,
			0xA1, 0x3C, 0x70, 0xC1, 0x00,
			0x8B, 0x48, 0x60,
			0x8B, 0x41, 0x0C,
			0x8B, 0x49, 0x10
		};
		BYTE s_coronaEntryActual[20];
		memcpy(s_coronaEntryActual, (const void*)coronaEntry, sizeof(s_coronaEntryActual));
		const bool s_coronaEntryOk = (memcmp(s_coronaEntryActual,
			s_coronaEntryExpect, sizeof(s_coronaEntryActual)) == 0);
		char s_coronaEntryHex[sizeof(s_coronaEntryActual) * 3 + 1];
		s_coronaEntryHex[sizeof(s_coronaEntryHex) - 1] = 0;
		for(size_t i = 0; i < sizeof(s_coronaEntryActual); i++)
			snprintf(s_coronaEntryHex + i * 3, 4, "%02X ", (unsigned)s_coronaEntryActual[i]);
		dbglog("[corona_entry_install] 0x%08X bytes=%s %s "
		       "(expect 81 EC B8 00 00 00 A1 3C 70 C1 00 8B 48 60 "
		       "8B 41 0C 8B 49 10)",
		       (unsigned)coronaEntry, s_coronaEntryHex,
		       s_coronaEntryOk ? "OK" : "MISMATCH");
		if(!s_coronaEntryOk){
			dbglog("[corona_entry_install] prologue verify FAILED - "
			       "CCoronas::Render ENTRY hook SKIPPED, vanilla entry kept");
		}else{
			BYTE *coronaTramp = (BYTE*)VirtualAlloc(NULL, 32,
				MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
			if(coronaTramp){
				memcpy(coronaTramp, (void*)coronaEntry, coronaStolen);
				coronaTramp[coronaStolen] = 0xE9;	// jmp entry+stolen
				*(DWORD*)(coronaTramp + coronaStolen + 1) =
					(coronaEntry + coronaStolen) -
					(DWORD)(coronaTramp + coronaStolen + 5);
				CCoronas__Render_trampoline = (void (*)(void))coronaTramp;
				InjectHook(coronaEntry, CCoronas__Render_blendprobe_hook, PATCH_JUMP);
				dbglog("[coronaShield] CCoronas::Render entry 0x6FAEC0 hooked, tramp=%p",
					(void*)coronaTramp);
			}else{
				dbglog("[coronaShield] VirtualAlloc failed - CCoronas entry NOT installed");
			}
		}
	}

	// ---- (2) CPointLights::Render call sites: 0x53E21D + 0x53DE6B ----
	// Both call 0x7002D0, so the extracted target is identical - the shared
	// orig pointer is the two-site idiom, not a double wrap.
	{
		static const DWORD s_pointLightSites[] = { 0x53E21D, 0x53DE6B };
		for(size_t i = 0; i < sizeof(s_pointLightSites)/sizeof(s_pointLightSites[0]); i++){
			const DWORD site = s_pointLightSites[i];
			BYTE opPL = *(BYTE*)site;
			DWORD tPL = 0;
			if(opPL == 0xE8)
				tPL = *(DWORD*)(site + 1) + site + 5;
			const bool okPL = (opPL == 0xE8 && tPL == 0x7002D0);
			dbglog("[pointlights_install] 0x%08X op=%02X orig=%08X%s "
			       "(expect op=E8 orig=7002D0; MISMATCH = intercept SKIPPED, "
			       "vanilla path kept, cone batch unshielded)",
			       (unsigned)site, (unsigned)opPL, (unsigned)tPL,
			       okPL ? "OK" : "MISMATCH");
			if(okPL)
				InterceptCall(&CPointLights__Render_orig,
					CPointLights__Render_shield_hook, site);
		}
	}

	// ---- (3) CSprite 0x700B6B: extend the existing main.cpp wrapper ----
	// main.cpp already re-targeted the vanilla E8 CALL (PATCH_NOTHING keeps
	// the opcode) at its point-light colour wrapper. Only extend when the
	// live target is exactly that wrapper; keep the E8 CALL opcode so the
	// caller's return point (the instruction after 0x700B6B) is unchanged.
	// The installed entry is the [HaloDraw] receipt, which tail-jumps into
	// the shield with the caller's esi/ebp intact (register contract above).
	{
		const DWORD site = 0x700B6B;
		const BYTE op = *(BYTE*)site;
		DWORD tgt = 0;
		if(op == 0xE8)
			tgt = *(DWORD*)(site + 1) + site + 5;
		const DWORD base = (DWORD)&CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect;
		const bool ok = (op == 0xE8 && tgt == base);
		dbglog("[sprite_install] 0x%08X op=%02X orig=%08X%s "
		       "(expect op=E8 orig=%08X = main.cpp wrapper; MISMATCH = "
		       "extension SKIPPED, base wrapper kept)",
		       (unsigned)site, (unsigned)op, (unsigned)tgt,
		       ok ? "OK" : "MISMATCH", (unsigned)base);
		if(ok)
			InjectHook(site, CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_haloentry);
	}

	// ---- (4) CSprite 0x700817: cone draw receipt (read-only) ----
	// CPointLights::Render's type==1 branch calls 0x70E780 directly here and
	// never passes through the 0x700B6B wrapper above, so this is the only
	// observation point for the fog cone. Byte-verified like every other
	// site: a mismatch skips the receipt, never the vanilla draw.
	{
		const DWORD site = 0x700817;
		const BYTE op = *(BYTE*)site;
		DWORD tgt = 0;
		if(op == 0xE8)
			tgt = *(DWORD*)(site + 1) + site + 5;
		const bool ok = (op == 0xE8 && tgt == 0x70E780);
		dbglog("[cone_install] 0x%08X op=%02X orig=%08X%s "
		       "(expect op=E8 orig=70E780; MISMATCH = cone receipt SKIPPED, "
		       "vanilla draw kept)",
		       (unsigned)site, (unsigned)op, (unsigned)tgt, ok ? "OK" : "MISMATCH");
		if(ok){
			InterceptCall(&CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_orig,
				CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_halocone, site);
			// Chain the per-draw repair INSIDE the policy: cone_receipt calls
			// cone_orig immediately before the real 0x70E780 draw, so
			// re-pointing it puts the [HaloDraw] repair after the policy,
			// where inherit-vanilla can no longer override it. The extracted
			// game target is kept in s_haloConeRealOrig.
			if(CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_orig){
				s_haloConeRealOrig = CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_orig;
				CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_orig = haloConeDrawRepair;
			}
		}
	}

	// ---- (5) producer tail flushes 0x6FB621 / 0x700BCD: [CoronaFlush] ----
	// Both sites are E9 rel32 tail jumps to the buffered-sprite flush
	// 0x70CF20 (bytes verified against gta_sa.exe 1.0 US: E9 FA 18 01 00 /
	// E9 4E C3 00 00). InjectHook(PATCH_NOTHING) rewrites only the rel32, so
	// the E9 opcode and the "tail jump" shape stay intact; a mismatched site
	// is SKIPPED and whatever is really there keeps running. The two receipt
	// wrappers tail-jump to 0x70CF20 after logging, preserving registers and
	// stack.
	//
	// RUNTIME FACT (2026-12-24 01:51:14 capture): 0x6FB621 read op=C3 while
	// the file holds E9 -> another module replaced the CCoronas::Render tail
	// jump before this install ran (SilentPatchSA owns this region; see
	// corona_window.cpp "SilentPatchSA defers the batch past the return").
	// Consequence for producer attribution: CCoronas::Render's batch is NOT
	// flushed at its tail, so the quads it buffers are drained by the NEXT
	// 0x70CF20 caller - a cloud / point-light / 384-sprite buffer-full flush
	// - with THAT producer's bound texture and blend. The receipt below now
	// names the opcode instead of claiming "vanilla jmp kept", which is
	// false for a RET site.
	{
		static const DWORD s_flushTailSites[] = { 0x6FB621, 0x700BCD };
		void (*hooks[2])(void) = {
			coronaFlushTailHook_Corona, coronaFlushTailHook_PointLights
		};
		for(size_t i = 0; i < 2; i++){
			const DWORD site = s_flushTailSites[i];
			const BYTE op = *(const BYTE*)site;
			DWORD tgt = 0;
			if(op == 0xE9)
				tgt = *(const DWORD*)(site + 1) + site + 5;
			const bool ok = (op == 0xE9 && tgt == 0x70CF20);
			const char *hint = ok ? "" :
				(op == 0xE9) ? " (runtime jmp target is NOT 0x70CF20: "
				      "foreign patch, receipt SKIPPED, that jmp keeps running)"
				: (op == 0xC3) ? " (runtime op=C3 RET: the vanilla tail "
				      "jump was replaced by another module - this producer "
				      "returns WITHOUT flushing, its quads are drained by a "
				      "later 0x70CF20 caller; receipt SKIPPED)"
				: " (runtime op is not E9: foreign patch, receipt "
				      "SKIPPED, the bytes there keep running)";
			dbglog("[coronaflush_install] 0x%08X op=%02X orig=%08X%s%s "
			       "(expect op=E9 orig=70CF20; MISMATCH = tail-jump "
			       "SKIPPED)",
			       (unsigned)site, (unsigned)op, (unsigned)tgt,
			       ok ? "OK" : "MISMATCH", hint);
			if(ok)
				InjectHook(site, hooks[i], PATCH_NOTHING);
		}
	}

	dbglog("[coronaShield] install done (corona entry + pointlights + sprite wrapper + cone receipt + corona flush)");
}
