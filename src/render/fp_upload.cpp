// fp_upload.cpp - Forward+ GPU side: index-texture creation and upload, the
// stage-5 hand-back bookkeeping, cluster constant upload (c45, c48-c111) and
// the pipe-callback entry ForwardPlus_SetConstants.
// Split from forwardplus.cpp (pure move); internal contract in fp_internal.h.
#include "../skygfx.h"
#include "../rw/gta.h"
#include "../core/diagnostics.h"
#include "forwardplus.h"
#include "fp_internal.h"
#include <d3d9.h>
#include <string.h>

// Pairing state for the atlas/constant handshake: the half named by
// g_fpCurrentBuffer and the constant block in c45/c48-c111 must belong to the
// same frame. s_fpConstantsPublished records that a block is live on the GPU
// paired with that atlas. On a tile-upload failure the previous block is still
// paired with the previous (unflipped) atlas, so the cache is kept valid
// instead of republishing this frame's new counts against stale indices. If no
// block has ever been published, s_fpForceZeroLights forces the next publish
// to c45.w = 0 (7-light fallback) instead of advertising lights against an
// unpaired atlas.
static bool s_fpConstantsPublished = false;
static bool s_fpForceZeroLights = false;
// Gain the currently published c48-c111 block was encoded with (1.0 =
// building/legacy rgb*intensity, VEH_CLUSTER_LAMP_GAIN = vehicle rgb*gain).
// Part of the frame-cache key: see UploadLightConstants.
static float s_fpGainLive = 1.0f;
// Set when a tile upload failed: the published block must stay paired with
// the atlas it was built for, so the cache hits regardless of the requested
// gain (a gain switch must not republish this frame's counts against an
// unpaired atlas). Cleared by the next successful publish / release.
static bool s_fpBlockPinned = false;

// Device reset / teardown: drop the atlas<->constant pairing state with the
// textures. Without this a reset while a block is published leaves
// s_fpConstantsPublished true, so a later LockRect failure on the recreated
// atlas would report "previous block still paired" and stamp g_fpConstValid
// over constants the reset already wiped. Called from
// ForwardPlus_ReleaseResources only.
void FpUploadOnRelease(void)
{
	s_fpConstantsPublished = false;
	s_fpForceZeroLights = false;
	s_fpGainLive = 1.0f;
	s_fpBlockPinned = false;
}

// Common bookkeeping when a tile upload did not happen (LockRect failure or a
// missing atlas half): the shader still samples the previous atlas half, so
// the constant set must remain the one paired with it.
static void FpOnTileUploadFailed(void)
{
	if(s_fpConstantsPublished){
		// Keep the existing GPU block and stamp it with the current frame so
		// UploadLightConstants' cache reuses it instead of rewriting c45/c48-
		// c111 with this frame's counts (CollectLights already replaced them
		// and the caller cleared g_fpConstValid).
		g_fpConstFrame = RWSRCGLOBAL(renderFrame);
		g_fpConstValid = true;
		s_fpForceZeroLights = false;
		s_fpBlockPinned = true;   // gain switch must not republish (see decl)
	}else{
		// No paired block exists yet: never advertise this frame's lights
		// against an unpaired atlas; the next publish writes c45.w = 0.
		g_fpConstValid = false;
		s_fpForceZeroLights = true;
	}
}

