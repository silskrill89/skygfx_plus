// =============================================================================
// postfx_frontbuffer.cpp - front-buffer copy coalescing (the UFB tracking
// window and the camera -> front-buffer blit), split out of postfx.cpp.
//
// Pure code move out of postfx.cpp - no behaviour change: every definition is
// byte-identical to the original. Linkage edits in this step: `static` stripped
// from UFB_BeginWindow and UFB_EndWindow (called from postfx.cpp, declared in
// postfx_internal.h). The s_ufb*/g_ufb* coalescing state stays file-scope in
// this TU (the two debug counters were already external).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_receipts.h"	// DumpCurrentRT
#include "postfx_internal.h"

// --- Front-buffer copy coalescing -------------------------------------------
// UpdateFrontBuffer blits the whole camera raster into the padded front buffer
// (~8 MP at 1920x1080) and flips the camera End/Begin around it. Several
// passes call it back-to-back with NO camera write in between (a pass's
// end-sync followed by the next pass's start-sync), so those copies are pure
// waste. s_ufbCamGen is bumped by every pass that renders into the camera
// raster; a copy is skipped while the generation still matches the one the
// last successful copy captured.
//
// Tracking is WINDOWED: outside a window (Radiosity, PS2 IR/NV, ...) copies
// behave exactly as before, because those paths are not audited for camera
// writes. Inside a window, when in doubt BUMP: an extra copy costs bandwidth,
// a missed one shows a stale frame.
static unsigned s_ufbCamGen = 0;            // bumped on camera-raster writes
static unsigned s_ufbSyncedGen = 0;         // generation captured by last copy
static RwRaster *s_ufbSyncedCamRas = NULL;  // camera raster of last copy
static RwRaster *s_ufbSyncedFB = NULL;      // front buffer of last copy
static unsigned s_ufbSyncedCamSig = 0;      // cam raster shape/format of last copy
static unsigned s_ufbSyncedFbSig = 0;       // front-buffer shape/format of last copy
static unsigned s_ufbWindowDepth = 0;       // nested tracking-window depth
static unsigned s_ufbWindowCopies = 0;      // copies in the current window
static unsigned s_ufbWindowSkips = 0;       // coalesced calls in the window
// Debug counters (debugger/menu): last completed window, logged throttled.
unsigned g_ufbCopiesLastWindow = 0;
unsigned g_ufbSkipsLastWindow = 0;

// Shape/format signature for the coalescing key: a same-pointer raster whose
// desc changed (reallocated in place / stride-format swap) must not coalesce.
static unsigned
UfbRasterSig(const RwRaster *ras)
{
	if(!ras)
		return 0;
	unsigned h = 2166136261u;
	h = (h ^ (unsigned)ras->width) * 16777619u;
	h = (h ^ (unsigned)ras->height) * 16777619u;
	h = (h ^ (unsigned)ras->depth) * 16777619u;
	h = (h ^ (unsigned)ras->stride) * 16777619u;
	h = (h ^ (unsigned)ras->cType) * 16777619u;
	h = (h ^ (unsigned)ras->cFormat) * 16777619u;
	return h;
}

// Bounded [UFBOut] receipt: one line per dbglog throttle window covering the
// copy outcome, source/dest raster shape (format/row-pitch/depth/type) and the
// RT0 left bound afterwards (rt0ok=0 means the camera restore did not land on
// a camRas-sized surface). Diagnostic only; never changes state.
static void
UfbOutReceipt(const char *outcome, RwRaster *camRas, RwRaster *fb, RwRaster *copyResult)
{
	if(!dbglog_throttle("ufb_out"))
		return;
	int rtW = 0, rtH = 0, rtFmt = -1;
	DWORD scissor = 0xFFFFFFFFu, blend = 0xFFFFFFFFu;
	IDirect3DDevice9 *dev = d3d9device;
	if(dev){
		dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissor);
		dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
		IDirect3DSurface9 *rt0 = NULL;
		if(SUCCEEDED(dev->GetRenderTarget(0, &rt0)) && rt0){
			D3DSURFACE_DESC d;
			if(SUCCEEDED(rt0->GetDesc(&d))){
				rtW = (int)d.Width;
				rtH = (int)d.Height;
				rtFmt = (int)d.Format;
			}
		}
		if(rt0)
			rt0->Release();	// release even if GetRenderTarget reported failure
	}
	const int rt0Ok = (camRas && rtW == camRas->width && rtH == camRas->height) ? 1 : 0;
	dbglog("[UFBOut] %s cam=%p %dx%d d=%d str=%d fmt=0x%02X type=%d | fb=%p %dx%d d=%d str=%d fmt=0x%02X type=%d | res=%p rt0=%dx%d fmt=%d rt0ok=%d scissor=%lu blend=%lu",
		outcome,
		(void*)camRas, camRas ? camRas->width : 0, camRas ? camRas->height : 0,
		camRas ? camRas->depth : 0, camRas ? camRas->stride : 0,
		camRas ? (unsigned)camRas->cFormat : 0u,
		camRas ? (int)(camRas->cType & rwRASTERTYPEMASK) : 0,
		(void*)fb, fb ? fb->width : 0, fb ? fb->height : 0,
		fb ? fb->depth : 0, fb ? fb->stride : 0,
		fb ? (unsigned)fb->cFormat : 0u,
		fb ? (int)(fb->cType & rwRASTERTYPEMASK) : 0,
		(void*)copyResult, rtW, rtH, rtFmt, rt0Ok,
		(unsigned long)scissor, (unsigned long)blend);
}

