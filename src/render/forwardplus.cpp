#include "../skygfx.h"
#include "../rw/gta.h"
#include "../core/diagnostics.h"	// PF_SCOPE/PfFrame (profilerEnable), DiagThrottle (diagLevel)
#include "forwardplus.h"
#include "pipeline_state.h"	// SkygfxQualityTier (SKYGFX_QUALITY mirror)
#include <d3d9.h>
#include <math.h>
#include <string.h>
#include "fp_internal.h"

// D3D resources
IDirect3DTexture9 *g_fpIndexTex = NULL;    // tile light index texture (128×128 RGBA8)
IDirect3DTexture9 *g_fpIndexTexB = NULL;   // double buffer
int g_fpCurrentBuffer = 0;

// Stage-5 (tile index texture) hand-back bookkeeping. ForwardPlus_SetConstants
// binds the tile texture right before the pipe callbacks' draws, so it cannot
// be restored inside that call without unbinding it from the draws that need
// it. It is scoped to the FRAME instead: the first bind after a restore saves
// the previous stage-5 texture (AddRef'd), and the next frame boundary, the
// disabled path or a device reset hands it back (FpSaveStage5/FpRestoreStage5).
IDirect3DBaseTexture9 *g_fpSavedTex5 = NULL; // previous stage-5 texture (AddRef'd)
IDirect3DBaseTexture9 *g_fpBoundTex5 = NULL; // what we bound last (NOT owned)
bool g_fpTex5Saved = false;

// Light collection
ClusterLight g_fpLights[FP_MAX_LIGHTS];
int g_fpNumLights = 0;       // non-static: debug menu shows it next to the GPU count
int g_fpRawCount = 0; // raw game count before range filtering (diagnostics)

// Tile data (per-tile light indices)
unsigned char g_fpTileData[FP_GRID_W * FP_GRID_H * 4]; // RGBA8
// Per-tile "a match was dropped at the slot cap" flags for the debug overlay
// (a full tile without drops is just dense, not truncated).
unsigned char g_fpTilesOver[FP_GRID_W * FP_GRID_H];

// Lights forwarded to the GPU, uploaded in g_fpLights order so the 1-based
// indices stored in the tile texture map 1:1 onto the constant arrays.
// Written by CollectLights: it is a property of the collected set, not of the
// upload, so the collect log and the debug readout never show a stale value.
int g_fpGpuLightCount = 0;

// Per-frame constant cache (lag fix): ForwardPlus_SetConstants runs from the
// PBR pipe callbacks once per ATOMIC (building) or per MESH (vehicle), and
// UploadLightConstants re-sent the whole cluster block (c45 + c48-c111, up to
// 65 constants) every time. The block is frame-constant: g_fpLights only
// changes in CollectLights(), called once per frame from
// ForwardPlus_CullAndUpload, and NOTHING else writes c45/c48-c111 (c48+ is
// outside every other PS register range, c45 is Forward+-only). So upload at
// most once per frame; CullAndUpload drops the cache after collecting, and a
// device reset (ReleaseResources) or disabling the feature drops it too.
unsigned int g_fpConstFrame = 0;
bool g_fpConstValid = false;
unsigned int g_fpConstCalls = 0;
unsigned int g_fpConstUploads = 0;
unsigned int g_fpConstReused = 0;

// Screen larger than the fixed tile atlas (FP_GRID_W x FP_GRID_H tiles). Set by
// ForwardPlus_CullAndUpload, read by ForwardPlus_SetConstants to close the c45
// gate: culling into a clamped grid would light only part of the screen.
bool g_fpGridOversize = false;