// Initialize textures if needed
void EnsureFPResources(IDirect3DDevice9 *dev, int screenW, int screenH)
{
	if(g_fpIndexTex)
		return;
	if(!dev)
		return;

	// Fresh/recreated textures have no paired constant block yet.
	s_fpConstantsPublished = false;
	s_fpForceZeroLights = false;
	
	// Create double-buffered index textures
	if(FAILED(dev->CreateTexture(FP_GRID_W, FP_GRID_H, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_fpIndexTex, NULL))){
		dbglog("[ForwardPlus] CreateTexture index A failed");
		return;
	}
	if(FAILED(dev->CreateTexture(FP_GRID_W, FP_GRID_H, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_fpIndexTexB, NULL))){
		dbglog("[ForwardPlus] CreateTexture index B failed");
		// Do NOT keep A: the early-out above keys on A alone, so keeping it
		// would make B permanently unretried and every consumer selecting
		// the B buffer would LockRect/bind NULL while c45.w still advertised
		// lights. Release both and retry the pair next frame.
		g_fpIndexTex->Release();
		g_fpIndexTex = NULL;
		return;
	}
	dbglog("[ForwardPlus] textures created %dx%d for %dx%d screen", FP_GRID_W, FP_GRID_H, screenW, screenH);

	// Zero-init both buffers: the first frames after enabling may bind a
	// buffer that has not been uploaded yet (the double buffer only keeps the
	// upload target off the currently bound stage), and uninitialized indices
	// could apply random lights.
	for(int b = 0; b < 2; b++){
		IDirect3DTexture9 *tex = b ? g_fpIndexTexB : g_fpIndexTex;
		if(!tex) continue;
		D3DLOCKED_RECT lr;
		if(SUCCEEDED(tex->LockRect(0, &lr, NULL, 0))){
			for(int y = 0; y < FP_GRID_H; y++)
				memset((BYTE*)lr.pBits + y * lr.Pitch, 0, FP_GRID_W * 4);
			tex->UnlockRect(0);
		}else{
			// An un-zeroed atlas half can carry random 1-based light indices
			// into the shader. Drop the pair and retry creation next frame
			// instead of publishing a pair with uninitialised contents.
			dbglog("[ForwardPlus] zero-init LockRect failed (half %d) -- retrying creation", b);
			if(g_fpIndexTex){ g_fpIndexTex->Release(); g_fpIndexTex = NULL; }
			if(g_fpIndexTexB){ g_fpIndexTexB->Release(); g_fpIndexTexB = NULL; }
			return;
		}
	}

	// Stage-5 sampler state is NOT set here: ForwardPlus_SetConstants asserts
	// POINT/CLAMP on every bind (the pipe callbacks reset stage 5 in their exit
	// hygiene, so a once-per-creation or once-per-frame set does not survive).

	// Register scope tags for crash backtrace
	diag_registerScope("ForwardPlus_CullAndUpload", (void*)ForwardPlus_CullAndUpload);
	diag_registerScope("ForwardPlus_ReleaseResources", (void*)ForwardPlus_ReleaseResources);
	diag_registerScope("ForwardPlus_SetConstants", (void*)ForwardPlus_SetConstants);
}

// Save the stage-5 texture that Forward+ is about to replace. Once per bind
// lifetime: after the first successful save the same value is kept until
// FpRestoreStage5 hands it back. GetTexture AddRefs, so a NULL result is a
// valid saved state (g_fpTex5Saved distinguishes it from "not saved").
static void FpSaveStage5(IDirect3DDevice9 *dev)
{
	if(g_fpTex5Saved || !dev) return;
	IDirect3DBaseTexture9 *prev = NULL;
	if(SUCCEEDED(dev->GetTexture(5, &prev))){
		// Defensive: a stale saved reference must never be overwritten
		// without dropping our refcount.
		if(g_fpSavedTex5) g_fpSavedTex5->Release();
		g_fpSavedTex5 = prev;
		g_fpTex5Saved = true;
	}
}

// Hand stage 5 back to the texture saved by FpSaveStage5. Called at frame
// boundaries and on the disabled path (never right after the bind: the draws
// that follow SetConstants still need the tile texture). If another pass has
// rebound stage 5 in the meantime, the restore is skipped - the saved texture
// is only released - so a later binding is never clobbered.
void FpRestoreStage5(IDirect3DDevice9 *dev)
{
	if(!g_fpTex5Saved) return;
	if(dev){
		IDirect3DBaseTexture9 *cur = NULL;
		if(SUCCEEDED(dev->GetTexture(5, &cur))){
			if(cur == g_fpBoundTex5)
				dev->SetTexture(5, g_fpSavedTex5);
			if(cur) cur->Release();
		}
	}
	if(g_fpSavedTex5){ g_fpSavedTex5->Release(); g_fpSavedTex5 = NULL; }
	g_fpBoundTex5 = NULL;
	g_fpTex5Saved = false;
}

// The half of the double buffer the shader samples this frame.
static IDirect3DTexture9 *FpCurrentIndexTex(void)
{
	return g_fpCurrentBuffer ? g_fpIndexTexB : g_fpIndexTex;
}

