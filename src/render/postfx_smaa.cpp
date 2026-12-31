// =============================================================================
// postfx_smaa.cpp - SMAA shared state, raster lifecycle helpers and pass
// helpers split out of postfx.cpp: SMAA rasters/history/latch/raw-geom statics,
// smaaRestoreRawGeom, SmaaGetTrustedScreenSize, scratch init cam/Z raster,
// ReleaseSMAAStaticResources, g_smaaAreaTex/g_smaaSearchTex, AreaTex/SearchTex
// includes + GenerateSMAAAreaTex/GenerateSMAASearchTex, CheckDeviceState,
// DrawSMAA_EdgeDetect, SMAA_DrawPass, smaaGuardBail and smaaTexCreate.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved
// definition is byte-identical to the original (plus this header). Linkage
// edits in this step: `static` stripped from the SMAA globals/statics listed
// in postfx_internal.h under the postfx_smaa.cpp seam, and from
// smaaRestoreRawGeom, CheckDeviceState, DrawSMAA_EdgeDetect, SMAA_DrawPass,
// smaaGuardBail and smaaTexCreate (all declared in postfx_internal.h).
// CPostEffects::DrawSMAA stays in postfx.cpp (separate step).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "depthhook.h"

// SMAA intermediate rasters (file-scope for cleanup on shutdown)
RwRaster *g_smaaEdgeRaster = NULL;
RwRaster *g_smaaBlendRaster = NULL;
RwRaster *g_smaaPrevFrameRaster = NULL;
// Camera-sized copy of the final graded frame, refreshed at SMAA entry.
// SMAA sampling doctrine: every raster the SMAA shaders touch (scene input,
// edge, blend, prevFrame history, velocity, depth) must be CAMERA-sized with
// content filling UV 0..1, drawn with s_ffQuad (UV 0..1). The game's
// colorfilterVerts are a hardcoded 2048x2048 quad (positions 0..2048, UV
// 0..1) whose visible window only spans UV 0..0.9375 x 0..0.5273 — correct
// for the padded front buffer, but WRONG for camera-sized rasters: pass 3's
// prevFrame/velocity samples landed on the top-left 93.75%x52.7% sub-rect of
// the history (spatially compressed vs the current frame) -> ghosting/
// doubling; and the c1 texel size (1/1920,1/1080) was measured in the wrong
// UV space (1/2048,1/2048 in quad-UV space) -> edge taps off by 1.9x
// vertically. Camera-sized scene copy + UV 0..1 quad makes every tap exact.
RwRaster *g_smaaSceneRaster = NULL;
int g_smaaRtWidth = 0, g_smaaRtHeight = 0;
RwTexture *g_smaaBlendTexRW = NULL;
RwTexture *g_smaaPrevFrameTexRW = NULL;
bool s_smaaRastersInitialized = false;
bool s_smaaPendingInit = false;  // set by DrawSMAA, consumed by SMAATryInitRasters
bool s_smaaBroken = false;       // fail-open latch: set on a real guarded SEH
                                        // fault in DrawSMAA (or the stale-raster size
                                        // self-check); skips until resolution change.
                                        // Transient init/pre-check failures do NOT latch
                                        // immediately - they retry, bounded by
                                        // s_smaaInitFailStreak below.
// Bounded retry for the deferred init (SMAATryInitRasters): consecutive failed
// attempts (RwCameraCreate / RwRasterCreate / RwCameraBeginUpdate). Without a
// cap a persistent failure keeps s_smaaPendingInit set forever (a silent retry
// loop every frame). After kSmaaInitMaxAttempts the init logs one ERROR and
// latches s_smaaBroken, exactly like a guarded SEH fault. Reset on resolution
// change (DrawSMAA) and device reset (ReleaseSMAAStaticResources) so recovery
// stays possible.
int s_smaaInitFailStreak = 0;
const int kSmaaInitMaxAttempts = 120; // ~120 frames = ~2 s at 60 fps

