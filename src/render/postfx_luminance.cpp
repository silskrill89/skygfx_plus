// =============================================================================
// postfx_luminance.cpp - frame-adaptive exposure: luminance measure/adapt
// targets, the luma pass, hysteretic/dt-normalized adaptation helpers and
// RunFrameExposure, split out of postfx.cpp.
//
// Pure code move out of postfx.cpp - no behaviour change: every definition is
// byte-identical to the original. Linkage edits in this step: `static` stripped
// from s_tonemapIdentityGrade, g_lumaMeasTex/Surf, g_lumaAdaptTexA/SurfA/TexB/
// SurfB, RenderLumaPass, AdaptDirection, HystereticAdaptSpeed,
// kAdaptDtNormalized, FxFrameDtSeconds, DtNormalizedAdaptSpeed and
// RunFrameExposure (declared in postfx_internal.h). g_lumaAdaptFlip and
// EnsureLuminanceTargets stay file-static in this TU.
//
// Audit changes: the measure pass sources the screen-sized camera raster with
// exact [0,1] UV when available (LuminanceReduce's fixed uv*8 tile grid then
// matches the sampled surface), always uses the explicit 8x8-spanning quad,
// emits a bounded [LumAudit] FP16 readback receipt, and resets hysteresis
// state on ReleaseLuminanceTargets. Target lifecycle: every created FP16 RT
// (measure=opaque black, adapt A/B=0.18) is cleared through the guarded clear,
// GetSurfaceLevel is checked and half-created pairs are rolled back, the luma
// pass disables/restores scissor alongside RT/viewport, and the audit
// readback unlocks its system surface on the fault path before release.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"	// guardedCreateRTTexture/guardedClearRTAndRestore/SetupFullscreenQuad/s_ffQuad
#include "postfx_internal.h"

// colourFilterEnable=0 bypass ownership (single owner: ColourFilter_Modern's
// tonemap pass). The bypass must skip the COLOUR FILTER, never the sRGB gamma
// encode: the pipes emit linear HDR and TonemapPass is the ONLY LinearToSRGB
// in the chain. Returning before it put the raw linear frame on screen —
// mid-tones land ~2x under their display value, so daylight exteriors render
// near-black while the HUD (already display-referred) stays bright.
// Set for exactly one ColourFilter_Modern call from the bypass path.
bool s_tonemapIdentityGrade = false;

// === DARKENING-DISABLE kill switch (docs/reports/darkening-disable.md) ======
// ONE switch for every scene-luminance-driven darkening path in normal
// gameplay (user directive 2027-01-01: "turn it off completely" while driving
// around Los Santos - the live log shows the zone ease flapping shelter <->
// exterior 12x in 57 s and [Contrast] range amt snapping 0.00 -> 0.98 in
// 364 ms at a garage exit). When true:
//   * postfx_colourfilter_modern.cpp: zone detection + cfZoneEase dwell/ramp,
//     the dark-zone latch, the shelter dampen (garageDampen 0.65x), the
//     asymmetric sceneLuma slew, the CPU eye-adapt ease state machine and the
//     frame-adaptive (auto=1) exposure path are all unreachable;
//   * this file: HystereticAdaptSpeed / DtNormalizedAdaptSpeed /
//     ComputeCEAdaptSpeeds / RunFrameExposure are no-ops, so the 8x8 measure +
//     1x1 adapt passes never run and no [LumAudit]/[Tonemap] dt-adapt receipt
//     fires;
//   * the contrast levels-stretch is the HLSL mirror kTonemapRangeKill
//     (shaders/include/Tonemap.hlsli) - flip both together.
// Set to false and the exact previous code paths run again (the full design is
// kept in docs/reports/darkening-disable.md for a future re-enable).
extern const bool kSceneAdaptKillSwitch = true;


// --- Unified tonemap: frame-adaptive exposure resources ---
// 8x8 luminance measure target + two 1x1 temporal eye-adaptation targets.
// Allocated lazily, released in ReleaseDefaultPoolResources().
IDirect3DTexture9 *g_lumaMeasTex = NULL;
IDirect3DSurface9 *g_lumaMeasSurf = NULL;
IDirect3DTexture9 *g_lumaAdaptTexA = NULL;
IDirect3DSurface9 *g_lumaAdaptSurfA = NULL;
IDirect3DTexture9 *g_lumaAdaptTexB = NULL;
IDirect3DSurface9 *g_lumaAdaptSurfB = NULL;
static int g_lumaAdaptFlip = 0;   // 0 = current A (prev B), 1 = current B (prev A)

// Hysteresis state for AdaptDirection (file scope so ReleaseLuminanceTargets
// can clear it on device reset / mode switch: the pair is re-seeded at 0.18
// there, a stale direction reference from the previous device would mis-gate
// the dark half-rate rule on the first new frames).
static float s_adaptRef = 0.0f;
static int   s_adaptDir = 0;
// One-shot [LumAudit] creation receipt (reset on release so a post-reset
// recreation reports again).
static bool  s_lumaReadyLogged = false;

// FP16 decode shared with postfx_fx_helpers.cpp (FxPostHalfToFloat).
extern float FxPostHalfToFloat(unsigned short h);