void UFB_MarkCameraDirty(void){ s_ufbCamGen++; }

void UFB_BeginWindow(void)
{
	if(s_ufbWindowDepth++ == 0){
		// Boundary: untracked writers (scene, HUD, SSAO, PipeChain, ...) may
		// have touched the camera since the last copy. Force the first copy.
		s_ufbCamGen++;
		s_ufbWindowCopies = 0;
		s_ufbWindowSkips = 0;
	}
}

void UFB_EndWindow(void)
{
	if(s_ufbWindowDepth == 0)
		return;
	if(--s_ufbWindowDepth == 0){
		g_ufbCopiesLastWindow = s_ufbWindowCopies;
		g_ufbSkipsLastWindow = s_ufbWindowSkips;
		if(dbglog_throttle("ufb_stats"))
			dbglog("[PostFX] UpdateFrontBuffer: %u copies, %u coalesced (last window)",
				g_ufbCopiesLastWindow, g_ufbSkipsLastWindow);
	}
}

// The camera -> front-buffer blit itself (EndUpdate / push / RenderFast /
// pop / BeginUpdate). POD-only so it can hold the __try: UpdateFrontBuffer
// carries a PerfTimer now, and a function with both SEH and an object that
// needs unwinding is C2712. Returns the RenderFast result (NULL on failure).
static RwRaster *
UpdateFrontBufferBlit(RwRaster *camRas)
{
	RwCameraEndUpdate(Scene.camera);
	// Fault-safety: a fault between EndUpdate and BeginUpdate strands the
	// camera (nothing later this frame can draw through it). __finally
	// re-pairs the flip on EVERY exit and pops a raster context left pushed
	// by a mid-blit fault.
	RwRaster *copyResult = NULL;
	// volatile: read in __finally after being written in __try (MSVC SEH
	// requires it so the value is not cached in a register across the fault).
	volatile bool ctxPushed = false;
	volatile bool scissorSaved = false;
	volatile bool vtxAlphaSaved = false;
	DWORD savedScissor = FALSE;
	RwUInt32 savedVtxAlpha = (RwUInt32)TRUE;
	IDirect3DDevice9 *dev = d3d9device;
	__try {
		// The blit is a full-target replace. A scissor rect leaked by an
		// earlier pass would clip the copy to that rect (partial copy, stale
		// remainder) and a leaked alpha blend would accumulate instead of
		// replacing. Scissor has no rw twin: save/restore raw. Vertex alpha
		// goes through the rw cache so the driver pending state stays in sync.
		if(dev && SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &savedScissor))){
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
			scissorSaved = true;
		}
		if(RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &savedVtxAlpha)){
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
			vtxAlphaSaved = true;
		}
		RwRasterPushContext(CPostEffects::pRasterFrontBuffer);
		ctxPushed = true;
		copyResult = RwRasterRenderFast(camRas, 0, 0);
		RwRasterPopContext();
		ctxPushed = false;
	} __finally {
		if(ctxPushed)
			RwRasterPopContext();
		if(vtxAlphaSaved)
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)savedVtxAlpha);
		if(scissorSaved && dev)
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
		if(!RwCameraBeginUpdate(Scene.camera)){
			if(dbglog_first("ufb_begfail"))
				dbglog("[UFBOut] RwCameraBeginUpdate FAILED after front-buffer blit - camera left un-begun");
		}
	}
	return copyResult;
}

