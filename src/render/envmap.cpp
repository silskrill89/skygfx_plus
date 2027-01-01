#include "skygfx.h"
#include "neo.h"
#include "env_shared.h"


WRAPPER void DeActivateDirectional(void) { EAXJMP(0x735C70); }
WRAPPER void SetAmbientColours(void) { EAXJMP(0x735D30); }

// We'll use these for all env maps now
RwCamera *reflectionCam;
RwRaster *envFB, *envZB;
RwTexture *reflectionTex;

// ---- BP-style dynamic cube env map (vehicles) ----
// Source: Burnout Paradise (2008) BrnEnvironmentMap.cpp / renderengine
// reflections CubeHistory.h + EnvironmentMap.h (PC leaf). Clean-room
// transplant: axis-aligned 6-face cube, 90deg FOV, half-texel + clip-X
// mirror for D3D9 cube lookup, shader-side R_world sampling. GTA SA is
// Z-up (BP is Y-up); face basis is expressed in SA world space.
// Perf (bp-cube-perf-fix): single cube (live == bind target; no
// snapshot cube, no live->snap StretchRects), face size capped at 128
// (BP native), round-robin 1 face per wall-clock window (~120 ms),
// ensure failure latched, indoor/no-consumer gates.
IDirect3DCubeTexture9 *g_envCube = NULL;
static int g_envCubeSize = 0;
static bool g_envCubeReady = false;
static bool g_envCubeEnsureFailed = false;
static DWORD g_envCubeNextWallMs = 0;
static int g_envCubePendingFaces = 0;
static int g_envCubeNextFace = 0;
static const int g_envCubeFaceCount = 6;
static const int g_envCubeMaxSize = 128;
// Reflection sync: update 1 face per frame (no 120ms gate) so the cube tracks
// camera/light changes as quickly as per-frame specular. Full cube refresh =
// 6 frames (~100ms@60fps) rolling, instead of 720ms.
static const unsigned g_envCubeUpdateMs = 0;
static const DWORD g_envCubeGray = 0xFF808080u;

static const RwV3d g_envCubeFaceDir[6] = {
	{  1.0f,  0.0f,  0.0f }, // +X
	{ -1.0f,  0.0f,  0.0f }, // -X
	{  0.0f,  1.0f,  0.0f }, // +Y (north/forward)
	{  0.0f, -1.0f,  0.0f }, // -Y
	{  0.0f,  0.0f,  1.0f }, // +Z (up)
	{  0.0f,  0.0f, -1.0f }  // -Z (down)
};
static const RwV3d g_envCubeFaceUp[6] = {
	{ 0.0f, 0.0f,  1.0f }, // +X
	{ 0.0f, 0.0f,  1.0f }, // -X
	{ 0.0f, 0.0f,  1.0f }, // +Y
	{ 0.0f, 0.0f,  1.0f }, // -Y
	{ 0.0f,-1.0f,  0.0f }, // +Z: up=-Y
	{ 0.0f, 1.0f,  0.0f }  // -Z: up=+Y
};

static int
EnvCubeTargetSize(void)
{
	int size = config ? config->envMapSize : 256;
	if(size < 64) size = 64;
	if(size > g_envCubeMaxSize) size = g_envCubeMaxSize;
	return size;
}

static void
EnvCubeReleaseResources(void)
{
	if(g_envCube){ g_envCube->Release(); g_envCube = NULL; }
	g_envCubeSize = 0;
	g_envCubeReady = false;
	g_envCubeEnsureFailed = false;
	g_envCubeNextWallMs = 0;
	g_envCubePendingFaces = 0;
	g_envCubeNextFace = 0;
}

bool
EnvCubeAvailable(void)
{
	return g_envCubeReady && g_envCube != NULL && g_envCubeSize > 0;
}

IDirect3DCubeTexture9*
EnvCubeGetSnapshot(void)
{
	return EnvCubeAvailable() ? g_envCube : NULL;
}

int
EnvCubeGetSize(void)
{
	return g_envCubeSize;
}

static bool
EnvCubeEnsure(void)
{
	if(!d3d9device) return false;
	if(g_envCube && g_envCubeSize > 0) return true;
	if(g_envCubeEnsureFailed) return false;
	int size = EnvCubeTargetSize();
	if(!envFB) return false;
	D3DFORMAT fmt = D3DFMT_A8R8G8B8;
	HRESULT hr = d3d9device->CreateCubeTexture(size, 1, D3DUSAGE_RENDERTARGET,
		fmt, D3DPOOL_DEFAULT, &g_envCube, NULL);
	if(FAILED(hr) || !g_envCube){
		fmt = D3DFMT_X8R8G8B8;
		hr = d3d9device->CreateCubeTexture(size, 1, D3DUSAGE_RENDERTARGET,
			fmt, D3DPOOL_DEFAULT, &g_envCube, NULL);
	}
	if(FAILED(hr) || !g_envCube){
		g_envCubeEnsureFailed = true;
		if(dbglog_throttle("envcube_create_fail"))
			dbglog("[EnvCube] create failed hr=0x%08X size=%d", (unsigned)hr, size);
		return false;
	}
	// Gray-fill every face (BP CubeHistory: incomplete faces read 0xFF808080).
	for(int face = 0; face < g_envCubeFaceCount; face++){
		IDirect3DSurface9 *dst = NULL;
		if(SUCCEEDED(g_envCube->GetCubeMapSurface((D3DCUBEMAP_FACES)face, 0, &dst)) && dst){
			HRESULT hr = d3d9device->ColorFill(dst, NULL, g_envCubeGray);
			if(FAILED(hr) && dbglog_throttle("envcube_grayfill"))
				dbglog("[EnvCube] ColorFill face=%d failed hr=0x%08X", face, (unsigned)hr);
			dst->Release();
		}
	}
	g_envCubeSize = size;
	g_envCubeReady = true;
	dbglog("[EnvCube] created size=%d fmt=%u (BP face %dx%d, 6 faces, single cube)",
		size, (unsigned)fmt, size, size);
	return true;
}

// ---- Sphere env-map update cadence (PE1, wall-clock) ----
// The sphere pass re-renders the whole world into envFB every frame
// (ranked VERY HIGH in the lag profile). Instead, render at most every
// ENVMAP_UPDATE_INTERVAL_MS (wall-clock, stable across FPS) and reuse the
// previous envFB content on skipped frames. A stale reflection across resets
// is not acceptable, so every invalidation below forces a render.
// Camera-stationary reuse: when position delta <0.25m and rotation <0.5deg,
// the capture is reused even if the interval is due (avoids redundant world
// re-render while standing still). Teleport/cutscene jumps force a render.
// NOTE (reflection-sync): interval dropped to 1 frame cadence (0ms gate) so
// sphere env reflections track camera/light changes as quickly as per-frame
// specular. The frozen/stationary reuse still prevents redundant re-renders
// while paused; moving-camera and lighting changes update every frame.
static const DWORD ENVMAP_UPDATE_INTERVAL_MS = 0;            // per-frame (reflection sync with specular)
static const float ENVMAP_CAM_JUMP_DIST_SQ = 30.0f * 30.0f;  // teleport/cutscene cut, not driving
static const float ENVMAP_CAM_STILL_DIST_SQ = 0.25f * 0.25f;  // stationary reuse position threshold
static const float ENVMAP_CAM_STILL_COS = 0.9999619f;         // cos(0.5 deg), stationary rotation threshold
static DWORD envUpdateLastWallMs = 0;    // GetTickCount() of the last render
static bool envUpdateHasWallMs = false;  // false until the first render
static unsigned envUpdateLastRenderFrame = 0; // renderFrame of the last render (diag only)
static bool envUpdateHasRenderFrame = false;  // false until the first render
RwRaster *envUpdateLastFB = NULL;  // envFB identity at the last render
int envUpdateLastSize = 0;         // config->envMapSize at the last render
int envUpdateLastPipe = -1;        // config->vehiclePipe at the last render
static CVector envUpdateLastPos;          // camera position at the last render
static RwV3d envUpdateLastAt, envUpdateLastUp; // camera frame LTM basis at the last render
static bool envUpdateHasLtm = false; // false when the last render had no LTM (no rotation reuse)
bool envUpdateHasPos = false;      // false until the first render
static int envLoggedSize = -1;     // envMapSize of the last "envFB recreated" receipt
static unsigned env2dCaptureCount = 0; // bounded receipt counters
static unsigned env2dSkipCount = 0;

// ---- Reflective-consumer cadence (PERF6) ----
// reflectionTex is bound ONLY by the vehicle-pipe material callbacks
// (leeds/mobile/Modern/Env entries in vehiclePipe.cpp; the PS2 fallback
// callback uses the game's own MatFX env texture, never ours). A render list
// without any vehicle therefore cannot lead to a sample of the sphere env
// map, and re-rendering it is pure waste. The list is built AFTER the capture
// decision in the same invocation, so the scan result applies to the NEXT
// invocation (same one-frame lag class as the every-2nd-call cadence above).
// Skips are capped so the first vehicle after a car-free streak reads an env
// map at most ENVMAP_NO_CONSUMER_MAX_SKIPS invocations old.
static const unsigned ENVMAP_NO_CONSUMER_MAX_SKIPS = 6;
static bool envConsumerSeen = true;         // conservative until the first scan
static unsigned envConsumerMissScans = 0;   // consecutive vehicle-free scans
unsigned envConsumerSkips = 0;       // invocations skipped in this streak

// ---- Env-map reset invalidation ----
// envFB/envZB are D3DPOOL_DEFAULT camera-texture rasters: a device Reset
// frees every resource in that pool. ReleaseEnvMapResources (below) drops
// the pair on the reset path and clears the cadence keys, so the allocator
// handing a new pair back at the same address can never be mistaken for the
// old one. (The former INTZ generation leg was inert: the INTZ depth hook is
// removed and DepthHook_IntzGeneration() is a constant-0 stub.)

// ---- Env capture range ----
// The far plane / fog distance the capture camera carries while a capture
// phase runs. The projection matrix is built at RwCameraBeginUpdate from the
// fields' values at that moment: writes AFTER the begin do not re-clip
// anything, they only keep the field-based frustum tests (and fog, if a
// renderer re-enables it) consistent with the 60 m render list. One helper so
// every phase sets both fields in one place.
static void
EnvCaptureRangeSet(RwCamera *cam, float farPlane, float fogDistance)
{
	if(!cam)
		return;
	RwCameraSetFarClipPlane(cam, farPlane);
	RwCameraSetFogDistance(cam, fogDistance);
}

