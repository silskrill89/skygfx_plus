#include "skygfx.h"
#include "chars.h"
#include "../render/depthhook.h"
#include "../render/zstate.h"	// single owner of ZENABLE/ZFUNC/ZWRITEENABLE writes
#include <math.h>
#include "diagnostics.h"
#include "chars_shared.h"
#include "chars_contract.h"
#include "chars_texture.h"

extern RxPipeline *&skinPipe;

// ============================================================
// SSS blur post-process
// ============================================================
extern IDirect3DTexture9 *g_ssaoDepthTex;
extern void *overrideIm2dPixelShader;
extern RwIm2DVertex *colorfilterVerts;
extern RwImVertexIndex *colorfilterIndices;
// Trusted screen-size cache — defined in postfx.cpp, captured at the on-screen
// postfx entry (ColourFilter_switch -> CaptureScreenSize). A live
// RwCameraGetRaster read can observe a transient/swapped raster (the env-map
// reflection pass briefly swaps Scene.camera onto the reflection targets) and
// mis-size the SSS helper rasters; this cache is the same source the rest of
// the postfx chain sizes from. NOTE: postfx.cpp currently declares this
// `static`; it must be exported (remove `static`, add the declaration to
// postfx.h) for this call to link.
bool GetScreenSize(int *w, int *h);


// Frame-scoped state shared with the ped span (chars_renderPedAtomic):
//  - s_pedDrewThisFrame: set through chars_PedMarkDrew by the ped span AND by
//    main.cpp's myDefaultCallback ped branch (it can re-own 0x7491C0 between
//    frames, e.g. device reset / pipeline re-init, and then it is the ped's
//    only draw path), consumed (and cleared) by chars_drawSSSBlur, which runs
//    once per frame at the end of the postfx chain. No ped-pipe atomic drawn
//    -> the SSS kernel (masked to character depth pixels) can contribute
//    nothing -> skip both full-screen passes.
//  - s_frameAmb*: the timecycle ambient + AmbObj max used by the ped span,
//    plus the CTimeCycle::m_CurrentColours signature it was derived from.
//    CColourSet has no generation counter, so the signature is the
//    generation proxy: when any input field changes the cache is stale even
//    if chars_drawSSSBlur never ran (SSS off, postfx pass bailed, cutscene,
//    menu pause). chars_drawSSSBlur still invalidates at the frame boundary.
static bool s_pedDrewThisFrame = false;

// Shared owner of the flag above. Every ped draw path marks it exactly when a
// ped-pipe atomic is actually drawn; the single consume-and-clear stays in
// chars_drawSSSBlur. Keeping one setter means the flag's ownership does not
// depend on which of the two 0x7491C0 owners (this span or main.cpp's
// myDefaultCallback) is live in a given frame.
void chars_PedMarkDrew(void)
{
	s_pedDrewThisFrame = true;
}
// Defined with the ped contract below; used at the frame boundary in
// chars_drawSSSBlur (defensive close) and on shutdown.
void chars_pedSpanClose(void);
// Ambient-pin claim release-all (defined with the pin block below); the
// frame boundary and shutdown must not leave a claim (or a deferred one)
// holding D3DRS_AMBIENT at the pinned value.
void chars_pedDrawAmbReleaseAll(void);

// ============================================================
// SEH-guarded CAMERATEXTURE helpers (0x7F9ECB class: RW 3.6's D3D9
// driver faults creating/binding render-target textures mid-frame).
// POD-only bodies (C2712-safe) so the caller, which holds C++ locals,
// never needs a __try itself. On fault: log + report failure; the
// caller skips the pass and the camera stays on a valid raster.
// g_inGuardedIm2DPass marks the region for the VEH (logs GUARD-FAULT
// and passes control to the local __except instead of swallowing it).
// ============================================================
static RwRaster *sssGuardedRasterCreate(int w, int h, int depth, const char *phase)
{
	if(w < 1 || h < 1)
		return nil;
	const char *ph = phase ? phase : "?";
	RwRaster *ras = nil;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		ras = RwRasterCreate(w, h, depth, rwRASTERTYPECAMERATEXTURE);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] sssGuardedRasterCreate: FAULT phase=%s code=0x%08X %dx%d",
		       ph, GetExceptionCode(), w, h);
		ras = nil;
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
	return ras;
}

// EndUpdate -> SetRaster -> BeginUpdate under SEH. On fault or failed
// begin, restores prevRas and re-begins so the camera is never left
// ended or pointing at a raster whose update never started.
static bool sssGuardedCameraSwap(RwCamera *cam, RwRaster *newRas, RwRaster *prevRas, const char *phase)
{
	if(!cam || !newRas)
		return false;
	const char *ph = phase ? phase : "?";
	bool ok = true;
	LONG outerGuard = g_inGuardedIm2DPass;
	InterlockedIncrement(&g_guardDepth);
	g_inGuardedIm2DPass = 1;
	__try {
		RwCameraEndUpdate(cam);
		RwCameraSetRaster(cam, newRas);
		if(!RwCameraBeginUpdate(cam))
			ok = false;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		dbglog("[GUARD] sssGuardedCameraSwap: FAULT phase=%s code=0x%08X ras=%p",
		       ph, GetExceptionCode(), newRas);
		ok = false;
	}
	if(!ok && prevRas){
		__try {
			RwCameraSetRaster(cam, prevRas);
			RwCameraBeginUpdate(cam);
		} __except(EXCEPTION_EXECUTE_HANDLER){
			dbglog("[GUARD] sssGuardedCameraSwap: restore FAULT phase=%s code=0x%08X",
			       ph, GetExceptionCode());
		}
	}
	g_inGuardedIm2DPass = outerGuard;
	InterlockedDecrement(&g_guardDepth);
	return ok;
}

static void EnsureSSSRasters(int w, int h)
{
	if(sssLastW == w && sssLastH == h && sssBlurRasterA && sssBlurRasterB)
		return;
	// Create first, swap after: a faulted create keeps the previous pair
	// and the size trackers, so the next frame retries instead of latching
	// a NULL/half pair.
	RwRaster *newA = sssGuardedRasterCreate(w, h, 32, "sss_blur_a");
	RwRaster *newB = newA ? sssGuardedRasterCreate(w, h, 32, "sss_blur_b") : nil;
	if(!newA || !newB){
		if(newA) RwRasterDestroy(newA);
		if(newB) RwRasterDestroy(newB);
		dbglog("[PostFX] EnsureSSSRasters: create failed %dx%d - SSS skipped", w, h);
		return;
	}
	if(sssBlurRasterA) RwRasterDestroy(sssBlurRasterA);
	if(sssBlurRasterB) RwRasterDestroy(sssBlurRasterB);
	sssBlurRasterA = newA;
	sssBlurRasterB = newB;
	sssLastW = w;
	sssLastH = h;
}

// Linear -> display encode for constants added AFTER the tonemap (RAGE-8 #7).
// TonemapPass writes sRGB-encoded LDR to the frame this pass reads, so a
// linear-light constant added there must carry the same OETF or it is far too
// weak in the darks (0.2 linear reads 0.48 after the encode). Exact sRGB
// (IEC 61966-2-1) with the linear toe; NaN/negative -> 0, >=1 -> 1.
static float chars_displayEncode(float c)
{
	if(!(c > 0.0f)) return 0.0f;	// also catches NaN
	if(c >= 1.0f) return 1.0f;
	return (c <= 0.0031308f) ? 12.92f * c : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
}

