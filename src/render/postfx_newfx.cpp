// =============================================================================
// postfx_newfx.cpp - new post-effect core: FX shader handles/latches (FxLoadShaders,
// FxReleasePS, FxResetShaderLatches, FxTonemapLutShader), the DOF/bloom scratch RT
// state and FxCreateRT/FxEnsure*RTs/FxRelease*RTs helpers, the fullscreen pass
// depth-state snapshot/profile (FxDepthState/FxSave/FxRestore/FxProfileFullscreenPass)
// and the FxZfuncDriftReceipt, split out of postfx.cpp.
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition is
// byte-identical to the original (header moves: struct FxShaders, FxDepthState,
// FX_MAX_BLOOM_MIPS -> postfx_internal.h). Linkage edits in this step: `static` stripped
// from s_fx, FxLoadShaders, kSunShaftsExposureDefault/Weight/TintRGB,
// g_fxDofCoCTex/Surf, g_fxDofBokehTex/Surf, g_fxDofTentTex/Surf, g_fxBloomTex/Surf,
// s_fxBloomW/H, s_fxFloatRT, s_fxBloomMips, FxSaveDepthState, FxRestoreDepthState,
// FxProfileFullscreenPass, FxCreateRT, FxEnsureDofRTs, FxEnsureBloomRTs (declared in
// postfx_internal.h); s_pfBloomMipsCreatedThisFrame de-static in postfx.cpp (same flag,
// declared in postfx_internal.h). s_fxLoadTried, FxReleasePS, s_fxDofW/H,
// FxReleaseDofRTs/FxReleaseBloomRTs, s_fxStateZfuncDriftLogs and FxZfuncDriftReceipt
// stay file-static in this TU. The RW flush extern and FxPassToRT live in postfx_fx_passes.cpp.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"	// guardedClearRTAndRestore (creation clear)
#include "postfx_internal.h"

/////
///// New post-effect passes (W4/W5/W6 lanes, ported from expIV
///// postfx_newfx.cpp) — DOF chain, LUT tonemap branch, bloom pyramid, sun
///// shafts, film grain, chromatic aberration.
/////
///// Config gates (struct Config, skygfx.h):
/////   dofEnable/dofFocusDistance/dofFocusRange/dofBokehRadius/dofMaxBlur,
/////   tonemapOperator(0-5), bloomEnable/bloomQuality(0-3)/bloomThreshold/
/////   bloomIntensity, sunShaftsEnable/sunShaftsDensity/sunShaftsDecay,
/////   grainIntensity, caIntensity.
///// Every pass: config gate first, dbglog_throttle("fx") enable log, the
///// three-layer render-state doctrine (rw cache + raw D3D9 mirror +
///// ImmediateMode/RawGeom save-restore), guardedIm2DRender for the draws.
///// Shader handles are loaded lazily/one-shot; a missing embedded shader
///// (resource lane not landed) leaves the handle NULL and every pass
///// degrades to off. Same for the scratch RTs (recreated lazily on a size
///// change and released from ReleaseDefaultPoolResources on device reset).
/////

// Shared shader loader (pipelinecommon.cpp) - same chokepoint CreateShaders
// uses for every embedded shader.
void makePS(int res, void **sh);
// Resource IDs 260-275 are reserved for the post-effect shader packs
// (resource.h/Resource.rc lane). Fall back to the reserved numerics here so
// this file compiles and binds whether or not they have landed.
#ifndef IDR_FXAA3
#define IDR_FXAA3               260
#endif
#ifndef IDR_DOF_COC
#define IDR_DOF_COC             265
#endif
#ifndef IDR_DOF_BOKEH
#define IDR_DOF_BOKEH           266
#endif
#ifndef IDR_DOF_TENT
#define IDR_DOF_TENT            267
#endif
#ifndef IDR_DOF_COMBINE
#define IDR_DOF_COMBINE         268
#endif
#ifndef IDR_TONEMAPLUT
#define IDR_TONEMAPLUT          269
#endif
#ifndef IDR_BLOOM_EXTRACT
#define IDR_BLOOM_EXTRACT       270
#endif
#ifndef IDR_BLOOM_DOWNSAMPLE
#define IDR_BLOOM_DOWNSAMPLE    271
#endif
#ifndef IDR_BLOOM_UPSAMPLE
#define IDR_BLOOM_UPSAMPLE      272
#endif
#ifndef IDR_BLOOM_COMPOSITE
#define IDR_BLOOM_COMPOSITE     273
#endif
#ifndef IDR_SUNSHAFTS
#define IDR_SUNSHAFTS           274
#endif
#ifndef IDR_GRAIN
#define IDR_GRAIN               261
#endif
#ifndef IDR_CA
#define IDR_CA                  262
#endif

