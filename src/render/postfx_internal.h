#pragma once
// =============================================================================
// postfx_internal.h - seam header for the role TUs split out of postfx.cpp.
//
// Split notes (pure code move out of postfx.cpp - no behaviour change):
//   * Only linkage changed: the declarations of symbols owned by a role TU sit
//     in the block labelled with that owner. postfx.cpp keeps every unmoved
//     system and its call sites unchanged.
//   * postfx.h stays the public boundary (main_internal.h, buildingPipe.cpp,
//     depthPrepass.cpp, pipeline_ibl.cpp, mirrorPass.cpp, water_shared.h).
//   * No logic, constants, call order, render-state writes or defaults moved.
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"

// F1-F19 legacyFaithful gate predicate (docs/reports/legacy-faithful-plan.md
// §2.2; postfx-legacy-gates-design.md §0-§1). Reads the effective config only:
// legacyFaithful=0 makes every gate a no-op (byte-identical default path).
// First time any gate fires, emits one bounded receipt.
static inline bool postfx_lf(void)
{
	if(!(config && config->legacyFaithful != 0))
		return false;
	static bool s_pfLfReceipted = false;
	if(!s_pfLfReceipted){
		s_pfLfReceipted = true;
		dbglog("[LegacyFaithful] postfx gates active");
	}
	return true;
}

// ---- seam: postfx_state.cpp ------------------------------------------------
// (definitions live in postfx_state.cpp)
// View/proj matrices (defined in pipelinecommon.cpp, no header extern)
extern D3DMATRIX &_RwD3D9D3D9ViewTransform;
extern D3DMATRIX &_RwD3D9D3D9ProjTransform;

// New post-effect passes (defined in the FX section below ColourFilter_PC):
// the LUT tonemap handle is consumed by ColourFilter_Modern's tonemap draw,
// which sits earlier in this file.
void *FxTonemapLutShader(void);
void DrawNormalBufferToTexture(void);
void DrawPipeChain(void);

bool IsGameInMenuOrPaused();
// Deterministic sticky cutscene visual gate (intro-flash fix,
// docs/reports/intro-flash-exec-postfx.md) - ONE source of truth for "the
// cutscene postfx policy is engaged". The raw CCutsceneMgr__ms_running goes
// false for one frame (measured >=0.39 s window) at cutscene subscene
// boundaries (prolog1->prolog3 area 14->0), which used to open the whole
// gameplay postfx set (SSAO/Bloom/IVGrade/MB/HeightFog/WfStage) for those
// frames. PostFxCutsceneActive() latches on the raw flag and holds ~750 ms
// wall-clock past the last raw-true frame (frame-time based hysteresis;
// clear = cutscene truly ended). The query is idempotent (lazy wall-clock
// refresh), so call order between passes can never matter and multiple
// calls per frame cannot drain the hold early. IsGameInMenuOrPaused() uses
// this latch for its cutscene term; menu/pause terms are unchanged.
bool PostFxCutsceneActive(void);
// Once-per-frame refresh point + bounded edge receipts ([CutsceneGate] on
// engage/hold/release). Call at ColourFilter_switch entry. PostFxCutsceneActive
// does not log; all gate receipts come from here.
void PostFxCutsceneGateUpdate(void);
extern int overrideColorMod;
extern int overrideAlphaMod;
extern void *overrideIm2dPixelShader;
void Im2DColorModulationHook(RwUInt32 stage, RwUInt32 type, RwUInt32 value);
void Im2DAlphaModulationHook(RwUInt32 stage, RwUInt32 type, RwUInt32 value);
void Im2dSetPixelShader_hook(void*);


// ---- seam: postfx_guard.cpp ------------------------------------------------
// (definitions live in postfx_guard.cpp)
struct FxAddrSpace {
	unsigned usedK;        // address space not free (committed + reserved), KiB
	unsigned freeK;        // MEM_FREE bytes, KiB
	unsigned largestFreeK; // largest single MEM_FREE region, KiB
	unsigned regions;      // MEM_FREE regions seen
	bool     valid;        // walk produced at least one free region
};
struct CameraScope {
	RwCamera *cam;
	RwRaster *prevRas;
	bool active;
	bool swapped;
	const char *phase;
};

