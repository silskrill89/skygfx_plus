// =============================================================================
// postfx_depth.cpp - SINGLE OWNER of depth-source state (2026-12-26 dedupe).
//
// Owns: the SSAO depth alias globals (g_ssaoDepthTex/g_ssaoDepthSurf,
// g_ssaoNoiseTex, s_ssaoDepthAliased/s_ssaoDepthGen), the depth-source
// classification (PostFX_SelectDepthSource/PostFX_DepthSource, contract =
// Water_Parallax c8.z: 0 none / 1 intz / 2 prepass), OnIntzRecreated, the
// depth alias publisher SSAO_PublishDepthAlias, g_ssaoOutputRaster + its
// radiosity accessor, GetDepthFallbackTex (s2 far-plane sentinel - NOT a
// depth source), RefreshSSAODepthAlias and PostFX_CopyDepthToTexture.
//
// The only live PRODUCER is depthPrepass.cpp (quarter-res prepass); it
// publishes through SSAO_PublishDepthAlias and owns the surface while
// published. INTZ does not exist while the depth hook is removed
// (depthhook.cpp forwards its DepthHook_* accessors into the state here and
// never returns an INTZ pair). All copy/fallback source selection goes
// through PostFX_SelectDepthSource - no other TU re-derives it.
//
// History: pure code move out of postfx.cpp (see git history for the
// byte-identical step); `static` stripped from g_ssaoDepthSurf,
// g_ssaoNoiseTex, s_ssaoDepthAliased, s_ssaoDepthGen, OnIntzRecreated and
// g_ssaoOutputRaster (declared in postfx_internal.h under this seam);
// s_depthFallbackTex/s_depthFallbackLogged stay file-static (used only by
// GetDepthFallbackTex here).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "depthhook.h"

IDirect3DTexture9 *g_ssaoDepthTex = NULL;
IDirect3DSurface9 *g_ssaoDepthSurf = NULL;
IDirect3DTexture9 *g_ssaoNoiseTex = NULL;
// True while g_ssaoDepthTex/g_ssaoDepthSurf are a BORROWED alias of a producer
// that owns them (depthPrepass.cpp's quarter-res pair today; historically
// depthhook's INTZ pair). We never Release a borrowed alias: the owner clears
// it (SSAO_PublishDepthAlias(NULL,NULL)) before freeing. False when the pair
// is owned here (nothing creates an owned pair today - the historical
// standalone-INTZ fallback is gone with the depth hook).
bool s_ssaoDepthAliased = false;
unsigned s_ssaoDepthGen = 0;

// Registered with depthhook: runs whenever the INTZ pair would be
// released/replaced. NEVER fires while the depth hook is removed (the
// registration at postfx_ssao.cpp:48 is stored nowhere), but kept exported
// for that call site. Contract: clear cached aliases only - never
// Release/deref the borrowed pointers (the producer may already have freed
// the old pair) and never re-enter the depth owner. The next consumer
// re-queries lazily.
void OnIntzRecreated(unsigned){ g_ssaoDepthTex=NULL; g_ssaoDepthSurf=NULL; s_ssaoDepthAliased=false; s_ssaoDepthGen=0; }

// ============================================================
// Depth-source selection - THE one rule (owner). Complete pairs only,
// INTZ first (full-res, full coverage), then the published prepass alias
// (quarter-res, partial coverage), else none. Identical to
// WaterClassifyDepthSrc (waterPipe.cpp) so a "successful" copy is always
// classified by its ACTUAL source. Any consumer that needs to know what
// depth it is sampling (water c8.z, receipts, copy paths) must use this -
// never re-derive from the raw globals.
// ============================================================
int PostFX_SelectDepthSource(IDirect3DTexture9 **outTex, IDirect3DSurface9 **outSurf)
{
	// INTZ pair first: g_intzTex/g_intzSurf are NULL while the depth hook is
	// removed (depthhook.cpp), so this arm is the documented future path only.
	if(g_intzTex && g_intzSurf){
		if(outTex) *outTex = g_intzTex;
		if(outSurf) *outSurf = g_intzSurf;
		return POSTFX_DEPTH_SRC_INTZ;
	}
	if(g_ssaoDepthTex && g_ssaoDepthSurf){
		if(outTex) *outTex = g_ssaoDepthTex;
		if(outSurf) *outSurf = g_ssaoDepthSurf;
		return POSTFX_DEPTH_SRC_PREPASS;
	}
	if(outTex) *outTex = NULL;
	if(outSurf) *outSurf = NULL;
	return POSTFX_DEPTH_SRC_NONE;
}