FxShaders s_fx = { 0 };
static bool s_fxLoadTried = false;   // one-shot: makePS logs on every failure

void FxLoadShaders(void)
{
	if(s_fxLoadTried)
		return;
	s_fxLoadTried = true;
	makePS(IDR_DOF_COC,          &s_fx.dofCoC);
	makePS(IDR_DOF_BOKEH,        &s_fx.dofBokeh);
	makePS(IDR_DOF_TENT,         &s_fx.dofTent);
	makePS(IDR_DOF_COMBINE,      &s_fx.dofCombine);
	makePS(IDR_TONEMAPLUT,       &s_fx.tonemapLUT);
	makePS(IDR_BLOOM_EXTRACT,    &s_fx.bloomExtract);
	makePS(IDR_BLOOM_DOWNSAMPLE, &s_fx.bloomDownsample);
	makePS(IDR_BLOOM_UPSAMPLE,   &s_fx.bloomUpsample);
	makePS(IDR_BLOOM_COMPOSITE,  &s_fx.bloomComposite);
	makePS(IDR_SUNSHAFTS,        &s_fx.sunShafts);
	makePS(IDR_GRAIN,            &s_fx.grain);
	makePS(IDR_CA,              &s_fx.ca);
	makePS(IDR_FXAA3,           &s_fx.fxaa3);
	dbglog("[FX] shaders: dof=%p/%p/%p/%p lut=%p bloom=%p/%p/%p/%p shafts=%p grain=%p ca=%p fxaa=%p",
		s_fx.dofCoC, s_fx.dofBokeh, s_fx.dofTent, s_fx.dofCombine,
		s_fx.tonemapLUT, s_fx.bloomExtract, s_fx.bloomDownsample,
		s_fx.bloomUpsample, s_fx.bloomComposite,
		s_fx.sunShafts, s_fx.grain, s_fx.ca, s_fx.fxaa3);
}

// Device-Reset seam: drop every cached PS handle and the one-shot load latch
// so the next pass re-creates them through FxLoadShaders/makePS. A failed
// reload simply leaves the handle NULL and every pass hits its existing
// NULL-handle skip - fail-open, no crash.
// D3D9 shader objects are device-lifetime COM objects that survive Reset, so a
// cached handle must be Released before it is dropped: NULLing alone leaked all
// 13 IDirect3DPixelShader9 objects on every Reset.
static void FxReleasePS(void **sh)
{
	if(*sh){ ((IDirect3DPixelShader9*)*sh)->Release(); *sh = NULL; }
}

void FxResetShaderLatches(void)
{
	FxReleasePS(&s_fx.dofCoC);
	FxReleasePS(&s_fx.dofBokeh);
	FxReleasePS(&s_fx.dofTent);
	FxReleasePS(&s_fx.dofCombine);
	FxReleasePS(&s_fx.tonemapLUT);
	FxReleasePS(&s_fx.bloomExtract);
	FxReleasePS(&s_fx.bloomDownsample);
	FxReleasePS(&s_fx.bloomUpsample);
	FxReleasePS(&s_fx.bloomComposite);
	FxReleasePS(&s_fx.sunShafts);
	FxReleasePS(&s_fx.grain);
	FxReleasePS(&s_fx.ca);
	FxReleasePS(&s_fx.fxaa3);
	s_fxLoadTried = false;
}

// TonemapLUT handle for the ColourFilter_Modern tonemap branch (forward
// declared at the top of the file, consumed at the tonemap draw).
void *FxTonemapLutShader(void)
{
	FxLoadShaders();
	return s_fx.tonemapLUT;
}

