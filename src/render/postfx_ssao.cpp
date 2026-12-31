// =============================================================================
// postfx_ssao.cpp - SSAO pass + compact SSAO resource lifecycles split out of
// postfx.cpp: ssaoRaster, InitSSAOResources, ReleaseSSAOOverhaulResources,
// InitSSAOOverhaulResources, SSAOEnsureSpanTargetInited, ValidateSSAOOutput
// and CPostEffects::DrawSSAO.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved
// definition is byte-identical to the original (plus this header). Linkage
// edits in this step: `static` stripped from InitSSAOOverhaulResources,
// SSAOEnsureSpanTargetInited and ValidateSSAOOutput (declared in
// postfx_internal.h under the postfx_ssao.cpp seam); InitSSAOResources and
// ReleaseSSAOOverhaulResources were already external. In the residue,
// `static` was stripped from the SSAO-overhaul shared state this TU touches
// (g_ssaoQuarterRaster/TexRW, g_ssaoBlurTempRaster/TexRW, g_ssaoHistoryValid,
// g_ssaoQuarterW/H, s_ssaoInitedBlurRas/OutRas) and declared in
// postfx_internal.h; their definitions stay in postfx.cpp until the
// postfx_ssao_overhaul.cpp step.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "depthhook.h"

// SSAO/SMAA
static RwRaster *ssaoRaster = nil;

// Finite test (NaN fails the self-compare, +/-Inf fails the magnitude bound) -
// same idiom as depthPrepass.cpp / fp_upload.cpp. Guards the camera near/far
// and config values that feed the SSAO shader constants.
static bool SsaoFiniteFloat(float v)
{
	return (v == v) && v <= 3.402823466e+38f && v >= -3.402823466e+38f;
}

// ValidateSSAOOutput bounded-window state. File-scope so the reset path can
// clear it: a raster recreated at the same heap address would otherwise look
// unchanged and skip the first-3-composites validation window.
static RwRaster *s_ssaoValidatedRas = NULL;
static int s_ssaoValidateCount = 0;

