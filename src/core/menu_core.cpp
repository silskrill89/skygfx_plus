// menu_core.cpp - shared, ImGui-free row semantics for the debug-menu family.
// NO ImGui / Windows / D3D includes: only the project Config header + libc.
#include "menu_core.h"
#include "skygfx.h"
#include <stdio.h>
#include <string.h>

// Owned by other TUs (read-only here; never written).
extern int ReadCurrentIniInt(const char *key, int def);
extern int menuGetNoiseQuality(void);
extern const char *const s_noise[];
extern const char *const s_cfNames[];

// Compile-time table/count checks (receipt counts must match the published
// enums/tables).
static_assert(RK_INIINT + 1 == MENUCORE_KIND_COUNT, "RowKind count mismatch");
static_assert(RG_SHADOW_OFF == (1u << (MENUCORE_GATE_COUNT - 1)),
              "RowGate top bit must be bit 23 (gate count mismatch)");
static_assert((int)MERK_COUNT == 8, "MenuRowEditKind count mismatch");

// ============================================================
// Per-row reset default. Values mirror readIniFile's literal defaults
// (or the fresh-install INI / documented default where the parser uses
// `c->field` as its fallback). Presets are NOT re-applied by a reset.
// (Moved verbatim from menu_settings.cpp kKeyDefaults.)
// ============================================================
static const KeyDefault kKeyDefaults[] = {
	{ "pipeline", 0 }, { "pipelineOverride", -1 }, { "buildingPipe", 3 }, { "vehiclePipe", 10 },
	{ "waterStyle", 0 }, { "waterQuality", 3 },
	// readIniFile's missing-key default is PC (2). Under PBR the filter is
	// forced to Modern (8) every frame and the row is marked overridden, so
	// this reset target is only observable on non-PBR pipes.
	{ "colorFilter", 2 }, { "ivGradeEnable", 0 },
	{ "gamePreset", -1 }, { "colorFilterEnable", 1 },
	// UI look preset row (U3): 0 = SA (default), 1 = V.
	{ "ui_preset", 0.0f },
	{ "customSkinning", 0 },
	{ "ui_radar_square", -1.0f },
	{ "ui_radar_overlay", -1.0f },
	{ "ui_radar_compass", -1.0f },
	{ "ssaoEnable", 0 }, { "smaaEnable", 0 }, { "ssaoRadius", 1.0f }, { "ssaoPower", 2.0f },
	{ "ssaoKernelSize", 16 }, { "ssaoSampleCount", 16 }, { "ssaoTemporalEnable", 1 },
	{ "ssaoTemporalBlend", 0.1f }, { "ssaoBlurPasses", 2 }, { "ssaoBlurRadius", 3.0f },
	{ "ssaoDepthThreshold", 0.01f },
	{ "ssaoIntensity", 0.60f }, { "ssaoBias", 0.03f }, { "ssaoLightGate", 0.85f },
	{ "ssaoFadeStart", 50.0f }, { "ssaoFadeEnd", 85.0f }, { "ssaoDebugView", 0 },
	{ "motionBlurEnable", 0 }, { "motionBlurStrength", 0.4f }, { "motionBlurRadial", 0.2f },
	{ "motionBlurSpeedFactor", 0.3f }, { "motionBlurCameraAware", 1 },
	{ "godRaysEnable", 0 }, { "godRaysExposure", 0.0034f }, { "godRaysDecay", 1.0f },
	{ "godRaysDensity", 0.84f }, { "godRaysWeight", 1.0f }, { "godRaysNumSamples", 20 },
	{ "heightFogEnable", 0 }, { "heightFogDensity", 0.002f }, { "heightFogHeightFalloff", 0.8f },
	{ "heightFogStartHeight", 0.0f }, { "heightFogR", 0.0f }, { "heightFogG", 0.0f },
	{ "heightFogB", 0.0f }, { "heightFogTimecycleScale", 1.0f },
	// Sun multipliers: documented defaults (skygfx.h:398-401). main.cpp:4178-4181
	// reads each key with these literals as the missing-key default, not
	// `c->field` (zero-init in `Config configs[10]`), so a fresh INI never runs
	// the sun at 0 (black) - keep these in sync with the parser's literals.
	{ "sunCoronaIntensity", 0.4f }, { "sunCoreIntensity", 0.6f },
	{ "sunStreakIntensity", 0.5f }, { "sunStreakSize", 0.6f },
	{ "sunGlare", 0 }, { "coronaZtest", -1 },
	{ "tonemapAutoExposure", 1 }, { "tonemapAdaptSpeed", 0.12f }, { "tonemapKeyStrength", 1.0f },
	{ "tonemapMinExposure", 0.5f }, { "tonemapMaxExposure", 1.0f },
	{ "tonemapCurveLows", 0.0f }, { "tonemapCurveHighs", 0.0f }, { "tonemapCurveMid", 0.5f },
	{ "tonemapBlackLift", 0.0f }, { "tonemapOperator", 0 },
	{ "chromaSaturation", 1.0f }, { "chromaContrast", 1.0f },
	{ "dofEnable", 0 }, { "dofFocusDistance", 20.0f }, { "dofFocusRange", 15.0f },
	{ "dofBokehRadius", 4.0f }, { "dofMaxBlur", 0.5f },
	{ "bloomEnable", 0 }, { "bloomQuality", 2 }, { "bloomThreshold", 1.0f }, { "bloomIntensity", 0.8f },
	{ "sunShaftsEnable", 0 }, { "sunShaftsDensity", 0.84f }, { "sunShaftsDecay", 1.0f },
	{ "fxaaEnable", 0 }, { "grainIntensity", 0.0f }, { "caIntensity", 0.0f },
	{ "vignetteIntensity", 0.0f },
	{ "ivDesaturation", 0.15f }, { "ivGamma", 1.0f }, { "ivSaturation", 0.3f },
	{ "ivCurves", 1.0f }, { "ivVignetteIntensity", 0.15f }, { "ivVignetteRadius", 0.70f },
	{ "ivVignetteContrast", 1.5f }, { "ivBloomIntensity", 0.05f }, { "ivExposure", 2.5f },
	// IV grade stage bits (Config::ivGradeMask rows): default all-on.
	{ "ivGradeMaskExposure", 1 }, { "ivGradeMaskDesaturation", 1 },
	{ "ivGradeMaskGamma", 1 }, { "ivGradeMaskVignette", 1 },
	{ "ivGradeMaskBloom", 1 },
	// [GTAIV] legacy override keys: -1 = unset (no override). The four live
	// keys (ivBuilding/ivVehicle/ivColorFilter/ivTone) migrate to the normal
	// pipe/filter/grade fields at INI load; the four dead keys below are
	// inert storage. All eight keep their reset default here.
	{ "ivBuilding", -1 }, { "ivVehicle", -1 }, { "ivColorFilter", -1 },
	{ "ivWater", -1 }, { "ivTone", -1 }, { "ivShadows", -1 },
	{ "ivPeds", -1 }, { "ivWeather", -1 },
	{ "doRadiosity", 0 }, { "radiosity", 1 }, { "radiosityFilterPasses", 2 },
	{ "radiosityRenderPasses", 1 }, { "radiosityIntensity", 35 }, { "radiosityEnable", 1 },
	{ "radiosityAO", 0 }, { "radiosityAOStrength", 0.5f },
	{ "grainEnable", 1 }, { "grainFilter", 1 }, { "infraredVision", 0 }, { "nightVision", 0 },
	{ "vcsTrails", 0 }, { "trailsLimit", 80 }, { "trailsIntensity", 38 }, { "trailsResolution", 1 },
	{ "sssEnable", 1 }, { "sssIntensity", 0.0f }, { "sssVegIntensity", 0.0f },
	{ "sssSkinIntensity", 0.0f }, { "sssClothIntensity", 0.0f },
	{ "sssPostProcessEnable", 1 }, { "sssPostProcessStrength", 0.2f },
	{ "sssPostProcessRadius", 3.0f }, { "sssPostProcessThreshold", 0.0f }, { "sssAmbientBoost", 1.0f },
	{ "skinEnhanceEnable", 1 }, { "skinWrapFactor", 0.4f }, { "skinSpecularPower", 24.0f },
	{ "skinSpecularStrength", 0.2f }, { "skinSSSStrength", 0.3f },
	{ "envMapSize", 512 }, { "envMapUseLODs", 0 }, { "envMapFarClipMult", 2.0f },
	{ "reflectionMsaaLevel", 0 }, { "mirrorDistortionFix", 0 },
	// Menu-local fallback for R6's ReflectionProfile selector (no INI key):
	// default style is Full, whose constants are the parser defaults below.
	{ "reflectionStyle", 3 },
	{ "envPower", 20.0f }, { "envFresnel", 0.4f }, { "envShininessMult", 1.0f },
	{ "envSpecularityMult", 1.0f }, { "vehEnvIntensity", 0.4f }, { "vehChromeEnvThreshold", 0.0f },
	{ "vehicleStyle", 0 }, { "vehGlassOpacity", 0.0f }, { "vehGlassFresnel", 0.0f },
	{ "vehCabinLight", 0.0f }, { "vehMatteThreshold", 0.0f }, { "vehWheelClipAlpha", 0.0f },
	{ "vehRimLight", 0.0f }, { "vehPaintClearcoat", 0.0f }, { "vehChromeTexDetail", 0.0f },
	{ "vehChromeRoughness", 0.0f },
	{ "vehAutoChrome", 1 }, { "chromeF0", 0.56f }, { "chromeGloss", 0.90f },
	{ "chromeMetallic", 1.0f }, { "chromeEnvBoost", 1.0f }, { "chromeClearcoat", 0.6f },
	{ "leedsShininessMult", 1.0f }, { "neoShininessMult", 1.0f }, { "neoSpecularityMult", 1.0f },
	{ "vehPBRLayers", 255 }, { "vehPrelightFallback", 0.15f }, { "vehEnvFallback", 1 },
	{ "vehEnvStrengthMode", 1 }, { "vehEnvMask", 1 }, { "vehWetEnv", 1 }, { "vehEnvGlint", 0.0f },
	{ "bldEnvReflect", 1 }, { "bldSkyReflect", 0.15f }, { "pbrIblAmbientWeight", 0.5f },
	{ "pbrAmbientFloor", 0.0f }, { "ambientMult", 1.0f }, { "ambientFloor", 0.10f },
	{ "normalMapEnable", 0 }, { "normalMapIntensity", 1.0f }, { "normalMapPlayerOnly", 1 },
	{ "normalBufferEnable", 1 },
	{ "velocityBufferEnable", 1 },
	{ "pipeChainEnable", 0 }, { "pipeChainIntensity", 0.3f }, { "pipeChainReflEnable", 0 },
	{ "texAlphaClassify", 1 }, { "stateBaselineEnable", 1 }, { "defaultCbShaderHygiene", 1 },
	{ "waterParallaxEnable", 1 }, { "waterParallaxScale", 1.0f }, { "waterNormalStrength", 1.0f },
	{ "waterFresnelPower", 5.0f }, { "waterSpecularPower", 512.0f },
	{ "waterSpecularIntensity", 1.0f }, { "waterUnderwaterFog", 1.0f },
	{ "waterFoamThreshold", 0.6f }, { "waterFoamSoftness", 0.2f },
	{ "waterShoreFoam", 1 }, { "waterBodyClassify", 1 }, { "waterFresnelSplit", 1 },
	{ "waterShallowR", 0.13f }, { "waterShallowG", 0.45f }, { "waterShallowB", 0.55f },
	{ "waterDeepR", 0.01f }, { "waterDeepG", 0.03f }, { "waterDeepB", 0.08f },
	{ "waterTileScale", 1.0f }, { "waterShoreFade", 2.0f }, { "waterTranslucency", 1.0f },
	{ "waterReflectionStrength", 0.55f }, { "waterUseTimecycle", 1 },
	// M4/M5/M7/M8 water-lane keys (readIniFile default 1).
	{ "waterRefractionValid", 1 }, { "waterCaustics", 1 },
	{ "waterSss", 1 }, { "waterVolume", 1 },
	{ "treeWind", 0 }, { "treeFx", 0 }, { "grassInstancing", 0 },
	{ "grassAddAmbient", 0 }, { "grassBackfaceCull", 1 }, { "grassFixPlacement", 0 },
	{ "detailMaps", 1 }, { "buildingPBRWetGGX", 1 }, { "noiseDetail", 1 }, { "usePCTimecyc", 0 },
	// Texture pattern breakup (de-tile): readIniFile literal defaults
	// (textureDetile ON, strength 0.65) - keep in sync with the parser.
	{ "textureDetile", 1 }, { "textureDetileStrength", 0.65f },
	// Detail-map intensity multiplier: readIniFile default 1.15 (0..3).
	{ "detailMapIntensity", 1.15f },
	// Anisotropic filtering level: readIniFile default 16 (0=off..16).
	{ "anisoLevel", 16 },
	{ "lightningIlluminatesWorld", 0 },
	{ "dualPass", 0 }, { "dualPassDefault", 0 }, { "dualPassBuilding", 0 },
	{ "dualPassVehicle", 0 }, { "dualPassPed", 0 }, { "dualPassGrass", 0 },
	{ "ps2Modulate", 0 }, { "ps2ModulateBuilding", 0 }, { "ps2ModulateGrass", 0 },
	{ "zwriteThreshold", 128 }, { "zwriteThresholdGrass", 128 }, { "zwriteThresholdPed", 128 },
	{ "pedShadows", -1 }, { "stencilShadows", -1 },
	{ "neoWaterDrops", 1 }, { "neoBloodDrops", 0 },
	{ "cloudsEnable", 1 }, { "cloudStyle", 1 }, { "cloudBlend", 0.5f }, { "forwardPlusEnable", 1 }, { "forwardPlusDebug", 0 },
	{ "profilerEnable", 1 }, { "profilerGpuTimers", 0 }, { "postfxDumpDebug", 0 },
	{ "NoiseQuality", 0 },
	// Hotkeys: readIniFile only overwrites keys[] when the INI carries the
	// key, so the fresh-install value is the zero-init Config (unbound).
	{ "keySwitch", 0 }, { "keyReload", 0 },
	{ "YCbCrCorrection", 0 }, { "lumaScale", 219.0f/255.0f }, { "lumaOffset", 16.0f/255.0f },
	{ "CbScale", 1.23f }, { "CbOffset", 0.0f }, { "CrScale", 1.23f }, { "CrOffset", 0.0f },
	{ "rgb1Mult", 1.0f }, { "rgb2Mult", 1.0f },
	{ "blurLeft", 0 }, { "blurTop", 0 }, { "blurRight", 0 }, { "blurBottom", 0 },
	// m0970 bisect lane — reset targets mirror readIniFile's parse defaults
	// (1 = the compiled always-on behaviour; shadowContractEnable is 0,
	// pedCullMode is the -1 "leave the game alone" sentinel).
	{ "shadowContractEnable", 0 },
	{ "effectsAlphaBlock", 1 },
	{ "camRasterRepair", 1 }, { "moonMaskAlpha", 1 }, { "skidmarkAlphaFix", 1 },
	{ "pedTexResync", 1 }, { "pedOpaqueContract", 1 }, { "pedAlphaTestEnable", 1 },
	{ "pedCullMode", -1 },
	// Coverage-gap / diagnostics rows added with the master-detail restructure.
	{ "waterReflectionMix", 0.7f }, { "diagLevel", 0 }, { "debugOverlay", 0 },
	// Wave-12 GPU particle module (main.cpp readint default 0).
	{ "gpuParticlesEnable", 0 },
	// PC Quality-of-Life startup globals (main.cpp readint default 0; the
	// patches they feed are applied once in InjectDelayedPatches).
	{ "fixPcCarLight", 0 }, { "transparentLockon", 0 }, { "fixShadows", 0 },
	{ "fixShadowDecalBias", -1 }, { "fixShadowNearPlane", -1 },
	// Rounded hard-edge normals (PBR building PS c112.x): readIniFile defaults.
	{ "edgeSmooth", 0 }, { "edgeSmoothStrength", 1.0f },
	// [Shadows] settings surface: main.cpp readint2 defaults, each clamped at
	// parse (shadowMode 0..3, filter 0..2, darkness 0..100, blend 0..2, the
	// per-type overrides -1..1).
	{ "shadowMode", 1 }, { "shadowFilterQuality", 0 }, { "shadowDarkness", 50 },
	{ "shadowStyle", 0 }, { "clusterShadowTier", 0 },
	{ "shadowBlendMode", 0 }, { "shadowStencilVolumes", 1 }, { "shadowDecalPass", 1 },
	{ "shadowPed", -1 }, { "shadowVehicle", -1 }, { "shadowStatic", -1 },
	// [Effects] stack (inert): mirrors readIniFile's defaults.
	{ "effectsEnable", 0 }, { "fireFxEnable", 0 }, { "smokeFxEnable", 0 },
	{ "emberFxEnable", 0 }, { "fireFxTier", 0 }, { "fireFxMaxPuffs", 96 },
	{ "fireFxHalfRes", 1 },
	// R23 (MCLA-SA plan §8.3): race/world startup toggles. worldDataDir is a
	// string (default "asset_packs") with no float default slot; row is RK_NONE.
	{ "raceEnable", 0 }, { "raceUnlockMode", 0 }, { "raceHudEnable", 1 },
	{ "raceRouteLineEnable", 1 }, { "raceUnits", 0 }, { "raceDifficulty", 1 },
	{ "raceOpponentsEnable", 1 }, { "raceRubberbandEnable", 1 },
	{ "worldAssetPackEnable", 0 }, { "worldZoneEnable", 0 }, { "betaRestoreEnable", 0 },
	// ImGui audit backfill (docs/reports/imgui-audit-fix.md): keys that
	// readIniFile parses AND saveConfigTo persists but that BuildSettingRows
	// never registered. Defaults mirror the parser literals / documented
	// (docs/INI Configuration.md, skygfx.h) values so Reset and the
	// "Changed only" filter agree with a fresh load.
	{ "hairEnhanceEnable", 1 }, { "hairAnisotropicPower", 48.0f },
	{ "hairAnisotropicStrength", 0.4f }, { "hairSSSStrength", 0.15f },
	{ "vegetationEnhanceEnable", 1 }, { "vegetationAmbientBoost", 1.3f },
	{ "vegetationSSSStrength", 0.2f }, { "treeAlphaMipBoost", 1 },
	{ "waterWaveHeight", 0.0f }, { "waterWaveScale", 1.0f },
	{ "waterWaveSpeed", 1.0f }, { "waterWaveLength", 34.0f },
	{ "waterWaveRate", 1.0f }, { "waterReflectionFarClip", 1000.0f },
	{ "sunShadowEnable", 0 }, { "shadowBiasModel", 0 },
	{ "shadowBiasLift", 1.0f }, { "shadowBiasSlope", 1.0f },
	{ "raceRubberbandStrength", 1.0f }, { "raceGateDebug", 0 },
	{ "raceProgress", 0 },
	{ "bldSplatTerrainOnly", 0 }, { "bldTacOpaqueAlphaGuard", 1 },
	{ "depthPrepassEnable", 0 }, { "rwFixesEnable", 1 },
	{ "ededWindEnable", 0 },
	// Parity sweep (docs/reports/menu-parity-gtav.md): reset targets for the
	// rows added back to the registry. reflectionMode's default is "Full"
	// (readIniFile maps the missing key "" -> REFLECTION_MODE_FULL, see the
	// reflectionModeMap in main_config.cpp); legacyCompat/legacyFaithful
	// default to 0 (off).
	{ "legacyFaithful", 0 }, { "reflectionMode", 3 }, { "legacyCompat", 0 },
};

