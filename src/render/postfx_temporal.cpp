// =============================================================================
// postfx_temporal.cpp - temporal / motion-derived PostFX family
//
// Owns the previous-frame history state (depth, normals), the velocity buffer
// and the passes built on them: velocity reconstruction, motion blur, and the
// history copies consumed by SSAO-Temporal / SMAA-Temporal reprojection.
//
// Pure code move out of postfx.cpp: SEH guards, POD-only bodies, early-outs and
// shader-constant uploads are byte-identical to the original definitions. The
// shared postfx plumbing these passes call (guarded RT create/clear, the
// fullscreen quad, depth-alias refresh, ...) still lives in postfx.cpp and is
// reached through postfx_temporal.h - no duplicated state, no second copy.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"
#include "depthhook.h"

// Raw Im2D override shader + the game's colour-filter quad (postfx.cpp).
extern void *overrideIm2dPixelShader;
extern RwIm2DVertex *colorfilterVerts;
extern RwImVertexIndex *colorfilterIndices;

// INTZ depth texture (defined in postfx.cpp; consumers declare it locally).
extern IDirect3DTexture9 *g_ssaoDepthTex;

// Sticky cutscene visual gate (defined in postfx_state.cpp, declared in
// postfx_internal.h - this TU does not include that seam header; local
// prototype keeps one definition). INTRO-FIX: gap-frame pass suppression.
bool PostFxCutsceneActive(void);

// Raw geom-state save/restore (defined in postfx.cpp, exported via skygfx.h).
bool SaveRawGeomStates(DWORD *out);
void RestoreRawGeomStates(const DWORD *in);

// Defined with the velocity pass below; used by DepthHistoryHasConsumer.
static bool VelocityBufferHasConsumer(void);

// Velocity buffer resources
IDirect3DTexture9 *g_velocityTex = NULL;
static IDirect3DSurface9 *g_velocitySurf = NULL;
static int s_velocityW = 0, s_velocityH = 0;  // cached dims for res-aware recreate
static D3DMATRIX g_prevVPMatrix;
static bool g_prevVPValid = false;
// Per-frame motion-vector availability: cleared at the start of every
// DrawVelocityBuffer call and set only when this frame's velocity render
// actually completed. DrawSMAA's temporal pass gates on it so a frozen
// velocity texture (depth hook off, paused frame, first frame) never
// reprojects history with stale/zero vectors.
bool g_velocityFrameValid = false;

static void ReleasePrevDepthStaging(void);

