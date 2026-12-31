// pipeline_shaders.cpp - shader-handle globals, makePS/makeVS and the
// one-shot CreateShaders() loader. Handles keep their global names and
// linkage; declarations stay in skygfx.h.
// Split from pipelinecommon.cpp (pure move).
#include "pipeline_shaders.h"
#include "diagnostics.h"
#include "shader_variants.h"
#include <stdio.h>

// resources/resource.h defines IDR_TREEALPHAPS as 257 (resource.h:123, in the
// 25x block between IDR_CLOUDPS 256 and IDR_FXAA3 260). The #ifndef fallback
// below is belt-and-braces only - it is never taken by the real build.
#ifndef IDR_TREEALPHAPS
#define IDR_TREEALPHAPS 257
#endif
extern void *gtaivBuildingVS, *gtaivBuildingPS;	// buildingPipe.cpp — IV-mode building forward pass
extern void *ps2EnvSpecFxPS;	// vehiclePipe.cpp — PS2 env+spec dual-layer FX (also used by the building FX pass)
extern void *treeAlphaPS;	// treeWind.cpp owns the handle - loaded below, consumed by TreeAlpha_*
extern void TreeAlpha_SetProfile(int fx);	// treeWind.cpp - ff tree alpha profile from config->treeFx
void *SMAA = nullptr;
void *SMAA_Edge = nullptr;
void *SMAA_EdgeNormal = nullptr;
void *SMAA_EdgeDepth = nullptr;
void *SMAA_EdgeCombined = nullptr;
void *SMAA_EdgeMotionDepth = nullptr;
void *SMAA_BlendWeight = nullptr;
void *SMAA_BlendNeighbor = nullptr;
void *SMAA_Temporal = nullptr;
void *SSAO = nullptr;
void *SSAO_VertexDepth = nullptr;
void *SSAO_Temporal = nullptr;
void *SSAO_BilateralBlur = nullptr;
void *SSAO_Upsample = nullptr;
void *MotionBlur_Burnout = nullptr;
void *VelocityReconstruct = nullptr;
void *ColorFilter_CrossMix = nullptr;
void *SSS_Blur = nullptr;
void *VehiclePaint_GTAIV = nullptr;
void *Water_Parallax = nullptr;
void *Water_IV = nullptr;
void *Water_V = nullptr;
void *Water_VS = nullptr;
void *VehiclePBR_Modern = nullptr;
void *Glass_Vehicle = nullptr;
void *Rubber_Vehicle = nullptr;
void *Rubber_Vehicle_Modern = nullptr;
void *CarPaint_Reflections = nullptr;
void *ClampShader = nullptr;
void *DynamicSky = nullptr;
void *SkinPBR = nullptr;
void *HeightFog = nullptr;
void *GodRays = nullptr;
void *NormalBufferShader = nullptr;
void *PipeChainShader = nullptr;
// Per-pass PipeChain CSOs (PipeChain.hlsl main_input/mid_a/mid_b/output/classify).
// Each site falls back to the union PipeChainShader when its handle is NULL.
void *PipeChain_InputShader = nullptr;
void *PipeChain_MidAShader = nullptr;
void *PipeChain_MidBShader = nullptr;
void *PipeChain_OutputShader = nullptr;
void *PipeChain_ClassifyShader = nullptr;
void *cloudsPS = nullptr;	// CloudsPS.hlsl (IDR_CLOUDPS) - bound by main.cpp's cloud block

// One-shot [ShaderVarBind] trace for the first 8 handle binds. The registry
// (shader_variants.h) keys every embedded entry by {quality, features, entry
// ordinal} and only exposes an exact-key Find, so the idr -> {ordinal,
// features} map is inverted once: probe every ordinal with every 12-bit SFX
// mask at the build-default quality (HIGH, quality.hlsli:86) and cache the hit.
// A NULL handle in the makePS/makeVS warnings can then be matched to its
// [ShaderVarBind] row (the name carries the id from ShaderVariant_Describe).
struct ShaderVariantBindRow {
	uint32_t idr;
	uint32_t ordinal;
	uint32_t features;
};