bool
MenuCore_DefaultValue(const char *key, float *out)
{
	if(!key || !out)
		return false;
	for(size_t i = 0; i < sizeof(kKeyDefaults) / sizeof(kKeyDefaults[0]); i++){
		if(kKeyDefaults[i].key && strcmp(kKeyDefaults[i].key, key) == 0){
			*out = kKeyDefaults[i].value;
			return true;
		}
	}
	return false;
}

// ============================================================
// Gate ownership: Key -> RowGate bit(s). Runs once per row per row-list
// rebuild (never per frame). Moved verbatim from menu_settings.cpp; keep the
// key lists in sync with the reason checks in RowInactiveReason.
// ============================================================
bool
MenuCore_KeyInList(const char *k, const char *const *list)
{
	if(!k || !list)
		return false;
	for(int i = 0; list[i]; i++)
		if(strcmp(k, list[i]) == 0)
			return true;
	return false;
}

unsigned
MenuCore_RowGatesFor(const char *k)
{
	if(!k)
		return RG_NONE;
	static const char *const kWaterColor[] = {
		"waterShallowR", "waterShallowG", "waterShallowB",
		"waterDeepR", "waterDeepG", "waterDeepB", NULL
	};
	static const char *const kPipeChain[] = {
		"pipeChainIntensity", "pipeChainReflEnable", NULL
	};
	static const char *const kNormMapPlugin[] = {
		"normalMapEnable", "normalMapIntensity", "normalMapPlayerOnly", NULL
	};
	static const char *const kNormMapDetail[] = {
		"normalMapIntensity", "normalMapPlayerOnly", NULL
	};
	static const char *const kTonemap[] = {
		"tonemapAdaptSpeed", "tonemapKeyStrength",
		"tonemapMinExposure", "tonemapMaxExposure", NULL
	};
	static const char *const kIvGrade[] = {
		"ivDesaturation", "ivGamma", "ivSaturation", "ivCurves",
		"ivVignetteIntensity", "ivVignetteRadius", "ivVignetteContrast",
		"ivBloomIntensity", "ivExposure",
		"ivGradeMaskExposure", "ivGradeMaskDesaturation", "ivGradeMaskGamma",
		"ivGradeMaskVignette", "ivGradeMaskBloom", NULL
	};
	static const char *const kMotionBlur[] = {
		"motionBlurStrength", "motionBlurRadial",
		"motionBlurSpeedFactor", "motionBlurCameraAware", NULL
	};
	static const char *const kBloom[] = {
		"bloomQuality", "bloomThreshold", "bloomIntensity", NULL
	};
	static const char *const kSunShafts[] = {
		"sunShaftsDensity", "sunShaftsDecay", NULL
	};
	static const char *const kDof[] = {
		"dofFocusDistance", "dofFocusRange", "dofBokehRadius", "dofMaxBlur", NULL
	};
	static const char *const kGodRays[] = {
		"godRaysExposure", "godRaysDecay", "godRaysDensity",
		"godRaysWeight", "godRaysNumSamples", NULL
	};
	static const char *const kHeightFog[] = {
		"heightFogDensity", "heightFogHeightFalloff", "heightFogStartHeight",
		"heightFogR", "heightFogG", "heightFogB", "heightFogTimecycleScale", NULL
	};
	static const char *const kSssPost[] = {
		"sssPostProcessStrength", "sssPostProcessRadius",
		"sssPostProcessThreshold", "sssAmbientBoost", NULL
	};
	static const char *const kSkin[] = {
		"skinWrapFactor", "skinSpecularPower",
		"skinSpecularStrength", "skinSSSStrength", NULL
	};
	static const char *const kTrails[] = {
		"trailsLimit", "trailsIntensity", "trailsResolution", NULL
	};
	static const char *const kWaterCustom[] = {
		"waterParallaxScale", "waterNormalStrength", "waterFresnelPower",
		"waterSpecularPower", "waterSpecularIntensity", "waterUnderwaterFog",
		"waterFoamThreshold", "waterFoamSoftness", "waterShoreFoam",
		"waterBodyClassify", "waterTileScale", "waterShoreFade",
		"waterTranslucency", "waterReflectionStrength", "waterReflectionMix",
		"waterFresnelSplit", "waterRefractionValid", "waterCaustics",
		"waterSss", "waterVolume", "waterStyle", "waterQuality",
		"waterUseTimecycle", NULL
	};
	static const char *const kEffectsFx[] = {
		"fireFxEnable", "smokeFxEnable", "emberFxEnable",
		"fireFxTier", "fireFxMaxPuffs", "fireFxHalfRes", NULL
	};
	// [Shadows] surface rows that only matter while shadowMode != 0 (Off).
	// pedShadows/stencilShadows are NOT here: they drive the game's FX quality
	// independently of the mode surface. fixShadows and its split keys are
	// startup z-offset levers with their own master, not mode detail.
	static const char *const kShadowModeOff[] = {
		"shadowFilterQuality", "shadowDarkness", "shadowBlendMode",
		"shadowStencilVolumes", "shadowDecalPass",
		"shadowPed", "shadowVehicle", "shadowStatic",
		"shadowContractEnable", NULL
	};

	unsigned g = RG_NONE;
	if(strcmp(k, "colorFilter") == 0)
		g |= RG_COLORFILTER;
	if(MenuCore_KeyInList(k, kWaterColor))
		g |= RG_WATER_TC;
	if(MenuCore_KeyInList(k, kPipeChain))
		g |= RG_PIPECHAIN;
	if(MenuCore_KeyInList(k, kNormMapPlugin))
		g |= RG_NORMMAP_PLG;
	if(MenuCore_KeyInList(k, kNormMapDetail))
		g |= RG_NORMMAP_ON;
	if(strcmp(k, "sunGlare") == 0)
		g |= RG_SUNGLARE;
	if(strcmp(k, "neoWaterDrops") == 0)
		g |= RG_NEODROPS;
	if(strcmp(k, "forwardPlusDebug") == 0)
		g |= RG_FP_DEBUG;
	if(MenuCore_KeyInList(k, kTonemap))
		g |= RG_TONEMAP;
	if(MenuCore_KeyInList(k, kIvGrade))
		g |= RG_IVGRADE;
	if(MenuCore_KeyInList(k, kMotionBlur))
		g |= RG_MOTIONBLUR;
	if(MenuCore_KeyInList(k, kBloom))
		g |= RG_BLOOM;
	if(MenuCore_KeyInList(k, kSunShafts))
		g |= RG_SUNSHAFTS;
	if(MenuCore_KeyInList(k, kDof))
		g |= RG_DOF;
	if(MenuCore_KeyInList(k, kGodRays))
		g |= RG_GODRAYS;
	if(MenuCore_KeyInList(k, kHeightFog))
		g |= RG_HEIGHTFOG;
	if(MenuCore_KeyInList(k, kSssPost))
		g |= RG_SSSPOST;
	if(MenuCore_KeyInList(k, kSkin))
		g |= RG_SKIN;
	if(MenuCore_KeyInList(k, kTrails))
		g |= RG_TRAILS;
	if(strcmp(k, "grainIntensity") == 0)
		g |= RG_GRAIN;
	if(strcmp(k, "texAlphaClassify") == 0)
		g |= RG_TEXALPHA;
	if(MenuCore_KeyInList(k, kWaterCustom))
		g |= RG_WATER_PLX;
	if(MenuCore_KeyInList(k, kEffectsFx))
		g |= RG_EFFECTS_FX;
	if(MenuCore_KeyInList(k, kShadowModeOff))
		g |= RG_SHADOW_OFF;
	return g;
}

