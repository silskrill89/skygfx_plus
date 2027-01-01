// =============================================================================
// postfx_ssao_overhaul.cpp - SSAO overhaul (quarter-res temporal pipeline) split
// out of postfx.cpp: overhaul globals (g_ssaoQuarter*/g_ssaoBlurTemp*/g_ssaoFrameIndex/
// g_ssaoHistoryValid/g_ssaoQuarterW/H/s_ssaoInited*) and DrawSSAO_Overhaul.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved
// definition is byte-identical to the original (plus this header). Linkage
// edits in this step: `static` stripped from g_ssaoFrameIndex and
// DrawSSAO_Overhaul (declared in postfx_internal.h under the
// postfx_ssao_overhaul.cpp seam); the other overhaul globals were already
// external from the postfx_ssao.cpp step. This TU uses postfx_ssao.cpp's
// InitSSAOOverhaulResources/InitSSAOResources/ReleaseSSAOOverhaulResources/
// SSAOEnsureSpanTargetInited/ValidateSSAOOutput via postfx_internal.h.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_receipts.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "depthhook.h"

// SSAO overhaul — quarter-res temporal pipeline
RwRaster *g_ssaoQuarterRaster[2] = {NULL, NULL};
RwTexture *g_ssaoQuarterTexRW[2] = {NULL, NULL};
RwRaster *g_ssaoBlurTempRaster = NULL;
RwTexture *g_ssaoBlurTempTexRW = NULL;
int g_ssaoFrameIndex = 0;
bool g_ssaoHistoryValid = false;
int g_ssaoQuarterW = 0, g_ssaoQuarterH = 0;
// INTRO-FIX (docs/reports/intro-flash-exec-postfx.md): same-frame validity of
// g_ssaoOutputRaster. Set true ONLY on a validated (aoOk) composite in THIS
// frame; cleared at every DrawSSAO_Overhaul entry and at ColourFilter_switch
// entry. Radiosity's AO gate refuses the raster while false, so no consumer
// reads stale AO (cutscene/menu skip, disabled, failed validation).
bool g_ssaoOutputFrameValid = false;

// One-time RT-surface init caches for the SSAO rasters bound with guardedSetRT
// inside DrawSSAO_Overhaul's single camera span: a CAMERATEXTURE raster has no
// D3D9 render-target surface until the camera driver has begun on it once
// (RasterEnsureSurfaceReady doctrine). Cleared wherever the raster is
// destroyed/recreated. The quarter rasters need no cache - the span's own
// BeginUpdate covers them (they alternate).
RwRaster *s_ssaoInitedBlurRas = NULL;
RwRaster *s_ssaoInitedOutRas = NULL;

// ---------------------------------------------------------------------------
// Distance-fade band for SSAO (view-space Z, metres) - the distant-prop
// shimmer fix (docs/reports/distant-prop-shimmer.md). SSAO_Temporal fades its
// occlusion to white (no occlusion) across [start, end] so distant props
// receive NONE: past ~50 m the quarter-res 16-tap kernel + depth-derived
// normals (normalBuf off) + the per-frame grain rotation crawl with no
// temporal history (ssaoTemporalEnable=0) and the multiply composite
// shimmers. Band choice: inside the 40-60 -> 80-100 m directive window and
// anchored on the project's own far-LOD constants - the RAGE grass bands end
// at 85 m (GRASS_LOD2_FAR_OUT, PC_GrassRenderer.cpp) with the 45 m near-LOD
// boundary just under our start; near-field (<50 m) AO is untouched
// (byte-identical: the shader skips the lerp entirely at/below fadeStart).
// end > start is guaranteed here, so the shader's degenerate-band guard is
// belt-and-braces only.
static const float kSsaoFadeStart = 50.0f;
static const float kSsaoFadeEnd   = 85.0f;

// Finite test (same idiom as postfx_ssao.cpp / depthPrepass.cpp): guards the
// config values and camera near/far that feed the overhaul shader constants.
static bool SsaoOvFiniteFloat(float v)
{
	return (v == v) && v <= 3.402823466e+38f && v >= -3.402823466e+38f;
}