int PostFX_DepthSource(void)
{
	return PostFX_SelectDepthSource(NULL, NULL);
}

unsigned PostFX_DepthAliasGeneration(void)
{
	return s_ssaoDepthGen;
}

// Bounded [DepthAlias] receipt: one line per alias-state transition
// (source, pointers, ownership, generation, prepass flag). Refresh runs from
// several consumers every frame, so steady state writes nothing; a torn or
// unavailable depth source is reported on the transition instead of on a
// repeating throttle.
static int s_daLastSrc = -1;
static IDirect3DTexture9 *s_daLastTex = NULL;
static IDirect3DSurface9 *s_daLastSurf = NULL;
static int s_daLastPrepass = -1;
static int s_daLastAliased = -1;
static unsigned s_daLastGen = 0;
static void DepthAliasReceipt(const char *reason)
{
	// heightFogEnable also drives the prepass now (fog depth source), so the
	// alias is reported as "prepass" when either key is on.
	int prepass = (config && (config->depthPrepassEnable || config->heightFogEnable)) ? 1 : 0;
	// Source comes from THE one selection rule (c8.z contract: 0 none / 1
	// intz / 2 prepass). This is output-equivalent to the old
	// `!g_ssaoDepthTex ? 0 : (prepass ? 1 : 2)` index in every reachable
	// state (the old "intz" print required a non-INTZ alias with the prepass
	// keys off - an unreachable owned-pair state now that INTZ is gone).
	int src = PostFX_DepthSource();
	int aliased = s_ssaoDepthAliased ? 1 : 0;
	unsigned gen = s_ssaoDepthGen;
	if(s_daLastSrc == src && s_daLastTex == g_ssaoDepthTex
	   && s_daLastSurf == g_ssaoDepthSurf && s_daLastPrepass == prepass
	   && s_daLastAliased == aliased && s_daLastGen == gen)
		return;
	s_daLastSrc = src;
	s_daLastTex = g_ssaoDepthTex;
	s_daLastSurf = g_ssaoDepthSurf;
	s_daLastPrepass = prepass;
	s_daLastAliased = aliased;
	s_daLastGen = gen;
	static const char *const names[3] = { "none", "intz", "prepass" };
	dbglog("[DepthAlias] src=%s prepass=%d tex=%p surf=%p aliased=%d gen=%u reason=%s",
	       names[src], prepass, g_ssaoDepthTex, g_ssaoDepthSurf, aliased, gen, reason);
}

// Quarter-res depth prepass feed (depthPrepass.cpp owns the surface). Same
// borrowed-alias contract as the INTZ path: this function never Releases the
// published pointers - s_ssaoDepthAliased marks them borrowed, and the owner
// clears the alias before it frees them. Passing NULL clears the alias.
void SSAO_PublishDepthAlias(IDirect3DTexture9 *tex, IDirect3DSurface9 *surf)
{
	if(g_ssaoDepthTex == tex && g_ssaoDepthSurf == surf)
		return;
	// Only release what we own (a standalone fallback pair, never the
	// depthhook/prepass borrow).
	if(g_ssaoDepthTex && !s_ssaoDepthAliased) g_ssaoDepthTex->Release();
	if(g_ssaoDepthSurf && !s_ssaoDepthAliased) g_ssaoDepthSurf->Release();
	g_ssaoDepthTex = tex;
	g_ssaoDepthSurf = surf;
	s_ssaoDepthAliased = (tex != NULL);
	s_ssaoDepthGen = 0;
	DepthAliasReceipt(tex ? "publish" : "clear");
}

RwRaster *g_ssaoOutputRaster = NULL;

// Read-only accessor for the radiosity AO gate (forward-declared in the
// radiosity region): the radiosity dispatch precedes this definition, and a
// second namespace-scope `static RwRaster *` declaration would be a
// redefinition.
RwRaster *RadiositySSAOOutputRaster(void) { return g_ssaoOutputRaster; }