// Release env map resources on device reset (called from postfx
// OnDeviceReset, i.e. BEFORE the game's IDirect3DDevice9::Reset).
// envFB/envZB are camera-texture/zbuffer rasters — both D3DPOOL_DEFAULT,
// so they MUST be released before Reset or the Reset fails. Detach them
// first so reflectionCam / reflectionTex never keep a dangling pointer,
// then destroy + NULL them; MakeEnvmapRasters recreates the pair lazily
// on the next use (it cannot early-out while they are NULL).
void ReleaseEnvMapResources(void)
{
	if(reflectionCam){
		RwCameraSetRaster(reflectionCam, NULL);
		RwCameraSetZRaster(reflectionCam, NULL);
	}
	if(reflectionTex)
		RwTextureSetRaster(reflectionTex, NULL);
	if(envFB){ RwRasterDestroy(envFB); envFB = NULL; }
	if(envZB){ RwRasterDestroy(envZB); envZB = NULL; }
	// Reset receipt (bounded: once per device reset): what was dropped and
	// that the recreate receipt will print again for the same size.
	dbglog("[EnvMap] ReleaseEnvMapResources: dropped envFB/envZB (reflCam=%p reflTex=%p) - cadence keys reset",
		(void*)reflectionCam, (void*)reflectionTex);
	// The pair is gone: no cached identity may be trusted afterwards (a
	// recreated pair can land on the same address). The next
	// MakeEnvmapRasters creates afresh and forces the sphere pass to render.
	envUpdateLastFB = NULL;
	envUpdateHasPos = false;
	envUpdateHasLtm = false;
	envUpdateHasRenderFrame = false;
	envUpdateLastRenderFrame = 0;
	envUpdateLastSize = 0;
	envUpdateLastPipe = -1;
	envConsumerSkips = 0;
	envLoggedSize = -1;
	// Cube textures are D3DPOOL_DEFAULT too; drop them before Reset.
	EnvCubeReleaseResources();
	// The luma probe's cached SYSTEMMEM surface is also device-scoped.
	EnvProbeReleaseCachedSys();
}

/* Create envmap rasters as we need them and attach them to cam */
void
MakeEnvmapRasters(void)
{
	int size = EnvMapRasterSize();
	// Reuse only a FULL pair of the right dimensions that is actually attached
	// to every owner (camera and texture). A size-only check could early-out
	// into a pair that MakeEnvmapCam never saw (camera created later) or that
	// a detached holder left behind, leaving the capture without rasters.
	bool pairSized = envFB && envZB &&
		envFB->width == size && envFB->height == size &&
		envZB->width == size && envZB->height == size;
	bool attached = pairSized &&
		(!reflectionCam ||
		 (RwCameraGetRaster(reflectionCam) == envFB && RwCameraGetZRaster(reflectionCam) == envZB)) &&
		(!reflectionTex || RwTextureGetRaster(reflectionTex) == envFB);
	if(pairSized && attached)
		return;
	// Create the replacements FIRST. The old code destroyed envFB/envZB
	// before creating the new pair, so a failed RwRasterCreate (OOM, lost
	// device) left the reflection camera and reflectionTex pointing at
	// freed memory. On failure we now keep the old rasters alive.
	// RF1: the probe carries a full mip chain (level 0 is the capture target,
	// levels 1..n are regenerated from it after every capture - see
	// EnvGenerateMips above), so gloss-driven tex2Dlod env samples can read
	// blurred levels instead of clamping to chrome mip 0. RW derives the level
	// count from the format flag; if the D3D9 driver refuses a mipmapped
	// camera texture, fall back to the legacy single-level raster.
	RwRaster *newFB = RwRasterCreate(size, size, 0, rwRASTERTYPECAMERATEXTURE | rwRASTERFORMATMIPMAP);
	if(!newFB)
		newFB = RwRasterCreate(size, size, 0, rwRASTERTYPECAMERATEXTURE);
	RwRaster *newZB = RwRasterCreate(size, size, 0, rwRASTERTYPEZBUFFER);
	if(!newFB || !newZB){
		// Symmetric cleanup of the half-created pair; old rasters untouched.
		if(newFB) RwRasterDestroy(newFB);
		if(newZB) RwRasterDestroy(newZB);
		if(dbglog_throttle("envmap_create_fail"))
			dbglog("[EnvMap] MakeEnvmapRasters: RwRasterCreate failed size=%d newFB=%p newZB=%p oldFB=%p oldZB=%p (old pair kept)",
				size, (void*)newFB, (void*)newZB, (void*)envFB, (void*)envZB);
		return;
	}
	// Attach the new pair before releasing the old one so no camera or
	// texture ever holds a dangling raster pointer in between.
	if(reflectionCam){
		RwCameraSetRaster(reflectionCam, newFB);
		RwCameraSetZRaster(reflectionCam, newZB);
	}
	if(reflectionTex){
		RwTextureSetRaster(reflectionTex, newFB);
		// Sampler setup for the env texture (s1 in every PBR entry that
		// samples it). The content is a PERSPECTIVE capture whose edges are
		// not continuous, and every live s1 consumer clamps its UVs to
		// [0,1] (VehiclePBR_Modern main()/main_building(), Glass_Vehicle
		// all saturate()), so the RwTextureCreate default WRAP only makes
		// bilinear filtering blend the left edge into the right one at the
		// border (a seam ring on reflections). CLAMP matches the saturated
		// UV domain; it is also the standard mode for the legacy sphere-map
		// consumers, whose disc is inscribed in the unit square.
		RwTextureSetAddressing(reflectionTex, rwTEXTUREADDRESSCLAMP);
		// RF1: the filter is mip-aware only when the probe actually got a
		// chain. D3D9 treats a texture as single-level when MIPFILTER is
		// NONE, so a plain LINEAR filter would make the tex2Dlod LOD in the
		// env consumers unreachable and the chain dead weight; without a
		// chain (driver ignored the MIPMAP flag) LINEAR is exactly the
		// legacy behaviour. This is only the initial guess: the first
		// capture re-derives it from the generation result
		// (EnvMipFilterApply), which also covers a probe that reads 1 here
		// by accident (invalid raster extension) or a chain that fails.
		RwTextureSetFilterMode(reflectionTex,
			EnvProbeMipLevels(newFB) > 1 ? rwFILTERLINEARMIPLINEAR : rwFILTERLINEAR);
	}
	if(envFB) RwRasterDestroy(envFB);
	if(envZB) RwRasterDestroy(envZB);
	envFB = newFB;
	envZB = newZB;
	// The sphere-pass cadence cache keys on envFB's ADDRESS: a recreated
	// raster can land on the same address, so invalidate it explicitly and
	// let the next pass render instead of reusing undefined content.
	envUpdateLastFB = NULL;
	envUpdateHasPos = false;
	envUpdateHasLtm = false;
	// Format policy (RF5): CAMERATEXTURE + depth 0 = display-mode format,
	// inherited from the back buffer (X8R8G8B8 normally, A8R8G8B8 possible).
	// No explicit rwRASTERFORMAT is requested on purpose: the sphere capture
	// swaps envFB onto the MAIN camera, so its format must stay compatible
	// with the back buffer, and forcing A8 in an X8 mode would turn the
	// previously implicit alpha=1 into a live channel. Alpha is pinned to 255
	// during the captures instead (EnvCaptureAlphaWriteDisable above).
	if(size != envLoggedSize){
		envLoggedSize = size;
		// RF1: levels proves whether the driver honoured rwRASTERFORMATMIPMAP
		// on the camera texture (1 = legacy single level, chain generation is
		// a no-op and the sampler stays LINEAR).
		dbglog("[EnvMap] envFB recreated %dx%d (envMapSize=%d reflectionMsaaLevel=%d) depth=%d cFormat=0x%X levels=%u (display-mode format)",
			(int)newFB->width, (int)newFB->height,
			config ? config->envMapSize : -1,
			config ? config->reflectionMsaaLevel : -1,
			(int)newFB->depth, (unsigned)newFB->cFormat, EnvProbeMipLevels(envFB));
	}
}

void
MakeEnvmapCam(void)
{
	// Idempotent: a second call would overwrite the existing camera (and its
	// frame) and leak both. Callers init once, but the guard makes a retry safe.
	if(reflectionCam)
		return;
	reflectionCam = RwCameraCreate();
	if(!reflectionCam){
		dbglog("[EnvMap] MakeEnvmapCam: RwCameraCreate failed");
		return;
	}
	RwFrame *frame = RwFrameCreate();
	if(!frame){
		dbglog("[EnvMap] MakeEnvmapCam: RwFrameCreate failed - reflection camera destroyed");
		RwCameraDestroy(reflectionCam);
		reflectionCam = NULL;
		return;
	}
	RwCameraSetFrame(reflectionCam, frame);
	// A pair created before this camera (MakeEnvmapRasters first) must be
	// attached here too, or MakeEnvmapRasters' early-out would never do it.
	if(envFB) RwCameraSetRaster(reflectionCam, envFB);
	if(envZB) RwCameraSetZRaster(reflectionCam, envZB);
	RwCameraSetNearClipPlane(reflectionCam, 0.1f);
	RwCameraSetFarClipPlane(reflectionCam, 250.0f * (config ? config->envMapFarClipMult : 1.0f));
	RwV2d vw;
	vw.x = vw.y = 0.4f;
	RwCameraSetViewWindow(reflectionCam, &vw);
	if(Scene.world)
		RpWorldAddCamera(Scene.world, reflectionCam);
}

// (Dead DEBUGENVTEX screen-quad block removed: compiled out, and the live
// quad builder is CarPipe::MakeScreenQuad in neo_env.cpp.)

class CAtomicModelInfo : public CBaseModelInfo
{
public:
	uint16 GetWetRoadReflection(void) { return m_flags & (1<<8); }
	// more...
};


WRAPPER void CEntity::GetBoundCentre(CVector *v) { EAXJMP(0x534290); }
WRAPPER bool CEntity::GetIsOnScreen_orig(void) { EAXJMP(0x534540); }