const FxAddrSpace *FxAddrSpaceFrame(void);
bool FxAddrSpaceLow(const FxAddrSpace *as);
void FxAddrSpaceSkipReceipt(const char *tag, const FxAddrSpace *as);
bool FxTargetAllowed(const char *tag);
RwRaster *guardedCreateCameraTexture(int w, int h, int depth, const char *phase);
bool guardedCameraSwap(RwCamera *cam, RwRaster *newRas, RwRaster *prevRas, const char *phase);
void cameraScopeInit(CameraScope *s, const char *phase);
void cameraScopeSuspend(CameraScope *s, RwCamera *cam, const char *phase);
bool cameraScopeBind(CameraScope *s, RwRaster *newRas);
bool cameraScopeBegin(CameraScope *s, RwCamera *cam, RwRaster *newRas, const char *phase);
void cameraScopeEnd(CameraScope *s);
void FxAssertRTSize(IDirect3DSurface9 *surf, int w, int h, const char *tag);

// ---- seam: postfx_utils.cpp ------------------------------------------------
// (definitions live in postfx_utils.cpp)
void TrackRaster(RwRaster *ras);
void UntrackRaster(RwRaster *ras);
void ReleaseTexOwnedRaster(RwTexture **tex, RwRaster **ras);
bool RasterEnsureSurfaceReady(RwRaster *ras, const char *tag);
void CaptureScreenSize(RwRaster *camRas);
void quadSetXY(RwIm2DVertex *verts, float x0, float y0, float x1, float y1);
void quadSetUV(RwIm2DVertex *verts, float u0, float v0, float u1, float v1);
// ---- seam: postfx_colorcycle.cpp -------------------------------------------
// (types moved verbatim from postfx.cpp; definitions live in postfx_colorcycle.cpp)
// Mobile stuff
struct Grade
{
	float r, g, b, a;
};
#define NUMHOURS 8
#define NUMWEATHERS 23
#define EXTRASTART 21

struct GradeColorset
{
	Grade red;
	Grade green;
	Grade blue;

	GradeColorset(void) {}
	GradeColorset(int h, int w);
	void Interpolate(GradeColorset *a, GradeColorset *b, float fa, float fb);
};


struct Colorcycle
{
	static bool initialised;
	static Grade redGrade[24][NUMWEATHERS];
	static Grade greenGrade[24][NUMWEATHERS];
	static Grade blueGrade[24][NUMWEATHERS];

	static void Initialise(void);
	static void Update(GradeColorset *colorset);
};

// ---- seam: postfx_frontbuffer.cpp ------------------------------------------
// (definitions live in postfx_frontbuffer.cpp)
void UFB_BeginWindow(void);
void UFB_EndWindow(void);
// UFB_MarkCameraDirty stays declared in postfx_temporal.h (definition moved to
// postfx_frontbuffer.cpp; linkage unchanged, still external).

// ---- seam: postfx_luminance.cpp --------------------------------------------
// (definitions live in postfx_luminance.cpp)
// residue-owned verts consumed by the luma pass:
extern RwIm2DVertex *colorfilterVerts;
extern RwImVertexIndex *colorfilterIndices;
extern bool s_tonemapIdentityGrade;
extern const bool kAdaptDtNormalized;
int AdaptDirection(float exposureEstimate);
float HystereticAdaptSpeed(float adaptSpeed, float exposureEstimate);
float FxFrameDtSeconds(void);
float DtNormalizedAdaptSpeed(float adaptSpeed, float exposureEstimate, float dtSec);
// CE 3.8.6: compute eye+range adaptation factors (1-exp(-rate*dt)).
// eyeRate defaults to 1.0/s, rangeRate 4.0/s at adaptSpeed=0.12 (config default).
void ComputeCEAdaptSpeeds(float adaptSpeed, float exposureEstimate, float dtSec,
                          float *outEye, float *outRange);
bool RenderLumaPass(IDirect3DSurface9 *dst, int w, int h,
                    void *ps, RwRaster *sceneRaster, IDirect3DTexture9 *tex0,
                    RwIm2DVertex *verts);