void chars_drawSSSBlur(void)
{
	// W4 ped contract: lazily chain the 0x7491C0 default callback so the
	// ped-pipe span runs through this module. Kept OUTSIDE the SSS
	// depth-hook suspend window below (that block is untouched).
	chars_InstallPedContract();

	// P8: legacyFaithful skips the whole SSS blur/composite post-pass (no
	// depth read, no camera-raster swap, no added ambient, no frame-boundary
	// span/ambient bookkeeping). The [LegacyFaithful] receipt was emitted by
	// the install call above.
	if(chars_lf())
		return;

	// Frame boundary: the ped span and its per-frame ambient cache are stale
	// now (this runs once per frame, after the scene's ped draws). The span is
	// normally already closed by the RpClumpRender wrapper; this is the
	// defensive fence for a ped drawn outside a clump render. Consume the
	// ped-drew flag: with no ped-pipe atomic in this frame the blur is a
	// masked no-op, so skip the two full-screen passes + composite + the
	// whole render-state save/restore churn.
	chars_pedSpanClose();
	// Frame boundary for the ambient pin too: drain any claims deferred by
	// a span that outlived its atomics, then force-release anything left, so
	// D3DRS_AMBIENT is never carried across the frame (leak-proof even if a
	// wrapper's drain was skipped by a fault swallowed upstream).
	chars_pedDrawAmbReleaseAll();
	s_frameAmbValid = false;
	s_pedAmbFrame++;	// receipt counter for the [PedAmb] diagnostic
	bool pedDrew = s_pedDrewThisFrame;
	s_pedDrewThisFrame = false;
	if(!pedDrew){
		if(dbglog_throttle( "sss_noped"))
			dbglog("[PostFX] chars_drawSSSBlur bailing: no ped-pipe atomic drawn this frame");
		return;
	}

	if(dbglog_throttle( "sss_blur"))
		dbglog("[PostFX] chars_drawSSSBlur ENTER sssPostProcessEnable=%d SSS_Blur=%p pRasterFrontBuffer=%p skinEnhance=%d",
			config->sssPostProcessEnable, SSS_Blur, CPostEffects::pRasterFrontBuffer,
			config->skinEnhanceEnable);
	// Master switch: menu "Screen-space SSS". This key was read/written by
	// the config code but NEVER consulted by any draw path — the toggle was
	// dead. Now it gates the whole pass (sssPostProcessEnable remains the
	// per-effect switch below, so every SSS knob stays individually
	// toggleable).
	if(!config->sssEnable){
		if(dbglog_throttle( "sss_bail0"))
			dbglog("[PostFX] chars_drawSSSBlur bailing: sssEnable=0 (master switch)");
		return;
	}
	if(!config->sssPostProcessEnable){
		if(dbglog_throttle( "sss_bail1"))
			dbglog("[PostFX] chars_drawSSSBlur bailing: sssPostProcessEnable=0");
		return;
	}
	if(!SSS_Blur){
		if(dbglog_throttle( "sss_bail2"))
			dbglog("[PostFX] chars_drawSSSBlur bailing: SSS_Blur=NULL");
		return;
	}
	if(!CPostEffects::pRasterFrontBuffer){
		if(dbglog_throttle( "sss_bail3"))
			dbglog("[PostFX] chars_drawSSSBlur bailing: pRasterFrontBuffer=NULL");
		return;
	}
	// SSS needs valid scene depth for the character mask. With SSAO disabled the
	// depth texture is absent or stale (never rendered) — sampling it smears the
	// blur across the whole frame and corrupts the tonemapped image. Skip until
	// a standalone depth fallback exists.
	if(!config->ssaoEnable || !g_ssaoDepthTex){
		if(dbglog_throttle( "sss_bail4"))
			dbglog("[PostFX] chars_drawSSSBlur bailing: no valid depth (ssaoEnable=%d depthTex=%p)",
				config->ssaoEnable, g_ssaoDepthTex);
		return;
	}

	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return;
	if(!Scene.camera) return;

	// Size from the trusted screen-size cache (GetScreenSize, postfx.cpp):
	// captured at the on-screen postfx entry and immune to transient camRas
	// reads (the env-map reflection pass swaps Scene.camera onto the
	// reflection raster for part of the frame — a live read here can observe
	// it and mis-size the SSS/classify rasters). Fall back to the live camera
	// raster only before the first capture of the session, mirroring
	// postfx.cpp GetIBLTexture.
	int w = 0, h = 0;
	if(!GetScreenSize(&w, &h)){
		RwRaster *camRas = RwCameraGetRaster(Scene.camera);
		if(!camRas) return;
		w = camRas->width;
		h = camRas->height;
	}
	if(w < 1 || h < 1) return;

	EnsureSSSRasters(w, h);
	if(!sssBlurRasterA || !sssBlurRasterB) return;

	float nearClip = Scene.camera->nearPlane;
	float farClip = Scene.camera->farPlane;
	float pixelW = 1.0f / (float)w;
	float pixelH = 1.0f / (float)h;
	// Clamp the INI-driven intensity inputs (the menu sliders bound them, but
	// a hand-edited skygfx.ini does not): radius scales kernO[16]=8 in the
	// shader, strength feeds the composite blend factor — at the old
	// DESTBLEND=ONE an INI strength near 1.0 was a full-strength additive
	// over-blend (white blowout).
	float sssWidth = config->sssPostProcessRadius;
	if(!(sssWidth > 0.0f)) sssWidth = 0.0f;	// also catches NaN
	if(sssWidth > 16.0f) sssWidth = 16.0f;
	float strength = config->sssPostProcessStrength;
	if(!(strength > 0.0f)) strength = 0.0f;
	if(strength > 1.0f) strength = 1.0f;
	// Ambient-match knob (menu "SSS ambient boost"): scales the timecycle
	// ambient the shader adds to character pixels (c21). 0 = pure blur.
	float ambBoost = config->sssAmbientBoost;
	if(!(ambBoost >= 0.0f)) ambBoost = 0.0f;
	if(ambBoost > 2.0f) ambBoost = 2.0f;

	// Skin enhancement: boost SSS for character depth pixels
	bool skinEnhanced = (config->skinEnhanceEnable != 0) && (config->skinSSSStrength > 0.01f);
	float skinSSSStrength = skinEnhanced ? config->skinSSSStrength : 1.0f;
	// Same hand-edited INI clamp as the other SSS inputs: skinStrength is a
	// lerp factor in SSS_Blur (modStrength), so >1 extrapolates past the blur
	// and NaN propagates to black. skygfx.h documents 0.0-1.0.
	if(!(skinSSSStrength >= 0.0f)) skinSSSStrength = 0.0f;
	if(skinSSSStrength > 1.0f) skinSSSStrength = 1.0f;
	float warmTint = skinEnhanced ? 0.5f : 0.0f;
	float rimStrength = skinEnhanced ? 0.3f : 0.0f;

	if(skinEnhanced && dbglog_throttle("sss_skin"))
		dbglog("[PostFX] SSS skinEnhanced: strength=%.2f warmTint=%.2f rimStr=%.2f",
			skinSSSStrength, warmTint, rimStrength);

	RwRaster *origRaster = RwCameraGetRaster(Scene.camera);
	if(!origRaster){
		// The pass restores the camera to this raster at the end; without it
		// the camera would be left on a blur target (or ended) after a fault.
		if(dbglog_throttle("sss_bail5"))
			dbglog("[PostFX] chars_drawSSSBlur bailing: camera raster NULL");
		return;
	}

	// Three-layer state contract: snapshot the raw device states BEFORE the
	// game's Store. The pass writes ALPHATESTENABLE/ZENABLE/ZWRITEENABLE and
	// driver-cache SRCBLEND/DESTBLEND/ALPHABLENDENABLE/BLENDFACTOR — none of
	// which ImmediateModeRenderStatesReStore's 10-state rw round-trip sees.
	// Leaked into the following frame's scene they meant: no depth test,
	// alpha-test off (which is also why alpha "looked better" with SSS on —
	// the leak was masking an alpha bug), and BLENDFACTOR/ONE additive blend
	// stuck on (white blowout on particle/splash draws).
	DWORD rawGeom[RAW_GEOM_STATE_COUNT];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom);

	// Depth triple for this pass, owned by zstate.h. Captured at the same
	// point as the raw snapshot (before the game's Store) and restored
	// faithfully after the composite - the two blur passes AND the composite
	// all run inside this disabled window, and the restore never forces TRUE.
	ZState zBlur;
	ZState_Save(&zBlur);

	// Common render state
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	// Depth off for both blur passes: migrated from the raw
	// RwD3D9SetRenderState(ZENABLE/ZWRITEENABLE, FALSE) pair to the ZState_*
	// API (zstate.h is the single sanctioned writer of the depth triple, all
	// writes through pipeL3Set). ZFUNC keeps its captured value - with
	// ZENABLE off it is inert, and the faithful restore puts it back anyway.
	ZState_Force(NULL, (DWORD)D3DZB_FALSE, zBlur.zfunc, "sss_blur");
	ZState_ForceZWrite(FALSE, "sss_blur");
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);

	// Depth on stage 1. Open a depth-hook suspend window for as long as INTZ is
	// sampled: the RwCameraBeginUpdate calls in the blur passes below re-bind
	// the camera depth-stencil through SetDepthStencilSurface, and without the
	// window depthhook would substitute INTZ as the DS while it is still bound
	// on s1 (texture/depth-stencil feedback: draw dropped or undefined result).
	// Suspend unbinds the DS and disables Z; Restore closes the window after the
	// last pass that samples s1. (Both are inert stubs since the depth hook was
	// removed; kept paired.) The actual depth source is the published
	// g_ssaoDepthTex alias (depthPrepass) — DepthHook_GetDepthTexture() always
	// returns NULL now, so binding it left s1 unbound and sampled garbage.
	// Stage-1 address modes are SAVED here and handed back at cleanup (the old
	// code forced WRAP unconditionally, clobbering a caller's CLAMP even when
	// no depth was bound); same capture/restore idiom as postfx_atmos.
	bool depthBound = false;
	DWORD savedS1AddrU = D3DTADDRESS_WRAP, savedS1AddrV = D3DTADDRESS_WRAP;
	bool s1SamplerSaved = false;
	if(g_ssaoDepthTex){
		DepthHook_Suspend();
		s1SamplerSaved = SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_ADDRESSU, &savedS1AddrU)) &&
		                 SUCCEEDED(dev->GetSamplerState(1, D3DSAMP_ADDRESSV, &savedS1AddrV));
		dev->SetTexture(1, g_ssaoDepthTex);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		depthBound = true;
	}

	// Save the pixel-shader constant block this pass overwrites (c17-c21) so a
	// later Im2D consumer is not left reading SSS blur parameters (the
	// postfx_atmos c0-c7 save/restore idiom). Failure leaves the restore off.
	float savedPSConsts[5 * 4];
	bool savedPSConstsValid =
		SUCCEEDED(dev->GetPixelShaderConstantF(17, savedPSConsts, 5));

	float depthP[4] = { nearClip, farClip, 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(18, depthP, 1);

	// Skin material params: c19 = (skinStrength, warmTint, rimStrength, texelSizeX)
	//                        c20 = (texelSizeY, unused, unused, unused)
	float skinP[4] = { skinSSSStrength, warmTint, rimStrength, pixelW };
	RwD3D9SetPixelShaderConstant(19, skinP, 1);
	float texelP[4] = { pixelH, 0.0f, 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(20, texelP, 1);

	// Timecycle ambient for brightness matching: c21 = (ambientR, ambientG, ambientB, weight)
	// Building PBR uses GetTimecycleAmbient() for PS c24 (world ambient * 0.85).
	// Previously used ambientObj which caused peds to be dimmer than buildings.
	// The 0.85 inside GetTimecycleAmbient() is deliberate, not a leftover:
	// commit 52645ad applied it centrally ("0.85 scale factor for black depth
	// matching") so every pipeline matches the depth-tonemapped scene.
	//
	// Two packing corrections (RAGE-8 #7 - this pass is additive AFTER tonemap):
	//  1. SPACE. This pass runs at the END of the postfx chain, after
	//     TonemapPass's sRGB encode, so c21 is added to display-space colour.
	//     The ambient is linear light: encode it with the same sRGB OETF
	//     before the add, or a linear 0.2 is added as 0.2 instead of 0.48 and
	//     the shadow side stays dark.
	//  2. WEIGHT. SSS_Blur multiplies c21.rgb by c21.w (base term) and by
	//     max(c21.w - charLuma, 0) (shadow term). Packing the LINEAR ambient
	//     luma there made the lift quadratic in ambient, and the shadow test
	//     compared a linear luma (<= 0.2 at night) against the display-space
	//     character luma (>= 0.2), so it almost never fired. w is the display
	//     luma of the ambient actually added.
	// HALVED per pass, after the encode: SSS_Blur adds c21 in BOTH the H and
	// V pass, so two half-magnitude adds sum to one ambient worth in display
	// space. The weight is NOT halved - each pass applies the full-ambient
	// luma to its half-magnitude add.
	RwRGBAReal tcAmbient = GetTimecycleAmbientPBR();
	float dispR = chars_displayEncode(tcAmbient.red * ambBoost);
	float dispG = chars_displayEncode(tcAmbient.green * ambBoost);
	float dispB = chars_displayEncode(tcAmbient.blue * ambBoost);
	float ambLuma = dispR * 0.2126f + dispG * 0.7152f + dispB * 0.0722f;
	float tcAmbP[4] = { dispR * 0.5f, dispG * 0.5f, dispB * 0.5f, ambLuma };
	RwD3D9SetPixelShaderConstant(21, tcAmbP, 1);

	// ---- Pass 0: Horizontal blur ----
	// SEH-guarded camera swap (see sssGuardedCameraSwap): a fault creating/
	// binding the CAMERATEXTURE mid-frame skips the blur instead of taking the
	// game down, and the camera is put back on the scene raster. sssBlurOk
	// gates the dependent passes so a failed pass never feeds garbage forward.
	bool sssBlurOk = sssGuardedCameraSwap(Scene.camera, sssBlurRasterA, origRaster, "sss_pass0");
	if(sssBlurOk){
		float sssP[4] = { pixelW, 0.0f, sssWidth, strength };
		RwD3D9SetPixelShaderConstant(17, sssP, 1);

		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, CPostEffects::pRasterFrontBuffer);

		// guardedIm2DRender (not a bare RwIm2DRenderIndexedPrimitive): it sets
		// overrideIm2dPixelShader itself AND clears it in __except — a fault
		// in the unguarded form used to skip the `override = nil` line, leaving
		// SSS_Blur bound as the override for EVERY later Im2D dispatch (HUD,
		// front-buffer sync), i.e. a full-screen composite of this shader.
		sssBlurOk = guardedIm2DRender(SSS_Blur, rwPRIMTYPETRILIST, colorfilterVerts, 4,
			colorfilterIndices, 6, "SSS_Blur_H");
	}

	// ---- Pass 1: Vertical blur ----
	if(sssBlurOk){
		sssBlurOk = sssGuardedCameraSwap(Scene.camera, sssBlurRasterB, origRaster, "sss_pass1");
		if(sssBlurOk){
			float sssP[4] = { 0.0f, pixelH, sssWidth, strength };
			RwD3D9SetPixelShaderConstant(17, sssP, 1);

			RwRenderStateSet(rwRENDERSTATETEXTURERASTER, sssBlurRasterA);

			sssBlurOk = guardedIm2DRender(SSS_Blur, rwPRIMTYPETRILIST, colorfilterVerts, 4,
				colorfilterIndices, 6, "SSS_Blur_V");
		}
	}

	// Last pass that samples depth: unbind s1, then close the suspend window so
	// the copy/composite below runs against the normal depth-stencil again.
	if(depthBound){
		dev->SetTexture(1, NULL);
		DepthHook_Restore();
	}

	// ---- Pass 2: Blend back ----
	// The swap always runs so the camera ends on the scene raster; the draws
	// are skipped when the swap failed or the blur passes did not complete.
	{
		bool sssSwapOk = sssGuardedCameraSwap(Scene.camera, origRaster, origRaster, "sss_pass2");
		if(sssSwapOk){

		// Copy original scene — force blend OFF through BOTH driver layers.
		// colorfilterVerts carry alpha=0, so if a stale device
		// ALPHABLENDENABLE survived (rw cache already FALSE -> rw set no-ops)
		// the copy would blend instead of replace.
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		pipeL3Set(D3DRS_ALPHABLENDENABLE, FALSE);
		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, CPostEffects::pRasterFrontBuffer);
		guardedIm2DRender(NULL, rwPRIMTYPETRILIST, colorfilterVerts, 4,
			colorfilterIndices, 6, "SSS_Copy");

		if(sssBlurOk){
		// Blend blurred result back with a BOUNDED lerp, not a plain additive:
		//   out = blur*factor + scene*(1-factor),  factor = strength (0..1)
		// (SRCBLEND=BLENDFACTOR, DESTBLEND=INVBLENDFACTOR). The old
		// DESTBLEND=ONE over-blended: out = scene + strength*blur could exceed
		// 1.0 and clipped to white on bright content (glow plume). Both the
		// RwD3D9 push and the raw write are needed — RwD3D9SetRenderState
		// no-ops against an unchanged pending[] value, which is exactly how a
		// device drift survives a cache-only set.
		// Three-layer doctrine (rw cache / RwD3D9 driver cache / raw device,
		// see pipelinecommon.cpp:883): all three must carry the blend state or
		// a later restore can no-op against a stale/hidden layer.
		// BLENDFACTOR/INVBLENDFACTOR (14/15) are OUTSIDE the RwBlendFunction
		// enum (rwplcore.h:5299-5314: 0=NA .. 11=SRCALPHASAT) — pushing them
		// through RwRenderStateSet makes the game's RW D3D9 driver index its
		// rw->D3D blend conversion table out of bounds (undefined device
		// state / garbage blend). So the layers SPLIT by domain:
		//   (1) rw cache gets the closest VALID rw pair, SRCALPHA/INVSRCALPHA
		//       (5/6) — the canonical lerp modes — so any later rw round-trip
		//       of the cache stays in-domain and sane;
		//   (2)+(3) driver pending[] and raw device get the real
		//       BLENDFACTOR/INVBLENDFACTOR (raw D3D domain: RwD3D9SetRenderState
		//       stores pending[] verbatim with no enum conversion, so 14/15 are
		//       valid THERE) — these drive the actual composite draw.
		// (1) is written first; the explicit (2) write below then wins the
		// pending[] slot (pending holds 5/6 from (1), 14/15 differ → real
		// device write), so the device ends on BLENDFACTOR/INVBLENDFACTOR
		// exactly as before — visual unchanged, OOB table read gone.
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE); // == D3DRS_ALPHABLENDENABLE
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_BLENDFACTOR);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVBLENDFACTOR);
		int blendAmt = (int)(strength * 255.0f);
		if(blendAmt < 0) blendAmt = 0;
		if(blendAmt > 255) blendAmt = 255;
		// D3DRS_BLENDFACTOR has NO rw render state — it is raw-only, so only
		// layers (2)/(3) can carry it; layer (1) has no slot for it.
		RwD3D9SetRenderState(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(0xFF, blendAmt, blendAmt, blendAmt));
		pipeL3Set(D3DRS_ALPHABLENDENABLE, TRUE);
		pipeL3Set(D3DRS_SRCBLEND, D3DBLEND_BLENDFACTOR);
		pipeL3Set(D3DRS_DESTBLEND, D3DBLEND_INVBLENDFACTOR);
		pipeL3Set(D3DRS_BLENDFACTOR, D3DCOLOR_ARGB(0xFF, blendAmt, blendAmt, blendAmt));

		RwRenderStateSet(rwRENDERSTATETEXTURERASTER, sssBlurRasterB);
		guardedIm2DRender(NULL, rwPRIMTYPETRILIST, colorfilterVerts, 4,
			colorfilterIndices, 6, "SSS_Composite");
		} // sssBlurOk

		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		pipeL3Set(D3DRS_ALPHABLENDENABLE, FALSE);
		} // sssSwapOk
	}

	// Cleanup
	dev->SetTexture(1, NULL);
	// Stage-1 sampler was forced to CLAMP for the depth bind — hand the
	// captured entry modes back (fallback WRAP only when the capture failed).
	if(depthBound){
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU,
			s1SamplerSaved ? savedS1AddrU : D3DTADDRESS_WRAP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV,
			s1SamplerSaved ? savedS1AddrV : D3DTADDRESS_WRAP);
	}else{
		dev->SetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
		dev->SetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	}
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSU, (void*)rwTEXTUREADDRESSWRAP);
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSV, (void*)rwTEXTUREADDRESSWRAP);
	// The device pixel shader is still SSS_Blur after the last override draw
	// (the Im2D hook only rewrites it on the NEXT Im2D dispatch). Clear it so
	// a non-Im2D full-screen blit in between (front-buffer sync) can't run
	// through SSS_Blur and composite garbage to the screen.
	RwD3D9SetPixelShader(NULL);
	if(savedPSConstsValid)
		dev->SetPixelShaderConstantF(17, savedPSConsts, 5);

	CPostEffects::ImmediateModeRenderStatesReStore();
	// Restore LAST so it wins over ReStore's rw-only round-trip: this pushes
	// all 9 raw states (incl. the 6 that ReStore never sees) through rw +
	// driver cache + raw device.
	if(rawGeomSaved)
		RestoreRawGeomStates(rawGeom);

	// Close the depth window after the raw round-trip so the ZState pin is the
	// final z-writer (RestoreRawGeomStates replays ZENABLE/ZWRITEENABLE from its
	// snapshot but has no ZFUNC slot). Faithful restore of zen/zfunc/zwrite.
	ZState_Restore(&zBlur, "sss_blur");
	// One bounded receipt for the whole window: entry capture vs the live
	// device after the restore (equal on a clean frame).
	{
		ZState zAfter;
		ZState_Save(&zAfter);
		if(dbglog_throttle("sssz"))
			dbglog("[SSSZ] blur zen=%u->%u zf=%u->%u zw=%u->%u",
				(unsigned)zBlur.zen, (unsigned)zAfter.zen,
				(unsigned)zBlur.zfunc, (unsigned)zAfter.zfunc,
				(unsigned)zBlur.zwrite, (unsigned)zAfter.zwrite);
	}
}
// Inside a wrapped RpClumpRender: >0 for the duration of the clump render.
static int     s_clumpSpanDepth = 0;
// Atomic-level alpha probe (main.cpp atomicHasAlpha): material colour
// alpha plus the prelit colour alpha channel.
//
// Memoized per RpGeometry*: with dual-pass peds on, every atomic of every ped
// re-scanned all materials and every prelit vertex, every frame. Ped models
// are shared by many peds, so the same geometry is probed repeatedly. The
// entry also pins the identity fields that change when a streamed model is
// destroyed and a new geometry reuses the address (materials pointer,
// material count, prelit pointer, vertex count), so address reuse cannot
// serve a stale answer. Cleared on device reset
// (chars_ReleaseDefaultPoolResources) and at shutdown.
struct CharsAlphaProbeEntry
{
	RpGeometry *geom;
	RpMaterial **materials;
	RwInt32      numMaterials;
	RwRGBA      *preLitLum;
	RwInt32      numVertices;
	bool         hasAlpha;
	bool         valid;
};
enum { CHARS_ALPHA_PROBE_SLOTS = 64 };
static CharsAlphaProbeEntry s_alphaProbe[CHARS_ALPHA_PROBE_SLOTS];