// Raw geometry-state snapshot for DrawSMAA (file-scope so smaaGuardBail can
// restore from any early-exit without extra parameters). DrawSMAA raw-writes
// D3DRS_ALPHATESTENABLE/CULLMODE/ZENABLE/ZWRITEENABLE — it was the ONLY
// postfx pass without a SaveRawGeomStates/RestoreRawGeomStates wrap. Those
// raw writes are device-side only, so ImmediateModeRenderStatesReStore()
// (rw-cached) does not undo them: the values leaked past SMAA (last pass of
// the frame) into the next frame's scene and showed up at every pipe entry as
// "[BUILDING] ZWRITE off/desynced on entry (rw=1 dev=0)" and
// "[PipeAlpha] ... test=0". RestoreRawGeomStates re-pushes both layers.
DWORD s_smaaRawGeom[9];
bool s_smaaRawGeomSaved = false;

// fwd decl — defined with the other raw-geom helpers ~line 2400
// (non-static: exported via skygfx.h for chars.cpp's SSS blur pass)
void RestoreRawGeomStates(const DWORD *in);

void smaaRestoreRawGeom(void)
{
	if(s_smaaRawGeomSaved){
		RestoreRawGeomStates(s_smaaRawGeom);
		s_smaaRawGeomSaved = false;
	}
}

// SMAA temporal history: set to true after the first frame's history is written.
// On the first frame, the history raster is black (never rendered to), so the
// temporal blend would produce a very dark image. We use blendStrength=1.0
// (all current, no history) on the first frame to avoid this.
bool g_smaaHistoryValid = false;

// ============================================================
// SmaaGetTrustedScreenSize — the engine's authoritative screen
// size (RsGlobal), same doctrine as depthhook.cpp's
// DpGetTrustedScreenSize / forwardplus.cpp's FpGetTrustedScreenSize.
// RsGlobal is a fixed exe address (0xC17040) that is zero until the
// game's Rs init runs, and the LIVE camera raster can transiently
// report a different size during pipeline swaps / IBL classify.
// SMAA sizes (and rebuilds) its whole raster pool from the camera
// raster dims, so a transient mismatch would look like a
// "resolution change" and tear the pool down mid-swap.
// Bounds [64, 8192] reject uninitialized/garbage values.
// ============================================================
bool SmaaGetTrustedScreenSize(int *w, int *h)
{
	if(RsGlobal){
		DWORD gw = RsGlobal->MaximumWidth;
		DWORD gh = RsGlobal->MaximumHeight;
		if(gw >= 64 && gw <= 8192 && gh >= 64 && gh <= 8192){
			*w = (int)gw;
			*h = (int)gh;
			return true;
		}
	}
	return false;
}

// Scratch camera + Z raster used to force-init SMAA CAMERATEXTURE rasters.
// Created once, persists for the session (mirrors envmap.cpp pattern).
// Cleaned up on device reset and shutdown via ReleaseSMAAStaticResources.
// NOTE: The force-init must happen OUTSIDE the main camera's BeginUpdate
// (i.e., from RenderScene_before), not inline in DrawSMAA (which runs
// mid-frame from ColourFilter_switch/DrawFinalEffects). Even with a
// scratch camera, RW 3.6's D3D9 driver crashes creating render-target
// textures while the device is in an active render state.
RwCamera *s_smaaInitCam = NULL;
RwRaster *s_smaaInitZRas = NULL;
int s_smaaInitZRasW = 0, s_smaaInitZRasH = 0; // dims booked for s_smaaInitZRas