// CE-style eye adaptation: returns adapted 1x1 luminance texture (R=luminance, A=range).
// eyeSpeed/rangeSpeed are dt-normalized factors in [0,1] (1-exp(-rate*dt)).
IDirect3DTexture9 *RunFrameExposure(float eyeSpeed, float rangeSpeed);
// luma targets (released by ReleaseLuminanceTargets; receipt in postfx.cpp)
extern IDirect3DTexture9 *g_lumaMeasTex;
extern IDirect3DSurface9 *g_lumaMeasSurf;
extern IDirect3DTexture9 *g_lumaAdaptTexA;
extern IDirect3DSurface9 *g_lumaAdaptSurfA;
extern IDirect3DTexture9 *g_lumaAdaptTexB;
extern IDirect3DSurface9 *g_lumaAdaptSurfB;

// ---- seam: postfx_ivgrade.cpp ----------------------------------------------
// (definitions live in postfx_ivgrade.cpp; data-only TU: bytecode + state)
extern const BYTE g_ivGradePSBytes[];
extern void *s_ivGradePS;
extern bool s_ivGradePSFailed;
extern RwRaster *s_ivGradeRas;
extern int s_ivGradeW, s_ivGradeH;

// ---- seam: postfx_newfx.cpp ------------------------------------------------
// (types/defines moved verbatim from postfx.cpp; definitions live in postfx_newfx.cpp)
struct FxShaders {
	void *dofCoC, *dofBokeh, *dofTent, *dofCombine;
	void *tonemapLUT;
	void *bloomExtract, *bloomDownsample, *bloomUpsample, *bloomComposite;
	void *sunShafts, *grain, *ca;
	void *fxaa3;
};
#if __has_include("zstate.h")
#include "zstate.h"
typedef ZState FxDepthState;
#else
struct FxDepthState {
	DWORD zenable;
	DWORD zfunc;
};
#endif
#define FX_MAX_BLOOM_MIPS 6

void FxLoadShaders(void);
bool FxCreateRT(IDirect3DTexture9 **tex, IDirect3DSurface9 **surf, int w, int h, const char *tag);
bool FxEnsureDofRTs(int hw, int hh);
bool FxEnsureBloomRTs(int hw, int hh, int mips);
void FxSaveDepthState(FxDepthState *d);
void FxRestoreDepthState(const FxDepthState *d);
void FxProfileFullscreenPass(FxDepthState *saved);
extern FxShaders s_fx;
extern const float kSunShaftsExposureDefault;
extern const float kSunShaftsWeight;
extern const float kSunShaftsTintRGB;
extern IDirect3DTexture9 *g_fxDofCoCTex;
extern IDirect3DSurface9 *g_fxDofCoCSurf;
extern IDirect3DTexture9 *g_fxDofBokehTex;
extern IDirect3DSurface9 *g_fxDofBokehSurf;
extern IDirect3DTexture9 *g_fxDofTentTex;
extern IDirect3DSurface9 *g_fxDofTentSurf;
extern IDirect3DTexture9 *g_fxBloomTex[FX_MAX_BLOOM_MIPS];
extern IDirect3DSurface9 *g_fxBloomSurf[FX_MAX_BLOOM_MIPS];
extern int s_fxBloomW[FX_MAX_BLOOM_MIPS], s_fxBloomH[FX_MAX_BLOOM_MIPS];
extern bool s_fxFloatRT;
extern int s_fxBloomMips;
// residue-owned [WhiteFrame] flag (postfx_wfreceipt owner) written by FxEnsureBloomRTs:
extern bool s_pfBloomMipsCreatedThisFrame;

// ---- seam: postfx_fx_helpers.cpp -------------------------------------------
// (definitions live in postfx_fx_helpers.cpp)
// White-frame histogram grid, moved verbatim from postfx.cpp (shared with the
// postfx_wfreceipt step):
#define FX_PFW_WF_GRID 64
#define FX_PFW_WF_BINS 64

bool FxPostSurfaceMax(IDirect3DSurface9 *src, float *outMax);
float FxPostBloomMipMax(void);
bool FxGetSunScreenPos(float *outX, float *outY);