// True when the D3D9 device must not be touched any more: its game pointer is
// already cleared, or we are at process-exit detach. In the latter case
// LdrShutdownProcess is running, so the game has destroyed its device before
// DllMain's DLL_PROCESS_DETACH fired; a COM Release then stores the refcount
// into memory the device teardown already freed. RtlDllShutdownInProgress is
// an ntdll export (no SDK header), resolved at runtime; if it is missing the
// probe degrades to the pointer check only. A mid-session DLL unload (device
// alive, process not terminating) returns false, so that path still Releases.
static bool FpDeviceTeardown(void)
{
	if(!d3d9device)
		return true;
	typedef unsigned char (__stdcall *RtlDllShutdownInProgressFn)(void);
	HMODULE ntdll = GetModuleHandleA("ntdll.dll");
	if(ntdll){
		RtlDllShutdownInProgressFn inShutdown =
			(RtlDllShutdownInProgressFn)(void*)GetProcAddress(ntdll, "RtlDllShutdownInProgress");
		if(inShutdown && inShutdown())
			return true;
	}
	return false;
}

// Release D3D resources
void ForwardPlus_ReleaseResources(void)
{
	// Device reset invalidates every cached shader constant.
	g_fpConstValid = false;
	g_fpConstFrame = 0;
	// Drop the atlas<->constant pairing state with the textures (see
	// FpUploadOnRelease).
	FpUploadOnRelease();
	g_fpGridOversize = false;
	// Drop the collected-light bookkeeping with the textures: the recreated
	// atlas is zero-filled, so a stale g_fpGpuLightCount would make the next
	// ForwardPlus_SetConstants publish c45.w > 0 and point the shader at the
	// empty atlas (cluster path with zero lights) on a skipped-cull frame
	// (e.g. resolution change trips the dims-stability guard). Zeroing the
	// count keeps c45.w = 0 until CollectLights refills the set.
	g_fpNumLights = 0;
	g_fpGpuLightCount = 0;
	g_fpCurrentBuffer = 0;

	// Bounded lifecycle receipt: which FP RTs were live at teardown/reset.
	// Capped so a Reset-heavy session cannot spam the log.
	{
		static int s_fpAuditLogs = 0;
		if(s_fpAuditLogs < 4 && dbglog_throttle("fp_audit_rel")){
			s_fpAuditLogs++;
			int active = (g_fpIndexTex ? 1 : 0) + (g_fpIndexTexB ? 1 : 0) + (g_fpSavedTex5 ? 1 : 0);
			dbglog("[FpAudit] active=%d rt=%p", active, (void*)g_fpIndexTex);
		}
	}

	if(FpDeviceTeardown()){
		// DLL_PROCESS_DETACH with the device already gone: every COM Release
		// below would write into freed memory. Poison-guard only -- null the
		// cached pointers and let process exit reclaim the objects. The
		// device-reset path below still Releases.
		if(dbglog_first("fp_detach_skip"))
			dbglog("ForwardPlus: device teardown, skipping resource releases at detach");
		g_fpSavedTex5 = NULL;
		g_fpTex5Saved = false;
		g_fpBoundTex5 = NULL;
		FpDbgForgetVBs();
		g_fpIndexTex = NULL;
		g_fpIndexTexB = NULL;
		return;
	}

	// Drop the stage-5 hand-back bookkeeping: the device is going away, so
	// there is nothing left to restore, and the saved texture must lose our
	// reference before the reset completes.
	if(g_fpSavedTex5){ g_fpSavedTex5->Release(); g_fpSavedTex5 = NULL; }
	g_fpTex5Saved = false;
	g_fpBoundTex5 = NULL;
	FpDbgReleaseVBs();
	if(g_fpIndexTex){ dbglog("ForwardPlus: Release indexTex=%p", g_fpIndexTex); g_fpIndexTex->Release(); g_fpIndexTex = NULL; }
	if(g_fpIndexTexB){ dbglog("ForwardPlus: Release indexTexB=%p", g_fpIndexTexB); g_fpIndexTexB->Release(); g_fpIndexTexB = NULL; }
}