// ============================================================
// Pure predicates
// ============================================================
bool
MenuCore_RowIsGrey(RowKind kind)
{
	return kind == RK_STATIC || kind == RK_STATICB || kind == RK_STATICF ||
	       kind == RK_NONE || kind == RK_INIINT;
}

// The six kinds a live-pointer control can read/write (shared by
// menu_rows.cpp RowNeedsLivePtr and menu_settings.cpp RowModeValueWritable).
bool
MenuCore_RowIsNumericKind(RowKind kind)
{
	switch(kind){
	case RK_BOOL: case RK_BOOL8: case RK_MASK:
	case RK_INT: case RK_FLOAT: case RK_ENUM:
		return true;
	default:
		return false;
	}
}

// Startup-only keys (the restart badge / preset restart query). One copy of
// the 13-entry list: it used to live twice (menu_rows.cpp + the bridge).
bool
MenuCore_RowNeedsRestart(const char *key)
{
	if(!key)
		return false;
	static const char *const kRestartKeys[] = {
		"disableClouds", "disableGamma", "fixPcCarLight", "privateHooks",
		"forceWindShader", "transparentLockon", "fixShadows",
		"fixShadowDecalBias", "fixShadowNearPlane",
		"explicitBuildingPipe", "forwardPlusFallback", "qualityPreset",
		"treeWind", NULL
	};
	return MenuCore_KeyInList(key, kRestartKeys);
}