void chars_alphaProbeClear(void)
{
	for(int i = 0; i < CHARS_ALPHA_PROBE_SLOTS; i++)
		s_alphaProbe[i].valid = false;
}

static bool chars_atomicHasAlpha(RpAtomic *atomic)
{
	RpGeometry *geom = atomic ? atomic->geometry : NULL;
	if(!geom)
		return false;
	CharsAlphaProbeEntry &e =
		s_alphaProbe[((uintptr_t)geom >> 4) & (CHARS_ALPHA_PROBE_SLOTS - 1)];
	if(e.valid && e.geom == geom && e.materials == geom->matList.materials &&
	   e.numMaterials == geom->matList.numMaterials &&
	   e.preLitLum == geom->preLitLum && e.numVertices == geom->numVertices)
		return e.hasAlpha;
	bool hasAlpha = false;
	if(geom->matList.materials){
		for(RwInt32 i = 0; i < geom->matList.numMaterials; i++){
			RpMaterial *m = geom->matList.materials[i];
			if(m && m->color.alpha != 255){
				hasAlpha = true;
				break;
			}
		}
	}
	if(!hasAlpha && geom->preLitLum){
		const RwRGBA *c = geom->preLitLum;
		for(RwInt32 i = 0; i < geom->numVertices; i++)
			if(c[i].alpha != 255){
				hasAlpha = true;
				break;
			}
	}
	e.geom = geom;
	e.materials = geom->matList.materials;
	e.numMaterials = geom->matList.numMaterials;
	e.preLitLum = geom->preLitLum;
	e.numVertices = geom->numVertices;
	e.hasAlpha = hasAlpha;
	e.valid = true;
	return hasAlpha;
}