// ---- seam: postfx_wfreceipt.cpp --------------------------------------------
// (type moved verbatim from postfx.cpp; definitions live in postfx_wfreceipt.cpp)
struct FxPostWfSample {
	float p99;      // brightest-1% percentile (bin centre); 1.0 = unsampled
	float mean;
	float clipPct;  // share of samples in the top bin
	bool  valid;
};
extern FxPostWfSample s_pfWfEntry;
extern FxPostWfSample s_pfWfTonemapIn;
extern bool s_pfWfDueThisFrame;
void FxPostWfSampleRT0(FxPostWfSample *out);
bool FxPostEntryFrameIsWhite(void);
void FxPostWfTonemapInputSample(void);
void FxPostWfReceiptExit(void);
void FxPostBloomInfoReceipt(void);
// Per-stage whiteout bisect receipts ([WfStage]): arm/one-shot "armed" line,
// per-stage RT0 samples taken only on wfDue frames, emitted only when the exit
// sample looks white (p99>0.98 || mean>0.25), max 16 stage lines per session
// plus dbglog_throttle("wfstage").
#define FX_PFW_WF_STAGE_MAX 16
#define FX_PFW_WF_STAGE_SLOTS 12
void FxPostWfStageArm(void);
void FxPostWfStageSample(const char *stage);

// ---- seam: postfx_radiosity_vcs.cpp ---------------------------------------
// (definitions live in postfx_radiosity_vcs.cpp)
void ReleaseVCSRadiosityResources(void);
extern RwRaster *vcs_radiosity_target1, *vcs_radiosity_target2;
extern bool s_vcsRadPendingInit;
extern RwRaster *lastFrameBuffer;
extern int s_blurVCS_lastWidth, s_blurVCS_lastHeight;
extern int s_blurVCS_justInitialized;
extern RwRGBA vcsblurrgb;

// ---- seam: postfx_radiosity.cpp --------------------------------------------
// (definitions live in postfx_radiosity.cpp)
extern RwRaster *s_radiosityShaderWorkBuffer;
extern RwRaster *s_radiosityWorkBuffer;
// AO gate (Step 1): the SSAO output raster is defined further down (SSAO
// region, :6582), after the radiosity dispatch. A second namespace-scope
// `static RwRaster *` declaration would be a redefinition, so the gate
// reaches it through this accessor (defined next to the raster).
RwRaster *RadiositySSAOOutputRaster(void);

// ---- seam: postfx_radiosity_body.cpp ----------------------------------------
// (definitions live in postfx_radiosity_body.cpp)
void RadiosityBody(int intensityLimit, int filterPasses, int renderPasses, int intensity);

// ---- seam: postfx_ivgrade_draw.cpp -----------------------------------------
// (definitions live in postfx_ivgrade_draw.cpp)
void *EnsureIVGradePS(void);
void DrawIVGrade(int colorFilter);

// ---- seam: postfx_colourfilter.cpp -----------------------------------------
// (definitions live in postfx_colourfilter.cpp)
extern uint R;
void vrinit(uint x);
void vradvance(void);
uint vrget(void);
uint vrnext(void);

// ---- seam: postfx_colourfilter_modern.cpp ----------------------------------
// (definitions live in postfx_colourfilter_modern.cpp)
// CPostEffects::ColourFilter_Modern is declared in skygfx.h; the TU only
// consumes symbols already declared above, so it exports no new seam symbol.

// ---- seam: postfx_colourfilter_dispatch.cpp -------------------------------
// (types moved verbatim from postfx.cpp; definitions live in
//  postfx_colourfilter_dispatch.cpp)
struct ColourFilterCtx {
	RwRGBA rgb1;    // timecycle-converted pair (alpha halved on PC timecyc)
	RwRGBA rgb2;
	RwRGBA rgb1pc;  // always PS2->PC converted pair
	RwRGBA rgb2pc;
};

struct ColourFilterDesc {
	int id;
	const char *name;
	const char *psName;
	void (*pass)(const ColourFilterCtx &ctx);
};

// residue-owned III trail shader consumed by cfPassIII:
extern void *iiiTrailsPS;
extern const size_t s_colourFilterDescCount;
void cfPassVanillaPC(const ColourFilterCtx &ctx);
const ColourFilterDesc *FindColourFilterDesc(int id);
bool ColourFilterDescTableOK(void);

// ---- seam: postfx_fx_passes.cpp --------------------------------------------
// (definitions live in postfx_fx_passes.cpp; DrawSunShafts/DrawDOF are declared
//  in postfx.h)
extern void _rwD3D9RenderStateFlushCache(void);
void FxPassToRT(IDirect3DSurface9 *dst, int w, int h, void *ps,
                RwRaster *srcRas, IDirect3DTexture9 *src0,
                IDirect3DTexture9 *src1, bool additive, const char *tag);
