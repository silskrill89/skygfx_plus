// =============================================================================
// postfx_normal.cpp - normal buffer (half-res stereo-derived normals), split
// out of postfx.cpp: the normal-buffer globals, GetNormalBufferTexture,
// NormalBufferHasConsumer and DrawNormalBufferToTexture.
//
// Pure code move out of postfx.cpp - no behaviour change: every definition is
// byte-identical to the original. Linkage edits in this step: `static` stripped
// from g_normalBufferSurf, s_normalBufW/s_normalBufH (released by
// ReleaseDefaultPoolResources in postfx.cpp), GetNormalBufferTexture and
// NormalBufferHasConsumer (declared in postfx_internal.h); g_normalBufferTex
// and g_normalBufferHasContent were already external.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_receipts.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "depthhook.h"

// Normal buffer (half-res stereo-derived normals)
IDirect3DTexture9 *g_normalBufferTex = NULL;
IDirect3DSurface9 *g_normalBufferSurf = NULL;
int s_normalBufW = 0, s_normalBufH = 0;  // cached dims for res-aware recreate
// True only after DrawNormalBufferToTexture completed at least one full write.
// A freshly created D3DPOOL_DEFAULT RT is driver garbage (cleared to the
// invalid-normal marker in GetNormalBufferTexture, but the marker must also
// never be blended into geometry normals), so consumers gate binding on this
// flag — see the s4 bind gate in buildingPipe.cpp PBR callback.
bool g_normalBufferHasContent = false;

extern void *NormalBufferShader;

IDirect3DTexture9* GetNormalBufferTexture(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return NULL;
	if(!Scene.camera) return NULL;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas) return NULL;
	int w = camRas->width / 2;
	int h = camRas->height / 2;
	if(w < 1 || h < 1) return NULL;

	// Res-aware: recreate if the camera resolution changed since creation
	if(g_normalBufferTex && (w != s_normalBufW || h != s_normalBufH)){
		if(g_normalBufferSurf){ g_normalBufferSurf->Release(); g_normalBufferSurf = NULL; }
		g_normalBufferTex->Release();
		g_normalBufferTex = NULL;
	}
	// Wave-2: prev-normal history shares the main dims — recreate + invalidate on change
	if(g_prevNormalTex && (w != s_normalBufW || h != s_normalBufH)){
		if(g_prevNormalSurf){ g_prevNormalSurf->Release(); g_prevNormalSurf = NULL; }
		g_prevNormalTex->Release();
		g_prevNormalTex = NULL;
		g_normalHistoryValid = false;
	}

	if(g_normalBufferTex) return g_normalBufferTex;
	g_normalBufferTex = guardedCreateRTTexture(dev, w, h, D3DFMT_A8R8G8B8, "normal_buffer");
	if(!g_normalBufferTex)
		return NULL;
	if(FAILED(g_normalBufferTex->GetSurfaceLevel(0, &g_normalBufferSurf)) || !g_normalBufferSurf){
		if(g_normalBufferSurf){ g_normalBufferSurf->Release(); g_normalBufferSurf = NULL; }
		g_normalBufferTex->Release();
		g_normalBufferTex = NULL;
		return NULL;
	}
	s_normalBufW = w;
	s_normalBufH = h;

	// A D3DPOOL_DEFAULT render target starts as driver garbage: sampling it
	// feeds random normals into main_building's screen-normal blend -> GGX
	// blowout ("white ground patches", see the s4 gate note in
	// buildingPipe.cpp). Clear to the invalid-normal marker: RGB 0x808080
	// decodes to (0,0,0) which fails every normal-length validity gate
	// (main_building lerp-out, SSAO's unit-length window -> depth-derivative
	// fallback), alpha 0 = "no depth" (NormalBuffer.hlsl writes depth/far).
	// ColorFill targets THIS surface directly — dev->Clear would hit whatever
	// RT happens to be bound.
	if(g_normalBufferSurf)
		dev->ColorFill(g_normalBufferSurf, NULL, D3DCOLOR_ARGB(0, 0x80, 0x80, 0x80));
	g_normalBufferHasContent = false;

	// Wave-2: lazy-create prev-normal history texture (half-res, same dims/format as main)
	if(!g_prevNormalTex){
		g_prevNormalTex = guardedCreateRTTexture(dev, w, h, D3DFMT_A8R8G8B8, "prev_normal");
		if(!g_prevNormalTex){
			dbglog("[PostFX] GetNormalBufferTexture: CreateTexture prevNormal failed");
			g_normalHistoryValid = false;
		}else if(FAILED(g_prevNormalTex->GetSurfaceLevel(0, &g_prevNormalSurf))){
			g_prevNormalTex->Release();
			g_prevNormalTex = NULL;
			g_normalHistoryValid = false;
		}
	}
	return g_normalBufferTex;
}

