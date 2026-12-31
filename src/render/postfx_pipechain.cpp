// =============================================================================
// postfx_pipechain.cpp - 4-Pipe chain ping-pong RTs + classify pack, split out
// of postfx.cpp: pipe-chain statics/CSO externs, GetPipeChainTexture,
// GetPipeChainNoPackTex, classify globals + GetPipeChainClassifySurf,
// ReleasePipeChainClassifyResources, PipeChain_ConsumerReady,
// PipeChain_ClassifyBegin and PipeChain_ClassifyEnd.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved
// definition is byte-identical to the original (plus this header). Linkage
// edits in this step: `static` stripped from g_pipeChainTexA/SurfA/TexB/SurfB,
// g_pipeChainClassifyTex/Surf, s_classifyBegins, s_classifyPerfMs,
// s_classifyPerfCount, ReleasePipeChainClassifyResources, GetPipeChainTexture,
// GetPipeChainNoPackTex and GetPipeChainClassifySurf (declared in
// postfx_internal.h under the postfx_pipechain.cpp seam);
// PipeChain_ConsumerReady/ClassifyBegin/ClassifyEnd were already external.
// In the residue, `static` was stripped from s_resetRel and the ResetRelCounts
// type moved verbatim to postfx_internal.h (read by
// ReleasePipeChainClassifyResources).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"

// 4-Pipe chain
IDirect3DTexture9 *g_pipeChainTexA = NULL;
IDirect3DSurface9 *g_pipeChainSurfA = NULL;
IDirect3DTexture9 *g_pipeChainTexB = NULL;
IDirect3DSurface9 *g_pipeChainSurfB = NULL;

extern void *PipeChainShader;
// Per-pass PipeChain CSOs (PipeChain.hlsl). Every bind site falls back to the
// union PipeChainShader when the per-pass handle is NULL.
extern void *PipeChain_InputShader;
extern void *PipeChain_MidAShader;
extern void *PipeChain_MidBShader;
extern void *PipeChain_OutputShader;
extern void *PipeChain_ClassifyShader;