void FxFramePass(void *ps, IDirect3DTexture9 *src1, IDirect3DTexture9 *src2,
                 bool additive, const char *tag);

// ---- seam: postfx_fx_post.cpp ----------------------------------------------
// (definitions live in postfx_fx_post.cpp; DrawBloom/DrawChromaticAberration/
//  DrawFilmGrain are declared in postfx.h)
void DrawFXAA3(void);

// ---- seam: postfx_depth.cpp ------------------------------------------------
// SINGLE OWNER of depth-source state (2026-12-26 dedupe). postfx_depth.cpp
// owns: the alias pair (g_ssaoDepthTex/g_ssaoDepthSurf) + ownership flag and
// generation (s_ssaoDepthAliased/s_ssaoDepthGen), the depth-source
// classification (PostFX_DepthSource/PostFX_SelectDepthSource), the s2
// far-plane fallback (GetDepthFallbackTex, declared in postfx_temporal.h) and
// the depth copy helper (PostFX_CopyDepthToTexture, declared in postfx.h).
// depthPrepass.cpp is the only live PRODUCER: it publishes through
// SSAO_PublishDepthAlias and owns the surface while published. The DepthHook_*
// API (depthhook.h) is a forwarding layer over the state below - no INTZ
// resource exists while the depth hook is removed.
//
// Depth-source contract = Water_Parallax c8.z (water_upload.cpp:242):
//   0 = none  - no depth
//   1 = intz  - full-res INTZ window-z, FULL scene coverage
//   2 = prepass - quarter-res prepass alias, PARTIAL coverage (clear = far)
// (Definitions live in postfx_depth.cpp; RadiositySSAOOutputRaster is
// declared in the postfx_radiosity.cpp seam above, GetDepthFallbackTex and
// RefreshSSAODepthAlias in postfx_temporal.h, PostFX_CopyDepthToTexture in
// postfx.h)
#define POSTFX_DEPTH_SRC_NONE    0
#define POSTFX_DEPTH_SRC_INTZ    1
#define POSTFX_DEPTH_SRC_PREPASS 2
// THE one depth-source selection rule (complete-pair, INTZ-first, prepass
// fallback - same rule as WaterClassifyDepthSrc): returns a
// POSTFX_DEPTH_SRC_* value; out params (either may be NULL) receive the
// selected pair or NULLs.
int PostFX_SelectDepthSource(IDirect3DTexture9 **outTex, IDirect3DSurface9 **outSurf);
// Classification of the live source: PostFX_SelectDepthSource(NULL, NULL).
int PostFX_DepthSource(void);
// Generation of the borrowed alias (0 unless an INTZ pair is aliased; always
// 0 while the depth hook is removed). Forwarded to by
// DepthHook_IntzGeneration().
unsigned PostFX_DepthAliasGeneration(void);
extern IDirect3DTexture9 *g_ssaoDepthTex;
extern IDirect3DSurface9 *g_ssaoDepthSurf;
extern IDirect3DTexture9 *g_ssaoNoiseTex;
// Legacy ownership flag/generation of the alias pair. Kept external because
// out-of-scope TUs still write them (postfx.cpp reset path
// ReleaseDefaultPoolResources, postfx_ssao.cpp InitSSAOResources); new code
// must go through SSAO_PublishDepthAlias / PostFX_SelectDepthSource instead.
extern bool s_ssaoDepthAliased;
extern unsigned s_ssaoDepthGen;
// Legacy INTZ-recreate callback (registered inertly at postfx_ssao.cpp:48;
// never fired - kept exported for that call site). Body clears the alias.
void OnIntzRecreated(unsigned);
void SSAO_PublishDepthAlias(IDirect3DTexture9 *tex, IDirect3DSurface9 *surf);
extern RwRaster *g_ssaoOutputRaster;

// ---- seam: postfx_ssao.cpp -------------------------------------------------
// (definitions live in postfx_ssao.cpp)
void InitSSAOResources(void);
void InitSSAOOverhaulResources(void);
void ReleaseSSAOOverhaulResources(void);
void SSAOEnsureSpanTargetInited(RwRaster **cache, RwRaster *ras, const char *tag);
bool ValidateSSAOOutput(IDirect3DSurface9 *aoRT);
// SSAO-overhaul shared state (definitions stay in postfx.cpp residue until
// the postfx_ssao_overhaul.cpp step; extern'd now so both TUs can link).
extern RwRaster *g_ssaoQuarterRaster[2];
extern RwTexture *g_ssaoQuarterTexRW[2];
extern RwRaster *g_ssaoBlurTempRaster;
extern RwTexture *g_ssaoBlurTempTexRW;
extern bool g_ssaoHistoryValid;
extern int g_ssaoQuarterW, g_ssaoQuarterH;
extern RwRaster *s_ssaoInitedBlurRas;
extern RwRaster *s_ssaoInitedOutRas;