CBaseModelInfo **CModelInfo__ms_modelInfoPtrs;// = (CBaseModelInfo**)0xA9B0C8;
CBaseModelInfo*
GetModelInfo(CEntity *e)
{
	static bool init;
	if(!init){
		CModelInfo__ms_modelInfoPtrs = *(CBaseModelInfo***)(0x4C5960 + 3);
		init = true;
	}
	if(!e || !CModelInfo__ms_modelInfoPtrs)
		return NULL;
	// ms_modelInfoPtrs has 0x4E20 (20000) entries; the game's own accessor
	// bounds the same way (cmp ecx, 0x4E20 at 0x4C5971).
	if(e->m_nModelIndex >= 0x4E20){
		if(dbglog_throttle("envmodelinfo_oob"))
			dbglog("[EnvMap] GetModelInfo: model index %u out of range (>=20000) entity=%p",
				(unsigned)e->m_nModelIndex, (void*)e);
		return NULL;
	}
	return CModelInfo__ms_modelInfoPtrs[e->m_nModelIndex];
}

class CRenderer
{
public:
	static CVector &ms_vecCameraPosition;
	static CEntity **&ms_aVisibleEntityPtrs;
	static CEntity **&ms_aVisibleLodPtrs;
	static int &ms_nNoOfVisibleEntities;
	static int &ms_nNoOfVisibleLods;

	static void RenderOneRoad(CEntity *e);
	static void RenderOneNonRoad(CEntity *e);
	static void RenderRoadsAndBuildings(void);
	static void RenderFadingInBuildings(void);
};

CVector &CRenderer::ms_vecCameraPosition = *(CVector*)0xB76870;
CEntity **&CRenderer::ms_aVisibleEntityPtrs = *(CEntity***)(0x553526 + 3); //0xB75898;	// [1000]
CEntity **&CRenderer::ms_aVisibleLodPtrs = *(CEntity***)(0x5534F2 + 3); //0xB748F8;		// [1000]
int &CRenderer::ms_nNoOfVisibleEntities = *(int*)0xB76844;
int &CRenderer::ms_nNoOfVisibleLods = *(int*)0xB76840;

WRAPPER void CRenderer::RenderOneRoad(CEntity *e) { EAXJMP(0x553230); }
WRAPPER void CRenderer::RenderOneNonRoad(CEntity *e) { EAXJMP(0x553260); }
// (Unused CRenderer member wrappers removed: RenderRoads / RenderEverythingBarRoads /
// RenderFadingInEntities / RenderFadingInUnderwaterEntities had zero callers; the
// live wrappers are the CRenderer__* globals in neo_render.cpp.)


CLinkList<CVisibilityPlugins::AlphaObjectInfo> &CVisibilityPlugins::m_alphaList = *(CLinkList<CVisibilityPlugins::AlphaObjectInfo>*)0xC88070;
CLinkList<CVisibilityPlugins::AlphaObjectInfo> &CVisibilityPlugins::m_alphaBoatAtomicList = *(CLinkList<CVisibilityPlugins::AlphaObjectInfo>*)0xC880C8;
CLinkList<CVisibilityPlugins::AlphaObjectInfo> &CVisibilityPlugins::m_alphaEntityList = *(CLinkList<CVisibilityPlugins::AlphaObjectInfo>*)0xC88120;
CLinkList<CVisibilityPlugins::AlphaObjectInfo> &CVisibilityPlugins::m_alphaUnderwaterEntityList = *(CLinkList<CVisibilityPlugins::AlphaObjectInfo>*)0xC88178;
CLinkList<CVisibilityPlugins::AlphaObjectInfo> &CVisibilityPlugins::m_alphaReallyDrawLastList = *(CLinkList<CVisibilityPlugins::AlphaObjectInfo>*)0xC881D0;
WRAPPER uint16 CVisibilityPlugins::GetUserValue(RpAtomic *atm) { EAXJMP(0x7323A0); }



inline float sq(float f) { return f*f; }
float sphereRadius;

/* This is unfortunately not enough to render sphere maps.
 * The game has more logic to cull objects, but I don't quite know where.
 * In the worst case whole sectors will be culled. */
bool
CEntity::GetIsOnScreen(void)
{
	if(sphereRadius != 0.0f){
		float r;
		CVector c;
		// GetBoundRadius() derefs GetModelInfo(this)->pColModel->sphere:
		// guard both so an unset/out-of-range model cannot fault the cull.
		CBaseModelInfo *mi = GetModelInfo(this);
		if(!mi || !mi->pColModel)
			return false;
		GetBoundCentre(&c);
		r = GetBoundRadius();
		return sq(r) + sq(sphereRadius) >
			sq(reflectionCamPos.x - c.x) +
			sq(reflectionCamPos.y - c.y) +
			sq(reflectionCamPos.z - c.z);
	}
	return GetIsOnScreen_orig();
}

// Streaming-eviction variant of the on-screen hook, installed only at the
// CStreaming::DeleteLeastUsedEntityRwObject call site (0x409870):
//   DeleteLeastUsedEntityRwObject (0x409760) <- RemoveLeastUsedModel (0x40CFD0)
//   <- MakeSpaceFor (0x40E120) / DeleteRwObjectsBehindCamera (0x40D7C0)
// While the sphere capture is active the main camera's far plane is
// sphereRadius (~60 m) and the LOD scales are shrunk (0.1/0.12), so the
// sphere test in GetIsOnScreen() above would call every entity beyond the
// env-map radius "off-screen" and the streaming system could free RwObjects
// the main scene still renders. In the capture window answer "on-screen"
// unconditionally: sphereRadius is the window flag and SphereReflectionGuard
// ::Disarm clears it on every exit (span tail, __finally, destructor).
// Outside the window this is exactly the original hook.
bool
CEntity::GetIsOnScreen_Streaming(void)
{
	if(sphereRadius != 0.0f)
		return true;
	return GetIsOnScreen_orig();
}

//bool
//CEntity::IsEntityOccluded(void)
//{
//	return false;
//}

void
CVisibilityPlugins::RenderFadingBuildings(void)
{
	for(auto i = m_alphaEntityList.m_lnListTail.m_pPrev; i != &m_alphaEntityList.m_lnListHead; i = i->m_pPrev){
		if(!i->V().pObject || !i->V().callback)
			continue;
		if(((CEntity*)i->V().pObject)->nType == ENTITY_TYPE_BUILDING)
			i->V().callback(i->V().pObject, i->V().fCompareValue);
	}
}


void
CRenderer::RenderRoadsAndBuildings(void)
{
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLBACK);
	if(CGame__currArea == 0)
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)140);
	if(ms_aVisibleEntityPtrs)
	for(int i = 0; i < ms_nNoOfVisibleEntities; i++){
		CEntity *e = ms_aVisibleEntityPtrs[i];
		if(!e)
			continue;
		int type = e->nType;
		if(type == ENTITY_TYPE_BUILDING){
			CBaseModelInfo *mi = GetModelInfo(e);
			if(mi && ((CAtomicModelInfo*)mi)->GetWetRoadReflection())
				RenderOneRoad(e);
			else
				RenderOneNonRoad(e);
		}
	}
	// SA does something with the camera's z values here but that has no effect on d3d
	if(ms_aVisibleLodPtrs)
	for(int i = 0; i < ms_nNoOfVisibleLods; i++){
		CEntity *e = ms_aVisibleLodPtrs[i];
		if(e)
			RenderOneNonRoad(e);
	}
}

void
CRenderer::RenderFadingInBuildings(void)
{
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLBACK);
	// Save/restore the directional-light atomics flag. Vanilla activates the
	// directional around fading-building renders (VisibilityPlugins/Renderer
	// pairs); leaving it off after this pass made vehicle sun uploads see a
	// cleared rpLIGHTLIGHTATOMICS and zero the sun for 1 frame (cutscene taxi
	// flicker). Restore only when it was active before we cleared it.
	RwUInt32 dirFlags = (pDirect && RpLightGetFrame(pDirect)) ? RpLightGetFlags(pDirect) : 0;
	const bool dirWasActive = (dirFlags & rpLIGHTLIGHTATOMICS) != 0;
	DeActivateDirectional();
	SetAmbientColours();
	CVisibilityPlugins::RenderFadingBuildings();
	if(dirWasActive && pDirect){
		// Restore the atomics flag (equivalent to ActivateDirectional() for the
		// flag gate). Guard pDirect in case it was cleared during the pass.
		RpLightSetFlags(pDirect, RpLightGetFlags(pDirect) | rpLIGHTLIGHTATOMICS);
	}
}



void
RenderReflectionScene(void)
{
	reflectionCamPos = TheCamera.GetPosition(); //use camera position for reflections, like any other game as GTA V, makes much more sense than default skygfx that uses player pos
	/*if (CCutsceneMgr__ms_running)
		reflectionCamPos = TheCamera.GetPosition();
	else
		reflectionCamPos = FindPlayerPed(-1)->GetPosition();*/

	DefinedState();
	/* We do have fog for the sphere map but we have to calculate it ourselves  */
	// Save the caller's fog state on all three layers and force it off for the
	// reflection scene (the renderers below force it back on through the rw
	// cache). Restored unconditionally at the end; the guard's Disarm restore
	// is the SEH backstop for a fault in a renderer.
	EnvFogState savedFog;
	EnvFogSave(&savedFog);
	EnvFogSet(false);

	// Render the opaque world
	CRenderer::RenderRoadsAndBuildings();
	// and the transparent world
	CRenderer::RenderFadingInBuildings();

	EnvFogRestore(&savedFog);
}

/* CLASS 6: DrawDebugEnvMap removed — dead code, F3 key check with empty body */

void EnvScanRenderListForConsumer(void);	// defined below (needs CRenderer)

// ---- BP cube face capture ----
// One axis-aligned face is rendered into envFB (reflection camera target)
// and StretchRect-copied into the live cube. SEH-fenced; the copy only
// runs after the face render. Round-robin: the caller (EnvCubeCapture)
// selects 1 face per wall-clock window.
static void
EnvCubeBuildFaceMatrix(RwMatrix *m, const RwV3d *pos, int face)
{
	// Build a view-like camera frame. RW camera looks down +Y in camera space? 
	// RW uses: at = forward, up = up, right = at x up (left-handed-ish conventions vary).
	// We construct LTM: at = look dir, up = up dir, right = cross(up, at).
	const RwV3d at = g_envCubeFaceDir[face];
	const RwV3d up = g_envCubeFaceUp[face];
	RwV3d right;
	RwV3dCrossProduct(&right, &up, &at); // RW: right = up x at
	// normalize defensively
	float rl = sqrtf(right.x*right.x + right.y*right.y + right.z*right.z);
	if(rl > 1e-6f){ right.x/=rl; right.y/=rl; right.z/=rl; }
	m->right = right;
	m->up = up;
	m->at = at;
	m->pos = *pos;
	m->flags = 0;
	RwMatrixUpdate(m);
}