// g_pipeChainClassify* statics are defined AFTER this function (~:4560) —
// forward-declare a helper so the Reset release below can reach them
// (direct references would be use-before-declaration).
void ReleasePipeChainClassifyResources(void);
IDirect3DTexture9* GetPipeChainTexture(int idx)
{
	IDirect3DTexture9 **tex = (idx == 0) ? &g_pipeChainTexA : &g_pipeChainTexB;
	IDirect3DSurface9 **surf = (idx == 0) ? &g_pipeChainSurfA : &g_pipeChainSurfB;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return NULL;
	if(!Scene.camera) return NULL;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas) return NULL;
	// Size from the trusted screen-size cache when captured (same source as
	// GetPipeChainClassifySurf/GetNormalBufferTexture): a live read can hit a
	// transient non-screen raster and churn/clear the pair. Live only as
	// pre-capture fallback.
	int w = 0, h = 0;
	if(!GetScreenSize(&w, &h)){
		w = camRas->width;
		h = camRas->height;
	}
	if(w < 1 || h < 1) return NULL;
	// B is an INTERMEDIATE: its only reader (pass 2, Mid-B) samples it at
	// normalized UVs (see the pass-1 note in DrawPipeChain), so it runs at
	// half resolution - 5.93 MiB saved at 1080p. A stays camera-sized
	// (pass 3 writes it to the back buffer at UV 0..1: camera-sized doctrine).
	if(idx == 1){
		w = w / 2;
		h = h / 2;
		if(w < 1) w = 1;
		if(h < 1) h = 1;
	}
	// Res-aware self-heal (same rule as GetNormalBufferTexture /
	// GetPipeChainClassifySurf / GetIBLTexture): DrawPipeChain draws its quad
	// and sets its viewport at the target size and the readers sample this pair
	// at UV 0..1, so a pair left over from a previous resolution would be
	// sampled at the wrong scale for the rest of the session.
	if(*tex){
		D3DSURFACE_DESC desc = {};
		bool sizeOk = SUCCEEDED((*tex)->GetLevelDesc(0, &desc)) &&
		              (int)desc.Width == w && (int)desc.Height == h;
		// A live texture with a missing surface (e.g. a half-released pair)
		// would otherwise stay stuck forever: recreating is the only way the
		// next GetSurfaceLevel can succeed.
		if(sizeOk && *surf)
			return *tex;
		if(dbglog_throttle("pipechain_resize"))
			dbglog("[PipeChain] ping-pong RT %d mis-sized %ux%u surf=%p -> %dx%d (recreating)",
				idx, desc.Width, desc.Height, (void*)*surf, w, h);
		if(*surf){ (*surf)->Release(); *surf = NULL; }
		(*tex)->Release();
		*tex = NULL;
	}
	if(*surf){ (*surf)->Release(); *surf = NULL; }
	*tex = guardedCreateRTTexture(dev, w, h, D3DFMT_A8R8G8B8, "pipechain_tex");
	if(!*tex)
		return NULL;
	if(FAILED((*tex)->GetSurfaceLevel(0, surf)) || !*surf){
		// Defensive: release any handle a non-conforming failure left behind.
		if(*surf){ (*surf)->Release(); *surf = NULL; }
		(*tex)->Release();
		*tex = NULL;
		return NULL;
	}
	// Receipt (creation only, once per resolution): the exact size chosen and
	// the address-space saving it represents.
	if(idx == 1){
		float fullW = (float)w * 2.0f, fullH = (float)h * 2.0f;
		float savedMiB = (fullW * fullH - (float)w * h) * 4.0f / (1024.0f * 1024.0f);
		dbglog("[PipeChain] B intermediate RT %dx%d (half-res), screen %dx%d: %.2f MiB saved",
			w, h, (int)fullW, (int)fullH, savedMiB);
	}
	return *tex;
}