// NaN-safe bounded clamp for INI-backed float knobs (raw INI values bypass
// the debug-menu slider ranges). NaN maps to lo so it can never poison the
// pixel-shader constants or defeat the "< 1e-4" deadzone compare.
static float ClampFiniteFloat(float v, float lo, float hi)
{
	if(!(v == v)) return lo;
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

// 1x1 neutral velocity texture (RG = 0.5,0.5 -> decoded (0,0); B = 0
// magnitude). MotionBlur_Burnout samples s1 unconditionally; when this
// frame's velocity buffer is not valid (depth source unavailable, first
// frame, pause, fault) binding this instead of leaving s1 unbound keeps the
// legacy camera-only path deterministic - an unbound stage returns
// driver-dependent data (white decodes to (1,1) with magnitude 1, which the
// c4.x=0 legacy path does not sanitize).
static IDirect3DTexture9 *s_neutralVelTex = NULL;
static bool s_neutralVelLogged = false;
static IDirect3DTexture9 *GetNeutralVelocityTex(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return NULL;
	if(!s_neutralVelTex){
		IDirect3DTexture9 *tex = NULL;
		if(FAILED(dev->CreateTexture(1, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, NULL)) || !tex){
			if(tex){ tex->Release(); tex = NULL; }
			if(!s_neutralVelLogged){
				s_neutralVelLogged = true;
				dbglog("[PostFX] MotionBlur: neutral velocity texture creation FAILED - s1 left unbound");
			}
			return NULL;
		}
		D3DLOCKED_RECT lr;
		if(FAILED(tex->LockRect(0, &lr, NULL, 0))){
			// An uninitialised 1x1 texel decodes to driver garbage (white ->
			// motion magnitude 1): release and fail open to a NULL bind rather
			// than publish undefined content as the "neutral" velocity.
			tex->Release();
			if(!s_neutralVelLogged){
				s_neutralVelLogged = true;
				dbglog("[PostFX] MotionBlur: neutral velocity LockRect failed - texture released, s1 left unbound");
			}
			return NULL;
		}
		*(DWORD*)lr.pBits = 0xFF808000; // A=FF R=80 G=80 B=00
		tex->UnlockRect(0);
		s_neutralVelTex = tex;
	}
	if(!s_neutralVelLogged){
		s_neutralVelLogged = true;
		dbglog("[PostFX] MotionBlur: neutral 1x1 velocity texture created for invalid-velocity frames");
	}
	return s_neutralVelTex;
}

void ReleaseVelocityBufferResources(void)
{
	if(g_velocityTex){ g_velocityTex->Release(); g_velocityTex = NULL; }
	if(g_velocitySurf){ g_velocitySurf->Release(); g_velocitySurf = NULL; }
	// Managed 1x1 neutral dummy: release on the device-reset arm so a device
	// recreate cannot strand a previous-device handle.
	if(s_neutralVelTex){ s_neutralVelTex->Release(); s_neutralVelTex = NULL; }
	s_velocityW = 0; s_velocityH = 0;
	g_prevVPValid = false;
	g_velocityFrameValid = false;
	// Device reset path (ReleaseDefaultPoolResources already released the
	// visible prevDepth pair before calling this): drop the private staging
	// pair and any pending publish so no stale/dangling swap survives.
	ReleasePrevDepthStaging();
}


// Wave-2 temporal history: previous-frame depth (own R32F render target, never aliased)
IDirect3DTexture9 *g_prevDepthTex = NULL;
IDirect3DSurface9 *g_prevDepthSurf = NULL;
bool g_prevDepthValid = false;
int s_prevDepthW = 0, s_prevDepthH = 0;  // cached dims for res-aware recreate
static bool s_prevDepthLogDone = false;         // one-shot failure log

// Depth-history ping-pong staging pair. CopyDepthToPrev runs in
// ColourFilter_switch AFTER SSAO/velocity but BEFORE DrawSMAA, so writing the
// current frame's depth straight into g_prevDepthTex made SMAA Pass 3 compare
// this frame's depth against itself (previous-frame depth == current-frame
// depth). The copy now lands in this private staging target and is published
// (zero-cost pointer swap into g_prevDepthTex/g_prevDepthSurf) at the start of
// the next frame, before velocity/SSAO/SMAA read the history. Every consumer
// in frame N therefore sees frame N-1 depth, including SMAA Pass 3. Both
// targets are created/released together and are same-size R32F RTs.
static IDirect3DTexture9 *s_prevDepthStageTex = NULL;
static IDirect3DSurface9 *s_prevDepthStageSurf = NULL;
static bool s_prevDepthPending = false;        // staging holds a complete copy
static bool s_prevDepthPendingValid = false;   // ...and the copy succeeded
static unsigned s_prevDepthCopyFrame = 0;      // renderFrame of last completed copy

// Publish the staged copy produced in the previous frame (visible <-> staging
// pointer swap). Must run before any consumer in the frame reads g_prevDepthTex.
static void PublishPrevDepthHistory(void)
{
	if(!s_prevDepthPending)
		return;
	s_prevDepthPending = false;
	bool ok = s_prevDepthPendingValid;
	s_prevDepthPendingValid = false;
	if(!ok || !s_prevDepthStageTex || !s_prevDepthStageSurf ||
	   !g_prevDepthTex || !g_prevDepthSurf){
		g_prevDepthValid = false;
		return;
	}
	IDirect3DTexture9 *t = g_prevDepthTex;
	g_prevDepthTex = s_prevDepthStageTex;
	s_prevDepthStageTex = t;
	IDirect3DSurface9 *s = g_prevDepthSurf;
	g_prevDepthSurf = s_prevDepthStageSurf;
	s_prevDepthStageSurf = s;
	g_prevDepthValid = true;
}

// Fail-closed invalidation for the CopyDepthToPrev early-outs: no copy this
// frame, no stale history published next frame.
static void FailPrevDepthHistory(void)
{
	g_prevDepthValid = false;
	s_prevDepthPending = false;
	s_prevDepthPendingValid = false;
}

static void ReleasePrevDepthStaging(void)
{
	if(s_prevDepthStageTex){ s_prevDepthStageTex->Release(); s_prevDepthStageTex = NULL; }
	if(s_prevDepthStageSurf){ s_prevDepthStageSurf->Release(); s_prevDepthStageSurf = NULL; }
	s_prevDepthPending = false;
	s_prevDepthPendingValid = false;
	s_prevDepthCopyFrame = 0;
}


// Wave-2 temporal history: previous-frame normals (half-res, same dims as g_normalBufferTex)
IDirect3DTexture9 *g_prevNormalTex = NULL;
IDirect3DSurface9 *g_prevNormalSurf = NULL;
bool g_normalHistoryValid = false;


// Wave-2: create the previous-frame depth history texture (own R32F render target).
// A plain R32F render target is used instead of INTZ/DEPTHSTENCIL because INTZ is a
// texture format that can neither be read back via GetRenderTargetData (requires
// POOL_SYSTEMMEM) nor copied via StretchRect (requires a plain depth-stencil surface).
// The history is instead populated by rendering a fullscreen quad that samples the
// current scene depth (see CopyDepthToPrev).
// Res-aware: mirrors the velocity/normal buffer idiom — recreate when dims change.
void CreatePrevDepthTexture(IDirect3DDevice9 *dev, int w, int h)
{
	if(!dev || w < 1 || h < 1) return;
	if(g_prevDepthTex && g_prevDepthSurf && s_prevDepthStageTex && s_prevDepthStageSurf &&
	   s_prevDepthW == w && s_prevDepthH == h) return;

	// Create the replacement pair FIRST (guarded): on fault/failure the
	// previous history textures stay intact and only g_prevDepthValid is
	// cleared, so the dependent temporal pass skips cleanly and no
	// half-created handle is ever stored. Dims are re-checked every call, so
	// a kept stale-size texture is retried next frame.
	IDirect3DTexture9 *newTex = guardedCreateRTTexture(dev, (UINT)w, (UINT)h,
		D3DFMT_R32F, "prevDepth");
	IDirect3DTexture9 *newStage = newTex ? guardedCreateRTTexture(dev, (UINT)w, (UINT)h,
		D3DFMT_R32F, "prevDepthStage") : NULL;
	IDirect3DSurface9 *newSurf = NULL;
	IDirect3DSurface9 *newStageSurf = NULL;
	bool pairOk = false;
	if(newTex && newStage){
		if(SUCCEEDED(newTex->GetSurfaceLevel(0, &newSurf)) && newSurf &&
		   SUCCEEDED(newStage->GetSurfaceLevel(0, &newStageSurf)) && newStageSurf)
			pairOk = true;
	}
	if(!pairOk){
		if(newSurf){ newSurf->Release(); newSurf = NULL; }
		if(newStageSurf){ newStageSurf->Release(); newStageSurf = NULL; }
		if(newTex){ newTex->Release(); newTex = NULL; }
		if(newStage){ newStage->Release(); newStage = NULL; }
		if(dbglog_throttle("prevDepth_create_fail"))
			dbglog("[PostFX] CreatePrevDepthTexture: R32F %dx%d creation failed - keeping %p, history invalid",
			       w, h, g_prevDepthTex);
		FailPrevDepthHistory();
		return;
	}

	// Swap in the new pair, then release the previous one (both ping-pong halves).
	if(g_prevDepthTex) g_prevDepthTex->Release();
	if(g_prevDepthSurf) g_prevDepthSurf->Release();
	if(s_prevDepthStageTex) s_prevDepthStageTex->Release();
	if(s_prevDepthStageSurf) s_prevDepthStageSurf->Release();
	g_prevDepthTex = newTex;
	g_prevDepthSurf = newSurf;
	s_prevDepthStageTex = newStage;
	s_prevDepthStageSurf = newStageSurf;
	s_prevDepthW = w;
	s_prevDepthH = h;
	FailPrevDepthHistory(); // fresh targets: no history yet
	s_prevDepthCopyFrame = 0;
	dbglog("InitSSAOResources: prevDepth R32F texture created OK %dx%d (ping-pong pair)", w, h);
}

// Wave-2: copy current depth (g_ssaoDepthTex) into the previous-frame history texture
// by rendering a fullscreen quad whose pixel shader samples the scene depth and writes
// it to the R32F render target. History is only marked valid when the draw succeeds.

// True when the SSAO overhaul temporal/history path runs this frame. It is the
// only reader of the prev-normal history (s6) and of the bilateral blur
// ping-pong; the prev-depth history (s5) is shared with SMAA/velocity below.
// Mirrors the overhaul dispatch gate in ColourFilter_switch.
static bool SSAOHistoryHasConsumer(void)
{
	return config && config->ssaoEnable && SSAO_Temporal &&
	       (config->ssaoTemporalEnable || config->ssaoBlurPasses > 0);
}

// True when something this frame reads the previous-frame depth history
// (g_prevDepthTex): SSAO overhaul (s5), SMAA temporal resolve (s4) and
// velocity reconstruction (s1). Mirrors the gate at each read site.
static bool DepthHistoryHasConsumer(void)
{
	if(!config)
		return false;
	if(SSAOHistoryHasConsumer())
		return true;
	// SMAA temporal resolves history with prev depth when velocity is live.
	if(config->smaaEnable && SMAA_Temporal && config->velocityBufferEnable)
		return true;
	// Velocity reconstruction reprojects against the stored prev VP + depth.
	if(config->velocityBufferEnable && VelocityReconstruct &&
	   VelocityBufferHasConsumer())
		return true;
	return false;
}

void CopyDepthToPrev(void)
{
	// Publish the staged copy from the previous frame first: everything that
	// runs later this frame (SMAA Pass 3 is the late consumer) must read
	// frame N-1 depth, not the copy this call is about to render.
	PublishPrevDepthHistory();

	// Bounded receipt: velocity texture created earlier this frame, the
	// published previous-frame depth SMAA Pass 3 will bind on s4, and the
	// renderFrame of the last completed depth copy.
	if(config && config->smaaEnable && SMAA_Temporal && dbglog_throttle("smaa_hist"))
		dbglog("[SMAAHist] pass3 vel=%p prevDepth=%p copyFrame=%u",
		       (void*)g_velocityTex,
		       (void*)(g_prevDepthValid ? g_prevDepthTex : NULL),
		       s_prevDepthCopyFrame);

	// No consumer this frame: the RT flip + fullscreen depth copy below is
	// pure overhead. Drop the history flag so a consumer that turns on later
	// never reads a stale copy (same one-frame warm-up as a texture recreate).
	if(!DepthHistoryHasConsumer()){
		FailPrevDepthHistory();
		return;
	}
	RefreshSSAODepthAlias(); // depthhook may have recreated INTZ mid-frame
	if(!g_ssaoDepthTex){
		FailPrevDepthHistory();
		return;
	}
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev){ FailPrevDepthHistory(); return; }
	if(!ClampShader){ FailPrevDepthHistory(); return; }

	// Res-aware lazy (re)create of the history texture (full camera resolution).
	RwRaster *camRas = Scene.camera ? RwCameraGetRaster(Scene.camera) : NULL;
	if(!camRas){ FailPrevDepthHistory(); return; }
	if(camRas->width < 1 || camRas->height < 1){ FailPrevDepthHistory(); return; }
	CreatePrevDepthTexture(dev, camRas->width, camRas->height);

	if(!g_prevDepthTex || !g_prevDepthSurf ||
	   !s_prevDepthStageTex || !s_prevDepthStageSurf){ FailPrevDepthHistory(); return; }
	// Recreate failure keeps the old same-format pair intact (see
	// CreatePrevDepthTexture); never copy into a stale-size pair, or the
	// published history would be sampled at the wrong scale next frame.
	if(s_prevDepthW != camRas->width || s_prevDepthH != camRas->height){
		FailPrevDepthHistory();
		return;
	}

	// Save current RT, DS, viewport. The RT save is checked: it is the only
	// value the restore below can put back, and on failure there is nothing to
	// restore - binding the history RT now would strand the device on it (and
	// the restore would have to bind NULL). Skip the copy instead.
	IDirect3DSurface9 *oldRT = NULL;
	IDirect3DSurface9 *oldDS = NULL;
	// Viewport seeded with the camera rect: the copy swaps in the staging
	// viewport, so a failed capture must not replay uninitialised stack.
	D3DVIEWPORT9 oldVP = { 0, 0, (DWORD)camRas->width, (DWORD)camRas->height, 0.0f, 1.0f };
	HRESULT hrGetRT = dev->GetRenderTarget(0, &oldRT);
	bool haveDS = SUCCEEDED(dev->GetDepthStencilSurface(&oldDS)) && oldDS != NULL;
	if(!haveDS && oldDS){ oldDS->Release(); oldDS = NULL; }
	bool haveVP = SUCCEEDED(dev->GetViewport(&oldVP));
	if(!haveVP && dbglog_throttle("prevDepth_vp_get_fail"))
		dbglog("[PostFX] CopyDepthToPrev: GetViewport failed - restoring %dx%d fallback viewport",
			camRas->width, camRas->height);
	if(!haveDS && dbglog_throttle("prevDepth_ds_get_fail"))
		dbglog("[PostFX] CopyDepthToPrev: GetDepthStencilSurface failed - DS restore skipped");
	if(FAILED(hrGetRT) || !oldRT){
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		FailPrevDepthHistory();
		if(dbglog_throttle("prevDepth_getRT_fail"))
			dbglog("[PostFX] CopyDepthToPrev: GetRenderTarget failed hr=0x%08X - copy skipped", (unsigned)hrGetRT);
		return;
	}

	// volatile: written in the __try and read/written in the __except handler.
	volatile bool ok = false;
	volatile bool depthSuspended = false;

	// PS c0-c7 snapshot: the copy uploads c0; replay through the rw writer so
	// cached copies stay coherent with the device.
	float savedPSConsts[4 * 8];
	volatile bool savedPSConstsValid = false;
	// Sampler s0 snapshot: this pass forces CLAMP/POINT and must not leak it.
	DWORD s0AddrU = D3DTADDRESS_WRAP, s0AddrV = D3DTADDRESS_WRAP;
	DWORD s0Mag = D3DTEXF_LINEAR, s0Min = D3DTEXF_LINEAR;
	bool s0AddrUOk = false, s0AddrVOk = false, s0MagOk = false, s0MinOk = false;

	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom); // before Store (raw Set below)
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

	// Bind the STAGING target (not the consumer-visible history: SMAA Pass 3
	// still reads g_prevDepthTex later this frame). Checked: on failure the
	// fullscreen draw below would land on whatever RT is still bound and the
	// history would still be marked valid. Keep history invalid, log once
	// (below) and skip.
	HRESULT hrBind = dev->SetRenderTarget(0, s_prevDepthStageSurf);
	if(FAILED(hrBind)){
		g_prevDepthValid = false;
	}else{
		dev->SetDepthStencilSurface(NULL);
		D3DVIEWPORT9 pdVP = { 0, 0, (DWORD)s_prevDepthW, (DWORD)s_prevDepthH, 0.0f, 1.0f };
		dev->SetViewport(&pdVP);

		savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 8));

		LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatch below
		__try {
			g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
			// Suspend depth hook so g_ssaoDepthTex (INTZ) can be sampled while not bound as DS
			DepthHook_Suspend();
			depthSuspended = true;

			// Snapshot s0 sampler state (per slot: a partial read failure must
			// not skip restoring the others).
			s0AddrUOk = SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_ADDRESSU, &s0AddrU));
			s0AddrVOk = SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_ADDRESSV, &s0AddrV));
			s0MagOk = SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &s0Mag));
			s0MinOk = SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MINFILTER, &s0Min));

			dev->SetTexture(0, g_ssaoDepthTex);
			dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);

			// ClampShader is the generic s0→RT copy shader; c0={min,max,tonemap,0} with
			// [0,1] clamp is a no-op for depth (already in [0,1]).
			float c0[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(0, c0, 1);

			// Camera-sized UV 0..1 quad (NOT colorfilterVerts: the hardcoded
			// 2048² quad only writes UV 0..0.9375 x 0..0.5273 into the
			// camera-sized history, leaving the right edge + bottom half of
			// the prev-depth history stale).
			SetupFullscreenQuad((float)s_prevDepthW, (float)s_prevDepthH);
			overrideIm2dPixelShader = ClampShader;
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
			overrideIm2dPixelShader = nil;

			// Unbind INTZ from s0 BEFORE the hook re-binds it as DS (feedback-lock
			// guard, mirrors DrawSSAO/DrawHeightFog); the cleanup below stays as-is.
			dev->SetTexture(0, NULL);
			DepthHook_Restore();
			depthSuspended = false;
			ok = true;
		} __except(EXCEPTION_EXECUTE_HANDLER){
			overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault

			dev->SetTexture(0, NULL); // same unbind before the bail-out Restore
			if(depthSuspended)
				DepthHook_Restore(); // keep Suspend/Restore balanced on fault (only if opened)
			depthSuspended = false;
		}
		g_inGuardedIm2DPass = outerGuard;
	}

	dev->SetTexture(0, NULL);
	// Restore the exact incoming s0 sampler modes (previously forced LINEAR and
	// never put ADDRESSU/V back, leaking CLAMP onto s0).
	if(s0AddrUOk) dev->SetSamplerState(0, D3DSAMP_ADDRESSU, s0AddrU);
	if(s0AddrVOk) dev->SetSamplerState(0, D3DSAMP_ADDRESSV, s0AddrV);
	if(s0MagOk) dev->SetSamplerState(0, D3DSAMP_MAGFILTER, s0Mag);
	if(s0MinOk) dev->SetSamplerState(0, D3DSAMP_MINFILTER, s0Min);
	if(savedPSConstsValid){
		for(int i = 0; i < 8; i++)
			RwD3D9SetPixelShaderConstant(i, &savedPSConsts[4 * i], 1);
		savedPSConstsValid = false;
	}

	CPostEffects::ImmediateModeRenderStatesReStore();
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom);
		rawGeomSaved = false;
	}

	dev->SetViewport(&oldVP);
	// Restore checked. oldRT is guaranteed non-NULL (checked save above), so
	// this never binds NULL; a failed bind leaves the history RT bound, which
	// the next pass rebinds anyway.
	HRESULT hrRestore = dev->SetRenderTarget(0, oldRT);
	if(FAILED(hrRestore) && dbglog_throttle("prevDepth_restore_fail"))
		dbglog("[PostFX] CopyDepthToPrev: restore SetRenderTarget failed hr=0x%08X", (unsigned)hrRestore);
	if(haveDS)
		dev->SetDepthStencilSurface(oldDS);
	if(oldRT) oldRT->Release();
	if(oldDS) oldDS->Release();

	// Stage the completed copy as NEXT frame's history. The consumer-visible
	// g_prevDepthTex / g_prevDepthValid stay untouched on success so a late
	// consumer in this frame (SMAA Pass 3) still reads the previous frame's
	// depth. PublishPrevDepthHistory swaps it in at the next frame start.
	if(ok && s_prevDepthStageTex && s_prevDepthStageSurf){
		s_prevDepthPending = true;
		s_prevDepthPendingValid = true;
		s_prevDepthCopyFrame = (unsigned)RWSRCGLOBAL(renderFrame);
	}else{
		FailPrevDepthHistory();
	}
	if(!ok && !s_prevDepthLogDone){
		s_prevDepthLogDone = true;
		if(FAILED(hrBind))
			dbglog("[PostFX] CopyDepthToPrev: SetRenderTarget(prevDepth) failed hr=0x%08X - prev-depth history disabled (one-shot)", (unsigned)hrBind);
		else
			dbglog("[PostFX] CopyDepthToPrev: depth copy failed, prev-depth history disabled (one-shot)");
	}
}