static bool
EnvCubeCopyFaceFromEnvFB(IDirect3DDevice9 *dev, int face)
{
	if(!dev || !g_envCube || face < 0 || face > 5) return false;
	IDirect3DSurface9 *src = NULL;
	IDirect3DSurface9 *dst = NULL;
	bool ok = false;
	__try {
		HRESULT hr = dev->GetRenderTarget(0, &src);
		if(FAILED(hr) || !src) { src = NULL; __leave; }
		hr = g_envCube->GetCubeMapSurface((D3DCUBEMAP_FACES)face, 0, &dst);
		if(FAILED(hr) || !dst) { dst = NULL; __leave; }
		hr = dev->StretchRect(src, NULL, dst, NULL, D3DTEXF_LINEAR);
		ok = SUCCEEDED(hr);
		if(!ok && dbglog_throttle("envcube_stretch"))
			dbglog("[EnvCube] StretchRect face=%d failed hr=0x%08X", face, (unsigned)hr);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(dbglog_throttle("envcube_copy_fault"))
			dbglog("[EnvCube] face copy FAULT face=%d code=0x%08X", face, GetExceptionCode());
		ok = false;
	}
	if(dst) dst->Release();
	if(src) src->Release();
	return ok;
}

void
EnvCubeCapture(const CVector &camPos)
{
	if(!d3d9device || !reflectionCam || !envFB || !envZB) return;
	if(!config || config->vehiclePipe != CAR_MODERN) return;
	if(config->legacyFaithful) return;
	// Indoor (area set) / cutscene: no vehicle env consumer there; the
	// bind gates in the vehicle callbacks already report cube=0.
	if(CGame__currArea && *CGame__currArea != 0) return;
	// No reflective consumer seen: skip (same gate as the 2D cadence).
	if(!envConsumerSeen) return;
	if(!EnvCubeEnsure()) return;

	// Wall-clock cadence: RWSRCGLOBAL(renderFrame) ticks advance
	// thousands/s, so the old same-frame dedupe never gated anything.
	DWORD nowMs = GetTickCount();
	if(nowMs < g_envCubeNextWallMs) return;
	g_envCubeNextWallMs = nowMs + g_envCubeUpdateMs;
	// Round-robin: publish 1 face per window; a full refresh (6 faces)
	// restarts every g_envCubePendingFaces <= 0.
	if(g_envCubePendingFaces <= 0){
		g_envCubePendingFaces = g_envCubeFaceCount;
		g_envCubeNextFace = 0;
	}
	int cubeFace = g_envCubeNextFace;

	RwCamera *savedCam = Scene.camera;
	RwFrame *reflFrame = RwCameraGetFrame(reflectionCam);
	RwFrame *mainFrame = Scene.camera ? RwCameraGetFrame(Scene.camera) : NULL;
	if(!reflFrame) return;

	// Save device RT0/DS/viewport + D3DTS_PROJECTION (C-2): the face
	// renders bind envFB as RT0 via RwCameraBeginUpdate; restore after.
	IDirect3DSurface9 *prevRT0 = NULL;
	IDirect3DSurface9 *prevDS = NULL;
	D3DVIEWPORT9 prevVP; bool vpSaved = false;
	D3DMATRIX savedProj; bool projSaved = false;
	HRESULT hrRT = d3d9device->GetRenderTarget(0, &prevRT0);
	if(FAILED(hrRT)) prevRT0 = NULL;
	d3d9device->GetDepthStencilSurface(&prevDS);
	vpSaved = SUCCEEDED(d3d9device->GetViewport(&prevVP));
	HRESULT hrProj = d3d9device->GetTransform(D3DTS_PROJECTION, &savedProj);
	projSaved = SUCCEEDED(hrProj);

	// Save camera params
	RwV2d oldVw = reflectionCam->viewWindow;
	float oldFar = RwCameraGetFarClipPlane(reflectionCam);
	float oldFog = RwCameraGetFogDistance(reflectionCam);
	float oldNear = RwCameraGetNearClipPlane(reflectionCam);

	// BP projection: 90deg FOV, aspect 1, near 0.1, far 75*mult
	const float bpFar = 75.0f * (config ? config->envMapFarClipMult : 1.0f);
	RwV2d cubeVw; cubeVw.x = 1.0f; cubeVw.y = 1.0f; // tan(45deg)
	RwCameraSetViewWindow(reflectionCam, &cubeVw);
	RwCameraSetNearClipPlane(reflectionCam, 0.1f);
	RwCameraSetFarClipPlane(reflectionCam, bpFar);
	RwCameraSetFogDistance(reflectionCam, bpFar * 0.75f);

	// Save fog state / alpha write / sky state across the whole cube pass.
	EnvFogState savedFog; EnvFogSave(&savedFog); EnvFogSet(false);
	EnvCaptureAlphaWrite cw = { D3DCOLORWRITEENABLE_ALL, false };
	bool cwApplied = false;
	SkyDrawState skyState; SkyDrawStateSave(&skyState);

	bool oldSpheremap = gRenderingSpheremap;
	gRenderingSpheremap = true; // prevent feedback/binding during capture
	int published = 0;
	// Round-robin: publish only the selected face this window (1 of 6).
	for(int f = 0; f < 1; f++){
		int face = cubeFace;
		bool faceOk = false;
		__try {
			__try {
				// Orient camera
				RwV3d pos; pos.x = camPos.x; pos.y = camPos.y; pos.z = camPos.z;
				RwMatrix m;
				EnvCubeBuildFaceMatrix(&m, &pos, face);
				RwFrameTransform(reflFrame, &m, rwCOMBINEREPLACE);

				// Use reflectionCam as active camera for the scene renderers.
				Scene.camera = reflectionCam;
				if(!RwCameraBeginUpdate(reflectionCam)) __leave;

				// BP PC leaf (EnvironmentMap.h): mirror clip X + half-texel
				// shift so D3D9 cube lookup orientation/texel centres match.
				// Best-effort on fixed-function projection; RW shader path
				// uses its own matrix uploads (documented limitation).
				if(d3d9device){
					D3DMATRIX proj;
					if(SUCCEEDED(d3d9device->GetTransform(D3DTS_PROJECTION, &proj))){
						const float inv = 1.0f / (float)g_envCubeSize;
						proj._11 = -proj._11;
						proj._31 -= proj._34 * inv;
						proj._32 += proj._34 * inv;
						proj._41 -= proj._44 * inv;
						proj._42 += proj._44 * inv;
						d3d9device->SetTransform(D3DTS_PROJECTION, &proj);
					}
				}

				RwRGBA color;
				EnvCaptureClearColor(&color, false);
				RwCameraClear(reflectionCam, &color, rwCAMERACLEARIMAGE | rwCAMERACLEARZ);
				if(!cwApplied){ cwApplied = true; EnvCaptureAlphaWriteDisable(&cw); }
				EnvSkyPolysChecked();
				CarPipe::RenderReflectionScene();
				// Single copy per face: envFB (RT0) -> cube face.
				faceOk = EnvCubeCopyFaceFromEnvFB(d3d9device, face);
				if(faceOk) published++;
				RwCameraEndUpdate(reflectionCam);
				Scene.camera = savedCam;
			} __except(EXCEPTION_EXECUTE_HANDLER) {
				if(dbglog_throttle("envcube_face_fault"))
					dbglog("[EnvCube] face %d FAULT code=0x%08X", face, GetExceptionCode());
				// try to end update if active
				if(reflectionCam && (RwCamera*)RWSRCGLOBAL(curCamera) == reflectionCam)
					EnvCheckedEndUpdate(reflectionCam);
				Scene.camera = savedCam;
				faceOk = false;
			}
		} __finally {
			// nothing per-face beyond what __except did; Scene.camera restored
		}
	}
	// Advance the round-robin.
	cubeFace = (cubeFace + 1) % g_envCubeFaceCount;
	g_envCubePendingFaces--;

	// Restore capture states
	if(cwApplied) EnvCaptureAlphaWriteRestoreChecked(&cw);
	SkyDrawStateRestoreChecked(&skyState);
	EnvFogRestore(&savedFog);
	gRenderingSpheremap = oldSpheremap;
	Scene.camera = savedCam;

	// Restore camera params
	RwCameraSetViewWindow(reflectionCam, &oldVw);
	RwCameraSetNearClipPlane(reflectionCam, oldNear);
	RwCameraSetFarClipPlane(reflectionCam, oldFar);
	RwCameraSetFogDistance(reflectionCam, oldFog);
	// Restore frame to main camera frame to avoid leaving weird orientation? not critical
	if(mainFrame)
		RwFrameTransform(reflFrame, &mainFrame->ltm, rwCOMBINEREPLACE);

	// Restore D3DTS_PROJECTION (C-2) and the device RT0/DS/viewport
	// saved at entry: the face renders bind envFB as RT0 via
	// RwCameraBeginUpdate; without this restore the capture leaks the
	// envFB target into the main pass.
	__try {
		if(projSaved) d3d9device->SetTransform(D3DTS_PROJECTION, &savedProj);
		if(prevRT0) d3d9device->SetRenderTarget(0, prevRT0);
		if(prevDS) d3d9device->SetDepthStencilSurface(prevDS);
		if(vpSaved) d3d9device->SetViewport(&prevVP);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("envcube_restore_fault"))
			dbglog("[EnvCube] restore FAULT code=0x%08X", GetExceptionCode());
	}

	if(dbglog_throttle("envcube_capture"))
		dbglog("[EnvCube] capture frame=%u faces=%d/6 pending=%d size=%d",
			(unsigned)RWSRCGLOBAL(renderFrame), published,
			g_envCubePendingFaces, g_envCubeSize);
}

