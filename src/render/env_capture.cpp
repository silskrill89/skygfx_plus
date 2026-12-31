// env_capture.cpp - env-map capture primitives and the leeds capture path.
// Split from envmap.cpp (pure move); role contract in env_shared.h.
#include "env_shared.h"
#include "zstate.h"

// Defined in envmap.cpp (BP cube capture for vehicle reflections).
void EnvCubeCapture(const CVector &camPos);

void
EnvCaptureAlphaWriteDisable(EnvCaptureAlphaWrite *s)
{
	s->saved = D3DCOLORWRITEENABLE_ALL;
	s->savedOk = false;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_COLORWRITEENABLE, &s->saved);
		s->savedOk = true;
	}
	// rw driver first (keeps any cache in sync), then the raw device layer.
	RwD3D9SetRenderState(D3DRS_COLORWRITEENABLE,
		D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE);
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_COLORWRITEENABLE,
			D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE);
}

static void
EnvCaptureAlphaWriteRestore(const EnvCaptureAlphaWrite *s)
{
	DWORD v = s->savedOk ? s->saved : D3DCOLORWRITEENABLE_ALL;
	RwD3D9SetRenderState(D3DRS_COLORWRITEENABLE, v);
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_COLORWRITEENABLE, v);
}

// ---- Env capture clear colour ----
// The clear is the env map's background: every pixel the capture's geometry
// does not cover keeps it, and the reflection/IBL consumers sample it as the
// sky half of the environment. Seeding it straight from skyTop collapses it to
// (near) black at night/dusk, and a black background is the "big black
// blotches" bug class - a whole env map can come out black while the world
// clearly has light.
// Single policy for BOTH capture paths:
//   * the seed is skyTop (skyTopRed/Green/Blue = CTimeCycle::m_CurrentColours
//     .m_nSkyTop*, the very colours CClouds::RenderSkyPolys paints), never
//     black; CAR_ENV keeps its legacy 70% white blend;
//   * every channel is floored at ENV_CLEAR_FLOOR, the value the sphere capture
//     already carried inline (`if(c < 64) c = 64`), so the leeds path gains the
//     floor the sphere path always had and the sphere path keeps it;
//   * and at ENV_CLEAR_AMBIENT_FRAC of the timecycle ambient
//     (pAmbient->color, the 0..1 scene light level the world renderers
//     upload), so a lit scene can only raise the background, never lower it.
// Alpha is pinned to 255: the capture masks alpha writes off anyway (see
// EnvCaptureAlphaWrite), and the SRCALPHA-blended consumers multiply their
// output alpha by the sampled value.
static const int ENV_CLEAR_FLOOR = 64;
static const float ENV_CLEAR_AMBIENT_FRAC = 0.5f;

static void
EnvCaptureClearClamp(RwRGBA *c)
{
	int r = c->red, g = c->green, b = c->blue;
	int fr = ENV_CLEAR_FLOOR, fg = ENV_CLEAR_FLOOR, fb = ENV_CLEAR_FLOOR;
	if(pAmbient){
		fr = (int)(pAmbient->color.red * 255.0f * ENV_CLEAR_AMBIENT_FRAC + 0.5f);
		fg = (int)(pAmbient->color.green * 255.0f * ENV_CLEAR_AMBIENT_FRAC + 0.5f);
		fb = (int)(pAmbient->color.blue * 255.0f * ENV_CLEAR_AMBIENT_FRAC + 0.5f);
		if(fr < ENV_CLEAR_FLOOR) fr = ENV_CLEAR_FLOOR;
		if(fg < ENV_CLEAR_FLOOR) fg = ENV_CLEAR_FLOOR;
		if(fb < ENV_CLEAR_FLOOR) fb = ENV_CLEAR_FLOOR;
	}
	if(r < fr) r = fr;
	if(g < fg) g = fg;
	if(b < fb) b = fb;
	if(r > 255) r = 255;
	if(g > 255) g = 255;
	if(b > 255) b = 255;
	c->red = (RwUInt8)r;
	c->green = (RwUInt8)g;
	c->blue = (RwUInt8)b;
	c->alpha = 255;
}