// Trusted screen size: the engine's configured video resolution. Unlike a
// live Scene.camera raster read, this is immune to the geometry-phase
// camera-raster swap (measured 2048x1024 while the real screen is 1920x1080 —
// see main.cpp's scene-entry camRas diagnostic). Returns false when RsGlobal
// is not yet populated OR the values are implausible, so the caller can DEFER
// the tile-grid build to the first frame with valid dims instead of locking
// the dims-stability guard onto a transient/garbage size.
bool FpGetTrustedScreenSize(int *w, int *h)
{
	if(!w || !h) return false;
	if(RsGlobal){
		DWORD gw = RsGlobal->MaximumWidth;
		DWORD gh = RsGlobal->MaximumHeight;
		// Plausibility bounds: RsGlobal is a fixed exe address (0xC17040) that
		// is zero until the game's Rs init runs, and a garbage-but-stable value
		// here would permanently mis-size the tile grid (the dims-stability
		// guard in CullAndUpload would treat it as "stable" and never re-sync,
		// culling lights into tiles for the wrong screen area). Anything
		// outside [64, 8192] cannot be a real SA video mode.
		if(gw >= 64 && gw <= 8192 && gh >= 64 && gh <= 8192){
			*w = (int)gw;
			*h = (int)gh;
			return true;
		}
	}
	return false;
}

// [SkyGfx] forwardPlusFallback from the module's own ini (skygfx.asi ->
// skygfx.ini), read once and cached. Startup-only key: it has no Config field
// (debugmenu_ui.cpp shows it read-only, main.cpp lists it as externally read).
// Default 1 = empty-tile fallback on: a tile with no cluster light contributes
// nothing and the shader's 7-light path carries the lighting.
static bool FpFallbackEnabled(void)
{
	static int s_cached = -1;
	if(s_cached < 0){
		s_cached = 1;
		char iniPath[MAX_PATH];
		if(dllModule){
			DWORD n = GetModuleFileNameA(dllModule, iniPath, MAX_PATH);
			if(n > 5 && n < MAX_PATH){
				memcpy(iniPath + (n - 3), "ini", 3);
				s_cached = GetPrivateProfileIntA("SkyGfx", "forwardPlusFallback", 1, iniPath);
			}
		}
	}
	return s_cached != 0;
}