// UI-look row visibility gate.
// ui_preset is exposed in UI Settings (always accessible) so this gate is permissive.
bool
MenuCore_RowHiddenBySkinGate(const char *key, const struct Config *cfg)
{
	(void)key; (void)cfg;
	return false;
}

MenuRowEditKind
MenuCore_RowEditKind(RowKind kind, const void *ptr)
{
	if(MenuCore_RowIsGrey(kind))
		return MERK_READ_ONLY;
	if(kind != RK_NOISEQ && !ptr)
		return MERK_READ_ONLY;			// same "no live variable" gate as ImGui
	switch(kind){
	case RK_BOOL:   return MERK_BOOL;
	case RK_BOOL8:  return MERK_BOOL8;
	case RK_INT:    return MERK_INT;
	case RK_FLOAT:  return MERK_FLOAT;
	case RK_ENUM:   return MERK_ENUM;
	case RK_MASK:   return MERK_MASK;
	case RK_NOISEQ: return MERK_NOISEQ;
	default:        return MERK_READ_ONLY;
	}
}

// Hard runtime override: the value is rewritten every frame by a writer the
// menu cannot win against. Only the PBR -> Modern colour-filter lock is in
// this class today (readIniFile + derivePipelineFromPipes + the postfx gate
// all force it). Config is an explicit parameter (no global read); returns
// the effective value string and the exact original reason.
bool
MenuCore_HardOverride(unsigned gate, const struct Config *cfg,
                      char *eff, int effSize, const char **why)
{
	if(eff && effSize > 0)
		eff[0] = '\0';
	if(why)
		*why = NULL;
	if(!cfg)
		return false;
	if((gate & RG_COLORFILTER) &&
	   (cfg->pipeline == PIPELINE_PBR || cfg->buildingPipe == BUILDING_PBR)){
		if(eff && effSize > 0)
			snprintf(eff, effSize, "%s (%d)", s_cfNames[COLORFILTER_MODERN], COLORFILTER_MODERN);
		if(why)
			*why = "PBR forces the colour filter to Modern every frame "
			       "(readIniFile, derivePipelineFromPipes and ColourFilter_switch).";
		return true;
	}
	return false;
}