// --- [LumAudit] bounded FP16 readback ---------------------------------------
// Reads a small FP16 surface (8x8 measure or 1x1 adapt, both <= 8x8) to the
// system pool once per dbglog_throttle window and reports .r statistics.
// POD-only body so it can hold __try; returns false on any fault/failure.
struct LumAuditStats {
	float minv, maxv, mean;
	int count, zero, bad;
};
static bool LumAuditReadback(IDirect3DSurface9 *src, LumAuditStats *out)
{
	if(out){
		out->minv = out->maxv = out->mean = 0.0f;
		out->count = out->zero = out->bad = 0;
	}
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !src || !out)
		return false;
	IDirect3DSurface9 *volatile sys = NULL;
	bool ok = false;
	bool locked = false;
	float mn = 0.0f, mx = 0.0f, sum = 0.0f;
	int cnt = 0, zero = 0, bad = 0;
	__try {
		D3DSURFACE_DESC desc;
		if(FAILED(src->GetDesc(&desc)) || desc.Width < 1 || desc.Height < 1)
			__leave;
		if(desc.Width > 16 || desc.Height > 16)   // bounded readback (8x8 max)
			__leave;
		if(desc.Format != D3DFMT_A16B16G16R16F)
			__leave;
		IDirect3DSurface9 *cap = NULL;
		HRESULT hrCap = dev->CreateOffscreenPlainSurface(desc.Width, desc.Height,
			desc.Format, D3DPOOL_SYSTEMMEM, &cap, NULL);
		if(FAILED(hrCap) || !cap){
			// A failed create can still hand back a non-NULL pointer on some
			// drivers; release it here instead of stranding the AddRef (sys
			// is only assigned after this point, so the tail release would
			// never see it).
			if(cap) cap->Release();
			__leave;
		}
		sys = cap;
		if(FAILED(dev->GetRenderTargetData(src, sys)))
			__leave;
		D3DLOCKED_RECT lr;
		HRESULT hrLock = sys->LockRect(&lr, NULL, D3DLOCK_READONLY);
		if(FAILED(hrLock))
			__leave;
		// Lock succeeded: mark locked BEFORE the pBits check so a NULL pBits
		// still takes the UnlockRect path below (otherwise the system
		// surface stays locked and the next DEFAULT-pool Reset can fail).
		locked = true;
		if(!lr.pBits)
			__leave;
		for(DWORD y = 0; y < desc.Height; y++){
			const unsigned short *row = (const unsigned short*)((const BYTE*)lr.pBits + (size_t)y * lr.Pitch);
			for(DWORD x = 0; x < desc.Width; x++){
				float v = FxPostHalfToFloat(row[x * 4 + 0]);   // .r
				if(!(v == v) || !(v > -3.0e38f) || !(v < 3.0e38f)){
					bad++;
					continue;
				}
				if(cnt == 0 || v < mn) mn = v;
				if(cnt == 0 || v > mx) mx = v;
				sum += v;
				cnt++;
				if(v <= 1e-6f) zero++;
			}
		}
		if(cnt > 0){
			out->minv = mn; out->maxv = mx; out->mean = sum / (float)cnt;
			out->count = cnt; out->zero = zero; out->bad = bad;
			ok = true;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = false;
	}
	// Unlock on EVERY path (including a fault inside the scan loop): a surface
	// released while still locked leaks the lock and can make the next
	// D3DPOOL_DEFAULT reset fail. sys is only non-NULL after a successful
	// create; the unlock itself is SEH-contained.
	if(sys){
		if(locked){
			__try { sys->UnlockRect(); } __except(EXCEPTION_EXECUTE_HANDLER) {}
		}
		sys->Release();
	}
	return ok;
}

// Drop one luminance target pair (surface first: it holds the texture's ref).
static void DropLumaPair(IDirect3DSurface9 **surf, IDirect3DTexture9 **tex)
{
	if(surf && *surf){ (*surf)->Release(); *surf = NULL; }
	if(tex && *tex){ (*tex)->Release(); *tex = NULL; }
}

// Create one luminance RT + its level-0 surface and clear it to `clearColor`.
// A freshly created D3DPOOL_DEFAULT FP16 RT holds UNDEFINED contents (NaN /
// huge values): every target is cleared here at creation, through the guarded
// clear (saves/restores RT, depth-stencil, viewport, scissor). On any failure
// the half-created pair is dropped, so the next Ensure retries cleanly instead
// of latching a NULL surface behind a non-NULL texture.
// Returns 1 created+cleared, 0 failed.
static int CreateLumaTarget(IDirect3DDevice9 *dev, IDirect3DTexture9 **texOut,
                            IDirect3DSurface9 **surfOut, UINT w, UINT h,
                            D3DCOLOR clearColor, const char *tag, const char *clearTag)
{
	if(!dev || !texOut || !surfOut)
		return 0;
	DropLumaPair(surfOut, texOut);
	IDirect3DTexture9 *tex = guardedCreateRTTexture(dev, w, h, D3DFMT_A16B16G16R16F, tag);
	if(!tex){
		dbglog("[Tonemap] %s create FAILED", tag);
		return 0;
	}
	IDirect3DSurface9 *surf = NULL;
	HRESULT hr = tex->GetSurfaceLevel(0, &surf);
	if(FAILED(hr) || !surf){
		dbglog("[Tonemap] %s GetSurfaceLevel FAILED hr=0x%08X", tag, (unsigned)hr);
		if(surf) surf->Release();
		tex->Release();
		return 0;
	}
	*texOut = tex;
	*surfOut = surf;
	guardedClearRTAndRestore(dev, surf, (int)w, (int)h, clearColor, clearTag);
	return 1;
}