// Build the view/projection matrices from the SCENE CAMERA instead of the
// device. ForwardPlus_CullAndUpload runs from RenderScene_before, ahead of
// RenderScene's RwCameraBeginUpdate, so device GetTransform still returns the
// previous pass's matrices (last frame, or a reflection/scratch camera) while
// the game has already posed this frame's camera frame. Mirrors what
// BeginUpdate does: refresh the frame LTM, invert it for the view matrix, and
// derive the projection terms from the view window and near plane. Both
// matrices use the row-vector convention the culler already assumes.
static bool FpGetSceneCameraMatrices(D3DMATRIX *viewMat, D3DMATRIX *projMat)
{
	RwCamera *cam = Scene.camera;
	if(!cam) return false;
	RwFrame *camFrame = RwCameraGetFrame(cam);
	if(!camFrame) return false;

	// The game poses the camera frame earlier in the frame; the cached LTM is
	// only refreshed by RwFrameUpdateObjects (which BeginUpdate would do after
	// us). Doing it here is idempotent and makes the read current.
	RwFrameUpdateObjects(camFrame);
	const RwMatrix *ltm = RwFrameGetLTM(camFrame);
	if(!ltm) return false;

	RwMatrix viewRw;
	if(!RwMatrixInvert(&viewRw, ltm)) return false;

	memset(viewMat, 0, sizeof(*viewMat));
	viewMat->m[0][0] = viewRw.right.x; viewMat->m[0][1] = viewRw.right.y; viewMat->m[0][2] = viewRw.right.z;
	viewMat->m[1][0] = viewRw.up.x;    viewMat->m[1][1] = viewRw.up.y;    viewMat->m[1][2] = viewRw.up.z;
	viewMat->m[2][0] = viewRw.at.x;    viewMat->m[2][1] = viewRw.at.y;    viewMat->m[2][2] = viewRw.at.z;
	viewMat->m[3][0] = viewRw.pos.x;   viewMat->m[3][1] = viewRw.pos.y;   viewMat->m[3][2] = viewRw.pos.z;
	viewMat->m[3][3] = 1.0f;
	// A garbage/singular frame can hand back non-finite LTM terms; reject so
	// the culler never transforms lights with a NaN view matrix.
	for(int r = 0; r < 4; r++)
		for(int c = 0; c < 3; c++)
			if(!(viewMat->m[r][c] == viewMat->m[r][c]) ||
			   !(viewMat->m[r][c] < 1e30f) || !(viewMat->m[r][c] > -1e30f))
				return false;

	// The culler consumes m00/m11 (tile frustum slopes) and m22/m32 (near and
	// far planes in the standard D3D depth encoding, recovered by
	// CullLightsToTiles). Perspective: m00 = 2n/(r-l) with r-l = 2*viewWindow.x
	// => n/viewWindow.x. Parallel: m00 = 1/viewWindow.x.
	const RwV2d &vw = cam->viewWindow;
	if(vw.x <= 1e-7f || vw.y <= 1e-7f) return false;
	float nearClip = (cam->nearPlane > 1e-7f) ? cam->nearPlane : 0.5f;
	float farClip  = (cam->farPlane > nearClip * 1.001f) ? cam->farPlane : nearClip * 1000.0f;
	memset(projMat, 0, sizeof(*projMat));
	if(cam->projectionType == rwPARALLEL){
		projMat->m[0][0] = 1.0f / vw.x;
		projMat->m[1][1] = 1.0f / vw.y;
		// D3D ortho: _33 = 1/(f-n), _43 = n/(n-f)
		projMat->m[2][2] = 1.0f / (farClip - nearClip);
		projMat->m[3][2] = nearClip / (nearClip - farClip);
	}else{
		projMat->m[0][0] = nearClip / vw.x;
		projMat->m[1][1] = nearClip / vw.y;
		// D3D perspective: _33 = f/(f-n), _43 = n*f/(n-f)
		projMat->m[2][2] = farClip / (farClip - nearClip);
		projMat->m[3][2] = nearClip * farClip / (nearClip - farClip);
	}
	projMat->m[3][3] = 1.0f;
	return true;
}

// ---- cluster/forward-plus per-light shadow tier (shadow overhaul lane) ----
// Stored by the shadow resolver (shadow_system.cpp via
// Shadows_ConfigureFromIni); no consumer reads it yet - see forwardplus.h for
// the tier design (docs/reports/shadow-system-mcla-rage.md section 4). POD
// only, no device work: the stencil drive (tier 1) and any per-light map
// (tier 2) land later behind this switch.
static int s_fpShadowTier = 0;

int ForwardPlus_ShadowTier(void)
{
	return s_fpShadowTier;
}

void ForwardPlus_SetShadowTier(int tier)
{
	if(tier < 0) tier = 0;
	if(tier > 2) tier = 2;
	if(tier == s_fpShadowTier)
		return;
	s_fpShadowTier = tier;
	// Bounded: one line per change (a reload storm cannot flood the log).
	dbglog("[ForwardPlus] shadow tier -> %d (stub: no per-light shadow consumer yet)",
	       s_fpShadowTier);
}