// ---------------------------------------------------------------------------
// Draw-boundary FFP ambient pin (CJ per-frame brightness flicker lane).
//
// The ped span's ambient owner writes ONE stable value per frame to pAmbient
// ([PedAmb] out=(0.150) uniqOut=1 flips=0), but screenshots 01:20:34-44 show
// CJ still toggling between two whole-body lighting states (~8:3 duty, torso
// x1.28..x1.31, hair x2.3, room pixel-identical; dark state photometry fits
// ambient ~0, i.e. the GAME's per-entity value, not our 0.150). The delivery
// channel is the catch: RW's D3D9 renderer re-uploads a light's colour to
// fixed-function state ONLY when RpLightSetColor (0x751A90) sees the colour
// CHANGE and sets the light's dirty flag (chars_ambient.cpp:11-15) - and the
// upload point is not guaranteed to land inside the ped span, so the FFP
// ambient the draw lights with can be the stale per-entity value the game
// uploaded before our Enter (its pAmbient alternates 0.000 <-> 0.125, see
// [PedAmbientSum] in=). Same flicker class as the airport cutscene flicker,
// one delivery step further out.
//
// Pin at the draw boundary (both owners of a ped draw), around each
// RxPipelineExecute:
//   (a) re-arm the RW light dirty flag with a guaranteed colour change
//       (perturb + write target back) so any flush between here and the
//       execute re-uploads the target, and
//   (b) force D3DRS_AMBIENT to the target through L2 (RwD3D9SetRenderState)
//       and L3 (raw device), so the FFP ambient at the draw cannot be the
//       stale game value no matter where the upload landed.
//
// Claim model (audit C-5 + perf gating):
//  - Each pin call takes a CLAIM (depth counter). The depth-0 -> 1 claim
//    pays the expensive part ONCE per span: the pre-pin save (rw + device
//    Get), the change-only [PedAmbPin] receipt (cap 32) and the dirty-flag
//    re-arm. Deeper claims (a held span's later atomics, or a nested ped
//    draw inside another ped draw) skip the Gets and the re-arm and only
//    re-assert the force - so a multi-atomic clump no longer pays 2 state
//    Gets + 2 RpLightSetColor per atomic. The force itself is NEVER gated:
//    it is the actual draw-boundary assertion and the one raw call per leg
//    is what defeats a mid-execute ambient clobber.
//  - The single pre-pin save is handed back when the LAST claim releases
//    (depth -> 0), so an inner unpin can never restore the outer draw's
//    ambient early - the old single bool could (nested draw unpin cleared
//    the flag and restored, leaving the outer draw unpinned for its
//    remaining legs).
//  - Span hold: when the atomic's clump span outlives it (committed &&
//    !perAtomic) the claim is DEFERRED to the wrapper's __finally instead of
//    released per atomic. Deferral can only happen while a clump wrapper
//    frame is on the stack (!perAtomic requires s_clumpSpanDepth > 0), so
//    every deferred claim is drained by exactly that wrapper's __finally,
//    fault path included - no claim can outlive its wrapper.
//  - Fault balance: the pin body runs under its own SEH fence. A fault
//    mid-pin rolls back the perturbed light colour and any partial force
//    (using the depth-0 save) BEFORE the exception reaches the caller's
//    fence, where ambPinned is still false - so the caller never double-
//    releases and nothing leaks D3DRS_AMBIENT. legacyFaithful is a full
//    no-op (P1). Bounded change-only [PedAmbPin] receipt (cap 32) proves
//    the flip channel on the next run: devPre changing between draws IS the
//    flicker.
// ---------------------------------------------------------------------------
enum { AMBPIN_MAX_LEVELS = 8 };
static int        s_ambPinDepth = 0;	// outstanding claims; 0 = unpinned
static bool       s_ambPinSaved = false;	// the depth-0 save below is live
static DWORD      s_ambPinSavedDev = 0;
static RwUInt32   s_ambPinSavedRw = 0;
static RwRGBAReal s_ambPinTarget;		// re-arm target (perturb rollback)
static bool       s_ambPinPertLive = false;	// perturb applied, target write pending
static DWORD      s_ambPinLastPreDev = 0xFFFFFFFF;
static int        s_ambPinReceipts = 0;
static int        s_ambPinHeld[AMBPIN_MAX_LEVELS];	// deferred claims per clump level
// Defined below; the defer/drain helpers release claims through it.
static void chars_pedDrawAmbUnpin(void);