// [Log-flood residual pass] change-only gate for the [FpUpload] value samples
// (tile upload and light upload). Logging only: zero-initialised POD statics
// (render thread only), no heap, no dynamic init, format unchanged. The first
// FP_LOG_FIRST emits print; after that a sample prints only when the reported
// (n, maxN, nan) tuple changed or the 60 s heartbeat elapsed. Callers keep
// DiagThrottle() first, so diagLevel still silences the receipt.
enum {
	FP_LOG_FIRST = 4,
	FP_LOG_HEARTBEAT_MS = 60000
};
struct FpLogGate {
	bool valid;
	unsigned int calls;
	double lastMs;
	int n, maxN, nan;
};
static bool
fpLogWant(FpLogGate &g, int n, int maxN, int nan)
{
	g.calls++;
	const double now = perfNow();
	const bool same = g.valid && g.n == n && g.maxN == maxN && g.nan == nan;
	const bool want = (g.calls <= (unsigned int)FP_LOG_FIRST) || !same ||
		(now - g.lastMs) >= (double)FP_LOG_HEARTBEAT_MS;
	if(want){
		g.valid = true;
		g.n = n; g.maxN = maxN; g.nan = nan;
		g.lastMs = now;
	}
	return want;
}

// Upload tile data into one half of the index texture (buf: 0 = A, 1 = B).
// Returns false when the lock fails, so the caller can keep sampling the
// previous half instead of pairing this frame's constants with stale indices.
bool UploadTileTexture(int buf)
{
	IDirect3DTexture9 *tex = buf ? g_fpIndexTexB : g_fpIndexTex;
	if(!tex){  // B half missing (creation failed): nothing to lock
		FpOnTileUploadFailed();
		return false;
	}

	D3DLOCKED_RECT lr;
	if(FAILED(tex->LockRect(0, &lr, NULL, D3DLOCK_DISCARD))){
		// Bounded receipt; also covers the old unbounded per-frame spam when a
		// persistent lock failure repeats every frame.
		if(DiagThrottle("fp_upload_tile")){
			dbglog("[ForwardPlus] LockRect failed");
			dbglog("[FpUpload] n=%d maxN=%d nan=%d", 0, FP_GRID_W * FP_GRID_H * FP_LIGHTS_PER_TILE, 0);
		}
		if(DiagThrottle("fp_upload_tile_lockfail"))
			dbglog("[FpUpload] tile lock fail");
		// Atlas not updated: keep constants paired with the previous half.
		FpOnTileUploadFailed();
		return false;
	}

	// Count populated index slots while copying for the tile-upload receipt
	// (n = lit slots written, maxN = atlas capacity in indices). The copy
	// bounds are the compile-time grid size: src and dst are both
	// FP_GRID_W * FP_GRID_H * 4 bytes (g_fpTileData and the fixed atlas).
	int litSlots = 0;
	for(int y = 0; y < FP_GRID_H; y++){
		unsigned char *dst = (unsigned char*)((BYTE*)lr.pBits + y * lr.Pitch);
		const unsigned char *src = &g_fpTileData[y * FP_GRID_W * 4];
		memcpy(dst, src, FP_GRID_W * 4);
		for(int x = 0; x < FP_GRID_W * 4; x++)
			if(src[x] != 0) litSlots++;
	}

	tex->UnlockRect(0);
	// This frame's indices are now in the atlas half the caller will publish.
	s_fpForceZeroLights = false;
	if(DiagThrottle("fp_upload_tile")){
		static FpLogGate s_tileGate;
		const int maxSlots = FP_GRID_W * FP_GRID_H * FP_LIGHTS_PER_TILE;
		if(fpLogWant(s_tileGate, litSlots, maxSlots, 0))
			dbglog("[FpUpload] n=%d maxN=%d nan=%d", litSlots, maxSlots, 0);
	}
	return true;
}

// Upload light data as PS constants (c48-c111)
// PS register mapping (VehiclePBR_Modern.hlsl):
//   c48-c79:  clusterLightPos[32] — contiguous (pos.xyz, radius)
//   c80-c111: clusterLightCol[32] — contiguous (col.rgb*intensity, 0)
//   c45:      clusterParams — (tileSize, gridW, gridH, lightCount)
// Finite test local to the upload: NaN fails the self-compare, +/-Inf fails
// the FLT_MAX magnitude bound. Non-finite light fields are replaced with 0
// before they reach PS constants (a NaN colour would ship NaN into the PBR
// output = black pixels on any surface that tile selects).
static bool FpFiniteFloat(float v)
{
	return (v == v) && v <= 3.402823466e+38f && v >= -3.402823466e+38f;
}

