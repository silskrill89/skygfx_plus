// =============================================================================
// postfx_radiosity.cpp - radiosity shader path split out of postfx.cpp:
// blurPS/radiosityPS handles, the hoisted radiosity work buffers, kRadiosity*
// tuning constants, RadiosityRasterToD3DTex and CPostEffects::Radiosity_shader.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition
// is byte-identical to the original. Header move: the RadiositySSAOOutputRaster
// forward declaration (with its AO gate comment) -> postfx_internal.h, `static`
// stripped. Linkage edits in this step: `static` stripped from
// s_radiosityShaderWorkBuffer, s_radiosityWorkBuffer and RadiositySSAOOutputRaster
// (declared in postfx_internal.h); blurPS/radiosityPS stay external (skygfx.h).
//
// Perf (plan #4): shader path uses two 2048^2 work rasters as A/B ping-pong RTs
// bound directly (guardedSetRT + viewport fence), eliminating 8 per-iteration
// full-buffer RwRasterRenderFast copies and 8 guardedCameraSwap calls. Only the
// composite samples a work raster; pRasterFrontBuffer is never overwritten by
// blur iterations (final UpdateFrontBuffer() restores it as before).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_internal.h"


void *blurPS, *radiosityPS;
// Hoisted from function-statics (were invisible to Reset -> dangling after
// ReleaseDefaultPoolResources). Released alongside lastFrameBuffer below.
// Shader path uses both as A/B ping-pong; classic FF (postfx_radiosity_body.cpp)
// uses s_radiosityWorkBuffer only. The two paths are mutually exclusive at
// runtime (RadiosityBody returns after Radiosity_shader), so sharing is safe and
// keeps reset/release ownership in postfx.cpp unchanged.
RwRaster *s_radiosityShaderWorkBuffer = nil;
RwRaster *s_radiosityWorkBuffer = nil;


// RAGE-SS step 4 tuning. Deliberately C++ constants, NOT Config fields, so no
// skygfx.h / main.cpp / debugmenu_ui.cpp change is needed:
//  - iteration count  = radiosityRenderPasses (existing INI key, default 1).
//    It used to be only a multiplier in radiosityPS (c0.z); it now drives the
//    blur/composite ping-pong loop in Radiosity_shader. With the default 1 the
//    loop runs once with weight 1 and the shader multiplier is 1 -> the legacy
//    path is bit-identical.
//  - falloff          = kRadiosityFalloff: iteration i is composited with
//    weight falloff^i (geometric accumulation). falloff <= 0 forces a single
//    iteration, so it can always reproduce the legacy path.
//  - mask strength    = kRadiosityMaskStrength: solid-angle (cos-weighted)
//    tap modulation in blurPS.hlsl (pxSz.w). Only engaged when iterations > 1,
//    so the single-pass default keeps the exact uniform-box weights.
static const float kRadiosityFalloff = 0.5f;
static const int   kRadiosityMaxIterations = 4;
static const float kRadiosityMaskStrength = 1.0f;

// RwRaster -> IDirect3DTexture9 for the AO gate. Stage 1 is bound raw on the
// device here (RW's texture cache only manages stage 0 during the Im2D
// composite), so the sampler needs the raster's D3D9 texture: same raster
// extension read as chars_rasterToD3DTex / bldRasterToD3DTex
// ([0xB4E9E0] = offset of the D3D9 texture inside RwRaster).
static IDirect3DTexture9 *
RadiosityRasterToD3DTex(RwRaster *ras)
{
	if(!ras)
		return NULL;
	DWORD extOff = *(DWORD*)0xB4E9E0;
	if(extOff == 0 || extOff >= 0x100000)
		return NULL;
	IDirect3DTexture9 *cand = *(IDirect3DTexture9**)((BYTE*)ras + extOff);
	if(!cand || (UINT_PTR)cand < 0x10000u || ((UINT_PTR)cand & 3u))
		return NULL;
	return cand;
}

static RwRaster *
RadiosityEnsureWorkBuffer(RwRaster **slot, RwRaster *front, const char *name)
{
	RwRaster *buf = *slot;
	if(buf)
		if(buf->width != front->width ||
		   buf->height != front->height ||
		   buf->depth != front->depth){
			RwRasterDestroy(buf);
			buf = nil;
			*slot = nil; // static must not keep the freed pointer (double free on Reset)
		}
	if(buf == nil){
		buf = guardedCreateCameraTexture(front->width, front->height, front->depth, name);
		if(!buf){
			dbglog("Radiosity_shader: %s create failed - pass skipped", name);
			return nil;
		}
		*slot = buf;
	}
	return buf;
}

