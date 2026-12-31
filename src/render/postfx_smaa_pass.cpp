// =============================================================================
// postfx_smaa_pass.cpp - CPostEffects::DrawSMAA split out of postfx.cpp.
//
// Pure code move out of postfx.cpp - no behaviour change: the moved
// definition is byte-identical to the original (plus this header).
// Linkage edits in this step: none - CPostEffects::DrawSMAA was already
// external (static member declared in skygfx.h); the function-local statics
// (smaaFrameCount, smaaFirstFrame, prevCamPos, prevCamMatrix, camInitialized)
// and their default values move with the function verbatim. This TU consumes
// postfx_smaa.cpp, postfx_guard.cpp, postfx_utils.cpp, postfx_state.cpp and
// postfx_temporal.h seams via postfx_internal.h.
//
// Plan waiver (docs/reports/postfx-slim-plan.md section 7): single function
// >550 lines -> one-function TU; the stage-2 internal-stage refactor is a
// separate labelled step, not part of this pure move.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "depthhook.h"

// RAII guard for the raw D3D9 state DrawSMAA writes with no rw twin:
//   - D3DRS_SCISSORTESTENABLE is forced off (a scissor rect left enabled by an
//     earlier pass clips the scene copy and every SMAA fullscreen draw), and
//     the entry enable + rect are restored on EVERY exit (normal, early bail,
//     smaaGuardBail, the FATAL raster-NULL path).
//   - sampler states on stages 1..4 (area/search/velocity/depth/history) are
//     raw-written by the passes; restore the entry tuple so the next frame's
//     geometry is not left sampling clamped/point.
// POD members only; DrawSMAA contains no __try so a dtor here is C2712-safe.
struct SmaaStateGuard {
	IDirect3DDevice9 *dev;
	DWORD oldScissorEnable;
	bool haveScissorEnable;
	RECT oldScissorRect;
	bool haveScissorRect;
	// Stages 1..4 x (ADDRESSU, ADDRESSV, MINFILTER, MAGFILTER) — the only
	// sampler states SMAA passes actually modify (#5: no MIPFILTER writes).
	DWORD oldSampler[4][4];
	bool samplerSaved[4];

	explicit SmaaStateGuard(IDirect3DDevice9 *d)
		: dev(d), oldScissorEnable(FALSE), haveScissorEnable(false), haveScissorRect(false)
	{
		for(int s = 0; s < 4; s++)
			samplerSaved[s] = false;
		if(!dev)
			return;
		if(SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &oldScissorEnable)))
			haveScissorEnable = true;
		if(SUCCEEDED(dev->GetScissorRect(&oldScissorRect)))
			haveScissorRect = true;
		if(oldScissorEnable && dbglog_throttle("smaa_scissor"))
			dbglog("[SMAA] anomaly: scissor(raw) enabled at entry -> disabled for SMAA");
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
		static const D3DSAMPLERSTATETYPE ids[4] = {
			D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV,
			D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER
		};
		for(int s = 0; s < 4; s++){
			bool ok = true;
			for(int k = 0; k < 4; k++){
				oldSampler[s][k] = 0;
				if(FAILED(dev->GetSamplerState(s + 1, ids[k], &oldSampler[s][k])))
					ok = false;
			}
			samplerSaved[s] = ok;
		}
	}
	~SmaaStateGuard()
	{
		if(!dev)
			return;
		static const D3DSAMPLERSTATETYPE ids[4] = {
			D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV,
			D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER
		};
		for(int s = 0; s < 4; s++){
			if(!samplerSaved[s])
				continue;
			for(int k = 0; k < 4; k++)
				dev->SetSamplerState(s + 1, ids[k], oldSampler[s][k]);
		}
		if(haveScissorRect)
			dev->SetScissorRect(&oldScissorRect);
		if(haveScissorEnable)
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, oldScissorEnable);
	}
};