// Lights MUST be uploaded in g_fpLights order: the tile texture stores 1-based
// indices into g_fpLights, so sorting here would silently mis-match them.
// c48+ is free in every shader that declares the cluster arrays: the other
// users of that range (Noise.hlsl c49-c52, DepthPrepass c220-c222) are
// different shaders and never link with VehiclePBR_Modern.
static void UploadLightConstants(float gain)
{
	g_fpConstCalls++;
	// Frame-constant cache: everything below is derived from g_fpLights
	// (collected once per frame), never from the mesh/material. A repeat call
	// in the same frame is a pure no-op.
	// vehicle-lamp-lighting: the gain is part of the cache key - a vehicle
	// callback (gain VEH_CLUSTER_LAMP_GAIN) interleaved with a building
	// callback (gain 1) must re-publish c48-c111 instead of reusing the other
	// path's colour encoding.
	unsigned int frame = RWSRCGLOBAL(renderFrame);
	if(g_fpConstValid && g_fpConstFrame == frame &&
	   (s_fpGainLive == gain || s_fpBlockPinned) && !s_fpForceZeroLights){
		g_fpConstReused++;
		return;
	}

	// Bounds: the GPU block is exactly FP_MAX_LIGHTS_GPU entries (c48-c79
	// positions, c80-c111 colours). A count beyond that would write past c111
	// into unrelated PS registers AND advertise more lights in c45.w than the
	// shader can index. Clamp against the GPU cap, the collected count and the
	// g_fpLights array size (all three, so the read below is in-bounds even if
	// one of the globals is stale).
	const int rawCount = g_fpGpuLightCount;
	int num = rawCount;
	if(num > g_fpNumLights) num = g_fpNumLights;
	if(num > FP_MAX_LIGHTS_GPU) num = FP_MAX_LIGHTS_GPU;
	if(num > FP_MAX_LIGHTS) num = FP_MAX_LIGHTS;
	if(num < 0) num = 0;

	// Tile upload lock failed before any constant block was ever published:
	// publish zero lights so the shader takes the 7-light fallback instead of
	// pairing this frame's count with an unpaired/empty atlas.
	if(s_fpForceZeroLights)
		num = 0;

	int nanFields = 0;
	// vehicle-lamp-lighting: two colour encodings.
	//   gain == 1 (building/road path): legacy rgb*(r+g+b) - bit-identical to
	//     the accepted look, so buildings/roads do not move.
	//   gain != 1 (vehicle path): rgb*gain. No self-square by the light's own
	//     brightness sum, so a light's strength is its authored colour times
	//     one constant - a dim lamp and a saturated red signal no longer
	//     differ by the square of their sums ("some lights feel randomly
	//     brighter"). Clamped to 24 so a corrupt 1e9 registry colour cannot
	//     ship an absurd HDR value into the paint.
	const bool vehEnc = (gain != 1.0f);
	const float gainClamped = (gain > 0.0f && gain < 64.0f) ? gain : 1.0f;
	for(int i = 0; i < num; i++){
		const ClusterLight &light = g_fpLights[i];
		float posData[4] = { light.x, light.y, light.z, light.radius };
		float colData[4];
		if(vehEnc){
			colData[0] = light.r * gainClamped;
			colData[1] = light.g * gainClamped;
			colData[2] = light.b * gainClamped;
			colData[3] = 0.0f;
		}else{
			colData[0] = light.r * light.intensity;
			colData[1] = light.g * light.intensity;
			colData[2] = light.b * light.intensity;
			colData[3] = 0.0f;
		}
		for(int k = 0; k < 4; k++){
			if(!FpFiniteFloat(posData[k])){ posData[k] = 0.0f; nanFields++; }
			if(k < 3 && !FpFiniteFloat(colData[k])){ colData[k] = 0.0f; nanFields++; }
			if(k < 3 && colData[k] > 24.0f){ colData[k] = 24.0f; }
			if(k < 3 && colData[k] < 0.0f){ colData[k] = 0.0f; }
		}
		RwD3D9SetPixelShaderConstant(48 + i, posData, 1);
		RwD3D9SetPixelShaderConstant(80 + i, colData, 1);
	}

	// (tileSize, gridW, gridH, lightCount) — the shader derives the screen-space
	// tile from VPOS: floor(vpos.xy / tileSize), relative to a 128x128 texture.
	// lightCount is the CLAMPED published count, never the raw global.
	float clusterParams[4] = { (float)FP_TILE_SIZE, (float)FP_GRID_W, (float)FP_GRID_H, (float)num };
	RwD3D9SetPixelShaderConstant(45, clusterParams, 1);

	g_fpConstFrame = frame;
	g_fpConstValid = true;
	g_fpConstUploads++;
	s_fpConstantsPublished = true;
	s_fpForceZeroLights = false;
	s_fpGainLive = gain;
	s_fpBlockPinned = false;

	// Bounded throttled upload receipt (window accumulators reset on emit):
	// n = lights published this block, maxN = peak raw requested count in the
	// window (> FP_MAX_LIGHTS_GPU proves the clamp fired), nan = non-finite
	// fields sanitized in the window.
	static int s_fpUploadLastN = 0;
	static int s_fpUploadPeakRaw = 0;
	static int s_fpUploadNan = 0;
	s_fpUploadLastN = num;
	if(rawCount > s_fpUploadPeakRaw) s_fpUploadPeakRaw = (rawCount > FP_MAX_LIGHTS) ? FP_MAX_LIGHTS : rawCount;
	s_fpUploadNan += nanFields;
	if(DiagThrottle("fp_upload_lights")){
		const int wN = s_fpUploadLastN;
		const int wPeak = s_fpUploadPeakRaw;
		const int wNan = s_fpUploadNan;
		s_fpUploadPeakRaw = 0;
		s_fpUploadNan = 0;
		static FpLogGate s_lightGate;
		if(fpLogWant(s_lightGate, wN, wPeak, wNan))
			dbglog("[FpUpload] n=%d maxN=%d nan=%d gain=%.1f", wN, wPeak, wNan,
				vehEnc ? gainClamped : 1.0f);
	}

	// Throttled before/after counters: how many SetConstants calls in the
	// window actually re-sent the block vs reused it. DiagThrottle honours
	// [SkyGfx] diagLevel (2 s / 10 s / silent).
	if(DiagThrottle("fp_const")){
		dbglog("[ForwardPlus] const cache: calls=%u uploads=%u reused=%u (frame %u)",
			g_fpConstCalls, g_fpConstUploads, g_fpConstReused, frame);
		g_fpConstCalls = g_fpConstUploads = g_fpConstReused = 0;
	}
}

