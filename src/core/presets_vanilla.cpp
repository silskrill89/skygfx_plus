#include "skygfx.h"
#include "presets_internal.h"

// colorFilterEnable is owned by a user-intent latch (main_config.cpp
// cfEnableSetUserIntent / cfEnableHeal): a direct write is repaired back to
// the latched intent on the next derivePipelineFromPipes(). Presets must
// record the intent through the same setter (as the menu row does).
extern void cfEnableSetUserIntent(Config *c, RwBool v);

// Vanilla baseline - explicit, complete reset to stock-game graphics.
//
// Rule: every VISUAL feature toggle is forced OFF (or to the value the stock
// game uses). Specifically:
//   * effects, enhanced pipes, postfx, PBR layers -> OFF or neutral;
//   * render-state hygiene fixes (state shields, cloud fix, ped contract,
//     cam raster repair, ...) are left alone: they do not change the intended
//     look, they prevent breakage, which is exactly what the preset must not
//     reintroduce;
//   * parameters of a disabled feature keep their defaults instead of being
//     zeroed, so re-enabling a feature later does not start from garbage.
//
// Pipes stay on their vanilla-equivalent legacy values - the same ones
// readIniFile picks for a legacy INI: pipeline=-1, buildingPipe=BUILDING_PS2,
// vehiclePipe=CAR_PS2 - with the mod's colour filter bypassed.
//
// qol additionally applies the PC quality-of-life fixes: sun/cutscene glare
// and the PC corona z-test. HUD/widescreen fixes have no Config fields in
// this tree (no hud/widescreen keys exist in skygfx.h), so there is nothing
// to toggle for them here.
void
ApplyVanillaBaseline(Config *c, bool qol)
{
	if(!c)
		return;

	// --- core pipeline / pipes / colour ---
	// Preset selector: the baseline is exactly the Vanilla / Vanilla+QoL rows
	// (ApplyPreset sets the same value before calling this; idempotent).
	c->preset = qol ? PRESET_VANILLA_QOL : PRESET_VANILLA;
	c->pipeline = -1;			// no unified pipeline: legacy game pipes
	c->gta5Mode = 0;			// clear dedicated GTA V mode (owns pipeline)
	c->buildingPipe = BUILDING_PS2;
	c->vehiclePipe = CAR_PS2;
	c->colorFilter = COLORFILTER_NONE;
	cfEnableSetUserIntent(c, 0);		// bypass the mod's colour filter (latched)
	c->tagsBuildingPipe = 0;
	c->ivGradeEnable = 0;
	c->ps2ModulateGlobal = 0;
	c->ps2ModulateBuilding = 0;
	c->ps2ModulateGrass = 0;
	c->dualPassGlobal = 0;
	c->dualPassBuilding = 0;
	c->dualPassVehicle = 0;
	c->dualPassPed = 0;
	c->dualPassGrass = 0;
	c->dualPassDefault = 0;
	c->radiosity = 0;
	c->doRadiosity = 0;
	c->radiosityEnable = 0;
	c->vcsTrails = 0;
	c->grainFilter = 0;
	c->grainEnable = 0;
	c->infraredVision = 0;
	c->nightVision = 0;
	c->ssaoEnable = 0;
	c->ssaoTemporalEnable = 0;
	c->depthPrepassEnable = 0;
	c->smaaEnable = 0;
	c->_reserved_smaaPreset = 0;
	c->_reserved_smaaPredication = 0;
	c->_reserved_smaaTemporal = 0;
	c->motionBlurEnable = 0;
	c->pedShadows = -1;			// game default
	c->stencilShadows = -1;			// game default

	// --- lighting / shading style ---
	c->radiosityFilterPasses = 2;
	c->radiosityRenderPasses = 1;
	c->radiosityIntensity = 0x23;
	c->coronaZtest = qol ? 1 : -1;		// QoL: PC corona z-test
	c->usePCTimecyc = 0;
	c->backfaceCull = 1;			// stock grass culling
	c->grassAddAmbient = 0;
	c->fixGrassPlacement = 0;
	c->lightningIlluminatesWorld = 0;
	c->neoWaterDrops = 0;
	c->neoBloodDrops = 0;
	// Sun flare: 1.0 = untouched game values. The QoL fix scales the
	// over-bright PC corona back down (documented defaults in skygfx.h).
	c->doglare = qol ? 1 : 0;
	c->sunCoronaIntensity = qol ? 0.4f : 1.0f;
	c->sunCoreIntensity = qol ? 0.6f : 1.0f;
	c->sunStreakIntensity = qol ? 0.5f : 1.0f;
	c->sunStreakSize = qol ? 0.6f : 1.0f;
	// PC quality-of-life fix toggles (skygfx.h PARITY-5 block): 0 = vanilla
	// PC behaviour, 1 = the fix. QoL applies them; vanilla forces stock.
	c->pointLightSpriteFix = qol ? 1 : 0;
	c->interiorAmbientFix = qol ? 1 : 0;
	c->cutsceneGlareFix = qol ? 1 : 0;

	// --- env / material enhancements ---
	c->bldEnvReflect = 0;
	c->bldSkyReflect = 0.0f;
	c->envShininessMult = 1.0f;
	c->envSpecularityMult = 1.0f;
	c->envPower = 20.0f;
	c->envFresnel = 0.7f;			// legacy default
	c->leedsShininessMult = 1.0f;
	c->neoShininessMult = 1.0f;
	c->neoSpecularityMult = 1.0f;
	c->envMapUseLODs = 0;
	c->envMapSize = 256;			// legacy default
	c->envMapFarClipMult = 1.0f;
	c->detailMaps = 0;
	c->stochastic = 0;
	c->noiseDetail = 0;
	c->normalMapEnable = 0;
	c->normalMapIntensity = 1.0f;
	c->normalMapPlayerOnly = 1;

	// --- character / vegetation / effects enhancements ---
	c->sssEnable = 0;
	c->sssPostProcessEnable = 0;
	c->skinEnhanceEnable = 0;
	c->hairEnhanceEnable = 0;
	c->vegetationEnhanceEnable = 0;

	// --- postfx / modern pipeline extras ---
	c->normalBufferEnable = 0;
	c->velocityBufferEnable = 0;
	c->forwardPlusEnable = 0;
	c->forwardPlusDebug = 0;
	c->pipeChainEnable = 0;
	c->pipeChainReflEnable = 0;
	c->reflectionMsaaLevel = 0;
	c->heightFogEnable = 0;
	c->godRaysEnable = 0;
	c->dofEnable = 0;
	c->bloomEnable = 0;
	c->sunShaftsEnable = 0;
	c->fxaaEnable = 0;
	c->grainIntensity = 0.0f;
	c->caIntensity = 0.0f;
	c->gpuParticlesEnable = 0;
	c->weatherCycleEnabled = 0;
	c->timecycleOverrideEnabled = 0;
	c->pipelineOverride = -1;
	c->postfxDumpDebug = 0;

	// Unified pipeline node graph: master switch and every stage gate off.
	c->unifiedEnable = false;
	c->unifiedShowMenu = false;
	c->unifiedShowOverlay = false;
	c->unifiedDebugOcclusion = false;
	c->unifiedEnablePrePass = false;
	c->unifiedEnableEdgeDetect = false;
	c->unifiedEnableOcclusion = false;
	// unified* shadow fields removed (dead unified-pipe path, see
	// docs/reports/cloud-system.md §Fix-node removal)
	c->unifiedEnableTimeOfDay = false;
	c->unifiedEnableVertexAO = false;
	c->unifiedEnablePointLightOverride = false;
	c->unifiedEnablePostPass = false;
	c->unifiedEnableIBL = false;
	c->unifiedEnableIBLTint = false;
	c->unifiedEnableSurfaceWeights = false;
	c->unifiedEnableGrading = false;
	c->unifiedEnableGamma = false;

	// --- water / vegetation / trees ---
	c->waterParallaxEnable = 0;
	c->waterShoreFoam = 0;
	c->waterBodyClassify = 0;
	c->waterRefractionValid = 0;
	c->waterCaustics = 0;
	c->waterSss = 0;
	c->waterVolume = 0;
	c->waterReflectionMix = 0.0f;
	c->treeWind = 0;
	c->treeFx = 0;
	c->grassInstancing = 0;

	// --- PBR vehicle/building layers ---
	// The PBR pipe is disabled: feature toggles and reflection/enhancement
	// terms are off, while parameters/fixes of the disabled pipe keep their
	// documented defaults (vehPrelightFallback 0.15; env fallback/strength
	// mode/mask 1) so a later switch to a PBR pipe does not start broken.
	c->vehPBRLayers = 255;
	c->vehPrelightFallback = 0.15f;
	c->vehEnvFallback = 1;
	c->vehEnvStrengthMode = 1;
	c->vehEnvMask = 1;
	c->vehWetEnv = 0;
	c->vehEnvGlint = 0.0f;
	c->vehEnvIntensity = 0.0f;
	c->vehChromeEnvThreshold = 0.0f;
	c->vehAutoChrome = 0;
	c->buildingPBRWetGGX = 0;
	c->edgeSmoothEnable = 0;
	c->edgeSmoothStrength = 1.0f;

	// --- tonemap / ambient ---
	c->tonemapAutoExposure = 0;
	c->tonemapAdaptSpeed = 0.12f;
	c->tonemapKeyStrength = 1.0f;
	c->tonemapMinExposure = 0.5f;
	c->tonemapMaxExposure = 1.0f;
	c->tonemapCurveLows = 0.0f;
	c->tonemapCurveHighs = 0.0f;
	c->tonemapCurveMid = 0.5f;
	c->tonemapBlackLift = 0.0f;
	c->pbrAmbientFloor = 0.0f;
	c->pbrIblAmbientWeight = 0.0f;
	c->ambientNightClamp = 0;
	c->ambientClampEnable = 0;
	c->ambientFloor = 0.0f;
	c->ambientMult = 1.0f;
	// altTimecycEnable (exp-19 weathers2.dat test toggle) removed - see
	// docs/reports/atmosphere-unification.md. Field stays 0 (set by the
	// deferred main_config patch) with no consumer.
	c->legacyCompat = 1;			// vanilla/legacy INI parity

	// --- colour filter maths: identity (the filter itself is NONE) ---
	c->bYCbCrFilter = false;
	c->lumaScale = 1.0f;
	c->lumaOffset = 0.0f;
	c->cbScale = 1.0f;
	c->cbOffset = 0.0f;
	c->crScale = 1.0f;
	c->crOffset = 0.0f;
	c->rgb1Mult = 1.0f;
	c->rgb2Mult = 1.0f;
	c->offLeft = 0;
	c->offRight = 0;
	c->offTop = 0;
	c->offBottom = 0;
}