// Fail-open classify pack for PipeChain pass 3: a 1x1 A8R8G8B8 texture
// cleared to 0 (pack.y/z = 0 => the pass3 gate skips reflection entirely).
// Used when the geometry-classify RT was never created this frame (zero
// classify draws) — sampling an unbound s4 yields undefined values in
// SM3.0 and garbage gloss/spec passed the >0.001 gate as ink-blot
// reflections. pack 0 = "no reflection by design", same as a real clear.
// File-scope (was function-static) so ReleasePipeChainClassifyResources can
// drop the dummy on device reset/change instead of leaking it for the process
// lifetime. D3DPOOL_MANAGED survives Reset, but a device recreate would leave
// the old-device handle dangling.
static IDirect3DTexture9 *s_pipeChainNoPackTex = NULL;
static bool s_pipeChainNoPackLogDone = false;
IDirect3DTexture9*
GetPipeChainNoPackTex(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return NULL;
	if(!s_pipeChainNoPackTex){
		IDirect3DTexture9 *tex = NULL;
		if(FAILED(dev->CreateTexture(1, 1, 1, 0, D3DFMT_A8R8G8B8,
			D3DPOOL_MANAGED, &tex, NULL)) || !tex){
			if(tex){ tex->Release(); tex = NULL; }
			return NULL;
		}
		D3DLOCKED_RECT lr;
		if(FAILED(tex->LockRect(0, &lr, NULL, 0))){
			// An uninitialised 1x1 pack is undefined content, not "pack 0":
			// drop it so callers fail open to a NULL bind instead.
			dbglog("[PipeChain] no-pack dummy LockRect failed - dummy released");
			tex->Release();
			return NULL;
		}
		*(DWORD*)lr.pBits = 0x00000000; // pack = 0
		tex->UnlockRect(0);
		s_pipeChainNoPackTex = tex;
	}
	if(!s_pipeChainNoPackLogDone){
		dbglog("[PipeChain] no-pack dummy created %p", s_pipeChainNoPackTex);
		s_pipeChainNoPackLogDone = true;
	}
	return s_pipeChainNoPackTex;
}
// ============================================================
// PipeChain classify buffer — full-res RGBA8 pack emitted by the PBR
// geometry pipes (building/vehicle) and consumed by PipeChain pass 3
// for the BRDF-weighted screen-space reflection.
// Pack layout (0..1 floats stored to 8-bit):
//   R = surfaceType/255 (reserved), G = glossiness,
//   B = specular/F0,     A = diffuse alpha (pass_classify echoes it for the
//                            alpha-test cutout; packParams.a/metal is unused)
// Cleared to 0 at creation and after consumption each frame => pixels
// never drawn (sky/background) keep weight 0.
// Memory audit 2026-12-21 - half-res is NOT safe here (unlike the B
// intermediate): the writer is a DEPTH-TESTED mesh draw against the
// camera-sized depth-stencil (PipeChain_ClassifyBegin swaps only the RT).
// A half-res RT needs a half-res viewport, and the rasterizer would then
// depth-test at (x/2,y/2) in the full-res DS - i.e. against the top-left
// quarter of the scene depth; keeping the full viewport instead clips the
// mesh into the top-left quarter of the pack. A correct half-res pack needs
// a downsampled half-res depth target (per-frame depth blit + ~2 MiB DS),
// which halves the saving. No smaller exact format either: pass 3 reads only
// G and B, but every 16-bit RT format (A8L8/L16) collapses them into one
// luminance channel and R8G8B8 is not a valid D3D9 RT format - dropping
// channels needs a shader change (out of scope). The UV mapping itself is
// safe: pass 3 samples s4 only at normalized uv (POINT, clamp).
// ============================================================
IDirect3DTexture9 *g_pipeChainClassifyTex = NULL;
IDirect3DSurface9 *g_pipeChainClassifySurf = NULL;
static int s_classifyW = 0, s_classifyH = 0;
static IDirect3DSurface9 *s_classifyOldRT = NULL;
static void *s_classifyVtxAlpha = NULL;
static void *s_classifyFog = NULL;
static void *s_classifyZWrite = NULL;
// Pre-classify PS c0-c1 (the pack block overwrites them): saved in Begin and
// replayed in End through the rw writer so the fallback/next mesh does not
// inherit the pack values.
static float s_classifySavedPS[4 * 2];
static bool s_classifySavedPSValid = false;
int s_classifyBegins = 0; // PipeChain_ClassifyBegin successes this frame (grab+reset at DrawPipeChain entry)
// PERF [PipeChainClassify]: classify runs once per MESH - one PerfTimer each
// would emit a dbglog per mesh and itself cost milliseconds per frame. Begin/
// End only sum QPC time into these; DrawPipeChain emits ONE
// "PERF [PipeChainClassify] <ms> ms" line per frame, the exact format
// diagnostics.cpp aggregates.
double s_classifyPerfMs = 0.0;
static double s_classifyPerfT0 = 0.0;
int    s_classifyPerfCount = 0;

// CRITICAL-1: Reset release for the classify RT — called from
// ReleaseDefaultPoolResources (~:3130), which appears BEFORE these statics
// in the file (hence the forward declaration there). SafeRelease pattern
// matches the g_pipeChainTexA/B neighbors; s_classifyOldRT/VtxAlpha/Fog/
// ZWrite are transient per-draw grabs (always released by ClassifyEnd
// within the same draw), so only tex+surf+size need the Reset treatment.
void ReleasePipeChainClassifyResources(void)
{
	// Counted here because these statics are declared after the [RESET]
	// snapshot in ReleaseDefaultPoolResources (see s_resetRel there).
	if(g_pipeChainClassifySurf){ s_resetRel.pipe++; g_pipeChainClassifySurf->Release(); g_pipeChainClassifySurf = NULL; }
	if(g_pipeChainClassifyTex){ s_resetRel.pipe++; g_pipeChainClassifyTex->Release(); g_pipeChainClassifyTex = NULL; }
	// Fail-open 1x1 pack0 dummy (managed): release it on the device-reset arm
	// so a device recreate cannot strand a previous-device handle.
	if(s_pipeChainNoPackTex){ s_resetRel.pipe++; s_pipeChainNoPackTex->Release(); s_pipeChainNoPackTex = NULL; }
	s_classifyW = 0;
	s_classifyH = 0;
}