void DrawSSAO_Overhaul(void)
{
	// INTRO-FIX: invalidate the AO output stamp BEFORE any return below - a
	// skipped frame (cutscene/menu/disable/fault) must leave consumers
	// (radiosity AO gate) without a same-frame raster.
	g_ssaoOutputFrameValid = false;
	DBGLOG_ENTER("DrawSSAO_Overhaul");
	RefreshSSAODepthAlias(); // depthhook may have recreated INTZ mid-frame
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive) - gap frames used to run + composite SSAO and
	// create its resources for one frame at every subscene boundary.
	if(IsGameInMenuOrPaused() || PostFxCutsceneActive()) return;
	if(postfx_lf()) return;
	if(dbglog_throttle("ssao_ov_enter"))
		dbglog("[PostFX] DrawSSAO_Overhaul ENTER");
	if(!config->ssaoEnable || !SSAO_Temporal || !SSAO_BilateralBlur || !SSAO_Upsample){
		// No fallback to the old full-res SSAO path (AN2 #18): the ps20-era
		// family is gone, so disable with a log instead of silently swapping
		// in a different shader.
		if(dbglog_throttle("ssao_modern_missing"))
			dbglog("[PostFX] SSAO disabled: modern SSAO shaders not loaded (Temporal=%p Blur=%p Upsample=%p)",
			       SSAO_Temporal, SSAO_BilateralBlur, SSAO_Upsample);
		return;
	}

	// Declared before __try so the __except path can restore them too.
	// dev is hoisted for the handler's sampler unbind; camScope is POD (no
	// ctor/dtor) so this __try stays C2712-safe, and its end() is idempotent
	// so the __except path can call it after any fault.
	IDirect3DDevice9 *dev = d3d9device;
	CameraScope camScope;
	cameraScopeInit(&camScope, "ssao_ov");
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
	// PS c0-c6 (c5/c6 = the lighting-aware gate constants, 2026-12-31), the
	// raw sampler states the passes overwrite (stage 0-6 address
	// modes, stage 5/6 point min/mag), and the scissor enable (disabled for
	// the whole sub-chain; a live scissor would clip the quarter/full quads).
	float savedPS[28];
	bool psConstSaved = false;
	DWORD savedSampU[7], savedSampV[7];
	DWORD savedSamp56Min[2] = { D3DTEXF_LINEAR, D3DTEXF_LINEAR };
	DWORD savedSamp56Mag[2] = { D3DTEXF_LINEAR, D3DTEXF_LINEAR };
	bool samplerSaved = false;
	DWORD savedScissor = FALSE;
	bool scissorSaved = false;
	for(int s = 0; s < 7; s++){
		savedSampU[s] = D3DTADDRESS_WRAP;
		savedSampV[s] = D3DTADDRESS_WRAP;
	}
	if(dev){
		psConstSaved = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPS, 7));
		scissorSaved = SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &savedScissor));
		samplerSaved = true;
		for(int s = 0; s < 7; s++){
			if(FAILED(dev->GetSamplerState(s, D3DSAMP_ADDRESSU, &savedSampU[s])) ||
			   FAILED(dev->GetSamplerState(s, D3DSAMP_ADDRESSV, &savedSampV[s])))
				samplerSaved = false;
		}
		for(int k = 0; k < 2; k++){
			int s = 5 + k;
			if(FAILED(dev->GetSamplerState(s, D3DSAMP_MINFILTER, &savedSamp56Min[k])) ||
			   FAILED(dev->GetSamplerState(s, D3DSAMP_MAGFILTER, &savedSamp56Mag[k])))
				samplerSaved = false;
		}
	}

	__try {
		if(dev == NULL){ dbglog("[PostFX] DrawSSAO_Overhaul bailing: dev is NULL"); return; }
		if(Scene.camera == NULL){ dbglog("[PostFX] DrawSSAO_Overhaul bailing: camera is NULL"); return; }
		RwRaster *camRas = RwCameraGetRaster(Scene.camera);
		if(camRas == NULL){ dbglog("[PostFX] DrawSSAO_Overhaul bailing: camRas is NULL"); return; }
		int w = camRas->width;
		int h = camRas->height;
		if(w < 1 || h < 1){
			if(dbglog_throttle("ssao_ov_badcam"))
				dbglog("[PostFX] DrawSSAO_Overhaul bailing: camRas dims %dx%d invalid", w, h);
			return;
		}

		InitSSAOResources();
		InitSSAOOverhaulResources();

		// Quarter pool tracks the camera only on (re)create. A resolution
		// change with the pool already alive deliberately does NOT rebuild it
		// here: RwRasterCreate mid-frame on RW 3.6 can fault (0x7F9ECB class),
		// so the pool is rebuilt on the next device reset instead. The SSAO math
		// stays self-consistent (c1/c2, viewports and the RTs all use
		// g_ssaoQuarterW/H) - this receipt exists so a stale quarter size is
		// visible instead of silent.
		{
			int wantQw = (w + 3) / 4, wantQh = (h + 3) / 4;
			if((g_ssaoQuarterW != wantQw || g_ssaoQuarterH != wantQh) &&
			   dbglog_throttle("ssao_q_stale"))
				dbglog("[SSAO] quarter targets %dx%d != camera/4 %dx%d (rebuilt on device reset)",
					g_ssaoQuarterW, g_ssaoQuarterH, wantQw, wantQh);
		}

		if(!g_ssaoNoiseTex || !g_ssaoDepthTex){
			dbglog("[PostFX] DrawSSAO_Overhaul bailing: noiseTex=%p depthTex=%p", g_ssaoNoiseTex, g_ssaoDepthTex);
			return;
		}

		// Rasters can outlive a failed init (create #2 failed after #1 landed)
		// with g_ssaoQuarterW/H still 0 - every UV/constant below divides by
		// them, so never run in that state.
		if(!g_ssaoQuarterRaster[0] || !g_ssaoQuarterRaster[1] ||
		   !g_ssaoQuarterTexRW[0] || !g_ssaoQuarterTexRW[1] || !g_ssaoBlurTempTexRW ||
		   g_ssaoQuarterW <= 0 || g_ssaoQuarterH <= 0){
			dbglog("[PostFX] DrawSSAO_Overhaul bailing: quarter targets not ready (%p/%p tex=%p/%p/%p %dx%d)",
				g_ssaoQuarterRaster[0], g_ssaoQuarterRaster[1],
				g_ssaoQuarterTexRW[0], g_ssaoQuarterTexRW[1], g_ssaoBlurTempTexRW,
				g_ssaoQuarterW, g_ssaoQuarterH);
			return;
		}

		if(!g_ssaoOutputRaster || g_ssaoOutputRaster->width != w || g_ssaoOutputRaster->height != h){
			// Guarded create; on fault/failure keep the previous raster and
			// skip this pass instead of binding a half-created target.
			RwRaster *newOut = guardedCreateCameraTexture(w, h, camRas->depth, "ssaoOutput");
			if(!newOut){
				if(dbglog_throttle("ssaoOut_create_fail"))
					dbglog("[PostFX] DrawSSAO_Overhaul: output raster creation failed - keeping %p, skipping pass", g_ssaoOutputRaster);
				return;
			}
			if(g_ssaoOutputRaster) RwRasterDestroy(g_ssaoOutputRaster);
			g_ssaoOutputRaster = newOut;
			s_ssaoInitedOutRas = NULL; // new raster: RT surface must be re-initialized once
		}

		// Save raw geometry states BEFORE Suspend (it writes raw ZENABLE)
		rawGeomSaved = SaveRawGeomStates(rawGeom);
		// No early returns past this point: scissor disabled for the whole
		// sub-chain and restored on both exits below.
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);

		// Suspend depth hook so g_ssaoDepthTex can be sampled (INTZ not bound as DS)
		DepthHook_Suspend();
		depthSuspended = true;

		// One-time RT-surface init for the rasters the span below binds with
		// guardedSetRT (a CAMERATEXTURE raster has no RT surface until begun
		// once). No-op after the first successful begin per raster lifetime.
		SSAOEnsureSpanTargetInited(&s_ssaoInitedBlurRas, g_ssaoBlurTempRaster, "ssao_blur_init");
		SSAOEnsureSpanTargetInited(&s_ssaoInitedOutRas, g_ssaoOutputRaster, "ssao_out_init");

		CPostEffects::ImmediateModeRenderStatesStore();
		imStored = true;
		CPostEffects::ImmediateModeRenderStatesSet();

		// Finite/bounded params: NaN/Inf would ship straight into the shader
		// (NaN propagates as black in SM3.0). Same domains as main_config.
		float radius = (SsaoOvFiniteFloat(config->ssaoRadius) && config->ssaoRadius > 0.0f) ? config->ssaoRadius : 1.0f;
		if(radius > 100.0f) radius = 100.0f;
		float power = (SsaoOvFiniteFloat(config->ssaoPower) && config->ssaoPower > 0.0f) ? config->ssaoPower : 2.0f;
		if(power < 0.5f) power = 0.5f;
		if(power > 4.0f) power = 4.0f;
		float blurRadius = SsaoOvFiniteFloat(config->ssaoBlurRadius) ? config->ssaoBlurRadius : 3.0f;
		if(blurRadius < 0.0f) blurRadius = 0.0f;
		if(blurRadius > 16.0f) blurRadius = 16.0f;
		float depthThreshold = SsaoOvFiniteFloat(config->ssaoDepthThreshold) ? config->ssaoDepthThreshold : 0.01f;
		if(depthThreshold < 0.0f) depthThreshold = 0.0f;
		float temporalBlend = SsaoOvFiniteFloat(config->ssaoTemporalBlend) ? config->ssaoTemporalBlend : 0.1f;
		if(temporalBlend < 0.0f) temporalBlend = 0.0f;
		if(temporalBlend > 1.0f) temporalBlend = 1.0f;
		// Lighting-aware integration params (2026-12-31). Same finite+bounds
		// doctrine as the clamps above (main_config clamps identically).
		float intensity = SsaoOvFiniteFloat(config->ssaoIntensity) ? config->ssaoIntensity : 0.60f;
		if(intensity < 0.0f) intensity = 0.0f;
		if(intensity > 1.0f) intensity = 1.0f;
		float depthBias = SsaoOvFiniteFloat(config->ssaoBias) ? config->ssaoBias : 0.03f;
		if(depthBias < 0.0f) depthBias = 0.0f;
		if(depthBias > 0.5f) depthBias = 0.5f;
		float lightGate = SsaoOvFiniteFloat(config->ssaoLightGate) ? config->ssaoLightGate : 0.85f;
		if(lightGate < 0.0f) lightGate = 0.0f;
		if(lightGate > 1.0f) lightGate = 1.0f;
		int debugView = config->ssaoDebugView;
		if(debugView < 0) debugView = 0;
		if(debugView > 2) debugView = 2;
		// Distance-fade band now config-driven (ssaoFadeStart/ssaoFadeEnd);
		// kSsaoFadeStart/End are only the fallback for non-finite values.
		float fadeStart = SsaoOvFiniteFloat(config->ssaoFadeStart) ? config->ssaoFadeStart : kSsaoFadeStart;
		if(fadeStart < 10.0f) fadeStart = 10.0f;
		if(fadeStart > 300.0f) fadeStart = 300.0f;
		float fadeEnd = SsaoOvFiniteFloat(config->ssaoFadeEnd) ? config->ssaoFadeEnd : kSsaoFadeEnd;
		if(fadeEnd < fadeStart + 1.0f) fadeEnd = fadeStart + 1.0f;
		if(fadeEnd > 400.0f) fadeEnd = 400.0f;

		// Direct-light direction for the AO gate (c5). World direction TOWARD
		// the light is -pDirect's frame `at` (the same convention every PBR
		// VS/PS uses: l = dot(N, -directDir), buildingPBRVS.hlsl:92/134). It
		// is transformed into VIEW space with the camera LTM basis (right, up,
		// at), matching GetViewPos's view-space axes (x right, y up, z forward)
		// that SSAO_Temporal's normals live in. lightAmount (c5.w) is the
		// light-available factor from the light's elevation above the horizon
		// (smoothstep 0.02..0.15 of world +Z): 0 when no directional light is
		// above the horizon (gate off -> AO applies as pure ambient AO), 1
		// when it is. Direction-based (not pDirect->color), because the color
		// field is re-written by the game's per-frame lighting pass and
		// flickers between (1,1,1)/(0,0,0)/(0.32) inside one second (SysDump).
		float lightView[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
		{
			RwFrame *camFrameL = RwCameraGetFrame(Scene.camera);
			RwMatrix *camLTM = camFrameL ? RwFrameGetLTM(camFrameL) : NULL;
			RwFrame *lightFrame = pDirect ? RpLightGetFrame(pDirect) : NULL;
			RwMatrix *lightLTM = lightFrame ? RwFrameGetLTM(lightFrame) : NULL;
			if(camLTM && lightLTM){
				float wx = -lightLTM->at.x, wy = -lightLTM->at.y, wz = -lightLTM->at.z;
				float wl = sqrtf(wx*wx + wy*wy + wz*wz);
				if(wl > 1e-4f){
					wx /= wl; wy /= wl; wz /= wl;
					float vx = wx*camLTM->right.x + wy*camLTM->right.y + wz*camLTM->right.z;
					float vy = wx*camLTM->up.x + wy*camLTM->up.y + wz*camLTM->up.z;
					float vz = wx*camLTM->at.x + wy*camLTM->at.y + wz*camLTM->at.z;
					float vl = sqrtf(vx*vx + vy*vy + vz*vz);
					if(vl > 1e-4f){ vx /= vl; vy /= vl; vz /= vl; }
					// smoothstep(0.02, 0.15, wz): light above horizon -> gate on
					float t = (wz - 0.02f) / 0.13f;
					if(t < 0.0f) t = 0.0f;
					if(t > 1.0f) t = 1.0f;
					float lightAmt = t * t * (3.0f - 2.0f * t);
					lightView[0] = vx; lightView[1] = vy; lightView[2] = vz; lightView[3] = lightAmt;
				}
			}
		}
		// SSAO_Temporal multiplies this by the QUARTER-res screenSize.xy, so
		// 4/fullW yielded (4*qw/w)=1 noise tile. Use the quarter width so the
		// noise tiles ~4x across the screen like SSAO.hlsl (which gets full dims).
		float noiseScale = 4.0f / max((float)g_ssaoQuarterW, 1.0f);
		int otherIdx = 1 - g_ssaoFrameIndex;

		// Camera projection info (shared by all passes)
		RwCamera *cam = Scene.camera;
		float n = cam->nearPlane;
		float f = cam->farPlane;
		if(!SsaoOvFiniteFloat(n) || n < 0.0f) n = 0.1f;
		if(!SsaoOvFiniteFloat(f) || f <= n) f = n + 1.0f;
		float rx = SsaoOvFiniteFloat(cam->recipViewWindow.x) ? cam->recipViewWindow.x : 1.0f;
		float ry = SsaoOvFiniteFloat(cam->recipViewWindow.y) ? cam->recipViewWindow.y : 1.0f;
		float denom = max(f - n, 1e-7f);
		float projInfo[4] = { rx, ry, -n * f / denom, f / denom };

		// =====================================================================
		// One camera span for the WHOLE SSAO sub-chain (temporal + blurH/V x
		// blurPasses + upsample): the camera driver is entered ONCE here and
		// left ONCE after the upsample pass. The intermediate targets are plain
		// CAMERATEXTURE rasters bound with guardedSetRT (SMAA-pass pattern)
		// instead of one RwCameraEndUpdate/BeginUpdate pair per sub-pass.
		// =====================================================================
		bool spanOk = cameraScopeBegin(&camScope, Scene.camera, g_ssaoQuarterRaster[g_ssaoFrameIndex], "ssao_ov_span");
		D3DVIEWPORT9 vpQuarter = { 0, 0, (DWORD)g_ssaoQuarterW, (DWORD)g_ssaoQuarterH, 0.0f, 1.0f };
		D3DVIEWPORT9 vpFull = { 0, 0, (DWORD)w, (DWORD)h, 0.0f, 1.0f };

		// =====================================================================
		// Pass 1: SSAO_Temporal — quarter-res temporal SSAO
		// =====================================================================
		bool temporalOk = spanOk; // camera span already begun on the quarter frame raster

		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwD3D9SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
		RwD3D9SetRenderState(D3DRS_ZENABLE, FALSE);
		RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

		// Textures: s0=depth, s1=noise, s2=normals, s3=velocity, s4=history
		const bool temporalUseHistory = config->ssaoTemporalEnable != 0;
		dev->SetTexture(0, g_ssaoDepthTex);
		dev->SetTexture(1, g_ssaoNoiseTex);
		dev->SetTexture(2, g_normalBufferTex); // NULL-safe: D3D9 ignores NULL SetTexture
		if(temporalUseHistory){
			dev->SetTexture(3, g_velocityTex);     // NULL-safe: D3D9 ignores NULL SetTexture
			// s4=history: never bind an unwritten history raster. SSAO_Temporal
			// samples s4 unconditionally and copies .g into the new confidence, so
			// uninitialized memory either blends garbage R on the first temporal
			// frame or freezes confidence at 0 forever. While history is invalid
			// bind the 1x1 white fallback (.g=1 bootstraps confidence; c0.w=0 so
			// its R=1 is never blended).
			if(g_ssaoHistoryValid)
				RwD3D9SetTexture(g_ssaoQuarterTexRW[otherIdx], 4);
			else{
				RwD3D9SetTexture(NULL, 4); // resync RW cache before the raw bind
				IDirect3DTexture9 *histFallback = GetDepthFallbackTex();
				if(histFallback)
					dev->SetTexture(4, histFallback);
			}
			// Wave-2: s5=prev-depth, s6=prev-normals (NULL-safe: D3D9 ignores NULL SetTexture)
			dev->SetTexture(5, g_prevDepthValid ? g_prevDepthTex : NULL);
			dev->SetTexture(6, g_normalHistoryValid ? g_prevNormalTex : NULL);
		}else{
			// Temporal disabled (accepted baseline ssaoTemporalEnable=0): shader
			// early-outs on c0.w==0 so skip history/velocity/prev-depth/prev-normal
			// binds; unbind to avoid stale texture state leaks.
			dev->SetTexture(3, NULL);
			RwD3D9SetTexture(NULL, 4);
			dev->SetTexture(5, NULL);
			dev->SetTexture(6, NULL);
		}

		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
		dev->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		if(temporalUseHistory){
			dev->SetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(4, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(4, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			// Wave-2: history samplers POINT/CLAMP (matching s0's CLAMP addressing, point filter for depth)
			dev->SetSamplerState(5, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(5, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(5, D3DSAMP_MINFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(5, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(6, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(6, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(6, D3DSAMP_MINFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(6, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
		}

		// c0: {radius, power, noiseScale, temporalBlend}
		// temporalBlend is the HISTORY weight (SSAO_Temporal.hlsl lerps toward
		// historyOcclusion by this value), so it only applies when Temporal is
		// ON AND both SSAO history and prev-depth history are valid; otherwise
		// 0.0 = no history. This is the ONLY in-function temporal-accumulation
		// switch (the function never reads ssaoTemporalEnable elsewhere), and
		// the dispatch now routes blurPasses>0 here even with Temporal OFF —
		// gating on the flag keeps OFF = pure current-frame AO, no ghosting.
		float c0Temporal[4] = { radius, power, noiseScale,
			(config->ssaoTemporalEnable && g_ssaoHistoryValid && g_prevDepthValid) ? temporalBlend : 0.0f };
		RwD3D9SetPixelShaderConstant(0, c0Temporal, 1);
		// c1: {quarterW, quarterH, 1/quarterW, 1/quarterH}
		float c1Temporal[4] = { (float)g_ssaoQuarterW, (float)g_ssaoQuarterH, 1.0f/max((float)g_ssaoQuarterW, 1e-7f), 1.0f/max((float)g_ssaoQuarterH, 1e-7f) };
		RwD3D9SetPixelShaderConstant(1, c1Temporal, 1);
		// c2: projInfo
		RwD3D9SetPixelShaderConstant(2, projInfo, 1);
		// c4: Wave-2 history flags {prevDepthValid, depthBlend, prevNormalValid, grainFrame}
		// w is the grain frame counter (SSAO_Temporal.hlsl fmods it by 64) for
		// the film-grain-matched AO dither - was unused/always 0.
		float c4History[4] = { (float)g_prevDepthValid, 0.05f, (float)g_normalHistoryValid, (float)RWSRCGLOBAL(renderFrame) };
		RwD3D9SetPixelShaderConstant(4, c4History, 1);
		// c3: distance-fade band {fadeStart, fadeEnd, 0, 0} (SSAO_Temporal
		// register c3; no other pass in this span reads/writes c3). Uploaded
		// here every frame so the shader has no independent constant source.
		float c3Fade[4] = { fadeStart, fadeEnd, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(3, c3Fade, 1);
		// c5: lightDirView {toward-light xyz (view space), lightAmount}
		// c6: aoGateParams {lightGate, depthBias, intensity, debugView}
		// Only the SSAO_Temporal pass reads c5/c6 (blur/upsample use c0-c2
		// with their own uploads, which overwrite c0-c2 in this span - c5/c6
		// stay untouched for the rest of the span).
		RwD3D9SetPixelShaderConstant(5, lightView, 1);
		float c6Gate[4] = { lightGate, depthBias, intensity, (float)debugView };
		RwD3D9SetPixelShaderConstant(6, c6Gate, 1);
		// Throttled receipt: confirms the band + lighting gate actually
		// shipping to the shader (same 2s global throttle as the other
		// ssao_* tags). maxGate = the gate factor a fully sun-facing pixel
		// gets: AO = lerp(ao, 1, lightAmount * lightGate).
		if(dbglog_throttle("ssao_fade"))
			dbglog("[SSAO] fade %.0f->%.0fm radius=%.2f power=%.2f temporal=%d | gate: sunView=(%.2f,%.2f,%.2f) lightAmt=%.2f lightGate=%.2f maxGate=%.2f intensity=%.2f bias=%.3f debug=%d",
				fadeStart, fadeEnd, radius, power, (int)temporalUseHistory,
				lightView[0], lightView[1], lightView[2], lightView[3],
				lightGate, lightView[3] * lightGate, intensity, depthBias, debugView);

		// Quarter-res RT needs quarter-sized white quad (colorfilterVerts are a
		// 2048x2048 quad whose UVs would sample only a corner of the depth map).
		SetupFullscreenQuad((float)g_ssaoQuarterW, (float)g_ssaoQuarterH);

		if(temporalOk){
			g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
			overrideIm2dPixelShader = SSAO_Temporal;
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
			overrideIm2dPixelShader = nil;
			g_inGuardedIm2DPass = outerGuard;
		}

		// =====================================================================
		// Pass 2: SSAO_BilateralBlur — horizontal + vertical blur passes
		// =====================================================================
		// Bounded locally too (main_config clamps 0..3): an out-of-range value
		// would otherwise run an unbounded blur loop.
		int blurPasses = config->ssaoBlurPasses;
		if(blurPasses < 0) blurPasses = 0;
		if(blurPasses > 3) blurPasses = 3;
		for(int pass = 0; pass < blurPasses; pass++){
			// Horizontal blur: render to blur temp, read from current quarter.
			// Same camera span: bind the target raster directly.
			bool blurHOk = spanOk && guardedSetRT(g_ssaoBlurTempRaster, "ssao_blur_h_rt");
			if(blurHOk)
				dev->SetViewport(&vpQuarter);

			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwD3D9SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
			RwD3D9SetRenderState(D3DRS_ZENABLE, FALSE);
			RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

			// s0: source, s1: depth
			RwD3D9SetTexture(g_ssaoQuarterTexRW[g_ssaoFrameIndex], 0);
			dev->SetTexture(1, g_ssaoDepthTex);
			dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);

			// c0: {blurRadius, depthThreshold, 0, 0}  (0 = horizontal pass)
			float c0BlurH[4] = { blurRadius, depthThreshold, 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(0, c0BlurH, 1);
			// c1: {quarterW, quarterH, 1/quarterW, 1/quarterH}
			float c1BlurH[4] = { (float)g_ssaoQuarterW, (float)g_ssaoQuarterH, 1.0f/max((float)g_ssaoQuarterW, 1e-7f), 1.0f/max((float)g_ssaoQuarterH, 1e-7f) };
			RwD3D9SetPixelShaderConstant(1, c1BlurH, 1);
			// c2: projInfo
			RwD3D9SetPixelShaderConstant(2, projInfo, 1);

			if(blurHOk){
				SetupFullscreenQuad((float)g_ssaoQuarterW, (float)g_ssaoQuarterH);
				g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
				overrideIm2dPixelShader = SSAO_BilateralBlur;
				RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
				overrideIm2dPixelShader = nil;
				g_inGuardedIm2DPass = outerGuard;
			}
			// Vertical blur: render to quarter frame, read from blur temp.
			// Same camera span: bind the target raster directly.
			// Skip the V pass if the H pass failed to bind: the V shader reads
			// the blur-temp raster, which would still hold stale/uninitialized
			// content, and would copy it into the current quarter frame (the
			// upsample then composites garbage). Leaving the quarter frame
			// untouched keeps Pass 1's valid output.
			bool blurVOk = blurHOk && spanOk && guardedSetRT(g_ssaoQuarterRaster[g_ssaoFrameIndex], "ssao_blur_v_rt");
			if(blurVOk)
				dev->SetViewport(&vpQuarter);

			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwD3D9SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
			RwD3D9SetRenderState(D3DRS_ZENABLE, FALSE);
			RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

			// s0: source (blur temp), s1: depth
			RwD3D9SetTexture(g_ssaoBlurTempTexRW, 0);
			dev->SetTexture(1, g_ssaoDepthTex);
			dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);

			// c0: {blurRadius, depthThreshold, 1, 0}  (1 = vertical pass flag)
			float c0BlurV[4] = { blurRadius, depthThreshold, 1.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(0, c0BlurV, 1);
			// c1: {quarterW, quarterH, 1/quarterW, 1/quarterH}
			float c1BlurV[4] = { (float)g_ssaoQuarterW, (float)g_ssaoQuarterH, 1.0f/max((float)g_ssaoQuarterW, 1e-7f), 1.0f/max((float)g_ssaoQuarterH, 1e-7f) };
			RwD3D9SetPixelShaderConstant(1, c1BlurV, 1);
			// c2: projInfo
			RwD3D9SetPixelShaderConstant(2, projInfo, 1);

			if(blurVOk){
				SetupFullscreenQuad((float)g_ssaoQuarterW, (float)g_ssaoQuarterH);
				g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
				overrideIm2dPixelShader = SSAO_BilateralBlur;
				RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
				overrideIm2dPixelShader = nil;
				g_inGuardedIm2DPass = outerGuard;
			}
		}

		// =====================================================================
		// Pass 3: SSAO_Upsample — quarter-res → full-res
		// =====================================================================
		// Same camera span: bind the full-res AO output raster directly.
		bool upOk = spanOk && guardedSetRT(g_ssaoOutputRaster, "ssao_upsample_rt");
		if(upOk)
			dev->SetViewport(&vpFull);

		// Capture the AO output surface while bound for the post-pass readback
		// validation (fail-open gate on the multiply composite below).
		if(upOk){
			// White-clear output so a failed upsample degrades to "no AO", never
			// black garbage through the multiply composite.
			dev->Clear(0, NULL, D3DCLEAR_TARGET, 0xFFFFFFFF, 1.0f, 0);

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

		// s0: final V-pass result (quarter frame), s1: depth
		RwD3D9SetTexture(g_ssaoQuarterTexRW[g_ssaoFrameIndex], 0);
		dev->SetTexture(1, g_ssaoDepthTex);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);

		// c0: {depthThreshold, 0, 0, 0}
		float c0Up[4] = { depthThreshold, 0.0f, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(0, c0Up, 1);
		// c1: {fullW, fullH, 1/fullW, 1/fullH}
		float c1Up[4] = { (float)w, (float)h, 1.0f/max((float)w, 1e-7f), 1.0f/max((float)h, 1e-7f) };
		RwD3D9SetPixelShaderConstant(1, c1Up, 1);
		// c2: {quarterW, quarterH, 1/quarterW, 1/quarterH}
		float c2Up[4] = { (float)g_ssaoQuarterW, (float)g_ssaoQuarterH, 1.0f/max((float)g_ssaoQuarterW, 1e-7f), 1.0f/max((float)g_ssaoQuarterH, 1e-7f) };
		RwD3D9SetPixelShaderConstant(2, c2Up, 1);

		// Full-res RT: white quad sized to the camera raster (same UV fix as
		// the temporal pass; composite below reuses it).
		SetupFullscreenQuad((float)w, (float)h);

		if(upOk){
			g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
			overrideIm2dPixelShader = SSAO_Upsample;
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
			overrideIm2dPixelShader = nil;
			g_inGuardedIm2DPass = outerGuard;
		}
		cameraScopeEnd(&camScope); // single span end: restore original raster, checked begin

		// Wave-2: unbind all Pass 1 samplers (s0-s6) so the depth texture and
		// history textures don't leak past DepthHook_Restore (feedback lock risk).
		dev->SetTexture(0, NULL);
		dev->SetTexture(1, NULL);
		dev->SetTexture(2, NULL);
		dev->SetTexture(3, NULL);
		dev->SetTexture(4, NULL);
		dev->SetTexture(5, NULL);
		dev->SetTexture(6, NULL);
		// Re-sync RW's per-stage texture cache: s0 and s4 were bound through
		// RwD3D9SetTexture in the passes above, so a raw-only unbind leaves the
		// cache holding a stale non-NULL entry. A later RwD3D9SetTexture(NULL, s)
		// would then no-op against that entry and the stage would stay bound
		// device-side (the same desync the INTZ scrub in depthhook fixes).
		for(int s = 0; s < 7; s++)
			RwD3D9SetTexture(NULL, s);

		// Restore depth hook (re-binds INTZ as DS, re-enables Z)
		DepthHook_Restore();
		depthSuspended = false;

		// =====================================================================
		// Composite: multiply blend SSAO onto scene (Photoshop multiply:
		// final = scene x ao, white = no occlusion). Fail-open on a
		// near-black AO readback — see ValidateSSAOOutput.
		// =====================================================================
		bool aoOk = upOk && ValidateSSAOOutput(aoRT);
		// Debug view (ssaoDebugView, 2026-12-31): 2 = bypass (no composite and
		// NOT a valid AO frame for radiosity), 1 = show the AO(+gate) buffer
		// only (replace the scene), 0 = normal multiply onto the scene.
		bool aoComposite = aoOk && debugView != 2;
		if(dbglog_throttle("ssao_ov_comp"))
			dbglog("[PostFX] DrawSSAO_Overhaul composite: raster=%p aoOk=%d debug=%d",
				g_ssaoOutputRaster, (int)aoOk, debugView);
		if(aoRT){ aoRT->Release(); aoRT = NULL; }

		if(aoComposite){
			// Blend factors through the RW cache FIRST (RwIm2D re-emits cached
			// states at draw time and would clobber raw-only D3D9 factors),
			// then mirror them raw immediately before the draw — same contract
			// as DrawSSAO's composite.
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, g_ssaoOutputRaster);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			if(debugView == 1){
				// AO-only debug view: src*1 + dest*0 = replace the frame.
				RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
				RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);
				RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
				RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
			}else{
				RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDZERO);        // src factor dropped
				RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDSRCCOLOR);   // dest x src = multiply
				RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
				RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
				RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
			}

			// White RT-sized quad — NOT colorfilterVerts (their emissiveColor is 0
			// under COLORFILTER_MODERN, which modulates SSAO to black).
			g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
			g_inGuardedIm2DPass = outerGuard;

			// Restore blend defaults through the RW cache (keep it coherent
			// with the D3D9 state before ImmediateModeRenderStatesReStore)
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		}else if(dbglog_throttle("ssao_ov_skip"))
			dbglog("[PostFX] DrawSSAO_Overhaul: multiply composite SKIPPED (AO buffer near-black — fail-open)");

		if(samplerSaved){
			for(int s = 0; s < 7; s++){
				dev->SetSamplerState(s, D3DSAMP_ADDRESSU, savedSampU[s]);
				dev->SetSamplerState(s, D3DSAMP_ADDRESSV, savedSampV[s]);
			}
			for(int k = 0; k < 2; k++){
				int s = 5 + k;
				dev->SetSamplerState(s, D3DSAMP_MINFILTER, savedSamp56Min[k]);
				dev->SetSamplerState(s, D3DSAMP_MAGFILTER, savedSamp56Mag[k]);
			}
		}
		if(psConstSaved)
			dev->SetPixelShaderConstantF(0, savedPS, 7);
		if(scissorSaved)
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
		CPostEffects::ImmediateModeRenderStatesReStore();
		if(rawGeomSaved){
			RestoreRawGeomStates(rawGeom);
			rawGeomSaved = false;
		}

		// Swap frame index and mark history valid ONLY when the chain actually
		// produced a written quarter frame. A failed camera span skips every
		// pass above (upOk false): swapping then would hand the next frame a
		// history raster that was never written this frame (undefined content on
		// the first frame, two-frames-stale after a one-off failure) and blend
		// it in with a positive temporal weight. Keyed on aoOk (upOk AND the
		// content validation of the final AO readback), not just the RT bind:
		// a silently garbage pass-1 output (near-black AO) must not become
		// history either. Leaving index + validity untouched makes the retry
		// deterministic - the same doctrine as the luma adapt A/B pair
		// (RunFrameExposure).
		if(aoComposite && debugView == 0){
			g_ssaoFrameIndex = otherIdx;
			g_ssaoHistoryValid = true;
			// INTRO-FIX: this frame's AO output is composite-validated and
			// current - radiosity may consume it (same-frame contract).
			g_ssaoOutputFrameValid = true;
		}else if(aoOk && debugView != 0){
			// Debug views still advance the temporal history (the AO pass ran
			// and produced a validated frame) but are NOT offered to other
			// consumers as a composited AO frame.
			g_ssaoFrameIndex = otherIdx;
			g_ssaoHistoryValid = true;
		}

		if(dbglog_throttle("ssao_ov_done"))
			dbglog("[PostFX] DrawSSAO_Overhaul completed successfully");
		// Debug dump: after SSAO composite
		DumpCurrentRT("after_ssao");
	} __except(EXCEPTION_EXECUTE_HANDLER){
		g_inGuardedIm2DPass = outerGuard;	// SEH: the clears after the raw Im2D dispatches are skipped on fault
		overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault

		dbglog("[PostFX] DrawSSAO_Overhaul CRASHED exception=0x%08X", GetExceptionCode());
		// Release the hoisted AO surface: the fault skipped the success-path Release.
		if(aoRT){ aoRT->Release(); aoRT = NULL; }
		// Fault path, in restore order:
		// 1. Unbind every stage the passes sampled (s0-s6) BEFORE the depth hook
		//    re-binds INTZ as depth-stencil, else INTZ is bound as texture AND
		//    DS in the same draw (feedback lock). Mirrors the success-path
		//    unbind.
		if(dev){
			dev->SetTexture(0, NULL);
			dev->SetTexture(1, NULL);
			dev->SetTexture(2, NULL);
			dev->SetTexture(3, NULL);
			dev->SetTexture(4, NULL);
			dev->SetTexture(5, NULL);
			dev->SetTexture(6, NULL);
			// Re-sync RW's per-stage texture cache (see the success-path
			// unbind): raw-only unbinds leave the cache holding whatever the
			// passes last bound through RwD3D9SetTexture.
			for(int s = 0; s < 7; s++)
				RwD3D9SetTexture(NULL, s);
		}
		// 2. Re-establish the camera. A fault inside a pass leaves the update
		//    open on a temporary SSAO/blur raster; a fault between EndUpdate and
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
			if(samplerSaved){
				for(int s = 0; s < 7; s++){
					dev->SetSamplerState(s, D3DSAMP_ADDRESSU, savedSampU[s]);
					dev->SetSamplerState(s, D3DSAMP_ADDRESSV, savedSampV[s]);
				}
				for(int k = 0; k < 2; k++){
					int s = 5 + k;
					dev->SetSamplerState(s, D3DSAMP_MINFILTER, savedSamp56Min[k]);
					dev->SetSamplerState(s, D3DSAMP_MAGFILTER, savedSamp56Mag[k]);
				}
			}
			if(psConstSaved)
				dev->SetPixelShaderConstantF(0, savedPS, 7);
			if(scissorSaved)
				dev->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
		}
		// Same three-layer contract gap as DrawSSAO: the rw cache can be left
		// holding the multiply-composite factors (SRCBLEND=ZERO/DESTBLEND=
		// SRCCOLOR) if the fault lands between the composite and its restore —
		// ReStore layer (1) first, then the raw snapshot.
		if(imStored)
			CPostEffects::ImmediateModeRenderStatesReStore();
		if(rawGeomSaved)
			RestoreRawGeomStates(rawGeom);
	}
}