// Lazily allocate the luminance measure/adapt targets. Returns true if ready.
static bool EnsureLuminanceTargets(void)
{
	// Ready only when BOTH the texture and its surface exist for all three
	// targets: a texture without a surface cannot be bound as the pass
	// destination, so treating it as ready would fail every frame forever.
	if(g_lumaMeasTex && g_lumaMeasSurf && g_lumaAdaptTexA && g_lumaAdaptSurfA
	   && g_lumaAdaptTexB && g_lumaAdaptSurfB)
		return true;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !luminanceReducePS || !luminanceAdaptPS)
		return false;

	// A16B16G16R16F is a linear floating-point target (no sRGB decode).
	// Measure target: cleared to opaque black at creation so the first
	// sampling of the 8x8 FP16 target can never read undefined NaN/garbage
	// (the adapt pass reads it as `measured` on its first run; a faulted
	// reduce draw must leave a defined value behind, not uninitialised bits).
	if(!g_lumaMeasTex || !g_lumaMeasSurf){
		if(!CreateLumaTarget(dev, &g_lumaMeasTex, &g_lumaMeasSurf, 8, 8,
			D3DCOLOR_ARGB(255, 0, 0, 0), "luma_measure", "luma_measure_clear"))
			return false;
	}
	// Dark-frame fix: a freshly created FP16 RT has UNDEFINED content. The
	// adapt pass reads the OTHER 1x1 target as `prev` on its first run —
	// undefined FP16 can be NaN or a huge value. NaN propagates through
	// `prev + s*(measured-prev)` into the adapted luminance, and TonemapPass's
	// `key/lum` then yields NaN exposure -> saturate(NaN) = 0 -> BLACK frame
	// that persists via the ping-pong. A huge prev decays only slowly
	// (adaptSpeed 0.12/frame) -> long dark window. Clear both adapt targets
	// to a sane mid-grey luminance (~0.18) at creation so adaptation always
	// starts from a valid state (LuminanceAdapt's prev<=0 first-frame branch
	// then never sees garbage either).
	if(!g_lumaAdaptTexA || !g_lumaAdaptSurfA){
		// 46/255 ~= 0.18 linear luminance — plausible indoor scene key
		if(!CreateLumaTarget(dev, &g_lumaAdaptTexA, &g_lumaAdaptSurfA, 1, 1,
			D3DCOLOR_ARGB(0, 46, 46, 46), "luma_adapt_a", "luma_adapt_a"))
			return false;
	}
	if(!g_lumaAdaptTexB || !g_lumaAdaptSurfB){
		if(!CreateLumaTarget(dev, &g_lumaAdaptTexB, &g_lumaAdaptSurfB, 1, 1,
			D3DCOLOR_ARGB(0, 46, 46, 46), "luma_adapt_b", "luma_adapt_b"))
			return false;
	}
	if(!s_lumaReadyLogged){
		s_lumaReadyLogged = true;
		dbglog("[LumAudit] targets ready: measure 8x8 cleared black, adapt A/B 1x1 cleared 0.18 (flip=%d)",
			g_lumaAdaptFlip);
	}
	return true;
}