// ---- Shared capture-cadence decision (PE1 keys, used by BOTH paths) ----
// RenderSphereReflections and the leeds/neo env paths share the wall-clock
// cadence and "last rendered" keys declared at the top of this file, so
// whichever path the active vehicle pipe uses gets the same 10 Hz gate, the
// same teleport invalidation, the same stationary-camera reuse and (when
// gateConsumer is set) the same reflective-consumer gate. `forceRender`
// carries caller-specific invalidation (raster identity, envMapSize, pipe).
// Returns true when this invocation must render; a render restarts the clock.
bool
EnvCadenceDecide(const CVector &camPos, RwMatrix *camLtm, bool forceRender, bool gateConsumer)
{
	if(!forceRender && envUpdateHasPos){
		float dx = camPos.x - envUpdateLastPos.x;
		float dy = camPos.y - envUpdateLastPos.y;
		float dz = camPos.z - envUpdateLastPos.z;
		if(dx*dx + dy*dy + dz*dz > ENVMAP_CAM_JUMP_DIST_SQ)
			forceRender = true; // teleport/cutscene cut
	}

	// Stationary reuse: position delta <0.25m and rotation <0.5deg means the
	// reflection content from this POV is effectively unchanged. This also
	// covers frozen world (pause/focus loss, clock stopped, not cutscene).
	bool stationary = false;
	if(envUpdateHasPos){
		float dx = camPos.x - envUpdateLastPos.x;
		float dy = camPos.y - envUpdateLastPos.y;
		float dz = camPos.z - envUpdateLastPos.z;
		bool posStill = (dx*dx + dy*dy + dz*dz) < ENVMAP_CAM_STILL_DIST_SQ;
		bool rotStill = true;
		if(envUpdateHasLtm && camLtm){
			float atDot = camLtm->at.x*envUpdateLastAt.x + camLtm->at.y*envUpdateLastAt.y + camLtm->at.z*envUpdateLastAt.z;
			float upDot = camLtm->up.x*envUpdateLastUp.x + camLtm->up.y*envUpdateLastUp.y + camLtm->up.z*envUpdateLastUp.z;
			rotStill = (atDot >= ENVMAP_CAM_STILL_COS) && (upDot >= ENVMAP_CAM_STILL_COS);
		}
		stationary = posStill && rotStill;
	}
	bool frozen = CTimer__ms_fTimeStep <= 0.0f && !CCutsceneMgr__ms_running;
	// Frozen world (pause/focus loss, clock stopped, not cutscene): reuse proven
	// stationary capture. Do NOT reuse merely-stationary live frames - lighting /
	// time-of-day / moving objects change while camera stands still, and specular
	// responds per-frame so reflections must too (reflection-sync).
	bool reuseProven = (frozen && stationary && envFB == envUpdateLastFB);

	// No reflective consumer seen recently (see the PERF6 block at the top):
	// skip instead of spending a render nothing will sample.
	bool consumerAbsent = gateConsumer && !envConsumerSeen &&
		envConsumerSkips < ENVMAP_NO_CONSUMER_MAX_SKIPS;

	// Wall-clock interval (~100ms / 10Hz). Stable across variable FPS and
	// independent of RWSRCGLOBAL(renderFrame) tick rate.
	DWORD nowMs = GetTickCount();
	bool intervalDue = !envUpdateHasWallMs ||
		(DWORD)(nowMs - envUpdateLastWallMs) >= ENVMAP_UPDATE_INTERVAL_MS;

	bool doRender;
	if(forceRender)
		doRender = true;
	else if(consumerAbsent)
		doRender = false;
	else if(reuseProven)
		doRender = false;
	else
		doRender = intervalDue;

	if(doRender){
		envUpdateLastWallMs = nowMs;
		envUpdateHasWallMs = true;
		envUpdateLastRenderFrame = (unsigned)RWSRCGLOBAL(renderFrame);
		envUpdateHasRenderFrame = true;
		env2dCaptureCount++;
	}else{
		env2dSkipCount++;
	}

	// Bounded receipt: max 1 line per few seconds (throttled).
	if(dbglog_throttle("Env2D_cadence")){
		unsigned dtMs = envUpdateHasWallMs ? (unsigned)(nowMs - envUpdateLastWallMs) : 0;
		dbglog("[Env2D] captures=%u skips=%u render=%d force=%d stationary=%d consumerAbsent=%d intervalDue=%d frozen=%d dtMs=%u",
			env2dCaptureCount, env2dSkipCount, (int)doRender, (int)forceRender, (int)stationary,
			(int)consumerAbsent, (int)intervalDue, (int)frozen, dtMs);
	}
	return doRender;
}

// Record the parameters of a rendered capture into the keys above.
void
EnvCadenceCommit(const CVector &camPos, RwMatrix *camLtm, int envSize, int pipe)
{
	envUpdateLastFB = envFB;
	envUpdateLastSize = envSize;
	envUpdateLastPipe = pipe;
	envUpdateLastPos = camPos;
	if(camLtm){
		envUpdateLastAt = camLtm->at;
		envUpdateLastUp = camLtm->up;
		envUpdateHasLtm = true;
	}else{
		envUpdateHasLtm = false;
	}
	envUpdateHasPos = true;
}

void (*CRenderer__ConstructRenderList)(void);

int &CMirrors__TypeOfMirror = *(int*)0xC7C724;
bool &bFudgeNow = *(bool*)0xC7C72A;

float &ms_lowLodDistScale = *(float*)0x8CD804;
float &ms_lodDistScale = *(float*)0x8CD800;

RwRGBAReal spheremapfog;

// ============================================================
// Deterministic restore guard for the temporary camera-raster swap in
// RenderSphereReflections. The reflection pass points the main camera's
// frameBuffer/Z at the reflection rasters for the duration of the list
// build + reflection scene render; that window is a transient-camRas
// source — a downstream geometry-phase reader that samples
// RwCameraGetRaster sees the reflection target (the 256² envFB), not the
// screen — and NO exit may leave the main camera swapped.
//
// SEH reality (why a destructor-only guard is NOT airtight): this TU builds
// without /EHa, so a SEH fault (the 0x7FAD4D-class faults from game
// renderers) does not unwind C++ destructors — ~SphereReflectionGuard never
// ran on fault paths. That is also why the post-disarm leak log printed 0
// hits: it lived INSIDE the destructor, so it was unreachable on exactly the
// paths that leak. Fix, mirroring CarPipe::RenderEnvTex's SEH fence:
//   1. every post-swap step runs in a POD-only helper (C2712: __try may not
//      coexist with destructible locals) under __try/__except;
//   2. the helper's tail performs the restore UNCONDITIONALLY (finally-
//      style) — no __leave, caught fault, or normal path skips it;
//   3. Disarm()/~SphereReflectionGuard remain the idempotent backstop for
//      the pre-span early-return paths and any C++ unwind;
//   4. the [EnvSwap] post-disarm leak check is UNTHROTTLED and compares
//      Scene.camera->frameBuffer against the ORIGINAL raster, logging both
//      pointers + dims + the disarm call site.
// ============================================================
struct SphereReflectionGuard {
	RwCamera *cam;
	RwRaster *fb;        // main camera colour raster (pre-swap)
	RwRaster *zb;        // main camera Z raster (pre-swap)
	float farPlane;
	float fog;
	bool armed;          // true once the swap has actually been applied
	bool disarmed;       // true once Disarm() has restored (idempotence)
	bool lodsSaved;
	float savedLowLod;
	float savedLod;
	// Caller's values for the globals the span overwrites. Disarm used to
	// reset them to literals (false/0): correct only when the caller had
	// them clear. A nested env pass (or an outer caller that set them)
	// must get its OWN values back, so they are saved here at span entry
	// and restored in Disarm.
	bool savedSpheremap;
	bool savedFudge;
	float savedSphereRadius;
	CVector savedReflPos;
	// Fog enable on all three layers: the span's scene renderers force it
	// on (RenderRoadsAndBuildings/RenderFadingInBuildings) or off
	// (RenderReflectionScene, CarPipe::RenderReflectionScene).
	// Captured only when the capture actually renders (fogSaved): on a
	// cadence-skipped frame nothing touches fog, so Disarm must not write it
	// back (PA3 #15). EnvFogState/EnvFogRestore are the file's single
	// three-layer fog helper (shared with RenderReflectionScene).
	bool fogSaved;
	EnvFogState fogState;

	explicit SphereReflectionGuard(RwCamera *c)
		: cam(c), fb(NULL), zb(NULL), farPlane(0.0f), fog(0.0f),
		  armed(false), disarmed(false), lodsSaved(false),
		  savedLowLod(0.0f), savedLod(0.0f),
		  savedSpheremap(false), savedFudge(false), savedSphereRadius(0.0f),
		  savedReflPos(), fogSaved(false), fogState() {}

	// Single disarm point — idempotent. `site` names the disarm call site
	// (span tail vs. destructor) so a leak report says WHO restored.
	void Disarm(const char *site)
	{
		if(disarmed) return;
		disarmed = true;

		if(cam && armed){
			if(fb) RwCameraSetRaster(cam, fb);
			if(zb) RwCameraSetZRaster(cam, zb);
			RwCameraSetFarClipPlane(cam, farPlane);
			RwCameraSetFogDistance(cam, fog);

			// Post-disarm verification — UNTHROTTLED + diagnostic. The old
			// dbglog_throttle("envswap") gate made a 0-hit result ambiguous
			// with "log throttled"; a persistent leak MUST be loud.
			// Authoritative condition: Scene.camera->frameBuffer after
			// disarm must be the ORIGINAL raster again (pointer identity —
			// nothing runs between the restore above and this read). The
			// screen-dims check is kept as a second trigger: it also fires
			// when the captured "original" was itself already a non-screen
			// raster (a leak from an EARLIER pass). On any mismatch log
			// both pointers + both dimensions + the disarm call site.
			RwCamera *nowCam = Scene.camera ? Scene.camera : cam;
			RwRaster *postRas = nowCam ? RwCameraGetRaster(nowCam) : NULL;
			bool screenMismatch = postRas && RsGlobal && postRas->width > 0 &&
				(postRas->width != RsGlobal->MaximumWidth ||
				 postRas->height != RsGlobal->MaximumHeight);
			if(postRas != fb || screenMismatch)
				dbglog("[EnvSwap] LEAK disarm@%s: cam=%p Scene.camera=%p frameBuffer=%p %dx%d != original %p %dx%d (screen %dx%d) — raster swap leaked past SphereReflectionGuard",
				       site, (void*)cam, (void*)Scene.camera,
				       (void*)postRas, postRas ? postRas->width : 0, postRas ? postRas->height : 0,
				       (void*)fb, fb ? fb->width : 0, fb ? fb->height : 0,
				       RsGlobal ? (int)RsGlobal->MaximumWidth : 0,
				       RsGlobal ? (int)RsGlobal->MaximumHeight : 0);
		}
		if(lodsSaved){
			ms_lowLodDistScale = savedLowLod;
			ms_lodDistScale = savedLod;
		}
		// Restore the caller's values (not literals): captured at span entry
		// in RenderSphereReflections.
		gRenderingSpheremap = savedSpheremap;
		bFudgeNow = savedFudge;
		sphereRadius = savedSphereRadius;
		reflectionCamPos = savedReflPos;
		// Fog enable: only when the span captured it (a cadence-skipped
		// frame never touched fog). Three-layer restore via the shared helper.
		if(fogSaved)
			EnvFogRestore(&fogState);
	}