static void
RadiosityBindRTViewport(RwRaster *ras, D3DVIEWPORT9 *vpSaved, D3DVIEWPORT9 *vpRas)
{
	if(!d3d9device || !ras) return;
	vpRas->X = 0; vpRas->Y = 0;
	vpRas->Width = (DWORD)ras->width;
	vpRas->Height = (DWORD)ras->height;
	vpRas->MinZ = vpSaved->MinZ;
	vpRas->MaxZ = vpSaved->MaxZ;
	d3d9device->SetViewport(vpRas);
}

void
CPostEffects::Radiosity_shader(int intensityLimit, int filterPasses, int renderPasses, int intensity)
{
	if(postfx_lf())
		return;
	// INTRO-FIX defence gate (docs/reports/intro-flash-exec-postfx.md):
	// RadiosityBody already gates the whole radiosity stage on the sticky
	// cutscene latch; this covers direct callers. legacyFaithful is already
	// excluded above (postfx_lf), so lf parity is untouched.
	if(PostFxCutsceneActive()){
		if(dbglog_throttle("radpost_cs"))
			dbglog("[RadPost] path=skip reason=cutscene-sticky (Radiosity_shader direct-caller defence)");
		return;
	}
	if(!pRasterFrontBuffer){
		dbglog("Radiosity_shader: pRasterFrontBuffer is NULL, skipping");
		return;
	}
	if(!Scene.camera){
		if(dbglog_throttle("rad_nocam"))
			dbglog("Radiosity_shader: Scene.camera NULL, skipping");
		return;
	}
	// Clamp before the shifts below: 1<<filterPasses is UB for an unclamped
	// INI value (negative or >= 32).
	bool clamped = false;
	if(filterPasses < 0){ filterPasses = 0; clamped = true; }
	if(filterPasses > 6){ filterPasses = 6; clamped = true; }
	// Game-supplied call args (timecycle intensityLimit / m_RadiosityIntensity):
	// radiosityPS multiplies its saturate() output by intensity/255, so an
	// out-of-range argument would scale the additive composite past 1.0
	// (flat white/gray) and a negative limit would saturate the whole frame
	// to intensity. Clamp to the menu ranges before any upload.
	if(intensity < 0){ intensity = 0; clamped = true; }
	if(intensity > 255){ intensity = 255; clamped = true; }
	if(intensityLimit < 0){ intensityLimit = 0; clamped = true; }
	if(intensityLimit > 255){ intensityLimit = 255; clamped = true; }

	// Two work rasters (A/B) for direct RT ping-pong. Both are front-buffer sized
	// and already reset-released by postfx.cpp (shared globals). B is the classic
	// path's buffer but that path is mutually exclusive with this shader path.
	RwRaster *workA = RadiosityEnsureWorkBuffer(&s_radiosityShaderWorkBuffer, pRasterFrontBuffer, "radiosity_shader_workA");
	if(!workA)
		return;
	RwRaster *workB = RadiosityEnsureWorkBuffer(&s_radiosityWorkBuffer, pRasterFrontBuffer, "radiosity_shader_workB");
	if(!workB)
		return;

	RwRaster *drawBuffer = RwCameraGetRaster(Scene.camera);
	if(!drawBuffer){
		dbglog("Radiosity_shader: camera raster NULL, skipping");
		return;
	}
	// Screen dims for the composite UV remap (c1): the remap maps the padded
	// 2048^2 front buffer onto the screen quad, so deriving it from a transient
	// camRas read (see GetScreenSize) would composite the radiosity buffer at
	// the wrong scale/coords — a full-screen blocky mismatch. Use the trusted
	// cache; live drawBuffer dims only as pre-capture fallback.
	int drawW = drawBuffer->width, drawH = drawBuffer->height;
	GetScreenSize(&drawW, &drawH);
	if(drawW < 1) drawW = 1;
	if(drawH < 1) drawH = 1;

	// Three-layer contract: this pass flips RT0 directly and pushes
	// ONE/ONE additive blend + vertex alpha through the rw cache — snapshot
	// the raw device alpha block first so nothing leaks past the pass into
	// the world draw (BLENDOP/SRCBLEND/DESTBLEND/BLENDFACTOR family).
	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom);
	// Scissor snapshot (not part of rawGeom[9]): a left-over scissor rect
	// would restrict the blur/composite quad and leave the rest of the
	// work buffer/frame untouched (stale/undefined pixels flushed to the
	// front buffer). Saved outside __try so __finally can replay it.
	DWORD savedScissor = FALSE;
	bool scissorSaved = false;
	if(d3d9device && SUCCEEDED(d3d9device->GetRenderState(D3DRS_SCISSORTESTENABLE, &savedScissor)))
		scissorSaved = true;
	// PS c0-c2 (blur/composite/AO params) and the raw stage-1 sampler block
	// the AO gate writes are captured before the guarded span and restored in
	// __finally so neither a normal exit nor a fault leaks them.
	float savedPS[12];
	bool psConstSaved = false;
	DWORD savedS1U = D3DTADDRESS_WRAP, savedS1V = D3DTADDRESS_WRAP;
	DWORD savedS1Min = D3DTEXF_LINEAR, savedS1Mag = D3DTEXF_LINEAR, savedS1Mip = D3DTEXF_NONE;
	bool aoS1SampSaved = false;
	if(d3d9device){
		psConstSaved = SUCCEEDED(d3d9device->GetPixelShaderConstantF(0, savedPS, 3));
		if(config->radiosityAO){
			aoS1SampSaved =
				SUCCEEDED(d3d9device->GetSamplerState(1, D3DSAMP_ADDRESSU, &savedS1U)) &&
				SUCCEEDED(d3d9device->GetSamplerState(1, D3DSAMP_ADDRESSV, &savedS1V)) &&
				SUCCEEDED(d3d9device->GetSamplerState(1, D3DSAMP_MINFILTER, &savedS1Min)) &&
				SUCCEEDED(d3d9device->GetSamplerState(1, D3DSAMP_MAGFILTER, &savedS1Mag)) &&
				SUCCEEDED(d3d9device->GetSamplerState(1, D3DSAMP_MIPFILTER, &savedS1Mip));
		}
	}
	IDirect3DDevice9 *aoDev = d3d9device;
	volatile bool aoS1Bound = false;
	// RT/viewport bookkeeping for the __finally fence below. volatile: written
	// in __try, read in __finally (MSVC SEH register-caching rule).
	// rtOnWork: RT0 is currently bound to a CAMERATEXTURE work raster via
	// guardedSetRT while the camera is still "begun" on drawBuffer. We must NOT
	// use guardedSetRT to bind drawBuffer back (rwRASTERTYPECAMERA -> null-parent
	// AV at 0x7F9ECB, see smaaGuardBail). Restore uses CameraScope reopen.
	volatile bool rtOnWork = false;
	volatile bool rawRestored = false;
	D3DVIEWPORT9 vpSaved;
	vpSaved.X = 0; vpSaved.Y = 0;
	vpSaved.Width = (DWORD)drawBuffer->width;
	vpSaved.Height = (DWORD)drawBuffer->height;
	vpSaved.MinZ = 0.0f; vpSaved.MaxZ = 1.0f;
	bool vpSavedOk = false;
	if(d3d9device)
		vpSavedOk = SUCCEEDED(d3d9device->GetViewport(&vpSaved));
	CameraScope camScope;
	cameraScopeInit(&camScope, "radiosity_shader");
	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatches below

	// Fault/leak fence (envmap.cpp RenderSphereReflections pattern): a fault
	// anywhere in the Im2D span must neither strand RT0 on a work buffer nor
	// leak the raw geometry block into the world draw.
	__try {
		g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __finally below
		// Three-layer determinism: the RwRenderStateSet calls below only
		// publish through the rw cache (layer 1). If a raw writer left the
		// device drifted (ALPHABLENDENABLE=TRUE, ZENABLE=TRUE, alpha test,
		// scissor) the blur passes would ADD into the work buffer instead of
		// replacing it (unbounded accumulation -> flat gray/white) or be
		// depth/alpha/scissor-culled (stale work-buffer pixels flushed to the
		// front buffer). Pin the geometry block raw for the blur phase; the
		// __finally replays rawGeom + the scissor snapshot through all layers.
		if(d3d9device){
			d3d9device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
			d3d9device->SetRenderState(D3DRS_ZENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
			d3d9device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
			d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
			d3d9device->SetRenderState(D3DRS_BLENDFACTOR, 0xFFFFFFFFu);
		}
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

		// RAGE-SS step 4a: multi-iteration accumulation. iterations comes from
		// radiosityRenderPasses (default 1); iteration i is composited with
		// weight falloff^i. The blur is simply repeated (blur^i) and each
		// result is accumulated additively into the screen, reusing the same
		// blurPS/radiosityPS chain. With iterations == 1 (default, or
		// falloff <= 0) this is exactly the legacy single blur + composite:
		// weight 1, shader multiplier passes=1.
		int iterations = renderPasses;
		if(iterations < 1) iterations = 1;
		if(iterations > kRadiosityMaxIterations) iterations = kRadiosityMaxIterations;
		if(kRadiosityFalloff <= 0.0f) iterations = 1;
		// RAGE-SS step 4b: solid-angle modulation mask (blurPS pxSz.w). Only
		// engaged on the iterated path so the default blur weights stay the
		// exact legacy uniform box (0.2 per tap).
		float maskStrength = (iterations > 1) ? kRadiosityMaskStrength : 0.0f;
		// Normalise the geometric iteration weights so their sum is exactly 1:
		// the additive composite is then provably bounded by intensity/255 per
		// frame (the unnormalised sum 1+falloff+... = 1.875 with renderPasses=4
		// pushed up to 1.875*intensity = 0.257 on every bright pixel, a flat
		// white/gray lift on highlights). iterations == 1 is unchanged (sum 1).
		float weightSum = 0.0f;
		{
			float w = 1.0f;
			for(int wi = 0; wi < iterations; wi++){
				weightSum += w;
				w *= kRadiosityFalloff;
			}
		}
		if(!(weightSum > 1e-6f)) weightSum = 1.0f;
		float addMax = (float)intensity / 255.0f;

		float params[4];
		// Same arithmetic order as the legacy code: ((1<<n) * drawW) is NOT
		// bit-identical to (1<<n) * (drawW/640.0f) for every screen width.
		params[2] = 1<<filterPasses;
		params[2] *= drawW/640.0f;
		float blurRadius = params[2];
		bool aborted = false;
		int compositeFails = 0;

		// AO gate (Step 1, runtime-only): multiply the indirect by the SSAO
		// buffer. c2.x = strength (0 when the toggle is off) and s1 = AO, or
		// 1x1 white when the SSAO raster is NULL, so radiosityPS computes
		// lerp(1, ao, strength) == exactly 1.0 on the default path - one
		// prebuilt CSO serves both, no compile-time variant.
		// Bound once for the whole iteration loop: blurPS only reads s0, and
		// radiosityPS reads s1 on every composite.
		IDirect3DTexture9 *aoTex = NULL;
		float aoStrength = 0.0f;
		if(config->radiosityAO){
			// INTRO-FIX same-frame AO contract: RadiositySSAOOutputRaster()
			// returns the last SSAO raster UNCONDITIONALLY - stale whenever
			// SSAO was skipped this frame (sticky cutscene/menu gate,
			// disabled, failed validation). Consume it only while
			// g_ssaoOutputFrameValid (this frame's validated composite);
			// otherwise fall through to the white fail-open below
			// (strength 0, lerp(1, ao, 0) == 1.0).
			RwRaster *aoRas = g_ssaoOutputFrameValid ? RadiositySSAOOutputRaster() : NULL;
			aoTex = RadiosityRasterToD3DTex(aoRas);
			if(aoTex){
				aoStrength = config->radiosityAOStrength;
				if(aoStrength < 0.0f) aoStrength = 0.0f;
				if(aoStrength > 1.0f) aoStrength = 1.0f;
			}else{
				// Fail-open: white keeps the multiply at 1.0 even when the
				// AO buffer is unavailable (rasterless white -> NULL, and
				// strength stays 0, so an unbound s1 still multiplies by 1).
				aoTex = (gpWhiteTexture && gpWhiteTexture->raster)
					? RadiosityRasterToD3DTex(gpWhiteTexture->raster) : NULL;
			}
			if(aoDev){
				aoS1Bound = true;
				aoDev->SetTexture(1, aoTex);
				aoDev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
				aoDev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
				aoDev->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
				aoDev->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
				aoDev->SetSamplerState(1, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
			}
		}
		// AO uv scale (c2.zw): colorfilterVerts are the hardcoded 2048^2 quad
		// (uv 0..1 over the padded front buffer; the visible quad uv spans
		// 0..drawW/fbW x 0..drawH/fbH) while the SSAO raster is camera-sized
		// (content fills uv 0..1). Multiplying the quad uv by fbW/drawW,
		// fbH/drawH maps it to screen uv — without it the AO fetch is
		// compressed into the top-left sub-rect (~1.9x vertically at 1080p).
		float aoUvScaleX = (float)pRasterFrontBuffer->width / max((float)drawW, 1.0f);
		float aoUvScaleY = (float)pRasterFrontBuffer->height / max((float)drawH, 1.0f);
		float aoP[4] = { aoStrength, 0.0f, aoUvScaleX, aoUvScaleY };
		RwD3D9SetPixelShaderConstant(2, aoP, 1);
		if(dbglog_throttle("rad_aoc")){
			// INTRO-FIX: report the SAME gated view the composite consumed -
			// a stale/unvalidated raster must show as aoRas=0x0 c2.x=0.000.
			RwRaster *aoRas = (config->radiosityAO && g_ssaoOutputFrameValid) ? RadiositySSAOOutputRaster() : NULL;
			dbglog("[RadAOC] c2={%.3f,%.3f,%.4f,%.4f} aoRas=%dx%d drawRas=%dx%d workRas=%dx%d fb=%dx%d quadUV=0..%.4fx0..%.4f",
				aoP[0], aoP[1], aoP[2], aoP[3],
				aoRas ? aoRas->width : 0, aoRas ? aoRas->height : 0,
				drawBuffer->width, drawBuffer->height,
				workA->width, workA->height,
				pRasterFrontBuffer->width, pRasterFrontBuffer->height,
				aoUvScaleX > 0.0f ? 1.0f / aoUvScaleX : 0.0f,
				aoUvScaleY > 0.0f ? 1.0f / aoUvScaleY : 0.0f);
		}

		// Own throttle tag (the shared "radout" bucket collides with the
		// per-frame "BldBlack"/"ufb_copy" tags and is starved).
		if(dbglog_throttle("radout_ps"))
			dbglog("[RadOut] path=PS int=%d lim=%d fpass=%d rpass=%d iter=%d wsum=%.3f addMax=%.3f work=%dx%d fb=%dx%d clamp=%d",
				intensity, intensityLimit, filterPasses, renderPasses, iterations,
				weightSum, addMax, workA->width, workA->height,
				pRasterFrontBuffer->width, pRasterFrontBuffer->height, (int)clamped);

		float weight = 1.0f / weightSum;
		// A/B ping-pong: V blur reads source -> workA, H blur reads workA -> workB,
		// composite reads workB -> camera drawBuffer. Next iteration reads workB
		// (blur^i), so no front-buffer copy and no A/B object swap are needed.
		// IMPORTANT: drawBuffer is rwRASTERTYPECAMERA — NEVER bind it with
		// guardedSetRT/RwD3D9SetRenderTarget (null-parent AV at 0x7F9ECB,
		// see smaaGuardBail). Composite restores the camera RT via CameraScope
		// EndUpdate/BeginUpdate reopen (same pattern as SMAA temporal pass).
		RwRaster *blurSource = pRasterFrontBuffer;
		D3DVIEWPORT9 vpWork = vpSaved;
		D3DVIEWPORT9 vpDraw = vpSaved;
		for(int it = 0; it < iterations; it++){
			// Iterations after the first inherit post-composite state; put
			// vertex alpha back to the pass-entry value so the blur keeps
			// replacing the work buffer (iteration 0 already has it FALSE).
			if(it > 0)
				RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
			// Blur phases must REPLACE the work buffer (raw layer pinned;
			// the previous iteration's composite left ALPHABLENDENABLE=TRUE).
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ZENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
				d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
				d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
			}

			// ---- Vertical blur: source -> workA (direct RT, CAMERATEXTURE) ----
			if(!guardedSetRT(workA, "radiosity_shader_blur_v_rt")){
				dbglog("Radiosity_shader: blur V RT bind failed - pass skipped");
				aborted = true;
				break;
			}
			rtOnWork = true;
			RadiosityBindRTViewport(workA, &vpSaved, &vpWork);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)blurSource);
			overrideIm2dPixelShader = blurPS;
			params[0] = 0;
			params[1] = 1.0f/max(RwRasterGetHeight(pRasterFrontBuffer), 1);
			params[2] = blurRadius;
			params[3] = maskStrength;
			RwD3D9SetPixelShaderConstant(0, params, 1);
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, colorfilterVerts, 4, colorfilterIndices, 6);

			// ---- Horizontal blur: workA -> workB (CAMERATEXTURE) ----
			if(!guardedSetRT(workB, "radiosity_shader_blur_h_rt")){
				dbglog("Radiosity_shader: blur H RT bind failed - pass skipped");
				aborted = true;
				break;
			}
			RadiosityBindRTViewport(workB, &vpSaved, &vpWork);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)workA);
			params[0] = 1.0f/max(RwRasterGetWidth(pRasterFrontBuffer), 1);
			params[1] = 0;
			params[2] = blurRadius;
			params[3] = maskStrength;
			RwD3D9SetPixelShaderConstant(0, params, 1);
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, colorfilterVerts, 4, colorfilterIndices, 6);
			overrideIm2dPixelShader = nil;

			// ---- Composite: workB -> camera drawBuffer (additive) ----
			// Re-bind the camera frame raster through the camera context
			// (EndUpdate/BeginUpdate). guardedSetRT faults on rwRASTERTYPECAMERA.
			{
				cameraScopeSuspend(&camScope, Scene.camera, "radiosity_shader_composite_reopen");
				bool camReopened = cameraScopeBind(&camScope, NULL);
				if(!camReopened){
					compositeFails++;
					aborted = true;
					if(dbglog_throttle("radcomp_fail"))
						dbglog("[RadComp] composite reopen failed iter=%d/%d draw=%p", it, iterations, drawBuffer);
					break;
				}
				rtOnWork = false; // camera is back on its own RT
			}
			// BeginUpdate may have re-applied camera states — re-assert the
			// fullscreen-pass state set before the final composite draw.
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
				d3d9device->SetRenderState(D3DRS_ZENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
			}
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RadiosityBindRTViewport(drawBuffer, &vpSaved, &vpDraw);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)workB);

			/* Add to framebuffer */
			params[0] = intensityLimit/255.0f;
			params[1] = (intensity/255.0f) * weight;
			params[2] = 1;	// pass count is the loop above; shader multiplier stays 1
			params[3] = 0;
			RwD3D9SetPixelShaderConstant(0, params, 1);

			float off = ((1<<filterPasses)-1);
			// only for upper left corner actually
			// other one has 2,2 harcoded but since these are 2 by default, we'll reuse them
			float offu = off*m_RadiosityFilterUCorrection;
			float offv = off*m_RadiosityFilterVCorrection;

			float minu = offu;
			float minv = offv;
			// Screen dims (trusted cache) — NOT the live drawBuffer read. A transient
			// camRas read here composites the radiosity buffer at the wrong scale and
			// produces the full-screen blocky mismatch. Live read is only the
			// pre-capture fallback that seeded drawW/drawH above.
			float maxu = drawW - offu; //off*2;
			float maxv = drawH - offv; //off*2;
			float cu = (offu*(drawW+0.5f) + offu/*off*2*/*0.5f) / max((float)drawW, 1.0f);
			float cv = (offv*(drawH+0.5f) + offv/*off*2*/*0.5f) / max((float)drawH, 1.0f);

			params[0] = cu / max((float)pRasterFrontBuffer->width, 1.0f);
			params[1] = cv / max((float)pRasterFrontBuffer->height, 1.0f);
			params[2] = (maxu-minu) / max((float)drawW, 1.0f);
			params[3] = (maxv-minv) / max((float)drawH, 1.0f);
			RwD3D9SetPixelShaderConstant(1, params, 1);

			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)!m_bRadiosityDebug);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDONE);
			// Composite: additive ONE/ONE into the camera raster, pinned on
			// the raw device too (a drifted raw state turns the ONE/ONE
			// composite into a REPLACE of the screen with the flat radiosity
			// buffer, or drops the quad via alpha test/Z).
			if(d3d9device){
				d3d9device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ZENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
				d3d9device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				d3d9device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
				d3d9device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
				d3d9device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
				d3d9device->SetRenderState(D3DRS_BLENDFACTOR, 0xFFFFFFFFu);
			}
			overrideIm2dPixelShader = radiosityPS;
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, colorfilterVerts, 4, colorfilterIndices, 6);
			overrideIm2dPixelShader = nil;

			// The next iteration's blur must not inherit the composite's
			// ONE/ONE additive blend (it would accumulate onto the stale work
			// buffer instead of replacing it). This is also exactly the
			// restore the legacy code did right after its single composite,
			// so iteration 0 keeps the old ordering.
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);

			// Next iteration blurs the already-blurred result (blur^i) stored in workB.
			blurSource = workB;
			weight *= kRadiosityFalloff;
		}
		if(config->radiosityAO && aoDev){
			aoDev->SetTexture(1, NULL);
			// Re-sync RW's stage-1 cache with the raw bind/unbind above: a
			// stale cache entry would make the next RwD3D9SetTexture(tex, 1)
			// no-op and leave the stage unbound device-side.
			RwD3D9SetTexture(NULL, 1);
			aoS1Bound = false;
		}

		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);

		// Restore camera RT/viewport before raw-geom replay / front-buffer copy.
		// If RT is still on a work buffer (abort during blur), restore through
		// the camera context (never guardedSetRT on rwRASTERTYPECAMERA).
		// Re-init scope: a previous cameraScopeBind failure sets active=false.
		if(rtOnWork && Scene.camera){
			cameraScopeInit(&camScope, "radiosity_shader_rt_restore");
			cameraScopeSuspend(&camScope, Scene.camera, "radiosity_shader_rt_restore");
			if(!cameraScopeBind(&camScope, NULL)){
				if(dbglog_throttle("radcomp_fail"))
					dbglog("[RadComp] restore reopen failed (pre-finally)");
			}
			rtOnWork = false;
		}
		if(vpSavedOk && d3d9device)
			d3d9device->SetViewport(&vpSaved);
		if(scissorSaved && d3d9device)
			d3d9device->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
		if(rawGeomSaved){
			RestoreRawGeomStates(rawGeom);
			rawRestored = true;
		}

		{
			static int s_lastCompFail = -1;
			if(compositeFails != s_lastCompFail){
				dbglog("[RadComp] composite fails=%d iters=%d", compositeFails, iterations);
				s_lastCompFail = compositeFails;
			}
		}

		// Skipped on an aborted iteration (RT bind/reopen failure): the legacy
		// code also skipped it via __leave, and camera RT/viewport are restored.
		if(!aborted)
			UpdateFrontBuffer();
	} __finally {
		// Unconditional finally-style restore: no __leave, fault unwind or
		// normal path can skip it. RT/viewport first (re-binds camera RT),
		// then the raw geometry block (BLENDOP/SRCBLEND/DESTBLEND/BLENDFACTOR
		// leak past the game's ReStore otherwise).
		g_inGuardedIm2DPass = outerGuard;
		overrideIm2dPixelShader = nil;
		if(aoS1Bound && aoDev){
			aoDev->SetTexture(1, NULL);
			RwD3D9SetTexture(NULL, 1);
			aoS1Bound = false;
		}
		// Restore camera render target if an abort/fault left RT0 on a work
		// buffer. MUST use CameraScope reopen (not guardedSetRT): drawBuffer is
		// rwRASTERTYPECAMERA and guardedSetRT AVs at 0x7F9ECB on it.
		// Re-init scope: a previous cameraScopeBind failure sets active=false.
		if(rtOnWork && Scene.camera){
			cameraScopeInit(&camScope, "radiosity_shader_finally_restore");
			cameraScopeSuspend(&camScope, Scene.camera, "radiosity_shader_finally_restore");
			cameraScopeBind(&camScope, NULL);
			rtOnWork = false;
		}
		if(vpSavedOk && d3d9device)
			d3d9device->SetViewport(&vpSaved);
		if(scissorSaved && d3d9device)
			d3d9device->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
		if(!rawRestored && rawGeomSaved)
			RestoreRawGeomStates(rawGeom);
		if(psConstSaved && d3d9device)
			d3d9device->SetPixelShaderConstantF(0, savedPS, 3);
		if(aoS1SampSaved && d3d9device){
			d3d9device->SetSamplerState(1, D3DSAMP_ADDRESSU, savedS1U);
			d3d9device->SetSamplerState(1, D3DSAMP_ADDRESSV, savedS1V);
			d3d9device->SetSamplerState(1, D3DSAMP_MINFILTER, savedS1Min);
			d3d9device->SetSamplerState(1, D3DSAMP_MAGFILTER, savedS1Mag);
			d3d9device->SetSamplerState(1, D3DSAMP_MIPFILTER, savedS1Mip);
		}
	}
}
