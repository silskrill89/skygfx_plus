#include "skygfx.h"
#include "diagnostics.h"
#include "ModuleList.hpp"
#include "postfx.h"
#include "postfx_receipts.h"
#include "postfx_temporal.h"
#include "postfx_internal.h"
#include "forwardplus.h"
#include "chars.h"
#include "depthhook.h"
#include "depthPrepass.h"	// quarter-res depth source for SSAO (depth hook removed)
#include "sunShadow.h"	// M1 sun shadow map: composite pass + device-reset release
#include "waterPipe.h"
#include "debugmenu_theme.h"
#include "statecontract.h"	// CE-01: device-block release + canonical reset

RwIm2DVertex *colorfilterVerts = (RwIm2DVertex*)0xC400D8;
RwImVertexIndex *colorfilterIndices = (RwImVertexIndex*)0x8D5174;







// Raw geom-state save/restore helper (defined ~line 2326, used earlier by
// Radiosity_VCS/Blur_VCS; also exported to chars.cpp's SSS blur — see skygfx.h)
bool SaveRawGeomStates(DWORD *out);
void RestoreRawGeomStates(const DWORD *in);







/////
/////
/////

// Credits: much of the code in this file was originally written by NTAuthority
// there's not a lot of that left now

void *iiiTrailsPS, *vcTrailsPS, *modernColorFilterPS;
RwRaster *grainRaster;


void *gradingPS, *contrastPS, *tonemapPassPS;
void *luminanceReducePS, *luminanceAdaptPS;










void
CPostEffects::Grain_PS2(int strength, bool generate)
{
	if(!config->grainEnable)
		return;
	if(config->grainFilter != 0){
		CPostEffects::Grain(strength, generate);
		PostFX_ProbeCameraRaster("grain_legacy");
		return;
	}

	if(generate){
		RwUInt8 *pixels = RwRasterLock(grainRaster, 0, 1);
		vrinit(rand());
		int x = vrget();
		for(int i = 0; i < 64*64; i++){
			*pixels++ = x;
			*pixels++ = x;
			*pixels++ = x;
			*pixels++ = x & strength;
			x = vrnext();
		}
		RwRasterUnlock(grainRaster);
	}

	ImmediateModeRenderStatesStore();
	ImmediateModeRenderStatesSet();
	RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS, (void*)rwTEXTUREADDRESSWRAP);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);

	float umin = 0.0f;
	float vmin = 0.0f;
	float umax = 5.0f * RsGlobal->MaximumWidth/640.0f;
	float vmax = 7.0f * RsGlobal->MaximumHeight/448.0f;

	DrawQuadSetUVs(umin, vmin,
		umax, vmin,
		umax, vmax,
		umin, vmax);

	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)D3DBLEND_DESTCOLOR);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)D3DBLEND_SRCALPHA);

	overrideColorMod = D3DTOP_SELECTARG2;	// ignore texture color
	overrideAlphaMod = D3DTOP_MODULATE2X;
	CPostEffects::DrawQuad(0.0, 0.0, RsGlobal->MaximumWidth, RsGlobal->MaximumHeight,
	                       0xFFu, 0xFFu, 0xFFu, 0xFF, grainRaster);
	overrideColorMod = -1;
	overrideAlphaMod = -1;

	DrawQuadSetDefaultUVs();
	CPostEffects::ImmediateModeRenderStatesReStore();
	PostFX_ProbeCameraRaster("grain_ps2");
}





// RW render-state flush (game RW 0x7FC200 - same symbol postfx_luminance.cpp,
// buildingPipe.cpp and envmap.cpp commit pending[] with). Needed by FxPassToRT:
// a raw stage-0 texture bind only survives the pre-draw flush when
// pending[] == applied[] for rwRENDERSTATETEXTURERASTER at that moment.
extern void _rwD3D9RenderStateFlushCache(void);