static void
LogShaderVariantBind(int res)
{
	static int logged = 0;
	if(logged >= 8)
		return;

	static const int kCap = 128;	// > ShaderVariant_EntryCount()
	static ShaderVariantBindRow rows[kCap];
	static int rowCount = 0;
	static bool inverted = false;
	if(!inverted){
		inverted = true;
		const int entries = ShaderVariant_EntryCount();
		for(int ordinal = 0; ordinal < entries && rowCount < kCap; ordinal++){
			for(uint32_t mask = 0; mask < (1u << 12); mask++){
				ShaderVariantKey key = { SVQ_HIGH, mask, (uint32_t)ordinal };
				const uint32_t idr = ShaderVariant_Find(key);
				if(idr == 0)
					continue;
				rows[rowCount].idr = idr;
				rows[rowCount].ordinal = (uint32_t)ordinal;
				rows[rowCount].features = mask;
				rowCount++;
				break;
			}
		}
	}

	for(int i = 0; i < rowCount; i++){
		if(rows[i].idr != (uint32_t)res)
			continue;
		ShaderVariantKey key = { SVQ_HIGH, rows[i].features, rows[i].ordinal };
		char name[160];
		if(ShaderVariant_Describe((uint32_t)res, name, sizeof(name)) == 0)
			name[0] = '\0';
		logged++;
		dbglog("[ShaderVarBind] name=%s key=0x%016llx",
			name, (unsigned long long)ShaderVariant_Hash(key));
		return;
	}
}

// Destructor logs on every exit path, including the early NULL-handle returns.
struct ShaderVariantBindTrace {
	int res;
	explicit ShaderVariantBindTrace(int r) : res(r) {}
	~ShaderVariantBindTrace(){ LogShaderVariantBind(res); }
};

// ---- [ShaderTime] create-cost receipt (timing only, no behaviour change) ----
// One QPC pair around each real creation attempt (the *sh == NULL branch of
// makePS/makeVS). The RAII scope classifies the attempt from the final handle
// state on every exit path (early NULL returns included), keeps the running
// total/max and emits at most 10 "slow" lines above 2 ms. CreateShaders prints
// the single bounded receipt at the end.
struct ShaderTimeStats {
	int created;
	int failed;
	double totalMs;
	double maxMs;
	int maxIdr;
	int slowLines;
};

static ShaderTimeStats g_shaderTime = { 0, 0, 0.0, 0.0, 0, 0 };

struct ShaderTimer {
	int idr;
	void **handle;
	double startMs;
	ShaderTimer(int r, void **sh) : idr(r), handle(sh), startMs(perfNow()) {}
	~ShaderTimer(){
		const double ms = perfNow() - startMs;
		g_shaderTime.totalMs += ms;
		if(ms > g_shaderTime.maxMs){
			g_shaderTime.maxMs = ms;
			g_shaderTime.maxIdr = idr;
		}
		if(*handle != NULL)
			g_shaderTime.created++;
		else
			g_shaderTime.failed++;
		if(ms > 2.0 && g_shaderTime.slowLines < 10){
			g_shaderTime.slowLines++;
			dbglog("[ShaderTime] slow idr=%d ms=%.1f", idr, ms);
		}
	}
};

static bool shadersCreated = false;

// ---- owned shader lifetime / device-reset seam -----------------------------
// D3D9 shader objects are device-lifetime COM objects. A Reset on the SAME
// IDirect3DDevice9 keeps them alive, but when the game re-creates the device
// (new IDirect3DDevice9*) every handle created on the old device is stale.
// The old code latched shadersCreated forever and never Released/NULLed the
// main shader set (deep-audit G5: asymmetric with FxResetShaderLatches), so a
// re-created device kept binding dead shader pointers (black buildings /
// shadow blobs / white frames).
//
// Every entry point (makePS/makeVS/CreateShaders and the handle getters)
// compares the live device against the creation device here. On a pointer
// change the owned handles are Released (never just NULLed - they are COM
// objects), the one-shot latch is cleared and the full set is reloaded via the
// normal CreateShaders path. Same-device Reset and steady-state frames do
// nothing, so the default path is unchanged.
struct OwnedShaderSlot {
	int res;
	void **handle;
	bool isVS;
};
static const int kMaxOwnedShaders = 128;
static OwnedShaderSlot s_ownedShaders[kMaxOwnedShaders];
static int s_ownedShaderCount = 0;
static IDirect3DDevice9 *s_shaderDevice = NULL;
static bool s_inCreateShaders = false;
// Device-lost / retry seams (hardening):
//   s_deviceLost  : d3d9device was observed NULL after a device had been seen.
//                   A re-created IDirect3DDevice9 can land at the SAME heap
//                   address, so the pointer alone is not proof of identity;
//                   a NULL window between two equal pointers still drops the
//                   stale shader set.
//   s_retryPending: CreateShaders ran with no device (nothing could be
//                   created); a later non-NULL device triggers one reload.
static bool s_deviceLost = false;
static bool s_retryPending = false;

