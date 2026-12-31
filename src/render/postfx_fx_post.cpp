// =============================================================================
// postfx_fx_post.cpp - late FX post passes split out of postfx.cpp:
// DrawBloom, DrawChromaticAberration, DrawFilmGrain and DrawFXAA3 (the block
// after FxPassToRT/FxFramePass/DrawSunShafts/DrawDOF, which live in
// postfx_fx_passes.cpp).
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition
// is byte-identical to the original (plus this header). Linkage edits in this
// step: none stripped - DrawBloom/DrawChromaticAberration/DrawFilmGrain stay
// declared in postfx.h and were already externals; DrawFXAA3 was an undeclared
// external in postfx.cpp and is declared in postfx_internal.h under the
// postfx_fx_post.cpp seam. Function-local statics (s_grainFrame,
// s_suppressLogged) move verbatim with their functions.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"
#include "postfx_receipts.h"
#include "postfx_temporal.h"

// Zero the freshly created A16B16G16R16F bloom mips before the first extract.
// FxEnsureBloomRTs() creates them un-cleared; any write that is skipped or
// faults on that first frame would otherwise let uninitialized HDR texels
// (Inf/NaN/large garbage) flow through BloomSafe's 16.0 cap into the
// composite -> tonemap. Runs only on the creation frame (bounded), saves and
// restores RT0/DS/viewport, and does not touch the rw cache.
static void FxClearBloomRTsOnCreate(IDirect3DDevice9 *dev, int mips)
{
	if(!dev || mips < 1)
		return;
	if(mips > FX_MAX_BLOOM_MIPS)
		mips = FX_MAX_BLOOM_MIPS;
	IDirect3DSurface9 *oldRT = NULL;
	if(FAILED(dev->GetRenderTarget(0, &oldRT)) || !oldRT)
		return;
	IDirect3DSurface9 *oldDS = NULL;
	dev->GetDepthStencilSurface(&oldDS);
	D3DVIEWPORT9 oldVP;
	dev->GetViewport(&oldVP);
	DWORD scissorTest = FALSE;
	const bool scissorWasOn =
		SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissorTest)) && scissorTest;
	if(scissorWasOn)
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	dev->SetDepthStencilSurface(NULL);
	bool clearedAny = false;
	for(int i = 0; i < mips; i++){
		IDirect3DSurface9 *surf = g_fxBloomSurf[i];
		if(!surf)
			continue;
		if(FAILED(dev->SetRenderTarget(0, surf)))
			continue;
		D3DVIEWPORT9 vp = { 0, 0, (DWORD)s_fxBloomW[i], (DWORD)s_fxBloomH[i], 0.0f, 1.0f };
		dev->SetViewport(&vp);
		dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(0, 0, 0, 0), 1.0f, 0);
		clearedAny = true;
	}
	if(scissorWasOn)
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, scissorTest);
	dev->SetViewport(&oldVP);
	dev->SetRenderTarget(0, oldRT);
	dev->SetDepthStencilSurface(oldDS);
	if(oldRT) oldRT->Release();
	if(oldDS) oldDS->Release();
	if(clearedAny && dbglog_throttle("bloom_clear"))
		dbglog("[FX] Bloom mips created: cleared %d mip(s) to 0", mips);
}