static DWORD chars_packLightColor(const RwRGBAReal &c)
{
	// Ordered tests also reject NaN (they compare false) -> clamped to 0.
	float r = c.red, g = c.green, b = c.blue;
	if(!(r >= 0.0f)) r = 0.0f; if(r > 1.0f) r = 1.0f;
	if(!(g >= 0.0f)) g = 0.0f; if(g > 1.0f) g = 1.0f;
	if(!(b >= 0.0f)) b = 0.0f; if(b > 1.0f) b = 1.0f;
	return D3DCOLOR_ARGB(255,
		(DWORD)(r * 255.0f + 0.5f),
		(DWORD)(g * 255.0f + 0.5f),
		(DWORD)(b * 255.0f + 0.5f));
}

// Per-leg re-assert: idempotent, takes no claim. RwD3D9SetRenderState no-ops
// against an unchanged pending[] value; the raw device push stays
// unconditional - gating it on a cached "already forced" want is exactly the
// mid-execute clobber this pin exists to defeat.
static void chars_pedDrawAmbForce(void)
{
	if(chars_lf() || !pAmbient)
		return;
	extern RwRGBAReal PipelineAmbientFrozenGameAmbient(void);
	RwRGBAReal ambTarget = pAmbient->color;
	__try { ambTarget = PipelineAmbientFrozenGameAmbient(); } __except (1) { ambTarget = pAmbient->color; }
	DWORD want = chars_packLightColor(ambTarget);
	RwD3D9SetRenderState(D3DRS_AMBIENT, want);
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_AMBIENT, want);
}

// Cutscene light no-op gate (intro-flash lane) - per-TU twin of
// chars_contract.cpp's chars_cutsceneLightNoop (same duplicate-helper
// convention as the pin itself). While a cutscene runs, the pin would claim,
// re-arm (RpLightSetColor perturb on pAmbient) and force D3DRS_AMBIENT to
// the GAME's per-entity ambient value on every atomic - i.e. per-atomic
// overhead that only re-asserts the churn the intro-flash fix removes from
// the span. Cutscene -> no claim at all (returns false before any state is
// touched, so the caller's ambPinned stays false and no unpin/defer runs:
// balance holds by construction). Gameplay (flag false) is byte-identical.
// Raw CCutsceneMgr__ms_running, the project's standard probe; no dependency
// on other lanes' helpers. Bounded edge receipt [PedCutLight] (cap 8/TU).
static bool s_cutLightPrev = false;
static int  s_cutLightLog  = 0;
static bool chars_cutsceneLightNoop(void)
{
	bool cs = (CCutsceneMgr__ms_running != 0);
	if(cs && !s_cutLightPrev && s_cutLightLog < 8 && g_diagLevel < 2){
		s_cutLightLog++;
		dbglog("[PedCutLight] path=spanpin engage ambNoop=1 pin=0");
	}
	s_cutLightPrev = cs;
	return cs;
}