// ============================================================
// Value formatting
// ============================================================

// Safe enum-name lookup for a NULL-terminated names table. The index comes
// from Config fields that readint-parsed keys (treeFx, waterQuality,
// tonemapOperator, bloomQuality, lightningIlluminatesWorld) can hold
// unclamped, so i can point past the table — indexing names[i] directly
// would read past the static array and could hand a garbage pointer to %s.
// Scans to the terminator instead; returns NULL when i is out of range.
const char *
MenuCore_EnumNameAt(const char *const *names, int i)
{
	if(!names || i < 0)
		return NULL;
	for(int k = 0; k <= i; k++)
		if(!names[k])
			return NULL;	// i is past the table
	return names[i];
}

// ImGui display string: exact reproduction of menu_settings.cpp RowValueStr.
void
MenuCore_FormatImGui(RowKind kind, const char *key, const void *ptr,
                    const char *const *names, int base, char *buf, int n)
{
	if(!buf || n <= 0)
		return;
	buf[0] = '\0';
	switch(kind){
	case RK_BOOL:
		if(!ptr){ snprintf(buf, n, "n/a"); break; }
		snprintf(buf, n, "%d", (*(const int*)ptr) ? 1 : 0);
		break;
	case RK_BOOL8:
		if(!ptr){ snprintf(buf, n, "n/a"); break; }
		snprintf(buf, n, "%d", (*(const bool*)ptr) ? 1 : 0);
		break;
	case RK_MASK:
		snprintf(buf, n, "%d", ptr && (*(const int*)ptr & base) ? 1 : 0);
		break;
	case RK_INT:
		if(!ptr){ snprintf(buf, n, "n/a"); break; }
		snprintf(buf, n, "%d", *(const int*)ptr);
		break;
	case RK_FLOAT:
		if(!ptr){ snprintf(buf, n, "n/a"); break; }
		snprintf(buf, n, "%g", (double)*(const float*)ptr);
		break;
	case RK_ENUM:{
		if(!ptr){ snprintf(buf, n, "n/a"); break; }
		int v = *(const int*)ptr;
		int i = v - base;
		const char *nm = MenuCore_EnumNameAt(names, i);
		if(nm)
			snprintf(buf, n, "%s (%d)", nm, v);
		else
			snprintf(buf, n, "%d (out of list)", v);
		break;}
	case RK_STATIC:
		if(ptr && key && strcmp(key, "gamePreset") == 0){
			int p = *(const int*)ptr;
			if(p >= 0 && p < NUM_PRESETS && presetNames[p])
				snprintf(buf, n, "%s (%d)", presetNames[p], p);
			else
				snprintf(buf, n, "Custom (%d)", p);
		}else if(ptr)
			snprintf(buf, n, "%d", *(const int*)ptr);
		else
			snprintf(buf, n, "n/a");
		break;
	case RK_STATICF:
		if(ptr)
			snprintf(buf, n, "%g", (double)*(const float*)ptr);
		else
			snprintf(buf, n, "n/a");
		break;
	case RK_STATICB:
		if(ptr)
			snprintf(buf, n, "%d", (*(const bool*)ptr) ? 1 : 0);
		else
			snprintf(buf, n, "n/a");
		break;
	case RK_INIINT:
		snprintf(buf, n, "%d (from active INI)", key ? ReadCurrentIniInt(key, 1) : 1);
		break;
	case RK_NOISEQ:{
		int q = menuGetNoiseQuality();
		if(q >= 0 && q <= 3 && s_noise[q])
			snprintf(buf, n, "%s (q=%d)", s_noise[q], q);
		else
			snprintf(buf, n, "%d (>=3 -> 1024)", q);
		break;}
	default:
		snprintf(buf, n, "n/a");
		break;
	}
	buf[n - 1] = '\0';
}