void DrawBloom(void)
{
	// [BloomInfo] receipt is emitted from ColourFilter_switch (below) so it
	// also reports frames where every FX toggle is off; see FxPostBloomInfoReceipt.

	FxLoadShaders();
	if(postfx_lf() || !config || !config->bloomEnable)
		return;
	if(!s_fx.bloomExtract || !s_fx.bloomDownsample || !s_fx.bloomUpsample || !s_fx.bloomComposite)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive) - gap frames must not run this pass for one frame
	// at cutscene subscene boundaries.
	if(!CPostEffects::pRasterFrontBuffer || IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!camRas)
		return;
	int w = camRas->width, h = camRas->height;
	if(w < 1 || h < 1)
		return;

	float threshold = (config->bloomThreshold > 0.0f) ? config->bloomThreshold : 1.0f;
	float intensity = (config->bloomIntensity > 0.0f) ? config->bloomIntensity : 0.8f;

	int mips = config->bloomQuality + 2;   // 0=2 mips .. 3=6 mips
	mips = max(2, min(FX_MAX_BLOOM_MIPS, mips));
	int hw = max(1, w / 2), hh = max(1, h / 2);
	// Skip mips whose footprint is down to a couple of texels: the upsample
	// chain smears them into a near-constant veil while each still costs a
	// full draw + RT switch. At 1080p the smallest mip of a 6-mip pyramid is
	// still 30x17, so nothing is dropped at the shipped resolution.
	while(mips > 2 && ((hw >> (mips - 1)) < 2 || (hh >> (mips - 1)) < 2))
		mips--;
	// A low composite intensity makes the widest mips sub-LSB contributions:
	// cap the pyramid there so quality stays visually identical.
	if(intensity < 0.1f && mips > 3)
		mips = 3;
	if(!FxEnsureBloomRTs(hw, hh, mips))
		return;
	// FxEnsureBloomRTs sets the per-frame creation flag on the create path only.
	// Clear the fresh float mips so no uninitialized HDR texel can reach the
	// composite (and the tonemap) if a chain pass is skipped on this frame.
	if(s_pfBloomMipsCreatedThisFrame)
		FxClearBloomRTsOnCreate(dev, mips);

	if(dbglog_throttle("fx"))
		dbglog("[FX] Bloom enable: mips=%d threshold=%.2f intensity=%.2f ps=%p/%p/%p/%p",
			mips, threshold, intensity, s_fx.bloomExtract, s_fx.bloomDownsample,
			s_fx.bloomUpsample, s_fx.bloomComposite);

	// Input clamp: never expand an already-saturated frame through the mip
	// pyramid - a white fade/cut or one huge bright source becomes exactly the
	// screen-sized soft halo this pass must not add. Fires only when THIS
	// frame's PostFX-entry sample exists (FxWhiteFrameDue cadence) and reads
	// fully white: p99 > 0.98 (the [WhiteFrame] contract) AND mean > 0.70 (the
	// whole frame is bright, not just a sky patch). No extra readback - the
	// sample was already taken at entry.
	if(FxPostEntryFrameIsWhite()){
		if(dbglog_throttle("bloom_clamp"))
			dbglog("[BloomInfo] input clamp: pre-bloom frame white (p99>0.98 mean>0.70) - bloom skipped this frame");
		return;
	}

	CPostEffects::UpdateFrontBuffer();   // s0 = current scene

	// Extract: scene -> mip0 (half-res). soft knee 0.5 + Karis anti-firefly
	// (the shader header owns the semantics).
	float extP[4] = { threshold, 0.5f, 1.0f, 1.0f / max((float)w, 1.0f) };
	RwD3D9SetPixelShaderConstant(0, extP, 1);
	FxPassToRT(g_fxBloomSurf[0], s_fxBloomW[0], s_fxBloomH[0], s_fx.bloomExtract,
		CPostEffects::pRasterFrontBuffer, NULL, NULL, false, "fx_bloom_extract");

	// Downsample chain: mip i-1 -> mip i (downsample mipLevel = i-1).
	for(int i = 1; i < mips; i++){
		float downP[4] = {
			(float)(i - 1), 1.0f,
			1.0f / max((float)s_fxBloomW[i - 1], 1.0f), 0.0f
		};
		RwD3D9SetPixelShaderConstant(0, downP, 1);
		FxPassToRT(g_fxBloomSurf[i], s_fxBloomW[i], s_fxBloomH[i], s_fx.bloomDownsample,
			NULL, g_fxBloomTex[i - 1], NULL, false, "fx_bloom_down");
	}

	// Upsample + additive accumulate, small -> large (ONE/ONE per the
	// Bloom_Upsample.hlsl contract: the accumulation is THIS lane's job).
	for(int i = mips - 1; i >= 1; i--){
		float upP[4] = {
			1.0f, 1.0f / max((float)s_fxBloomW[i], 1.0f), 0.0f, 0.0f
		};
		RwD3D9SetPixelShaderConstant(0, upP, 1);
		FxPassToRT(g_fxBloomSurf[i - 1], s_fxBloomW[i - 1], s_fxBloomH[i - 1], s_fx.bloomUpsample,
			NULL, g_fxBloomTex[i], NULL, true, "fx_bloom_up");
	}

	// Composite: scene + pyramid (mip0) -> camera raster. Additive blend
	// mode 0, saturation 1 (only intensity has a config key in this lane).
	float compP[4] = { intensity, 1.0f, 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(0, compP, 1);
	FxFramePass(s_fx.bloomComposite, g_fxBloomTex[0], NULL, false, "fx_bloom_composite");
}