void ReleaseSMAAStaticResources(void)
{
	dbglog("ReleaseSMAAStaticResources: releasing...");

	// Release scratch camera created by SMAATryInitRasters()
	if(s_smaaInitZRas){
		// Detach before destroy so the camera never holds a dangling pointer.
		if(s_smaaInitCam) RwCameraSetZRaster(s_smaaInitCam, NULL);
		RwRasterDestroy(s_smaaInitZRas); s_smaaInitZRas = NULL;
	}
	s_smaaInitZRasW = 0; s_smaaInitZRasH = 0;
	if(s_smaaInitCam){
		RwFrame *f = RwCameraGetFrame(s_smaaInitCam);
		if(f){ RwFrameDestroy(f); }
		RwCameraDestroy(s_smaaInitCam);
		s_smaaInitCam = NULL;
	}
	// RwTexture owns its raster (see ReleaseTexOwnedRaster): destroy the
	// texture, never the raster it already freed.
	ReleaseTexOwnedRaster(&g_smaaBlendTexRW, &g_smaaBlendRaster);
	ReleaseTexOwnedRaster(&g_smaaPrevFrameTexRW, &g_smaaPrevFrameRaster);
	if(g_smaaEdgeRaster){ UntrackRaster(g_smaaEdgeRaster); RwRasterDestroy(g_smaaEdgeRaster); g_smaaEdgeRaster = NULL; }
	if(g_smaaSceneRaster){ UntrackRaster(g_smaaSceneRaster); RwRasterDestroy(g_smaaSceneRaster); g_smaaSceneRaster = NULL; }
	g_smaaRtWidth = 0; g_smaaRtHeight = 0;
	s_smaaRastersInitialized = false;
	s_smaaPendingInit = false;
	s_smaaBroken = false;
	s_smaaInitFailStreak = 0; // device reset: give the bounded retry a fresh budget
	g_smaaHistoryValid = false;
	dbglog("ReleaseSMAAStaticResources: done");
}

// SMAA D3D textures (D3DPOOL_DEFAULT - must be released on device reset)
IDirect3DTexture9 *g_smaaAreaTex = NULL;
IDirect3DTexture9 *g_smaaSearchTex = NULL;

bool CheckDeviceState(void)
{
	// Fail fast while the device is lost — TestCooperativeLevel is cheap and
	// every RT bind / Im2D draw downstream would fault or fail anyway.
	if (!d3d9device || d3d9device->TestCooperativeLevel() == D3DERR_DEVICELOST)
		return false;
	// RW camera BeginUpdate handles device state internally
	// Just check if we have a valid camera and raster
	if (!Scene.camera) return false;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	return camRas != NULL;
}

#include "AreaTex.h"
#include "SearchTex.h"

void GenerateSMAAAreaTex(IDirect3DDevice9 *dev, IDirect3DTexture9 **outTex)
{
	if(*outTex) return;
	if(FAILED(dev->CreateTexture(AREATEX_WIDTH, AREATEX_HEIGHT, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8L8, D3DPOOL_DEFAULT, outTex, NULL))){
		dbglog("GenerateSMAAAreaTex: CreateTexture failed");
		return;
	}
	D3DLOCKED_RECT rect;
	if(FAILED((*outTex)->LockRect(0, &rect, NULL, D3DLOCK_DISCARD))){
		dbglog("GenerateSMAAAreaTex: LockRect failed");
		(*outTex)->Release();
		*outTex = NULL;
		return;
	}
	for(int y = 0; y < AREATEX_HEIGHT; y++){
		memcpy((char*)rect.pBits + y * rect.Pitch,
		       areaTexBytes + y * AREATEX_PITCH,
		       AREATEX_PITCH);
	}
	(*outTex)->UnlockRect(0);
	dbglog("GenerateSMAAAreaTex: OK %dx%d", AREATEX_WIDTH, AREATEX_HEIGHT);
}

void GenerateSMAASearchTex(IDirect3DDevice9 *dev, IDirect3DTexture9 **outTex)
{
	if(*outTex) return;
	if(FAILED(dev->CreateTexture(SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT, 1, D3DUSAGE_DYNAMIC, D3DFMT_L8, D3DPOOL_DEFAULT, outTex, NULL))){
		dbglog("GenerateSMAASearchTex: CreateTexture failed");
		return;
	}
	D3DLOCKED_RECT rect;
	if(FAILED((*outTex)->LockRect(0, &rect, NULL, D3DLOCK_DISCARD))){
		dbglog("GenerateSMAASearchTex: LockRect failed");
		(*outTex)->Release();
		*outTex = NULL;
		return;
	}
	for(int y = 0; y < SEARCHTEX_HEIGHT; y++){
		memcpy((char*)rect.pBits + y * rect.Pitch,
		       searchTexBytes + y * SEARCHTEX_PITCH,
		       SEARCHTEX_PITCH);
	}
	(*outTex)->UnlockRect(0);
	dbglog("GenerateSMAASearchTex: OK %dx%d", SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT);
}

