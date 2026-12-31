#include "skygfx.h"
#include "neo.h"
#include "neo_state.h"
#include "env_shared.h"

// RenderReflectionScene and the Lane G2 SkyRTProbe are declared in env_shared.h
// (owner: envmap.cpp / env_probe.cpp).
short &skyTopRed = *(short*)0xB7C4C4;
short &skyTopGreen = *(short*)0xB7C4C6;
short &skyTopBlue = *(short*)0xB7C4C8;
short &skyBotRed = *(short*)0xB7C4CA;
short &skyBotGreen = *(short*)0xB7C4CC;
short &skyBotBlue = *(short*)0xB7C4CE;
//
// Reflection map
//
void
CarPipe::MakeQuadTexCoords(bool textureSpace)
{
	float minU, minV, maxU, maxV;
	if(textureSpace){
		minU = minV = 0.0f;
		maxU = maxV = 1.0f;
	}else{
		assert(0 && "not implemented");
	}
	screenQuad[0].u = minU;
	screenQuad[0].v = minV;
	screenQuad[1].u = minU;
	screenQuad[1].v = maxV;
	screenQuad[2].u = maxU;
	screenQuad[2].v = maxV;
	screenQuad[3].u = maxU;
	screenQuad[3].v = minV;
}

void
CarPipe::MakeScreenQuad(void)
{
	if(!reflectionCam) return;
	// reflectionTex is created in Init() but its raster is attached by
	// MakeEnvmapRasters and detached on device Reset (ReleaseEnvMapResources);
	// a NULL here used to crash on the deref below.
	if(!reflectionTex || !reflectionTex->raster){
		if(dbglog_throttle("screenquad"))
			dbglog("[EnvTex] MakeScreenQuad skipped: reflectionTex=%p raster=%p",
				reflectionTex, reflectionTex ? reflectionTex->raster : NULL);
		return;
	}
	int width = reflectionTex->raster->width;
	int height = reflectionTex->raster->height;
	screenQuad[0].x = 0.0f;
	screenQuad[0].y = 0.0f;
	screenQuad[0].z = RwIm2DGetNearScreenZ();
	screenQuad[0].rhw = 1.0f / reflectionCam->nearPlane;
	screenQuad[0].emissiveColor = 0xFFFFFFFF;
	screenQuad[1].x = 0.0f;
	screenQuad[1].y = height;
	screenQuad[1].z = screenQuad[0].z;
	screenQuad[1].rhw = screenQuad[0].rhw;
	screenQuad[1].emissiveColor = 0xFFFFFFFF;
	screenQuad[2].x = width;
	screenQuad[2].y = height;
	screenQuad[2].z = screenQuad[0].z;
	screenQuad[2].rhw = screenQuad[0].rhw;
	screenQuad[2].emissiveColor = 0xFFFFFFFF;
	screenQuad[3].x = width;
	screenQuad[3].y = 0;
	screenQuad[3].z = screenQuad[0].z;
	screenQuad[3].rhw = screenQuad[0].rhw;
	screenQuad[3].emissiveColor = 0xFFFFFFFF;
	MakeQuadTexCoords(true);
}
// File-level cache static (promoted from function-static so it can be nulled on device reset)
static RwMatrix *reflectionMatrix = NULL;
// ---- CAR_NEO env-map update cadence (PFX3) ----
// Uses the shared envmap.cpp cadence helper (EnvCadenceDecide/EnvCadenceCommit)
// - the same frame-keyed interval, camera-jump invalidation, frozen-world skip
// and key set as the sphere and leeds capture paths; the former local mirror
// (carenvTick/carenvLast* statics) was a duplicate implementation of it.
// The per-caller forceRender keys stay here: missing reflection rasters, a
// detached/mismatched reflectionTex raster, envMapSize or vehiclePipe change.
// A skipped frame reuses the previous envFB/reflectionTex content.
// Checked device-target restore for the RenderEnvTex fence tail (PFX3). The
// capture span leaves RT0 (and the viewport) on the env raster through
// RwCameraBeginUpdate(reflectionCam); CarEnvTexCheckedReBegin(savedcam) is a
// best-effort re-pair (SEH-fenced), so if it faults RT0 stays swapped. This
// puts back the exact entry RT0 / depth-stencil / viewport and releases the
// entry captures on EVERY path (success, HRESULT failure, SEH fault), the
// same contract as EnvSwapRestoreRT0/EnvSwapRestoreViewport in envmap.cpp.
// POD-only body (C2712-safe: raw COM pointers, no destructible locals).
static void
CarEnvTexRestoreDeviceTargets(IDirect3DSurface9 *rt0, IDirect3DSurface9 *ds, const D3DVIEWPORT9 *vp)
{
	if(d3d9device){
		// S_OK seed: a NULL capture (failed GetRenderTarget at entry) means
		// no SetRenderTarget call is made, which must not be logged as a
		// failed restore (the old E_FAIL seed reported a phantom failure).
		HRESULT hr = S_OK;
		__try {
			// RT0 first: the viewport below belongs to it.
			if(rt0)
				hr = d3d9device->SetRenderTarget(0, rt0);
			if(ds)
				d3d9device->SetDepthStencilSurface(ds);
			if(vp)
				d3d9device->SetViewport(vp);
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			if(dbglog_throttle("envtex_devrestore_fault"))
				dbglog("[EnvTex] device target restore FAULT code=0x%08X", GetExceptionCode());
		}
		if(FAILED(hr) && dbglog_throttle("envtex_devrestore_fail"))
			dbglog("[EnvTex] RT0 restore failed hr=0x%08X rt0=%p ds=%p", hr, (void*)rt0, (void*)ds);
	}
	if(rt0)
		rt0->Release();
	if(ds)
		ds->Release();
}
// Checked main-camera re-begin for the RenderEnvTex fence tail (RF7). The
// sphere span closes the same loop with EnvSwapCheckedReBegin (envmap.cpp):
// a fault in RwCameraBeginUpdate would leave the device RT0 on the env
// raster with the camera context half-open, and the tail is not inside a
// __try from which it could be rescued. POD-only body so the caller stays
// C2712-safe.
static void
CarEnvTexCheckedReBegin(RwCamera *cam)
{
	__try {
		RwCameraBeginUpdate(cam);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("envtex_rebegin_fault"))
			dbglog("[EnvTex] main-camera re-begin FAULT code=0x%08X", GetExceptionCode());
	}
}
// Checked reflection-camera close for the RenderEnvTex fence tail. The tail
// releases the AddRef'd prevRT0/prevDS and restores RT0/viewport AFTER this
// call; a fault in RwCameraEndUpdate would abort the tail and strand both
// surfaces (plus skip the feedback-flag/view-window/main-camera restores).
// POD-only body (C2712-safe).
static void
CarEnvTexCheckedEndUpdate(RwCamera *cam)
{
	__try {
		RwCameraEndUpdate(cam);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("envtex_endupdate_fault"))
			dbglog("[EnvTex] reflection-camera EndUpdate FAULT code=0x%08X", GetExceptionCode());
	}
}
void
CarPipe::RenderEnvTex(void)
{
	if(!Scene.camera || !reflectionCam) return;
	// FIX 1: resolve the camera frame BEFORE RwCameraEndUpdate. The two
	// early-outs below used to run AFTER the EndUpdate and returned without
	// the paired RwCameraBeginUpdate, leaving the main camera in EndUpdate
	// state — the raster lifecycle broke on those paths and a non-screen
	// raster could stay live on Scene.camera into the effects pass
	// ([FxAlpha] Coronas.Reflections camRas=2048x1024 != screen).
	RwFrame *camFrame = RwCameraGetFrame(Scene.camera);
	if(!camFrame) return;

	// PFX3 cadence: reuse the previous envFB/reflectionTex content on skipped
	// frames (shared EnvCadenceDecide/Commit policy, see the block above).
	// Only reads pointers/floats (never dereferences a stale raster), and
	// runs before any camera/device mutation, so a skip needs no restore.
	{
		RwRaster *curFB = RwCameraGetRaster(reflectionCam);
		RwRaster *curZB = RwCameraGetZRaster(reflectionCam);
		CVector camPos = TheCamera.GetPosition();
		bool forceRender = curFB == NULL || curZB == NULL ||
			!reflectionTex || !reflectionTex->raster ||
			reflectionTex->raster != curFB ||
			envUpdateLastFB == NULL || !envUpdateHasPos ||
			curFB != envUpdateLastFB ||
			config->envMapSize != envUpdateLastSize ||
			config->vehiclePipe != envUpdateLastPipe;
		if(!EnvCadenceDecide(camPos, &camFrame->ltm, forceRender, false))
			return;
		EnvCadenceCommit(camPos, &camFrame->ltm, config->envMapSize, config->vehiclePipe);
	}

	// FIX 3 (SEH window): everything from the EndUpdate below to the final
	// RwCameraBeginUpdate at the tail runs under a fault fence. The old
	// guard only covered the RenderReflectionScene span, so a fault in
	// RwCameraBeginUpdate(reflectionCam), RwFrameTransform, RwCameraClear
	// or the mask composite exited with the main camera still past its
	// EndUpdate (and possibly reflectionCam live), leaving the camera/
	// raster context broken for the rest of the frame. The fence tail
	// below re-pairs the updates unconditionally on EVERY exit (normal,
	// __leave, swallowed fault), same pattern as envmap.cpp
	// RenderReflectionMap_leeds.
	// C2712-safe: every local in this function is POD. Locals are hoisted
	// above the __try so no __leave/exception can skip an initialization
	// (C2360).
	RwCamera *savedcam = Scene.camera;
	RwV2d oldvw;
	RwV2d vw;
	RwRGBA color;
	RwMatrix *cammatrix;
	RwFrame *reflFrame;
	CarBlendState3L blend;
	CarFogState3L fogOuter;
	bool vwSaved = false;
	bool beganMain = false;
	bool beganRefl = false;
	bool savedSpheremap = gRenderingSpheremap;
	// PFX3: device target on span entry (RT0/depth-stencil AddRef'd; released by
	// CarEnvTexRestoreDeviceTargets in the tail). POD-only (C2712).
	IDirect3DSurface9 *prevRT0 = NULL;
	IDirect3DSurface9 *prevDS = NULL;
	D3DVIEWPORT9 prevVP = { 0, 0, 0, 0, 0.0f, 1.0f };
	bool vpSaved = false;

	// FIX E (outer fog guard): the original FOGENABLE=0 leaked out of
	// RenderReflectionScene all the way past the mask composite below —
	// the mask pass has ALWAYS run fog-disabled. To keep that visual
	// bit-exact, the whole span (scene capture + mask draw) stays
	// fog-off here; RenderReflectionScene's own save/restore now sees 0
	// and re-disables (no-op transition, not a re-enable). The caller's
	// saved fog is restored unconditionally after the fence, on every
	// path including faults.
	carFogSave3L(&fogOuter);
	carFogDisable3L();

	__try {
		// PFX3: capture the exact device target BEFORE the swap below.
		// RwCameraBeginUpdate(reflectionCam) points RT0 (and the viewport) at
		// the env raster; the tail restores these unconditionally in addition
		// to CarEnvTexCheckedReBegin. A capture failure leaves the pointer NULL
		// and the restore simply skips that item.
		// SEH-cleanup: the capture now lives INSIDE the fence. A fault in
		// GetDepthStencilSurface/GetViewport after GetRenderTarget succeeded
		// previously skipped the tail and stranded the AddRef'd prevRT0
		// (D3DPOOL_DEFAULT, also blocks Reset). The outer __except still runs
		// the tail, which releases whichever surface was acquired.
		if(d3d9device){
			HRESULT rtHr = d3d9device->GetRenderTarget(0, &prevRT0);
			if(FAILED(rtHr) && prevRT0){
				prevRT0->Release();
				prevRT0 = NULL;
			}
			HRESULT dsHr = d3d9device->GetDepthStencilSurface(&prevDS);
			if(FAILED(dsHr) && prevDS){
				prevDS->Release();
				prevDS = NULL;
			}
			vpSaved = SUCCEEDED(d3d9device->GetViewport(&prevVP));
		}

		// F4: the entry EndUpdate now lives inside the fence (it used to run
		// before the __try). A fault between it and the tail's checked
		// re-begin would otherwise leave the main camera past its EndUpdate
		// with no re-pair. beganMain is exact on the normal path; the tail's
		// curCamera test rescues a half-completed EndUpdate.
		RwCameraEndUpdate(Scene.camera);
		beganMain = true;
		MakeEnvmapRasters();

		// MakeEnvmapRasters can fail and leave the reflection camera's rasters
		// NULL (first-ever creation failure); clearing/drawing into it would
		// fault. __leave runs the fence tail, which re-pairs the EndUpdate above.
		if(!RwCameraGetRaster(reflectionCam) || !RwCameraGetZRaster(reflectionCam))
			__leave;

		vw.x = vw.y = 2.0f;
		oldvw = reflectionCam->viewWindow;
		vwSaved = true;
		RwCameraSetViewWindow(reflectionCam, &vw);

	if(reflectionMatrix == NULL){
		reflectionMatrix = RwMatrixCreate();
		// NULL guard: the old code dereferenced the result unconditionally;
		// a NULL (OOM) faulted the span instead of skipping one capture.
		if(!reflectionMatrix){
			if(dbglog_throttle("neoen_matrix"))
				dbglog("[EnvTex] RwMatrixCreate failed - capture skipped, fence tail restores");
			__leave;
		}
		reflectionMatrix->right.x = -1.0f;
		reflectionMatrix->right.y = 0.0f;
		reflectionMatrix->right.z = 0.0f;
		reflectionMatrix->up.x = 0.0f;
		reflectionMatrix->up.y = -1.0f;
		reflectionMatrix->up.z = 0.0f;
		reflectionMatrix->at.x = 0.0f;
		reflectionMatrix->at.y = 0.0f;
		reflectionMatrix->at.z = 1.0f;
	}
	// FIX 1 (cont.): the old `if(!Scene.camera) return;` / `if(!camFrame)
	// return;` pair lived here — AFTER the EndUpdate with no BeginUpdate
	// re-pair. Both conditions are now resolved before the EndUpdate
	// (Scene.camera is single-thread-stable across this span), and every
	// remaining exit flows through the fence tail, which re-pairs the
	// camera updates.
	cammatrix = RwFrameGetMatrix(camFrame);
	if(!cammatrix){
		if(dbglog_throttle("neoen_camframe"))
			dbglog("[EnvTex] RwFrameGetMatrix(camFrame) NULL - capture skipped, fence tail restores");
		__leave;
	}
	reflFrame = RwCameraGetFrame(reflectionCam);
	if(!reflFrame){
		if(dbglog_throttle("neoen_reflframe"))
			dbglog("[EnvTex] reflectionCam frame NULL - capture skipped, fence tail restores");
		__leave;
	}
	reflectionMatrix->pos = cammatrix->pos;
	RwMatrixUpdate(reflectionMatrix);
	RwFrameTransform(reflFrame, reflectionMatrix, rwCOMBINEREPLACE);
	color.red = skyBotRed;
	color.green = skyBotGreen;
	color.blue = skyBotBlue;
	color.alpha = 255;
	// blend a bit of white into the sky color, otherwise it tends to be very blue
	color.red = color.red*0.6f + 255*0.4f;
	color.green = color.green*0.6f + 255*0.4f;
	color.blue = color.blue*0.6f + 255*0.4f;

	// Env-map feedback flag: raised for the WHOLE capture span (BeginUpdate
	// -> scene render -> EndUpdate), not just the render call, because the
	// env raster is the render target for the entire span and every
	// consuming callback (s1 binds, effects) checks it. The fence tail
	// restores the caller's value on every exit path; the inner __except
	// restores it before the mask composite if the render faults.
	gRenderingSpheremap = true;
	// BeginUpdate contract (same as the leeds/sphere capture paths): NULL
	// means no update context was bound, so the clear/draw below would hit
	// whatever surface was left active and the tail would end a camera that
	// never began. __leave runs the fence tail, which re-pairs the main
	// camera from the EndUpdate at entry.
	if(!RwCameraBeginUpdate(reflectionCam)){
		if(dbglog_throttle("neoen_begin"))
			dbglog("[NeoEnv] anomaly: RwCameraBeginUpdate(reflectionCam=%p) NULL — capture skipped, main camera re-paired by tail",
				(void*)reflectionCam);
		__leave;
	}
	beganRefl = true;
	// Clear AFTER BeginUpdate: the begin binds envFB/envZB as the D3D9
	// render/depth-stencil targets, so the clear hits the capture rasters.
	// A pre-begin clear hits whatever surface was left bound (the back
	// buffer) and leaves the env target holding the previous capture's
	// colour and depth (same fix as envmap.cpp / env_capture.cpp).
	RwCameraClear(reflectionCam, &color, rwCAMERACLEARIMAGE | rwCAMERACLEARZ);
	Scene.camera = reflectionCam;	// they do some begin/end updates with this in the called functions :/
	SkyRTProbe("envtex.sky");

	// FIX E (breadcrumb): proves whether CAR_NEO's RenderEnvTex ran
	// during a repro and which raster the swap points Scene.camera at.
	// This pass swaps the whole camera POINTER (reflectionCam's own
	// rasters go live), unlike envmap.cpp's SphereReflectionGuard which
	// swaps the MAIN camera's rasters — so this line makes the
	// "[FxAlpha] Coronas.Reflections camRas 2048x1024" reports
	// attributable to one of the two.
	if(dbglog_throttle("envtex")){
		RwRaster *xr = RwCameraGetRaster(reflectionCam);
		dbglog("[EnvTex] CAR_NEO swap: Scene.camera->reflectionCam=%p camRas=%p %dx%d (screen %dx%d)",
			(void*)reflectionCam, (void*)xr, xr ? xr->width : 0, xr ? xr->height : 0,
			RsGlobal ? (int)RsGlobal->MaximumWidth : 0, RsGlobal ? (int)RsGlobal->MaximumHeight : 0);
	}

	// FIX 1: this is the GLOBAL RenderReflectionScene() from envmap.cpp
	// (roads+buildings only) — the legacy CAR_NEO parity path. CAR_MODERN
	// goes through CarPipe::RenderReflectionScene() in envmap.cpp instead,
	// which also renders vehicles + fading entities.
	// While envFB is being rendered into, reflectionTex's raster IS the
	// current render target (MakeEnvmapRasters attaches both to envFB) —
	// scene pipes must not sample it or D3D9 hits a feedback loop.
	// gRenderingSpheremap is the flag those pipes check (vehiclePipe.cpp
	// Env cb, buildingPipe.cpp, postfx.cpp): it is raised before
	// BeginUpdate(reflectionCam) above and restored to the caller's value by
	// the fence tail after EndUpdate (and by the __except below on a fault).
	//
	// FIX E (swap restore on EVERY exit path incl. faults): the inner
	// guard around the scene render contains the game renderers; the
	// fence tail below is the last-line restore for everything else
	// (Scene.camera, gRenderingSpheremap, fog, camera updates).
	__try {
		::RenderReflectionScene();
		Scene.camera = savedcam;
		MakeScreenQuad();
	} __except(EXCEPTION_EXECUTE_HANDLER){
		// Restore the caller's value, not a hard false: a nested env pass
		// must get its own entry state back (the fence tail is the final
		// authority on every path).
		gRenderingSpheremap = savedSpheremap;
		if(dbglog_throttle("envtex_fault"))
			dbglog("[EnvTex] guarded span FAULT code=0x%08X — unswapping Scene.camera, fog restored",
				GetExceptionCode());
	}
	// Unconditional un-swap: idempotent on the normal path, the rescue
	// on the fault path.
	Scene.camera = savedcam;

	// FIX E (three-layer blend/raster save-before-restore-after around
	// the mask composite — see carBlendSave3L/carBlendRestore3L above).
	carBlendSave3L(&blend);
	if(reflectionMask && reflectionMask->raster){
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)1);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDZERO);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDSRCCOLOR);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, reflectionMask->raster);
		// Bounded bind receipt (Lane: neo env): the mask-pass bindings as
		// actually set above, next to the capture target/quad state they
		// composite over. Throttled, cheap fields only.
		if(dbglog_throttle("neoen_maskbind")){
			RwRaster *envRas = reflectionTex ? reflectionTex->raster : NULL;
			dbglog("[NeoEnv] mask bind: mask=%p %dx%d src=ZERO dst=SRCCOLOR vtxA=1 env=%p %dx%d quad=%.0fx%.0f rhw=%.2f vw=%.1f",
				(void*)reflectionMask->raster, (int)reflectionMask->raster->width, (int)reflectionMask->raster->height,
				(void*)envRas, envRas ? (int)envRas->width : 0, envRas ? (int)envRas->height : 0,
				screenQuad[2].x, screenQuad[2].y, screenQuad[0].rhw,
				reflectionCam ? reflectionCam->viewWindow.x : 0.0f);
		}
		// Guarded Im2D: NULL ps is the same NULL override
		// Im2dSetPixelShader_hook already applies today (override = nil
		// at this point in the frame), so behavior is unchanged — but a
		// fault inside the game's Im2D dispatch is contained and the
		// restores below still run.
		guardedIm2DRender(NULL, rwPRIMTYPETRILIST, screenQuad, 4, screenindices, 6, "envtex_mask");
	}else if(dbglog_throttle("envtex_mask")){
		dbglog("[EnvTex] reflectionMask/raster NULL — mask composite skipped (env tex = raw spheremap), state restored");
	}
	// Restores the ACTUAL pre-pass values on all three layers (blend
	// trio + TEXTURERASTER), replacing the old hardcoded
	// SRCALPHA/INVSRCALPHA/VERTEXALPHA=0 literals and the never-restored
	// raster bindings.
	carBlendRestore3L(&blend);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("envtex_outer"))
			dbglog("[EnvTex] outer span FAULT code=0x%08X — camera update re-paired by fence tail",
				GetExceptionCode());
	}

	// Fence tail: unconditional finally-style restore on EVERY exit path.
	Scene.camera = savedcam;
	carFogRestore3L(&fogOuter);
	// Close reflectionCam's update if it is (or may be) open. beganRefl is
	// exact on the normal path; the curCamera test rescues a half-completed
	// Begin that faulted before beganRefl was set.
	if(beganRefl || (RwCamera*)RWSRCGLOBAL(curCamera) == reflectionCam)
		CarEnvTexCheckedEndUpdate(reflectionCam);
	// The feedback flag covers the whole capture span, so it is restored
	// only after reflectionCam's EndUpdate (the tail is the last authority
	// on every path).
	gRenderingSpheremap = savedSpheremap;
	if(vwSaved)
		RwCameraSetViewWindow(reflectionCam, &oldvw);
	// savedcam was EndUpdate'd at entry and nothing inside the fence begins
	// it again (the renderers see Scene.camera == reflectionCam), so the
	// re-pair runs on every normal path. beganMain is false only when the
	// entry EndUpdate itself faulted; the curCamera test then skips a
	// double-begin if savedcam is still the live camera. Checked (RF7): a
	// fault here used to leave RT0 on the env raster; the sphere span
	// fences its re-begin the same way.
	if(beganMain || (RwCamera*)RWSRCGLOBAL(curCamera) != savedcam)
		CarEnvTexCheckedReBegin(savedcam);
	// PFX3: explicit device-target fallback, in addition to the re-begin above.
	// The re-begin is best-effort (SEH-fenced); this is the final authority on
	// RT0 / depth-stencil / viewport and releases the entry captures on every
	// path. Viewport last: RT0 is back on the frame's surface by then.
	CarEnvTexRestoreDeviceTargets(prevRT0, prevDS, vpSaved ? &prevVP : NULL);
	prevRT0 = NULL;
	prevDS = NULL;
	// Lane G2: after the fence the main camera must be back on the screen
	// raster with the frame's Z block; logs RT0 (device) vs camRas (field).
	SkyRTProbe("envtex.exit");
}

// Release neo car pipe resources on device reset
extern void NeoCarPipeReleaseDeviceShaders(void);
extern void NeoWaterDropsReleaseDeviceResources(void);

void ReleaseNeoCarPipeResources(void)
{
	if(reflectionMatrix){ RwMatrixDestroy(reflectionMatrix); reflectionMatrix = NULL; }
	// Device Reset invalidated the cadence cache identity. RenderEnvTex uses
	// the shared envmap.cpp cadence keys (envUpdate*) and the Reset path runs
	// ReleaseEnvMapResources (postfx_reset.cpp) before this function, which
	// clears every one of them, so there are no private keys left to reset.
	// Neo vehicle VS handles created outside pipeline_shaders' owned table:
	// drop on Reset so a later device re-create can never bind stale COM
	// handles (next RenderCallback reloads via EnsureNeoCarShaderDevice).
	NeoCarPipeReleaseDeviceShaders();
	// Water drops GPU resources (managed VB/IB + borrowed front-buffer raster):
	// release/re-null here so a device re-create cannot use dead objects;
	// Process re-initialises lazily (ms_initialised=0).
	NeoWaterDropsReleaseDeviceResources();
}