// Release all D3DPOOL_DEFAULT resources (call on device lost/reset)
void ReleaseDefaultPoolResources(void)
{
	dbglog("ReleaseDefaultPoolResources: releasing...");

	// Snapshot of what is live right now (logged once per reset by
	// OnDeviceReset after every owner has released).
	s_resetRel = ResetRelCounts();
	// Device resources only: the scratch CAMERA (s_smaaInitCam) is a heap
	// object, not a DEFAULT-pool resource; its Z raster is counted.
	s_resetRel.smaa = (s_smaaInitZRas?1:0)
	                + (g_smaaBlendTexRW?1:0)+(g_smaaPrevFrameTexRW?1:0)
	                + (g_smaaEdgeRaster?1:0)+(g_smaaSceneRaster?1:0)
	                + (g_smaaAreaTex?1:0)+(g_smaaSearchTex?1:0);
	s_resetRel.ibl = (g_iblTex?1:0)+(g_iblSurf?1:0);
	s_resetRel.normal = (g_normalBufferTex?1:0)+(g_normalBufferSurf?1:0)
	                  + (g_prevNormalTex?1:0)+(g_prevNormalSurf?1:0);
	s_resetRel.pipe = (g_pipeChainTexA?1:0)+(g_pipeChainSurfA?1:0)
	                + (g_pipeChainTexB?1:0)+(g_pipeChainSurfB?1:0);
	s_resetRel.luma = (g_lumaMeasTex?1:0)+(g_lumaMeasSurf?1:0)
	                + (g_lumaAdaptTexA?1:0)+(g_lumaAdaptSurfA?1:0)
	                + (g_lumaAdaptTexB?1:0)+(g_lumaAdaptSurfB?1:0);
	s_resetRel.ssao = (g_ssaoDepthTex && !s_ssaoDepthAliased?1:0)
	                + (g_ssaoDepthSurf && !s_ssaoDepthAliased?1:0)
	                + (g_prevDepthTex?1:0)+(g_prevDepthSurf?1:0)
	                + (g_ssaoOutputRaster?1:0)
	                + (g_ssaoQuarterTexRW[0]?1:0)+(g_ssaoQuarterTexRW[1]?1:0)
	                + (g_ssaoBlurTempTexRW?1:0);
	s_resetRel.fx = 0;
	for(int i = 0; i < FX_MAX_BLOOM_MIPS; i++)
		s_resetRel.fx += (g_fxBloomTex[i]?1:0)+(g_fxBloomSurf[i]?1:0);
	s_resetRel.fx += (g_fxDofCoCTex?1:0)+(g_fxDofCoCSurf?1:0)
	               + (g_fxDofBokehTex?1:0)+(g_fxDofBokehSurf?1:0)
	               + (g_fxDofTentTex?1:0)+(g_fxDofTentSurf?1:0);
	s_resetRel.misc = (lastFrameBuffer?1:0)+(s_ivGradeRas?1:0)
	                + (s_radiosityShaderWorkBuffer?1:0)+(s_radiosityWorkBuffer?1:0)
	                + (vcs_radiosity_target1?1:0)+(vcs_radiosity_target2?1:0);
	s_resetRel.vel = (g_velocityTex?1:0);

	// Quarter-res depth prepass targets (D3DPOOL_DEFAULT). Releases the RT/DS
	// pair and clears the g_ssaoDepthTex alias first, so the release block
	// below sees NULL instead of a dangling borrowed pointer.
	QuarterDepth_ReleaseResources();

	// M1 sun shadow map: release the 1024^2 R32F RT + D24S8 DS pair and the
	// runtime-compiled caster/composite shaders before the device Reset (a
	// live DEFAULT-pool RT/DS makes Reset fail). Lazily recreated after Reset;
	// safe when the feature is off (all handles already NULL).
	SunShadow_ReleaseResources();

	// g_ssaoDepthTex is aliased to depthhook's g_intzTex when depthhook is active.
	// Ownership is decided by the alias flag, NOT by pointer comparison: after a
	// mid-frame INTZ recreate the borrowed alias no longer equals g_intzTex and
	// releasing it here would double-free what depthhook already released.
	// DepthHook_ReleaseResources() below handles the aliased case.
	if(g_ssaoDepthTex && !s_ssaoDepthAliased){ g_ssaoDepthTex->Release(); }
	g_ssaoDepthTex = NULL;
	if(g_ssaoDepthSurf && !s_ssaoDepthAliased){ g_ssaoDepthSurf->Release(); }
	g_ssaoDepthSurf = NULL;
	s_ssaoDepthAliased = false;
	s_ssaoDepthGen = 0;
	// Note: g_ssaoNoiseTex is D3DPOOL_MANAGED, survives reset

	// Wave-2 prev-depth history (own R32F RT, never aliased — always released here)
	if(g_prevDepthTex){ g_prevDepthTex->Release(); g_prevDepthTex = NULL; }
	if(g_prevDepthSurf){ g_prevDepthSurf->Release(); g_prevDepthSurf = NULL; }
	g_prevDepthValid = false;
	s_prevDepthW = 0; s_prevDepthH = 0;

	// SSAO output raster (RW-managed)
	if(g_ssaoOutputRaster){ RwRasterDestroy(g_ssaoOutputRaster); g_ssaoOutputRaster = nil; }
	s_ssaoInitedOutRas = NULL;

	// VCS blur last-frame buffer
	if(lastFrameBuffer){ RwRasterDestroy(lastFrameBuffer); lastFrameBuffer = nil; }
	s_blurVCS_lastWidth = 0; s_blurVCS_lastHeight = 0; s_blurVCS_justInitialized = 1;

	// IV grade frame copy (RW-managed; recreated on next DrawIVGrade)
	if(s_ivGradeRas){ RwRasterDestroy(s_ivGradeRas); s_ivGradeRas = nil; }
	s_ivGradeW = 0; s_ivGradeH = 0;

	// Hoisted radiosity work buffers (were function-static, invisible to Reset)
	if(s_radiosityShaderWorkBuffer){ RwRasterDestroy(s_radiosityShaderWorkBuffer); s_radiosityShaderWorkBuffer = nil; }
	if(s_radiosityWorkBuffer){ RwRasterDestroy(s_radiosityWorkBuffer); s_radiosityWorkBuffer = nil; }
	
	// SMAA area/search textures (D3DPOOL_DEFAULT)
	if(g_smaaAreaTex){ g_smaaAreaTex->Release(); g_smaaAreaTex = NULL; }
	if(g_smaaSearchTex){ g_smaaSearchTex->Release(); g_smaaSearchTex = NULL; }

	// VCS radiosity rasters (RW-managed, need explicit destroy + static reset)
	ReleaseVCSRadiosityResources();

	// IBL buffer (D3DPOOL_DEFAULT)
	if(g_iblTex){ g_iblTex->Release(); g_iblTex = NULL; }
	if(g_iblSurf){ g_iblSurf->Release(); g_iblSurf = NULL; }

	// Normal buffer (D3DPOOL_DEFAULT)
	if(g_normalBufferTex){ g_normalBufferTex->Release(); g_normalBufferTex = NULL; }
	if(g_normalBufferSurf){ g_normalBufferSurf->Release(); g_normalBufferSurf = NULL; }
	s_normalBufW = 0; s_normalBufH = 0;
	g_normalBufferHasContent = false;

	// Wave-2 prev-normal history (D3DPOOL_DEFAULT)
	if(g_prevNormalTex){ g_prevNormalTex->Release(); g_prevNormalTex = NULL; }
	if(g_prevNormalSurf){ g_prevNormalSurf->Release(); g_prevNormalSurf = NULL; }
	g_normalHistoryValid = false;

	// Pipe chain (D3DPOOL_DEFAULT)
	if(g_pipeChainTexA){ g_pipeChainTexA->Release(); g_pipeChainTexA = NULL; }
	if(g_pipeChainSurfA){ g_pipeChainSurfA->Release(); g_pipeChainSurfA = NULL; }
	if(g_pipeChainTexB){ g_pipeChainTexB->Release(); g_pipeChainTexB = NULL; }
	if(g_pipeChainSurfB){ g_pipeChainSurfB->Release(); g_pipeChainSurfB = NULL; }

	// CRITICAL-1: classify pack RT (D3DPOOL_DEFAULT, created lazily by
	// GetPipeChainClassifySurf ~:4577) was NEVER released here → after
	// PipeChain had run once, device Reset failed D3DERR_INVALIDCALL.
	ReleasePipeChainClassifyResources();

// Unified tonemap luminance targets (D3DPOOL_DEFAULT)
ReleaseLuminanceTargets();

// RW rasters are managed by RW, not our responsibility

	// SMAA static RW rasters/textures
	ReleaseSMAAStaticResources();

	// Velocity buffer (D3DPOOL_DEFAULT)
	ReleaseVelocityBufferResources();

	// SSAO overhaul (D3DPOOL_DEFAULT)
	ReleaseSSAOOverhaulResources();

	// New postfx scratch chains: DOF half-res pair + bloom mip pyramid
	// (D3DPOOL_DEFAULT, recreated lazily on the next pass)
	ReleaseFxScratchResources();

	// Forward+ cluster index textures (D3DPOOL_DEFAULT)
	ForwardPlus_ReleaseResources();

	// INTZ depth hook resources (handles g_intzTex/g_intzSurf which g_ssaoDepthTex aliases)
	DepthHook_ReleaseResources();
	// DepthHook_ReleaseResources() just freed g_intzTex; clear the alias too or
	// g_ssaoDepthTex dangles and the re-alias guard in InitSSAOResources never
	// fires -> use-after-free on the next frame. Safe unconditionally (the
	// non-aliased case already nulled these above).
	g_ssaoDepthTex = NULL;
	g_ssaoDepthSurf = NULL;

	// Water pipe DEFAULT-pool RTs (scene colour + depth copies). Recreated
	// lazily by the next water draw; a live one would make Reset fail.
	waterPipe_ReleaseDefaultPoolResources();

	// Chars/SSS DEFAULT-pool RTs (classification tex/surf + camera raster, SSS
	// blur rasters). Previously freed only in chars_shutdown, which the Reset
	// path never calls -> Reset could fail on live losable objects. Recreated
	// lazily by the per-frame Ensure* path in chars_drawSSSBlur.
	chars_ReleaseDefaultPoolResources();

	dbglog("ReleaseDefaultPoolResources: done");
}