// ============================================================================
// CONTRACT ASSUMPTIONS - the authoritative register layouts live in each
// shader's own file header (parallel shader lane):
//
//   DOF_CoC      s0 = scene (front buffer), s1 = depth (g_ssaoDepthTex)
//                c0 = {focusDistance, focusRange, maxBlur, 0}
//                c1 = {nearPlane, farPlane, 1/halfW, 1/halfH}
//                out.rgb = scene, out.a = CoC (0..1)
//   DOF_Bokeh    s0 = CoC half-res; c0 = {bokehRadius, 1/halfW, 1/halfH, 0}
//   DOF_Tent     s0 = bokeh half-res; c0 = {1/halfW, 1/halfH, 0, 0}
//   DOF_Combine  s0 = scene, s1 = tent half-res, s2 = CoC half-res
//                c0 = {maxBlur, 1/w, 1/h, 0}
//
//   TonemapLUT   SAME s0/s1 + c5-c8 contract as TonemapPass (the c5-c8
//                uploads and the s1 auto-exposure bind in ColourFilter_Modern
//                stay valid for the LUT pass), PLUS c9 = {operator, 0, 0, 0}
//                with operator 1-5 (ACES 1.3/2.0, AgX, Frostbite, GT7).
//
//   SunShafts    EXACT layout of the SHIPPED CONSUMER shaders/ps/SunShafts.hlsl
//                (single-source-of-truth: shader header). c0 = {sunScreenX,
//                sunScreenY, 0, 0}, c1 = {density, decay, exposure, weight},
//                c2 = {tintR, tintG, tintB, intensity}. ADDITIVE rays-only.
//                The shader self-blacks when exposure<=0 OR intensity<=0;
//                c2.x is TINT, not a sample count.
//
//   Grain        s0 = scene, c0 = {intensity, frameIndex, luminanceScale,
//                coloredGrain}
//   CA           s0 = scene, c0 = {intensity, radialFalloff, maxOffsetUV,
//                aspect}
//
//   Bloom_Extract/Downsample/Upsample/Composite: contracts from the landed
//   shader headers (see comments at each bind site below).
// ============================================================================

// SunShafts assumed defaults. Density/decay come from the sunShafts* keys;
// exposure is config-driven through config->godRaysExposure (same "brightness
// per sample" meaning, documented default 0.0034) so sunShaftsEnable is a live
// look knob instead of a permanent no-op. Only the zero-init fallback lives
// here (a dedicated sunShaftsExposure key would need skygfx.h / main.cpp / the
// debug menu - outside this file's write scope).
const float kSunShaftsExposureDefault = 0.0034f; // c1.z when config is 0
const float kSunShaftsWeight   = 1.0f;    // c1.w
const float kSunShaftsTintRGB  = 1.0f;    // c2.rgb = white

// --- Scratch render targets (D3DPOOL_DEFAULT, recreated on res change) ------
// DOF: two half-res intermediates (CoC, bokeh) + one half-res tent blur.
// Bloom: mip pyramid, mip0 = half-res, up to 6 levels.
// Float-first with A8R8G8B8 fallback (don't silently clip HDR in the
// bloom/DOF chain where the card supports float RTs).
//
// C1 HDR boundary - why nothing ELSE here is promoted to float: the postfx
// chain's source and final destination are GAME-OWNED 8-bit rasters -
// CPostEffects::pRasterFrontBuffer (game global 0xC402D8) and
// RwCameraGetRaster(Scene.camera) - so the HDR range is already clipped
// before postfx reads it. Re-creating either as A16B16G16R16F would fight the
// game's camera/front-buffer setup and the RW 3.6 D3D9 driver (which owns the
// camera texture format; format-forced camera rasters crashed the RT setter
// before). The float path therefore exists only where linear HDR values
// actually live: the DOF and bloom scratch RTs below (FxCreateRT +
// s_fxFloatRT) and the tonemap luma measure/adapt targets
// (EnsureLuminanceTargets, A16B16G16R16F). Every upstream FX pass writes into
// this scratch, so nothing is re-quantized mid-chain. The other D3D9 RTs in
// this file (pipechain ping-pong/classify, normal buffer, velocity, IBL) are
// LDR-domain colour or packed data - not HDR carriers - and stay A8R8G8B8.
IDirect3DTexture9  *g_fxDofCoCTex = NULL;    IDirect3DSurface9 *g_fxDofCoCSurf = NULL;
IDirect3DTexture9  *g_fxDofBokehTex = NULL;  IDirect3DSurface9 *g_fxDofBokehSurf = NULL;
IDirect3DTexture9  *g_fxDofTentTex = NULL;   IDirect3DSurface9 *g_fxDofTentSurf = NULL;
static int s_fxDofW = 0, s_fxDofH = 0;
IDirect3DTexture9  *g_fxBloomTex[FX_MAX_BLOOM_MIPS] = { NULL };
IDirect3DSurface9  *g_fxBloomSurf[FX_MAX_BLOOM_MIPS] = { NULL };
int s_fxBloomW[FX_MAX_BLOOM_MIPS] = { 0 }, s_fxBloomH[FX_MAX_BLOOM_MIPS] = { 0 };
bool s_fxFloatRT = true;
int s_fxBloomMips = 0;