static void
OwnShaderSlot(int res, void **sh, bool isVS)
{
	if(s_ownedShaderCount >= kMaxOwnedShaders){
		// Dropping the slot would leave the handle unowned (never Released on
		// a device change = COM leak). Sized 128 > the ~78 loads today; say so
		// ONCE if the list ever outgrows it so the failure is not silent.
		if(dbglog_first("own_shader_slot_full"))
			dbglog("  WARNING: OwnShaderSlot full (%d slots) - idr=%d not tracked (would leak on device reload)",
				kMaxOwnedShaders, res);
		return;
	}
	OwnedShaderSlot &slot = s_ownedShaders[s_ownedShaderCount++];
	slot.res = res;
	slot.handle = sh;
	slot.isVS = isVS;
}

static void
ReleaseOwnedShaders(void)
{
	for(int i = 0; i < s_ownedShaderCount; i++){
		void *h = *s_ownedShaders[i].handle;
		if(h == NULL)
			continue;
		if(s_ownedShaders[i].isVS)
			((IDirect3DVertexShader9*)h)->Release();
		else
			((IDirect3DPixelShader9*)h)->Release();
		*s_ownedShaders[i].handle = NULL;
	}
	s_ownedShaderCount = 0;
}

void CreateShaders(void);

static void
EnsureShaderDeviceCurrent(void)
{
	if(s_inCreateShaders)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	if(dev == NULL){
		// Observed a lost device window: remember it so an address-reused
		// re-creation is still detected on the next non-NULL observation.
		if(s_shaderDevice != NULL)
			s_deviceLost = true;
		return;
	}
	if(s_shaderDevice == NULL){
		s_shaderDevice = dev;	// first observed device: nothing to drop
		if(s_retryPending){
			s_retryPending = false;
			CreateShaders();
		}
		return;
	}
	if(dev == s_shaderDevice && !s_deviceLost)
		return;
	// Device was re-created (pointer changed, or a NULL device window was
	// observed between two equal pointers): drop the stale set and reload.
	s_shaderDevice = dev;
	s_deviceLost = false;
	s_retryPending = false;
	ReleaseOwnedShaders();
	shadersCreated = false;
	dbglog("EnsureShaderDevice: device re-created - releasing and reloading owned shaders");
	CreateShaders();
}