	~SphereReflectionGuard()
	{
		// Backstop for the pre-span early-return paths and any C++ unwind;
		// no-op when the span tail already disarmed.
		Disarm("~SphereReflectionGuard");
	}
};

// Checked device-side RT0 restore for the sphere span tail. `surf` is the
// AddRef'd surface captured by GetRenderTarget(0) at span entry; this sets it
// back and releases the capture on EVERY path (success, HRESULT failure, SEH
// fault). POD-only body (C2712-safe: called from a __finally, which cannot
// contain __try lexically). SetRenderTarget is fenced like every other
// renderer call in the span; the HRESULT is checked and a failure is logged.
static void
EnvSwapRestoreRT0(IDirect3DSurface9 *surf)
{
	if(!surf)
		return;
	HRESULT hr = E_FAIL;
	__try {
		if(d3d9device)
			hr = d3d9device->SetRenderTarget(0, surf);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(dbglog_throttle("envswap_rtrestore_fault"))
			dbglog("[EnvSwap] RT0 restore FAULT code=0x%08X surf=%p", GetExceptionCode(), (void*)surf);
	}
	if(FAILED(hr) && dbglog_throttle("envswap_rtrestore_fail"))
		dbglog("[EnvSwap] RT0 restore failed hr=0x%08X surf=%p", hr, (void*)surf);
	surf->Release();
}

// Checked depth-stencil restore for the sphere span tail. `surf` is the
// AddRef'd surface captured by GetDepthStencilSurface at span entry;
// RwCameraBeginUpdate(cam) at the swap bound the env Z raster (envMapSize²)
// as the depth-stencil, and neither EndUpdate nor the RT0 restore puts the
// frame's surface back. A 512² DS against a 1920x1080 RT0 makes every later
// draw fail (blank world). Sets it back and releases the capture on EVERY
// path (success, HRESULT failure, SEH fault). POD-only body (C2712-safe:
// called from a __finally, which cannot contain __try lexically).
static void
EnvSwapRestoreDS(IDirect3DSurface9 *surf)
{
	if(!surf)
		return;
	HRESULT hr = E_FAIL;
	__try {
		if(d3d9device)
			hr = d3d9device->SetDepthStencilSurface(surf);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(dbglog_throttle("envswap_dsrestore_fault"))
			dbglog("[EnvSwap] DS restore FAULT code=0x%08X surf=%p", GetExceptionCode(), (void*)surf);
	}
	if(FAILED(hr) && dbglog_throttle("envswap_dsrestore_fail"))
		dbglog("[EnvSwap] DS restore failed hr=0x%08X surf=%p", hr, (void*)surf);
	surf->Release();
}

// Checked viewport restore for the sphere span tail. RwCameraBeginUpdate(cam)
// at the swap sets the D3D9 viewport from the swapped (env) raster; neither
// EndUpdate nor the RT0 restore puts the frame's viewport back, so it would
// stay envMapSize² until the next camera begin. POD-only body, SEH-fenced like
// the RT0 restore above (called from a __finally, which cannot contain __try).
static void
EnvSwapRestoreViewport(const D3DVIEWPORT9 *vp)
{
	if(!vp || !d3d9device)
		return;
	HRESULT hr = E_FAIL;
	__try {
		hr = d3d9device->SetViewport(vp);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(dbglog_throttle("envswap_vprestore_fault"))
			dbglog("[EnvSwap] viewport restore FAULT code=0x%08X", GetExceptionCode());
	}
	if(FAILED(hr) && dbglog_throttle("envswap_vprestore_fail"))
		dbglog("[EnvSwap] viewport restore failed hr=0x%08X vp=%ux%u@%u,%u",
			hr, vp->Width, vp->Height, vp->X, vp->Y);
}