// Depth-state snapshot for the fullscreen passes. FxProfileFullscreenPass
// forces ZENABLE=FALSE and ZFUNC=D3DCMP_ALWAYS with raw writes, but
// CPostEffects::ImmediateModeRenderStatesReStore has no ZFUNC twin (RW has no
// such state), so the ALWAYS leaked into later draws - notably the CCoronas
// window, which then stopped testing building depth. Callers snapshot here,
// run the pass, and restore through pipeL3Set (the raw-write authority) so the
// raw-write epoch stays honest.
//
// When the unified depth-state module (zstate.h) is present it owns the
// snapshot and the restore: same capture-before / restore-after shape, all
// writes through pipeL3Set with its own receipt. FxDepthState/FxSave/FxRestore
// stay as the pass-facing names so FxProfileFullscreenPass and both callers
// are unchanged. Without the header the local implementation below remains
// authoritative.
// Drift receipt for the fullscreen pass depth restore (row 22 VP-3):
// FxProfileFullscreenPass is the only L2-only writer of ZFUNC=ALWAYS. On
// restore, compare the live device ZFUNC against the captured value and log
// the transition plus whether the restore actually stuck - bounded to the
// first 8 occurrences so a persistent leak cannot flood the log.
static int s_fxStateZfuncDriftLogs = 0;
static void FxZfuncDriftReceipt(DWORD liveZfunc, DWORD savedZfunc, int restored)
{
	if(liveZfunc == savedZfunc || s_fxStateZfuncDriftLogs >= 8)
		return;
	s_fxStateZfuncDriftLogs++;
	dbglog("[FxState] zfunc=%u->%u restored=%d",
		(unsigned)liveZfunc, (unsigned)savedZfunc, restored);
}

// Scissor is NOT part of the FxDepthState snapshot, but a scissor rect left
// enabled by an earlier pass clips a fullscreen quad / Clear to that rect and
// leaves the rest of the target at its stale content. Raw save/restore (no rw
// twin exists for it in this tree). Single-slot: the two callers
// (FxPassToRT/FxFramePass) profile -> draw -> restore without nesting.
static bool  s_fxScissorSaved = false;
static bool  s_fxScissorRectSaved = false;
static DWORD s_fxScissorEnable = FALSE;
static RECT  s_fxScissorRect;

static void FxSaveAndDisableScissor(IDirect3DDevice9 *dev)
{
	s_fxScissorSaved = false;
	s_fxScissorRectSaved = false;
	if(!dev)
		return;
	// Only take ownership of a restore when this call ACTUALLY changes the
	// device. Both callers save/disable the scissor themselves around the pass
	// and restore it before FxRestoreDepthState runs; capturing an already-
	// disabled scissor here and replaying FALSE afterwards clobbered that
	// caller restore, leaving a pre-pass enabled scissor disabled for the rest
	// of the frame.
	DWORD en = FALSE;
	if(FAILED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &en)))
		return;
	if(!en)
		return;
	RECT r;
	if(SUCCEEDED(dev->GetScissorRect(&r))){
		s_fxScissorRect = r;
		s_fxScissorRectSaved = true;
	}
	s_fxScissorEnable = en;
	s_fxScissorSaved = true;
	dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
}