// Builds a capture clear colour: skyTop seed (+ the legacy CAR_ENV white
// blend), then the shared floor above. One helper for both capture paths so
// the seed and the floor can never drift apart, and a bright sky is returned
// unchanged (the floor only raises channels).
void
EnvCaptureClearColor(RwRGBA *c, bool blendWhite)
{
	c->red = (RwUInt8)skyTopRed;
	c->green = (RwUInt8)skyTopGreen;
	c->blue = (RwUInt8)skyTopBlue;
	c->alpha = 255;
	if(blendWhite){
		// blend a bit of white into the sky color, otherwise it tends to be very blue
		const float blendF = 0.7f;
		c->red = (RwUInt8)(c->red*blendF + 255*(1.0f - blendF));
		c->green = (RwUInt8)(c->green*blendF + 255*(1.0f - blendF));
		c->blue = (RwUInt8)(c->blue*blendF + 255*(1.0f - blendF));
	}
	int seedMax = c->red;
	if(c->green > seedMax) seedMax = c->green;
	if(c->blue > seedMax) seedMax = c->blue;
	EnvCaptureClearClamp(c);
	// Bounded one-shot receipt for the shared clear policy: the raw timecycle
	// seed and the floored RGBA every capture path clears with. Format/HRESULT
	// and the bound-target readback are logged once at the leeds capture site.
	if(dbglog_first("envcap_clear"))
		dbglog("[EnvCap] clear blend=%d seed=(%d,%d,%d) -> rgba=(%u,%u,%u,%u)",
			blendWhite ? 1 : 0, (int)skyTopRed, (int)skyTopGreen, (int)skyTopBlue,
			(unsigned)c->red, (unsigned)c->green, (unsigned)c->blue, (unsigned)c->alpha);
	// One-shot proof for the black-blotch class: at night or in an interior
	// the raw seed is near zero, so log what the floor turned it into.
	// dbglog_first: exactly once per process, never on the per-frame path.
	if(seedMax < ENV_CLEAR_FLOOR && dbglog_first("envclear.dark"))
		dbglog("[EnvMap] dark capture clear: skyTop=(%d,%d,%d) -> clear=(%d,%d,%d)",
			(int)skyTopRed, (int)skyTopGreen, (int)skyTopBlue,
			(int)c->red, (int)c->green, (int)c->blue);
}

WRAPPER void CClouds__RenderSkyPolys(void) { EAXJMP(0x714650); }

// ---- Checked sky-dome draw ----
// CClouds::RenderSkyPolys runs inside the captures' SEH fence, so a fault in
// it used to abort the WHOLE capture (the fence's __except is outside the
// reflection-scene render too): envFB kept nothing but the clear colour. This
// POD-only helper fences only the sky draw, logs a distinct throttled fault
// and reports whether the draw completed, so the reflection scene still
// renders over the clear when the sky cannot. C2712-safe: no destructible
// locals.
// Night check (gta-reversed Clouds.cpp, 0x714650): the function has NO
// time-of-day, weather or camera early-out. It always builds the 30 m sky band
// (SKYP_CAM_DIST) around the camera, forces ZTEST/ZWRITE/FOG off itself and
// paints CTimeCycle::m_CurrentColours.m_nSkyTop*/SkyBottom* - so at night the
// band is drawn DARK, not skipped, and only a fault (or a failed
// RwIm3DTransform) can leave the capture without sky. The floored clear
// (EnvCaptureClearColor) is the background for exactly those cases and for
// the band's uncovered top/bottom gaps.
bool
EnvSkyPolysChecked(void)
{
	__try {
		CClouds__RenderSkyPolys();
		return true;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("envsky_fault"))
			dbglog("[EnvMap] CClouds::RenderSkyPolys FAULT code=0x%08X in capture - sky skipped, scene still renders",
				GetExceptionCode());
		return false;
	}
}