static void
RenderSphereReflectionsSwappedSpan(SphereReflectionGuard *g, RwCamera *cam)
{
	RwRGBA color;
	bool began = false;
	// Whether the main camera was ALREADY in update when the span starts.
	// The span issues its own RwCameraBeginUpdate on cam below; if an outer
	// update was open, the EndUpdate in the tail closes it, so the tail
	// re-issues a CHECKED begin afterwards to restore the pre-span invariant.
	// In the normal path this is false (the sphere.entry probe logs
	// curCam=00000000) and nothing is re-begun.
	bool camWasUpdating = ((RwCamera*)RWSRCGLOBAL(curCamera) == cam);
	// RF5: alpha-write mask guard for the capture (see EnvCaptureAlphaWrite).
	// Pre-seeded so a restore is safe even if the disable call itself faults.
	EnvCaptureAlphaWrite cw = { D3DCOLORWRITEENABLE_ALL, false };
	bool cwApplied = false;
	// Sky-polys state block: CClouds::RenderSkyPolys rewrites ZWRITE/CULL/
	// fog/blend without restoring them (see SkyDrawState). Snapshot the
	// caller's block before the capture and hand it back in the __finally on
	// every path. POD-only (C2712).
	SkyDrawState skyState;
	// Device RT0 on span entry (AddRef'd; released by EnvSwapRestoreRT0 in the
	// tail). The capture below changes RT0 only through
	// RwCameraClear/RwCameraBeginUpdate/EndUpdate on cam (no direct
	// SetRenderTarget anywhere in the span), and the EndUpdate's
	// raster-context pop does not reliably rebind the main camera target:
	// sphere.exit logs RT0=1024x1024 while camRas is already 1920x1080 and
	// curCam is NULL. The tail therefore puts back the exact surface the
	// frame had here, checked. POD-only, hoisted above __try (C2360/C2712).
	IDirect3DSurface9 *prevRT0 = NULL;
	// Device depth-stencil on span entry (AddRef'd; released by
	// EnvSwapRestoreDS in the tail). RwCameraBeginUpdate(cam) binds the swapped
	// camera's Z raster (envZB, envMapSize²) as the depth-stencil surface, and
	// neither the EndUpdate nor the RT0 restore puts the frame's surface back:
	// a 512² DS against the 1920x1080 RT0 makes every later draw fail (blank
	// world). Captured BEFORE the swap, restored with RT0 and the viewport.
	IDirect3DSurface9 *prevDS = NULL;
	// Device viewport on span entry. RwCameraBeginUpdate(cam) below rewrites it
	// from the swapped raster and the EndUpdate does not put it back; restore it
	// in the tail right after RT0/DS (targets first so the viewport is valid
	// for them).
	D3DVIEWPORT9 prevVP = { 0, 0, 0, 0, 0.0f, 1.0f };
	bool vpSaved = false;
	SkyDrawStateSave(&skyState);

	__try {
		__try {
			// Device target capture lives INSIDE the fence: if
			// GetDepthStencilSurface/-Viewport faults after GetRenderTarget
			// AddRef'd prevRT0, the inner __except still runs the tail, whose
			// EnvSwapRestoreRT0/RestoreDS release both captures on every path.
			// (Previously a fault in this pre-try block leaked prevRT0.)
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
				if(SUCCEEDED(d3d9device->GetViewport(&prevVP)))
					vpSaved = true;
			}
			sphereRadius = 60.0f * (config ? config->envMapFarClipMult : 1.0f);

			// LOD restriction is UNCONDITIONAL in the capture (PFX2). A
			// reflection rendered at sphereRadius (60 m·mult) into a
			// 256-512² raster never needs full-detail meshes, yet
			// envMapUseLODs defaults to 0, so the old flag-gated block left
			// the capture rendering full-detail geometry on every render.
			// The scales are shrunk around CRenderer__ConstructRenderList
			// below exactly as the flag path did, and Disarm() restores the
			// caller's values on every exit (lodsSaved is set only after both
			// values are saved). envMapUseLODs is now inert for this capture;
			// the INI key stays for compatibility.
			// Values first, flag last: a fault between the flag and the
			// reads would make Disarm restore zeros over the real scale.
			g->savedLowLod = ms_lowLodDistScale;
			g->savedLod = ms_lodDistScale;
			g->lodsSaved = true;
			ms_lowLodDistScale = 0.1f;
			ms_lodDistScale = 0.12f;

			// MakeEnvmapRasters can fail and leave the reflection camera's
			// rasters NULL — pointing the main camera at NULL would fault the
			// next draw. Nothing is swapped yet (armed still false); __leave
			// runs the __finally, whose Disarm() still clears
			// sphereRadius/LODs/gRenderingSpheremap/bFudgeNow (set above).
			if(!reflectionCam || !RwCameraGetRaster(reflectionCam) || !RwCameraGetZRaster(reflectionCam)){
				if(dbglog_throttle("envsphere_span_norast"))
					dbglog("[EnvMap] sphere span: capture skipped, reflection rasters unavailable cam=%p reflCam=%p",
						(void*)cam, (void*)reflectionCam);
				__leave;
			}

			// Arm before the first swap so a fault in either setter still
			// lets the __finally restore both rasters.
			g->armed = true;
			RwCameraSetRaster(cam, RwCameraGetRaster(reflectionCam));
			RwCameraSetZRaster(cam, RwCameraGetZRaster(reflectionCam));
			EnvCaptureRangeSet(cam, sphereRadius, sphereRadius*0.75f);

			// Capture clear: skyTop seed (+ the legacy CAR_ENV white blend)
			// then the shared documented floor, so a near-zero skyTop at
			// night/dusk can never clear the env map to pure black.
			EnvCaptureClearColor(&color, config->vehiclePipe == CAR_ENV);
			RwRGBARealFromRwRGBA(&spheremapfog, &color);

			// FIX (stale reflectionCamPos): while sphereRadius != 0 the entity
			// cull runs inside ConstructRenderList() below via the GetIsOnScreen
			// hook (CEntity::GetIsOnScreen) and measures against reflectionCamPos. That
			// global was only assigned inside the GLOBAL RenderReflectionScene()
			// (RenderReflectionScene, leeds RenderReflectionMap_leeds path) until commit 18f5303
			// swapped THIS render to CarPipe::RenderReflectionScene() — which
			// never touches it. Under CAR_MOBILE/CAR_ENV/CAR_MODERN it stayed
			// zero-init, so every entity beyond sphereRadius from the map origin
			// was culled out of the list and reflectionTex came back flat clear
			// color: the per-frame env-sphere re-render existed but its CONTENT
			// was missing ("IV shows reflections, Modern doesn't" — IV never
			// passes the RenderSphereReflections gate; it gets its env from the MatFX FX pass in
			// vehiclePipe.cpp instead). Seed it from the camera BEFORE the list
			// is built — same source (RenderReflectionScene) uses.
			reflectionCamPos = TheCamera.GetPosition();

			bFudgeNow = true;	/* Don't know if this actually fudges, but it might help a bit */
			gRenderingSpheremap = true;
			CRenderer__ConstructRenderList();
			// The list above was culled to sphereRadius; restore the real far
			// plane and fog BEFORE BeginUpdate (the projection is built there)
			// so the sky dome drawn below is not clipped by the 60 m capture.
			// Same sequence as the reference span.
			if(g->farPlane > 0.0f) RwCameraSetFarClipPlane(cam, g->farPlane);
			if(g->fog > 0.0f) RwCameraSetFogDistance(cam, g->fog);
			RwCameraBeginUpdate(cam);
			began = true;
			// Clear AFTER BeginUpdate: the begin binds envFB/envZB as the D3D9
			// render/depth-stencil targets, so the clear hits the capture
			// rasters. A pre-begin clear hits whatever surface was left bound
			// (the back buffer) and leaves the env target holding the previous
			// capture's colour and depth.
			RwCameraClear(cam, &color, rwCAMERACLEARIMAGE | rwCAMERACLEARZ);
			// RF5: pin env alpha to the clear's 255 for the whole capture.
			// No-op on X8R8G8B8 (no alpha channel); on A8R8G8B8 the scene
			// blend equation would otherwise write alpha < 255 and the
			// SRCALPHA-blended env consumers (main_ps2EnvSpecFx,
			// main_specCarFx) would fade/black out.
			// Armed before the state change so the __finally restores even if
			// the disable call itself faults (cw is pre-seeded above).
			cwApplied = true;
			EnvCaptureAlphaWriteDisable(&cw);
			// Sky dome into the capture: fills the horizon/clouds behind the
			// world (the sky draw leaves ZTEST/ZWRITE off), so the reflection
			// scene below still wins wherever geometry is closer. This is the
			// piece the sphere capture was missing - previously reflectionTex
			// held only near geometry over the flat clear colour.
			// Checked: a fault in the sky draw no longer aborts the capture
			// (it used to leave envFB holding only the clear).
			EnvSkyPolysChecked();
			// Back to the sphere range for the reflection scene. The projection
			// is already built (BeginUpdate above), so this does NOT re-clip
			// the world: it keeps the camera's far/fog FIELDS consistent with
			// the 60 m render list for the rest of the span (frustum tests;
			// the scene renderers disable fog anyway).
			EnvCaptureRangeSet(cam, sphereRadius, sphereRadius*0.75f);
			// FIX 1+2: Use CarPipe::RenderReflectionScene() so the env map includes vehicles
			// (RenderEverythingBarRoads) + fading entities, not just roads+buildings.
			// The global RenderReflectionScene() only renders roads+buildings.
			// This fix also ensures the reflection scene is rendered BEFORE the main scene
			// via the CRenderer__ConstructRenderList hook, avoiding the state corruption
			// that occurred when CarPipe::RenderEnvTex re-rendered the env map mid-frame
			// from RenderScene_after.
			// Legacy CAR_MOBILE/CAR_ENV parity: original SkyGFX rendered
			// roads+buildings only (global RenderReflectionScene). CAR_MODERN
			// keeps the newer CarPipe scene that includes vehicles.
			if(config->vehiclePipe == CAR_MODERN)
				CarPipe::RenderReflectionScene();
			else
				RenderReflectionScene();
			// One-shot content probe: proves envFB is not the clear-only (or
			// fully black) image this bug class produces.
			EnvProbeCaptureLuma("sphere.luma");
		} __except(EXCEPTION_EXECUTE_HANDLER){
			// Throttled (per-frame path, AGENTS.md logging doctrine) — the
			// unthrottled mandate applies to the post-disarm LEAK log only.
			if(dbglog_throttle("envswap_span_fault"))
				dbglog("[EnvSwap] RenderSphereReflections FAULT code=0x%08X — swap restore forced",
					GetExceptionCode());
		}
	} __finally {
		// Unconditional finally-style restore (mirror CarPipe::RenderEnvTex's fence tail):
		// no __leave, swallowed fault, or normal path can skip it.
		// Pair the RwCameraBeginUpdate above first — if a fault struck
		// between Begin and End the update is still open on cam; close it
		// iff it is ours (began: exact parity with the old unconditional
		// EndUpdate on the normal path; the curCamera test rescues a
		// half-completed Begin that faulted before setting began).
		if(began || (RwCamera*)RWSRCGLOBAL(curCamera) == cam)
			EnvCheckedEndUpdate(cam);
		// RF5: hand back the pre-capture color-write mask (alpha writes on).
		if(cwApplied) EnvCaptureAlphaWriteRestoreChecked(&cw);
		// Globals (gRenderingSpheremap/bFudgeNow/sphereRadius/reflection
		// position), fog enable and the camera fields are restored to the
		// caller's saved values by Disarm() below - single restore point.
		g->Disarm("RenderSphereReflections.span-tail");
		// Checked re-begin (only when the camera was updating on entry): the
		// EndUpdate above closed that outer update. Runs AFTER Disarm so the
		// projection is built from the restored far plane, and is SEH-fenced
		// like every other renderer call in this span. Never reached in the
		// normal path (camWasUpdating false), so it cannot change behavior
		// there.
		if(camWasUpdating && (RwCamera*)RWSRCGLOBAL(curCamera) != cam)
			EnvSwapCheckedReBegin(cam);
		// Device RT0 restore, last so nothing after it re-binds: the capture
		// above left 1024x1024 (the env raster) on the device while the camera
		// raster field is already back to the screen. Checked + SEH-fenced,
		// releases the entry capture; no camera update is left open by it.
		EnvSwapRestoreRT0(prevRT0);
		// Depth-stencil restore right after RT0: the capture left envZB
		// (envMapSize²) bound as the DS against the frame's RT0, which makes
		// every later draw fail. Checked + SEH-fenced, releases the capture.
		EnvSwapRestoreDS(prevDS);
		// Viewport last: RT0/DS are back on the frame's surfaces, so the saved
		// viewport is the one that belongs to them.
		if(vpSaved)
			EnvSwapRestoreViewport(&prevVP);
		// Sky-polys render-state block last: the sky draw rewrote ZWRITE/
		// CULL/fog/blend without restoring them, and every camera/device
		// restore above is already done, so nothing re-applies the sky's
		// state after this. Runs on every path (pre-span block when the
		// sky draw never happened).
		SkyDrawStateRestoreChecked(&skyState);
		// RF1: refill the env probe's mip chain from the finished capture.
		// Deliberately the LAST step of the tail: the RT0/DS restores above
		// have already unbound envFB level 0, so StretchRect reads it as a
		// plain surface. Checked helper (own SEH fence): a fault is logged
		// and can no longer strand anything. Level 0 is never written.
		EnvGenerateMips();
	}
}

// Feed the reflective-consumer cadence from the main render list. The only
// binders of reflectionTex are the vehicle-pipe material callbacks, so a
// list without any vehicle cannot sample the sphere env map. Two consecutive
// vehicle-free scans are required before the consumer is declared absent:
// the mirror pass rebuilds the same list mid-frame with a different view and
// must not be able to flip the flag on its own.
void
EnvScanRenderListForConsumer(void)
{
	CEntity **list = CRenderer::ms_aVisibleEntityPtrs;
	int n = CRenderer::ms_nNoOfVisibleEntities;
	if(!list){
		if(dbglog_throttle("envscan_nolist"))
			dbglog("[EnvMap] consumer scan: visible entity list NULL (n=%d) - staying conservative", n);
		envConsumerSeen = true;	// cannot prove absence: stay conservative
		envConsumerMissScans = 0;
		return;
	}
	if(n < 0)
		n = 0;
	bool hasVehicle = false;
	for(int i = 0; i < n; i++){
		CEntity *e = list[i];
		if(e && e->nType == ENTITY_TYPE_VEHICLE){ hasVehicle = true; break; }
	}
	if(hasVehicle){
		envConsumerSeen = true;
		envConsumerMissScans = 0;
	}else if(envConsumerSeen && ++envConsumerMissScans >= 2){
		envConsumerSeen = false;
		envConsumerMissScans = 0;
	}
}