// Reset-default display string: exact reproduction of RowDefaultStr.
void
MenuCore_FormatDefault(RowKind kind, const char *const *names, int base,
                       float d, char *buf, int n)
{
	if(!buf || n <= 0)
		return;
	buf[0] = '\0';
	if(kind == RK_BOOL || kind == RK_BOOL8 || kind == RK_MASK)
		snprintf(buf, n, "%d (%s)", d != 0.0f ? 1 : 0, d != 0.0f ? "on" : "off");
	else if(kind == RK_ENUM && names){
		int i = (int)d - base;
		const char *nm = MenuCore_EnumNameAt(names, i);
		if(nm)
			snprintf(buf, n, "%s (%d)", nm, (int)d);
		else
			snprintf(buf, n, "%d", (int)d);
	}else if(kind == RK_INT)
		snprintf(buf, n, "%d", (int)d);
	else
		snprintf(buf, n, "%g", (double)d);
	buf[n - 1] = '\0';
}

// Native presentation: BOOL/BOOL8/MASK -> ON/OFF, ENUM -> name-only, other
// kinds -> ImGui string, read-only rows get " [RO]" appended. Mirrors the
// menu_native.cpp FormatRowValue + AppendReadOnlyMarker contract exactly
// (stale-row "?" and SEH stay in the caller).
void
MenuCore_FormatNative(RowKind kind, const char *key, const void *ptr,
                      const char *const *names, int base,
                      char *buf, int n, bool *outReadOnly)
{
	if(outReadOnly)
		*outReadOnly = false;
	if(!buf || n <= 0)
		return;
	buf[0] = '\0';
	MenuRowEditKind ek = MenuCore_RowEditKind(kind, ptr);
	if(outReadOnly)
		*outReadOnly = (ek == MERK_READ_ONLY);

	if(ek == MERK_BOOL || ek == MERK_BOOL8 || ek == MERK_MASK){
		if(ptr){
			int v;
			if(kind == RK_BOOL8)
				v = *(const bool*)ptr ? 1 : 0;
			else if(kind == RK_MASK)
				v = (*(const int*)ptr & base) ? 1 : 0;
			else
				v = *(const int*)ptr ? 1 : 0;
			snprintf(buf, n, "%s", v ? "ON" : "OFF");
		}else{
			MenuCore_FormatImGui(kind, key, ptr, names, base, buf, n);
		}
	}else if(ek == MERK_ENUM){
		const char *nm = NULL;
		if(ptr){
			int v = *(const int*)ptr;
			nm = MenuCore_EnumNameAt(names, v - base);
		}
		if(nm)
			snprintf(buf, n, "%s", nm);
		else
			MenuCore_FormatImGui(kind, key, ptr, names, base, buf, n);
	}else if(ek == MERK_INT && ptr && MenuCore_RowIsHexKey(key)){
		// A13 (ch 84 step 5): hotkey scan codes display as 0x%X in the native
		// menu (never decimal/step-5 presentation). Bounded 0x + 8 hex digits.
		snprintf(buf, n, "0x%X", (unsigned)(*(const int*)ptr));
	}else{
		MenuCore_FormatImGui(kind, key, ptr, names, base, buf, n);
	}
	buf[n - 1] = '\0';

	if(ek == MERK_READ_ONLY){
		size_t len = strlen(buf);
		if(len + 5 < (size_t)n)
			memcpy(buf + len, " [RO]", 6);	// 5 chars + NUL
	}
}