// Depth-state capture for the sky-draw guard (see SkyDrawStateSave/Restore).
// The SkyDrawState struct only carries the caller's rw-layer ZTEST, and the
// rw-layer restore of ZTEST can no-op against the rw/driver cache while the
// RAW DEVICE was left at D3DRS_ZENABLE=0 / D3DRS_ZFUNC=ALWAYS by the
// reflection capture (live sphere.exit: ZT rw=1 drv=1 dev=0; CloudShield
// guard: dev zfunc=8 zen=0). Capture the live device triple before the
// sky draw and hand it back through the sanctioned ZState owner (pipeL3Set,
// device-authoritative) on every restore. Small fixed stack because the
// leeds capture can nest EnvCubeCapture (both pair Save/Restore); render
// thread only. Under legacyFaithful ZState_* are no-ops (W13), leaving the
// existing restore behavior unchanged.
static const int kSkyZStateDepthMax = 4;
static ZState s_skyZState[kSkyZStateDepthMax];
static int s_skyZStateDepth = 0;

void
SkyDrawStateSave(SkyDrawState *s)
{
	if(s_skyZStateDepth < kSkyZStateDepthMax){
		ZState_Save(&s_skyZState[s_skyZStateDepth]);
		s_skyZStateDepth++;
	}
	s->ztest = s->zwrite = s->fog = s->vtxAlpha = s->src = s->dst = s->cull = 0;
	RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &s->ztest);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &s->zwrite);
	RwRenderStateGet(rwRENDERSTATEFOGENABLE, &s->fog);
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s->vtxAlpha);
	RwRenderStateGet(rwRENDERSTATESRCBLEND, &s->src);
	RwRenderStateGet(rwRENDERSTATEDESTBLEND, &s->dst);
	RwRenderStateGet(rwRENDERSTATECULLMODE, &s->cull);

	s->drvZwrite = s->drvFog = 0;
	s->drvSrc = s->drvDst = s->drvCull = 0;
	RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &s->drvZwrite);
	RwD3D9GetRenderState(D3DRS_FOGENABLE, &s->drvFog);
	RwD3D9GetRenderState(D3DRS_SRCBLEND, &s->drvSrc);
	RwD3D9GetRenderState(D3DRS_DESTBLEND, &s->drvDst);
	RwD3D9GetRenderState(D3DRS_CULLMODE, &s->drvCull);

	s->devZwrite = s->devFog = 0;
	s->devSrc = s->devDst = s->devCull = 0;
	if(d3d9device){
		d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &s->devZwrite);
		d3d9device->GetRenderState(D3DRS_FOGENABLE, &s->devFog);
		d3d9device->GetRenderState(D3DRS_SRCBLEND, &s->devSrc);
		d3d9device->GetRenderState(D3DRS_DESTBLEND, &s->devDst);
		d3d9device->GetRenderState(D3DRS_CULLMODE, &s->devCull);
	}
}