// SMAA edge-detect pass — extracted so the draw goes through the guardedIm2DRender
// choke-point (DrawSMAA itself can't take __try: error C2712) and so depth-hook
// suspend/restore brackets the draw.
// Returns true on success, false if the pass faulted (caller skips remaining passes).
bool DrawSMAA_EdgeDetect(float smaaThreshold, float cameraMovement, const float screenParams[4],
                                RwIm2DVertex *verts)
{
	extern IDirect3DTexture9 *g_ssaoDepthTex;
	bool depthSuspended = false;
	RefreshSSAODepthAlias(); // depthhook may have recreated INTZ mid-frame

	// Depth on s2: the edge shader samples it unconditionally. When INTZ is
	// unavailable (depthHookEnable=0 / unsupported), bind a known far-plane
	// dummy instead of leaving the stage unbound (undefined SM3.0 sample).
	IDirect3DTexture9 *edgeDepthTex = g_ssaoDepthTex ? g_ssaoDepthTex : GetDepthFallbackTex();
	if(edgeDepthTex){
		if(g_ssaoDepthTex){
			DepthHook_Suspend();
			depthSuspended = true;
		}
		d3d9device->SetTexture(2, edgeDepthTex);
	}else{
		d3d9device->SetTexture(2, NULL); // last resort (fallback creation failed)
	}

	// INTZ must be point-sampled (D3D9 rejects linear filtering on it) and the
	// velocity buffer is point/CLAMP by convention. Neither stage's sampler
	// state is guaranteed to survive from the previous pass (stage 2 last held
	// the search texture in Pass 1 of the PREVIOUS frame), so set them
	// explicitly instead of inheriting whatever the last pass left behind.
	if(edgeDepthTex){
		d3d9device->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		d3d9device->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		d3d9device->SetSamplerState(2, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
		d3d9device->SetSamplerState(2, D3DSAMP_MINFILTER, D3DTEXF_POINT);
	}
	// Bind velocity buffer on stage 3 for combined motion detection
	if(g_velocityTex){
		d3d9device->SetTexture(3, g_velocityTex);
		d3d9device->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		d3d9device->SetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		d3d9device->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
		d3d9device->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_POINT);
	}

	// Temporal always on — lower motion threshold for better stabilization
	float motionThresh = 0.5f;
	float edgeP[4] = {smaaThreshold, motionThresh, 2.0f, cameraMovement};
	RwD3D9SetPixelShaderConstant(0, edgeP, 1);
	RwD3D9SetPixelShaderConstant(1, screenParams, 1);

	// c2 = projInfo (same layout as DrawSSAO_Overhaul): depth linearization
	// for the depth-edge term in SMAA_EdgeMotionDepth. The shader declares c2
	// but this upload did not exist, so any depth math there read zeros.
	// Near/far are guarded (f > n) so the reciprocal is never degenerate.
	{
		float n = 1.0f, f = 2.0f;
		float rx = 1.0f, ry = 1.0f;
		if(Scene.camera){
			n = Scene.camera->nearPlane;
			f = Scene.camera->farPlane;
			rx = Scene.camera->recipViewWindow.x;
			ry = Scene.camera->recipViewWindow.y;
		}
		if(f <= n) f = n + 1.0f;
		float projInfo[4] = { rx, ry, -n * f / (f - n), f / (f - n) };
		RwD3D9SetPixelShaderConstant(2, projInfo, 1);
	}

	// SEH containment + g_inGuardedIm2DPass save/restore now live in
	// guardedIm2DRender (pipelinecommon.cpp) — POD-only body, C2712-safe,
	// single guarded path (no double SEH).
	bool ok = guardedIm2DRender(
		SMAA_EdgeMotionDepth ? SMAA_EdgeMotionDepth : SMAA_Edge,
		rwPRIMTYPETRILIST, verts, 4, colorfilterIndices, 6,
		"smaa_edge");

	// Restore depth hook after edge pass if it was suspended (blend weight
	// doesn't sample depth). Always drop s2 first (INTZ before Restore, or the
	// fallback dummy so it can't leak into later passes).
	d3d9device->SetTexture(2, NULL);
	if(depthSuspended)
		DepthHook_Restore();

	return ok;
}

