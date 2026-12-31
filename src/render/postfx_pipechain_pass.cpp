// =============================================================================
// postfx_pipechain_pass.cpp - pipe-chain pass draw (DrawPipeChain), split out
// of postfx.cpp: the 4-pass ping-pong chain draw (Mid-A -> texB, Mid-B -> texA,
// Output -> back buffer) with the classify-pack composite on s4.
//
// Audit fixes (class-C block-grid / whiteout hazard pass):
//   - scissor test saved, disabled for the whole chain, rect/enable restored
//     after the final render-target restore (D3D9 clips both the fullscreen
//     quads and the classify wipe Clear to an active scissor rect)
//   - every SetRenderTarget checked; a failed bind aborts the remaining passes
//     instead of drawing into the previous target / clearing the live frame
//   - s3/s4 raw sampler states saved + restored; s3 forced CLAMP/LINEAR
//   - PS constant bank c0-c7 saved + restored (normal + SEH paths)
//   - replace blend enforced (ONE/ZERO + ALPHABLENDENABLE off)
//   - trusted screen-size cache for RT/quad/shader dims; NaN/Inf-safe constants
//   - legacyFaithful / null-config gates; bounded [PipeChain] anomaly receipts
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_receipts.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"

// NaN/Inf-safe finite fallback (range comparisons are false on NaN).
static inline float
pipeChainFinite(float v, float def)
{
	if(!(v >= -1e30f)) return def;
	if(!(v <=  1e30f)) return def;
	return v;
}