static void FxRestoreScissor(IDirect3DDevice9 *dev)
{
	if(!s_fxScissorSaved && !s_fxScissorRectSaved)
		return;
	if(dev && s_fxScissorRectSaved)
		dev->SetScissorRect(&s_fxScissorRect);
	if(dev && s_fxScissorSaved)
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, s_fxScissorEnable);
	s_fxScissorSaved = false;
	s_fxScissorRectSaved = false;
}

#if __has_include("zstate.h")
#include "zstate.h"

void FxSaveDepthState(FxDepthState *d)
{
	if(!d)
		return;
	// ZState_Save is a no-op under legacyFaithful (zstate.cpp W13), so seed the
	// D3D9 defaults here: FxRestoreDepthState used to read d->zfunc from an
	// uninitialised stack slot on that path (UB + garbage drift receipt).
	d->zen = (DWORD)D3DZB_TRUE;
	d->zfunc = (DWORD)D3DCMP_LESSEQUAL;
	d->zwrite = (DWORD)TRUE;
	ZState_Save(d);
}

void FxRestoreDepthState(const FxDepthState *d)
{
	IDirect3DDevice9 *dev = d3d9device;
	FxRestoreScissor(dev);
	if(!d)
		return;
	// legacyFaithful gates every ZState_* writer off (zstate.cpp W13): no
	// restore executes, so neither a live readback nor a drift receipt is
	// meaningful (the capture holds defaults, not live device values).
	if(config != NULL && config->legacyFaithful != 0)
		return;
	DWORD liveZfunc = d->zfunc;
	if(dev)
		dev->GetRenderState(D3DRS_ZFUNC, &liveZfunc);
	ZState_Restore(d, "postfx_fullscreen");
	int restored = 0;
	if(dev){
		DWORD after = d->zfunc;
		if(SUCCEEDED(dev->GetRenderState(D3DRS_ZFUNC, &after)) && after == d->zfunc)
			restored = 1;
	}
	FxZfuncDriftReceipt(liveZfunc, d->zfunc, restored);
}
#else

void FxSaveDepthState(FxDepthState *d)
{
	IDirect3DDevice9 *dev = d3d9device;
	d->zenable = (DWORD)D3DZB_TRUE;
	d->zfunc = (DWORD)D3DCMP_LESSEQUAL;
	if(!dev)
		return;
	if(FAILED(dev->GetRenderState(D3DRS_ZENABLE, &d->zenable)))
		d->zenable = (DWORD)D3DZB_TRUE;
	if(FAILED(dev->GetRenderState(D3DRS_ZFUNC, &d->zfunc)))
		d->zfunc = (DWORD)D3DCMP_LESSEQUAL;
}

void FxRestoreDepthState(const FxDepthState *d)
{
	IDirect3DDevice9 *dev = d3d9device;
	FxRestoreScissor(dev);
	if(!dev || !d)
		return;
	// Receipt compares the live device against the snapshot BEFORE the
	// restore, so it only fires when this pass actually leaked something.
	DWORD liveZ = d->zenable, liveF = d->zfunc;
	dev->GetRenderState(D3DRS_ZENABLE, &liveZ);
	dev->GetRenderState(D3DRS_ZFUNC, &liveF);
	pipeL3Set(D3DRS_ZENABLE, d->zenable);
	pipeL3Set(D3DRS_ZFUNC, d->zfunc);
	DWORD afterF = d->zfunc;
	const int restored = (SUCCEEDED(dev->GetRenderState(D3DRS_ZFUNC, &afterF)) && afterF == d->zfunc) ? 1 : 0;
	if((liveZ != d->zenable || liveF != d->zfunc) && dbglog_throttle("fx_depth_restore"))
		dbglog("[FxDepth] restored zen=%u zf=%u (was %u/%u)",
			(unsigned)d->zenable, (unsigned)d->zfunc, (unsigned)liveZ, (unsigned)liveF);
	FxZfuncDriftReceipt(liveF, d->zfunc, restored);
}
#endif