// Returns true when this call took a claim the caller MUST release (directly
// via chars_pedDrawAmbUnpin or deferred via chars_pedDrawAmbDefer) in its
// __finally. False = no-op (legacyFaithful / no pAmbient / cutscene
// light-noop / faulted mid-pin, in which case the pin's own fence already
// rolled everything back).
static bool chars_pedDrawAmbPin(RpAtomic *atomic, const char *why)
{
	if(chars_lf() || !pAmbient)
		return false;
	if(chars_cutsceneLightNoop())
		return false;
	// Derive the pin target from the game-frame-frozen/served ambient (stable)
	// instead of the live pAmbient->color (which oscillates per entity and
	// produced the FF222222 floor pin). Fall back to live pAmbient on fault.
	extern RwRGBAReal PipelineAmbientFrozenGameAmbient(void);
	RwRGBAReal ambTarget = pAmbient->color;
	__try {
		ambTarget = PipelineAmbientFrozenGameAmbient();
	} __except (1) {
		ambTarget = pAmbient->color;
	}
	DWORD want = chars_packLightColor(ambTarget);
	// `claimed` / `ok` are volatile: written in __try, read in __finally.
	volatile bool claimed = false;
	volatile bool ok = false;
	__try {
		if(s_ambPinDepth == 0){
			// First claim of the span: pay save + receipt + re-arm ONCE.
			RwUInt32 preRw = 0;
			DWORD preDev = want;
			RwD3D9GetRenderState(D3DRS_AMBIENT, &preRw);
			preDev = (DWORD)preRw;
			if(d3d9device && FAILED(d3d9device->GetRenderState(D3DRS_AMBIENT, &preDev)))
				preDev = (DWORD)preRw;
			s_ambPinSavedRw = preRw;
			s_ambPinSavedDev = preDev;
			s_ambPinSaved = true;
			// Bounded change-only flip receipt: pre-pin device ambient changing
			// between draws is exactly the observed brightness flip.
			if(preDev != s_ambPinLastPreDev && s_ambPinReceipts < 32){
				s_ambPinReceipts++;
				dbglog("[PedAmbPin] n=%d path=span atomic=%p why=%s want=%08X devPre=%08X rwPre=%08X",
					s_ambPinReceipts, (void*)atomic, why,
					(unsigned)want, (unsigned)preDev, (unsigned)preRw);
			}
			s_ambPinLastPreDev = preDev;
			// (a) dirty-flag re-arm: RpLightSetColor sets the flag only when the
			// colour CHANGES, so force one transient change then write the target
			// back. The perturbed value is never drawn (re-set two calls later)
			// and the span's Leave still restores the game value at span close.
			// s_ambPinPertLive arms BEFORE the pert write so a fault between the
			// two calls rolls the light back to the target in __finally (C-5).
			s_ambPinTarget = ambTarget;
			s_ambPinPertLive = true;
			RwRGBAReal pert = s_ambPinTarget;
			pert.red = (s_ambPinTarget.red <= 1.498f) ? (s_ambPinTarget.red + 0.002f) : (s_ambPinTarget.red - 0.002f);
			RpLightSetColor(pAmbient, &pert);
			RpLightSetColor(pAmbient, &s_ambPinTarget);
			s_ambPinPertLive = false;
		}
		// Claim BEFORE the force: the claim writes are plain statics (cannot
		// fault), the force below can - so a fault inside either push always
		// finds `claimed` set and rolls the claim (and the depth-0 save, which
		// undoes a partial force) back in __finally.
		s_ambPinDepth++;
		claimed = true;
		// (b) L2 + L3 force - every claim, every leg.
		RwD3D9SetRenderState(D3DRS_AMBIENT, want);
		if(d3d9device)
			d3d9device->SetRenderState(D3DRS_AMBIENT, want);
		ok = true;
	} __finally {
		if(!ok){
			// Fault mid-pin: hand back every partial piece before the exception
			// continues to the caller's fence (its ambPinned is still false, so
			// nothing here can double-release).
			if(s_ambPinPertLive && pAmbient){
				RpLightSetColor(pAmbient, &s_ambPinTarget);
				s_ambPinPertLive = false;
			}
			if(claimed){
				if(s_ambPinDepth > 0)
					s_ambPinDepth--;
				if(s_ambPinDepth == 0 && s_ambPinSaved){
					// Undo a possibly partial force with the depth-0 save.
					RwD3D9SetRenderState(D3DRS_AMBIENT, s_ambPinSavedRw);
					if(d3d9device)
						d3d9device->SetRenderState(D3DRS_AMBIENT, s_ambPinSavedDev);
					s_ambPinSaved = false;
				}
			}else if(s_ambPinDepth == 0 && s_ambPinSaved){
				// Fault during the save/re-arm, before any claim or force: the
				// device was never touched by us, so just drop the half-taken
				// save - the next depth-0 pin re-takes it.
				s_ambPinSaved = false;
			}
		}
	}
	return ok;
}

// Release the claim this atomic took when its clump span outlives it. Only
// reachable with s_clumpSpanDepth > 0 (!perAtomic), i.e. inside a clump
// wrapper frame whose __finally drains exactly this level - so a deferred
// claim can never outlive its wrapper, fault included.
static void chars_pedDrawAmbDefer(void)
{
	if(s_ambPinDepth <= 0)
		return;
	if(s_clumpSpanDepth <= 0){
		// Defensive: no wrapper on the stack -> release now rather than leak.
		chars_pedDrawAmbUnpin();
		return;
	}
	int lvl = s_clumpSpanDepth - 1;
	if(lvl >= AMBPIN_MAX_LEVELS){
		// Deeper nesting than the table: release now (correct, just not held).
		chars_pedDrawAmbUnpin();
		return;
	}
	s_ambPinHeld[lvl]++;
}

static void chars_pedDrawAmbDrainHeld(int lvl)
{
	if(lvl < 0 || lvl >= AMBPIN_MAX_LEVELS)
		return;
	while(s_ambPinHeld[lvl] > 0){
		s_ambPinHeld[lvl]--;
		chars_pedDrawAmbUnpin();
	}
}

// Frame boundary / shutdown: drain every level, then force-release anything
// left. Intermediate pops never restore (depth stays > 0); the final pop
// hands the depth-0 save back - pop order across deferred claims is
// therefore irrelevant, only the count must balance.
void chars_pedDrawAmbReleaseAll(void)
{
	for(int i = 0; i < AMBPIN_MAX_LEVELS; i++)
		chars_pedDrawAmbDrainHeld(i);
	while(s_ambPinDepth > 0)
		chars_pedDrawAmbUnpin();
}

// One claim released. The restore to the caller's pre-pin value happens only
// at depth -> 0 (outermost claim); inner/held claims just drop the count, so
// a nested draw's unpin can never yank the ambient out from under the outer
// draw's remaining legs.
static void chars_pedDrawAmbUnpin(void)
{
	// Defensive even at depth 0: a fault-rolled-back pin clears pertLive in
	// its own fence, so this only fires if some path skipped that fence.
	if(s_ambPinPertLive && pAmbient){
		RpLightSetColor(pAmbient, &s_ambPinTarget);
		s_ambPinPertLive = false;
	}
	if(s_ambPinDepth <= 0){
		s_ambPinDepth = 0;	// clamp; never go negative
		return;
	}
	s_ambPinDepth--;
	if(s_ambPinDepth == 0 && s_ambPinSaved){
		RwD3D9SetRenderState(D3DRS_AMBIENT, s_ambPinSavedRw);
		if(d3d9device)
			d3d9device->SetRenderState(D3DRS_AMBIENT, s_ambPinSavedDev);
		s_ambPinSaved = false;
	}
}