void DrawPipeChain(void)
{
	// Grab-and-reset BEFORE any gate: geometry classify runs earlier in the
	// frame than this postfx entry, so this snapshot is "begins this frame".
	// (Resetting inside the throttled pc_ok log accumulated across many
	// frames — the 43503 vs 635 mismatch.)
	int classifyBegins = s_classifyBegins;
	s_classifyBegins = 0;
	// PERF: one summary line for the per-mesh classify passes accumulated
	// since the last PipeChain run (same tag format as PerfTimer, so the
	// diagnostics aggregation picks it up like any PERF_SCOPE).
	if(s_classifyPerfCount > 0){
		dbglog("PERF [%s] %.2f ms", "PipeChainClassify", s_classifyPerfMs);
		s_classifyPerfMs = 0.0;
		s_classifyPerfCount = 0;
	}

	if(!config)
		return;
	// legacyFaithful (F19): the normal buffer is forced off, and the chain is
	// a mod-only effect — explicit kill so a runtime toggle can never run it.
	if(config->legacyFaithful)
		return;
	if(!config->pipeChainEnable || !PipeChainShader){
		if(dbglog_throttle("pc_g1"))
			dbglog("[PipeChain] skip: enable=%d shader=%p",
				config ? config->pipeChainEnable : -1, PipeChainShader);
		return;
	}
	if(!config->normalBufferEnable || !g_normalBufferTex){
		if(dbglog_throttle("pc_g2"))
			dbglog("[PipeChain] skip: normalBufferEnable=%d tex=%p",
				config ? config->normalBufferEnable : -1, g_normalBufferTex);
		return;
	}
	if(!g_ssaoDepthTex){
		if(dbglog_throttle("pc_g3")) dbglog("[PipeChain] skip: no depth texture");
		return;
	}

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;
	if(!Scene.camera){
		if(dbglog_throttle("pc_g7"))
			dbglog("[PipeChain] skip: Scene.camera NULL");
		return;
	}
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas){
		if(dbglog_throttle("pc_g5"))
			dbglog("[PipeChain] skip: camRas NULL");
		return;
	}
	// Second trusted capture point (postfx time, main camera on-screen) —
	// refreshes the cache the geometry-phase classify RT sizes itself from.
	CaptureScreenSize(camRas);
	// Chain dims follow the same trusted cache as the classify pack: a live
	// transient camRas must not churn the ping-pong RTs or mis-size the quad.
	int scrW = camRas->width;
	int scrH = camRas->height;
	{
		int trustW = 0, trustH = 0;
		if(GetScreenSize(&trustW, &trustH)){
			scrW = trustW;
			scrH = trustH;
		}
	}
	if(scrW < 1) scrW = 1;
	if(scrH < 1) scrH = 1;

	IDirect3DTexture9 *texA = GetPipeChainTexture(0);
	IDirect3DTexture9 *texB = GetPipeChainTexture(1);
	if(!texA || !texB || !g_pipeChainSurfA || !g_pipeChainSurfB){
		if(dbglog_throttle("pc_g4")) dbglog("[PipeChain] skip: ping-pong RTs unavailable");
		return;
	}
	// Pass 0-3 read pRasterFrontBuffer as scene source — without it the whole
	// chain (and env sampling) runs on a never-written padded raster.
	if(!CPostEffects::pRasterFrontBuffer){
		if(dbglog_throttle("pc_g6")) dbglog("[PipeChain] skip: pRasterFrontBuffer NULL");
		return;
	}

	// Sync the front buffer BEFORE the chain samples it: passes 0-2 read
	// pRasterFrontBuffer as the scene source, and a stale/never-written
	// front buffer feeds the whole chain (including the classify composite)
	// junk — the other front-buffer consumers (motion blur, height fog)
	// already re-sync at their entry points.
	CPostEffects::UpdateFrontBuffer();

	// Force-create the classify RT now (it was lazily created only inside
	// PipeChain_ClassifyBegin, so frames with zero classify draws reached
	// pass 3 with s4 unbound). Creation clears to pack 0 = no reflection.
	// W7-3: only when the reflection half is ON. With pipeChainReflEnable=0
	// pass 3 binds the 1x1 pack0 dummy on s4 and never samples this RT, so
	// creating it is dead work; the geometry producer gate skips the pack
	// draws too (PipeChain_ConsumerReady).
	if(config->pipeChainReflEnable)
		GetPipeChainClassifySurf();

	// Screen-space quad sized to the camera raster (UV 0..1). The old
	// colorfilterVerts are a hardcoded 2048² quad — their /2048 UVs misalign
	// every screen-sized buffer (depth/normal) below 2048px.
	// (Pass 1 renders into the half-res B and re-sizes this quad itself.)
	SetupFullscreenQuad((float)scrW, (float)scrH);

	// Half-res intermediate B (GetPipeChainTexture): the render viewport and
	// the position quad of pass 1 must match the RT exactly. With a
	// camera-sized viewport the quad would be clipped to the top-left quarter
	// of B and the UV 0..1 interpolation would no longer cover the screen;
	// with a matching viewport the normalized mapping is exact:
	//   uv_B == uv_screen, texel (i,j) of B covers screen pixels
	//   (2i, 2j)..(2i+1, 2j+1), so pass 2's taps at uv + k*(1/W, 1/H)
	//   land at k/2 texels of B - the same normalized kernel positions as
	//   when B was full-res (k full-res texels), only with half the stored
	//   detail.
	D3DSURFACE_DESC bDesc = {};
	int midW = scrW / 2, midH = scrH / 2;
	if(texB && SUCCEEDED(texB->GetLevelDesc(0, &bDesc))){
		midW = (int)bDesc.Width;
		midH = (int)bDesc.Height;
	}
	if(midW < 1) midW = 1;
	if(midH < 1) midH = 1;

	float intensity = pipeChainFinite(config->pipeChainIntensity, 0.3f);
	if(intensity != config->pipeChainIntensity && dbglog_throttle("pc_int_nan"))
		dbglog("[PipeChain] anomaly: non-finite pipeChainIntensity -> %.3f", intensity);

	float screenP[4] = { (float)scrW, (float)scrH,
		1.0f/max((float)scrW, 1e-7f), 1.0f/max((float)scrH, 1e-7f) };
	// c3: front-buffer UV scale — s0 is the padded 2048² front buffer while
	// depth/normal/classify are screen-sized (raw UV).
	float fbParams[4] = { 1.0f, 1.0f, 0.0f, 0.0f };
	if(CPostEffects::pRasterFrontBuffer){
		fbParams[0] = (float)scrW / max((float)CPostEffects::pRasterFrontBuffer->width,  1.0f);
		fbParams[1] = (float)scrH / max((float)CPostEffects::pRasterFrontBuffer->height, 1.0f);
	}
	// c4: real projection info for pass 3's view-space reflection
	// (the old c1 upload was junk {1,1,1,0} and nothing consumed it).
	RwCamera *cam = Scene.camera;
	float rawRecipX = cam->recipViewWindow.x;
	float rawRecipY = cam->recipViewWindow.y;
	float rawNear = cam->nearPlane;
	float rawFar = cam->farPlane;
	float nf = rawFar - rawNear;
	if(!(nf >= 1e-7f)) nf = 1e-7f;
	float nearP = pipeChainFinite(rawNear, 0.0f);
	float farP = pipeChainFinite(rawFar, 1.0f);
	float proj4[4] = {
		pipeChainFinite(rawRecipX, 1.0f),
		pipeChainFinite(rawRecipY, 1.0f),
		pipeChainFinite(-nearP * farP / nf, 0.0f),
		pipeChainFinite(farP / nf, 1.0f)
	};
	{
		bool projAnomaly =
			(pipeChainFinite(rawRecipX, 1.0f) != rawRecipX) ||
			(pipeChainFinite(rawRecipY, 1.0f) != rawRecipY) ||
			(pipeChainFinite(rawNear, 0.0f) != rawNear) ||
			(pipeChainFinite(rawFar, 1.0f) != rawFar);
		if(projAnomaly && dbglog_throttle("pc_proj_nan"))
			dbglog("[PipeChain] anomaly: non-finite projection constants sanitized");
	}

	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom); // before Store and any raw state writes below
	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatches below
	// volatile: read in the __except handler after a fault (MSVC SEH rule).
	volatile bool depthSuspended = false;

	// Checked save: SetRenderTarget(0, NULL) is invalid in D3D9, so a NULL
	// oldRT can never be restored. Skip the whole chain before touching any
	// state when the current target cannot be saved.
	IDirect3DSurface9 *oldRT = NULL;
	IDirect3DSurface9 *oldDS = NULL;
	// Viewport seeded with the trusted screen rect: pass 1 swaps in a half-res
	// viewport which MUST be restored to camera size even when the pre-pass
	// capture fails (a replayed uninitialised stack slot used to corrupt it).
	D3DVIEWPORT9 oldVP = { 0, 0, (DWORD)scrW, (DWORD)scrH, 0.0f, 1.0f };
	bool haveVP = SUCCEEDED(dev->GetViewport(&oldVP));
	if(!haveVP && dbglog_throttle("pc_vp_get_fail"))
		dbglog("[PipeChain] GetViewport failed - restoring %dx%d fallback viewport", scrW, scrH);
	HRESULT hrGetRT = dev->GetRenderTarget(0, &oldRT);
	// Checked DS capture: restoring a failed/undefined oldDS would unbind the
	// real depth-stencil instead of putting it back.
	bool haveDS = SUCCEEDED(dev->GetDepthStencilSurface(&oldDS)) && oldDS != NULL;
	if(!haveDS && oldDS){ oldDS->Release(); oldDS = NULL; }
	if(!haveDS && dbglog_throttle("pc_ds_get_fail"))
		dbglog("[PipeChain] GetDepthStencilSurface failed - DS restore skipped");
	if(FAILED(hrGetRT) || !oldRT){
		if(dbglog_throttle("pc_rt_get_fail"))
			dbglog("[PipeChain] GetRenderTarget failed hr=0x%08X - chain skipped (no restore target)",
				(unsigned)hrGetRT);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return;
	}

	// Scissor is NOT part of SaveRawGeomStates: a scissor rect left enabled by
	// an earlier pass clips every fullscreen quad AND the classify wipe Clear
	// (D3D9 clips Clear to the scissor rect), leaving the rest of the targets
	// with the previous frame's content — the block-grid / stale-band class.
	// Capture enable + rect for the anomaly receipt, disable before any draw,
	// restore rect then enable AFTER the final render-target restore.
	DWORD oldScissorEnable = FALSE;
	RECT oldScissorRect = { 0, 0, 0, 0 };
	bool haveScissorEnable = SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &oldScissorEnable));
	bool haveScissorRect = false;
	if(SUCCEEDED(dev->GetScissorRect(&oldScissorRect)))
		haveScissorRect = true;
	if(!haveScissorEnable && dbglog_throttle("pc_scissor_get_fail"))
		dbglog("[PipeChain] GetRenderState(SCISSORTESTENABLE) failed - scissor enable restore skipped");
	if(oldScissorEnable && dbglog_throttle("pc_scissor"))
		dbglog("[PipeChain] anomaly: scissor(raw) enabled at entry enable=%lu rect=%ld,%ld,%ld,%ld -> disabled for chain",
			(unsigned long)oldScissorEnable, (long)oldScissorRect.left,
			(long)oldScissorRect.top, (long)oldScissorRect.right, (long)oldScissorRect.bottom);

	// Raw sampler states for the stages the chain writes (no rw twin): saved
	// so later WRAP/POINT-expecting passes are not left sampling clamped.
	DWORD s3AddrU = D3DTADDRESS_WRAP, s3AddrV = D3DTADDRESS_WRAP;
	DWORD s3Min = D3DTEXF_LINEAR, s3Mag = D3DTEXF_LINEAR, s3Mip = D3DTEXF_LINEAR;
	DWORD s4AddrU = D3DTADDRESS_WRAP, s4AddrV = D3DTADDRESS_WRAP;
	DWORD s4Min = D3DTEXF_LINEAR, s4Mag = D3DTEXF_LINEAR, s4Mip = D3DTEXF_LINEAR;
	// Per-slot capture flags: a partial GetSamplerState failure must not skip
	// restoring the slots that were captured.
	bool s3AddrUOk = SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_ADDRESSU, &s3AddrU));
	bool s3AddrVOk = SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_ADDRESSV, &s3AddrV));
	bool s3MinOk = SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_MINFILTER, &s3Min));
	bool s3MagOk = SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_MAGFILTER, &s3Mag));
	bool s3MipOk = SUCCEEDED(dev->GetSamplerState(3, D3DSAMP_MIPFILTER, &s3Mip));
	bool s4AddrUOk = SUCCEEDED(dev->GetSamplerState(4, D3DSAMP_ADDRESSU, &s4AddrU));
	bool s4AddrVOk = SUCCEEDED(dev->GetSamplerState(4, D3DSAMP_ADDRESSV, &s4AddrV));
	bool s4MinOk = SUCCEEDED(dev->GetSamplerState(4, D3DSAMP_MINFILTER, &s4Min));
	bool s4MagOk = SUCCEEDED(dev->GetSamplerState(4, D3DSAMP_MAGFILTER, &s4Mag));
	bool s4MipOk = SUCCEEDED(dev->GetSamplerState(4, D3DSAMP_MIPFILTER, &s4Mip));
	if(s3AddrUOk && s3AddrVOk && s3MinOk && s3MagOk &&
	   (s3AddrU != D3DTADDRESS_CLAMP || s3AddrV != D3DTADDRESS_CLAMP ||
	    s3Min != D3DTEXF_LINEAR || s3Mag != D3DTEXF_LINEAR) &&
	   dbglog_throttle("pc_samp"))
		dbglog("[PipeChain] anomaly: s3 sampler capture != CLAMP/LINEAR (saved/restored): u=%lu v=%lu min=%lu mag=%lu mip=%lu",
			(unsigned long)s3AddrU, (unsigned long)s3AddrV, (unsigned long)s3Min,
			(unsigned long)s3Mag, (unsigned long)s3Mip);

	// PS constant bank c0-c7 is overwritten by the chain (c0 pass/intensity,
	// c2 screen, c3 fb scale, c4 proj); save + restore through the rw writer
	// so following passes do not inherit it.
	float savedPSConsts[32];
	bool savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 8));

	dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	// Replace pass: ImmediateModeRenderStatesSet leaves vertex-alpha blending
	// on, so force ONE/ZERO + blend OFF on both layers (a leaked blend block
	// darkens/no-ops the whole chain and keeps last frame's blocks).
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);

	__try {
		g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
		// Keep the depth hook suspended for the WHOLE chain — pass 3 samples
		// depth too (the old code restored before pass 3 and fed it junk).
		DepthHook_Suspend();
		depthSuspended = true;

		// Stage-0 bind doctrine: force a NULL -> raster transition through the
		// rw cache so a stale cache/applied pair from a previous pass cannot
		// make the front-buffer set a no-op and leave s0 sampling NULL.
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
		_rwD3D9RenderStateFlushCache();

		RwD3D9SetPixelShaderConstant(2, screenP, 1);
		RwD3D9SetPixelShaderConstant(3, fbParams, 1);
		RwD3D9SetPixelShaderConstant(4, proj4, 1);

		// ---- Pass 0: Input -> texA (REMOVED: dead full-screen draw) ----
		// pass_input only wrote texA (scene RGB + normal edge in A), and texA is
		// overwritten by pass 2 (Mid-B) before anything reads it: pass 1 reads
		// the front buffer/normal/depth, pass 2 reads texB, pass 3 reads texA.
		// No shader in the chain samples texA between pass 0 and pass 2, and
		// Mid-B has no discard, so no pass-0 pixel can survive into pass 3.
		// IDR_PIPECHAIN_INPUTPS stays compiled/embedded for a future reader.

		bool chainOk = true;

		// ---- Pass 1: Mid-A -> texB (half-res intermediate) ----
		if(chainOk){
			HRESULT hrRT = dev->SetRenderTarget(0, g_pipeChainSurfB);
			if(FAILED(hrRT)){
				if(dbglog_throttle("pc_rt1_fail"))
					dbglog("[PipeChain] pass1 SetRenderTarget(B) failed hr=0x%08X - chain aborted", (unsigned)hrRT);
				chainOk = false;
			}else{
				dev->SetDepthStencilSurface(NULL);

				// Viewport + quad must match B exactly (UV mapping note above).
				D3DVIEWPORT9 midVP = { 0, 0, (DWORD)midW, (DWORD)midH, 0.0f, 1.0f };
				dev->SetViewport(&midVP);
				SetupFullscreenQuad((float)midW, (float)midH);

				float pipeP[4] = { 1.0f, 0.0f, intensity, 0.0f };
				RwD3D9SetPixelShaderConstant(0, pipeP, 1);

				RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)CPostEffects::pRasterFrontBuffer);
				dev->SetTexture(1, g_normalBufferTex);
				dev->SetTexture(2, g_ssaoDepthTex);
				dev->SetTexture(3, NULL);

				overrideIm2dPixelShader = PipeChain_MidAShader ? PipeChain_MidAShader : PipeChainShader;
				RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
				overrideIm2dPixelShader = nil;

				// Back to camera size for pass 2 (A) and pass 3 (back buffer).
				dev->SetViewport(&oldVP);
				SetupFullscreenQuad((float)scrW, (float)scrH);
			}
		}

		// ---- Pass 2: Mid-B -> texA (ping-pong) ----
		if(chainOk){
			HRESULT hrRT = dev->SetRenderTarget(0, g_pipeChainSurfA);
			if(FAILED(hrRT)){
				if(dbglog_throttle("pc_rt2_fail"))
					dbglog("[PipeChain] pass2 SetRenderTarget(A) failed hr=0x%08X - chain aborted", (unsigned)hrRT);
				chainOk = false;
			}else{
				dev->SetDepthStencilSurface(NULL);

				float pipeP[4] = { 2.0f, 0.0f, intensity, 0.0f };
				RwD3D9SetPixelShaderConstant(0, pipeP, 1);

				// Scene on stage 0
				RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)CPostEffects::pRasterFrontBuffer);
				dev->SetTexture(1, g_normalBufferTex);
				dev->SetTexture(2, g_ssaoDepthTex);
				// Intermediate (texB) on stage 3 — half-res sampled at full-screen
				// UV offsets, so force CLAMP/LINEAR (a POINT tuple turns the taps
				// into 2x2 block-grid cells).
				dev->SetTexture(3, texB);
				dev->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
				dev->SetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
				dev->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
				dev->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
				dev->SetSamplerState(3, D3DSAMP_MIPFILTER, D3DTEXF_NONE);

				overrideIm2dPixelShader = PipeChain_MidBShader ? PipeChain_MidBShader : PipeChainShader;
				RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
				overrideIm2dPixelShader = nil;
			}
		}

		// ---- Pass 3: Output -> back buffer (BRDF reflection composite) ----
		if(chainOk){
			// DS intentionally NOT re-bound: the depth hook is still suspended
			// and s2 samples INTZ (binding it as DS again would feedback-lock).
			// Z-test is off, so no depth buffer is needed for this draw.
			HRESULT hrRT = dev->SetRenderTarget(0, oldRT);
			if(FAILED(hrRT)){
				if(dbglog_throttle("pc_rt3_fail"))
					dbglog("[PipeChain] pass3 SetRenderTarget(oldRT) failed hr=0x%08X - chain aborted", (unsigned)hrRT);
				chainOk = false;
			}else{
				float pipeP[4] = { 3.0f, 0.0f, intensity, 0.0f };
				RwD3D9SetPixelShaderConstant(0, pipeP, 1);

				RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)CPostEffects::pRasterFrontBuffer);
				dev->SetTexture(1, g_normalBufferTex);
				dev->SetTexture(2, g_ssaoDepthTex);
				// Intermediate (texA) on stage 3
				dev->SetTexture(3, texA);
				dev->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
				dev->SetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
				dev->SetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
				dev->SetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
				dev->SetSamplerState(3, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
				// Classify pack on stage 4 — POINT so gloss/spec don't bleed
				// across silhouettes. Reflection kill-switch (INI:
				// SkyGfx.pipeChainReflEnable, W7-3): when off, bind the 1x1 pack0
				// dummy (pack.y/z=0 => reflection skipped in-shader) instead of the
				// classify RT — the blur/contrast chain keeps running. Fall back to
				// a 1x1 pack=0 dummy when the classify RT doesn't exist: an unbound
				// s4 samples undefined values in SM3.0 and garbage gloss/spec
				// passes the gate below as ink-blot reflections (pack 0 = no
				// reflection, fail-open).
				IDirect3DTexture9 *packTex = config->pipeChainReflEnable ? g_pipeChainClassifyTex : NULL;
				if(!packTex){
					packTex = GetPipeChainNoPackTex();
					if(packTex){
						if(dbglog_throttle("pc_noclassify"))
							dbglog("[PipeChain] pass3: reflEnable=%d classify RT %p, using pack0 dummy %p",
								config->pipeChainReflEnable, g_pipeChainClassifyTex, packTex);
						dev->SetTexture(4, packTex);
						dev->SetSamplerState(4, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
						dev->SetSamplerState(4, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
						dev->SetSamplerState(4, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
						dev->SetSamplerState(4, D3DSAMP_MINFILTER, D3DTEXF_POINT);
						dev->SetSamplerState(4, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
					}else{
						dev->SetTexture(4, NULL); // last resort (dummy creation failed)
					}
				}else{
					dev->SetTexture(4, packTex);
					dev->SetSamplerState(4, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
					dev->SetSamplerState(4, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
					dev->SetSamplerState(4, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
					dev->SetSamplerState(4, D3DSAMP_MINFILTER, D3DTEXF_POINT);
					dev->SetSamplerState(4, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
				}

				overrideIm2dPixelShader = PipeChain_OutputShader ? PipeChain_OutputShader : PipeChainShader;
				RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
				overrideIm2dPixelShader = nil;
			}
		}

		// Unbind INTZ from s2 before the hook re-binds it as DS (feedback-lock
		// guard, mirrors DrawSSAO_Overhaul/DrawHeightFog); the stage 1-4
		// cleanup below stays as the belt-and-braces unbind.
		dev->SetTexture(2, NULL);

		// Re-bind INTZ as DS before anything else touches sampler/RT state
		DepthHook_Restore();
		depthSuspended = false;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault

		if(dbglog_throttle("pc_crash"))
			dbglog("[PipeChain] crashed exception=0x%08X", GetExceptionCode());
		dev->SetTexture(2, NULL); // same unbind before the bail-out Restore
		if(depthSuspended)
			DepthHook_Restore(); // keep Suspend/Restore balanced on fault
		depthSuspended = false;
	}
	g_inGuardedIm2DPass = outerGuard;

	// Wipe the classify buffer for the NEXT frame (packs are re-emitted by
	// geometry every frame; stale packs would otherwise leak). Runs BEFORE
	// restoring the scissor test and with a CHECKED bind: if the bind fails
	// the old target (the live frame) is still bound and Clear would wipe it.
	// SEH-fenced so a fault here cannot skip the RT/ref restore below.
	__try {
		if(g_pipeChainClassifySurf){
			HRESULT hrClsRT = dev->SetRenderTarget(0, g_pipeChainClassifySurf);
			if(SUCCEEDED(hrClsRT)){
				HRESULT hrClr = dev->Clear(0, NULL, D3DCLEAR_TARGET, 0x00000000, 1.0f, 0.0f);
				if(FAILED(hrClr) && dbglog_throttle("pc_cls_clear_fail"))
					dbglog("[PipeChain] classify wipe Clear failed hr=0x%08X", (unsigned)hrClr);
			}else if(dbglog_throttle("pc_cls_wipe_rt_fail")){
				dbglog("[PipeChain] classify wipe SetRenderTarget failed hr=0x%08X - wipe skipped", (unsigned)hrClsRT);
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("pc_cls_wipe_fault"))
			dbglog("[PipeChain] classify wipe fault exception=0x%08X", GetExceptionCode());
	}

	// Restore phase SEH-fenced: a cleanup fault must still run the
	// SetRenderTarget(oldRT) restore and the oldRT/oldDS releases below.
	__try {
		// Restore the target FIRST (SetRenderTarget resets the viewport and scissor
		// rect for the new target), then DS, scissor rect/enable, then viewport and
		// the shared fullscreen quad (global state for the rest of the frame).
		HRESULT hrRestore = dev->SetRenderTarget(0, oldRT);
		if(FAILED(hrRestore) && dbglog_throttle("pc_restore_fail"))
			dbglog("[PipeChain] restore SetRenderTarget failed hr=0x%08X", (unsigned)hrRestore);
		if(haveDS)
			dev->SetDepthStencilSurface(oldDS);
		if(haveScissorRect)
			dev->SetScissorRect(&oldScissorRect);
		if(haveScissorEnable)
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, oldScissorEnable);
		dev->SetViewport(&oldVP);
		SetupFullscreenQuad((float)scrW, (float)scrH);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("pc_restore_fault"))
			dbglog("[PipeChain] restore fault exception=0x%08X", GetExceptionCode());
	}

	__try {
		// Replay the saved PS constant bank through the rw writer so cached copies
		// stay in sync with the device.
		if(savedPSConstsValid){
			for(int i = 0; i < 8; i++)
				RwD3D9SetPixelShaderConstant(i, &savedPSConsts[4 * i], 1);
		}

		CPostEffects::ImmediateModeRenderStatesReStore();
		if(rawGeomSaved){
			RestoreRawGeomStates(rawGeom);
			rawGeomSaved = false;
		}

		// Restore the captured raw sampler state (L3 has no rw twin) before the
		// texture unbinds; only slots whose capture succeeded.
		if(s3AddrUOk) dev->SetSamplerState(3, D3DSAMP_ADDRESSU, s3AddrU);
		if(s3AddrVOk) dev->SetSamplerState(3, D3DSAMP_ADDRESSV, s3AddrV);
		if(s3MinOk) dev->SetSamplerState(3, D3DSAMP_MINFILTER, s3Min);
		if(s3MagOk) dev->SetSamplerState(3, D3DSAMP_MAGFILTER, s3Mag);
		if(s3MipOk) dev->SetSamplerState(3, D3DSAMP_MIPFILTER, s3Mip);
		if(s4AddrUOk) dev->SetSamplerState(4, D3DSAMP_ADDRESSU, s4AddrU);
		if(s4AddrVOk) dev->SetSamplerState(4, D3DSAMP_ADDRESSV, s4AddrV);
		if(s4MinOk) dev->SetSamplerState(4, D3DSAMP_MINFILTER, s4Min);
		if(s4MagOk) dev->SetSamplerState(4, D3DSAMP_MAGFILTER, s4Mag);
		if(s4MipOk) dev->SetSamplerState(4, D3DSAMP_MIPFILTER, s4Mip);

		// Cleanup: clear raw sampler binds AND the rw cache's stage-0 raster (a
		// leaked raw bind leaves the next pass sampling NULL).
		dev->SetTexture(0, NULL);
		dev->SetTexture(1, NULL);
		dev->SetTexture(2, NULL);
		dev->SetTexture(3, NULL);
		dev->SetTexture(4, NULL);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		if(dbglog_throttle("pc_cleanup_fault"))
			dbglog("[PipeChain] cleanup fault exception=0x%08X", GetExceptionCode());
	}

	if(oldRT) oldRT->Release();
	if(oldDS) oldDS->Release();

	if(dbglog_throttle("pc_ok")){
		dbglog("[PipeChain] ran: intensity=%.2f classify=%p fb=(%.4f,%.4f) classifyBegins=%d",
			intensity, g_pipeChainClassifySurf,
			fbParams[0], fbParams[1], classifyBegins); // grab+reset at entry: this-frame count
	}

	// Debug dump: after pipe chain
	DumpCurrentRT("after_pipechain");
}