// Render one fullscreen pass into a raw D3D9 target using a scene raster or an
// explicit stage-0 texture. Mirrors the proven DrawNormalBuffer idiom.
// `verts` selects the quad: colorfilterVerts (2048² quad, correct when
// sampling the padded front buffer across its full UV range) or a caller
// built quad (e.g. the valid-sub-rect luma measure quad).
// Returns true only when the draw was actually dispatched without a fault:
// the adapt history ping-pong must not rotate on a skipped write (see
// RunFrameExposure), so every early-out/fault reports false.
bool RenderLumaPass(IDirect3DSurface9 *dst, int w, int h,
                           void *ps, RwRaster *sceneRaster, IDirect3DTexture9 *tex0,
                           RwIm2DVertex *verts)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !dst || !ps)
		return false;
	FxAssertRTSize(dst, w, h, "luma_pass");

	IDirect3DSurface9 *oldRT = NULL;
	IDirect3DSurface9 *oldDS = NULL;
	D3DVIEWPORT9 oldVP;
	bool haveVP = false;
	// The RT save is checked: it is the only value the restore below can put
	// back. If it fails, skip the pass instead of binding `dst` and later
	// having to restore NULL (never bind NULL).
	HRESULT hrGetRT = dev->GetRenderTarget(0, &oldRT);
	dev->GetDepthStencilSurface(&oldDS);
	if(SUCCEEDED(dev->GetViewport(&oldVP)))
		haveVP = true;
	if(FAILED(hrGetRT) || !oldRT){
		if(dbglog_throttle("luma_rt_get_fail"))
			dbglog("[Tonemap] luma pass: GetRenderTarget failed hr=0x%08X - pass skipped", (unsigned)hrGetRT);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return false;
	}

	// Checked bind: on failure the old target stays bound and the luma draw
	// would write into the scene RT. Report false so the caller does not
	// rotate the adapt ping-pong on a skipped write.
	HRESULT hrRT = dev->SetRenderTarget(0, dst);
	if(FAILED(hrRT)){
		if(dbglog_throttle("luma_rt_fail"))
			dbglog("[Tonemap] luma pass: SetRenderTarget failed hr=0x%08X - pass skipped", (unsigned)hrRT);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return false;
	}
	dev->SetDepthStencilSurface(NULL);
	// Save + disable scissor: Clear/Im2D writes on the raw RT are clipped to
	// the scissor rect when D3DRS_SCISSORTESTENABLE is on, so a stale rect
	// would leave part of the 8x8 measure (or 1x1 adapt) target unwritten
	// (undefined FP16 on the first frame). Restored raw after the RT restore.
	DWORD oldScissorEnable = FALSE;
	bool haveScissorEnable = false;
	RECT oldScissorRect;
	bool haveScissorRect = false;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &oldScissorEnable)))
		haveScissorEnable = true;
	if(SUCCEEDED(dev->GetScissorRect(&oldScissorRect)))
		haveScissorRect = true;
	dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	D3DVIEWPORT9 vp = { 0, 0, (DWORD)w, (DWORD)h, 0.0f, 1.0f };
	dev->SetViewport(&vp);

	// Raw sampler-state save for stage 0: the tex0 path raw-writes the s0
	// address/filter tuple with no rw twin; restore the entry values at the
	// end so the next pass does not inherit CLAMP/LINEAR.
	DWORD s0AddrU = 0, s0AddrV = 0, s0Min = 0, s0Mag = 0;
	bool s0SamplerSaved = false;
	if(sceneRaster){
		// Stage-0 bind through the RW cache with a forced NULL -> raster
		// transition (same doctrine as FxPassToRT). The graded frame raster
		// is usually already in L1 + applied[] from the colour-filter pass,
		// so a direct RwRenderStateSet would be a value no-op; the old raw
		// SetTexture(0, NULL) then left stage 0 UNBOUND on the device and the
		// reduce pass measured all zeros (black frame once auto-exposure was
		// enabled). Commit NULL first so the raster set below is a real
		// transition and survives the pre-draw cache flush.
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		_rwD3D9RenderStateFlushCache();
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)sceneRaster);
	} else if(tex0){
		// Raw bind below: commit the cached stage-0 state first so a pending
		// cache flush cannot rebind an old raster over tex0.
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		_rwD3D9RenderStateFlushCache();
		s0SamplerSaved =
			SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_ADDRESSU, &s0AddrU)) &&
			SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_ADDRESSV, &s0AddrV)) &&
			SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &s0Mag)) &&
			SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MINFILTER, &s0Min));
		dev->SetTexture(0, tex0);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	}

	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

	// SEH-guarded choke-point (pipelinecommon.cpp): a fault in the Im2D
	// dispatch is contained here and overrideIm2dPixelShader is reset on
	// every exit, so the RT/viewport restore below still runs.
	bool ok = guardedIm2DRender(ps, rwPRIMTYPETRILIST, verts, 4, colorfilterIndices, 6, "luma_pass");

	CPostEffects::ImmediateModeRenderStatesReStore();

	// Raw SetTexture bypasses RW's render-state cache; explicitly clear the cached
	// texture-raster too so the next pass reliably rebinds stage 0 (otherwise the
	// tonemap pass samples a NULL stage 0 and the whole frame goes black).
	dev->SetTexture(0, NULL);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);

	// Restore order: SetRenderTarget resets viewport/scissor state for the
	// new target, so restore the RT first, then depth-stencil, scissor and
	// viewport. Restore checked: oldRT is guaranteed non-NULL (checked save
	// above), so this never binds NULL; a failed restore leaves `dst` bound,
	// which the next pass rebinds anyway.
	HRESULT hrRestore = dev->SetRenderTarget(0, oldRT);
	if(FAILED(hrRestore) && dbglog_throttle("luma_restore_fail"))
		dbglog("[Tonemap] luma pass: restore SetRenderTarget failed hr=0x%08X", (unsigned)hrRestore);
	dev->SetDepthStencilSurface(oldDS);
	if(haveScissorRect)
		dev->SetScissorRect(&oldScissorRect);
	if(haveScissorEnable)
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, oldScissorEnable);
	if(haveVP)
		dev->SetViewport(&oldVP);
	if(oldRT) oldRT->Release();
	if(oldDS) oldDS->Release();
	if(s0SamplerSaved){
		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, s0AddrU);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, s0AddrV);
		dev->SetSamplerState(0, D3DSAMP_MAGFILTER, s0Mag);
		dev->SetSamplerState(0, D3DSAMP_MINFILTER, s0Min);
	}
	return ok;
}