static void
SkyDrawStateRestore(const SkyDrawState *s)
{
	// Layer 1 (rw cache) first, then layers 2/3 from their OWN snapshots:
	// the rw restore can flush its own mapping over the driver, the driver
	// pending cache is then put back exactly, and the raw pass last puts
	// back exactly what the device had.
	// ZTEST/VTXALPHA are rw-only (see the struct comment): the sky's exit
	// block left all three layers at 1, so this single set propagates.
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)s->ztest);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)s->zwrite);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)s->fog);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)s->vtxAlpha);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)s->src);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)s->dst);
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)s->cull);

	RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, s->drvZwrite);
	RwD3D9SetRenderState(D3DRS_FOGENABLE, s->drvFog);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, s->drvSrc);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, s->drvDst);
	RwD3D9SetRenderState(D3DRS_CULLMODE, s->drvCull);
	if(d3d9device){
		d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, s->devZwrite);
		d3d9device->SetRenderState(D3DRS_FOGENABLE, s->devFog);
		d3d9device->SetRenderState(D3DRS_SRCBLEND, s->devSrc);
		d3d9device->SetRenderState(D3DRS_DESTBLEND, s->devDst);
		d3d9device->SetRenderState(D3DRS_CULLMODE, s->devCull);
	}
	// Depth-test owner hand-back (last, so it is the final word on the raw
	// device): restores D3DRS_ZENABLE/ZFUNC/ZWRITEENABLE to the live entry
	// triple through pipeL3Set. Repairs the device-only ZENABLE=0/ZFUNC=ALWAYS
	// drift the rw-layer ZTEST restore above cannot see (cache already 1).
	if(s_skyZStateDepth > 0){
		s_skyZStateDepth--;
		ZState_Restore(&s_skyZState[s_skyZStateDepth], "skydrawstate_restore");
	}
}

// ---- SEH-fenced restores for the span __finally bodies ----
// This TU is built without /EHa, so an exception raised by a renderer/device
// call inside an unwinder body terminates the process, and MSVC cannot nest
// SEH lexically inside a __finally (C2702). Every such call is therefore
// moved into one of these POD-only helpers with its own __try/__except
// (C2712-safe: no destructible locals). A fault is swallowed+logged so the
// REST of the finally still runs.
void
EnvCheckedEndUpdate(RwCamera *cam)
{
	__try {
		RwCameraEndUpdate(cam);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("envswap_endupdate_fault"))
			dbglog("[EnvSwap] camera end-update FAULT code=0x%08X cam=%p", GetExceptionCode(), (void*)cam);
	}
}

void
EnvCaptureAlphaWriteRestoreChecked(const EnvCaptureAlphaWrite *s)
{
	__try {
		EnvCaptureAlphaWriteRestore(s);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("envcapaw_restore_fault"))
			dbglog("[EnvMap] alpha-write restore FAULT code=0x%08X", GetExceptionCode());
	}
}

void
SkyDrawStateRestoreChecked(const SkyDrawState *s)
{
	__try {
		SkyDrawStateRestore(s);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("skydrawstate_restore_fault"))
			dbglog("[EnvSwap] sky draw-state restore FAULT code=0x%08X", GetExceptionCode());
	}
}

static void
SkyRTProbeChecked(const char *site)
{
	__try {
		SkyRTProbe(site);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("skyrtprobe_fault"))
			dbglog("[SkyRT] %s probe FAULT code=0x%08X", site ? site : "?", GetExceptionCode());
	}
}

// SEH-fenced main-camera re-begin, defined with the sphere-span helpers below
// (shared with the leeds span tail, which needs it earlier in the file).
void EnvSwapCheckedReBegin(RwCamera *cam);