void
makePS(int res, void **sh)
{
	EnsureShaderDeviceCurrent();
	ShaderVariantBindTrace bindTrace(res);
	// One-shot device capability note: several ps_3_0 shaders need more than
	// the 512 instruction slots every ps_3_0 device guarantees. Instruction
	// counts can't be read cheaply from the bytecode here, so log the real cap
	// once and list the known-large shaders for correlation with create fails.
	// HAND-MAINTAINED list: re-measure after any shader change with
	//   fxc /T ps_3_0 /E <entry> /Fc out.asm <shader.hlsl>
	// using the profile/entry pairs from get_shader_list() in
	// tools/fast_build.py, then read "approximately N instruction slots".
	// Last verified 2026-12-20 (current sources).
	static bool ps30SlotsLogged = false;
	if(!ps30SlotsLogged && d3d9device){
		ps30SlotsLogged = true;
		D3DCAPS9 caps;
		if(SUCCEEDED(d3d9device->GetDeviceCaps(&caps))){
			const char *knownLarge =
				"known-large ps_3_0: VehiclePBR_Modern 996, BuildingPBRPS 742, "
				"Water_V 568, Rubber_Vehicle_Modern 558, Water_IV 550, Water_Parallax 543 "
				"(next: SMAA_BlendWeight 454, CarPaint_Reflections 446)";
			if(caps.MaxPixelShader30InstructionSlots < 996)
				dbglog("  WARNING: MaxPixelShader30InstructionSlots=%u — some ps_3_0 shaders may fail to create (%s)",
					(unsigned)caps.MaxPixelShader30InstructionSlots, knownLarge);
			else
				dbglog("  makePS: MaxPixelShader30InstructionSlots=%u (%s)",
					(unsigned)caps.MaxPixelShader30InstructionSlots, knownLarge);
		}
	}
	if(*sh == NULL){
		ShaderTimer timer(res, sh);
		// RwD3D9CreatePixelShader derefs d3d9device (0x7FACC0 wrapper): a NULL
		// device would fault inside RW. Leave the handle NULL instead; the
		// shader set retries when a device appears (s_retryPending).
		if(d3d9device == NULL){
			if(dbglog_first("makePS_nodev"))
				dbglog("  WARNING: makePS(%d): no D3D9 device - shader left NULL (will retry)", res);
			return;
		}
		HRSRC resource = FindResource(dllModule, MAKEINTRESOURCE(res), RT_RCDATA);
		if(resource == NULL){
			dbglog("  makePS(%d): FindResource FAILED", res);
			return;
		}
		RwUInt32 *shader = (RwUInt32*)LoadResource(dllModule, resource);
		if(shader == NULL){
			dbglog("  makePS(%d): LoadResource FAILED", res);
			return;
		}
		dbglog("  makePS(%d): creating pixel shader...", res);
		RwBool ok = RwD3D9CreatePixelShader(shader, sh);
		FreeResource(shader);
		if(!ok){
			*sh = NULL;
			dbglog("  WARNING: makePS(%d) failed to create pixel shader (handle left NULL)", res);
			return;
		}
		dbglog("  makePS(%d): OK sh=%p", res, *sh);
	}
}

void
makeVS(int res, void **sh)
{
	EnsureShaderDeviceCurrent();
	ShaderVariantBindTrace bindTrace(res);
	if(*sh == NULL){
		ShaderTimer timer(res, sh);
		if(d3d9device == NULL){
			if(dbglog_first("makeVS_nodev"))
				dbglog("  WARNING: makeVS(%d): no D3D9 device - shader left NULL (will retry)", res);
			return;
		}
		HRSRC resource = FindResource(dllModule, MAKEINTRESOURCE(res), RT_RCDATA);
		if(resource == NULL){
			dbglog("  makeVS(%d): FindResource FAILED", res);
			return;
		}
		RwUInt32 *shader = (RwUInt32*)LoadResource(dllModule, resource);
		if(shader == NULL){
			dbglog("  makeVS(%d): LoadResource FAILED", res);
			return;
		}
		RwBool ok = RwD3D9CreateVertexShader(shader, sh);
		FreeResource(shader);
		if(!ok){
			*sh = NULL;
			dbglog("  WARNING: makeVS(%d) failed to create vertex shader (handle left NULL)", res);
			return;
		}
		dbglog("  makeVS(%d): OK sh=%p", res, *sh);
	}
}
// The ONE handle getter: GetCloudsPS / GetTreeAlphaPS are the same trivial
// accessor over different handles. Both public names stay (main.cpp's cloud
// block and buildingPipe.cpp's tree pass each call their own), but there is a
// single implementation here.
static void *
GetShaderHandle(void *const &handle)
{
	return handle;
}

// Cloud shader handle for main.cpp's cloud block.
void *
GetCloudsPS(void)
{
	EnsureShaderDeviceCurrent();
	return GetShaderHandle(cloudsPS);
}