IDirect3DSurface9 *
GetPipeChainClassifySurf(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !Scene.camera)
		return NULL;
	// Pack size comes from the trusted screen-size cache (GetScreenSize) —
	// this runs from the GEOMETRY pipes, where Scene.camera's raster can be a
	// transient non-screen raster (measured: live read alternated
	// 2048x1024 / 1920x1080 twice per frame, so this RT was destroyed and
	// recreated — and CLEARED — twice per frame for the whole PBR window).
	// DrawPipeChain, the consumer of this pack (PipeChain pass 3 samples it
	// with screen UVs), refreshes the cache at postfx time where the main
	// camera is verified on-screen, so pack size always matches the screen
	// the consumer draws with. Live read only as pre-capture fallback.
	int w = 0, h = 0;
	if(!GetScreenSize(&w, &h)){
		RwRaster *camRas = RwCameraGetRaster(Scene.camera);
		if(!camRas)
			return NULL;
		w = camRas->width;
		h = camRas->height;
	}
	if(w < 1 || h < 1)
		return NULL;
	// Res-aware: recreate on camera resolution change or a missing surface
	if(g_pipeChainClassifyTex &&
	   (!g_pipeChainClassifySurf || w != s_classifyW || h != s_classifyH)){
		if(g_pipeChainClassifySurf){ g_pipeChainClassifySurf->Release(); g_pipeChainClassifySurf = NULL; }
		g_pipeChainClassifyTex->Release();
		g_pipeChainClassifyTex = NULL;
		s_classifyW = 0;
		s_classifyH = 0;
	}
	if(!g_pipeChainClassifyTex){
		// Defensive: a stale surface without its owning texture (half-released
		// pair) would be overwritten by GetSurfaceLevel below and leaked.
		if(g_pipeChainClassifySurf){ g_pipeChainClassifySurf->Release(); g_pipeChainClassifySurf = NULL; }
		g_pipeChainClassifyTex = guardedCreateRTTexture(dev, w, h, D3DFMT_A8R8G8B8, "pipechain_classify");
		if(!g_pipeChainClassifyTex)
			return NULL;
		if(FAILED(g_pipeChainClassifyTex->GetSurfaceLevel(0, &g_pipeChainClassifySurf)) || !g_pipeChainClassifySurf){
			if(g_pipeChainClassifySurf){ g_pipeChainClassifySurf->Release(); g_pipeChainClassifySurf = NULL; }
			g_pipeChainClassifyTex->Release();
			g_pipeChainClassifyTex = NULL;
			return NULL;
		}
		s_classifyW = w;
		s_classifyH = h;
		// start from a clean pack (0 = no reflection) — guarded bind/clear/
		// restore so a fault never leaves the classify RT half-bound.
		guardedClearRTAndRestore(dev, g_pipeChainClassifySurf, w, h, 0x00000000, "pipechain_classify_clear");
		dbglog("[PipeChain] classify RT created %dx%d", w, h);
	}
	return g_pipeChainClassifySurf;
}