// Wave-2: copy the current-frame normal buffer into the previous-frame history
// texture (half-res). MUST run AFTER the SSAO dispatch has sampled s6: the old
// call site was at the end of DrawNormalBufferToTexture (i.e. BEFORE SSAO), so
// s6 already held the CURRENT normals and T7's history rejection compared this
// frame against itself. Called next to CopyDepthToPrev in ColourFilter_switch.
void CopyNormalToPrev(void)
{
	// Only the SSAO overhaul history (s6) reads prev normals: with that path
	// off, the StretchRect is dead work (and its history flag would never be
	// consumed anyway).
	if(!SSAOHistoryHasConsumer()){
		g_normalHistoryValid = false;
		return;
	}
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !g_normalBufferTex || !g_prevNormalTex || !g_prevNormalSurf){
		g_normalHistoryValid = false;
		return;
	}
	IDirect3DSurface9 *srcSurf = NULL;
	if(SUCCEEDED(g_normalBufferTex->GetSurfaceLevel(0, &srcSurf)) && srcSurf){
		g_normalHistoryValid = SUCCEEDED(dev->StretchRect(srcSurf, NULL, g_prevNormalSurf, NULL, D3DTEXF_NONE));
	}else{
		g_normalHistoryValid = false;
	}
	if(srcSurf) srcSurf->Release(); // released on every exit, incl. a failed StretchRect
}


// True when something this frame actually reads the velocity buffer. Without
// a consumer the full-screen depth reconstruction is pure waste (the buffer is
// enabled by default even with motion blur / SMAA / SSAO temporal all off).
static bool VelocityBufferHasConsumer(void)
{
	if(!config)
		return false;
	// Motion blur samples velocity directly (same gate as DrawMotionBlur).
	if(config->motionBlurEnable && MotionBlur_Burnout)
		return true;
	// SMAA edge motion detection binds it on s3; the temporal resolve
	// reprojects history with it (additionally gated on g_velocityFrameValid).
	if(config->smaaEnable && (SMAA_Temporal || SMAA_EdgeMotionDepth))
		return true;
	// SSAO overhaul temporal reprojection samples it on s3 (gate mirrors :3376).
	if(config->ssaoEnable && SSAO_Temporal &&
	   (config->ssaoTemporalEnable || config->ssaoBlurPasses > 0))
		return true;
	return false;
}