void InitSSAOResources(void)
{
	// Register once (idempotent): drop the cached depth alias the instant
	// depthhook releases/replaces INTZ instead of noticing it next refresh.
	DepthHook_RegisterIntzRecreateCallback(OnIntzRecreated);

	// Validate the borrowed depth alias first (cheap when unchanged).
	RefreshSSAODepthAlias();

	// If noise exists, the remaining resources are already initialised.
	if(g_ssaoNoiseTex)
		return;

	// Noise fill bookkeeping for the __except below: a fault after the texture
	// was created must not leave the latch non-NULL (blocks retries) or a
	// locked rect behind. volatile: written in __try, read in __except.
	volatile bool noiseLocked = false;
	volatile bool noiseReady = false;
	__try {
		dbglog("InitSSAOResources: start");
		IDirect3DDevice9 *dev = d3d9device;
		if(dev == NULL){ dbglog("InitSSAOResources: no dev"); return; }
		if(Scene.camera == NULL){ dbglog("InitSSAOResources: no camera"); return; }
		RwRaster *camRas = RwCameraGetRaster(Scene.camera);
		if(camRas == NULL){ dbglog("InitSSAOResources: no camRas"); return; }
		int w = camRas->width;
		int h = camRas->height;
		dbglog("InitSSAOResources: camRas %dx%d", w, h);

		{
			IDirect3DTexture9 *noiseTex = NULL;
			HRESULT hrNoise = dev->CreateTexture(4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &noiseTex, NULL);
			if(FAILED(hrNoise) || !noiseTex){
				if(noiseTex) noiseTex->Release();
				dbglog("InitSSAOResources: CreateTexture noise 4x4 MANAGED failed");
				return;
			}
			g_ssaoNoiseTex = noiseTex;
		}
		dbglog("InitSSAOResources: noise texture created (pool=MANAGED)");
		D3DLOCKED_RECT lr;
		if(FAILED(g_ssaoNoiseTex->LockRect(0, &lr, NULL, 0))){
			dbglog("InitSSAOResources: LockRect noise failed");
			// Release so the g_ssaoNoiseTex latch at the top of this function
			// can't block retries forever: leaving it non-NULL made the
			// failure permanent for the session.
			g_ssaoNoiseTex->Release();
			g_ssaoNoiseTex = NULL;
			return;
		}
		noiseLocked = true;
		for(int y = 0; y < 4; y++){
			for(int x = 0; x < 4; x++){
				float rx = (rand()/(float)RAND_MAX)*2.0f - 1.0f;
				float ry = (rand()/(float)RAND_MAX)*2.0f - 1.0f;
				float len = sqrtf(rx*rx + ry*ry);
				if(len > 1.0f){ rx /= len; ry /= len; }
				((DWORD*)((BYTE*)lr.pBits + y*lr.Pitch))[x] =
					D3DCOLOR_ARGB(0, (int)((rx+1)*127.5f), (int)((ry+1)*127.5f), 0);
			}
		}
		g_ssaoNoiseTex->UnlockRect(0);
		noiseLocked = false;
		noiseReady = true;
		dbglog("InitSSAOResources: noise texture filled");

		// Use depthhook's INTZ texture if available (it's bound as DS by the vtable hook)
		// This is the primary path — depthhook's INTZ has real depth data written by the game.
		// Generation-checked accessor: only a complete, live pair is handed out.
		unsigned intzGen = 0;
		IDirect3DTexture9 *intzTex = DepthHook_GetDepthTexture(&intzGen);
		if(intzTex) {
			g_ssaoDepthTex = intzTex;
			g_ssaoDepthSurf = DepthHook_GetDepthSurface(&intzGen);
			s_ssaoDepthGen = intzGen;
			s_ssaoDepthAliased = true;
			dbglog("InitSSAOResources: using depthhook INTZ depth texture %dx%d", w, h);
			CreatePrevDepthTexture(dev, w, h);
			dbglog("InitSSAOResources: done");
			return;
		}

		// Fallback: depthhook not available.
		// If the depth hook is disabled by config there is no INTZ bound as the
		// depth-stencil, so a standalone INTZ would never receive depth writes
		// and consumers would only read garbage. Leave g_ssaoDepthTex NULL:
		// every consumer already bails on NULL, i.e. SSAO/SSS degrade to off.
		if(!config || DepthHook_IsDepthUnavailable()) {
			dbglog("InitSSAOResources: depth hook removed - no depth texture, consumers disabled");
			return;
		}
		IDirect3D9 *d3d = NULL;
		if(SUCCEEDED(dev->GetDirect3D(&d3d)) && d3d){
			dbglog("InitSSAOResources: checking INTZ support (fallback, no depthhook)");
			HRESULT hr = d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
				D3DFMT_X8R8G8B8, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE,
				(D3DFORMAT)MAKEFOURCC('I','N','T','Z'));
			if(SUCCEEDED(hr)){
				dbglog("InitSSAOResources: INTZ supported, creating depth texture (fallback)");
				hr = dev->CreateTexture(w, h, 1, D3DUSAGE_DEPTHSTENCIL,
					(D3DFORMAT)MAKEFOURCC('I','N','T','Z'),
					D3DPOOL_DEFAULT, &g_ssaoDepthTex, NULL);
				if(SUCCEEDED(hr)){
					hr = g_ssaoDepthTex->GetSurfaceLevel(0, &g_ssaoDepthSurf);
					if(FAILED(hr) || !g_ssaoDepthSurf){
						dbglog("InitSSAOResources: fallback GetSurfaceLevel failed hr=0x%08X", hr);
						g_ssaoDepthSurf = NULL;
						g_ssaoDepthTex->Release();
						g_ssaoDepthTex = NULL;
					} else {
						dbglog("InitSSAOResources: INTZ depth texture created OK (fallback)");
						CreatePrevDepthTexture(dev, w, h);
						d3d->Release();
						dbglog("InitSSAOResources: done");
						return;
					}
				}else{
					dbglog("InitSSAOResources: CreateTexture INTZ failed hr=0x%08X", hr);
				}
			}else{
				dbglog("InitSSAOResources: INTZ format not supported, SSAO disabled");
			}
			d3d->Release();
		}
		if(!g_ssaoDepthTex){
			dbglog("InitSSAOResources: SSAO disabled - depth texture not available");
			return;
		}
		dbglog("InitSSAOResources: done");
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("InitSSAOResources crashed! exception=0x%08X", GetExceptionCode());
		// Fault during the noise fill: unlock/release so the latch at the top
		// of this function can retry next call instead of blocking forever.
		if(!noiseReady && g_ssaoNoiseTex){
			if(noiseLocked)
				g_ssaoNoiseTex->UnlockRect(0);
			noiseLocked = false;
			g_ssaoNoiseTex->Release();
			g_ssaoNoiseTex = NULL;
		}
	}
}