// ---- seam: postfx_ssao_overhaul.cpp ----------------------------------------
// (definitions live in postfx_ssao_overhaul.cpp)
void DrawSSAO_Overhaul(void);
extern int g_ssaoFrameIndex;
// Same-frame SSAO output validity (intro-flash fix): true ONLY between a
// validated DrawSSAO_Overhaul composite (aoOk) and the next entry
// invalidation (ColourFilter_switch entry / DrawSSAO_Overhaul entry).
// Radiosity's AO gate must consume RadiositySSAOOutputRaster() only while
// this is true: that accessor returns the last raster UNCONDITIONALLY, and
// it goes stale whenever SSAO is skipped that frame (sticky cutscene/menu
// gate, disabled, or failed content validation).
extern bool g_ssaoOutputFrameValid;
// ---- seam: postfx_smaa.cpp ------------------------------------------------
// (definitions live in postfx_smaa.cpp; ReleaseSMAAStaticResources is
//  declared in skygfx.h)
extern RwRaster *g_smaaEdgeRaster;
extern RwRaster *g_smaaBlendRaster;
extern RwRaster *g_smaaPrevFrameRaster;
extern RwRaster *g_smaaSceneRaster;
extern int g_smaaRtWidth, g_smaaRtHeight;
extern RwTexture *g_smaaBlendTexRW;
extern RwTexture *g_smaaPrevFrameTexRW;
extern bool s_smaaRastersInitialized;
extern bool s_smaaPendingInit;
extern bool s_smaaBroken;
extern int s_smaaInitFailStreak;
extern const int kSmaaInitMaxAttempts;
extern DWORD s_smaaRawGeom[9];
extern bool s_smaaRawGeomSaved;
extern bool g_smaaHistoryValid;
extern RwCamera *s_smaaInitCam;
extern RwRaster *s_smaaInitZRas;
extern int s_smaaInitZRasW, s_smaaInitZRasH;
extern IDirect3DTexture9 *g_smaaAreaTex;
extern IDirect3DTexture9 *g_smaaSearchTex;
bool SmaaGetTrustedScreenSize(int *w, int *h);
bool CheckDeviceState(void);
void smaaRestoreRawGeom(void);
void GenerateSMAAAreaTex(IDirect3DDevice9 *dev, IDirect3DTexture9 **outTex);
void GenerateSMAASearchTex(IDirect3DDevice9 *dev, IDirect3DTexture9 **outTex);
bool DrawSMAA_EdgeDetect(float smaaThreshold, float cameraMovement, const float screenParams[4],
                         RwIm2DVertex *verts);
bool SMAA_DrawPass(IDirect3DPixelShader9 *shader, RwIm2DVertex *verts);
void smaaGuardBail(IDirect3DDevice9 *dev, RwRaster *drawBuffer, const D3DVIEWPORT9 *vp);
RwTexture *smaaTexCreate(RwRaster *ras, const char *phase, bool *faulted);
// ---- seam: postfx_smaa_init.cpp --------------------------------------------
// (definitions live in postfx_smaa_init.cpp; SMAATryInitRasters is declared in
//  skygfx.h; SmaaInitNoteFailure stays file-static)
// ---- seam: postfx_smaa_pass.cpp --------------------------------------------
// (definitions live in postfx_smaa_pass.cpp; CPostEffects::DrawSMAA is
//  declared in skygfx.h; the TU exports no new seam symbol - it only consumes
//  the postfx_smaa.cpp seam above and the shared postfx plumbing)

// ---- seam: postfx_ibl.cpp --------------------------------------------------
// (definitions live in postfx_ibl.cpp; RenderIBLBuffer is declared in
//  skygfx.h; GetIBLTexture stays file-static)
extern IDirect3DTexture9 *g_iblTex;
extern IDirect3DSurface9 *g_iblSurf;