void DrawVelocityBuffer(void)
{
	// Publish the previous frame's staged depth copy BEFORE velocity / SSAO /
	// SMAA read the history this frame (replaces the old ordering where the
	// copy at the ColourFilter_switch site overwrote history before SMAA).
	PublishPrevDepthHistory();
	RefreshSSAODepthAlias(); // depthhook may have recreated INTZ mid-frame
	// Frame-start clear: only the render below may re-validate this flag.
	g_velocityFrameValid = false;
	// Stale-history guard: g_prevVPValid is re-armed only by the first-frame
	// seed or by a completed velocity render below. Every early-out after this
	// point (depth unavailable, no consumer, pause/menu, no camera, RT bind
	// fail, fault) leaves it false, so the next rendered velocity frame
	// re-seeds instead of reprojecting against a VP from before the gap.
	bool prevVPWasValid = g_prevVPValid;
	g_prevVPValid = false;
	if(!config || !config->velocityBufferEnable || !VelocityReconstruct)
		return;
	// No consumer needs motion vectors this frame: skip the depth
	// reconstruction. The flag stays false, so SMAA's temporal resolve keeps
	// falling back to the spatial copy.
	if(!VelocityBufferHasConsumer())
		return;
	if(!CPostEffects::pRasterFrontBuffer)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (gap frames used to create the
	// velocity texture for one frame at every subscene boundary).
	if(IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	if(!Scene.camera)
		return;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas)
		return;
	int w = camRas->width;
	int h = camRas->height;
	if(w < 1 || h < 1)
		return;

	// Bail if depth texture is not available — velocity reconstruction needs
	// depth. Checked before the lazy-init so a disabled depth hook does no
	// texture work; an existing buffer is still neutralised so reprojection
	// consumers don't shift history with stale/garbage motion vectors.
	if(!g_ssaoDepthTex){
		if(g_velocitySurf && s_velocityW > 0 && s_velocityH > 0)
			guardedClearRTAndRestore(dev, g_velocitySurf, s_velocityW, s_velocityH, D3DCOLOR_ARGB(0, 128, 128, 0), "velocity_neutral");
		if(dbglog_throttle("vel_no_depth"))
			dbglog("[PostFX] DrawVelocityBuffer: g_ssaoDepthTex NULL, skipping");
		return;
	}

	// Lazy-init velocity texture (res-aware: recreate if camera resolution changed)
	if(!g_velocityTex || w != s_velocityW || h != s_velocityH){
		if(g_velocityTex){
			if(g_velocitySurf){ g_velocitySurf->Release(); g_velocitySurf = NULL; }
			g_velocityTex->Release();
			g_velocityTex = NULL;
		}
		g_velocityTex = guardedCreateRTTexture(dev, w, h, D3DFMT_A8R8G8B8, "velocity");
		if(!g_velocityTex){
			dbglog("[PostFX] DrawVelocityBuffer: CreateTexture velocity failed");
			config->velocityBufferEnable = 0;
			return;
		}
		// Checked: on failure there is no RT surface. Booking the size key
		// anyway would make every later frame skip the lazy-init, render into
		// a NULL surface and still set g_velocityFrameValid. Clear the key so
		// the next frame retries the create.
		if(FAILED(g_velocityTex->GetSurfaceLevel(0, &g_velocitySurf)) || !g_velocitySurf){
			dbglog("[PostFX] DrawVelocityBuffer: GetSurfaceLevel failed");
			if(g_velocitySurf){ g_velocitySurf->Release(); g_velocitySurf = NULL; }
			g_velocityTex->Release();
			g_velocityTex = NULL;
			s_velocityW = 0;
			s_velocityH = 0;
			return;
		}
		s_velocityW = w;
		s_velocityH = h;
		dbglog("[PostFX] DrawVelocityBuffer: texture created %dx%d", w, h);
		// A fresh D3DPOOL_DEFAULT RT holds driver garbage. Consumers (SMAA
		// edge/temporal, SSAO temporal) key "velocity available" on the
		// POINTER, so an unwritten buffer must read as NO motion: clear to
		// the neutral velocity (0.5,0.5 -> 0 after *2-1).
		if(g_velocitySurf)
			guardedClearRTAndRestore(dev, g_velocitySurf, w, h, D3DCOLOR_ARGB(0, 128, 128, 0), "velocity_neutral");
	}

	// Store current VP matrix for next frame
	D3DMATRIX curView, curProj;
	dev->GetTransform(D3DTS_VIEW, &curView);
	dev->GetTransform(D3DTS_PROJECTION, &curProj);

	// Compute current VP = View * Proj (D3D9 convention)
	D3DMATRIX curVP;
	{
		// Manual 4x4 matrix multiply (avoids D3DX dependency)
		for(int r = 0; r < 4; r++)
			for(int c = 0; c < 4; c++){
				float sum = 0;
				for(int k = 0; k < 4; k++)
					sum += curView.m[r][k] * curProj.m[k][c];
				curVP.m[r][c] = sum;
			}
	}

	// Skip first frame (no previous VP yet)
	if(!prevVPWasValid){
		memcpy(&g_prevVPMatrix, &curVP, sizeof(D3DMATRIX));
		g_prevVPValid = true;
		return;
	}

	// Compute inverse of current VP (manual 4x4 inverse via cofactors)
	D3DMATRIX invCurVP;
	{
		// Compute 2x2 subdeterminants of last two rows
		float s0 = curVP.m[0][0] * curVP.m[1][1] - curVP.m[1][0] * curVP.m[0][1];
		float s1 = curVP.m[0][0] * curVP.m[1][2] - curVP.m[1][0] * curVP.m[0][2];
		float s2 = curVP.m[0][0] * curVP.m[1][3] - curVP.m[1][0] * curVP.m[0][3];
		float s3 = curVP.m[0][1] * curVP.m[1][2] - curVP.m[1][1] * curVP.m[0][2];
		float s4 = curVP.m[0][1] * curVP.m[1][3] - curVP.m[1][1] * curVP.m[0][3];
		float s5 = curVP.m[0][2] * curVP.m[1][3] - curVP.m[1][2] * curVP.m[0][3];

		float c5 = curVP.m[2][2] * curVP.m[3][3] - curVP.m[3][2] * curVP.m[2][3];
		float c4 = curVP.m[2][1] * curVP.m[3][3] - curVP.m[3][1] * curVP.m[2][3];
		float c3 = curVP.m[2][1] * curVP.m[3][2] - curVP.m[3][1] * curVP.m[2][2];
		float c2 = curVP.m[2][0] * curVP.m[3][3] - curVP.m[3][0] * curVP.m[2][3];
		float c1 = curVP.m[2][0] * curVP.m[3][2] - curVP.m[3][0] * curVP.m[2][2];
		float c0 = curVP.m[2][0] * curVP.m[3][1] - curVP.m[3][0] * curVP.m[2][1];

		float det = s0*c5 - s1*c4 + s2*c3 + s3*c2 - s4*c1 + s5*c0;
		float invDet = 1.0f / max(fabs(det), 1e-7f);

		invCurVP.m[0][0] = ( curVP.m[1][1]*c5 - curVP.m[1][2]*c4 + curVP.m[1][3]*c3) * invDet;
		invCurVP.m[0][1] = (-curVP.m[0][1]*c5 + curVP.m[0][2]*c4 - curVP.m[0][3]*c3) * invDet;
		invCurVP.m[0][2] = ( curVP.m[3][1]*s5 - curVP.m[3][2]*s4 + curVP.m[3][3]*s3) * invDet;
		invCurVP.m[0][3] = (-curVP.m[2][1]*s5 + curVP.m[2][2]*s4 - curVP.m[2][3]*s3) * invDet;
		invCurVP.m[1][0] = (-curVP.m[1][0]*c5 + curVP.m[1][2]*c2 - curVP.m[1][3]*c1) * invDet;
		invCurVP.m[1][1] = ( curVP.m[0][0]*c5 - curVP.m[0][2]*c2 + curVP.m[0][3]*c1) * invDet;
		invCurVP.m[1][2] = (-curVP.m[3][0]*s5 + curVP.m[3][2]*s2 - curVP.m[3][3]*s1) * invDet;
		invCurVP.m[1][3] = ( curVP.m[2][0]*s5 - curVP.m[2][2]*s2 + curVP.m[2][3]*s1) * invDet;
		invCurVP.m[2][0] = ( curVP.m[1][0]*c4 - curVP.m[1][1]*c2 + curVP.m[1][3]*c0) * invDet;
		invCurVP.m[2][1] = (-curVP.m[0][0]*c4 + curVP.m[0][1]*c2 - curVP.m[0][3]*c0) * invDet;
		invCurVP.m[2][2] = ( curVP.m[3][0]*s4 - curVP.m[3][1]*s2 + curVP.m[3][3]*s0) * invDet;
		invCurVP.m[2][3] = (-curVP.m[2][0]*s4 + curVP.m[2][1]*s2 - curVP.m[2][3]*s0) * invDet;
		invCurVP.m[3][0] = (-curVP.m[1][0]*c3 + curVP.m[1][1]*c1 - curVP.m[1][2]*c0) * invDet;
		invCurVP.m[3][1] = ( curVP.m[0][0]*c3 - curVP.m[0][1]*c1 + curVP.m[0][2]*c0) * invDet;
		invCurVP.m[3][2] = (-curVP.m[3][0]*s3 + curVP.m[3][1]*s1 - curVP.m[3][2]*s0) * invDet;
		invCurVP.m[3][3] = ( curVP.m[2][0]*s3 - curVP.m[2][1]*s1 + curVP.m[2][2]*s0) * invDet;
	}

	// Render velocity buffer
	volatile bool velocityRendered = false; // written in __try/handler, read after
	volatile bool depthSuspended = false;
	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom); // BEFORE Store (DepthHook below writes raw ZENABLE)
	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatch below
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERNEAREST);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

	// Set velocity render target. The bind is checked: on failure the Clear
	// below would wipe whatever RT is still bound (the camera frame) and the
	// draw would leave no valid velocity frame. Log once (throttled), keep
	// g_velocityFrameValid cleared and skip the pass.
	// The RT save is checked too: it is the only value the restore below can
	// put back, so if it fails the velocity RT is never bound (otherwise the
	// restore would have to bind NULL).
	IDirect3DSurface9 *origRT = NULL;
	HRESULT hrGetRT = dev->GetRenderTarget(0, &origRT);
	bool rtSaved = SUCCEEDED(hrGetRT) && origRT != NULL;
	HRESULT hrBind = E_FAIL;
	// Sampler snapshot: the velocity pass forces POINT on s0/s1 and CLAMP on
	// s1. Per-slot capture flags so a failed Get never replays a pre-seeded
	// default over an incoming state the pass did not modify.
	DWORD velS0Mag = D3DTEXF_LINEAR, velS0Min = D3DTEXF_LINEAR;
	DWORD velS1Mag = D3DTEXF_LINEAR, velS1Min = D3DTEXF_LINEAR;
	DWORD velS1AddrU = D3DTADDRESS_WRAP, velS1AddrV = D3DTADDRESS_WRAP;
	bool velS0MagOk = false, velS0MinOk = false;
	bool velS1MagOk = false, velS1MinOk = false;
	bool velS1AddrUOk = false, velS1AddrVOk = false;
	// PS c0-c9 snapshot: the velocity pass uploads invVP/prevVP/screen/prevDepth
	// and previously never restored them (leaked into the following passes).
	float savedPSConsts[4 * 10];
	bool savedPSConstsValid = false;
	bool velocityBound = false;
	if(rtSaved){
		hrBind = dev->SetRenderTarget(0, g_velocitySurf);
	}else if(dbglog_throttle("velocity_getRT_fail")){
		dbglog("[PostFX] DrawVelocityBuffer: GetRenderTarget failed hr=0x%08X - pass skipped", (unsigned)hrGetRT);
	}
	if(FAILED(hrBind)){
		g_velocityFrameValid = false;
		if(rtSaved && dbglog_throttle("velocity_setRT_fail"))
			dbglog("[PostFX] DrawVelocityBuffer: SetRenderTarget(velocity) failed hr=0x%08X - pass skipped", (unsigned)hrBind);
	}else{
		velocityBound = true;
		dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(0, 128, 128, 0), 1.0f, 0);
		velS0MagOk = SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &velS0Mag));
		velS0MinOk = SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MINFILTER, &velS0Min));
		velS1MagOk = SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_MAGFILTER, &velS1Mag));
		velS1MinOk = SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_MINFILTER, &velS1Min));
		velS1AddrUOk = SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_ADDRESSU, &velS1AddrU));
		velS1AddrVOk = SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_ADDRESSV, &velS1AddrV));
		savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 10));

		// Suspend depth hook: unbind INTZ as DS so it can be sampled on s0
		__try {
			g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
			DepthHook_Suspend();
			depthSuspended = true;

			// Bind depth texture on s0
			dev->SetTexture(0, g_ssaoDepthTex);
			dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			// Wave-2: previous-frame depth on s1 (POINT/CLAMP, NULL-safe)
			dev->SetTexture(1, g_prevDepthValid ? g_prevDepthTex : NULL);
			dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_POINT);

			// Upload constants
			RwD3D9SetPixelShaderConstant(0, &invCurVP, 4); // c0-c3: inverse current VP
			RwD3D9SetPixelShaderConstant(4, &g_prevVPMatrix, 4); // c4-c7: previous VP
			float screenParams[4] = { (float)w, (float)h, 1.0f/max((float)w, 1e-7f), 1.0f/max((float)h, 1e-7f) };
			RwD3D9SetPixelShaderConstant(8, screenParams, 1); // c8: screen params
			// c9: Wave-2 prev-depth {prevDepthValid, farPlane, 0, 0} (finite-capped)
			float farP = ClampFiniteFloat(Scene.camera->farPlane, 1.0f, 1.0e9f);
			float c9PrevDepth[4] = { (float)g_prevDepthValid, farP, 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(9, c9PrevDepth, 1);

			// Render fullscreen quad — camera-sized with UV 0..1, NOT
			// colorfilterVerts (0..2048 positions): the velocity RT is w x h, so
			// the game's quad clipped at the screen only wrote UV 0..0.9375 x
			// 0..0.527 — the right edge and the WHOLE BOTTOM HALF of the velocity
			// buffer kept the Clear() value (zero velocity) and every reprojection
			// consumer (SMAA temporal history, SSAO temporal, motion blur) was
			// unshifted there -> trailing/ghosting on the lower half of the screen.
			SetupFullscreenQuad((float)w, (float)h);
			overrideIm2dPixelShader = VelocityReconstruct;
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
			overrideIm2dPixelShader = nil;
			velocityRendered = true;

			// Unbind INTZ from s0 before the hook re-binds it as DS (feedback-lock
			// guard, mirrors DrawSSAO/DrawHeightFog); the cleanup below stays as-is.
			dev->SetTexture(0, NULL);
			// Restore depth hook (re-binds INTZ as DS)
			DepthHook_Restore();
			depthSuspended = false;
		} __except(EXCEPTION_EXECUTE_HANDLER){
			overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault
			velocityRendered = false;	// no complete velocity frame on fault

			dbglog("[PostFX] DrawVelocityBuffer CRASHED in depth pass exception=0x%08X", GetExceptionCode());
			dev->SetTexture(0, NULL); // same unbind before the bail-out Restore
			if(depthSuspended)
				DepthHook_Restore(); // Restore on bail to keep Suspend/Restore balanced
			depthSuspended = false;
			// RT is still the velocity surface here: overwrite any partial
			// draw with the neutral velocity so pointer-keyed consumers (SMAA
			// edge, SSAO) never read torn vectors from the faulted frame.
			dev->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_ARGB(0, 128, 128, 0), 1.0f, 0);
		}
		g_inGuardedIm2DPass = outerGuard;
	}

	// Restore render target (checked; only when the save succeeded, so this
	// never binds NULL - a failed restore leaves the velocity RT bound, which
	// the next pass rebinds anyway).
	if(rtSaved){
		HRESULT hrRestore = dev->SetRenderTarget(0, origRT);
		if(FAILED(hrRestore) && dbglog_throttle("velocity_restore_fail"))
			dbglog("[POSTFX] DrawVelocityBuffer: restore SetRenderTarget failed hr=0x%08X", (unsigned)hrRestore);
	}
	if(origRT) origRT->Release();

	// Cleanup (only when this pass actually bound its textures; a skipped bind
	// must not unbind the caller's s0/s1 or overwrite its sampler modes).
	if(velocityBound){
		dev->SetTexture(0, NULL);
		if(velS0MinOk) dev->SetSamplerState(0, D3DSAMP_MINFILTER, velS0Min);
		if(velS0MagOk) dev->SetSamplerState(0, D3DSAMP_MAGFILTER, velS0Mag);
		dev->SetTexture(1, NULL);
		if(velS1MinOk) dev->SetSamplerState(1, D3DSAMP_MINFILTER, velS1Min);
		if(velS1MagOk) dev->SetSamplerState(1, D3DSAMP_MAGFILTER, velS1Mag);
		if(velS1AddrUOk) dev->SetSamplerState(1, D3DSAMP_ADDRESSU, velS1AddrU);
		if(velS1AddrVOk) dev->SetSamplerState(1, D3DSAMP_ADDRESSV, velS1AddrV);
		if(savedPSConstsValid){
			for(int i = 0; i < 10; i++)
				RwD3D9SetPixelShaderConstant(i, &savedPSConsts[4 * i], 1);
		}
	}

	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);

	CPostEffects::ImmediateModeRenderStatesReStore();
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom);
		rawGeomSaved = false;
	}
	// Store VP for next frame only when this frame actually produced a
	// velocity buffer. A failed bind / fault leaves g_prevVPValid false so
	// the next frame re-seeds (one-frame warm-up) instead of building a
	// velocity delta against a frame that was never rendered.
	if(velocityRendered){
		memcpy(&g_prevVPMatrix, &curVP, sizeof(D3DMATRIX));
		g_prevVPValid = true;
	}
	g_velocityFrameValid = velocityRendered;

	// NOTE: CopyDepthToPrev() moved to ColourFilter_switch, after DrawSSAO_Overhaul,
	// so SSAO temporal reprojection reads the actual previous-frame depth.
}