void
RenderSphereReflections(void)
{
	// The capture is only worth anything if a callback that binds
	// reflectionTex will run: mobile binds it when the building pipe is up;
	// Env/Modern bind it only from their neo-car callbacks (with
	// iCanHasNeoCar == 0 the dispatcher falls back to the PS2 callback, which
	// uses the game's own MatFX env texture, never ours).
	bool envSampled = iCanHasbuildingPipe && config &&
		(config->vehiclePipe == CAR_MOBILE ||
		 ((config->vehiclePipe == CAR_ENV || config->vehiclePipe == CAR_MODERN) && iCanHasNeoCar != 0));
	if(envSampled){
		// Device reset (ReleaseEnvMapResources) and first use both leave
		// envFB NULL. Sample it BEFORE MakeEnvmapRasters recreates it: the
		// allocator may hand back the same address, so pointer identity
		// alone is not a reliable reset signal.
		bool envWasNull = (envFB == NULL);
		MakeEnvmapRasters();
		// Every bail below still builds the render list: this function
		// REPLACED the original CRenderer::ConstructRenderList call site
		// (envmaphooks: 0x53E9F9), so a bare return would leave the frame
		// with no list at all.
		if(!reflectionCam){
			if(dbglog_throttle("envsphere_noreflcam"))
				dbglog("[EnvMap] RenderSphereReflections: reflectionCam NULL - capture skipped");
			CRenderer__ConstructRenderList(); return;
		}
		// MakeEnvmapRasters can fail (OOM/lost device) and keep NULL or stale
		// rasters. Do not enter the guard/cadence/span with no capture target:
		// the span would __leave after committing cadence keys and saving fog.
		if(!envFB || !envZB ||
		   !RwCameraGetRaster(reflectionCam) || !RwCameraGetZRaster(reflectionCam)){
			if(dbglog_throttle("envsphere_norast"))
				dbglog("[EnvMap] RenderSphereReflections: env rasters unavailable (envFB=%p envZB=%p camFB=%p camZB=%p) - capture skipped",
					(void*)envFB, (void*)envZB,
					(void*)RwCameraGetRaster(reflectionCam), (void*)RwCameraGetZRaster(reflectionCam));
			CRenderer__ConstructRenderList(); return;
		}

		RwCamera *cam = Scene.camera; // NULL curCamera faults (same class as 0x7FAD4D)
		if(!cam){
			if(dbglog_throttle("envsphere_nomaincam"))
				dbglog("[EnvMap] RenderSphereReflections: Scene.camera NULL - capture skipped");
			CRenderer__ConstructRenderList(); return;
		}

		// Deterministic restore: capture the main camera's rasters/planes
		// BEFORE the swap. The guard restores them at scope exit on every
		// path, so a downstream geometry-phase reader never observes the
		// reflection raster and an early bail cannot strand the swap.
		SphereReflectionGuard guard(cam);
		guard.fb = RwCameraGetRaster(cam);
		guard.zb = RwCameraGetZRaster(cam);
		// FIX 2 audit: this bail is safe — armed is still false, so the
		// destructor performs NO raster/clip restore (none was applied yet),
		// but it still restores lods/gRenderingSpheremap/bFudgeNow/
		// sphereRadius/fog to the captured values.
		if(!guard.fb || !guard.zb){
			if(dbglog_throttle("envsphere_nomainras"))
				dbglog("[EnvMap] RenderSphereReflections: main camera raster missing fb=%p zb=%p - capture skipped",
					(void*)guard.fb, (void*)guard.zb);
			CRenderer__ConstructRenderList(); return;
		}
		guard.farPlane = RwCameraGetFarClipPlane(cam);
		guard.fog = RwCameraGetFogDistance(cam);
		// Capture the globals the span overwrites, BEFORE any mutation, so
		// Disarm restores the caller's values instead of literals (a nested
		// env pass gets its own state back).
		guard.savedSpheremap = gRenderingSpheremap;
		guard.savedFudge = bFudgeNow;
		guard.savedSphereRadius = sphereRadius;
		guard.savedReflPos = reflectionCamPos;

		// ---- Update cadence (PE1, extended in PERF6) ----
		// Render at most every ENVMAP_UPDATE_INTERVAL-th invocation; reuse
		// the previous envFB content otherwise. Invalidate immediately on
		// anything that makes the cached content wrong: first render,
		// device reset / raster recreation, envMapSize or pipe change, and
		// a large camera jump (teleport / cutscene cut). The jump check is
		// against the last RENDERED position, so normal driving (a few
		// metres between renders) never forces an extra render.
		// Shared with the leeds path (EnvCadenceDecide above): frozen-world
		// skip, teleport invalidation and the consumer gate live there.
		CVector camPos = TheCamera.GetPosition();
		// Same matrix source as the capture (the span transforms the
		// reflection camera from camFrame->ltm), not a lazily-updated LTM.
		RwFrame *camFrame = RwCameraGetFrame(cam);
		RwMatrix *camLtm = camFrame ? &camFrame->ltm : NULL;
		bool forceRender = envWasNull || !envUpdateHasPos ||
			envFB != envUpdateLastFB ||
			config->envMapSize != envUpdateLastSize ||
			config->vehiclePipe != envUpdateLastPipe;
		bool doRender = EnvCadenceDecide(camPos, camLtm, forceRender, true);

		if(doRender){
			envConsumerSkips = 0;
			// The cached content now corresponds to these parameters; any
			// change of them forces an immediate render next time.
			EnvCadenceCommit(camPos, camLtm, config->envMapSize, config->vehiclePipe);

			// Fog enable on all three layers: captured only here, when the
			// capture actually runs (PA3 #15). On a cadence-skipped frame
			// nothing touches fog, so capturing there would spend 3 reads and
			// 3 writes per skipped frame for nothing. fogSaved gates the
			// restore in Disarm; EnvFogSave is the file's shared helper.
			EnvFogSave(&guard.fogState);
			guard.fogSaved = true;

			// Lane G2: entry/exit RT0+Z snapshot (2 s throttle). entry is the
			// clean main-camera state; exit runs AFTER the span tail restored
			// the raster, so a device-side RT0 leak (which the guard's
			// camera-field LEAK check cannot see) shows as RT0 != screen here.
			SkyRTProbe("sphere.entry");

			// Everything from the LOD fudge + raster swap through the reflection
			// render runs in the POD-only SEH fence above; its tail restores
			// unconditionally (finally-style), and the guard destructor is the
			// idempotent backstop for this scope.
			RenderSphereReflectionsSwappedSpan(&guard, cam);

			SkyRTProbe("sphere.exit");

			// BP cube capture (6 faces) — runs on the same cadence as 2D env.
			// Uses reflectionCam+envFB directly; self-contained SEH/restore.
			EnvCubeCapture(camPos);

			// Diagnostic: confirm env map rendered and log envFB state
			{
				static int envLogCount = 0;
				if(envLogCount++ % 300 == 0){
					dbglog("[EnvMap] RenderSphereReflections done: envFB=%p %dx%d refTex=%p raster=%p",
						envFB, envFB ? envFB->width : 0, envFB ? envFB->height : 0,
						reflectionTex, reflectionTex ? RwTextureGetRaster(reflectionTex) : NULL);
				}
			}
		}else{
			envConsumerSkips++;
		}
		// Skipped frames: reflectionTex still points at envFB (MakeEnvmapRasters
		// attaches it), so the vehicle/building passes reuse the previous
		// render's content. The main render list below is built against the
		// restored main camera either way.

		// Raster/far/fog/LOD globals are restored by Disarm() (span tail on
		// every armed path, ~SphereReflectionGuard otherwise) — before the
		// downstream CRenderer__ConstructRenderList below, so that list is
		// built against the restored main camera.
	}
	CRenderer__ConstructRenderList();
	// Feed the NEXT invocation's reflective-consumer cadence from the list
	// just built (this invocation's capture decision was made before it).
	EnvScanRenderListForConsumer();
}

void
ShutdownEnvMap(void)
{
	// ============================================================
	// DLL_PROCESS_DETACH teardown — POISON-GUARD ONLY, zero RW/D3D calls.
	//
	// Root cause of the persistent "DLL_DETACH: ShutdownEnvMap crashed"
	// (write-after-free on refTex 0x04BF3F28): this function's ONLY caller
	// is main.cpp DLL_PROCESS_DETACH, and by the time it runs the game has
	// already torn down its RW engine and released the D3D9 device. The
	// RwTexture/RwRaster/RwCamera heap blocks and the D3DPOOL_DEFAULT D3D
	// textures behind the CAMERATEXTURE rasters are already freed:
	//   - the first write here, RwTextureSetRaster(reflectionTex, NULL)
	//     (a texture->raster field store), landed in the already-freed
	//     RwTexture block — that IS the write-after-free on refTex.
	//     reflectionTex has exactly one destroy site in the whole project
	//     (this function), so the free came from the game's own exit
	//     teardown, before DLL_PROCESS_DETACH fired;
	//   - RwRasterDestroy(envFB/envZB) would Release() the D3D texture
	//     behind the raster — that D3D texture does NOT outlive the device
	//     teardown, so it too is a write-after-free (COM Release stores the
	//     refcount in the freed object);
	//   - RwTextureDestroy/RwFrameDestroy/RwCameraDestroy write into freed
	//     RW internals (free lists, dictionary links).
	// Fix-9 only re-ordered the destroys (detaching envFB from the texture
	// so RwTextureDestroy could not free it before our explicit
	// RwRasterDestroy) — correct for a LIVE engine, but every remaining
	// path still wrote into memory the game had already freed.
	//
	// Ownership doctrine: the OS process-exit reclaim is the single release
	// point for these objects at detach; no RW destroy is attempted here,
	// ever. Every cached copy is nulled IMMEDIATELY (poison-guard) so any
	// second touch — a re-entrant shutdown, a stale holder in another TU,
	// a late frame callback — is a NULL-guarded no-op, not a crash. A
	// mid-session (live-engine) teardown, if ever needed, must be a NEW
	// function written for a live engine, not this one.
	// ============================================================
	dbglog("[EnvMap] ShutdownEnvMap: poison-guard nulling reflCam=%p envFB=%p envZB=%p reflTex=%p envCube=%p (no RW/D3D destroy)",
		(void*)reflectionCam, (void*)envFB, (void*)envZB, (void*)reflectionTex, (void*)g_envCube);
	reflectionTex = NULL;
	envFB = NULL;
	envZB = NULL;
	reflectionCam = NULL;
	g_envCube = NULL;
	g_envCubeSize = 0;
	g_envCubeReady = false;
	// Cached copies too (doctrine: every reference is nulled immediately).
	envUpdateLastFB = NULL;
	envUpdateHasPos = false;
	envUpdateHasLtm = false;
	envUpdateHasRenderFrame = false;
	envConsumerSeen = true;
	envConsumerSkips = 0;
}

void
envmaphooks(void)
{
	InjectHook(0x536BCE, &CEntity::GetIsOnScreen);	// CEntity::IsVisible
	InjectHook(0x5540AD, &CEntity::GetIsOnScreen);	// CRenderer::SetupMapEntityVisibility
	InjectHook(0x554174, &CEntity::GetIsOnScreen);	// CRenderer::SetupMapEntityVisibility
	InjectHook(0x5543C2, &CEntity::GetIsOnScreen);	// CRenderer::SetupEntityVisibility
	InjectHook(0x554504, &CEntity::GetIsOnScreen);	// CRenderer::SetupEntityVisibility
	InjectHook(0x55495E, &CEntity::GetIsOnScreen);	// CRenderer::ScanSectorList
	InjectHook(0x409870, &CEntity::GetIsOnScreen_Streaming);	// CStreaming::DeleteLeastUsedEntityRwObject
//	InjectHook(0x71FAE0, &CEntity::IsEntityOccluded, PATCH_JUMP);
//	InjectHook(0x420C40, madness, PATCH_JUMP);
	InterceptCall(&CRenderer__ConstructRenderList, RenderSphereReflections, 0x53E9F9);
}