bool SMAA_DrawPass(IDirect3DPixelShader9 *shader, RwIm2DVertex *verts)
{
	// SEH containment + g_inGuardedIm2DPass save/restore live in
	// guardedIm2DRender (POD-only, C2712-safe) — one guarded path, no
	// duplicate __try here.
	return guardedIm2DRender(shader, rwPRIMTYPETRILIST,
		verts, 4, colorfilterIndices, 6, "smaa_draw");
}

// Common fail-open bail for guarded DrawSMAA faults: put the frame back on
// the camera draw buffer (a fault mid-pass can leave an SMAA raster bound as
// RT0), restore viewport, clear the hoisted guard + phase tag, latch SMAA
// broken (fail-open until resolution change resets it), restore the game's
// immediate-mode render states.
// POD-only, no SEH here — safe to call from DrawSMAA (no __try in it).
void smaaGuardBail(IDirect3DDevice9 *dev, RwRaster *drawBuffer, const D3DVIEWPORT9 *vp)
{
	// Restore the camera frame raster as RT0. Do NOT use RwD3D9SetRenderTarget
	// here: the game's frame raster is rwRASTERTYPECAMERA, which that entry
	// point dereferences as a CAMERATEXTURE (null parent -> 0xC0000005 at
	// 0x7F9ECB). End/BeginUpdate re-binds it through the camera driver path,
	// exactly like UpdateFrontBuffer.
	if(Scene.camera){
		if(drawBuffer && RwCameraGetRaster(Scene.camera) != drawBuffer)
			dbglog("[GUARD] smaaGuardBail: camera raster changed during SMAA");
		CameraScope camScope;
		cameraScopeInit(&camScope, "smaa_guard_bail");
		cameraScopeSuspend(&camScope, Scene.camera, "smaa_guard_bail");
		cameraScopeBind(&camScope, NULL); // checked reopen (retries once, logs)
	}
	if(dev && vp)
		dev->SetViewport(vp);
	g_inGuardedIm2DPass = 0;
	g_renderPhase = "";
	s_smaaBroken = true;
	// Edge-detect raw-binds s2=g_ssaoDepthTex / s3=g_velocityTex and pass1
	// binds s1/s2 (area/search) — mirror the success-path unbind so a fault
	// mid-pass doesn't leave an INTZ/velocity texture on a stage while
	// DepthHook still re-binds it as the depth-stencil (feedback lock).
	if(dev){
		dev->SetTexture(1, NULL);
		dev->SetTexture(2, NULL);
		dev->SetTexture(3, NULL);
		dev->SetTexture(4, NULL);
	}
	CPostEffects::ImmediateModeRenderStatesReStore();
	smaaRestoreRawGeom();
}

// SEH-guarded RwTextureCreate for SMAA RT-backed textures — wrapping a
// CAMERATEXTURE raster without a live D3D9 surface can fault inside the
// driver's texture-create path. POD-only body (C2712-safe).
// *faulted distinguishes a caught SEH fault (caller must bail) from a plain
// NULL return (caller just skips the bind, as before).
RwTexture *smaaTexCreate(RwRaster *ras, const char *phase, bool *faulted)
{
	*faulted = false;
	if(!ras)
		return NULL;
	const char *ph = phase ? phase : "?";
	RwTexture *tex = NULL;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		tex = RwTextureCreate(ras);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] smaaTexCreate: FAULT phase=%s code=0x%08X raster=%p",
			ph, GetExceptionCode(), ras);
		tex = NULL;
		*faulted = true;
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
	return tex;
}