// Tree alpha shader handle for buildingPipe.cpp's tree/wind pass.
// Loaded lazily in CreateShaders(); binding happens in buildingPipe (not here).
void *
GetTreeAlphaPS(void)
{
	EnsureShaderDeviceCurrent();
	return GetShaderHandle(treeAlphaPS);
}
/* CLASS 6: makeVSfromFile removed — dead code, unreferenced, broken D3DXCompileShaderFromFileA call */

extern void dbglog(const char *fmt, ...);

// Owned-slot recording wrappers: CreateShaders goes through these so the
// device-reset seam (EnsureShaderDeviceCurrent) knows exactly which handles
// this TU owns without a second hand-maintained list. Failed creations are
// recorded too (handle stays NULL) so the null receipt can name them.
static void
ownPS(int res, void **sh)
{
	makePS(res, sh);
	OwnShaderSlot(res, sh, false);
}

static void
ownVS(int res, void **sh)
{
	makeVS(res, sh);
	OwnShaderSlot(res, sh, true);
}

static int
PipeIvBuildingWant(void)
{
	return (config && config->buildingPipe == BUILDING_GTAIV) ? 1 : 0;
}

static int
PipeIvVehicleWant(void)
{
	return (config && config->vehiclePipe == CAR_GTAIV) ? 1 : 0;
}