void
CPostEffects::DrawMotionBlur(void)
{
	// F10 (legacyFaithful, docs/reports/legacy-faithful-plan.md §2.2): motion
	// blur is a MISSING (mod-only) effect, so under legacyFaithful nothing is
	// drawn. Defence in depth - the call site in ColourFilter_switch is gated
	// and the effective config already leaves motionBlurEnable=0; this head
	// gate keeps the whole body (velocity/depth sampling of g_ssaoDepthTex,
	// front-buffer resync, state save/restore) unreachable even if either of
	// those is bypassed. legacyFaithful=0 makes this a no-op (byte-identical).
	if(config && config->legacyFaithful != 0){
		if(dbglog_first("LegacyFaithful_temporal"))
			dbglog("[LegacyFaithful] temporal gate active (F10: DrawMotionBlur skipped)");
		return;
	}
	// RefreshSSAODepthAlias() moved down to the first g_ssaoDepthTex consumer
	// in this function: it used to run here, i.e. on every disabled / paused /
	// deadzone frame too. DrawVelocityBuffer refreshes the alias unconditionally
	// at the top of ColourFilter_switch (before this call site), so the alias
	// is never staler here than it was at the old head position.
	static bool mbActivePrev = false; // speed tracker seeded on re-enable
	if(!config || !config->motionBlurEnable || !MotionBlur_Burnout){
		mbActivePrev = false;
		return;
	}
	if(!pRasterFrontBuffer)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (gap frames used to run the
	// whole MB path for one frame at every subscene boundary).
	if(IsGameInMenuOrPaused() || PostFxCutsceneActive()){
		mbActivePrev = false;
		return;
	}

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev)
		return;
	if(!Scene.camera)
		return;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas)
		return;
	int w = camRas->width;
	int h = camRas->height;
	if(w < 1 || h < 1)
		return;

	// Camera speed tracking for motion blur. Angular velocity comes from the
	// view-matrix delta (forward + up axes), linear from the eye delta, both
	// normalised per second with CTimer__ms_fTimeStep (milliseconds) so the
	// response is frame-rate independent. A static camera is exactly zero.
	static float prevCamX = 0, prevCamY = 0, prevCamZ = 0;
	static float prevAtX = 0, prevAtY = 0, prevAtZ = 0;
	static float prevUpX = 0, prevUpY = 0, prevUpZ = 0;
	static bool camInitialized = false;
	static float smoothLinVel = 0.0f; // units/s, smoothed
	static float smoothAngVel = 0.0f; // rad/s, smoothed

	// Speed response thresholds (per second). Translation: walking ~1.5 u/s,
	// city driving 10-30 u/s. Rotation: a hard corner is ~1 rad/s, a mouse
	// flick is much higher. Dead zones keep a static/slow camera blur-free.
	static const float kLinVelDead = 2.0f;
	static const float kLinVelFull = 12.0f;
	static const float kAngVelDead = 0.10f;
	static const float kAngVelFull = 1.0f;
	static const float kMBMaxBlurPx = 32.0f; // c3.w pixel cap (was 64)

	// Sanitize INI-backed blur knobs against the debug-menu ranges (raw INI
	// values bypass the sliders): NaN and out-of-range values used to reach
	// c0/c2 verbatim (NaN also bypassed the "< 1e-4" deadzone compare).
	float cfgStrength = ClampFiniteFloat(config->motionBlurStrength, 0.0f, 1.0f);
	float cfgRadial = ClampFiniteFloat(config->motionBlurRadial, 0.0f, 1.0f);
	float cfgSpeedFactor = ClampFiniteFloat(config->motionBlurSpeedFactor, 0.0f, 2.0f);

	float rawDt = max(CTimer__ms_fTimeStep, 1.0f) * 0.001f;
	bool frameGap = rawDt > 0.2f; // pause/loading hitch: camera may have jumped
	float dt = min(max(rawDt, 1.0f/240.0f), 0.25f);

	float cameraVelocity = 0.0f; // per-frame units (debug log only)
	float cameraRotation = 0.0f; // per-frame 1-cos sum (debug log only)
	float linVel = 0.0f;         // units per second
	float angVel = 0.0f;         // radians per second

	RwFrame *camFrame = RwCameraGetFrame(Scene.camera);
	if(camFrame){
		RwMatrix *camLTM = RwFrameGetLTM(camFrame);
		if(camLTM){
			if(camInitialized){
				float dx = camLTM->pos.x - prevCamX;
				float dy = camLTM->pos.y - prevCamY;
				float dz = camLTM->pos.z - prevCamZ;
				cameraVelocity = sqrtf(dx*dx + dy*dy + dz*dz);

				// Rotation delta over forward AND up axes (yaw+pitch+roll).
				// sqrt(2*(1-dot)) is the small-angle radian metric; it avoids
				// acos and saturates smoothly instead of exploding at pi.
				float dotAt = camLTM->at.x * prevAtX +
				              camLTM->at.y * prevAtY +
				              camLTM->at.z * prevAtZ;
				float dotUp = camLTM->up.x * prevUpX +
				              camLTM->up.y * prevUpY +
				              camLTM->up.z * prevUpZ;
				dotAt = max(-1.0f, min(1.0f, dotAt));
				dotUp = max(-1.0f, min(1.0f, dotUp));
				cameraRotation = (1.0f - dotAt) + (1.0f - dotUp);

				// Ignore jump cuts / teleports: one frame can move the eye
				// kilometres and would pin the blur for the whole fade-out.
				if(!frameGap && cameraVelocity < 40.0f){
					linVel = cameraVelocity / dt;
					angVel = (sqrtf(max(2.0f * (1.0f - dotAt), 0.0f)) +
					          sqrtf(max(2.0f * (1.0f - dotUp), 0.0f))) / dt;
				}
			}
			prevCamX = camLTM->pos.x;
			prevCamY = camLTM->pos.y;
			prevCamZ = camLTM->pos.z;
			prevAtX = camLTM->at.x;
			prevAtY = camLTM->at.y;
			prevAtZ = camLTM->at.z;
			prevUpX = camLTM->up.x;
			prevUpY = camLTM->up.y;
			prevUpZ = camLTM->up.z;
			camInitialized = true;
		}
	}

	// Exponential smoothing (frame-rate independent, ~80 ms): a single spike
	// (collision pop, cut) must not pin the blur, and stopping decays to zero
	// blur within a few frames. First frame after enable/unpause starts from
	// zero so a stale smoothed speed is never replayed.
	if(!mbActivePrev){
		smoothLinVel = 0.0f;
		smoothAngVel = 0.0f;
		mbActivePrev = true;
	}
	float smoothK = min(1.0f, dt * 12.0f);
	smoothLinVel += (linVel - smoothLinVel) * smoothK;
	smoothAngVel += (angVel - smoothAngVel) * smoothK;

	// Normalise to 0..1 (fastest of translation/turn), then smoothstep.
	float linNorm = (smoothLinVel - kLinVelDead) / (kLinVelFull - kLinVelDead);
	float angNorm = (smoothAngVel - kAngVelDead) / (kAngVelFull - kAngVelDead);
	float speedNorm = max(0.0f, min(1.0f, max(linNorm, angNorm)));
	float speedRamp = speedNorm * speedNorm * (3.0f - 2.0f * speedNorm);

	// Static camera = zero blur (also covers the first frame).
	if(speedRamp < 0.002f){
		if(dbglog_throttle("mb_out"))
			dbglog("[MBOut] drew=0 reason=speed_ramp_low velValid=0 w=%d h=%d ramp=%.4f norm=%.2f", w, h, speedRamp, speedNorm);
		return;
	}

	// Full-frame weight (legacy c2.y): 0 = edge-only lens blur, 1 = uniform.
	// Kept for the velocity/legacy shader path; the edge-gain term (c5.z)
	// keeps the radial profile dominant regardless.
	float fullFrameW = max(0.0f, min(1.0f, (speedNorm - 0.5f) * 2.0f));
	fullFrameW = fullFrameW * fullFrameW * (3.0f - 2.0f * fullFrameW);

	// Native speed-blur reconciliation (CPostEffects::SpeedFX - the racing
	// blur). gta-reversed gates it on m_bSpeedFX (0x8D5100),
	// m_bSpeedFXUserFlag (0x8D5108) and m_bSpeedFXUserFlagCurrentFrame
	// (0x8D5109); SpeedFX writes m_SpeedFXAlpha (0x8D5104, resting value 36).
	// The native trail is already baked into the front buffer we sample, so
	// we cannot remove it from here - scale our own blur down while it is
	// strong instead of stacking two camera blurs. Addresses: plugin-sdk-sa
	// CPostEffects (SA 1.0 US).
	bool nativeSpeedFxEnabled = *(bool*)0x8D5100;
	int nativeSpeedFxAlpha = *(int*)0x8D5104;
	float nativeW = 0.0f;
	if(nativeSpeedFxEnabled && nativeSpeedFxAlpha > 36)
		nativeW = min(1.0f, (float)(nativeSpeedFxAlpha - 36) / 64.0f) * speedRamp;
	float nativeScale = 1.0f - 0.75f * nativeW; // floor 0.25, never fully off

	// Camera-aware mode only tames the camera-only term (it was built to
	// fight nausea on fast turns), never the velocity-buffer term: scaling
	// the whole strength made racing blur weaker the faster you went.
	float cameraAwareScale = 1.0f;
	if(config->motionBlurCameraAware){
		float awareT = max(0.0f, min(1.0f, angNorm));
		cameraAwareScale = 1.0f - 0.65f * awareT; // floor 0.35
	}

	// effectiveStrength is speed-ramped FIRST: the walking deadzone zeroes both
	// the velocity-buffer term (c0.x) and the camera term (via speedRamp below).
	float effectiveStrength = cfgStrength * speedRamp * nativeScale;
	float cameraMovement = speedRamp;

	if(dbglog_throttle("mb_draw"))
		dbglog("[PostFX] DrawMotionBlur: vel=%.3f rot=%.3f lin=%.2f/s ang=%.2f/s norm=%.2f ramp=%.2f fullF=%.2f native=%d/%d w=%.2f strength=%.3f shader=%p",
			cameraVelocity, cameraRotation, smoothLinVel, smoothAngVel, speedNorm, speedRamp, fullFrameW,
			(int)nativeSpeedFxEnabled, nativeSpeedFxAlpha, nativeW, effectiveStrength, MotionBlur_Burnout);

	// Walking/idle deadzone: intensity ramp is 0 → nothing to blur, skip the
	// whole pass (nothing bound or synced yet on this path, so no state is
	// left dirty).
	if(effectiveStrength < 1e-4f){
		if(dbglog_throttle("mb_out"))
			dbglog("[MBOut] drew=0 reason=strength_deadzone velValid=0 w=%d h=%d strength=%.4f ramp=%.2f", w, h, effectiveStrength, speedRamp);
		return;
	}

	// Sub-pixel bound: MotionBlur_Burnout.hlsl early-outs EVERY pixel when its
	// blur length is < 0.5 px and returns the untouched s0 sample, so the
	// fullscreen draw would write the frame back over itself - pixel-identity
	// with not drawing at all. The CPU can bound the shader's pre-weight
	// blurAmount exactly:
	//   blurAmountPx <= (motionMagnitudeMax * c0.x + c2.x * c0.w) * screenW
	// because lensW / focalW / depthW are all <= 1 and the maxSamples UV cap
	// can only reduce the amount further. c2.x = camBlurPx / screenW and
	// c0.w = speedFactor, so the camera half is camBlurPx * cfgSpeedFactor.
	// The velocity half is bounded by the shader's own clamp of the motion
	// magnitude to maxBlurPx/screenW when this frame's velocity texture is
	// bound, or by the 1x1 neutral dummy (B = 0) when it is not; only an
	// unbound s1 (neutral texture creation failed - undefined 8-bit read)
	// falls back to the 8-bit texture maximum, which keeps the bound >= 0.5 px
	// and conservatively draws. With motionBlurStrength below ~0.013 the whole
	// pass is provably sub-pixel at 1080p: skip it BEFORE the front-buffer
	// resync and the state save/restore below (nothing is bound or synced yet
	// on this path, so no state is left dirty). Throttled receipt shares the
	// mb_out window with the other skip reasons.
	bool mbVelValid = config->velocityBufferEnable && g_velocityTex && g_velocityFrameValid;
	float mbVelPxMax = 0.0f;
	if(mbVelValid)
		mbVelPxMax = kMBMaxBlurPx * effectiveStrength; // shader clamp x c0.x
	else if(!GetNeutralVelocityTex())
		mbVelPxMax = effectiveStrength * (float)w;     // unbound s1: undefined read
	float mbCamPxMax = kMBMaxBlurPx * max(0.0f, effectiveStrength) *
	                   cameraMovement * cameraAwareScale * cfgSpeedFactor;
	float mbBoundPx = mbVelPxMax + mbCamPxMax;
	if(mbBoundPx < 0.5f){
		if(dbglog_throttle("mb_out"))
			dbglog("[MBOut] drew=0 reason=subpixel_bound velValid=%d w=%d h=%d strength=%.4f boundPx=%.3f camPx=%.3f velPx=%.3f",
				(int)mbVelValid, w, h, effectiveStrength, mbBoundPx, mbCamPxMax, mbVelPxMax);
		return;
	}

	// Depth source for s2. The shader samples s2 unconditionally (depth-aware
	// blur scaling); an unavailable INTZ falls back to the 1x1 far-plane
	// texture. If even the fallback cannot be created, sampling an unbound
	// stage would be undefined on SM3.0 (driver-dependent depth weights) -
	// skip the whole pass before touching the front buffer or render state.
	RefreshSSAODepthAlias(); // depthhook may have recreated INTZ mid-frame
	IDirect3DTexture9 *mbDepthTex = g_ssaoDepthTex ? g_ssaoDepthTex : GetDepthFallbackTex();
	if(!mbDepthTex){
		if(dbglog_throttle("mb_out"))
			dbglog("[MBOut] drew=0 reason=no_depth_tex velValid=0 w=%d h=%d strength=%.4f", w, h, effectiveStrength);
		return;
	}

	// Re-sync the front buffer: ColourFilter_Modern leaves pRasterFrontBuffer
	// at the pre-tonemap grade, so binding it stale would repaint the camera
	// from an intermediate frame and make motion blur look like it bypasses
	// colour filtering/tonemapping. Reads the CURRENT post-grade frame. Kept
	// below every cheap gate (enable/shader-null, menu/pause, speedRamp,
	// effectiveStrength, sub-pixel bound, depth source) so the copy only runs
	// when the blur actually draws, and above the s0 bind (the first real
	// sample).
	CPostEffects::UpdateFrontBuffer();

	// Setup render states
	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom); // before Store (raw Set below)
	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatch below
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

	// Sampler snapshot for stages 1 (velocity) and 2 (depth): the pass forces
	// POINT/CLAMP on them; replay the exact incoming values on exit. Per-slot
	// capture flags so a failed Get never replays a pre-seeded default.
	DWORD mbS1AddrU = D3DTADDRESS_WRAP, mbS1AddrV = D3DTADDRESS_WRAP;
	DWORD mbS1Mag = D3DTEXF_LINEAR, mbS1Min = D3DTEXF_LINEAR;
	DWORD mbS2AddrU = D3DTADDRESS_WRAP, mbS2AddrV = D3DTADDRESS_WRAP;
	DWORD mbS2Mag = D3DTEXF_LINEAR, mbS2Min = D3DTEXF_LINEAR;
	bool mbS1AddrUOk = SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_ADDRESSU, &mbS1AddrU));
	bool mbS1AddrVOk = SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_ADDRESSV, &mbS1AddrV));
	bool mbS1MagOk = SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_MAGFILTER, &mbS1Mag));
	bool mbS1MinOk = SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_MINFILTER, &mbS1Min));
	bool mbS2AddrUOk = SUCCEEDED(dev->GetSamplerState(2, D3DSAMP_ADDRESSU, &mbS2AddrU));
	bool mbS2AddrVOk = SUCCEEDED(dev->GetSamplerState(2, D3DSAMP_ADDRESSV, &mbS2AddrV));
	bool mbS2MagOk = SUCCEEDED(dev->GetSamplerState(2, D3DSAMP_MAGFILTER, &mbS2Mag));
	bool mbS2MinOk = SUCCEEDED(dev->GetSamplerState(2, D3DSAMP_MINFILTER, &mbS2Min));

	// PS c0-c7 snapshot: the blur uploads c0-c5 and previously left them in
	// the shared bank (later same-frame/next-frame passes inherited them).
	float savedPSConsts[4 * 8];
	bool savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 8));

	// Bind front buffer as current frame (s0)
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)pRasterFrontBuffer);

	// Bind velocity buffer on s1 (RG=velocity XY packed to [0,1], B=magnitude).
	// Only when THIS frame's velocity render completed (g_velocityFrameValid):
	// after a pause, a depth-hook bail or on the first frame the texture keeps
	// the last rendered frame, and stale motion vectors whip the blur
	// direction across the screen. Invalid -> bind a 1x1 neutral velocity
	// texture + c4.x=0, so the shader takes the camera-only path (identical to
	// velocityBufferEnable=0) without sampling an unbound/undefined stage.
	// (velocityValid already computed by the sub-pixel bound above; same
	// expression, nothing between the two sites mutates those globals).
	bool velocityValid = mbVelValid;
	IDirect3DTexture9 *mbVelTex = velocityValid ? g_velocityTex : GetNeutralVelocityTex();
	dev->SetTexture(1, mbVelTex);
	dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	dev->SetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_POINT);
	dev->SetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_POINT);

	// Bounded [MBOut] receipt scratch (filled inside the SEH block, logged once
	// after cleanup so it also reports whether the draw completed).
	volatile bool mbDrawOk = false;
	volatile bool depthSuspended = false;
	float mbCamTerm = 0.0f;
	float mbCamRawPx = 0.0f;
	float mbCamPx = 0.0f;
	float mbFbU = 1.0f, mbFbV = 1.0f;
	__try {
		g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
		if(mbDepthTex){
			if(g_ssaoDepthTex){
				DepthHook_Suspend();
				depthSuspended = true;
			}
			dev->SetTexture(2, mbDepthTex);
			dev->SetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(2, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(2, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		}

		// c0: (blurStrength, radialStrength, maxSamples, speedFactor)
		float c0[4] = {
			effectiveStrength,
			cfgRadial,
			8.0f, // maxSamples (matches shader loop unroll)
			cfgSpeedFactor
		};
		RwD3D9SetPixelShaderConstant(0, c0, 1);

		// c1: (screenW, screenH, 1/screenW, 1/screenH)
		float c1[4] = { (float)w, (float)h, 1.0f/max((float)w, 1e-7f), 1.0f/max((float)h, 1e-7f) };
		RwD3D9SetPixelShaderConstant(1, c1, 1);

		// c2: (cameraTerm, fullFrameW, fbScaleU, fbScaleV)
		// cameraTerm = speedRamp x strength knob x camera-aware scale. The
		//   speed ramp is dt-normalised (angular + linear camera velocity),
		//   so the term grows the faster the camera moves and reaches zero on
		//   a static camera. Strength knob normalized so the INI default 0.4
		//   keeps its prior response (0.4 * 2.5 = 1.0). The strength knob is
		//   already speed-ramped above, so the walking deadzone flows into
		//   BOTH the velocity-buffer term (c0.x) and this camera term.
		// fullFrameW = 0 edge-only lens blur .. 1 full frame, consumed by
		//   MotionBlur_Burnout's radial lerp (c5.z edgeGain keeps the radial
		//   profile dominant when it is 1).
		// fbScale = screen/frontBuffer: pRasterFrontBuffer holds the frame 1:1
		//   top-left of a larger (e.g. 2048^2) raster — the quad is screen-space
		//   UV 0..1, so the s0 fetch scales into the content region. s1 (motion)
		//   and s2 (depth) are screen-sized and sample UV 0..1 directly.
		// Unit fix: the shader computes blurAmount as a UV fraction of SCREEN
		// WIDTH (cameraParams.x * c0.w). The old term (cameraMovement *
		// min(1, effectiveStrength*2.5) * aware) was dimensionless and fed
		// straight into that UV slot, so a "tiny" motionBlurStrength=0.007 with
		// motionBlurSpeedFactor=1.902 still requested
		// 0.007*2.5*1.902 = 0.0333 UV = 64 px and pinned the 32 px cap (the
		// strength knob only had any effect below ~0.0035; the 0.4 default was
		// already saturated). Scale the camera term in PIXELS:
		//   rawPx = maxBlurPx * effectiveStrength * cameraMovement *
		//           cameraAwareScale * cfgSpeedFactor
		// and upload camBlurPx/screenW (UV-width fraction), letting the shader's
		// own c0.w (speedFactor) multiply it. The shader converts the sum back
		// to pixels (x screenW), caps it at maxBlurPx (c3.w), early-outs below
		// 0.5 px, normalises the direction in pixel space and applies the pixel
		// length there - so the rendered camera blur is min(rawPx, maxBlurPx) px
		// at full lens/focal/depth weight in EVERY direction and scales linearly
		// with the strength knob from 0.5 px up to the cap across its 0..1 range.
		// (rawPx = 0 when speedFactor is 0 -> shader camera term is 0.)
		// Screen size (c1.xy) is uploaded below and is what the shader uses for
		// the px<->UV conversions; c3.w stays the pixel cap.
		float camTermScale = min(1.0f, max(0.0f, effectiveStrength * 2.5f)); // legacy dimensionless term (receipt only)
		float camBlurPx = kMBMaxBlurPx * max(0.0f, effectiveStrength) * cameraMovement * cameraAwareScale;
		float camTermUV = camBlurPx / max((float)w, 1.0f);
		RwRaster *fbRas = CPostEffects::pRasterFrontBuffer;
		float fbU = fbRas ? (float)w / max((float)fbRas->width, 1.0f) : 1.0f;
		float fbV = fbRas ? (float)h / max((float)fbRas->height, 1.0f) : 1.0f;
		mbCamTerm = cameraMovement * camTermScale * cameraAwareScale;
		mbCamRawPx = camBlurPx * cfgSpeedFactor;
		mbCamPx = min(mbCamRawPx, kMBMaxBlurPx);
		mbFbU = fbU; mbFbV = fbV;
		float c2[4] = { camTermUV, fullFrameW, fbU, fbV };
		RwD3D9SetPixelShaderConstant(2, c2, 1);

		// c3: (near, far, tanFovX, maxBlurPx) — depth-aware blur scaling.
		// near/far mirror DrawNormalBufferToTexture's c0 source; tanFovX mirrors
		// the SMAA temporal c2 FOV source (unused by the blur shader itself).
		// maxBlurPx caps the blur in screen pixels, isotropically (the shader
		// normalises the blur direction in pixel space).
		float mbNear = Scene.camera ? RwCameraGetNearClipPlane(Scene.camera) : 0.1f;
		float mbFar = Scene.camera ? RwCameraGetFarClipPlane(Scene.camera) : 500.0f;
		float mbTanX = Scene.camera ? Scene.camera->viewWindow.x : 0.65f;
		float c3[4] = { mbNear, mbFar, mbTanX, kMBMaxBlurPx }; // maxBlurPx cap (was 64)
		RwD3D9SetPixelShaderConstant(3, c3, 1);

		// c4: (velocityValid, 0, 0, 0) — 1 only when s1 holds this frame's
		// velocity buffer. The shader clamps the per-pixel velocity length to
		// maxBlurPx/screenW (UV-width units; conservative on the vertical axis)
		// and otherwise keeps the legacy camera-only math.
		float c4[4] = { velocityValid ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f };
		RwD3D9SetPixelShaderConstant(4, c4, 1);

		// c5: (focalRadius, focalSoftness, edgeGain, 0) — focal-point mask.
		// focalRadius 0.20 = clear centre 40% box (the car box), softness 0.12
		// fades the blur back in over the next 12% of UV, edgeGain 1 keeps the
		// blur radial at speed (fullFrameW can no longer flatten the edge
		// emphasis). With c5 = (0,0,0,0) the shader reproduces the legacy
		// output exactly: no mask, old lensW.
		static const float kMBFocalRadius = 0.20f;   // half-extent of the clear box
		static const float kMBFocalSoftness = 0.12f; // smooth falloff width
		static const float kMBEdgeGain = 1.0f;       // 1 = always edge-weighted
		float c5[4] = { kMBFocalRadius, kMBFocalSoftness, kMBEdgeGain, 0.0f };
		RwD3D9SetPixelShaderConstant(5, c5, 1);

		// Screen-space white quad UV 0..1 (NOT colorfilterVerts: those are a
		// 2048-space quad whose visible UVs only span ~0.9375 x 0.527, leaving
		// the screen-sized motion/depth fetches covering only the top-left of
		// their buffers and putting the radial/lens centre off-screen — the
		// bottom half of the screen sampled a stretched top-half depth slice).
		// FB content region is remapped in-shader via c2.zw (fbScale).
		SetupFullscreenQuad((float)w, (float)h);

		// Render fullscreen quad with motion blur shader
		// Bump BEFORE the draw: if the draw faults, the pass's end-sync still
		// runs instead of leaving a stale front buffer behind.
		UFB_MarkCameraDirty(); // motion blur renders into the camera raster
		overrideIm2dPixelShader = MotionBlur_Burnout;
		RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
		overrideIm2dPixelShader = nil;
		mbDrawOk = true;

		// Restore depth hook after the pass (mirrors edge pass)
		if(depthSuspended){
			dev->SetTexture(2, NULL); // unbind INTZ before Restore (mirrors DrawHeightFog)
			DepthHook_Restore();
			depthSuspended = false;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault
		mbDrawOk = false;

		if(depthSuspended){
			dev->SetTexture(2, NULL); // same unbind before the bail-out Restore
			DepthHook_Restore(); // keep Suspend/Restore balanced on fault
			depthSuspended = false;
		}
	}
	g_inGuardedIm2DPass = outerGuard;

	// Cleanup texture stages
	dev->SetTexture(1, NULL);
	dev->SetTexture(2, NULL);
	// Replay the exact sampler modes captured before the pass (no POINT/CLAMP
	// leak into later s1/s2 consumers); only slots whose capture succeeded.
	if(mbS1AddrUOk) dev->SetSamplerState(1, D3DSAMP_ADDRESSU, mbS1AddrU);
	if(mbS1AddrVOk) dev->SetSamplerState(1, D3DSAMP_ADDRESSV, mbS1AddrV);
	if(mbS1MagOk) dev->SetSamplerState(1, D3DSAMP_MAGFILTER, mbS1Mag);
	if(mbS1MinOk) dev->SetSamplerState(1, D3DSAMP_MINFILTER, mbS1Min);
	if(mbS2AddrUOk) dev->SetSamplerState(2, D3DSAMP_ADDRESSU, mbS2AddrU);
	if(mbS2AddrVOk) dev->SetSamplerState(2, D3DSAMP_ADDRESSV, mbS2AddrV);
	if(mbS2MagOk) dev->SetSamplerState(2, D3DSAMP_MAGFILTER, mbS2Mag);
	if(mbS2MinOk) dev->SetSamplerState(2, D3DSAMP_MINFILTER, mbS2Min);

	// Replay the pre-pass PS constants through the rw writer (coherent with
	// the raw device after this pass replaced c0-c5).
	if(savedPSConstsValid){
		for(int i = 0; i < 8; i++)
			RwD3D9SetPixelShaderConstant(i, &savedPSConsts[4 * i], 1);
	}

	// Restore render states
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);

	CPostEffects::ImmediateModeRenderStatesReStore();
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom);
		rawGeomSaved = false;
	}

	// Sync front buffer
	UpdateFrontBuffer();

	// Bounded [MBOut] receipt: one line per dbglog_throttle window reporting
	// exactly what the pass sampled/wrote (or that it drew nothing), so a
	// whiteout / smear frame can be attributed to or cleared from MB without
	// guessing. Bounded by the throttle, no readback, no state change.
	if(dbglog_throttle("mb_out"))
		dbglog("[MBOut] drew=1 ok=%d velValid=%d velFrame=%d velTex=%p prevDepth=%d depth=%s s0=%p(%dx%d) w=%d h=%d strength=%.4f camTerm=%.4f fullF=%.2f radial=%.2f speedF=%.2f fb=%.3fx%.3f maxBlurPx=%.0f rawPx=%.2f camPx=%.2f",
			(int)mbDrawOk, (int)velocityValid, (int)g_velocityFrameValid,
			(void*)(velocityValid ? g_velocityTex : mbVelTex),
			(int)g_prevDepthValid, g_ssaoDepthTex ? "intz" : "fallback",
			(void*)CPostEffects::pRasterFrontBuffer,
			CPostEffects::pRasterFrontBuffer ? CPostEffects::pRasterFrontBuffer->width : 0,
			CPostEffects::pRasterFrontBuffer ? CPostEffects::pRasterFrontBuffer->height : 0,
			w, h, effectiveStrength, mbCamTerm, fullFrameW, cfgRadial, cfgSpeedFactor,
			mbFbU, mbFbV, kMBMaxBlurPx, mbCamRawPx, mbCamPx);
}