// ============================================================
// A13 (ch 84): named config name validator + hex hotkey policy.
// ============================================================
// Moved verbatim from debugmenu_ui.cpp:773-784 (same length cap as the
// overlay's s_cfgNameBuf[64], same "."/".." rejection, same illegal-char
// set). Path traversal ("..", "\\", "/", ":") is rejected here so neither UI
// can ever build a path outside <asipath>configs\.
bool
MenuCore_IsValidCfgName(const char *s)
{
	if(!s)
		return false;
	size_t len = strlen(s);
	if(len == 0 || len >= MENUCORE_CFG_NAME_BUF)
		return false;
	if(!strcmp(s, ".") || !strcmp(s, ".."))
		return false;
	return strpbrk(s, "\\/:*?\"<>|") == NULL;
}

bool
MenuCore_RowIsHexKey(const char *key)
{
	if(!key)
		return false;
	return strcmp(key, "keySwitch") == 0 || strcmp(key, "keyReload") == 0;
}

// ============================================================
// M1: one shared navigation model. 7 categories over s_menuSections[].
// Indices match menu_sections.cpp's frozen s_menuSections[] order:
//   0 Main, 1 General, 2 SMAA, 3 SSAO, 4 DOF, 5 Bloom, 6 Motion blur,
//   7 God rays, 8 Sun shafts, 9 Height fog, 10 Tonemap, 11 Film grain,
//   12 Colour filter, 13 GTA IV, 14 SSS, 15 Radiosity, 16 Pipe chain,
//   17 VCS trails, 18 Water, 19 Clouds, 20 Buildings, 21 Vehicle,
//   22 Vegetation, 23 Lighting, 24 Lighting & Sky, 25 Peds, 26 Shadows,
//   27 Advanced, 28 Shields, 29 Race & World, 30 UI Settings.
// ============================================================
struct MenuNavCat {
	const char *name;
	int count;
	int sections[MENUNAV_MAX_MEMBERS];
};

static const MenuNavCat kMenuNavCats[MENUNAV_CATEGORY_COUNT] = {
	{ "DISPLAY",   10, { 0, 30, 2, 3, 4, 5, 6, 10, 11, 12 } },
	{ "GRAPHICS",   7, { 7, 8, 9, 15, 16, 17, 13 } },
	{ "LIGHTING",   3, { 23, 24, 26 } },
	{ "WORLD",      4, { 18, 19, 20, 22 } },
	{ "VEHICLES",   1, { 21 } },
	{ "CHARACTERS", 2, { 25, 14 } },
	{ "SYSTEM",     4, { 1, 27, 28, 29 } },
};

int
MenuNav_CategoryCount(void)
{
	return MENUNAV_CATEGORY_COUNT;
}

const char *
MenuNav_CategoryName(int cat)
{
	if(cat < 0 || cat >= MENUNAV_CATEGORY_COUNT)
		return NULL;
	return kMenuNavCats[cat].name;
}

