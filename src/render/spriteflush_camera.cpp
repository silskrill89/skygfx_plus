// ===========================================================================
// spriteflush_camera.cpp - flush-boundary camera restore and the depth
// contracts (split of spriteFlushShield.cpp; whole functions verbatim).
// ===========================================================================
#include "../skygfx.h"
#include "spriteFlushShield.h"
#include "spriteWindow.h"
#include "zstate.h"
#include "spriteflush_internal.h"

// Window flags owned by coronaShield.cpp; declared locally in each TU that
// reads them (spriteFlushShield.cpp keeps its own copy).
extern bool g_inCoronasRender;
extern bool g_inPointLightsRender;

// Camera snapshot for the flush boundary (state-integrity lane). Scene.camera
// (gta_sa 0xC1703C) is the 3D authority; RWSRCGLOBAL(curCamera) (0xC9BCC0) is
// the camera RW currently has begun - RwCameraEndUpdate clears it to NULL, so
// a 2D/ortho span that begins a camera and never ends it leaves IT current for
// every later 3D draw (the [CamSwap] type=2 receipt). Captured at the
// outermost Capture, consumed by the outermost Close: the snapshot is POD and
// depth-scoped exactly like s_spriteFlushState.
RwCamera *s_flushCapCurCam = NULL;
RwCamera *s_flushCapSceneCam = NULL;

// ---------------------------------------------------------------------------
// World-batch witness for the flush-entry depth contract (P4 hardening,
// docs/reports/intro-flash-render-state-plan.md). Set by the 0x70CF20 hook
// BEFORE Capture() runs: a QUIET-window world batch (no producer window open)
// previously failed this contract's gate, so the incoming leaked pair
// (zen=0 / zf=ALWAYS) was captured verbatim and replayed by Close - the
// "close restores 0/8 so the next flush sees it again" loop
// (2d-light-plane-inventory.md:153). The hook clears it while
// SPRITE_WIN_CLOUDS is open (cloud sky cards keep their authored ZTEST=off
// contract) and for the 0x701FE9 screen-space site. Extern-declared in
// spriteFlushShield.cpp (same local-declaration idiom as the window flags).
// POD, render thread only.
// ---------------------------------------------------------------------------
bool s_flushEntryWorldBatch = false;

// ---------------------------------------------------------------------------
// Depth contract - source :475-493. ZTEST has an rw twin (L1+L2+L3);
// ZENABLE/ZFUNC are L2+L3 only (no rw zfunc twin). ZWRITE is the caller's.
// ---------------------------------------------------------------------------
void
SpriteEnforceDepthContract(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	DWORD devZen = 0, devZFunc = 0;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_ZENABLE, &devZen)) &&
	   SUCCEEDED(dev->GetRenderState(D3DRS_ZFUNC, &devZFunc)) &&
	   devZen != 0 && devZFunc == D3DCMP_LESSEQUAL)
		return;	// contract already held: the writes below would be no-ops
	if(dbglog_throttle("sprite_depthfix"))
		dbglog("[SpriteDepthFix] depth drift (dev zen=%u zfunc=%u) - "
		       "enforcing ZTEST=1 ZFUNC=LESSEQUAL (3L, no rw zfunc twin); "
		       "victims if leaked: dead depth testing",
		       (unsigned)devZen, (unsigned)devZFunc);
	pipeDeviceStateSet(D3DRS_ZENABLE, D3DZB_TRUE);
	pipeDeviceStateSet(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
}