// ---- Classify begin/end -------------------------------------------------
// Consumer-readiness for the classify pack: DrawPipeChain bails without the
// depth texture (g_ssaoDepthTex) and the normal buffer is only valid after a
// completed DrawNormalBufferToTexture write (g_normalBufferHasContent). A
// classify draw with no consumer is pure overhead (per-mesh RT flip + second
// mesh draw), so the geometry pipes gate on this. Mirrors the enable gates in
// DrawPipeChain/ClassifyBegin.
bool PipeChain_ConsumerReady(void)
{
	// W7-3: match the pass-3 reflection kill-switch (pipeChainReflEnable). With
	// reflection off, pass 3 binds the 1x1 pack0 dummy and never samples the
	// classify RT, so the per-mesh second draw + pack write would be dead work.
	if(!config || config->legacyFaithful || !config->pipeChainEnable ||
	   !config->normalBufferEnable || !config->pipeChainReflEnable ||
	   !(PipeChainShader || PipeChain_ClassifyShader))
		return false;
	return g_normalBufferHasContent && g_ssaoDepthTex != NULL;
}

// NaN/Inf-safe range clamp: comparisons are false on NaN, so a NaN input
// lands on lo instead of passing through into the pack (a NaN texel read by
// pass 3 becomes an ink-blot reflection / white pixel).
static inline float
pcClampRange(float v, float lo, float hi)
{
	if(!(v >= lo)) return lo;
	if(!(v <= hi)) return hi;
	return v;
}

// Called by the PBR geometry pipes around a second draw of the SAME mesh
// with PipeChainShader forced on as the PS (c0.x = 9 pack mode). The depth
// stencil stays bound, so ZTEST against the just-written depth resolves
// occlusion (classify runs AFTER the main draw); ZWRITE stays off so the
// main depth buffer is untouched. Fail-open: any inactive gate = no-op.
bool PipeChain_ClassifyBegin(float surfaceType, float gloss, float spec, float metal)
{
	// HIGH-4: match the consumer dispatch gate (postfx ~:2624 pipeChainEnable
	// && normalBufferEnable) — without normalBufferEnable the classify pack
	// was written but DrawPipeChain never consumed it (wasted RT + second
	// draw per mesh). L42: also requires depth + a completed normal buffer
	// write (PipeChain_ConsumerReady), so a classify never runs producer-only.
	if(!PipeChain_ConsumerReady())
		return false;
	if(gRenderingSpheremap || IsGameInMenuOrPaused())
		return false;
	IDirect3DSurface9 *classifySurf = GetPipeChainClassifySurf();
	if(!classifySurf || !d3d9device)
		return false;

	// Defensive: close a stale captured RT from a prior begun-not-ended
	// classify before overwriting the slot (would leak the COM ref otherwise).
	if(s_classifyOldRT){ s_classifyOldRT->Release(); s_classifyOldRT = NULL; }
	s_classifySavedPSValid = false; // stale flag from a prior begun-not-ended classify
	d3d9device->GetRenderTarget(0, &s_classifyOldRT);
	if(!s_classifyOldRT)
		return false;
	// Checked bind: on failure the current scene RT stays bound, and the
	// forced pack shader below would paint this mesh into the live scene.
	HRESULT hrClsRT = d3d9device->SetRenderTarget(0, classifySurf);
	if(FAILED(hrClsRT)){
		if(dbglog_throttle("pc_cls_rt_fail"))
			dbglog("[PipeChain] classify SetRenderTarget failed hr=0x%08X - classify skipped", (unsigned)hrClsRT);
		s_classifyOldRT->Release();
		s_classifyOldRT = NULL;
		return false;
	}

	// Pack must arrive unblended, unfogged, no depth write. RW cache + raw
	// mirrors (pipeEnterAlphaMode raw writes can desync the two layers).
	// Pre-seed the defaults so a failed state read cannot replay a previous
	// mesh's value.
	s_classifyVtxAlpha = (void*)TRUE;
	s_classifyFog = (void*)TRUE;
	s_classifyZWrite = (void*)TRUE;
	RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s_classifyVtxAlpha);
	RwRenderStateGet(rwRENDERSTATEFOGENABLE, &s_classifyFog);
	RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &s_classifyZWrite);
	// L1+L2+L3 chokepoint: keeps the rw cache, driver cache and device coherent
	// instead of pairing an rw set with a raw L2-only mirror.
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, FALSE);
	pipeDeviceStateSet(D3DRS_FOGENABLE, FALSE);
	pipeDeviceStateSet(D3DRS_ZWRITEENABLE, FALSE);

	// Save the PS c0-c1 this pass is about to overwrite so ClassifyEnd can
	// restore them (the pack upload bypasses the rw writer's cache view of
	// the geometry pipe's constants).
	s_classifySavedPSValid = SUCCEEDED(d3d9device->GetPixelShaderConstantF(0, s_classifySavedPS, 2));

	// c0.x = 9 selects pack mode in PipeChain.hlsl; c1 = pack floats.
	float flagP[4] = { 9.0f, 0.0f, 0.0f, 0.0f };
	float cl = pcClampRange(surfaceType, 0.0f, 255.0f) / 255.0f;
	float gl = pcClampRange(gloss, 0.0f, 1.0f);
	float sp = pcClampRange(spec, 0.0f, 1.0f);
	float mt = pcClampRange(metal, 0.0f, 1.0f);
	float packP[4] = { cl, gl, sp, mt };
	RwD3D9SetPixelShaderConstant(0, flagP, 1);
	RwD3D9SetPixelShaderConstant(1, packP, 1);
	RwD3D9SetPixelShader(PipeChain_ClassifyShader ? PipeChain_ClassifyShader : PipeChainShader);
	s_classifyBegins++; // diagnostic: proves classify landed this frame
	s_classifyPerfT0 = perfNow(); // PERF: the classify draw + ClassifyEnd restore are timed
	return true;
}