// Local stand-in for the expIV statecontract SP_FullscreenPass profile
// (statecontract.cpp: alpha-blend off ONE/ZERO, z off/always, no cull, fog
// off). Our tree has no statecontract module; this applies the same states
// through the RW cache plus the raw D3D9 layer the passes already use. The
// caller owns the depth restore: FxDepthState out, FxRestoreDepthState after
// the draw (z off/always is kept for the draw only).
void FxProfileFullscreenPass(FxDepthState *saved)
{
	FxSaveDepthState(saved);
	// A stale enabled scissor rect would clip the fullscreen quad to that
	// rect (the rest of the camera raster keeps pre-pass content). Disable it
	// for the pass and restore it in FxRestoreDepthState.
	FxSaveAndDisableScissor(d3d9device);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLNONE);
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
	RwD3D9SetRenderState(D3DRS_ZENABLE, FALSE);
	RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	// ZFUNC is owned by the depth-state module: write it through the same
	// L3 writer (pipeL3Set) that FxRestoreDepthState/ZState_Restore uses.
	// An L2-only raw write here left the RW driver cache stuck at ALWAYS
	// after the L3 restore.
	pipeL3Set(D3DRS_ZFUNC, (DWORD)D3DCMP_ALWAYS);
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	RwD3D9SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
	RwD3D9SetRenderState(D3DRS_FOGENABLE, FALSE);
}

bool FxCreateRT(IDirect3DTexture9 **tex, IDirect3DSurface9 **surf, int w, int h, const char *tag)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !tex || !surf || w < 1 || h < 1)
		return false;
	if(*tex && *surf)
		return true;
	// Address-space guard (same table as guardedCreateRTTexture): every
	// target built here is DOF/bloom scratch, i.e. optional quality.
	if(!FxTargetAllowed(tag))
		return false;
	if(*tex){ (*tex)->Release(); *tex = NULL; }
	if(*surf){ (*surf)->Release(); *surf = NULL; }

	HRESULT hr = dev->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET,
		s_fxFloatRT ? D3DFMT_A16B16G16R16F : D3DFMT_A8R8G8B8,
		D3DPOOL_DEFAULT, tex, NULL);
	if(FAILED(hr) && s_fxFloatRT){
		// D3D9 contract leaves *tex NULL on failure, but never trust an output
		// slot on a failure path with a scratch RT: releasing a stale non-NULL
		// handle here prevents the fallback create below from orphaning it.
		if(*tex){ (*tex)->Release(); *tex = NULL; }
		s_fxFloatRT = false;
		dbglog("[FX] %s: float RT unsupported (hr=0x%08X), falling back to A8R8G8B8",
			tag, (unsigned)hr);
		hr = dev->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
			D3DPOOL_DEFAULT, tex, NULL);
	}
	if(FAILED(hr) || !*tex){
		dbglog("[FX] %s: RT create FAILED %dx%d hr=0x%08X", tag, w, h, (unsigned)hr);
		if(*tex){ (*tex)->Release(); *tex = NULL; }
		if(*surf){ (*surf)->Release(); *surf = NULL; }
		return false;
	}
	if(FAILED((*tex)->GetSurfaceLevel(0, surf)) || !*surf){
		dbglog("[FX] %s: GetSurfaceLevel FAILED %dx%d", tag, w, h);
		// A failed GetSurfaceLevel can leave the out slot undefined; releasing a
		// non-NULL value before clearing it is the only leak-safe order.
		if(*surf){ (*surf)->Release(); *surf = NULL; }
		(*tex)->Release();
		*tex = NULL;
		return false;
	}
	// D3D9 leaves a newly created DEFAULT-pool RT texture's content UNDEFINED
	// (commonly stale driver memory / white or NaN FP16). Clear it to opaque
	// black at creation so a pass that skips/faults its write can never feed
	// undefined data (bloom/DOF composite, readback probes) downstream.
	// Bounded receipt: one [PostFxLife] line per creation (creation is rare).
	guardedClearRTAndRestore(dev, *surf, w, h, 0xFF000000, tag);
	dbglog("[FX][res] %s created %dx%d %s | [PostFxLife] clear=0xFF000000 hidef=%d",
		tag, w, h, s_fxFloatRT ? "A16B16G16R16F" : "A8R8G8B8", s_fxFloatRT ? 1 : 0);
	return true;
}