void (*CPostEffects::Initialise_orig)(void);
void
CPostEffects::Initialise(void)
{
	Initialise_orig();
	Initialise_skygfx(nil);
}

bool
CPostEffects::Initialise_skygfx(void*)
{
	dbglog("Initialise_skygfx entered");

	InjectHook(0x7FB824, Im2dSetPixelShader_hook);
	InjectHook(0x7FB885, Im2DColorModulationHook);
	InjectHook(0x7FB8A6, Im2DAlphaModulationHook);
	dbglog("  im2d hooks done");

	CreateShaders();
	dbglog("  shaders created");

	// Register scope tags for crash backtrace
	diag_registerScope("DrawSSAO", (void*)DrawSSAO);
	diag_registerScope("DrawSSAO_Overhaul", (void*)DrawSSAO_Overhaul);
	diag_registerScope("DrawVelocityBuffer", (void*)DrawVelocityBuffer);
	diag_registerScope("DrawHeightFog", (void*)DrawHeightFog);
	diag_registerScope("DrawGodRays", (void*)DrawGodRays);
	diag_registerScope("DrawSunShafts", (void*)DrawSunShafts);
	diag_registerScope("DrawDOF", (void*)DrawDOF);
	diag_registerScope("DrawBloom", (void*)DrawBloom);
	diag_registerScope("DrawChromaticAberration", (void*)DrawChromaticAberration);
	diag_registerScope("DrawFilmGrain", (void*)DrawFilmGrain);
	diag_registerScope("DrawFXAA3", (void*)DrawFXAA3);
	diag_registerScope("DrawNormalBufferToTexture", (void*)DrawNormalBufferToTexture);
	diag_registerScope("DrawPipeChain", (void*)DrawPipeChain);
	diag_registerScope("RenderIBLBuffer", (void*)RenderIBLBuffer);
	diag_registerScope("ColourFilter_switch", (void*)CPostEffects::ColourFilter_switch);

	dbglog("  scope tags registered");

	grainRaster = RwRasterCreate(64, 64, 32, rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
	dbglog("  grain raster=%p", grainRaster);
	return true;
}