// 4) Chromatic aberration - redOffset/blueOffset/radialFalloff/maxOffset/
//    softKnee have no config keys in this lane: neutral per-channel offsets
//    with a 2.5px radial cap.
void DrawChromaticAberration(void)
{
	FxLoadShaders();
	if(postfx_lf() || !config || config->caIntensity <= 0.0f || !s_fx.ca)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive) - gap frames must not run this pass for one frame
	// at cutscene subscene boundaries.
	if(!CPostEffects::pRasterFrontBuffer || IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;
	int w = 0, h = 0;
	GetScreenSize(&w, &h);
	if(w < 1 || h < 1)
		return;

	if(dbglog_throttle("fx"))
		dbglog("[FX] CA enable: intensity=%.3f ps=%p", config->caIntensity, s_fx.ca);

	CPostEffects::UpdateFrontBuffer();   // s0 = current scene

	// c0 = (intensity, radialFalloff, maxOffsetUV, aspect)
	//   maxOffsetUV: per-channel offset cap in UV units; the shader applies a
	//   raw-UV radial offset, so the worst-case screen-space magnitude is
	//   maxOffsetUV * max(w,h) pixels. Derived from the intended 2.5 px cap.
	//   Per-channel offsets therefore peak at caIntensity * 2.5 px and the
	//   pass is a bit-exact passthrough whenever intensity == 0.
	float caMaxOffsetUV = 2.5f / (float)(w > h ? w : h);
	float c0[4] = {
		config->caIntensity, 1.0f, caMaxOffsetUV,
		(float)w / max((float)h, 1.0f)
	};
	RwD3D9SetPixelShaderConstant(0, c0, 1);

	FxFramePass(s_fx.ca, NULL, NULL, false, "fx_ca");
}

// 5) Film grain - procedural IGN. The legacy grainFilter path
//    (CPostEffects::Grain / Grain_PS2) is untouched.
void DrawFilmGrain(void)
{
	// Self-gating master check (grainEnable, skygfx.h "0=disable film
	// grain"), the same master switch the legacy Grain_PS2 lane uses. FIRST
	// statement: no shader load, state save, texture bind or RT work happens
	// when the pass cannot contribute. The handle check stays below
	// FxLoadShaders(): s_fx.grain is populated by that one-shot lazy loader.
	if(postfx_lf() || !config || !config->grainEnable || config->grainIntensity <= 0.0f)
		return;
	FxLoadShaders();
	if(!s_fx.grain)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive) - gap frames must not run this pass for one frame
	// at cutscene subscene boundaries.
	if(!CPostEffects::pRasterFrontBuffer || IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;

	static unsigned int s_grainFrame = 0;
	s_grainFrame++;

	if(dbglog_throttle("fx"))
		dbglog("[FX] Grain enable: intensity=%.3f ps=%p", config->grainIntensity, s_fx.grain);

	CPostEffects::UpdateFrontBuffer();   // s0 = current scene

	float c0[4] = {
		config->grainIntensity,
		(float)(s_grainFrame % 1024),
		1.0f,   // luminanceScale (neutral)
		0.0f    // coloredGrain off
	};
	RwD3D9SetPixelShaderConstant(0, c0, 1);

	FxFramePass(s_fx.grain, NULL, NULL, false, "fx_grain");
	PostFX_ProbeCameraRaster("grain_fx");
}

// 6) FXAA3 (W7-3) - late AA slot (DrawFinalEffects), same slot family as
//    SMAA. Mutual exclusion: SMAA wins when both are enabled (logged once).
//    Ported from expIV postfx_newfx.cpp DrawFXAA3.
void DrawFXAA3(void)
{
	FxLoadShaders();
	if(postfx_lf() || !config || !config->fxaaEnable)
		return;
	if(config->smaaEnable && SMAA_Edge){
		static bool s_suppressLogged = false;
		if(!s_suppressLogged){
			s_suppressLogged = true;
			dbglog("[FX] FXAA3 suppressed: SMAA enabled (SMAA wins when both are on)");
		}
		return;
	}
	if(!s_fx.fxaa3)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive) - gap frames must not run this pass for one frame
	// at cutscene subscene boundaries.
	if(!CPostEffects::pRasterFrontBuffer || IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;
	int w = 0, h = 0;
	GetScreenSize(&w, &h);
	if(w < 1 || h < 1)
		return;

	if(dbglog_throttle("fx"))
		dbglog("[FX] FXAA3 enable: %dx%d ps=%p", w, h, s_fx.fxaa3);

	CPostEffects::UpdateFrontBuffer();   // s0 = current scene

	// c0.xy = inverse texel size of s0. The FxFramePass quad maps UV 0..1 over
	// the PADDED front buffer (colorfilterVerts), so the texel size must come
	// from that raster, not the camera: with a 2048² front buffer vs a
	// 1920x1080 camera, 1/screen would make the vertical taps ~1.9x too wide
	// (the same UV-space mismatch documented for SMAA above).
	RwRaster *fbRas = CPostEffects::pRasterFrontBuffer;
	int fw = fbRas && fbRas->width  > 0 ? fbRas->width  : w;
	int fh = fbRas && fbRas->height > 0 ? fbRas->height : h;
	float c0[4] = { 1.0f / max((float)fw, 1.0f), 1.0f / max((float)fh, 1.0f), 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(0, c0, 1);

	FxFramePass(s_fx.fxaa3, NULL, NULL, false, "fx_fxaa3");
	UFB_MarkCameraDirty(); // FXAA rendered into the camera raster
}