static void FxReleaseDofRTs(void)
{
	if(g_fxDofCoCTex){ g_fxDofCoCTex->Release(); g_fxDofCoCTex = NULL; }
	if(g_fxDofCoCSurf){ g_fxDofCoCSurf->Release(); g_fxDofCoCSurf = NULL; }
	if(g_fxDofBokehTex){ g_fxDofBokehTex->Release(); g_fxDofBokehTex = NULL; }
	if(g_fxDofBokehSurf){ g_fxDofBokehSurf->Release(); g_fxDofBokehSurf = NULL; }
	if(g_fxDofTentTex){ g_fxDofTentTex->Release(); g_fxDofTentTex = NULL; }
	if(g_fxDofTentSurf){ g_fxDofTentSurf->Release(); g_fxDofTentSurf = NULL; }
	s_fxDofW = 0;
	s_fxDofH = 0;
}

static void FxReleaseBloomRTs(void)
{
	for(int i = 0; i < FX_MAX_BLOOM_MIPS; i++){
		if(g_fxBloomTex[i]){ g_fxBloomTex[i]->Release(); g_fxBloomTex[i] = NULL; }
		if(g_fxBloomSurf[i]){ g_fxBloomSurf[i]->Release(); g_fxBloomSurf[i] = NULL; }
		s_fxBloomW[i] = 0;
		s_fxBloomH[i] = 0;
	}
	s_fxBloomMips = 0;
}

// Released from ReleaseDefaultPoolResources (device reset / shutdown).
void ReleaseFxScratchResources(void)
{
	FxReleaseDofRTs();
	FxReleaseBloomRTs();
}

bool FxEnsureDofRTs(int hw, int hh)
{
	if(g_fxDofCoCTex && g_fxDofCoCSurf && g_fxDofBokehTex && g_fxDofBokehSurf &&
	   g_fxDofTentTex && g_fxDofTentSurf &&
	   s_fxDofW == hw && s_fxDofH == hh)
		return true;
	FxReleaseDofRTs();
	if(!FxCreateRT(&g_fxDofCoCTex, &g_fxDofCoCSurf, hw, hh, "dof_coc")) return false;
	if(!FxCreateRT(&g_fxDofBokehTex, &g_fxDofBokehSurf, hw, hh, "dof_bokeh")){ FxReleaseDofRTs(); return false; }
	if(!FxCreateRT(&g_fxDofTentTex, &g_fxDofTentSurf, hw, hh, "dof_tent")){ FxReleaseDofRTs(); return false; }
	s_fxDofW = hw;
	s_fxDofH = hh;
	return true;
}

bool FxEnsureBloomRTs(int hw, int hh, int mips)
{
	// Clamp to the table size: the mip loops below index g_fxBloomTex[i].
	if(mips < 1)
		mips = 1;
	if(mips > FX_MAX_BLOOM_MIPS)
		mips = FX_MAX_BLOOM_MIPS;
	bool ok = (s_fxBloomMips == mips);
	for(int i = 0; ok && i < mips; i++){
		int mw = max(1, hw >> i), mh = max(1, hh >> i);
		if(!g_fxBloomTex[i] || !g_fxBloomSurf[i] || s_fxBloomW[i] != mw || s_fxBloomH[i] != mh)
			ok = false;
	}
	if(ok)
		return true;
	FxReleaseBloomRTs();
	for(int i = 0; i < mips; i++){
		int mw = max(1, hw >> i), mh = max(1, hh >> i);
		if(!FxCreateRT(&g_fxBloomTex[i], &g_fxBloomSurf[i], mw, mh, "bloom_mip")){
			FxReleaseBloomRTs();
			return false;
		}
		s_fxBloomW[i] = mw;
		s_fxBloomH[i] = mh;
	}
	s_fxBloomMips = mips;
	s_pfBloomMipsCreatedThisFrame = true;   // [WhiteFrame] bloomMipsCreated flag
	return true;
}