void ReleaseSSAOOverhaulResources(void){
	for(int i = 0; i < 2; i++){
		// RwTexture owns its raster: destroy the texture only (see
		// ReleaseTexOwnedRaster) - a second RwRasterDestroy double-frees.
		ReleaseTexOwnedRaster(&g_ssaoQuarterTexRW[i], &g_ssaoQuarterRaster[i]);
	}
	ReleaseTexOwnedRaster(&g_ssaoBlurTempTexRW, &g_ssaoBlurTempRaster);
	s_ssaoInitedBlurRas = NULL;
	s_ssaoValidatedRas = NULL;
	s_ssaoValidateCount = 0;
	g_ssaoHistoryValid = false;
	g_ssaoQuarterW = g_ssaoQuarterH = 0;
}

void InitSSAOOverhaulResources(void){
	// Every pool target AND its RwTexture wrapper must be alive: a raster with
	// a missing wrapper would later be read through an unbound stage.
	bool allAlive = g_ssaoQuarterRaster[0] && g_ssaoQuarterRaster[1] &&
	                g_ssaoQuarterTexRW[0] && g_ssaoQuarterTexRW[1] &&
	                g_ssaoBlurTempRaster && g_ssaoBlurTempTexRW;
	if(allAlive)
		return;

	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!camRas) return;

	int qw = (camRas->width + 3) / 4;
	int qh = (camRas->height + 3) / 4;
	if(qw < 1) qw = 1;
	if(qh < 1) qh = 1;

	ReleaseSSAOOverhaulResources();

	// SEH fence: RwRasterCreate/RwTextureCreate mid-frame can fault (0x7F9ECB
	// class); release the whole partial set and retry next frame.
	__try {
	for(int i = 0; i < 2; i++){
		g_ssaoQuarterRaster[i] = RwRasterCreate(qw, qh, camRas->depth, rwRASTERTYPECAMERATEXTURE);
		if(!g_ssaoQuarterRaster[i]){
			dbglog("[SSAO] Failed to create quarter raster %d", i);
			ReleaseSSAOOverhaulResources();
			return;
		}
		g_ssaoQuarterTexRW[i] = RwTextureCreate(g_ssaoQuarterRaster[i]);
		if(!g_ssaoQuarterTexRW[i]){
			dbglog("[SSAO] Failed to create quarter texture %d", i);
			ReleaseSSAOOverhaulResources();
			return;
		}
		RwTextureSetFilterMode(g_ssaoQuarterTexRW[i], rwFILTERLINEAR);
		RwTextureSetAddressingU(g_ssaoQuarterTexRW[i], rwTEXTUREADDRESSCLAMP);
		RwTextureSetAddressingV(g_ssaoQuarterTexRW[i], rwTEXTUREADDRESSCLAMP);
	}

	g_ssaoBlurTempRaster = RwRasterCreate(qw, qh, camRas->depth, rwRASTERTYPECAMERATEXTURE);
	if(!g_ssaoBlurTempRaster){
		dbglog("[SSAO] Failed to create blur temp raster");
		ReleaseSSAOOverhaulResources();
		return;
	}
	g_ssaoBlurTempTexRW = RwTextureCreate(g_ssaoBlurTempRaster);
	if(!g_ssaoBlurTempTexRW){
		dbglog("[SSAO] Failed to create blur temp texture");
		ReleaseSSAOOverhaulResources();
		return;
	}
	RwTextureSetFilterMode(g_ssaoBlurTempTexRW, rwFILTERLINEAR);
	RwTextureSetAddressingU(g_ssaoBlurTempTexRW, rwTEXTUREADDRESSCLAMP);
	RwTextureSetAddressingV(g_ssaoBlurTempTexRW, rwTEXTUREADDRESSCLAMP);

	g_ssaoQuarterW = qw;
	g_ssaoQuarterH = qh;
	g_ssaoHistoryValid = false;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[SSAO] InitSSAOOverhaulResources FAULT code=0x%08X - partial set released", GetExceptionCode());
		ReleaseSSAOOverhaulResources();
	}
}