// --- Hysteretic rate limit for the A/B eye-adaptation pair -----------------
// The measure->adapt chain is a double-buffered EMA: the two 1x1 targets swap
// roles every frame (A reads B, then B reads A), so the tonemap always samples
// the target written THIS frame from the one written LAST frame. With a plain
// symmetric EMA the pair tracks an alternating measurement at full amplitude
// every frame (the observed A/B ping-pong), and a wobble of the exposure
// estimate around one value flips the direction of travel every frame.
// Rate-limit it with hysteresis:
//   * deadband: the estimate must move more than 2% before the direction
//     flips, so a wobble around one value cannot alternate the pair;
//   * asymmetry (R1-A sign fix, docs/reports/re5-r1-decision.md §1 Defect B):
//     direction semantics are +1 estimate rising = image BRIGHTENING = DARK
//     adaptation, -1 estimate falling = image DIMMING = LIGHT adaptation.
//     DARK runs at half speed (kAdaptDarkScale), LIGHT at full speed -
//     RE5-style "few moments" to dim, "a few seconds" to brighten. The
//     pre-R1-A build had this sign REVERSED (it halved the LIGHT branch),
//     which is why every scale test below now reads `dir > 0` / `< 0` with
//     dark on the positive side.
// Direction of travel for the deadband: +1 brightening, -1 darkening, 0 = seed.
// Shared by both speed models below, so the hysteresis state advances exactly
// once per frame whichever path runs.
int AdaptDirection(float exposureEstimate)
{
	// The reference is the previous ADAPTED value, not last frame's estimate:
	// it is re-anchored only when the estimate leaves the deadband. With a
	// per-frame reference the deadband was a per-frame delta - a smooth
	// multi-frame ramp below 2%/frame never flipped s_adaptDir, so the
	// dark-adaptation half-speed cap could stay from an old direction (or
	// never engage at all).
	if(exposureEstimate > 0.0f){
		if(s_adaptRef <= 1e-3f)
			s_adaptRef = exposureEstimate; // seed on the first valid estimate
		float rel = exposureEstimate / s_adaptRef - 1.0f;
		if(rel > 0.02f){
			s_adaptDir = 1;
			s_adaptRef = exposureEstimate; // commit: the next deadband starts here
		}else if(rel < -0.02f){
			s_adaptDir = -1;
			s_adaptRef = exposureEstimate;
		}
		// Inside the deadband: keep the previous direction (hysteresis).
	}
	return s_adaptDir;
}

// Returns the adapt speed to use for THIS frame's adapt pass.
float HystereticAdaptSpeed(float adaptSpeed, float exposureEstimate)
{
	if(kSceneAdaptKillSwitch)
		return 0.0f;	// DARKENING-DISABLE: eye-adapt speed path is dead
	float speed = max(0.01f, min(1.0f, adaptSpeed));
	// dir > 0 = estimate rising = image brightening = DARK adaptation -> slow.
	// (R1-A: was `dir < 0`, i.e. it halved the LIGHT direction - reversed.)
	if(AdaptDirection(exposureEstimate) > 0)
		speed *= 0.5f;
	return speed;
}

// --- dt-normalized asymmetric adaptation (CE/Atom model) -------------------
// CE: adapted += (cur - adapted) * (1 - exp(-speed*dt)), separate eye and
// range speeds, snap on camera cuts (HDRPostProcess.cfx:239-258,
// AutoExposure.cpp:165-171; defaults r_HDREyeAdaptationSpeed = 1.0,
// r_HDRRangeAdaptationSpeed = 4.0). Atom: goalLog2 = clamp(log2(avg/0.18)),
// prevLog2 = -log2(max(1e-8, prevExposure)), diff = goal - prev,
// speed = diff > 0 ? speedUp : speedDown, dt = clamp(time - prevTime, 0, 1),
// newLog2 = prev + diff*dt*speed, exposure = 2^-newLog2 (EyeAdaptation.azsl:
// 63-87).
//
// Our adapt pass is a linear EMA in the shader (LuminanceAdapt.hlsl:
// prev + s*(measured - prev)), so the dt-correct form of the SAME filter is
//     s_eff = 1 - exp(-rate * dt)
// - one exponential on the CPU, no shader change, same fixed point. The
// per-second rate is derived from the existing per-frame tuning so nothing is
// re-tuned:
//     rate = -ln(1 - s) * kAdaptRefFps
// At the reference 60 fps this reproduces s exactly (1 - exp(ln(1-s)) == s),
// so the 60 fps look is unchanged; at any other rate the old code adapted
// frame-rate-dependently (a 30 fps frame adapted half as fast per second as a
// 60 fps one) and this removes that.
//
// Asymmetry: the DARK direction (dir > 0, estimate rising = image brightening)
// keeps the existing half-rate rule (the eye dark-adapts slower than it
// light-adapts; CE splits eye/range speeds for the same reason), applied to
// the per-second RATE instead of the per-frame step. R1-A: the pre-fix build
// scaled dir < 0 (the LIGHT direction) instead - reversed.
//
// Gate: kAdaptDtNormalized. When false, or when dt is unavailable
// (FxFrameDtSeconds returns 0: paused / first frame / bad timer), the legacy
// per-frame HystereticAdaptSpeed path runs unchanged - same call, same
// arguments, same deadband state - so the output is bit-identical.
const bool  kAdaptDtNormalized = true;
static const float kAdaptRefFps      = 60.0f; // fps the per-frame speed is tuned at
static const float kAdaptDarkScale   = 0.5f;  // DARK direction (dir > 0) = half rate (RE5, R1-A sign fix)
// EYE-ADAPTATION DESIGN: LIGHT direction = effectively instant (design band
// 8-10/s). Boost of the derived eyeRate (1.0/s at the default config) with a
// hard cap so a raised tonemapAdaptSpeed slider cannot unbound it. DARK keeps
// kAdaptDarkScale (0.5/s at the default = design band 0.5-1.0/s).
static const float kAdaptLightBoost = 8.0f;
static const float kAdaptLightMax   = 10.0f;