// Called from vehicle/building pipe render callbacks to bind cluster texture
void ForwardPlus_SetConstantsGain(float gain)
{
	PF_SCOPE("FP.setConstants");
	IDirect3DDevice9 *dev = d3d9device;
	if(!config || !config->forwardPlusEnable || !g_fpIndexTex || g_fpGridOversize){
		// Defensive: clear stale tile gate (c45) and hand stage 5 back
		// (FpRestoreStage5) so shaders fall back to the 7-light path instead
		// of magnifying garbage.
		if(dev){
			float zeroParams[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(45, zeroParams, 1);
			FpRestoreStage5(dev);
			// c45 no longer matches the cached block: a later re-enable must
			// rebuild every constant instead of reusing stale ones.
			g_fpConstValid = false;
			s_fpConstantsPublished = false;
			s_fpForceZeroLights = false;
			s_fpBlockPinned = false;
		}
		return;
	}
	if(!dev) return;

	// Select the buffer BEFORE uploading constants: if the double-buffer half
	// is missing (texture creation failed), c45.w must stay 0 instead of
	// pointing the shader at an unbound s5.
	IDirect3DTexture9 *tex = FpCurrentIndexTex();
	if(!tex){
		float zeroParams[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(45, zeroParams, 1);
		FpRestoreStage5(dev);
		g_fpConstValid = false;
		s_fpConstantsPublished = false;
		s_fpForceZeroLights = false;
		return;
	}

	// Upload cluster light constants (c45, c48-c111). Valid here because
	// pipe callbacks run inside the frame render where RW shader state exists.
	UploadLightConstants(gain);

	// Bind index texture on s5. The sampler state (POINT/CLAMP) is asserted on
	// EVERY bind, not once per frame: both pipe families reset stage 5 in their
	// exit hygiene (vehiclePipe_cleanup -> WRAP/LINEAR, buildingPipe ->
	// WRAP/WRAP/POINT) after every callback, so the state set by the previous
	// callback is gone by the next one - LINEAR on the index atlas would blend
	// neighbouring tile indices. 4 calls per atomic is noise next to its draws.
	// The previous stage-5 texture is saved on the first bind of the frame and
	// handed back at the next frame boundary (FpRestoreStage5): the binding
	// must outlive this call for the draws that follow, so it cannot be
	// restored here.
	FpSaveStage5(dev);
	dev->SetSamplerState(5, D3DSAMP_MINFILTER, D3DTEXF_POINT);
	dev->SetSamplerState(5, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
	dev->SetSamplerState(5, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	dev->SetSamplerState(5, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	dev->SetTexture(5, tex);
	g_fpBoundTex5 = tex;
}

// Legacy entry (building/road path + every pre-existing caller): gain 1 =
// the rgb*(r+g+b) encoding those paths were accepted on.
void ForwardPlus_SetConstants(void)
{
	ForwardPlus_SetConstantsGain(1.0f);
}