// One-time D3D9 render-target surface init for an SSAO intermediate raster
// that DrawSSAO_Overhaul binds with guardedSetRT inside its single camera span
// instead of a per-pass camera BeginUpdate. A CAMERATEXTURE raster has no RT
// surface until the camera driver has begun on it once
// (RasterEnsureSurfaceReady doctrine), so begin/end ONCE at first use and
// cache the raster pointer. On failure *cache stays NULL and the next frame
// retries. Must be called outside any active CameraScope span.
void SSAOEnsureSpanTargetInited(RwRaster **cache, RwRaster *ras, const char *tag)
{
	if(!cache || !ras || *cache == ras)
		return;
	CameraScope initScope;
	cameraScopeInit(&initScope, tag);
	if(cameraScopeBegin(&initScope, Scene.camera, ras, tag))
		*cache = ras;
	cameraScopeEnd(&initScope);
}

// Throttled AO-output validation: read back a sparse grid from the occlusion
// RT and fail-open (skip the multiply composite) if it is near-black — under
// SRCBLEND=ZERO/DESTBLEND=SRCCOLOR a black AO texture *replaces* the whole
// scene with black. Reuses the DumpRasterToBMP GetRenderTargetData pattern,
// but runs regardless of postfxDumpDebug because it is a safety gate, not a
// debug dump. GetRenderTargetData is a full pipeline stall, so it is bounded
// to the first 3 composites after the AO output raster is (re)created (catch
// immediate failures) and never runs again in steady state. postfxDumpDebug=1
// keeps validating every frame for diagnosis. The old periodic every-60-frames
// probe (~2s) caused a recurring hitch and is gone.
// Returns true = composite may proceed.
bool ValidateSSAOOutput(IDirect3DSurface9 *aoRT)
{
		// New AO output raster (resolution change / device reset / overhaul
	// re-init): restart the bounded validation window.
	if(g_ssaoOutputRaster != s_ssaoValidatedRas){
		s_ssaoValidatedRas = g_ssaoOutputRaster;
		s_ssaoValidateCount = 0;
	}
	if(!aoRT)
		return true; // no surface captured — can't verify, don't block
	if(!(config && config->postfxDumpDebug) && s_ssaoValidateCount >= 3)
		return true; // steady state: no readback stall
	s_ssaoValidateCount++;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return true;

	D3DSURFACE_DESC desc;
	if(FAILED(aoRT->GetDesc(&desc)) || desc.Width < 1 || desc.Height < 1)
		return true;
	IDirect3DSurface9 *sysSurf = NULL;
	if(FAILED(dev->CreateOffscreenPlainSurface(desc.Width, desc.Height,
			D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sysSurf, NULL)) || !sysSurf)
		return true;
	if(FAILED(dev->GetRenderTargetData(aoRT, sysSurf))){
		sysSurf->Release();
		return true; // readback failed — don't skip the composite on a glitch
	}
	D3DLOCKED_RECT lr;
	if(FAILED(sysSurf->LockRect(&lr, NULL, D3DLOCK_READONLY))){
		sysSurf->Release();
		return true;
	}
	// Sparse 16x16 grid of the red channel (AO output is greyscale)
	float amin = 1.0f, amax = 0.0f, asum = 0.0f;
	int count = 0;
	for(int gy = 0; gy < 16; gy++){
		int y = (int)((size_t)gy * (desc.Height - 1) / 15);
		const BYTE *row = (const BYTE*)lr.pBits + (size_t)y * lr.Pitch;
		for(int gx = 0; gx < 16; gx++){
			int x = (int)((size_t)gx * (desc.Width - 1) / 15);
			float a = row[x * 4 + 2] / 255.0f; // A8R8G8B8 -> R
			if(a < amin) amin = a;
			if(a > amax) amax = a;
			asum += a;
			count++;
		}
	}
	sysSurf->UnlockRect();
	sysSurf->Release();

	// Healthy AO: mostly white (avg ~0.7+). avg < 0.02 = effectively all
	// black -> the multiply would black out the frame -> fail open.
	float aavg = asum / (float)count;
	bool ok = (aavg >= 0.02f);
	if(dbglog_throttle("ssao_aoval"))
		dbglog("[PostFX] SSAO ao validate: min=%.3f max=%.3f avg=%.3f -> %s",
			amin, amax, aavg, ok ? "composite" : "SKIP (near-black, fail-open)");
	return ok;
}