// Far-plane fallback for passes whose pixel shader samples s2 depth
// UNCONDITIONALLY (SMAA edge, motion blur). With the depth hook removed
// there is no INTZ and g_ssaoDepthTex is NULL whenever the prepass is
// off/unavailable; sampling an
// unbound stage is undefined in SM3.0 (driver-dependent garbage -> random
// blur/edge weights). A 1x1 value-1.0 texture makes the depth term a no-op:
// both shaders reconstruct linear depth and saturate the weight to 1.
// NOT a depth source: this sentinel is never selected by
// PostFX_SelectDepthSource and never published as the alias.
static IDirect3DTexture9 *s_depthFallbackTex = NULL;
static IDirect3DDevice9 *s_depthFallbackDev = NULL;
static bool s_depthFallbackLogged = false;
IDirect3DTexture9* GetDepthFallbackTex(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return NULL;
	// Device re-creation: a MANAGED texture from the previous device is not
	// usable on the new one. Release it and re-arm the receipts for the new
	// device (a Reset on the same device keeps the texture).
	if(s_depthFallbackTex && s_depthFallbackDev != dev){
		s_depthFallbackTex->Release();
		s_depthFallbackTex = NULL;
		s_depthFallbackDev = NULL;
		s_depthFallbackLogged = false;
	}
	if(!s_depthFallbackTex){
		if(FAILED(dev->CreateTexture(1, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_depthFallbackTex, NULL))){
			s_depthFallbackTex = NULL;
			if(!s_depthFallbackLogged){
				s_depthFallbackLogged = true;
				dbglog("[PostFX] depth fallback texture creation FAILED - s2 left unbound");
			}
			return NULL;
		}
		s_depthFallbackDev = dev;
		D3DLOCKED_RECT lr;
		if(SUCCEEDED(s_depthFallbackTex->LockRect(0, &lr, NULL, 0))){
			*(DWORD*)lr.pBits = 0xFFFFFFFF; // z = 1.0 (far plane)
			s_depthFallbackTex->UnlockRect(0);
		}
	}
	if(!s_depthFallbackLogged){
		s_depthFallbackLogged = true;
		dbglog("[PostFX] INTZ depth unavailable (depth hook removed) - depth-sampling passes use far-plane fallback");
	}
	return s_depthFallbackTex;
}

// Validate/refresh the depth alias. Cheap when unchanged (config check).
// Called by every depth consumer before binding g_ssaoDepthTex.
void RefreshSSAODepthAlias(void)
{
	// Quarter-res depth prepass is the only live depth source (depth hook
	// removed): depthPrepass.cpp publishes it through SSAO_PublishDepthAlias
	// and owns its lifetime. While either prepass key is on, the alias is the
	// producer's to manage - nothing to validate here.
	if(config && (config->depthPrepassEnable || config->heightFogEnable)){
		DepthAliasReceipt(g_ssaoDepthTex ? "prepass" : "prepass-pending");
		return;
	}
	// Prepass keys off. The DepthHook accessors are inert (always NULL/0 -
	// depthhook.cpp forwards into the owner state here), so the historical
	// generation-checked INTZ re-alias dance is gone: there is nothing to
	// re-alias TO, and the "upgrade to INTZ" arm was provably dead
	// (DepthHook_GetDepthTexture never returns non-NULL). The only live role
	// of this path is dropping a STALE borrowed alias left behind by a
	// runtime key on->off toggle (the prepass itself clears on release).
	// Exact reduction of the old guard with intzTex==NULL && intzGen==0:
	// s_ssaoDepthAliased && (g_ssaoDepthTex != intzTex || s_ssaoDepthGen != gen)
	if(s_ssaoDepthAliased && (g_ssaoDepthTex || s_ssaoDepthGen != 0)){
		// Clear the borrowed flag too: a stale s_ssaoDepthAliased=true with a
		// NULL pointer made the next refresh/ownership checks read a stale
		// ownership state. Never Release/deref - the producer owns the pair.
		g_ssaoDepthTex = NULL;
		g_ssaoDepthSurf = NULL;
		s_ssaoDepthGen = 0;
		s_ssaoDepthAliased = false;
	}

	// Bounded receipt (one line per alias transition): reports which
	// prerequisite is missing instead of repeating on a throttle. ("intz-aliased"
	// remains for the historical owned-pair state; "alias-not-bound" was only
	// reachable when an INTZ pair existed and is gone with it.)
	DepthAliasReceipt(!g_ssaoDepthTex ? "unavailable-no-intz" : "intz-aliased");
}