int
MenuNav_CategorySectionCount(int cat)
{
	if(cat < 0 || cat >= MENUNAV_CATEGORY_COUNT)
		return 0;
	int n = kMenuNavCats[cat].count;
	if(n < 0 || n > MENUNAV_MAX_MEMBERS)
		return 0;
	return n;
}

int
MenuNav_CategorySectionIndex(int cat, int member)
{
	if(cat < 0 || cat >= MENUNAV_CATEGORY_COUNT)
		return -1;
	if(member < 0 || member >= MenuNav_CategorySectionCount(cat))
		return -1;
	int si = kMenuNavCats[cat].sections[member];
	if(si < 0 || si >= MENUNAV_SECTION_COUNT)
		return -1;
	return si;
}

int
MenuNav_FindCategoryOfSection(int sectionIdx)
{
	if(sectionIdx < 0 || sectionIdx >= MENUNAV_SECTION_COUNT)
		return -1;
	for(int c = 0; c < MENUNAV_CATEGORY_COUNT; c++){
		const int n = MenuNav_CategorySectionCount(c);
		for(int m = 0; m < n; m++)
			if(kMenuNavCats[c].sections[m] == sectionIdx)
				return c;
	}
	return -1;
}

bool
MenuNav_SelfCheck(void)
{
	bool seen[MENUNAV_SECTION_COUNT];
	for(int i = 0; i < MENUNAV_SECTION_COUNT; i++)
		seen[i] = false;
	int covered = 0;
	for(int c = 0; c < MENUNAV_CATEGORY_COUNT; c++){
		if(!kMenuNavCats[c].name || !kMenuNavCats[c].name[0])
			return false;
		const int n = kMenuNavCats[c].count;
		if(n <= 0 || n > MENUNAV_MAX_MEMBERS)
			return false;
		for(int m = 0; m < n; m++){
			const int si = kMenuNavCats[c].sections[m];
			if(si < 0 || si >= MENUNAV_SECTION_COUNT)
				return false;
			if(seen[si])
				return false;
			seen[si] = true;
			covered++;
		}
	}
	if(covered != MENUNAV_SECTION_COUNT)
		return false;
	for(int i = 0; i < MENUNAV_SECTION_COUNT; i++)
		if(!seen[i])
			return false;
	// Round-trip: every section must find its owning category.
	for(int i = 0; i < MENUNAV_SECTION_COUNT; i++){
		const int c = MenuNav_FindCategoryOfSection(i);
		if(c < 0 || c >= MENUNAV_CATEGORY_COUNT)
			return false;
		const int n = MenuNav_CategorySectionCount(c);
		bool found = false;
		for(int m = 0; m < n; m++)
			if(kMenuNavCats[c].sections[m] == i){ found = true; break; }
		if(!found)
			return false;
	}
	return true;
}

// ============================================================
// Edit stepping: per-key overrides + original range fallbacks.
// (Moved verbatim from menu_native.cpp kFloatKeySteps/kIntKeySteps.)
// ============================================================
struct KeyStep { const char *key; float step; };
static const KeyStep kFloatKeySteps[] = {
	{ "heightFogDensity",    0.0005f },
	{ "godRaysExposure",     0.001f },
	{ "ssaoDepthThreshold",  0.001f },
	{ "ssaoIntensity",       0.05f },
	{ "ssaoBias",            0.005f },
	{ "ssaoLightGate",       0.05f },
	{ "ssaoFadeStart",       5.0f  },
	{ "ssaoFadeEnd",         5.0f  },
	{ "tonemapBlackLift",    0.005f },
	// Texture pattern-breakup strength: 0..1 slider, native step 0.05.
	{ "textureDetileStrength", 0.05f },
	// Detail-map intensity multiplier: 0..3 slider, native step 0.05.
	{ "detailMapIntensity", 0.05f },
};
static const KeyStep kIntKeySteps[] = {
	{ "envMapSize",           128.0f },
	{ "reflectionMsaaLevel",  2.0f },
	{ "fireFxMaxPuffs",       16.0f },
	{ "trailsLimit",          5.0f },
	{ "trailsIntensity",      5.0f },
	{ "blurLeft",             10.0f },
	{ "blurTop",              10.0f },
	{ "blurRight",            10.0f },
	{ "blurBottom",           10.0f },
	{ "heightFogStartHeight", 5.0f },
};
static_assert((int)(sizeof(kFloatKeySteps) / sizeof(kFloatKeySteps[0])) +
              (int)(sizeof(kIntKeySteps) / sizeof(kIntKeySteps[0])) ==
              MENUCORE_STEP_OVERRIDE_COUNT,
              "step override count mismatch");

static float
LookupKeyStep(const KeyStep *table, int count, const char *key)
{
	if(!key) return 0.0f;
	for(int i = 0; i < count; i++){
		if(table[i].key && strcmp(table[i].key, key) == 0)
			return table[i].step;
	}
	return 0.0f;
}

float
MenuCore_StepFor(MenuRowEditKind kind, const char *key, float lo, float hi)
{
	if(kind == MERK_FLOAT){
		float s = LookupKeyStep(kFloatKeySteps, (int)(sizeof(kFloatKeySteps) / sizeof(kFloatKeySteps[0])), key);
		if(s > 0.0f) return s;
		float range = hi - lo;
		if(range <= 0.0f) return 0.01f;
		if(range <= 0.1f) return 0.001f;
		if(range <= 1.0f) return 0.01f;
		if(range <= 5.0f) return 0.05f;
		if(range <= 20.0f) return 0.1f;
		return 1.0f;
	}
	if(kind == MERK_INT){
		float s = LookupKeyStep(kIntKeySteps, (int)(sizeof(kIntKeySteps) / sizeof(kIntKeySteps[0])), key);
		if(s >= 1.0f) return s;
		int range = (int)(hi - lo);
		if(range <= 200) return 1.0f;
		return 5.0f;
	}
	return 0.0f;
}