void
CreateShaders(void)
{
	if(s_inCreateShaders)
		return;
	EnsureShaderDeviceCurrent();
	if(shadersCreated){
		dbglog("CreateShaders: already created, skipping");
		return;
	}
	s_inCreateShaders = true;
	s_ownedShaderCount = 0;
	// Per-run create-cost receipt: a reload (device re-create) must report its
	// own created/failed/total, not the session-cumulative totals.
	g_shaderTime.created = 0;
	g_shaderTime.failed = 0;
	g_shaderTime.totalMs = 0.0;
	g_shaderTime.maxMs = 0.0;
	g_shaderTime.maxIdr = 0;
	g_shaderTime.slowLines = 0;
	dbglog("CreateShaders started");

	// PostFX
	ownPS(IDR_VCTRAILSPS, &vcTrailsPS);
	ownPS(IDR_MODERNCOLORFILTERPS, &modernColorFilterPS);
	ownPS(IDR_GRADINGPS, &gradingPS);
	ownPS(IDR_TONEMAPPASS, &tonemapPassPS);
	ownPS(IDR_LUMINANCEREDUCE, &luminanceReducePS);
	ownPS(IDR_LUMINANCEADAPT, &luminanceAdaptPS);
	ownPS(IDR_CONTRASTPS, &contrastPS);
	ownPS(IDR_BLURPS, &blurPS);
	ownPS(IDR_RADIOSITYPS, &radiosityPS);

	// SSAO & SMAA
	ownPS(IDR_SSAOPS, &SSAO);
	ownPS(IDR_SMAAPS, &SMAA);
	ownPS(IDR_SMAAEDGEPS, &SMAA_Edge);
	ownPS(IDR_SMAAEDGENORMALPS, &SMAA_EdgeNormal);
	ownPS(IDR_SMAAEDGEDEPTHPS, &SMAA_EdgeDepth);
	ownPS(IDR_SMAAEDGECOMBINEDPS, &SMAA_EdgeCombined);
	ownPS(IDR_SMAAEDGEMOTIONDEPTHPS, &SMAA_EdgeMotionDepth);
	ownPS(IDR_SMAATEMPPS, &SMAA_Temporal);
	ownPS(IDR_SSAO_VERTEXDEPTH, &SSAO_VertexDepth);
	ownPS(IDR_SSAO_TEMPORAL_PS, &SSAO_Temporal);
	ownPS(IDR_SSAO_BILATERALBLUR_PS, &SSAO_BilateralBlur);
	ownPS(IDR_SSAO_UPSAMPLE_PS, &SSAO_Upsample);

	// PostFX effects
	ownPS(IDR_MOTIONBLUR_BURNOUT, &MotionBlur_Burnout);
	ownPS(IDR_COLORFILTER_CROSSMIX, &ColorFilter_CrossMix);
	ownPS(IDR_SSS_BLUR, &SSS_Blur);
	ownPS(IDR_NORMALBUFFERPS, &NormalBufferShader);
	ownPS(IDR_PIPECHAINPS, &PipeChainShader);
	// Per-pass PipeChain CSOs; NULL here just falls back to PipeChainShader.
	ownPS(IDR_PIPECHAIN_INPUTPS, &PipeChain_InputShader);
	ownPS(IDR_PIPECHAIN_MIDAPS, &PipeChain_MidAShader);
	ownPS(IDR_PIPECHAIN_MIDBPS, &PipeChain_MidBShader);
	ownPS(IDR_PIPECHAIN_OUTPUTPS, &PipeChain_OutputShader);
	ownPS(IDR_PIPECHAIN_CLASSIFYPS, &PipeChain_ClassifyShader);

	// SMAA blend
	ownPS(IDR_SMAABLENDWEIGHTPS, &SMAA_BlendWeight);
	ownPS(IDR_SMAABLENDNEIGHBORPS, &SMAA_BlendNeighbor);

	// PBR / Modern
	ownPS(IDR_VEHICLEPAINT_GTAIV, &VehiclePaint_GTAIV);
	ownPS(IDR_WATER_PARALLAX, &Water_Parallax);
	ownPS(IDR_WATER_IV, &Water_IV);
	ownPS(IDR_WATER_V, &Water_V);
	ownVS(IDR_WATER_VS, &Water_VS);
	ownPS(IDR_VEHICLEPBR_MODERN, &VehiclePBR_Modern);
	ownPS(IDR_GLASS_VEHICLE, &Glass_Vehicle);
	ownPS(IDR_RUBBER_VEHICLE, &Rubber_Vehicle);
	ownPS(IDR_RUBBER_VEHICLE_MODERN, &Rubber_Vehicle_Modern);
	ownPS(IDR_CARPAINT_REFL, &CarPaint_Reflections);
	ownPS(IDR_CLAMP, &ClampShader);
	ownPS(IDR_DYNAMICSKY, &DynamicSky);
	// Cloud sprite PS (CloudsPS.hlsl) - consumer: main.cpp's cloud block.
	ownPS(IDR_CLOUDPS, &cloudsPS);
	//ownPS(IDR_SKINPBR, &SkinPBR); // Unused: shader never referenced in any render callback
	ownPS(IDR_HEIGHTFOG, &HeightFog);
	ownPS(IDR_GODRAYS, &GodRays);
	ownPS(IDR_VELOCITYRECONSTRUCT, &VelocityReconstruct);

	// Utility shaders
	ownPS(IDR_SIMPLEPS, &simplePS);

	// Vehicle legacy (needed by CAR_ENV/CAR_MODERN _Env path)
	ownVS(IDR_VEHICLEVS, &vehiclePipeVS);
	ownVS(IDR_ENVCARVS, &envCarVS);
	ownPS(IDR_ENVCARPS, &envCarPS);
	if(envCarVS == NULL || envCarPS == NULL)
		dbglog("  WARNING: envCarVS/PS not created (VS=%p PS=%p)", envCarVS, envCarPS);
	ownVS(IDR_VEHICLEPBRVS, &vehiclePBRVS);
	ownVS(IDR_PS2CARFXVS, &ps2CarFxVS);
	ownVS(IDR_SPECCARFXVS, &specCarFxVS);
	ownPS(IDR_SPECCARFXPS, &specCarFxPS);
	// PS2 env+spec dual-layer FX pass (VehiclePBR_Modern.hlsl entry
	// main_ps2EnvSpecFx, cso/ps2EnvSpecFxPS.cso) — used by BOTH the vehicle
	// and building FX callbacks; simplePS cannot stand in for it (it samples
	// s0 diffuse only, so env-UV lookups returned the diffuse texel).
	ownPS(IDR_PS2ENVSPECFXPS, &ps2EnvSpecFxPS);
	if(ps2EnvSpecFxPS == NULL)
		dbglog("  WARNING: ps2EnvSpecFxPS not created — PS2 FX passes fall back to simplePS");
	ownVS(IDR_XBOXCARVS, &xboxCarVS);
	ownVS(IDR_LEEDSCARFXVS, &leedsCarFxVS);
	ownVS(IDR_MOBILEVEHICLEVS, &mobileVehiclePipeVS);
	ownPS(IDR_MOBILEVEHICLEPS, &mobileVehiclePipePS);
	ownVS(IDR_GTAIVVEHICLEVS, &gtaivVehicleVS);
	ownPS(IDR_GTAIVVEHICLEPS, &gtaivVehiclePS);
	if(gtaivVehicleVS == NULL || gtaivVehiclePS == NULL)
		dbglog("  WARNING: gtaivVehicleVS/PS not created (VS=%p PS=%p) — CAR_GTAIV vehicle path will render with null shaders",
			gtaivVehicleVS, gtaivVehiclePS);
	ownVS(IDR_GTAIVBUILDINGVS, &gtaivBuildingVS);
	ownPS(IDR_GTAIVBUILDINGPS, &gtaivBuildingPS);

	// Building legacy
	ownVS(IDR_PS2BUILDINGVS, &ps2BuildingVS);
	ownVS(IDR_PS2BUILDINGFXVS, &ps2BuildingFxVS);
	ownVS(IDR_PS2BUILDINGWINDVS, &ps2BuildingWindVS);
	ownVS(IDR_XBOXBUILDINGVS, &xboxBuildingVS);
	ownVS(IDR_BUILDINGPBRVS, &buildingPBRVS);
	ownPS(IDR_BUILDINGPBRPS, &buildingPBRPS);
	ownPS(IDR_XBOXBUILDINGPS, &xboxBuildingPS);
	ownPS(IDR_XBOXBUILDINGSTOCHASTICPS, &xboxBuildingStochasticPS);
	ownVS(IDR_XBOXBUILDINGWINDVS, &xboxBuildingWindVS);
	ownVS(IDR_SPHEREBUILDINGVS, &sphereBuildingVS);
	ownPS(IDR_SIMPLEDETAILPS, &simpleDetailPS);
	ownPS(IDR_SIMPLEDETAILSTOCHASTICPS, &simpleDetailStochasticPS);
	ownPS(IDR_SIMPLEFOGPS, &simpleFogPS);
	// Tree alpha PS (TreeAlpha.hlsl) - consumer: buildingPipe.cpp's tree pass,
	// which binds it via GetTreeAlphaPS(); nothing is bound here.
	ownPS(IDR_TREEALPHAPS, &treeAlphaPS);
	if(treeAlphaPS == NULL)
		dbglog("  WARNING: TreeAlpha PS not created (IDR_TREEALPHAPS) — tree alpha pass will have no shader");
	// Startup profile: readIniFile stores config->treeFx but nothing applies it
	// on load (main.cpp's refreshIni only pushes postfx state; the debug menu's
	// treeFx row calls TreeAlpha_SetProfile directly on edit). Apply it here,
	// once the shaders exist, so the INI value holds from the first tree draw.
	if(config)
		TreeAlpha_SetProfile(config->treeFx);

	// Variant registry receipt (idempotent): entries/keys + collision report.
	// Rows were already keyed by the bind trace in makePS/makeVS; call once the
	// handles exist so the receipt lands after the handle log.
	ShaderVariant_Init();

	// Log PBR shader handle status for debugging
	dbglog("CreateShaders PBR handles: VehiclePBR_Modern=%p buildingPBRVS=%p buildingPBRPS=%p",
		VehiclePBR_Modern, buildingPBRVS, buildingPBRPS);
	dbglog("CreateShaders GTAIV vehicle handles: gtaivVehicleVS=%p gtaivVehiclePS=%p",
		gtaivVehicleVS, gtaivVehiclePS);
	dbglog("CreateShaders GTAIV building handles: gtaivBuildingVS=%p gtaivBuildingPS=%p",
		gtaivBuildingVS, gtaivBuildingPS);
	dbglog("CreateShaders PBR handles: vehiclePBRVS=%p Glass_Vehicle=%p Rubber_Vehicle_Modern=%p",
		vehiclePBRVS, Glass_Vehicle, Rubber_Vehicle_Modern);
	dbglog("CreateShaders PBR handles: CarPaint_Reflections=%p",
		CarPaint_Reflections);

	// Log PostFX shader handle status
	dbglog("CreateShaders PostFX handles: gradingPS=%p contrastPS=%p blurPS=%p radiosityPS=%p",
		gradingPS, contrastPS, blurPS, radiosityPS);
	dbglog("CreateShaders PostFX handles: SSAO=%p SSAO_VertexDepth=%p SMAA_Edge=%p",
		SSAO, SSAO_VertexDepth, SMAA_Edge);
	dbglog("CreateShaders PostFX handles: SSS_Blur=%p NormalBufferShader=%p PipeChainShader=%p",
		SSS_Blur, NormalBufferShader, PipeChainShader);
	dbglog("CreateShaders PostFX handles: modernColorFilterPS=%p vcTrailsPS=%p",
		modernColorFilterPS, vcTrailsPS);
	dbglog("CreateShaders PostFX handles: MotionBlur_Burnout=%p ColorFilter_CrossMix=%p",
		MotionBlur_Burnout, ColorFilter_CrossMix);

	// Bounded receipts (exactly one line each per CreateShaders):
	//   [PipeShaders] variant ... - selection state (pipeline / IV wants vs
	//     actually-bound handle pairs), mirrors buildingPipe/vehiclePipe.
	//   [PipeShaders] null ...    - owned handles left NULL by creation.
	{
		const int ivBldWant = PipeIvBuildingWant();
		const int ivVehWant = PipeIvVehicleWant();
		const int ivBldPair = (gtaivBuildingVS && gtaivBuildingPS) ? 1 : 0;
		const int ivVehPair = (gtaivVehicleVS && gtaivVehiclePS) ? 1 : 0;
		dbglog("[PipeShaders] variant pipeline=%d bldPipe=%d vehPipe=%d ivBldWant=%d ivBldBound=%d ivVehWant=%d ivVehBound=%d ivBldPair=%d ivVehPair=%d ps2Fx=%d pbrBld=%d pbrVeh=%d",
			config ? config->pipeline : -1,
			config ? config->buildingPipe : -1,
			config ? config->vehiclePipe : -1,
			ivBldWant, ivBldWant && ivBldPair,
			ivVehWant, ivVehWant && ivVehPair,
			ivBldPair, ivVehPair,
			ps2EnvSpecFxPS ? 1 : 0,
			(buildingPBRVS && buildingPBRPS) ? 1 : 0,
			(vehiclePBRVS && VehiclePBR_Modern) ? 1 : 0);
	}
	{
		int nullCount = 0;
		char nullIds[160];
		int nn = 0;
		nullIds[0] = '\0';
		for(int i = 0; i < s_ownedShaderCount; i++){
			if(*s_ownedShaders[i].handle != NULL)
				continue;
			nullCount++;
			if(nn < (int)sizeof(nullIds) - 12){
				const int w = snprintf(nullIds + nn, sizeof(nullIds) - nn,
					"%s%d", nn ? "," : "", s_ownedShaders[i].res);
				if(w > 0)
					nn += w;
			}
		}
		dbglog("[PipeShaders] null total=%d owned=%d ids=%s",
			nullCount, s_ownedShaderCount, nullIds[0] ? nullIds : "-");
	}

	// Bounded create-cost receipt: exactly one line, always emitted.
	dbglog("[ShaderTime] created=%d failed=%d total_ms=%.1f max_ms=%.1f max_idr=%d",
		g_shaderTime.created, g_shaderTime.failed, g_shaderTime.totalMs,
		g_shaderTime.maxMs, g_shaderTime.maxIdr);

	if(d3d9device){
		s_shaderDevice = d3d9device;
		s_deviceLost = false;
		s_retryPending = false;
		s_inCreateShaders = false;
		shadersCreated = true;
	}else{
		// No device yet: every makePS/makeVS left its handle NULL. Do NOT
		// latch shadersCreated (the next device observation retries once).
		s_retryPending = true;
		s_inCreateShaders = false;
		dbglog("CreateShaders: no D3D9 device - deferred (will retry)");
	}
	dbglog("CreateShaders: done");
}