// Frame dt in seconds from the game timer, 0 when unavailable.
// CTimer::ms_fTimeStep is the frame step in milliseconds (50 = the 20 Hz
// default step, 0 while paused; rw/gta.h), clamped into Atom's [0, 1] window.
// NaN/negative/zero is reported as "unavailable" so the legacy path runs.
float FxFrameDtSeconds(void)
{
	float ms = CTimer__ms_fTimeStep;
	if(!(ms > 0.0f))
		return 0.0f;
	return min(ms * 0.001f, 1.0f);
}

float DtNormalizedAdaptSpeed(float adaptSpeed, float exposureEstimate, float dtSec)
{
	if(kSceneAdaptKillSwitch)
		return 0.0f;	// DARKENING-DISABLE: eye-adapt speed path is dead
	int dir = AdaptDirection(exposureEstimate);
	// s == 1 would make ln(0) = -inf: cap at 0.99 (the legacy clamp's 1.0 is
	// an instant-snap EMA; 0.99 is the same snap to within 1%).
	float s = max(0.01f, min(0.99f, adaptSpeed));
	float rate = -logf(1.0f - s) * kAdaptRefFps;   // per-second rate, 60 fps tuning
	if(dir > 0)
		rate *= kAdaptDarkScale;                  // dir>0 = brightening = DARK adaptation = slower (R1-A)
	float speed = 1.0f - expf(-rate * max(dtSec, 0.0f));
	speed = max(0.0f, min(1.0f, speed));
	if(dbglog_throttle("adapt_dt"))
		dbglog("[Tonemap] dt-adapt: dt=%.4fs base=%.3f -> frame speed=%.4f (dir=%d rate=%.2f/s)",
			dtSec, adaptSpeed, speed, dir, rate);
	return speed;
}

// CE 3.8.6 eye adaptation (HDRPostProcess.cfx HDRCalculateAdaptedLumPS):
//   ElapsedTime.y = 1-exp(-eyeSpeed*dt), ElapsedTime.z = 1-exp(-rangeSpeed*dt)
//   defaults: r_HDREyeAdaptationSpeed=1.0, r_HDRRangeAdaptationSpeed=4.0
// We map tonemapAdaptSpeed (config default 0.12) -> CE eyeRate 1.0/s so the
// existing knob keeps its meaning; rangeRate = eyeRate * 4.0 (CE ratio).
// Dark adaptation keeps the existing half-rate stabilizer on eyeRate.
// EYE-ADAPTATION DESIGN (docs/reports/aces20-official-alignment.md): the
// LIGHT direction is now ~INSTANT (eyeRate * kAdaptLightBoost, capped at
// kAdaptLightMax -> 8.0/s at the default config, design band 8-10/s) while
// the DARK direction stays slow (eyeRate * kAdaptDarkScale = 0.5/s at the
// default, design band 0.5-1.0/s) - classic light/dark asymmetry: leaving a
// dark space brightens immediately, entering one fades over ~2-3 s. Both
// constants print in the existing [Tonemap] dt-adapt CE receipt (format
// unchanged). Only the auto=1 path runs this (tonemapAutoExposure=0 default
// never calls it).
void ComputeCEAdaptSpeeds(float adaptSpeed, float exposureEstimate, float dtSec,
                          float *outEye, float *outRange)
{
	float eye = 0.0f, range = 0.0f;
	if(kSceneAdaptKillSwitch){
		// DARKENING-DISABLE: frame-adaptive eye adaptation is OFF - no rates,
		// no [Tonemap] dt-adapt CE receipt (log proves nothing fires).
		if(outEye) *outEye = 0.0f;
		if(outRange) *outRange = 0.0f;
		return;
	}
	float dt = max(dtSec, 0.0f);
	if(dt > 0.0f){
		int dir = AdaptDirection(exposureEstimate);
		float eyeRate = max(0.01f, adaptSpeed) * (1.0f / 0.12f); // 0.12 -> 1.0/s (CE default)
		float rangeRate = eyeRate * 4.0f;                          // CE default rangeSpeed=4.0
		// RE5 rate pair for the receipt: LIGHT (image dimming, dir<0) is now
		// near-instant (boost + cap above); DARK (image brightening, dir>0)
		// keeps eyeRate*kAdaptDarkScale = the slow half-rate.
		float lightRate = min(eyeRate * kAdaptLightBoost, kAdaptLightMax);
		float darkRate  = eyeRate * kAdaptDarkScale;
		eyeRate = (dir > 0) ? darkRate : lightRate;
		eye = 1.0f - expf(-eyeRate * dt);
		range = 1.0f - expf(-rangeRate * dt);
		eye = max(0.0f, min(1.0f, eye));
		range = max(0.0f, min(1.0f, range));
		if(dbglog_throttle("adapt_dt_ce"))
			dbglog("[Tonemap] dt-adapt CE: dt=%.4fs cfg=%.3f lightRate=%.2f/s darkRate=%.2f/s rangeRate=%.2f/s -> eye=%.4f range=%.4f dir=%d",
				dt, adaptSpeed, lightRate, darkRate, rangeRate, eye, range, dir);
	}else{
		// No dt (paused/first frame/bad timer): legacy per-frame hysteretic speed.
		float s = HystereticAdaptSpeed(adaptSpeed, exposureEstimate);
		eye = s;
		range = s;
	}
	if(outEye) *outEye = eye;
	if(outRange) *outRange = range;
}