// Bounded one-shot receipt for the leeds capture: the clear colour, the target
// actually bound at RT0 after BeginUpdate (dimensions + D3D format) and the
// GetRenderTarget HRESULT. Only called behind dbglog_first, so the device
// queries never run on the per-frame path.
static void
EnvCapLeedsClearReceipt(const RwRGBA *color, RwCamera *cleared)
{
	HRESULT hrRT = E_FAIL;
	unsigned fmt = 0;
	int rtW = 0, rtH = 0;
	IDirect3DSurface9 *rt = NULL;
	// Fenced: a fault in GetRenderTarget or GetDesc still reaches the single
	// release below (the AddRef'd RT0 surface is released on every path).
	// POD-only locals (C2712-safe).
	__try {
		if(d3d9device)
			hrRT = d3d9device->GetRenderTarget(0, &rt);
		if(SUCCEEDED(hrRT) && rt){
			D3DSURFACE_DESC desc;
			if(SUCCEEDED(rt->GetDesc(&desc))){
				fmt = (unsigned)desc.Format;
				rtW = (int)desc.Width;
				rtH = (int)desc.Height;
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		hrRT = E_FAIL;
	}
	if(rt)
		rt->Release();
	dbglog("[EnvCap] leeds clear=(%u,%u,%u,%u) seed=(%d,%d,%d) rt=%dx%d fmt=%u hr=0x%08X clear=%s",
		(unsigned)color->red, (unsigned)color->green, (unsigned)color->blue, (unsigned)color->alpha,
		(int)skyTopRed, (int)skyTopGreen, (int)skyTopBlue,
		rtW, rtH, fmt, (unsigned)hrRT, cleared ? "OK" : "NULL");
}

void
RenderReflectionMap_leeds(void)
{
	RwCamera *cam = Scene.camera;
	if(!cam) return; // NULL camera → 0x7FAD4D-class fault

	// ---- Update cadence (PFX2: this path had NONE) ----
	// Every leeds capture re-renders the whole world into the env map, yet this
	// path used to do it on EVERY invocation. It now shares the sphere path's
	// frame-keyed cadence and keys (EnvCadenceDecide/EnvCadenceCommit above),
	// so it renders every ENVMAP_UPDATE_INTERVAL-th FRAME (keyed on
	// RWSRCGLOBAL(renderFrame), not on invocation count), forces a render on a
	// teleport/cutscene jump, skips a frozen world with an unmoved camera, and
	// honours the reflective-consumer gate (6-invocation cap).
	// The main render list is already built here (RenderScene_after), so the
	// consumer scan is same-invocation, not lagged.
	// A skipped invocation returns BEFORE the EndUpdate below: the camera
	// update pairing and the SEH/__finally restore block stay untouched, and
	// reflectionTex keeps the previous capture's content.
	EnvScanRenderListForConsumer();
	CVector leedsPos = TheCamera.GetPosition();
	RwFrame *leedsCamFrame = RwCameraGetFrame(cam);
	RwMatrix *leedsCamLtm = leedsCamFrame ? &leedsCamFrame->ltm : NULL;
	int leedsEnvSize = config ? config->envMapSize : 0;
	int leedsPipe = config ? config->vehiclePipe : -1;
	bool leedsForceRender = envFB == NULL || !envUpdateHasPos ||
		envFB != envUpdateLastFB ||
		leedsEnvSize != envUpdateLastSize ||
		leedsPipe != envUpdateLastPipe;
	if(!EnvCadenceDecide(leedsPos, leedsCamLtm, leedsForceRender, true)){
		envConsumerSkips++;
		return;
	}
	envConsumerSkips = 0;
	// Committed before the capture, same as the sphere path: the SEH fence
	// below is self-contained (it always restores), and a capture that faulted
	// before writing anything leaves the same raster/position keys behind that
	// the previous render committed, so the worst case is one interval of
	// stale content, never a permanently skipped render.
	EnvCadenceCommit(leedsPos, leedsCamLtm, leedsEnvSize, leedsPipe);

	// FIX (unpaired-EndUpdate family, same fence as CarPipe::RenderEnvTex in
	// neoCarpipe.cpp):
	// this path swaps Scene.camera to reflectionCam and used to restore it
	// only on the trailing path. A SEH fault in the game scene renderers
	// called below (CClouds__RenderSkyPolys and the global
	// RenderReflectionScene() defined above) stranded
	// Scene.camera = reflectionCam with reflectionCam's
	// RwCameraBeginUpdate unpaired and cam left past its EndUpdate — exactly
	// the failure pattern that leaves a non-screen raster live on the camera
	// for downstream fullscreen draws. Now EVERYTHING past the EndUpdate
	// above runs under nested SEH: the inner __try/__except swallows+logs
	// renderer faults (same behavior as neoCarpipe), and the outer __finally
	// restores Scene.camera + re-pairs BOTH camera updates on EVERY exit —
	// normal path, __leave bail, swallowed fault, or even a fault in the
	// handler itself. Nothing can skip it.
	// C2712-safe: every local in this function is POD (no destructible
	// objects may coexist with __try). Locals are hoisted above the __try
	// so no __leave/exception can skip an initialization (C2360).
	RwCamera *savedcam = Scene.camera;
	RwFrame *reflFrame = NULL;
	RwFrame *camFrame = NULL;
	RwCamera *clearedCam = NULL;
	RwRGBA color;
	RwV2d oldvw;
	bool vwSaved = false;
	float oldFar = 0.0f;
	bool farSaved = false;
	bool began = false;
	// AN7: the capture's material callbacks (vehiclePipe/buildingPipe) key
	// their IBL/wet/env-dedupe behaviour off gRenderingSpheremap, and the
	// sphere span raises it for its own capture
	// (RenderSphereReflectionsSwappedSpan). This path never did, so the
	// leeds reflection scene rendered as if it were the main frame. Saved
	// before the __try and handed back in the __finally on every path.
	bool savedSpheremap = gRenderingSpheremap;
	// RF5: alpha-write mask guard for the capture (see EnvCaptureAlphaWrite).
	// Pre-seeded so a restore is safe even if the disable call itself faults.
	EnvCaptureAlphaWrite cw = { D3DCOLORWRITEENABLE_ALL, false };
	bool cwApplied = false;
	// Lane G2: CClouds::RenderSkyPolys below leaves ZWRITE off, CULLNONE and
	// fog off in the frame (see SkyDrawState). Snapshot the caller's block
	// before the capture and hand it back in the __finally on every path.
	SkyDrawState skyState;
	SkyDrawStateSave(&skyState);
	__try {
		__try {
			// Checked: without /EHa a fault inside the RW driver's end-update
			// would abort this function before any restore runs. The entry
			// EndUpdate now lives INSIDE the fence (mirror CarPipe::RenderEnvTex
			// F4): a fault between the EndUpdate and the fence used to strand the
			// main camera past its update with the tail's curCamera test unable
			// to tell. On every exit the tail re-pairs via curCamera != cam.
			EnvCheckedEndUpdate(cam);
			MakeEnvmapRasters();
			// FIX 3 (kept): MakeEnvmapRasters can fail and leave the
			// reflection camera's rasters NULL — RwCameraClear/BeginUpdate
			// on it would fault. __leave runs the __finally, which re-pairs
			// RwCameraBeginUpdate(cam) for the EndUpdate above.
			if(!reflectionCam) __leave;
			if(!RwCameraGetRaster(reflectionCam) || !RwCameraGetZRaster(reflectionCam))
				__leave;

			// Viewport invariant: save reflectionCam's view window before
			// overwriting it (mirror of CarPipe::RenderEnvTex's oldvw) so the
			// __finally can restore it on every path.
			oldvw = reflectionCam->viewWindow;
			vwSaved = true;
			RwCameraSetViewWindow(reflectionCam, &cam->viewWindow);

			reflFrame = RwCameraGetFrame(reflectionCam);
			camFrame = RwCameraGetFrame(cam);
			if(!reflFrame || !camFrame) __leave;
			RwFrameTransform(reflFrame, &camFrame->ltm, rwCOMBINEREPLACE);

			// Sky content: the sky dome is sized for the MAIN camera's far
			// plane (the sphere path restores exactly that plane before its
			// sky draw, see the far-clip sequence in
			// RenderSphereReflectionsSwappedSpan). reflectionCam's own far
			// plane (250 m * envMapFarClipMult, MakeEnvmapCam) is not
			// guaranteed to contain it, which would clip the sky out of this
			// capture. Adopt the main camera's far plane for the capture and
			// restore reflectionCam's on every path in the __finally.
			oldFar = RwCameraGetFarClipPlane(reflectionCam);
			farSaved = true;
			RwCameraSetFarClipPlane(reflectionCam, RwCameraGetFarClipPlane(cam));

			// Capture clear: skyTop seed (this path never had the CAR_ENV
			// white blend) then the shared documented floor, so a near-zero
			// skyTop at night/dusk can never clear the env map to pure black.
			EnvCaptureClearColor(&color, false);

			// BeginUpdate contract: NULL means no update context was bound, so
			// the clear/draw below would hit whatever surface was left active
			// and the tail would end a camera that never began. Treat it like
			// the raster NULL guard above: log and bail, the tail re-begins the
			// main camera from the EndUpdate at entry.
			if(!RwCameraBeginUpdate(reflectionCam)){
				if(dbglog_throttle("envcap_leeds_begin"))
					dbglog("[EnvSwap] leeds RwCameraBeginUpdate NULL reflCam=%p - capture skipped",
						(void*)reflectionCam);
				__leave;
			}
			began = true;
			// Clear AFTER BeginUpdate: the camera's colour/Z rasters are only
			// bound as the D3D9 render/depth-stencil targets by the begin, so
			// a pre-begin clear hits whatever surface was left bound (the
			// back buffer) and leaves envFB/envZB holding the previous
			// capture's content and depth.
			clearedCam = RwCameraClear(reflectionCam, &color, rwCAMERACLEARIMAGE | rwCAMERACLEARZ);
			// Bounded one-shot receipt: target format + GetRenderTarget HR
			// + clear result (the shared EnvCaptureClearColor receipt covers
			// the colour policy on both capture paths).
			if(dbglog_first("envcap_leeds_clear"))
				EnvCapLeedsClearReceipt(&color, clearedCam);
			if(!clearedCam && dbglog_throttle("envcap_leeds_clear_fail"))
				dbglog("[EnvSwap] leeds RwCameraClear NULL color=(%u,%u,%u,%u) - capture continues",
					(unsigned)color.red, (unsigned)color.green, (unsigned)color.blue, (unsigned)color.alpha);
			// RF5: pin env alpha to the clear's 255 for the whole capture.
			// No-op on X8R8G8B8 (no alpha channel); on A8R8G8B8 the scene
			// blend equation would otherwise write alpha < 255 and the
			// SRCALPHA-blended env consumers would fade/black out.
			// Armed before the state change so the __finally restores even if
			// the disable call itself faults (cw is pre-seeded above).
			cwApplied = true;
			EnvCaptureAlphaWriteDisable(&cw);
			Scene.camera = reflectionCam;	// they do some begin/end updates with this in the called functions :/
			// AN7: raise the spheremap flag for the capture (see the local's
			// comment above); the __finally restores the caller's value.
			gRenderingSpheremap = true;
			SkyRTProbe("leeds.sky");
			// Checked: a fault in the sky draw no longer aborts the capture
			// (it used to leave envFB holding only the black clear).
			EnvSkyPolysChecked();
			RenderReflectionScene();
			// One-shot content probe: proves envFB is not the clear-only (or
			// fully black) image this bug class produces.
			EnvProbeCaptureLuma("leeds.luma");
			// BP cube capture (round-robin: 1 face per wall-clock window).
			{
				CVector cubePos = TheCamera.GetPosition();
				EnvCubeCapture(cubePos);
			}
		} __except(EXCEPTION_EXECUTE_HANDLER){
			// Throttled (per-frame path, AGENTS.md logging doctrine) — the
			// unthrottled mandate applies to the post-disarm LEAK log only.
			if(dbglog_throttle("envswap_leeds_fault"))
				dbglog("[EnvSwap] RenderReflectionMap_leeds FAULT code=0x%08X — Scene.camera/update restore forced",
					GetExceptionCode());
		}
	} __finally {
		// Unconditional finally-style restore (mirror CarPipe::RenderEnvTex's fence tail).
		Scene.camera = savedcam;
		// AN7: hand back the caller's spheremap flag.
		gRenderingSpheremap = savedSpheremap;
		// Viewport invariant: put reflectionCam's view window back (the
		// in-update camera's viewport derives from it), and its far plane
		// after the sky-content override above.
		if(vwSaved && reflectionCam)
			RwCameraSetViewWindow(reflectionCam, &oldvw);
		if(farSaved && reflectionCam)
			RwCameraSetFarClipPlane(reflectionCam, oldFar);
		// Close the reflection update: `began` gives exact parity with the
		// old unconditional RwCameraEndUpdate(reflectionCam) on the normal
		// path; the curCamera test additionally rescues a half-completed
		// Begin that faulted before setting began (the reflectionCam
		// non-NULL check keeps a NULL==NULL curCamera comparison from
		// driving RwCameraEndUpdate(NULL)).
		if(began || (reflectionCam && (RwCamera*)RWSRCGLOBAL(curCamera) == reflectionCam))
			EnvCheckedEndUpdate(reflectionCam);
		// Re-pair the EndUpdate at function entry on EVERY path (only if an
		// update is not already open on cam — guards against double-begin).
		// Checked: without /EHa a fault in RwCameraBeginUpdate inside the
		// unwinder terminates the process; EnvSwapCheckedReBegin swallows+logs.
		if((RwCamera*)RWSRCGLOBAL(curCamera) != cam)
			EnvSwapCheckedReBegin(cam);
		// RF1: refill the env probe's mip chain from the finished capture.
		// Checked helper (own SEH fence): a fault here is logged and the rest
		// of this finally still runs. Level 0 is never written, so a bail
		// before the capture only re-filters unchanged content.
		// ORDER: must run AFTER the re-begin above. RW's EndUpdate raster-
		// context pop leaves the capture raster bound on the device (the same
		// behaviour sphere.exit documents), and StretchRect rejects a SOURCE
		// surface that is the current render target. Generating the chain
		// while level 0 was still RT0 left levels 1..n undefined, and the
		// gloss-driven tex2Dlod consumers then read black (dark/matte
		// reflections). The re-begin rebinds the main camera's target first.
		EnvGenerateMips();
		// RF5: hand back the pre-capture color-write mask (alpha writes on).
		if(cwApplied) EnvCaptureAlphaWriteRestoreChecked(&cw);
		// Lane G2: hand back the render-state block the sky-polys draw
		// rewrote (ZWRITE/CULL/fog/blend). Restore AFTER the camera re-pair so
		// the probe below reads the state the next world draw will inherit.
		SkyDrawStateRestoreChecked(&skyState);
		SkyRTProbeChecked("leeds.exit");
	}
}

// POD-only SEH fence for the post-swap span (C2712: __try may not coexist
// with destructible locals — the guard object therefore stays in the
// caller's frame). Nested SEH, mirror of CarPipe::RenderEnvTex's fence: the inner
// __try/__except swallows+logs renderer faults; the outer __finally runs the
// finally-style restore on EVERY exit — normal path, __leave bail, swallowed
// fault, or even a fault inside the log handler. The camera-raster swap can
// never strand. Every local is POD and hoisted above the __try so no
// __leave/exception can skip an initialization (C2360).
// Checked main-camera re-begin issued from the span's __finally. SEH cannot
// be nested inside a __finally lexically (MSVC C2702), so the fence lives in
// this POD-only helper (no destructible locals -> no C2712).
void
EnvSwapCheckedReBegin(RwCamera *cam)
{
	__try {
		RwCameraBeginUpdate(cam);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(dbglog_throttle("envswap_rebegin_fault"))
			dbglog("[EnvSwap] main-camera re-begin FAULT code=0x%08X", GetExceptionCode());
	}
}