// Main entry point — call each frame before rendering
void ForwardPlus_CullAndUpload(void)
{
	DBGLOG_ENTER("ForwardPlus_CullAndUpload");
	// Frame boundary for the pass/frame profiler (profilerEnable). Cheap when
	// disabled: one read + the always-on frame clock. Stays ahead of every
	// gate: this is the build's only PfFrame call, so the profiler's frame
	// clock must tick even when Forward+ is off.
	PfFrame();
	// Frame boundary: the previous frame's draws are done, so hand stage 5
	// back to whatever ForwardPlus_SetConstants took it from. No-op when
	// nothing was saved or another pass rebound the stage since.
	FpRestoreStage5(d3d9device);
	// Debug-view mode follows config->forwardPlusDebug (plain int compare
	// once the config is bound; no per-frame ini probe).
	FpUpdateDebugView();
	if(!config || !config->forwardPlusEnable){
		// MUST NOT write c45 here: this function runs from RenderScene_before,
		// outside the pipe callbacks, where RwD3D9SetPixelShaderConstant derefs
		// null RW shader state -> READ crash at 0x7FBD4A (+0x60) — the exact
		// hazard documented at the UploadLightConstants call site below. With
		// the feature disabled EnsureFPResources never ran, so there is no
		// bound RW pixel shader whose constant cache could take the write.
		// The gate-close zeroing of c45 (and the stage-5 hand-back) is done
		// safely by ForwardPlus_SetConstants' disabled branch, which runs
		// inside the frame render before any draw samples c45 — nothing is
		// lost here.
		return;
	}

	// Quality gate: SFX_CLUSTER_LIGHTS, the shader half of this feature, is
	// ON only from SKYGFX_QUALITY HIGH (quality.hlsli). Below HIGH that path
	// is compiled out of the .cso, so the whole per-frame sweep below
	// (collect + cull + upload) would be dead work. SkygfxQualityTier()
	// mirrors the HLSL tier from qualityPreset (mapping table in
	// pipeline_state.cpp). The debug view keeps working: FpUpdateDebugView
	// ran above and the overlay reads g_fpTileData, which stays empty
	// because the cull never runs. Never writes c45 here (see the RW-state
	// note above); ForwardPlus_SetConstants' own gate closes it.
	if(SkygfxQualityTier() < 2){
		if(dbglog_first("fp_quality_skip"))
			dbglog("[ForwardPlus] skipped (quality tier %d < HIGH)", SkygfxQualityTier());
		return;
	}
	
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;
	if(!Scene.camera) return;

	// Size the tile grid from the engine's trusted resolution (RsGlobal), NOT
	// a live Scene.camera raster read: during the geometry phase the camera
	// raster can be a transient swap (measured 2048x1024 while the real screen
	// is 1920x1080 — see main.cpp's scene-entry camRas diagnostic). A live read
	// here would mis-size the tile grid for the whole session via the
	// dims-stability guard below. When RsGlobal is not yet populated we DEFER
	// (skip the frame) — see the comment inside the branch. (postfx's
	// GetScreenSize/CaptureScreenSize gives the same guarantee but is static
	// to postfx.cpp and not exported; RsGlobal is the same source main.cpp
	// uses to detect the swap.)
	int w = 0, h = 0;
	if(!FpGetTrustedScreenSize(&w, &h)){
		// DEFER, don't fall back to the live camera raster: that live read is
		// exactly what fix-11 removed as a size source — during the
		// geometry-phase camera-raster swap it reports the transient
		// 2048x1024 IBL/classify raster, and the dims-stability guard below
		// would lock the tile grid onto that wrong size for the whole session
		// (lights culled into tiles for the wrong screen area → no cluster
		// lights where the shader looks for them). Skipping the frame is safe:
		// c45.w keeps its previous value and the shader's 7-light path keeps
		// the world lit until RsGlobal is populated (game init always precedes
		// the first RenderScene call, so this is a startup-only window).
		static bool s_fpTrustedWarned = false;
		if(!s_fpTrustedWarned){
			s_fpTrustedWarned = true;
			dbglog("[ForwardPlus] RsGlobal dims not valid yet — deferring tile grid");
		}
		return;
	}
	if(w < 1 || h < 1) return;

	// Tile atlas capacity gate: the index texture is a fixed FP_GRID_W x
	// FP_GRID_H (128x128 tiles = 2048 px at 16 px/tile). CullLightsToTiles
	// clamps tilesX/Y to the grid, which on a wider/taller screen would
	// silently cull lights for only the top-left part of the screen. Bail
	// entirely instead and let ForwardPlus_SetConstants close the c45 gate
	// (writing c45 HERE is unsafe: see the RW-state note below).
	if(w > FP_GRID_W * FP_TILE_SIZE || h > FP_GRID_H * FP_TILE_SIZE){
		if(!g_fpGridOversize && DiagThrottle("fp_grid_over"))
			dbglog("[ForwardPlus] screen %dx%d exceeds %dx%d px tile grid -- cluster lights disabled",
				w, h, FP_GRID_W * FP_TILE_SIZE, FP_GRID_H * FP_TILE_SIZE);
		g_fpGridOversize = true;
		g_fpConstValid = false;
		return;
	}
	g_fpGridOversize = false;
	
	// Ensure textures exist
	EnsureFPResources(dev, w, h);
	if(!g_fpIndexTex || !g_fpIndexTexB) return;

	// Dims-stability guard: when camera dims change, run EnsureFPResources
	// (done above) but skip collect/cull/upload/swap until dims repeat.
	// NOTE: the tile grid itself is NOT cached — CullLightsToTiles recomputes
	// tilesX/tilesY and refills g_fpTileData from the CURRENT w/h every frame,
	// so once real dims are known the grid is rebuilt correctly with no
	// stale-size carryover (the index textures are fixed 128x128 and
	// resolution-independent).
	static int s_fpLastW = 0;
	static int s_fpLastH = 0;
	static int s_fpStableCount = 0;
	if(w != s_fpLastW || h != s_fpLastH) {
		s_fpLastW = w;
		s_fpLastH = h;
		s_fpStableCount = 1;
		return;  // dims just changed — wait for stable repeat
	}
	if(s_fpStableCount < 2) {
		s_fpStableCount++;
		return;  // same dims but not yet repeated enough
	}

	// Everything below is the real per-frame work (collect + cull + upload):
	// the profiler scope starts here so gated/deferred frames do not pollute
	// its average with near-empty samples.
	PF_SCOPE("FP.cull");

	// Get view/proj matrices from the scene camera, not the device (see
	// FpGetSceneCameraMatrices: device transforms are stale here).
	D3DMATRIX viewMat, projMat;
	if(!FpGetSceneCameraMatrices(&viewMat, &projMat))
		return;

	// Collect lights from game
	CollectLights();
	// The light set just changed: drop the frame-constant cache so the next
	// ForwardPlus_SetConstants re-uploads c45/c48-c111. (The frame counter in
	// the cache key alone is not enough: in menu/paused frames renderFrame can
	// repeat while lights still change.)
	g_fpConstValid = false;

	if(DiagThrottle("fp_lights")){
		dbglog("[ForwardPlus] collected %d lights, gpu=%d rawGameCount=%d",
			g_fpNumLights, g_fpGpuLightCount, g_fpRawCount);
	}

	if(g_fpNumLights == 0 && FpFallbackEnabled()){
		// No lights and the empty-tile fallback is enabled: the next
		// UploadLightConstants publishes c45.w = 0, so the shader runs its
		// 7-light path and never samples the tile atlas. Skip cull + upload.
		// (The atlas may keep older indices; c45.w = 0 gates every read of it.)
		return;
	}
	
	// Cull to tiles
	CullLightsToTiles(w, h, viewMat, projMat);
	
	// Upload to GPU. Upload into the half the shader is NOT sampling and flip
	// only once the copy succeeded: publishing a failed upload would pair this
	// frame's light constants with the previous frame's tile indices (stale
	// indices can name lights that no longer exist). The flip still happens
	// before any ForwardPlus_SetConstants this frame, so the shader always
	// samples the half written here.
	// NOTE (2026-09-14 crash fix): UploadLightConstants uses
	// RwD3D9SetPixelShaderConstant, which is only valid inside the frame
	// render (pipe callbacks). Calling it here in RenderScene_before
	// derefs null RW state -> READ crash at 0x7FBD4A (+0x60). Tile texture
	// upload is pure D3D9 and safe here; constants move to SetConstants.
	int next = 1 - g_fpCurrentBuffer;
	if(UploadTileTexture(next))
		g_fpCurrentBuffer = next;
	// UploadLightConstants(); -- deferred to ForwardPlus_SetConstants
}