// ---- seam: postfx_normal.cpp -----------------------------------------------
// (definitions live in postfx_normal.cpp)
extern IDirect3DSurface9 *g_normalBufferSurf;
extern int s_normalBufW, s_normalBufH;
// residue-owned flag read by PipeChain_ConsumerReady in postfx.cpp:
extern bool g_normalBufferHasContent;
// pipe-chain handles consumed by NormalBufferHasConsumer (residue externs
// stay in postfx.cpp for the pipechain block):
extern void *PipeChainShader;
extern void *PipeChain_OutputShader;
IDirect3DTexture9 *GetNormalBufferTexture(void);
bool NormalBufferHasConsumer(void);

// ---- seam: postfx_pipechain.cpp -------------------------------------------
// (definitions live in postfx_pipechain.cpp; PipeChainShader and
//  PipeChain_OutputShader are declared in the postfx_normal.cpp seam above)
// ResetRelCounts moved verbatim from postfx.cpp (read by
// ReleasePipeChainClassifyResources here and by ReleaseDefaultPoolResources
// in the residue):
struct ResetRelCounts {
	int smaa, ibl, normal, pipe, luma, ssao, fx, misc, vel;
};
extern ResetRelCounts s_resetRel;
extern IDirect3DTexture9 *g_pipeChainTexA;
extern IDirect3DSurface9 *g_pipeChainSurfA;
extern IDirect3DTexture9 *g_pipeChainTexB;
extern IDirect3DSurface9 *g_pipeChainSurfB;
extern IDirect3DTexture9 *g_pipeChainClassifyTex;
extern IDirect3DSurface9 *g_pipeChainClassifySurf;
extern int s_classifyBegins;
extern double s_classifyPerfMs;
extern int s_classifyPerfCount;
extern void *PipeChain_InputShader;
extern void *PipeChain_MidAShader;
extern void *PipeChain_MidBShader;
extern void *PipeChain_ClassifyShader;
void ReleasePipeChainClassifyResources(void);
IDirect3DTexture9 *GetPipeChainTexture(int idx);
IDirect3DTexture9 *GetPipeChainNoPackTex(void);
IDirect3DSurface9 *GetPipeChainClassifySurf(void);
bool PipeChain_ConsumerReady(void);
bool PipeChain_ClassifyBegin(float surfaceType, float gloss, float spec, float metal);
void PipeChain_ClassifyEnd(void);

// ---- seam: postfx_pipechain_pass.cpp ---------------------------------------
// (definitions live in postfx_pipechain_pass.cpp; DrawPipeChain is declared
//  in the postfx_state.cpp seam above and registered in Initialise_skygfx in
//  the residue; the TU exports no new seam symbol - it only consumes the
//  postfx_pipechain.cpp seam above and the shared postfx plumbing)

// ---- seam: postfx_atmos.cpp ------------------------------------------------
// (definitions live in postfx_atmos.cpp; HeightFogUnbindStages stays
//  file-static in that TU)
void DrawHeightFog(void);
void DrawGodRays(void);

// ---- seam: postfx_reset.cpp ------------------------------------------------
// (definitions live in postfx_reset.cpp; PostFX_ArmDeviceResetHookEarly is
//  declared locally in main.cpp, OnDeviceReset in postfx.h, and
//  ResetRelCounts/s_resetRel in the postfx_pipechain.cpp seam above)
void EnsureDeviceResetHook(void);

// ---- seam: postfx_colourfilter_switch.cpp ----------------------------------
// (definitions live in postfx_colourfilter_switch.cpp; CPostEffects::
//  ColourFilter_switch is declared in skygfx.h; the TU exports no new seam
//  symbol - it only consumes the seams above and the shared postfx plumbing)
// Defined in main.cpp (pipe-conjunction fix #4) - re-derives
// config->pipeline/colorFilter/ivGradeEnable from the actual building/vehicle pipes.
// Moved verbatim from postfx.cpp when ColourFilter_switch moved out.
extern void derivePipelineFromPipes(Config *c);

// ---- seam: postfx_finaleffects.cpp -----------------------------------------
// (definitions live in postfx_finaleffects.cpp; CPostEffects::DrawFinalEffects
//  is declared in skygfx.h; RGB2YUV/YUV2RGB stay file-static in that TU - the
//  TU exports no new seam symbol and only consumes the seams above)