void
CPostEffects::UpdateFrontBuffer(void)
{
	if(!CPostEffects::pRasterFrontBuffer){
		dbglog("[PostFX] WARNING: UpdateFrontBuffer pRasterFrontBuffer is NULL!");
		return;
	}
	if(!Scene.camera){
		dbglog("[PostFX] WARNING: UpdateFrontBuffer Scene.camera is NULL!");
		return;
	}
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas){
		dbglog("[PostFX] WARNING: UpdateFrontBuffer camera raster is NULL!");
		return;
	}
	RwRaster *fb = CPostEffects::pRasterFrontBuffer;
	// Raster sanity: RenderFast at (0,0) requires valid source/dest dims. If
	// the camera raster aliases the front buffer a self-blit is undefined;
	// if the camera raster is LARGER than the front buffer the blit is clipped
	// (partial copy with a stale remainder). Both bail before any flip.
	if(fb == camRas){
		if(dbglog_throttle("ufb_invalid"))
			dbglog("[PostFX] UpdateFrontBuffer SKIP: camRas == pRasterFrontBuffer (%p)", (void*)fb);
		UfbOutReceipt("skip_alias", camRas, fb, NULL);
		return;
	}
	if(fb->width < 1 || fb->height < 1 || camRas->width < 1 || camRas->height < 1){
		if(dbglog_throttle("ufb_invalid"))
			dbglog("[PostFX] UpdateFrontBuffer SKIP: invalid raster dims cam=%dx%d fb=%dx%d",
				camRas->width, camRas->height, fb->width, fb->height);
		UfbOutReceipt("skip_invalid", camRas, fb, NULL);
		return;
	}
	if(camRas->width > fb->width || camRas->height > fb->height){
		if(dbglog_throttle("ufb_fbsmall"))
			dbglog("[PostFX] UpdateFrontBuffer SKIP: camRas %dx%d exceeds pRasterFrontBuffer %dx%d (partial copy)",
				camRas->width, camRas->height, fb->width, fb->height);
		UfbOutReceipt("skip_fbsmall", camRas, fb, NULL);
		return;
	}
	// Screen-size doctrine: the camera raster is NOT a stable screen-size
	// source mid-chain. When a geometry pass (envmap/reflection) temporarily
	// points it at a non-screen raster, copying that at 0,0 into the padded
	// front buffer composites the wrong region -> blocky colour rectangles
	// across the interior. Bail the copy; the next postfx entry re-syncs.
	int ufbScrW = 0, ufbScrH = 0;
	if(GetScreenSize(&ufbScrW, &ufbScrH) &&
	   (camRas->width != ufbScrW || camRas->height != ufbScrH)){
		if(dbglog_throttle("ufb_mismatch"))
			dbglog("[PostFX] UpdateFrontBuffer SKIP: camRas %dx%d != screen %dx%d (transient raster)",
				camRas->width, camRas->height, ufbScrW, ufbScrH);
		UfbOutReceipt("skip_mismatch", camRas, fb, NULL);
		return;
	}
	// Coalesce: no camera-raster write since the last successful copy and the
	// same rasters (same shape/format signature) are bound -> the front buffer
	// already holds this frame. Skipping also skips the camera End/Begin flip,
	// which is the point.
	unsigned camSig = UfbRasterSig(camRas);
	unsigned fbSig = UfbRasterSig(fb);
	if(s_ufbWindowDepth > 0 &&
	   s_ufbCamGen == s_ufbSyncedGen &&
	   s_ufbSyncedCamRas == camRas &&
	   s_ufbSyncedFB == fb &&
	   s_ufbSyncedCamSig == camSig &&
	   s_ufbSyncedFbSig == fbSig){
		s_ufbWindowSkips++;
		if(dbglog_throttle("ufb_coalesce"))
			dbglog("[PostFX] UpdateFrontBuffer: coalesced (camera raster unchanged since last copy)");
		UfbOutReceipt("coalesce", camRas, fb, NULL);
		return;
	}
	if(dbglog_throttle("ufb_copy"))
		dbglog("[PostFX] UpdateFrontBuffer pRasFB=%p(%dx%d) camRas=%p(%dx%d)",
			fb, RwRasterGetWidth(fb), RwRasterGetHeight(fb),
			camRas, camRas->width, camRas->height);
	// PERF: the blit is the expensive part (full-frame copy + the camera
	// End/Begin flip). The scope closes on every exit of the helper, including
	// a mid-blit fault (PerfTimer destructor).
	RwRaster *copyResult;
	{
		PERF_SCOPE("UpdateFrontBuffer");
		copyResult = UpdateFrontBufferBlit(camRas);
	}

	s_ufbWindowCopies++;
	if(copyResult){
		// Only a completed copy makes the front buffer current.
		s_ufbSyncedGen = s_ufbCamGen;
		s_ufbSyncedCamRas = camRas;
		s_ufbSyncedFB = fb;
		s_ufbSyncedCamSig = camSig;
		s_ufbSyncedFbSig = fbSig;
	}
	UfbOutReceipt(copyResult ? "copy_ok" : "copy_fail", camRas, fb, copyResult);

	// Debug dump: verify the camera→FB copy actually happened
	if(config && config->postfxDumpDebug && g_postfxDumpFrame < 5){
		if(!copyResult)
			dbglog("[Dump] UpdateFrontBuffer: RwRasterRenderFast returned NULL (copy failed)");
		DumpCurrentRT("fb_after_copy");
	}
}