// True when something actually reads g_normalBufferTex this frame: both SSAO
// paths bind it on s2, the 4-pipe chain samples it on s1 and the PBR geometry
// pipes blend it on s4 (they additionally gate on g_normalBufferHasContent, so
// only a completed write counts). Without a consumer the half-res depth
// reconstruction is pure waste. Same producer/consumer doctrine as
// PipeChain_ConsumerReady.
bool NormalBufferHasConsumer(void)
{
	if(!config)
		return false;
	if(config->ssaoEnable)                 // DrawSSAO / DrawSSAO_Overhaul
		return true;
	if(config->pipeChainEnable && config->pipeChainReflEnable &&
	   (PipeChainShader || PipeChain_OutputShader) && g_ssaoDepthTex)  // DrawPipeChain pass 3
		return true;
	if(config->pipeline == PIPELINE_PBR)    // building/vehicle PBR shaders
		return true;
	return false;
}

void DrawNormalBufferToTexture(void)
{
	RefreshSSAODepthAlias(); // depthhook may have recreated INTZ mid-frame
	// Invalidate first: any early-out below means this frame did NOT refresh
	// the buffer, so consumers must stop binding it (stale/garbage normals ->
	// GGX blowout). Re-set to true only after a completed write.
	g_normalBufferHasContent = false;
	if(postfx_lf() || !config->normalBufferEnable || !NormalBufferShader)
		return;

	// Consumer gate BEFORE any texture/RT work: no SSAO, no pipe chain and not
	// the PBR pipeline means nobody samples the buffer this frame.
	if(!NormalBufferHasConsumer())
		return;

	// Ensure SSAO depth texture exists (needed for depth reconstruction)
	if(!g_ssaoDepthTex){
		InitSSAOResources();
		if(!g_ssaoDepthTex) return;
	}

	IDirect3DTexture9 *tex = GetNormalBufferTexture();
	if(!tex || !g_normalBufferSurf) return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;

	// Get camera raster for normal buffer dimensions (half-res) BEFORE any
	// AddRef'd device state is captured: the old order saved oldRT/oldDS
	// first and returned here on a NULL camera raster, leaking both refs.
	// Read BEFORE the RT switch so the bind below is never taken when the
	// draw cannot run.
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas) return;
	int nbW = camRas->width / 2, nbH = camRas->height / 2;
	if(nbW < 1) nbW = 1;
	if(nbH < 1) nbH = 1;

	// Save current RT/DS/viewport. The RT save is checked (same doctrine as
	// RenderLumaPass/RenderIBLBuffer): SetRenderTarget(0, NULL) is invalid,
	// so a failed save skips the pass instead of stranding the normal target
	// (or leaking the oldDS ref) on the failure path.
	IDirect3DSurface9 *oldRT = NULL;
	IDirect3DSurface9 *oldDS = NULL;
	D3DVIEWPORT9 oldVP;
	bool haveVP = false;
	HRESULT hrGetRT = dev->GetRenderTarget(0, &oldRT);
	dev->GetDepthStencilSurface(&oldDS);
	if(SUCCEEDED(dev->GetViewport(&oldVP)))
		haveVP = true;
	if(FAILED(hrGetRT) || !oldRT){
		if(dbglog_throttle("nb_rt_get_fail"))
			dbglog("[PostFX] DrawNormalBufferToTexture: GetRenderTarget failed hr=0x%08X - pass skipped", (unsigned)hrGetRT);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return;
	}

	// PS constant bank c0-c2 (depth, screen/texel, projection) is overwritten
	// below; snapshot and replay through the rw writer after the draw so the
	// following passes do not inherit the normal-buffer block.
	float savedPSConsts[12];
	bool savedPSConstsValid = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedPSConsts, 3));

	// Set normal buffer as render target.
	// Checked bind: the full-screen normal-map quad must never land on the
	// still-bound scene RT - it would paint reconstructed normals (a
	// blue-lavender wash) over the frame. On failure skip the pass; the
	// content flag stays false so every consumer keeps its bind gate closed.
	HRESULT hrRT = dev->SetRenderTarget(0, g_normalBufferSurf);
	if(FAILED(hrRT)){
		if(dbglog_throttle("nb_rt_fail"))
			dbglog("[PostFX] DrawNormalBufferToTexture: SetRenderTarget(normal) failed hr=0x%08X - pass skipped", (unsigned)hrRT);
		if(haveVP) dev->SetViewport(&oldVP);
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return;
	}
	dev->SetDepthStencilSurface(NULL);
	D3DVIEWPORT9 nbVP = { 0, 0, (DWORD)nbW, (DWORD)nbH, 0.0f, 1.0f };
	dev->SetViewport(&nbVP);

	// Scissor is NOT part of SaveRawGeomStates: a stale enabled rect clips
	// the fullscreen normal quad, leaving part of the target with stale
	// normals. Capture + disable before the draw; restore rect then enable
	// AFTER the RT restore (SetRenderTarget resets the scissor rect).
	DWORD oldScissorEnable = FALSE;
	bool haveScissorEnable = false;
	RECT oldScissorRect;
	bool haveScissorRect = false;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &oldScissorEnable)))
		haveScissorEnable = true;
	if(SUCCEEDED(dev->GetScissorRect(&oldScissorRect)))
		haveScissorRect = true;
	dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);

	// Raw sampler-state save for stage 0 (no rw twin): the pass raw-writes
	// the s0 tuple below; restore the entry values after the draw.
	DWORD nbS0AddrU = 0, nbS0AddrV = 0, nbS0Min = 0, nbS0Mag = 0;
	bool nbS0Saved =
		SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_ADDRESSU, &nbS0AddrU)) &&
		SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_ADDRESSV, &nbS0AddrV)) &&
		SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &nbS0Mag)) &&
		SUCCEEDED(dev->GetSamplerState(0, D3DSAMP_MINFILTER, &nbS0Min));

	// Get screen size
	float screenW = (float)camRas->width;
	float screenH = (float)camRas->height;

	// c0 = (nearClip, farClip, 0, 0)
	float nearClip = RwCameraGetNearClipPlane(Scene.camera);
	float farClip = RwCameraGetFarClipPlane(Scene.camera);
	float depthP[4] = { nearClip, farClip, 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(0, depthP, 1);

	// c1 = (screenW, screenH, depthTexelX, depthTexelY)
	// NormalBuffer.hlsl uses ONLY ScreenParams.zw, as the 5-tap depth step.
	// The depth source is not always the full-res camera: with the quarter-res
	// depth prepass (depthPrepass.cpp) s0 is (W+3)/4 x (H+3)/4, and a 1/fullW
	// step made all four neighbour taps land in the SAME depth texel - the
	// cross product degenerates to the flat fallback normal everywhere. Step
	// by the actual depth texture's texel size (full-res INTZ keeps 1/W,1/H).
	int depthW = (int)screenW, depthH = (int)screenH;
	D3DSURFACE_DESC depthDesc;
	if(g_ssaoDepthTex && SUCCEEDED(g_ssaoDepthTex->GetLevelDesc(0, &depthDesc))){
		depthW = (int)depthDesc.Width;
		depthH = (int)depthDesc.Height;
	}
	float screenP[4] = { screenW, screenH, 1.0f/max((float)depthW, 1.0f), 1.0f/max((float)depthH, 1.0f) };
	RwD3D9SetPixelShaderConstant(1, screenP, 1);

	// c2 = projection matrix diagonal for view-space reconstruction
	// RwD3D9GetTransform wraps D3D9 GetTransform, output is D3DMATRIX (4x4 float, row-major)
	static float projMat[16];
	RwD3D9GetTransform(D3DTS_PROJECTION, projMat);
	float projP[4] = { projMat[0], projMat[5], 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(2, projP, 1);

	// Set depth texture on stage 0 only (single-pass depth reconstruction)
	// Suspend depth hook so the INTZ depth can be sampled while not bound as DS
	// (mirrors DrawSSAO) — otherwise the depth texture is feedback-locked.
	// Save raw geom states BEFORE Suspend (it raw-writes ZENABLE).
	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom); // before Suspend + Store below
	// Balance flags for the fault path (mirrors DrawSSAO_Overhaul): the
	// __except must only undo what the __try actually did. A fault before
	// Suspend/Store followed by an unconditional Restore/ReStore would close an
	// outer pass's depth-hook window and pop a state block that was never
	// pushed. depthSuspended is volatile: read in the handler after a fault
	// (MSVC SEH register-caching rule).
	volatile bool depthSuspended = false;
	bool imStored = false; // set after ImmediateModeRenderStatesStore
	bool nbDrawDispatched = false; // set only after the normal-map quad actually dispatched
	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatch below
	__try {
		g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
		DepthHook_Suspend();
		depthSuspended = true;
		dev->SetTexture(0, g_ssaoDepthTex);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);

		// Render fullscreen quad with normal buffer shader
		CPostEffects::ImmediateModeRenderStatesStore();
		imStored = true;
		CPostEffects::ImmediateModeRenderStatesSet();
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

		// RT-sized white quad with UV 0..1 — NOT colorfilterVerts. The game's
		// quad is a hardcoded 2048x2048 (positions 0..2048, UV 0..1); this
		// pass rasterizes into the HALF-RES viewport (w/2 x h/2 = 960x540),
		// which clips it at pixel 960x540 -> the shader only ever saw depth
		// UVs 0..0.469 x 0..0.264. The whole normal buffer therefore held the
		// screen's top-left ~47%x26% region and every consumer reading it at
		// full-screen UV (SSAO's hemisphere orientation, PipeChain edge
		// detection, the pipes' s4 normal blend) got normals from the wrong
		// place — garbled AO that read as "inverted" (dark open areas, bright
		// edges). UV is resolution-independent, so a quad spanning the RT with
		// UV 0..1 maps depth 1:1 onto the half-res buffer.
		SetupFullscreenQuad((float)nbW, (float)nbH);
		overrideIm2dPixelShader = NormalBufferShader;
		RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
		overrideIm2dPixelShader = nil;
		nbDrawDispatched = true; // the only point after which the buffer holds a write

		// Unbind INTZ from s0 BEFORE the hook re-binds it as DS (feedback-lock
		// guard, mirrors DrawSSAO/DrawHeightFog); the cleanup below stays as-is.
		dev->SetTexture(0, NULL);
		// Restore depth hook (re-binds INTZ as DS, re-enables Z)
		DepthHook_Restore();
		depthSuspended = false;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault

		dev->SetTexture(0, NULL); // same unbind before the bail-out Restore
		if(depthSuspended)
			DepthHook_Restore(); // only if the Suspend window was opened (keep it balanced)
		depthSuspended = false;
		if(imStored)
			CPostEffects::ImmediateModeRenderStatesReStore();
		imStored = false;
	}
	g_inGuardedIm2DPass = outerGuard;

	if(imStored){
		CPostEffects::ImmediateModeRenderStatesReStore();
		imStored = false;
	}
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom);
		rawGeomSaved = false;
	}

	// Cleanup
	dev->SetTexture(0, NULL);

	// Restore target FIRST (SetRenderTarget resets viewport and scissor rect
	// for the new target), then DS, scissor rect/enable, viewport. The old
	// order restored the viewport before the RT switch, so the viewport was
	// reset to full size by SetRenderTarget and the saved value was lost.
	// Restore is checked: a silent failure leaves the normal target bound.
	HRESULT hrRestore = dev->SetRenderTarget(0, oldRT);
	if(FAILED(hrRestore) && dbglog_throttle("nb_restore_fail"))
		dbglog("[PostFX] DrawNormalBufferToTexture: restore SetRenderTarget failed hr=0x%08X", (unsigned)hrRestore);
	dev->SetDepthStencilSurface(oldDS);
	if(haveScissorRect)
		dev->SetScissorRect(&oldScissorRect);
	if(haveScissorEnable)
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, oldScissorEnable);
	if(haveVP)
		dev->SetViewport(&oldVP);
	if(oldRT) oldRT->Release();
	if(oldDS) oldDS->Release();

	// Replay the saved PS constant bank through the rw writer so cached
	// copies stay in sync with the device.
	if(savedPSConstsValid){
		for(int i = 0; i < 3; i++)
			RwD3D9SetPixelShaderConstant(i, &savedPSConsts[4 * i], 1);
	}
	if(nbS0Saved){
		dev->SetSamplerState(0, D3DSAMP_ADDRESSU, nbS0AddrU);
		dev->SetSamplerState(0, D3DSAMP_ADDRESSV, nbS0AddrV);
		dev->SetSamplerState(0, D3DSAMP_MAGFILTER, nbS0Mag);
		dev->SetSamplerState(0, D3DSAMP_MINFILTER, nbS0Min);
	}

	// Full write completed? Only when the quad actually dispatched: an SEH
	// fault above (partial write mixed with the invalid-normal marker) must
	// NOT flip the flag true - its documented contract is "true only after a
	// completed write", and every consumer's s4 bind gate trusts it.
	g_normalBufferHasContent = nbDrawDispatched;
	if(!nbDrawDispatched && dbglog_throttle("nb_incomplete"))
		dbglog("[PostFX] DrawNormalBufferToTexture: draw did not complete - normal buffer stays gated off");
	// NOTE: the prev-normal history copy (Wave-2) now runs in
	// ColourFilter_switch AFTER the SSAO dispatch (CopyNormalToPrev) so that
	// s6 holds the PREVIOUS frame's normals during SSAO.
}