// Measure the current graded frame, run temporal eye adaptation, and return the
// adapt texture to bind on the tonemap pass (or NULL on failure).
// eyeSpeed/rangeSpeed are dt-normalized factors [0,1] (CE: 1-exp(-rate*dt)).
IDirect3DTexture9 *RunFrameExposure(float eyeSpeed, float rangeSpeed)
{
	if(kSceneAdaptKillSwitch)
		return NULL;	// DARKENING-DISABLE: no measure/adapt pass, no [LumAudit]
	if(!EnsureLuminanceTargets())
		return NULL;

	// Defence in depth: the shader saturates c0.x/y and the config loader clamps
	// it to [0.01..1.0], but a speed > 1 would make the EMA overshoot
	// (prev + s*(measured-prev) with s>1 alternates around the measurement),
	// so the CPU-side value is clamped here too. s in [0,1] is a stable
	// first-order low-pass and cannot oscillate.
	eyeSpeed = max(0.0f, min(1.0f, eyeSpeed));
	rangeSpeed = max(0.0f, min(1.0f, rangeSpeed));
	if(!(rangeSpeed > 0.0f))
		rangeSpeed = eyeSpeed;

	// 1) Full-res graded frame -> 8x8 luminance measure.
	// Source selection: LuminanceReduce quantises its TILE grid on
	// uv*8 over the FULL [0,1] sampler UV (tileCentre=(floor(uv*8)+.5)/8),
	// so the UV handed to it must span exactly the sampled surface. Two cases:
	//   (a) camera raster, screen-sized: the graded frame lives here (pass 1
	//       draws into RT0 == camera raster, UpdateFrontBuffer just copies it),
	//       UV 0..1 is content-exact -> every 8x8 tile centre lands in content.
	//   (b) padded pRasterFrontBuffer fallback: valid content is the
	//       (screenW/fbW, screenH/fbH) sub-rect, so UV must be scaled down.
	//       NOTE: the reduce shader's fixed tile grid then no longer matches
	//       the sub-rect (last row/col of the 8x8 grid drift into the pad);
	//       accepted only as fallback when no screen-sized camera raster is
	//       available. The measure quad is ALWAYS the explicit 8x8-spanning
	//       quad: colorfilterVerts is a 2048x2048 quad, so in an 8x8 viewport
	//       it only exposes UV 0..8/2048 and every texel would sample one
	//       corner tile.
	RwIm2DVertex lumaQuad[4];
	int lumaScrW = 0, lumaScrH = 0;
	bool haveScreen = GetScreenSize(&lumaScrW, &lumaScrH) && lumaScrW > 0 && lumaScrH > 0;
	RwRaster *lumaFB = CPostEffects::pRasterFrontBuffer;
	RwRaster *lumaCam = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	bool useCam = haveScreen && lumaCam &&
	              lumaCam->width == lumaScrW && lumaCam->height == lumaScrH;
	RwRaster *measureRaster = useCam ? lumaCam : lumaFB;
	float uMax = 1.0f, vMax = 1.0f;
	if(!useCam && haveScreen && lumaFB && lumaFB->width > 0 && lumaFB->height > 0){
		uMax = min(1.0f, (float)lumaScrW / max((float)lumaFB->width, 1.0f));
		vMax = min(1.0f, (float)lumaScrH / max((float)lumaFB->height, 1.0f));
	}
	if(!measureRaster){
		if(dbglog_throttle("lum_no_src"))
			dbglog("[LumAudit] measure skipped: no source raster (cam=%p fb=%p)", (void*)lumaCam, (void*)lumaFB);
		return NULL;
	}
	{
		static const float lpx[4] = { 0.0f, 0.0f, 8.0f, 8.0f };
		static const float lpy[4] = { 0.0f, 8.0f, 8.0f, 0.0f };
		static const float luu[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
		static const float lvv[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
		for(int i = 0; i < 4; i++){
			RwIm2DVertex *v = &lumaQuad[i];
			v->x = lpx[i];
			v->y = lpy[i];
			v->z = 0.0f;
			v->rhw = 1.0f;
			v->u = luu[i] * uMax;
			v->v = lvv[i] * vMax;
			RwIm2DVertexSetIntRGBA(v, 255, 255, 255, 255);
		}
	}
	if(!RenderLumaPass(g_lumaMeasSurf, 8, 8, luminanceReducePS,
	                   measureRaster, NULL, lumaQuad)){
		// Measurement skipped/faulted: the 8x8 target still holds its previous
		// content. Do NOT run the adapt pass on that stale measurement and do
		// NOT rotate the history pair - the ping-pong stays exactly as the last
		// successful write left it, so the next frame retries deterministically.
		return NULL;
	}

	// 2) 8x8 measure + previous 1x1 -> current 1x1 eye adaptation
	IDirect3DTexture9 *curTex  = g_lumaAdaptFlip ? g_lumaAdaptTexB : g_lumaAdaptTexA;
	IDirect3DSurface9 *curSurf = g_lumaAdaptFlip ? g_lumaAdaptSurfB : g_lumaAdaptSurfA;
	IDirect3DTexture9 *prevTex = g_lumaAdaptFlip ? g_lumaAdaptTexA : g_lumaAdaptTexB;
	IDirect3DSurface9 *prevSurf = g_lumaAdaptFlip ? g_lumaAdaptSurfA : g_lumaAdaptSurfB;

	IDirect3DDevice9 *dev = d3d9device;
	// Save the shared state this adapt step raw-writes: sampler stage 1
	// (U/V clamp, no rw twin), texture stages 0/1 and PS c0. The tonemap pass
	// that follows must see the entry state, not the luma inputs.
	DWORD s1AddrU = 0, s1AddrV = 0;
	bool s1SamplerSaved = false;
	float savedC0[4];
	bool savedC0Valid = false;
	if(dev){
		s1SamplerSaved =
			SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_ADDRESSU, &s1AddrU)) &&
			SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_ADDRESSV, &s1AddrV));
		savedC0Valid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedC0, 1));
		dev->SetTexture(0, g_lumaMeasTex);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetTexture(1, prevTex);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	}
	// c0 = { eyeAdaptSpeed, rangeAdaptSpeed, 0, 0 } (CE: ElapsedTime.yyzz)
	float adaptP[4] = { eyeSpeed, rangeSpeed, 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(0, adaptP, 1);

	// 1x1 viewport, so the quad must span exactly 1x1: colorfilterVerts cover
	// 2048x2048 and only their top-left corner is visible here. LuminanceAdapt
	// ignores the interpolated UV, so the adapted value is unchanged.
	SetupFullscreenQuad(1.0f, 1.0f);
	bool adapted = RenderLumaPass(curSurf, 1, 1, luminanceAdaptPS, NULL, g_lumaMeasTex, s_ffQuad);
	if(dev) dev->SetTexture(1, NULL);
	if(savedC0Valid)
		RwD3D9SetPixelShaderConstant(0, savedC0, 1);
	if(dev && s1SamplerSaved){
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, s1AddrU);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, s1AddrV);
	}

	// Validity key: the pair only advances on a confirmed write. A skipped or
	// faulted adapt draw leaves curSurf holding a value from two frames ago;
	// returning it would feed stale luminance to the tonemap AND make the next
	// frame read it as `prev` (history desync). Keeping the pair untouched
	// means the next frame writes the same target and reads the same prev -
	// one read target, one write target, deterministic. Returning NULL makes
	// the caller disable auto-exposure for this frame (c5.w = 0), so the
	// tonemap uses the timecyc sceneLuma fallback instead.
	if(!adapted)
		return NULL;

	g_lumaAdaptFlip ^= 1;

	// [LumAudit] bounded receipt (dbglog_throttle = one line per 2s window,
	// auto-exposure path only): measured 8x8 histogram, adapted prev/cur, the
	// speed actually used, and what the INI clamp window would do. Bounded
	// readback (<=8x8 FP16, SEH-guarded) - never runs unless the throttle
	// fires, so it cannot perturb the frame cost or state in steady state.
	if(dbglog_throttle("lum_audit")){
		LumAuditStats meas, prevS, curS;
		bool mOk = LumAuditReadback(g_lumaMeasSurf, &meas);
		bool pOk = LumAuditReadback(prevSurf, &prevS);
		bool cOk = LumAuditReadback(curSurf, &curS);
		float lum = cOk ? max(curS.mean, 1e-7f) : 0.0f;
		float key = (lum > 0.0f)
			? (1.03f - 2.0f / (2.0f + logf(lum + 1.0f) * 1.44269504f)) : 0.0f;
		float autoRatio = (lum > 0.0f) ? (key / lum) : 0.0f;
		float iniMin = config ? config->tonemapMinExposure : 0.5f;
		float iniMax = config ? config->tonemapMaxExposure : 1.0f;
		float floorE = max(0.15f, min(iniMin, 1.0f));
		dbglog("[LumAudit] src=%s uv=(%.3f,%.3f) dt=%.4f eye=%.4f range=%.4f flip=%d | meas n=%d min=%.4f mean=%.4f max=%.4f zero=%d bad=%d ok=%d | adapt prev=%.4f cur=%.4f ok=%d/%d | key=%.4f autoRatio=%.3f | iniMin=%.3f iniMax=%.3f floor=%.3f",
			useCam ? "cam" : "fbfallback", uMax, vMax,
			FxFrameDtSeconds(), eyeSpeed, rangeSpeed, g_lumaAdaptFlip,
			mOk ? meas.count : 0, mOk ? meas.minv : 0.0f,
			mOk ? meas.mean : 0.0f, mOk ? meas.maxv : 0.0f,
			mOk ? meas.zero : 0, mOk ? meas.bad : 0, (int)mOk,
			pOk ? prevS.mean : 0.0f, cOk ? curS.mean : 0.0f,
			(int)pOk, (int)cOk, key, autoRatio, iniMin, iniMax, floorE);
	}
	return curTex;
}
// Release luminance target resources (g_lumaMeas*, g_lumaAdapt*)
void ReleaseLuminanceTargets(void)
{
	// g_lumaMeasTex (and related) – released here to free memory.
	// Surface before texture (DropLumaPair) so both refs drop deterministically.
	DropLumaPair(&g_lumaMeasSurf, &g_lumaMeasTex);
	DropLumaPair(&g_lumaAdaptSurfA, &g_lumaAdaptTexA);
	DropLumaPair(&g_lumaAdaptSurfB, &g_lumaAdaptTexB);
	g_lumaAdaptFlip = 0;
	// Re-seed the hysteresis direction state with the 0.18 adapt targets (a
	// stale direction reference from the previous device would otherwise keep
	// the dark half-rate gate latched on the first frames after a reset).
	s_adaptRef = 0.0f;
	s_adaptDir = 0;
	s_lumaReadyLogged = false;
}