void PipeChain_ClassifyEnd(void)
{
	if(!s_classifyOldRT)
		return;
	if(!d3d9device){
		s_classifyOldRT->Release();
		s_classifyOldRT = NULL;
		s_classifyPerfT0 = 0.0;
		s_classifySavedPSValid = false;
		return;
	}
	// Restore the captured pre-pass values through the same L1+L2+L3
	// chokepoint so the rw cache, driver cache and raw device all agree.
	pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, s_classifyVtxAlpha == (void*)FALSE ? FALSE : TRUE);
	pipeDeviceStateSet(D3DRS_FOGENABLE, s_classifyFog == (void*)FALSE ? FALSE : TRUE);
	pipeDeviceStateSet(D3DRS_ZWRITEENABLE, s_classifyZWrite == (void*)FALSE ? FALSE : TRUE);
	// Replay saved PS c0-c1 through the rw writer (cache-coherent).
	if(s_classifySavedPSValid){
		RwD3D9SetPixelShaderConstant(0, &s_classifySavedPS[0], 1);
		RwD3D9SetPixelShaderConstant(1, &s_classifySavedPS[4], 1);
		s_classifySavedPSValid = false;
	}
	HRESULT hrRestore = d3d9device->SetRenderTarget(0, s_classifyOldRT);
	if(FAILED(hrRestore) && dbglog_throttle("pc_cls_rt_restore_fail"))
		dbglog("[PipeChain] classify restore SetRenderTarget failed hr=0x%08X", (unsigned)hrRestore);
	s_classifyOldRT->Release();
	s_classifyOldRT = NULL;
	// PERF: accumulate this mesh's classify draw + restore; DrawPipeChain
	// flushes the sum as one PERF line per frame.
	if(s_classifyPerfT0 > 0.0){
		s_classifyPerfMs += perfNow() - s_classifyPerfT0;
		s_classifyPerfT0 = 0.0;
		s_classifyPerfCount++;
	}
	// NOTE: caller re-sets its own pixel shader (Begin forced PipeChainShader).
}