void
CPostEffects::DrawSSAO(void)
{
	RefreshSSAODepthAlias(); // depthhook may have recreated INTZ mid-frame
	if(IsGameInMenuOrPaused()) return;
	if(postfx_lf()) return;
	if(dbglog_throttle( "ssao_enter"))
		dbglog("[PostFX] DrawSSAO ENTER ssaoEnable=%d SSAO=%p", config->ssaoEnable, SSAO);
	if(!config->ssaoEnable || !SSAO){
		if(dbglog_throttle( "ssao_bail"))
			dbglog("[PostFX] DrawSSAO bailing: ssaoEnable=%d SSAO=%p", config->ssaoEnable, SSAO);
		return;
	}

	// Declared before __try so the __except path can restore them too.
	// dev is hoisted for the handler's sampler unbind; camScope is POD (no
	// ctor/dtor) so this __try stays C2712-safe, and its end() is idempotent
	// so the __except path can call it after any fault.
	IDirect3DDevice9 *dev = d3d9device;
	CameraScope camScope;
	cameraScopeInit(&camScope, "ssao_ao_pass");
	DWORD rawGeom[9];
	bool rawGeomSaved = false;
	bool imStored = false; // set after ImmediateModeRenderStatesStore
	// True only while DepthHook_Suspend's window is open (envmap sphere span
	// style flag): the __except must not Restore if the fault hit before the
	// Suspend ran, or it would close an outer pass's window / warn unbalanced.
	volatile bool depthSuspended = false;
	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatches below
	// The AO output surface captured for the post-pass readback validation. POD
	// and hoisted (volatile, so SEH keeps it across a fault) so the __except path
	// can release it too: declared inside __try, a fault after GetRenderTarget
	// leaked the COM reference.
	IDirect3DSurface9 *volatile aoRT = NULL;
	// State captured before the guarded span and replayed on both exits:
	// PS c0-c2 (uploaded below), the raw stage 0-2 sampler address modes, and
	// the scissor enable (disabled for the pass; a live scissor would clip
	// the AO pass/composite quads).
	float savedPS[12];
	bool psConstSaved = false;
	DWORD savedSampU[3] = { D3DTADDRESS_WRAP, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP };
	DWORD savedSampV[3] = { D3DTADDRESS_WRAP, D3DTADDRESS_WRAP, D3DTADDRESS_WRAP };
	bool samplerSaved = false;
	DWORD savedScissor = FALSE;
	bool scissorSaved = false;
	if(dev){
		psConstSaved = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPS, 3));
		scissorSaved = SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &savedScissor));
		samplerSaved = true;
		for(int s = 0; s < 3; s++){
			if(FAILED(dev->GetSamplerState(s, D3DSAMP_ADDRESSU, &savedSampU[s])) ||
			   FAILED(dev->GetSamplerState(s, D3DSAMP_ADDRESSV, &savedSampV[s])))
				samplerSaved = false;
		}
	}

	__try {
		if(dev == NULL){ dbglog("[PostFX] DrawSSAO bailing: dev is NULL"); return; }
		if(Scene.camera == NULL){ dbglog("[PostFX] DrawSSAO bailing: Scene.camera is NULL"); return; }
		RwRaster *camRas = RwCameraGetRaster(Scene.camera);
		if(camRas == NULL){ dbglog("[PostFX] DrawSSAO bailing: camRas is NULL"); return; }
		int w = camRas->width;
		int h = camRas->height;
		if(w < 1 || h < 1){
			if(dbglog_throttle("ssao_badcam"))
				dbglog("[PostFX] DrawSSAO bailing: camRas dims %dx%d invalid", w, h);
			return;
		}

		InitSSAOResources();

		if(!g_ssaoNoiseTex || !g_ssaoDepthTex){
			if(config->diagLevel <= 0)
				dbglog("[PostFX] DrawSSAO bailing: noiseTex=%p depthTex=%p", g_ssaoNoiseTex, g_ssaoDepthTex);
			return;
		}

		if(!g_ssaoOutputRaster || g_ssaoOutputRaster->width != w || g_ssaoOutputRaster->height != h){
			// Guarded create; on fault/failure keep the previous raster and
			// skip this pass instead of binding a half-created target.
			RwRaster *newOut = guardedCreateCameraTexture(w, h, camRas->depth, "ssaoOutput");
			if(!newOut){
				if(dbglog_throttle("ssaoOut_create_fail"))
					dbglog("[PostFX] DrawSSAO: output raster creation failed - keeping %p, skipping pass", g_ssaoOutputRaster);
				return;
			}
			if(g_ssaoOutputRaster) RwRasterDestroy(g_ssaoOutputRaster);
			g_ssaoOutputRaster = newOut;
			s_ssaoInitedOutRas = NULL; // new raster: RT surface must be re-initialized once
		}

		// Save raw geometry states BEFORE Suspend (it writes raw ZENABLE)
		rawGeomSaved = SaveRawGeomStates(rawGeom);
		// No early returns past this point: scissor disabled for the whole
		// pass and restored on both exits below.
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);

		// Suspend depth hook so g_ssaoDepthTex can be sampled while not bound as DS
		DepthHook_Suspend();
		depthSuspended = true;

		ImmediateModeRenderStatesStore();
		imStored = true;
		ImmediateModeRenderStatesSet();

		// Render SSAO occlusion to output raster. Checked begin: on failure the
		// helper retries on the original raster and we skip the pass draws.
		bool ssaoPassOk = cameraScopeBegin(&camScope, Scene.camera, g_ssaoOutputRaster, "ssao_ao_pass");
		if(ssaoPassOk){
			// White-clear the occlusion target: if the pass is skipped or fails
			// mid-frame the composite multiplies by 1.0 (graceful no-op) instead
			// of stale/garbage data — SSAO must degrade to "off", never black.
			dev->Clear(0, NULL, D3DCLEAR_TARGET, 0xFFFFFFFF, 1.0f, 0);

			// Capture the AO output surface while bound for the post-pass readback
			// validation (fail-open gate on the multiply composite below).
			IDirect3DSurface9 *aoCapture = NULL;
			dev->GetRenderTarget(0, &aoCapture);
			aoRT = aoCapture;
		}

		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwD3D9SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
		RwD3D9SetRenderState(D3DRS_ZENABLE, FALSE);
		RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

		dev->SetTexture(0, g_ssaoDepthTex);
		dev->SetTexture(1, g_ssaoNoiseTex);
		dev->SetTexture(2, g_normalBufferTex);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
		dev->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);

		// Finite/bounded params: NaN/Inf would ship straight into the shader
		// (NaN propagates as black in SM3.0). Same domains as main_config.
		float radius = (SsaoFiniteFloat(config->ssaoRadius) && config->ssaoRadius > 0.0f) ? config->ssaoRadius : 1.0f;
		if(radius > 100.0f) radius = 100.0f;
		float power = (SsaoFiniteFloat(config->ssaoPower) && config->ssaoPower > 0.0f) ? config->ssaoPower : 2.0f;
		if(power < 0.5f) power = 0.5f;
		if(power > 4.0f) power = 4.0f;
		float noiseScale = 4.0f / max((float)w, 1.0f);
		// c0.w: grain frame counter (SSAO.hlsl fmods it by 64). Drives the
		// film-grain-matched AO dither so it crawls instead of being static.
		float params[4] = { radius, power, noiseScale, (float)RWSRCGLOBAL(renderFrame) };
		RwD3D9SetPixelShaderConstant(0, params, 1);

		float screenSize[4] = { (float)w, (float)h, 1.0f/max((float)w, 1e-7f), 1.0f/max((float)h, 1e-7f) };
		RwD3D9SetPixelShaderConstant(1, screenSize, 1);

		RwCamera *cam = Scene.camera;
		float n = cam->nearPlane;
		float f = cam->farPlane;
		if(!SsaoFiniteFloat(n) || n < 0.0f) n = 0.1f;
		if(!SsaoFiniteFloat(f) || f <= n) f = n + 1.0f;
		float rx = SsaoFiniteFloat(cam->recipViewWindow.x) ? cam->recipViewWindow.x : 1.0f;
		float ry = SsaoFiniteFloat(cam->recipViewWindow.y) ? cam->recipViewWindow.y : 1.0f;
		float denom = max(f - n, 1e-7f);
		float projInfo[4] = { rx, ry, -n * f / denom, f / denom };
		RwD3D9SetPixelShaderConstant(2, projInfo, 1);

		if(ssaoPassOk){
			// RT-sized white quad: correct UV 0..1 on this raster, white vertex
			// colour so the fixed-function composite can't modulate to black.
			SetupFullscreenQuad((float)w, (float)h);

			g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
			overrideIm2dPixelShader = SSAO;
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
			overrideIm2dPixelShader = nil;
			g_inGuardedIm2DPass = outerGuard;
		}

		// Restore original camera raster (checked begin; idempotent)
		cameraScopeEnd(&camScope);

		// Unbind SSAO samplers (s0-s2) so g_ssaoDepthTex doesn't leak past
		// DepthHook_Restore and stay bound while INTZ is re-bound as DS
		// (feedback lock risk), mirroring DrawSSAO_Overhaul/DrawHeightFog.
		dev->SetTexture(0, NULL);
		dev->SetTexture(1, NULL);
		dev->SetTexture(2, NULL);
		// Re-sync RW's per-stage texture cache with the raw binds above (a
		// stale cache entry would make a later RwD3D9SetTexture no-op).
		for(int s = 0; s < 3; s++)
			RwD3D9SetTexture(NULL, s);

		// Restore depth hook (re-binds INTZ as DS, re-enables Z)
		DepthHook_Restore();
		depthSuspended = false;

		// Photoshop-multiply contract: final = scene x aoTexture, white =
		// no occlusion. Fail-open: skip the composite entirely if the readback
		// says the AO buffer is near-black (a black texture under
		// ZERO/SRCCOLOR *replaces* the scene with black).
		bool aoOk = ssaoPassOk && ValidateSSAOOutput(aoRT);
		if(dbglog_throttle("ssao_comp"))
			dbglog("[PostFX] DrawSSAO composite: raster=%p aoOk=%d",
				g_ssaoOutputRaster, (int)aoOk);
		if(aoRT){ aoRT->Release(); aoRT = NULL; }

		if(aoOk){
			// Set blend through the RW cache FIRST (VERTEXALPHAENABLE /
			// SRCBLEND / DESTBLEND): RwIm2D re-emits cached states at draw
			// time and would clobber raw-only D3D9 factors set before the
			// draw — the old raw-only sequence is how the multiply could
			// silently degrade to a plain replace (showing the AO texture
			// alone / black). Mirror the factors with raw calls immediately
			// before the draw as a second layer.
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, g_ssaoOutputRaster);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDZERO);        // src factor dropped
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDSRCCOLOR);   // dest x src = multiply
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
			RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
			RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);

			// White RT-sized quad — NOT colorfilterVerts (emissiveColor=0 would
			// modulate the SSAO texture to black and zero the whole scene).
			g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
			g_inGuardedIm2DPass = outerGuard;

			// Restore blend defaults through the RW cache too (keep it coherent
			// with the D3D9 state before ImmediateModeRenderStatesReStore)
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		}else if(dbglog_throttle("ssao_skipped"))
			dbglog("[PostFX] DrawSSAO: multiply composite SKIPPED (AO buffer near-black — fail-open)");

		if(samplerSaved){
			for(int s = 0; s < 3; s++){
				dev->SetSamplerState(s, D3DSAMP_ADDRESSU, savedSampU[s]);
				dev->SetSamplerState(s, D3DSAMP_ADDRESSV, savedSampV[s]);
			}
		}
		if(psConstSaved)
			dev->SetPixelShaderConstantF(0, savedPS, 3);
		if(scissorSaved)
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
		ImmediateModeRenderStatesReStore();
		if(rawGeomSaved){
			RestoreRawGeomStates(rawGeom);
			rawGeomSaved = false;
		}
		if(config->diagLevel <= 0)
			dbglog("[PostFX] DrawSSAO completed successfully");
	} __except(EXCEPTION_EXECUTE_HANDLER){
		g_inGuardedIm2DPass = outerGuard;	// SEH: the clears after the raw Im2D dispatches are skipped on fault
		overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault

		dbglog("[PostFX] DrawSSAO CRASHED exception=0x%08X", GetExceptionCode());
		// Release the hoisted AO surface: the fault skipped the success-path Release.
		if(aoRT){ aoRT->Release(); aoRT = NULL; }
		// Fault path, in restore order:
		// 1. Unbind the sampled stages (s0-s2) BEFORE the depth hook re-binds
		//    INTZ as depth-stencil, else INTZ is bound as texture AND DS in the
		//    same draw (feedback lock). Mirrors the success-path unbind.
		if(dev){
			dev->SetTexture(0, NULL);
			dev->SetTexture(1, NULL);
			dev->SetTexture(2, NULL);
			for(int s = 0; s < 3; s++)
				RwD3D9SetTexture(NULL, s);
			if(samplerSaved){
				for(int s = 0; s < 3; s++){
					dev->SetSamplerState(s, D3DSAMP_ADDRESSU, savedSampU[s]);
					dev->SetSamplerState(s, D3DSAMP_ADDRESSV, savedSampV[s]);
				}
			}
		}
		// 2. Re-establish the camera. A fault inside the pass leaves the update
		//    open on the temporary SSAO raster; a fault between EndUpdate and
		//    BeginUpdate leaves it closed (stranded). cameraScopeEnd() is
		//    idempotent and SEH-contained: it closes the update if open, puts
		//    the original raster back and re-begins it (checked).
		cameraScopeEnd(&camScope);
		// 3. Restore the depth hook LAST (re-binds INTZ as DS, re-enables Z) -
		//    only if the Suspend window was actually opened (a fault before it
		//    must not close an outer pass's window).
		if(depthSuspended)
			DepthHook_Restore(); // Restore depth hook on bail to keep Suspend/Restore balanced
		depthSuspended = false;
		if(dev){
			if(psConstSaved)
				dev->SetPixelShaderConstantF(0, savedPS, 3);
			if(scissorSaved)
				dev->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
		}
		// ReStore BEFORE the raw restore (same order as the normal exit): a fault
		// between the composite's rw SRCBLEND=ZERO/DESTBLEND=SRCCOLOR sets and
		// their restore left the rw cache holding the multiply factors — the raw
		// restore alone cannot fix layer (1), and the next RwIm2D draw re-emits
		// the cached ZERO/SRCCOLOR over the world pass.
		if(imStored)
			ImmediateModeRenderStatesReStore();
		if(rawGeomSaved)
			RestoreRawGeomStates(rawGeom);
	}
}