// ---------------------------------------------------------------------------
// Camera restore - the flush boundary's half of the state-integrity contract.
// The Im2D work this boundary brackets (the intercepted 0x734EA0 dispatch and
// anything it calls) can begin a 2D/ortho camera and leave it current. The
// next 3D draw then composes its WVP against that projection ([CamSwap]
// type=2, [WVP] ortho projection repaired) and renders with the wrong depth
// window. Repair rule, deliberately ONE-directional:
//
//   * Only move the current camera BACK to the 3D scene camera. Re-beginning a
//     foreign camera would break the 3D draw this flush is nested in, so a
//     change away from the scene camera is logged (restored=0), never undone.
//   * The snapshot's scene camera must still be the live authority: if the
//     scene camera itself changed during the flush (reflection/capture swap),
//     the snapshot is stale and no restore runs.
//   * The begin happened inside this window, so ending the camera that is
//     current now is its balanced pair. A NULL curCamera (EndUpdate without a
//     begin) needs no end - only the re-begin.
//
// POD-only body (pointers + int): safe inside the replay's __try, which runs
// from the hooks' __finally.
// ---------------------------------------------------------------------------
void
spriteFlushCameraRestore(void)
{
	RwCamera *was = s_flushCapCurCam;
	RwCamera *snapScene = s_flushCapSceneCam;
	RwCamera *scene = Scene.camera;
	RwCamera *now = (RwCamera*)RWSRCGLOBAL(curCamera);
	RwCamera *want = was ? was : scene;
	int restored = 0;
	if(now != want && want && want == scene && want == snapScene){
		if(now)
			RwCameraEndUpdate(now);
		restored = RwCameraBeginUpdate(want) ? 1 : 0;
	}
	// One bounded receipt on a live-camera mismatch: the snapshot's scene
	// camera is no longer the live authority (reflection/capture swap during
	// the flush -> snapshot stale, no restore), or the current camera moved
	// inside the window and was not brought back to the snapshot target
	// (foreign target or failed re-begin). A successful repair is left to
	// the [FlushCam] line below.
	if((snapScene != scene ||
	    (now != was && restored == 0 && now != want)) &&
	   dbglog_throttle("sf_camera"))
		dbglog("[SfCamera] mismatch snapScene=%p scene=%p was=%p now=%p "
		       "want=%p restored=%d",
		       (void*)snapScene, (void*)scene, (void*)was, (void*)now,
		       (void*)want, restored);
	// restored also fires the receipt when the repair moved the camera from
	// a NULL snapshot (now == was == NULL) to the scene camera.
	if((now != was || restored) && dbglog_throttle("flush_cam"))
		dbglog("[FlushCam] was=%p now=%p restored=%d", (void*)was, (void*)now,
		       restored);
	s_flushCapCurCam = NULL;
	s_flushCapSceneCam = NULL;
}

// ---------------------------------------------------------------------------
// Flush-entry depth contract (window only). The state that actually
// rasterises a deferred sprite batch is set at the FLUSH, so the flush entry
// is the last owner that can enforce the depth contract the corona body
// relies on. Inside a corona / point-light window (or while an outer shield
// capture is still open) the additive glow must be depth tested against
// geometry with the canonical compare; outside the window the world draw
// keeps its own pair and NOTHING is written.
//
// P4: the gate ALSO opens for a quiet-window world batch (the 0x70CF20
// hook's s_flushEntryWorldBatch flag, set when a non-empty batch is about to
// flush with no producer window open). That run previously skipped this
// contract entirely, so the leaked screen-space pair arrived at Capture and
// Close replayed it for the next consumer. The contract runs BEFORE Capture,
// so the canonical pair it pins is what the snapshot records - Close then
// persists canonical instead of re-installing the leak. Cloud sky-authored
// batches and the 0x701FE9 screen-space site keep the flag cleared.
//
// Read back first: only a real device diff is repaired and receipted. The
// write goes through ZState_ForceDepthTest (zstate.h is the single owner of
// the depth ids: it re-reads and pins through pipeL3Set), never a raw
// SetRenderState. A failed readback is not a known diff - leave the pair.
// ---------------------------------------------------------------------------
void
spriteFlushEntryDepthContract(void)
{
	// W8/W13 (docs/reports/legacy-faithful-plan.md §2.4): legacyFaithful
	// never enforces the flush-boundary depth contract / ZState pin.
	if(config != NULL && config->legacyFaithful != 0)
		return;
	if(!(g_inCoronasRender || g_inPointLightsRender ||
	     SpriteWindow_IsOpen(SPRITE_WIN_FLUSH) ||
	     s_flushEntryWorldBatch))
		return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	DWORD zen = 0, zf = 0;
	if(FAILED(dev->GetRenderState(D3DRS_ZENABLE, &zen)) ||
	   FAILED(dev->GetRenderState(D3DRS_ZFUNC, &zf)))
		return;
	if(zen != 0 && zf == (DWORD)D3DCMP_LESSEQUAL)
		return;	// contract already held: no write, no receipt
	if(dbglog_throttle("flush_z"))
		dbglog("[FlushZ] enforced was zen=%u zf=%u", (unsigned)zen,
		       (unsigned)zf);
	ZState_ForceDepthTest("FlushZ");
}