// ============================================================
// PostFX_CopyDepthToTexture — copy the live scene depth into dstTex (an R32F
// render target) as raw window-space z. Used by the water pipe at water-draw
// time for depth-based shore blending / translucency / shallow->deep colour.
//
// Source is picked by THE one rule (PostFX_SelectDepthSource): a complete INTZ
// pair first (never while the depth hook is removed), else the quarter-res
// prepass alias published by depthPrepass.cpp - this is the copy fallback the
// water classifier (WaterClassifyDepthSrc) mirrors, so a "successful" copy is
// always classifiable as full (intz) or partial (prepass) coverage.
//
// Unlike CopyDepthToPrev (postfx tail, Z irrelevant) this runs MID-SCENE,
// so the exact incoming depth-stencil surface is re-bound at the end instead
// of a cached game DS — the water draw that follows must keep Z-testing
// against the live depth contents.
//
// Returns false (and touches nothing) when the copy cannot run: no source,
// INTZ not the active DS (its contents would be stale), or a draw fault —
// callers fall back to depth-less shading.
// ============================================================
bool PostFX_CopyDepthToTexture(IDirect3DTexture9 *dstTex, int dstW, int dstH)
{
	if(!dstTex || dstW < 1 || dstH < 1) return false;
	if(!ClampShader) return false;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return false;

	// THE one selection rule: INTZ pair or prepass alias (see above). The
	// prepass RT stores raw window z (A + B/d, saturate, far = 1) - the SAME
	// [0,1] D3D projection depth convention INTZ carries - so copying .r into
	// the caller's R32F dst keeps LinearizeDepth (projInfo.z/(d-projInfo.w))
	// in the water shader correct. Only the INTZ path requires the source to
	// be the bound DS (it is the depth-stencil being read); the prepass RT is
	// an ordinary colour texture and is never the DS, so no DS comparison.
	IDirect3DTexture9 *srcTex = NULL;
	IDirect3DSurface9 *srcSurf = NULL;
	int srcKind = PostFX_SelectDepthSource(&srcTex, &srcSurf);
	if(srcKind == POSTFX_DEPTH_SRC_NONE) return false;
	if(dstTex == srcTex) return false;	// feedback guard

	IDirect3DSurface9 *oldRT = NULL;
	IDirect3DSurface9 *oldDS = NULL;
	D3DVIEWPORT9 oldVP;
	// Checked capture: a failed GetRenderTarget leaves oldRT NULL and a
	// SetRenderTarget(0, NULL) restore is invalid in D3D9 - without a valid
	// incoming target the copy is skipped (nothing is bound/changed).
	HRESULT hrGetRT = dev->GetRenderTarget(0, &oldRT);
	if(FAILED(hrGetRT) || !oldRT){
		if(oldRT) oldRT->Release();
		if(dbglog_throttle("cdtt_rt_get_fail"))
			dbglog("[PostFX] CopyDepthToTexture: GetRenderTarget failed hr=0x%08X - copy skipped", (unsigned)hrGetRT);
		return false;
	}
	dev->GetDepthStencilSurface(&oldDS);
	bool haveVP = SUCCEEDED(dev->GetViewport(&oldVP));

	// Only trust INTZ contents when INTZ is the surface receiving depth writes;
	// the prepass depth RT is sampled directly (not the game DS).
	if(srcKind == POSTFX_DEPTH_SRC_INTZ && oldDS != srcSurf){
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return false;
	}

	IDirect3DSurface9 *dstSurf = NULL;
	if(FAILED(dstTex->GetSurfaceLevel(0, &dstSurf)) || !dstSurf){
		if(oldRT) oldRT->Release();
		if(oldDS) oldDS->Release();
		return false;
	}

	// Scissor snapshot (not part of rawGeom): a live scissor rect would clip
	// the fullscreen depth-copy quad and leave part of dstTex undefined.
	DWORD savedScissor = FALSE;
	bool scissorSaved = false;
	if(SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &savedScissor)))
		scissorSaved = true;

	bool ok = false;

	// Raw stage-0 sampler capture: the depth copy forces CLAMP/POINT straight
	// on the device (bypassing the rw cache) and the exit path used to restore
	// a hardcoded LINEAR, silently flipping a POINT consumer upstream, and
	// never undid CLAMP. Save the incoming values (pre-seeded, so a failed Get
	// keeps the old sane fallback) and replay them exactly.
	DWORD sAddrU = D3DTADDRESS_CLAMP, sAddrV = D3DTADDRESS_CLAMP;
	DWORD sMagF = D3DTEXF_LINEAR, sMinF = D3DTEXF_LINEAR;
	dev->GetSamplerState(0, D3DSAMP_ADDRESSU, &sAddrU);
	dev->GetSamplerState(0, D3DSAMP_ADDRESSV, &sAddrV);
	dev->GetSamplerState(0, D3DSAMP_MAGFILTER, &sMagF);
	dev->GetSamplerState(0, D3DSAMP_MINFILTER, &sMinF);
	// PS c0 (ClampShader clamp params) overwritten below: restore on both paths.
	float savedC0[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
	bool psConstSaved = SUCCEEDED(dev->GetPixelShaderConstantF(0, savedC0, 1));

	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom); // before Store (raw Set below)
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLNONE);

	LONG outerGuard = g_inGuardedIm2DPass; // for the raw Im2D dispatch below
	__try {
		g_inGuardedIm2DPass = 1; // VEH pass-through: fault belongs to the __except below
		// Checked bind before any state change: on failure the old target
		// stays bound and the copy is skipped (restore below is a no-op).
		HRESULT hrRT = dev->SetRenderTarget(0, dstSurf);
		if(FAILED(hrRT)){
			if(dbglog_throttle("cdtt_rt_bind_fail"))
				dbglog("[PostFX] CopyDepthToTexture: SetRenderTarget failed hr=0x%08X - copy skipped", (unsigned)hrRT);
		}else{
			// Unbind the DS so an INTZ source can be sampled (a NULL Set is a plain
			// unbind - no substitution exists while the depth hook is removed).
			dev->SetDepthStencilSurface(NULL);
			D3DVIEWPORT9 vp = { 0, 0, (DWORD)dstW, (DWORD)dstH, 0.0f, 1.0f };
			dev->SetViewport(&vp);
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
			dev->SetTexture(0, srcTex);
			dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);

			// Fullscreen quad in the dst RT's own pixel grid (colourfilterVerts
			// would only be valid once the colourfilter has run this frame).
			RwIm2DVertex quad[4];
			for(int i = 0; i < 4; i++){
				quad[i].z = 0.0f;
				quad[i].rhw = 1.0f;
				quad[i].emissiveColor = 0xFFFFFFFF;
			}
			quad[0].x = 0.0f;         quad[0].y = 0.0f;         quad[0].u = 0.0f; quad[0].v = 0.0f;
			quad[1].x = (float)dstW;  quad[1].y = 0.0f;         quad[1].u = 1.0f; quad[1].v = 0.0f;
			quad[2].x = 0.0f;         quad[2].y = (float)dstH;  quad[2].u = 0.0f; quad[2].v = 1.0f;
			quad[3].x = (float)dstW;  quad[3].y = (float)dstH;  quad[3].u = 1.0f; quad[3].v = 1.0f;
			RwImVertexIndex quadIdx[6] = { 0, 1, 2, 2, 1, 3 };

			// ClampShader is the generic s0→RT copy shader; c0={min,max,tonemap,0}
			// with a [0,1] clamp is a no-op for raw depth (already in [0,1]).
			float c0[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
			RwD3D9SetPixelShaderConstant(0, c0, 1);

			overrideIm2dPixelShader = ClampShader;
			RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, quad, 4, quadIdx, 6);
			overrideIm2dPixelShader = nil;

			ok = true;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		overrideIm2dPixelShader = nil;	// SEH: the `= nil` reset in the __try above is skipped on fault

		dbglog("[PostFX] CopyDepthToTexture fault code=0x%08X", GetExceptionCode());
		ok = false;
	}
	g_inGuardedIm2DPass = outerGuard;

	dev->SetTexture(0, NULL);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	dev->SetSamplerState(0, D3DSAMP_ADDRESSU, sAddrU);
	dev->SetSamplerState(0, D3DSAMP_ADDRESSV, sAddrV);
	dev->SetSamplerState(0, D3DSAMP_MAGFILTER, sMagF);
	dev->SetSamplerState(0, D3DSAMP_MINFILTER, sMinF);
	if(psConstSaved)
		dev->SetPixelShaderConstantF(0, savedC0, 1);

	CPostEffects::ImmediateModeRenderStatesReStore();
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom);
		rawGeomSaved = false;
	}

	if(haveVP)
		dev->SetViewport(&oldVP);
	dev->SetRenderTarget(0, oldRT);
	// Re-bind the EXACT incoming DS so the following water draw Z-tests
	// against live scene depth (NULL incoming restores NULL).
	dev->SetDepthStencilSurface(oldDS);
	if(scissorSaved)
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, savedScissor);
	dstSurf->Release();
	if(oldRT) oldRT->Release();
	if(oldDS) oldDS->Release();
	return ok;
}