// ---------------------------------------------------------------------------
// Ped span body - port of main.cpp myDefaultCallback's ped branch.
// Entry/exit contract and pAmbient override are clump-scoped (chars_pedSpan*);
// what stays per atomic is the dual-pass alpha-test save/restore.
// ---------------------------------------------------------------------------
static RpAtomic *chars_renderPedAtomic(RpAtomic *atomic)
{
	if(!atomic)
		return NULL;
	RxPipeline *pipe = atomic->pipeline;
	if(!pipe)
		return NULL;

	// Tell the once-per-frame postfx pass there is character depth to blur.
	chars_PedMarkDrew();

	int alphatest = rwALPHATESTFUNCTIONGREATEREQUAL;
	int alpharef = 1;
	int dodual = 0;
	if(config && config->dualPassPed && !chars_lf())
		dodual = 1;	// P5: legacyFaithful never opens the dual-pass legs

	// Outside a wrapped RpClumpRender (direct atomic render, detached atomic)
	// there is no clump span to hoist to: keep enter/exit per atomic.
	bool perAtomic = (s_clumpSpanDepth == 0) || (atomic->clump == NULL);

	// SEH fence (waterPipe_setRenderState idiom): a fault after the entry
	// contract used to leak s_contractDepth, the pAmbient override and the
	// whole state block. `committed` is volatile because it is written in
	// __try and read in __finally.
	volatile bool committed = false;
	// Ambient-pin debt: true only when the pin TOOK a claim (it returns
	// false for legacyFaithful / no pAmbient / a fault it rolled back
	// itself). Released in __finally - directly when this atomic closes the
	// span or faulted, deferred to the clump wrapper when the span
	// continues - so a fault between the pin and the committed flag still
	// hands D3DRS_AMBIENT back, exactly once.
	volatile bool ambPinned = false;
	__try {
		chars_pedSpanEnsure(atomic);

		// ===== Shader hygiene (defaultCbShaderHygiene) =====
		// This span body replaced main.cpp's myDefaultCallback as the owner of
		// skinPipe atomics (0x7491C0 chain), but the hygiene block that owner
		// runs before every default-pipeline draw was not carried over - and a
		// stale VS/PS is exactly the flat/untextured ped class. The skin node
		// cannot repair a cache<->device desync by itself [exe]:
		//   0x7610ED  cmp ecx, [esi+0x10]   ; RW VS cache [0x8E2448] vs material VS
		//   0x7610F5  je  0x76110E         ; equal -> SKIP, device not read
		//   0x761108  call [edx+0x170]     ; raw IDirect3DDevice9::SetVertexShader
		// (the VS bind is raw and gated on the cache, never through RwD3D9), and
		//   0x761030  mov eax, [0x8E244C]  ; RW PS cache
		//   0x761037  je  0x761053         ; NULL cache -> no unbind at all
		//   0x76104D  call [ecx+0x1AC]     ; SetPixelShader(NULL)
		// so cache==shader while the device holds another texture's shader is
		// invisible to the node. Force NULL through BOTH layers, like the
		// main.cpp owner, so the node's next bind is a real transition.
		// Desync-only receipt (throttled): quiet when healthy, and prints the
		// pre-unbind state that a white-ped report needs.
		if(config && config->defaultCbShaderHygiene){
			if(dbglog_throttle("ped_shader")){
				void *cacheVS = *(void**)0x8E2448;	// _rwD3D9LastVertexShaderUsed
				void *cachePS = *(void**)0x8E244C;	// _rwD3D9LastPixelShaderUsed
				IDirect3DVertexShader9 *devVS = NULL;
				IDirect3DPixelShader9 *devPS = NULL;
				if(d3d9device){
					if(FAILED(d3d9device->GetVertexShader(&devVS))){
						if(devVS) devVS->Release();
						devVS = NULL;
					}
					if(FAILED(d3d9device->GetPixelShader(&devPS))){
						if(devPS) devPS->Release();
						devPS = NULL;
					}
				}
				if((void*)devVS != cacheVS || (void*)devPS != cachePS)
					dbglog("[PedShader] desync cacheVS=%p cachePS=%p devVS=%p devPS=%p atomic=%p",
						cacheVS, cachePS, (void*)devVS, (void*)devPS, (void*)atomic);
				if(devVS) devVS->Release();
				if(devPS) devPS->Release();
			}
			RwD3D9SetPixelShader(NULL);
			RwD3D9SetVertexShader(NULL);
			if(d3d9device){
				d3d9device->SetPixelShader(NULL);
				d3d9device->SetVertexShader(NULL);
			}
		}

		// D3D9RenderDual parity: gate the pair on zwrite + hasAlpha. The
		// device is the authority now that zstate owns the depth family (the
		// rw cache is no longer forced at span entry), so the gate reads L3.
		// Guard meaning is unchanged: no dual pass when depth writes are off.
		if(dodual){
			int zwriteNow = TRUE;
			bool hasAlpha = chars_atomicHasAlpha(atomic);
			if(d3d9device){
				DWORD zw = TRUE;
				if(SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &zw)))
					zwriteNow = (int)zw;
			}
			if(!zwriteNow || !hasAlpha)
				dodual = 0;
		}

		// Draw-boundary cull re-assert (expIV: last line before the draw).
		if(!chars_lf())
			pipeForceCullMode(s_cullDraw);

		if(dodual){
			// Per-atomic alpha-test resync: the contract is clump-scoped now,
			// so the dual pass saves the current pair, runs both legs and
			// restores it for the next atomic.
			RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, (void*)&alphatest);
			RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)&alpharef);
			if(alphatest < rwALPHATESTFUNCTIONNEVER || alphatest > rwALPHATESTFUNCTIONALWAYS)
				alphatest = rwALPHATESTFUNCTIONGREATEREQUAL;
			if(alpharef < 0) alpharef = 0;
			if(alpharef > 255) alpharef = 255;
			int zt = config ? config->zwriteThresholdPed : 128;
			if(zt > 254) zt = 254;
			chars_setAlphaTestTwoLayer(rwALPHATESTFUNCTIONGREATEREQUAL, zt);
			// pedTexResync lever: stage-0 bind repair immediately before EACH
			// RxPipelineExecute, not once per atomic. The pipeline rebinds
			// stage 0 for every material of the mesh, so the state a leg exits
			// on is its LAST material's bind, never the one the pre-draw
			// resync established. Leg 2 (and the next atomic) must not
			// inherit it. The lever guard lives in the callee.
			if(!chars_lf())
				chars_PedStage0Resync(atomic);
			ambPinned = chars_pedDrawAmbPin(atomic, "dual1");
			RxPipelineExecute(pipe, atomic, 1);
			chars_setZWriteTwoLayer(FALSE);
			chars_setAlphaTestTwoLayer(rwALPHATESTFUNCTIONLESS, zt);
			if(!chars_lf())
				chars_PedStage0Resync(atomic);
			// Leg 2: re-assert the force only - a second full pin would take a
			// second claim the single __finally release could not balance.
			// Gated on the claim: without it leg1's pin gate failed (no
			// pAmbient / not a ped draw) and an unclaimed force would write an
			// ambient nobody restores.
			if(ambPinned)
				chars_pedDrawAmbForce();
			pipe = RxPipelineExecute(pipe, atomic, 1);
			chars_setZWriteTwoLayer(TRUE);
			chars_setAlphaTestTwoLayer((RwUInt32)alphatest, alpharef);
			// U9: re-check stage 0 after the per-material bind loop; repairs
			// only an actual white/unbound leave-behind (no-op when healthy).
			chars_PedPostDrawCheck(atomic);
		}else{
			if(!chars_lf())
				chars_PedStage0Resync(atomic);
			ambPinned = chars_pedDrawAmbPin(atomic, "single");
			pipe = RxPipelineExecute(pipe, atomic, 1);
			// U9: re-check stage 0 after the per-material bind loop.
			chars_PedPostDrawCheck(atomic);
		}

		committed = true;
	} __finally {
		if(ambPinned){
			// Release the claim exactly once: hold it for the wrapper to
			// drain when the clump span continues past this atomic, release
			// it here on the perAtomic close and on the fault path (the
			// span abort below closes the span, the wrapper drain is a no-op
			// for a claim that is already gone).
			if(committed && !perAtomic)
				chars_pedDrawAmbDefer();
			else
				chars_pedDrawAmbUnpin();
		}
		if(!committed)
			chars_pedSpanAbort();
		else if(perAtomic)
			chars_pedSpanClose();
	}

	return pipe ? atomic : NULL;
}

// ---------------------------------------------------------------------------
// 0x7491C0 chain hook. main.cpp has already installed myDefaultCallback
// when the first SSS frame runs; read the E9 target, remember it, and
// patch over it. Non-ped atomics call the remembered callback.
// ---------------------------------------------------------------------------
typedef RpAtomic *(*CharsDefaultCbFn)(RpAtomic *);
static CharsDefaultCbFn s_prevDefaultCb = NULL;
static bool s_pedHookInstalled = false;

static RpAtomic *chars_pedHookCb(RpAtomic *atomic)
{
	if(!s_prevDefaultCb)
		return NULL;
	if(chars_lf())
		return s_prevDefaultCb(atomic);	// P1: forward untouched, no span
	if(atomic && skinPipe && atomic->pipeline == skinPipe)
		return chars_renderPedAtomic(atomic);
	return s_prevDefaultCb(atomic);
}