void
CPostEffects::DrawSMAA(void)
{
	IDirect3DDevice9 *dev = d3d9device;

	// Guard: SMAA disabled or shaders not loaded
	if(postfx_lf() || !config->smaaEnable || !SMAA_Edge || !SMAA_BlendWeight || !SMAA_BlendNeighbor){
		// When SMAA is disabled, release resources so they're recreated cleanly on re-enable
		if(g_smaaRtWidth != 0 || g_smaaRtHeight != 0){
			ReleaseSMAAStaticResources();
			dbglog("[SMAA] Disabled — released resources (Edge=%p BlendW=%p BlendN=%p)",
				SMAA_Edge, SMAA_BlendWeight, SMAA_BlendNeighbor);
		}
		return;
	}

	// Guard: front buffer not ready
	if(pRasterFrontBuffer == NULL){
		if(dbglog_throttle("smaa_skip"))
			dbglog("[SMAA] SKIP: pRasterFrontBuffer=NULL");
		return;
	}

	// Guard: device state invalid
	if(!CheckDeviceState()){
		if(dbglog_throttle("smaa_skip"))
			dbglog("[SMAA] SKIP: CheckDeviceState failed");
		return;
	}

	// Guard: D3D9 device not available
	if(!dev){
		if(dbglog_throttle("smaa_skip"))
			dbglog("[SMAA] SKIP: d3d9device=NULL");
		return;
	}

	// All intermediates + metrics live on the camera raster's texel grid.
	// Size SMAA rasters to the camera raster, not pRasterFrontBuffer (which
	// is 2048x2048 while camera is 1920x1080). Using pRasterFrontBuffer size
	// wastes memory+bandwidth and the extra pixels are never sampled (viewports
	// are set to camera dimensions in the SMAA passes).
	RwRaster *camRasForSize = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!camRasForSize){ if(dbglog_throttle("smaa_skip")) dbglog("[SMAA] SKIP: camRas=NULL"); return; }
	int w = camRasForSize->width;
	int h = camRasForSize->height;
	if(w < 8 || h < 8){ if(dbglog_throttle("smaa_skip")) dbglog("[SMAA] SKIP: dims too small %dx%d", w, h); return; }

	// Trusted-screen-size guard (same doctrine as depthhook.cpp's
	// DpGetTrustedScreenSize): the LIVE camera raster can transiently report
	// the IBL/classify size during pipeline swaps. SMAA keys its whole raster
	// pool + the resolutionChanged teardown off these dims, so a transient
	// mismatch would tear the pool down mid-swap. Bail (retry next frame)
	// when the camera raster disagrees with RsGlobal.
	{
		int trustedW = 0, trustedH = 0;
		if(SmaaGetTrustedScreenSize(&trustedW, &trustedH) &&
		   (w != trustedW || h != trustedH)){
			if(dbglog_throttle("smaa_skip"))
				dbglog("[SMAA] SKIP: camera raster %dx%d != trusted screen %dx%d",
					w, h, trustedW, trustedH);
			return;
		}
	}

	// Guard: skip first 2 frames to let the game's entity pool initialize.
	// SMAA Pass2 calls RwIm2DRenderIndexedPrimitive which triggers the game's
	// text/entity rendering pipeline. On frame 1-2, the entity pool at [0xB4E9E0]
	// has slots with NULL data pointers, causing a crash at 0x7F9ECB.
	static int smaaFrameCount = 0;
	smaaFrameCount++;
	if(smaaFrameCount <= 2){
		dbglog("[SMAA] SKIP: frame %d, letting game init entity pool", smaaFrameCount);
		return;
	}

	// --- First-frame / resolution-change detailed log ---
	// NOTE: resolution-change check MUST come before the s_smaaBroken check
	// because resolution change resets the broken flag, allowing retry after
	// device reset (alt-tab).
	static bool smaaFirstFrame = true;
	bool resolutionChanged = (g_smaaRtWidth != w || g_smaaRtHeight != h);

	if(smaaFirstFrame || resolutionChanged){
		static const float thresholds[] = { 0.15f, 0.1f, 0.1f, 0.05f };
		static const float maxSearchSteps[] = { 4.0f, 8.0f, 16.0f, 32.0f };
		// SMAA internal constants: HIGH preset, temporal always on
		static const int kSmaaPreset = 2; // HIGH
		int preset = kSmaaPreset;
		dbglog("[SMAA-DIAG] === INIT/FIRST-FRAME ===");
		dbglog("[SMAA-DIAG] pRasterFrontBuffer=%p %dx%d depth=%d",
			pRasterFrontBuffer, w, h, pRasterFrontBuffer->depth);
		RwRaster *camRas = RwCameraGetRaster(Scene.camera);
		dbglog("[SMAA-DIAG] camRaster=%p %dx%d", camRas,
			camRas ? RwRasterGetWidth(camRas) : 0, camRas ? RwRasterGetHeight(camRas) : 0);
		dbglog("[SMAA-DIAG] Edge=%p EdgeMotionDepth=%p BlendW=%p BlendN=%p Temporal=%p",
			SMAA_Edge, SMAA_EdgeMotionDepth, SMAA_BlendWeight, SMAA_BlendNeighbor, SMAA_Temporal);
		dbglog("[SMAA-DIAG] preset=%d thresh=%.3f searchSteps=%.0f temporal=1",
			preset, thresholds[preset], maxSearchSteps[preset]);
		dbglog("[SMAA-DIAG] velocityTex=%p prevFrame=%p",
			g_velocityTex, g_smaaPrevFrameRaster);
		smaaFirstFrame = false;
	}

	// Recreate rasters if resolution changed (must happen before broken check
	// so resolution change can reset the broken flag and retry)
	if(resolutionChanged){
		dbglog("[SMAA-DIAG] RESOLUTION CHANGE %dx%d -> %dx%d (destroying all rasters)",
			g_smaaRtWidth, g_smaaRtHeight, w, h);
		// Ownership rule (same as ReleaseSMAAStaticResources): a RwTexture
		// OWNS its raster - RwTextureDestroy frees it - so the texture-wrapped
		// rasters must NOT be destroyed again. The previous "destroy the
		// textures first, then the rasters" rule double-freed them.
		ReleaseTexOwnedRaster(&g_smaaBlendTexRW, &g_smaaBlendRaster);
		ReleaseTexOwnedRaster(&g_smaaPrevFrameTexRW, &g_smaaPrevFrameRaster);
		if(g_smaaEdgeRaster){ UntrackRaster(g_smaaEdgeRaster); RwRasterDestroy(g_smaaEdgeRaster); g_smaaEdgeRaster = NULL; }
		if(g_smaaSceneRaster){ UntrackRaster(g_smaaSceneRaster); RwRasterDestroy(g_smaaSceneRaster); g_smaaSceneRaster = NULL; }
		g_smaaRtWidth = w; g_smaaRtHeight = h;
		s_smaaRastersInitialized = false;
		s_smaaPendingInit = false;
		s_smaaBroken = false;
		s_smaaInitFailStreak = 0; // resolution change: fresh retry budget
		g_smaaHistoryValid = false;
	}

	// Check for permanent broken state (init failed previously).
	// Resolution-change reset above clears this, allowing retry on alt-tab.
	if(s_smaaBroken){
		if(dbglog_throttle("smaa_broken"))
			dbglog("[SMAA] SKIP: permanently broken (init failed), will not retry until resolution change");
		return;
	}

	// SMAA rasters are CAMERA-sized (w x h = camRas dims) and are CREATED in
	// SMAATryInitRasters() (called from RenderScene_before), never here:
	// RW 3.6's D3D9 driver faults creating render-target textures mid-frame
	// (crash 0x7F9ECB). SMAA sampling doctrine (see g_smaaSceneRaster
	// comment): all SMAA rasters are camera-sized with content filling
	// UV 0..1, drawn with s_ffQuad (UV 0..1, positions 0..w x 0..h). The
	// scene input is a camera-sized copy of the front buffer's valid
	// sub-rect (the FB itself is padded 2048x2048 and only correct under
	// colorfilterVerts' 0..2048 positions — under a UV 0..1 quad it would
	// sample stretched).
	if(!g_smaaEdgeRaster || !g_smaaBlendRaster || !g_smaaPrevFrameRaster || !g_smaaSceneRaster){
		s_smaaPendingInit = true;
		if(dbglog_throttle("smaa_pending"))
			dbglog("[SMAA] SKIP: rasters not created yet, deferred to SMAATryInitRasters");
		return;
	}

	// Self-check (bug 5): every SMAA raster must be camera-sized. A stale
	// raster — resolution change that destroyed/recreated only some of them,
	// a device Reset that dropped one, or a partial recreate after alt-tab —
	// makes UV 0..1 address the wrong texel grid: edge/blend/history then
	// sample a sub-rect (or a stretched copy) and the artifact shows as
	// residual edging/ghosting. Fail CLOSED: latch s_smaaBroken so SMAA
	// self-skips until the next resolution change instead of drawing a
	// wrong image.
	{
		struct { RwRaster *r; const char *n; } chk[4] = {
			{ g_smaaEdgeRaster,    "edge"    },
			{ g_smaaBlendRaster,   "blend"   },
			{ g_smaaPrevFrameRaster,"prevFrame" },
			{ g_smaaSceneRaster,   "scene"   },
		};
		for(int i = 0; i < 4; i++){
			RwRaster *r = chk[i].r;
			if(r && (r->width != w || r->height != h)){
				dbglog("[SMAA] SELF-SKIP: %s raster %dx%d != camera %dx%d (stale, latching broken until resolution change)",
					chk[i].n, r->width, r->height, w, h);
				s_smaaBroken = true;
				return;
			}
		}
	}

	// Deferred force-init: set the pending flag so SMAATryInitRasters() (called
	// from RenderScene_before, outside the main camera's BeginUpdate) will
	// create the D3D9 surfaces via the scratch camera. Cannot do it inline
	// because RW 3.6's D3D9 driver crashes when creating render-target
	// textures while the device is in an active render state (mid-frame).
	// Bail out this frame — the SMAA pass will run next frame after init.
	if(!s_smaaRastersInitialized && g_smaaEdgeRaster && g_smaaBlendRaster &&
	   g_smaaPrevFrameRaster && g_smaaSceneRaster){
		s_smaaPendingInit = true;
		if(dbglog_throttle("smaa_pending"))
			dbglog("[SMAA] SKIP: rasters pending init, will run next frame");
		return;
	} else if(!s_smaaRastersInitialized) {
		// Rasters not created yet (shouldn't happen, but be safe)
		if(dbglog_throttle("smaa_skip"))
			dbglog("[SMAA] SKIP: rasters not created yet");
		return;
	}

	// Verify all rasters have valid D3D9 surfaces before proceeding
	if(!RasterEnsureSurfaceReady(g_smaaEdgeRaster, "SMAA") ||
	   !RasterEnsureSurfaceReady(g_smaaBlendRaster, "SMAA") ||
	   !RasterEnsureSurfaceReady(g_smaaPrevFrameRaster, "SMAA") ||
	   !RasterEnsureSurfaceReady(g_smaaSceneRaster, "SMAA")){
		if(dbglog_throttle("smaa_nosurf"))
			dbglog("[SMAA] SKIP: rasters not surface-ready, will retry next frame");
		return;
	}

	// Pause/menu gate (#5): skip scene copy + all SMAA passes while paused/menu.
	// Uses existing menu/pause helper but excludes cutscene (cutscene keeps SMAA).
	// Placed before SmaaStateGuard so no raw state is touched on the skip path.
	if(IsGameInMenuOrPaused() && !PostFxCutsceneActive()){
		if(dbglog_throttle("smaa_pause_skip"))
			dbglog("[SMAA] SKIP: paused/menu (cutscene=0) — scene copy + passes skipped");
		// History would be stale across a pause; invalidate so resume seeds cleanly.
		g_smaaHistoryValid = false;
		return;
	}

	// Raw scissor + sampler guard for everything below (scene copy assumes the
	// scissor test is off; passes 1..3 raw-write sampler stages 1..4). Restored
	// on every exit path, after the final RT/state restore.
	SmaaStateGuard smaaState(dev);

	// Refresh the camera-sized scene copy from the front buffer's VALID
	// sub-rect. UpdateFrontBuffer just synced camRas -> FB (DrawFinalEffects
	// :3066), so the camera draw buffer holds the identical final graded
	// frame at 1:1 — copy from it (same-size blit, no padded-region math).
	// Same EndUpdate/PushContext/RenderFast/Pop/BeginUpdate idiom as
	// DrawIVGrade's frame copy. Fail-open: skip SMAA this frame on failure.
	{
		RwRaster *sceneSrc = RwCameraGetRaster(Scene.camera);
		if(!sceneSrc){
			if(dbglog_throttle("smaa_skip")) dbglog("[SMAA] SKIP: scene copy src NULL");
			return;
		}
		CameraScope camScope;
		cameraScopeInit(&camScope, "smaa_scene_copy");
		cameraScopeSuspend(&camScope, Scene.camera, "smaa_scene_copy");
		RwRasterPushContext(g_smaaSceneRaster);
		RwRaster *copyResult = RwRasterRenderFast(sceneSrc, 0, 0);
		RwRasterPopContext();
		bool reopened = cameraScopeBind(&camScope, NULL); // checked reopen
		if(!copyResult || !reopened){
			dbglog("[SMAA] scene copy failed (RenderFast %p, reopen %d), skipping SMAA this frame",
				copyResult, (int)reopened);
			return;
		}
	}

	// UV 0..1 fullscreen quad on the camera texel grid — ALL SMAA draws use
	// this instead of colorfilterVerts (hardcoded 2048x2048 quad whose
	// visible window spans only UV 0..0.9375 x 0..0.5273, correct for the
	// padded FB but wrong for every camera-sized SMAA raster).
	SetupFullscreenQuad((float)w, (float)h);

	// Save/restore D3D9 state around all SMAA passes + texture creation.
	// Must be BEFORE area/search tex generation — those leave D3D9 state dirty,
	// and we need Restore to capture the original game state, not the post-creation state.
	// Raw geom states first: the rw-only Store/Set below cannot capture (or
	// later undo) the raw D3DRS writes at the pass0 block (ALPHATEST/CULL/
	// ZENABLE/ZWRITE off) — every other postfx pass pairs them like this.
	s_smaaRawGeomSaved = SaveRawGeomStates(s_smaaRawGeom);
	ImmediateModeRenderStatesStore();
	ImmediateModeRenderStatesSet();

	// Create D3D textures for area/search lookup. Gate each texture on its
	// own NULL (not just areaTex): if Area succeeded and Search failed once,
	// the old outer `!g_smaaAreaTex` guard never retried Search for the rest
	// of the session. Each generator no-ops when its out pointer is set.
	if(!g_smaaAreaTex || !g_smaaSearchTex){
		if(dev){
			extern void GenerateSMAAAreaTex(IDirect3DDevice9*, IDirect3DTexture9**);
			extern void GenerateSMAASearchTex(IDirect3DDevice9*, IDirect3DTexture9**);
			if(!g_smaaAreaTex)
				GenerateSMAAAreaTex(dev, &g_smaaAreaTex);
			if(!g_smaaSearchTex)
				GenerateSMAASearchTex(dev, &g_smaaSearchTex);
			dbglog("[SMAA-DIAG] Generated areaTex=%p searchTex=%p", g_smaaAreaTex, g_smaaSearchTex);
		}
	}

	// Camera movement tracking for temporal stabilization
	static CVector prevCamPos = {0, 0, 0};
	static RwMatrix prevCamMatrix = {0};
	static bool camInitialized = false;

	RwMatrix *camMatrix = NULL;
	RwFrame *camFrame = Scene.camera ? RwCameraGetFrame(Scene.camera) : NULL;
	if(camFrame)
		camMatrix = RwFrameGetLTM(camFrame);
	
	CVector camPos = {0, 0, 0};
	if(camMatrix)
		camPos = {camMatrix->pos.x, camMatrix->pos.y, camMatrix->pos.z};

	float cameraVelocity = 0.0f;
	float cameraRotation = 0.0f;

	if(camInitialized && camMatrix){
		float dx = camPos.x - prevCamPos.x;
		float dy = camPos.y - prevCamPos.y;
		float dz = camPos.z - prevCamPos.z;
		cameraVelocity = sqrtf(dx*dx + dy*dy + dz*dz);

		// Normalize both forward vectors so the dot is a true cosine (the
		// rotation/acosf metric). Guard the reciprocal length against zero with the
		// project pattern max(x, 1e-7f): a degenerate 'at' vector would divide to
		// NaN, which SM3.0 renders as black. CPU-side math, keeps ps_3_0 legal.
		float curLen = sqrtf(camMatrix->at.x * camMatrix->at.x +
		                     camMatrix->at.y * camMatrix->at.y +
		                     camMatrix->at.z * camMatrix->at.z);
		float prvLen = sqrtf(prevCamMatrix.at.x * prevCamMatrix.at.x +
		                     prevCamMatrix.at.y * prevCamMatrix.at.y +
		                     prevCamMatrix.at.z * prevCamMatrix.at.z);
		float invCur = 1.0f / max(curLen, 1e-7f);
		float invPrv = 1.0f / max(prvLen, 1e-7f);
		float dot = (camMatrix->at.x * invCur) * (prevCamMatrix.at.x * invPrv) +
		            (camMatrix->at.y * invCur) * (prevCamMatrix.at.y * invPrv) +
		            (camMatrix->at.z * invCur) * (prevCamMatrix.at.z * invPrv);
		cameraRotation = 1.0f - max(-1.0f, min(1.0f, dot));
	}

	if(camMatrix){
		prevCamPos = camPos;
		prevCamMatrix = *camMatrix;
		camInitialized = true;
	}

	float cameraMovement = min(1.0f, (cameraVelocity * 0.1f) + (cameraRotation * 2.0f));

	// SMAA preset parameters — internal constants (HIGH preset)
	static const float thresholds[] = { 0.15f, 0.1f, 0.1f, 0.05f };
	static const float maxSearchSteps[] = { 4.0f, 8.0f, 16.0f, 32.0f };
	static const int kSmaaPreset = 2; // HIGH
	float smaaThreshold = thresholds[kSmaaPreset];
	float smaaSearchSteps = maxSearchSteps[kSmaaPreset];
	float screenParams[4] = { (float)w, (float)h, 1.0f/max((float)w, 1e-7f), 1.0f/max((float)h, 1e-7f) };

	// Save original camera raster (the draw buffer — back buffer)
	RwRaster *drawBuffer = RwCameraGetRaster(Scene.camera);
	int camW = drawBuffer ? RwRasterGetWidth(drawBuffer) : w;
	int camH = drawBuffer ? RwRasterGetHeight(drawBuffer) : h;

	// Hoisted guard: cover the Pass0-3 setup windows (RwTextureCreate, RT
	// switches) that run outside the SEH helpers. Helpers save/restore this
	// flag so the hoist survives across passes. Every return below clears it.
	g_inGuardedIm2DPass = 1;

	// Log pre-pass D3D9 state
	IDirect3DSurface9 *rt0 = NULL;
	dev->GetRenderTarget(0, &rt0);
	if(dbglog_throttle("smaaPre"))
		dbglog("[SMAA-DIAG] PRE-PASS: drawBuf=%p(%dx%d) pRFB=%p(%dx%d) RT0=%p cam=%p",
			drawBuffer, drawBuffer ? drawBuffer->width : 0, drawBuffer ? drawBuffer->height : 0,
			pRasterFrontBuffer, w, h, rt0, Scene.camera);
	if(rt0) rt0->Release();

	// ---- Pass 0: Edge + Motion + Depth Detection ----
	if(dbglog_throttle("smaaP0s"))
		dbglog("[SMAA-DIAG] Pass0-START: cam=%p camFrame=%p drawBuf=%p",
			Scene.camera,
			Scene.camera ? RwCameraGetFrame(Scene.camera) : NULL,
			drawBuffer);

	// RW-native RT switching — no camera Begin/EndUpdate, no raw surface handles.
	if(!g_smaaEdgeRaster || !g_smaaBlendRaster || !g_smaaPrevFrameRaster){
		dbglog("[SMAA-DIAG] FATAL: intermediate rasters NULL (edge=%p blend=%p prev=%p)",
			g_smaaEdgeRaster, g_smaaBlendRaster, g_smaaPrevFrameRaster);
		g_inGuardedIm2DPass = 0;
		g_renderPhase = "";
		ImmediateModeRenderStatesReStore();
		smaaRestoreRawGeom();
		return;
	}

	// Intermediates are camera-sized; keep rasterization on the camera
	// viewport so the quad writes the same texel region its UVs address
	// (s_ffQuad: positions 0..w x 0..h = UV 0..1 on a w x h raster).
	D3DVIEWPORT9 vpSaved;
	dev->GetViewport(&vpSaved);
	D3DVIEWPORT9 vpCam = { 0, 0, (DWORD)camW, (DWORD)camH, 0.0f, 1.0f };

	g_renderPhase = "smaa_p0_rt";
	if(!guardedSetRT(g_smaaEdgeRaster, "smaa_p0_rt")){
		// Guarded fault (or NULL raster) — fail open this frame, latch broken.
		smaaGuardBail(dev, drawBuffer, &vpSaved);
		return;
	}
	dev->SetViewport(&vpCam);

	// Render states for fullscreen passes — matches SSAO/SSS pattern
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	RwD3D9SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	RwD3D9SetRenderState(D3DRS_ZENABLE, FALSE);
	RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

	IDirect3DSurface9 *p0rt = NULL;
	dev->GetRenderTarget(0, &p0rt);
	if(dbglog_throttle("smaaP0"))
		dbglog("[SMAA-DIAG] Pass0: edge=%p RT0=%p shader=%p (EdgeMotionDepth=%d)",
			g_smaaEdgeRaster, p0rt, SMAA_EdgeMotionDepth ? SMAA_EdgeMotionDepth : SMAA_Edge,
			SMAA_EdgeMotionDepth != NULL);
	if(p0rt) p0rt->Release();

	// Set camera-sized scene copy as input texture on stage 0 (UV 0..1 =
	// full valid frame; the padded FB would sample stretched under s_ffQuad)
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)g_smaaSceneRaster);
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSU, (void*)rwTEXTUREADDRESSCLAMP);
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSV, (void*)rwTEXTUREADDRESSCLAMP);

	// Bind previous frame for motion detection on stage 1
	if(g_smaaPrevFrameRaster){
		if(!g_smaaPrevFrameTexRW){
			g_renderPhase = "smaa_texcreate";
			bool texFaulted = false;
			g_smaaPrevFrameTexRW = smaaTexCreate(g_smaaPrevFrameRaster, "smaa_texcreate", &texFaulted);
			if(texFaulted){
				smaaGuardBail(dev, drawBuffer, &vpSaved);
				return;
			}
			if(g_smaaPrevFrameTexRW){
				RwTextureSetFilterMode(g_smaaPrevFrameTexRW, rwFILTERLINEAR);
				RwTextureSetAddressingU(g_smaaPrevFrameTexRW, rwTEXTUREADDRESSCLAMP);
				RwTextureSetAddressingV(g_smaaPrevFrameTexRW, rwTEXTUREADDRESSCLAMP);
			}
		}
		if(g_smaaPrevFrameTexRW)
			RwD3D9SetTexture(g_smaaPrevFrameTexRW, 1);
	}
	// Edge-detect pass — draw goes through the guardedIm2DRender choke-point
	// (C2712: DrawSMAA can't take __try). Suspend/Restore are inside the helper.
	g_renderPhase = "smaa_edge";
	if(!DrawSMAA_EdgeDetect(smaaThreshold, cameraMovement, screenParams, s_ffQuad)){
		// Edge detect faulted — depth hook already restored inside helper.
		// Skip remaining passes; fail open + latch broken.
		smaaGuardBail(dev, drawBuffer, &vpSaved);
		return;
	}

	// ---- Pass 1: Blend Weight Calculation ----
	g_renderPhase = "smaa_p1_rt";
	if(!guardedSetRT(g_smaaBlendRaster, "smaa_p1_rt")){
		smaaGuardBail(dev, drawBuffer, &vpSaved);
		return;
	}
	dev->SetViewport(&vpCam);

	IDirect3DSurface9 *p1rt = NULL;
	dev->GetRenderTarget(0, &p1rt);
	if(dbglog_throttle("smaaP1"))
		dbglog("[SMAA-DIAG] Pass1: blend=%p RT0=%p shader=%p searchSteps=%.0f",
			g_smaaBlendRaster, p1rt, SMAA_BlendWeight, smaaSearchSteps);
	if(p1rt) p1rt->Release();

	// Bind edge raster as input texture on stage 0
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)g_smaaEdgeRaster);
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSU, (void*)rwTEXTUREADDRESSCLAMP);
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSV, (void*)rwTEXTUREADDRESSCLAMP);

	// Bind area/search textures on stages 1 and 2
	if(dev){
		if(g_smaaAreaTex){
			dev->SetTexture(1, g_smaaAreaTex);
			dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
			dev->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		}
		if(g_smaaSearchTex){
			dev->SetTexture(2, g_smaaSearchTex);
			dev->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(2, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(2, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		}
	}

	// Set blend weight shader constants
	// c0.z/.w are the missing-lookup flags SMAA_BlendWeight already implements
	// (nonzero = texture not bound -> emit no-blend weights). The area/search
	// textures can fail to generate, and the CPU knew it but always sent 0,
	// so the shader consumed unbound stages instead of degrading.
	float blendP[4] = {0.0f, smaaSearchSteps,
		g_smaaAreaTex ? 0.0f : 1.0f, g_smaaSearchTex ? 0.0f : 1.0f};
	RwD3D9SetPixelShaderConstant(0, blendP, 1);
	RwD3D9SetPixelShaderConstant(1, screenParams, 1);
	g_renderPhase = "smaa_draw";
	if(!SMAA_DrawPass((IDirect3DPixelShader9*)SMAA_BlendWeight, s_ffQuad)){
		smaaGuardBail(dev, drawBuffer, &vpSaved);
		return;
	}

	// Clean up texture stages after Pass 1
	if(dev){
		dev->SetTexture(1, NULL);
		dev->SetTexture(2, NULL);
	}

	// Pass2-entry guard (lane-A hardening): g_smaaSceneRaster is pass2's ONLY
	// colour input (bound at the "Bind camera-sized scene copy" line below).
	// If it went NULL or stale-sized since the entry self-check, the
	// neighbourhood blend renders NOTHING into edgeRaster and Pass3 (or the
	// no-temporal fallback presenting edgeRaster) would show a stale
	// breadcrumb frame. Fail CLOSED with the same latch as the entry
	// self-check: smaaGuardBail rebinds the camera RT, restores state and
	// sets s_smaaBroken — a stale edgeRaster can NEVER be presented; SMAA
	// self-skips until the next resolution change.
	if(!g_smaaSceneRaster ||
	   g_smaaSceneRaster->width != w || g_smaaSceneRaster->height != h){
		dbglog("[SMAA] PASS2 GUARD: scene=%p (%dx%d) != camera %dx%d — latching broken, edgeRaster NOT presented",
			(void*)g_smaaSceneRaster,
			g_smaaSceneRaster ? g_smaaSceneRaster->width : 0,
			g_smaaSceneRaster ? g_smaaSceneRaster->height : 0, w, h);
		smaaGuardBail(dev, drawBuffer, &vpSaved);
		return;
	}

	// ---- Pass 2: Neighborhood Blending → edgeRaster (temp reuse) ----
	// Render to edgeRaster instead of drawBuffer so Pass 3 temporal can read it
	// while writing to drawBuffer — avoids D3D9 read-write conflict on same surface.
	// edgeRaster is done being read after Pass 1, safe to reuse as temp.
	g_renderPhase = "smaa_p2_rt";
	if(!guardedSetRT(g_smaaEdgeRaster, "smaa_p2_rt")){
		smaaGuardBail(dev, drawBuffer, &vpSaved);
		return;
	}
	dev->SetViewport(&vpCam);

	IDirect3DSurface9 *p2rt = NULL;
	dev->GetRenderTarget(0, &p2rt);
	if(dbglog_throttle("smaaP2"))
		dbglog("[SMAA-DIAG] Pass2: edgeRaster=%p RT0=%p shader=%p", g_smaaEdgeRaster, p2rt, SMAA_BlendNeighbor);
	if(p2rt) p2rt->Release();

	// Bind camera-sized scene copy as color input on stage 0 (UV 0..1)
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)g_smaaSceneRaster);
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSU, (void*)rwTEXTUREADDRESSCLAMP);
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSV, (void*)rwTEXTUREADDRESSCLAMP);

	// Bind blend raster on stage 1 via RwD3D9SetTexture
	if(!g_smaaBlendTexRW && g_smaaBlendRaster){
		g_renderPhase = "smaa_texcreate";
		bool texFaulted = false;
		g_smaaBlendTexRW = smaaTexCreate(g_smaaBlendRaster, "smaa_texcreate", &texFaulted);
		if(texFaulted){
			smaaGuardBail(dev, drawBuffer, &vpSaved);
			return;
		}
		if(g_smaaBlendTexRW){
			RwTextureSetFilterMode(g_smaaBlendTexRW, rwFILTERLINEAR);
			RwTextureSetAddressingU(g_smaaBlendTexRW, rwTEXTUREADDRESSCLAMP);
			RwTextureSetAddressingV(g_smaaBlendTexRW, rwTEXTUREADDRESSCLAMP);
		}
	}
	if(g_smaaBlendTexRW)
		RwD3D9SetTexture(g_smaaBlendTexRW, 1);

	// Set neighborhood blend shader
	RwD3D9SetPixelShaderConstant(1, screenParams, 1);
	g_renderPhase = "smaa_draw";
	if(!SMAA_DrawPass((IDirect3DPixelShader9*)SMAA_BlendNeighbor, s_ffQuad)){
		smaaGuardBail(dev, drawBuffer, &vpSaved);
		return;
	}

	// Cleanup texture stages after Pass 2
	RwD3D9SetTexture(NULL, 1);
	d3d9device->SetTexture(2, NULL);
	d3d9device->SetTexture(3, NULL);

	// ---- Pass 3: Temporal Resolve → drawBuffer (final output) ----
	// Reads edgeRaster (current SMAA result) + prevFrameRaster (history),
	// writes directly to drawBuffer. No extra copy-back blit needed.
	// Pause gate: DrawVelocityBuffer skips paused/menu frames (~:6512) so the
	// velocity buffer freezes, but reprojection against that stale velocity
	// ghosts while paused. Gate the temporal pass off in menus/pause so it falls
	// through to the spatial-only fallback below (unchanged).
	// Motion-vector gate: reprojection is only meaningful when the velocity
	// buffer was actually produced THIS frame. With the depth hook off
	// (DrawVelocityBuffer: g_ssaoDepthTex NULL) the texture freezes at the last
	// good frame, and temporal AA reprojecting with stale/zero vectors shows up
	// as flat translucent meshes gliding in front of the camera.
	bool velocityAvailable = config->velocityBufferEnable && g_velocityTex && g_velocityFrameValid;
	bool temporalRan = false;
	if(SMAA_Temporal && g_smaaPrevFrameRaster && velocityAvailable && !IsGameInMenuOrPaused()){
		temporalRan = true;
		g_renderPhase = "smaa_p3_rt";
		// Re-bind the camera frame raster through the camera context (see
		// smaaGuardBail): RwD3D9SetRenderTarget faults on rwRASTERTYPECAMERA.
		bool temporalReopened = true;
		if(Scene.camera){
			CameraScope camScope;
			cameraScopeInit(&camScope, "smaa_temporal_reopen");
			cameraScopeSuspend(&camScope, Scene.camera, "smaa_temporal_reopen");
			temporalReopened = cameraScopeBind(&camScope, NULL); // checked reopen
		}
		// BeginUpdate may have re-applied camera states — re-assert the
		// fullscreen-pass state set from Pass0 before the final draw.
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		RwD3D9SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
		RwD3D9SetRenderState(D3DRS_ZENABLE, FALSE);
		RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
		dev->SetViewport(&vpSaved);

		// Bind current SMAA result (edgeRaster) on s0
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)g_smaaEdgeRaster);
		RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSU, (void*)rwTEXTUREADDRESSCLAMP);
		RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSV, (void*)rwTEXTUREADDRESSCLAMP);

		// Bind previous frame on s1
		if(g_smaaPrevFrameTexRW)
			RwD3D9SetTexture(g_smaaPrevFrameTexRW, 1);

		// Bind velocity buffer on s2 for history reprojection (POINT/CLAMP)
		if(g_velocityTex){
			dev->SetTexture(2, g_velocityTex);
			dev->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(2, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(2, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		}

		// Depth-based history rejection inputs (mirrors SSAO_Temporal's s0/s5
		// + c2/c4 wiring). s3 = current-frame INTZ, s4 = prev-frame depth.
		// Both are gated in the shader (c5), so when depth is unavailable the
		// resolve is identical to before (no unbound stage is ever sampled).
		// Depth-alias discipline: refresh the borrowed INTZ alias, then suspend
		// the depth hook so INTZ can be sampled while not bound as DS.
		bool depthSuspended = false;
		RefreshSSAODepthAlias(); // depthhook may have recreated INTZ mid-frame
		IDirect3DTexture9 *curDepthTex = g_ssaoDepthTex;
		if(curDepthTex){
			DepthHook_Suspend();
			depthSuspended = true;
			dev->SetTexture(3, curDepthTex);
			dev->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		}else{
			dev->SetTexture(3, NULL);
		}
		if(g_prevDepthValid && g_prevDepthTex){
			dev->SetTexture(4, g_prevDepthTex);
			dev->SetSamplerState(4, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(4, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(4, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(4, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		}else{
			dev->SetTexture(4, NULL);
		}

		// Temporal constants: blendStrength = CURRENT-frame weight at rest
		// (0.4 = 60% history at rest — audit: rest-state retention 85.4%->46%,
		// ghost tail 34->7 frames), motionScale = how fast the
		// motion signal saturates luma/velocity difference.
		// On the first frame, the history raster contains undefined data (black).
		// Use blendStrength=1.0 (all current, no history) to avoid a dark flash.
		// Subsequent frames blend normally with accumulated history.
		// motionScale 2.0 -> 3.0: moderate camera motion (walking pans) only
		// produced lumaDiff ~0.1..0.3, which left blendFactor around 0.5..0.65
		// = 35..45% of every pixel taken from the PREVIOUS frame — reads as a
		// permanent smear/"motion blur that never turns off" plus trailing
		// artifacts, entirely independent of the motionBlurEnable checkbox
		// (DrawMotionBlur's own gate is correct — see :6494+).
		float blendStrength = g_smaaHistoryValid ? 0.4f : 1.0f;
		float temporalP[4] = { blendStrength, 3.0f, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(0, temporalP, 1);
		RwD3D9SetPixelShaderConstant(1, screenParams, 1);

		// c2 = (velocity, rotation, tanFovX, tanFovY) — velocity-driven temporal
		// weight for the resolve shader. Velocity/rotation reuse the per-frame
		// camera tracking above (same static-prev pattern as DrawMotionBlur) with
		// the same gains so SMAA softens in sync with motion blur. FOV comes from
		// the camera view window (tan half-FOV, same as vehiclePipe.cpp iblParams).
		float tanX = 0.65f, tanY = 0.45f;
		if(Scene.camera){
			tanX = Scene.camera->viewWindow.x;
			tanY = Scene.camera->viewWindow.y;
		}
		float velFactor = min(1.0f, cameraVelocity * 0.25f);
		float rotFactor = min(1.0f, cameraRotation * 2.0f);
		float motionP[4] = { velFactor, rotFactor, tanX, tanY };
		RwD3D9SetPixelShaderConstant(2, motionP, 1);

		// c3 = (near, far, maxHistClamp, velToPx) — history reprojection params.
		// near/far mirror DrawNormalBufferToTexture's c0 source. velToPx is 1.0
		// only when the velocity buffer is ENABLED and bound (velocity is stored
		// in UV units) and 0.0 otherwise, so the shader samples history unshifted
		// when s2 is stale/null. Keying this on g_velocityTex alone kept
		// reprojecting with a frozen velocity texture after velocityBufferEnable
		// was toggled off (DrawVelocityBuffer stops updating it).
		// maxHistClamp 0.9 -> 1.0: 0.9 is the shader's CEILING on the
		// current-frame weight, i.e. it forced >=10% of the previous frame into
		// every pixel on EVERY frame ("never fully discards history"). That
		// floor is the residual trailing/ghosting after lane3's scene-copy fix,
		// and it is what reads as motion blur while the motionBlur checkbox is
		// off. 1.0 lets the motion signal reach a full current frame at speed
		// while minBlend (= blendStrength, 0.4) still keeps the slow static
		// accumulation; it also makes the blendStrength=1.0 first frame a true
		// 100% current (0.9 used to leak 10% undefined history on frame 1).
		float smaaNear = Scene.camera ? RwCameraGetNearClipPlane(Scene.camera) : 0.1f;
		float smaaFar = Scene.camera ? RwCameraGetFarClipPlane(Scene.camera) : 500.0f;
		bool useVelocity = config->velocityBufferEnable && g_velocityTex;
		float histP[4] = { smaaNear, smaaFar, 1.0f, useVelocity ? 1.0f : 0.0f };
		RwD3D9SetPixelShaderConstant(3, histP, 1);

		// c4 = projInfo (same source as DrawSSAO_Overhaul): depth linearization
		// for the history-rejection delta. c5 = histFlags
		// { prevDepthAvail, disocclusionThreshold, curDepthAvail, 0 }.
		float projInfo[4] = {
			Scene.camera ? Scene.camera->recipViewWindow.x : 0.0f,
			Scene.camera ? Scene.camera->recipViewWindow.y : 0.0f,
			-smaaNear * smaaFar / max(smaaFar - smaaNear, 1e-7f),
			smaaFar / max(smaaFar - smaaNear, 1e-7f)
		};
		RwD3D9SetPixelShaderConstant(4, projInfo, 1);
		float depthFlags[4] = {
			(g_prevDepthValid && g_prevDepthTex) ? 1.0f : 0.0f,
			0.05f,
			curDepthTex ? 1.0f : 0.0f,
			0.0f
		};
		RwD3D9SetPixelShaderConstant(5, depthFlags, 1);

		if(dbglog_throttle("smaa_vel"))
			dbglog("[SMAA] velocity: vel=%.3f rot=%.3f tanFov=(%.3f, %.3f)",
				velFactor, rotFactor, tanX, tanY);

		g_renderPhase = "smaa_draw";
		bool temporalOk = temporalReopened && SMAA_DrawPass((IDirect3DPixelShader9*)SMAA_Temporal, s_ffQuad);
		// Unbind depth stages BEFORE restoring the depth hook: INTZ must not
		// stay bound while DepthHook re-binds it as the depth-stencil
		// (feedback-lock guard, same as DrawSMAA_EdgeDetect).
		dev->SetTexture(3, NULL);
		dev->SetTexture(4, NULL);
		if(depthSuspended)
			DepthHook_Restore();
		if(!temporalOk){
			RwD3D9SetTexture(NULL, 1);
			dev->SetTexture(2, NULL);
			smaaGuardBail(dev, drawBuffer, &vpSaved);
			return;
		}

		// Cleanup
		RwD3D9SetTexture(NULL, 1);
		dev->SetTexture(2, NULL);

		if(dbglog_throttle("smaaTemporal"))
			dbglog("[SMAA-DIAG] Pass3 Temporal: edge=%p + prev=%p -> drawBuf=%p shader=%p",
				g_smaaEdgeRaster, g_smaaPrevFrameRaster, drawBuffer, SMAA_Temporal);
	} else {
		// No temporal: Pass 2 result is in edgeRaster, copy it into the camera
		// frame raster with the same EndUpdate/PushContext/RenderFast/Pop/
		// BeginUpdate idiom as UpdateFrontBuffer. RwD3D9SetRenderTarget faults
		// on rwRASTERTYPECAMERA, so never bind drawBuffer that way.
		// Temporal did not run: the history must not be reused later with a
		// wrong (or missing) reprojection.
		g_smaaHistoryValid = false;
		if(!SMAA_Temporal){
			if(dbglog_throttle("smaa_p3_no_shader"))
				dbglog("[SMAA] Pass3 skipped: temporal shader NULL");
		} else if(!g_smaaPrevFrameRaster){
			if(dbglog_throttle("smaa_p3_no_hist"))
				dbglog("[SMAA] Pass3 skipped: history raster NULL");
		} else if(!velocityAvailable){
			if(dbglog_throttle("smaa_p3_no_vel"))
				dbglog("[SMAA] Pass3 skipped: motion vectors unavailable (velEnable=%d velTex=%p produced=%d)",
					config->velocityBufferEnable, g_velocityTex, (int)g_velocityFrameValid);
		} else if(IsGameInMenuOrPaused()){
			if(dbglog_throttle("smaa_p3_menu"))
				dbglog("[SMAA] Pass3 skipped: paused/menu");
		}
		g_renderPhase = "smaa_p3_rt";
		CameraScope camScope;
		cameraScopeInit(&camScope, "smaa_p3_copy");
		cameraScopeSuspend(&camScope, Scene.camera, "smaa_p3_copy");
		RwRasterPushContext(drawBuffer);
		RwRasterRenderFast(g_smaaEdgeRaster, 0, 0);
		RwRasterPopContext();
		cameraScopeBind(&camScope, NULL); // checked reopen
		dev->SetViewport(&vpSaved);
	}

	// Save current frame for next frame's temporal history only when the
	// temporal resolve actually ran (#5). Skipping temporal (pause/menu gate,
	// no velocity, spatial fallback) means no reprojection was applied, so
	// copying would waste one full-res blit and seed mismatched history.
	if(temporalRan && g_smaaPrevFrameRaster && drawBuffer){
		CameraScope camScope;
		cameraScopeInit(&camScope, "smaa_history_save");
		cameraScopeSuspend(&camScope, Scene.camera, "smaa_history_save");
		RwRasterPushContext(g_smaaPrevFrameRaster);
		RwRaster *histResult = RwRasterRenderFast(drawBuffer, 0, 0);
		RwRasterPopContext();
		bool histReopened = cameraScopeBind(&camScope, NULL); // checked reopen
		dev->SetViewport(&vpSaved);
		// History is valid only when a temporal-resolved frame was copied back.
		g_smaaHistoryValid = (histResult != NULL) && histReopened;
		if(!histResult)
			dbglog("[SMAA] history save failed (RenderFast NULL) — history invalidated");
		else if(!histReopened)
			dbglog("[SMAA] history save re-begin failed — history invalidated");
	} else {
		// Temporal did not run or resources missing: do not copy; invalidate so
		// the next temporal pass seeds from a real reprojection result.
		g_smaaHistoryValid = false;
	}

	// Clean up D3D9 state
	if(dev){
		dev->SetTexture(1, NULL);
		dev->SetTexture(2, NULL);
		dev->SetTexture(3, NULL);
	}

	// Restore RW render states
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);

	g_inGuardedIm2DPass = 0;
	g_renderPhase = "";
	ImmediateModeRenderStatesReStore();
	smaaRestoreRawGeom(); // push the raw ZENABLE/ZWRITE/ALPHATEST/CULL values
	                       // back on BOTH layers — the rw-only ReStore above
	                       // cannot see them, and SMAA is the last pass of the
	                       // frame (they would carry into the next scene).
}