// ---------------------------------------------------------------------------
// RpClumpRender span wrapper. RpClumpRender (0x749B20) itself is left
// untouched: its call sites are intercepted instead, so no trampoline is
// needed and the span is exactly one clump render. Sites found by scanning
// gta_sa.exe for E8 rel32 -> 0x749B20 (nine in the shipped 1.0 exe).
// ---------------------------------------------------------------------------
typedef RpClump *(__cdecl *CharsClumpRenderFn)(RpClump *clump);
static CharsClumpRenderFn s_origClumpRender = NULL;
static bool s_clumpHooksInstalled = false;

static const uintptr_t s_clumpRenderSites[] = {
	0x53439C, 0x5E7919, 0x67F8FA, 0x6FF9F6, 0x721520,
	0x7215A1, 0x723336, 0x733087, 0x733119
};

static RpClump *chars_clumpRenderSpan(RpClump *clump)
{
	if(!s_origClumpRender)
		return NULL;
	if(chars_lf())
		return s_origClumpRender(clump);	// P1: no span wrapper under legacyFaithful

	s_clumpSpanDepth++;
	// Claims deferred at THIS level by a previous occupant that did not drain
	// (a fault swallowed above its wrapper): release them here rather than
	// leak the pre-pin restore. A nested wrapper drains its own level only,
	// so an outer span's live deferred claims are untouched.
	chars_pedDrawAmbDrainHeld(s_clumpSpanDepth - 1);
	RpClump *ret = NULL;
	__try {
		ret = s_origClumpRender(clump);
	} __finally {
		// Deferred claims of THIS span first (every atomic of this clump
		// that held its claim for the span), then the depth/contract close
		// below. Drain before the decrement so the level index still matches.
		chars_pedDrawAmbDrainHeld(s_clumpSpanDepth - 1);
		// Decrement first: even if the close below faults, the depth stays
		// balanced and the next clump can span again.
		s_clumpSpanDepth--;
		// A span this clump opened must not outlive it - fault included.
		if(s_pedSpan.open && s_pedSpan.key == (void*)clump)
			chars_pedSpanClose();
		if(s_clumpSpanDepth == 0 && s_pedSpan.open)
			chars_pedSpanClose();
	}
	return ret;
}

static void chars_InstallClumpSpanHooks(void)
{
	if(chars_lf())
		return;	// P1: no clump-span hook installs under legacyFaithful
	if(s_clumpHooksInstalled)
		return;
	const int total = (int)(sizeof(s_clumpRenderSites)/sizeof(s_clumpRenderSites[0]));
	int installed = 0;
	// Persistent skip-log mask: retrying a zero-install pass must not repeat
	// the per-site lines every frame.
	static unsigned int s_clumpSkipLogged = 0;
	for(int i = 0; i < total; i++){
		uintptr_t site = s_clumpRenderSites[i];
		const unsigned int bit = 1u << i;
		BYTE op = *(const BYTE*)site;
		if(op != 0xE8){
			// exe drifted or another mod re-hooked: leave it, but say which
			// site was dropped so the 8/9 receipt is actionable.
			if(!(s_clumpSkipLogged & bit)){
				s_clumpSkipLogged |= bit;
				dbglog("[PedContract] clump site %d 0x%08X skipped: opcode=%02X (expected E8)",
					i, (unsigned)site, (unsigned)op);
			}
			continue;
		}
		intptr_t target = (intptr_t)site + 5 + *(int32_t*)(site + 1);
		if(target != 0x749B20){
			if(!(s_clumpSkipLogged & bit)){
				s_clumpSkipLogged |= bit;
				dbglog("[PedContract] clump site %d 0x%08X skipped: target=0x%08X (expected 0x00749B20)",
					i, (unsigned)site, (unsigned)target);
			}
			continue;
		}
		InterceptCall(&s_origClumpRender, chars_clumpRenderSpan, site);
		// Count only sites whose rel32 rewrite actually landed: InjectHook
		// refuses a site via HookVerifySite and leaves it untouched.
		intptr_t now = (intptr_t)site + 5 + *(int32_t*)(site + 1);
		if(now == (intptr_t)&chars_clumpRenderSpan){
			installed++;
		}else{
			if(!(s_clumpSkipLogged & bit)){
				s_clumpSkipLogged |= bit;
				dbglog("[PedContract] clump site %d 0x%08X skipped: rewrite refused (live target=0x%08X)",
					i, (unsigned)site, (unsigned)now);
			}
		}
	}
	// Latch only when something installed (S7: a zero-install pass used to
	// latch forever and never retry); log only when the count changes so a
	// retrying zero-install pass stays quiet after the first attempt.
	if(installed > 0)
		s_clumpHooksInstalled = true;
	static int s_clumpInstalledLogged = -1;
	if(installed != s_clumpInstalledLogged){
		s_clumpInstalledLogged = installed;
		dbglog("[PedContract] RpClumpRender span wrapper on %d/%d call sites",
			installed, total);
	}
}

static void chars_UninstallClumpSpanHooks(void)
{
	if(!s_clumpHooksInstalled)
		return;
	for(unsigned int i = 0; i < sizeof(s_clumpRenderSites)/sizeof(s_clumpRenderSites[0]); i++){
		uintptr_t site = s_clumpRenderSites[i];
		if(*(BYTE*)site != 0xE8 || !s_origClumpRender)
			continue;
		intptr_t target = (intptr_t)site + 5 + *(int32_t*)(site + 1);
		if(target == (intptr_t)&chars_clumpRenderSpan)
			InjectHook(site, s_origClumpRender);	// keeps the E8 opcode
	}
	s_clumpHooksInstalled = false;
}

void chars_InstallPedContract(void)
{
	if(chars_lf()){
		// One bounded receipt for the whole ped gate family (P1-P8).
		static bool s_lfReceiptLogged = false;
		if(!s_lfReceiptLogged){
			s_lfReceiptLogged = true;
			dbglog("[LegacyFaithful] ped gates active");
		}
		return;	// P1/P2/P5/P7: no 0x7491C0 chaining, vanilla callback stays
	}
	chars_InstallClumpSpanHooks();

	BYTE *hook = (BYTE*)0x7491C0;
	if(hook[0] != 0xE9)
		return;	// main.cpp's hook not installed yet - retry next frame
	intptr_t target = (intptr_t)hook + 5 + *(int32_t*)(hook + 1);
	if(target == (intptr_t)&chars_pedHookCb){
		s_pedHookInstalled = true;
		return;
	}
	if(target == 0 || target == (intptr_t)hook)
		return;
	// Re-validate against the live hook byte instead of trusting the latch:
	// main.cpp's callback is installed lazily and can be re-patched over us
	// (device reset, pipeline re-init), which would silently drop the ped span.
	if(s_pedHookInstalled)
		dbglog("[PedContract] 0x7491C0 re-chained: live target %p (previous %p)",
			(void*)target, (void*)s_prevDefaultCb);
	else
		dbglog("[PedContract] 0x7491C0 chained (prev=%p) - ped span owned by entities",
			(void*)target);
	s_prevDefaultCb = (CharsDefaultCbFn)target;
	InjectHook(0x7491C0, chars_pedHookCb, PATCH_JUMP);
	s_pedHookInstalled = true;
}

void chars_UninstallPedContract(void)
{
	chars_UninstallClumpSpanHooks();
	chars_pedSpanClose();
	// Shutdown: no claim (held or stray) may outlive the contract - hand
	// D3DRS_AMBIENT back before the hooks go away.
	chars_pedDrawAmbReleaseAll();
	if(!s_pedHookInstalled || !s_prevDefaultCb)
		return;
	BYTE *hook = (BYTE*)0x7491C0;
	if(hook[0] == 0xE9){
		intptr_t target = (intptr_t)hook + 5 + *(int32_t*)(hook + 1);
		if(target == (intptr_t)&chars_pedHookCb)
			InjectHook(0x7491C0, s_prevDefaultCb, PATCH_JUMP);
	}
	s_pedHookInstalled = false;
}
