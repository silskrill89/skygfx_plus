// debugmenu_ui.cpp - part of the debug-menu family split.
// Core lives in debugmenu_ui.cpp; shared surface in menu_internal.h.
#include "menu_internal.h"


// ============================================================
// BACKPORT stubs for the sibling checkout's support surface.
// Every stub below is MENU-SIDE ONLY: no render path reads it, and
// each is marked BACKPORT-TODO with the feature it stands in for.
// ============================================================
// cloudRenderFix removed (cloud-system unification: baked in).
// BACKPORT-TODO: debug_handl.cpp verbosity latch
int g_diagLevel = 0;
// BACKPORT-TODO: profiler.cpp live globals
int g_pfEnable = 0;
int g_pfGpuTimers = 0;
// Media-control race guard inputs (vanilla WM_ACTIVATEAPP crash at
// gta_sa.exe+0x3480DB). Both values live in game memory; they are exposed as
// references so every guard evaluation reads the CURRENT value. Caching
// pvMediaControl at install time would latch NULL (it is NULL while the movie
// player has not been created - e.g. intro movies renamed .disabled) and the
// guard would then drop WM_ACTIVATEAPP forever.
//   gGameState       = CGame system state (0..9): 2 = GS_LOGO_MPEG,
//                      4 = GS_INTRO_MPEG - exactly the states whose
//                      WM_ACTIVATEAPP path dereferences the media control.
//   g_pvMediaControl = VideoPlayer's DirectShow media control pointer.
int &gGameState = *(int*)0xC8D4C0;
void *&g_pvMediaControl = *(void**)0xC920D8;
// treeWind.cpp tree alpha profile (real implementation; declaration mirrors treeWind.h)
extern void TreeAlpha_SetProfile(int fx);
// PfNote is the real ring writer from diagnostics.cpp (declared below with the
// profiler readout surface); the old no-op shadow macro would swallow notes.
// BACKPORT-TODO: log.cpp once-per-tag helper
static bool dbglog_once(const char *tag)
{
	static std::vector<std::string> seen;
	for(size_t i = 0; i < seen.size(); i++)
		if(seen[i] == tag) return false;
	seen.push_back(tag);
	return true;
}

extern bool iCanHasvehiclePipe;
extern bool iCanHasSunGlare;
extern bool iCanHasNeoDrops;
extern char asipath[MAX_PATH];	// game dir with trailing '\', set by readIni
// main.cpp globals that are live but are not Config fields (readIniFile reads
// them directly, so the menu can edit the same variable the renderer sees).
// waterPipe.cpp: INI waterFresnelSplit — live global, but not written by
// saveConfigTo (the menu's INI writer covers it, see MenuWriteMissingIniKeys).
extern int g_waterFresnelSplit;
extern bool g_waterParallaxActive;
extern IDirect3DTexture9 *g_iblTex;	// postfx.cpp: dynamic-sky capture bound on s3
extern int g_fpGpuLightCount;	// forwardplus.cpp (debug readout)
extern int g_fpNumLights;		// forwardplus.cpp (debug readout)
// main.cpp (pipe-conjunction fix #4) — re-derives config->pipeline from the
// actual building/vehicle pipes (plus the PBR->Modern colorFilter force).
// ivGradeEnable is NOT touched: it is an ordinary effect bool.
extern void derivePipelineFromPipes(Config *c);
extern void IniPathForSlot(int slot, char *out, int outSize);	// main.cpp: slot -> skygfx{N+1}.ini / skygfx.ini
// main.cpp: colorFilterEnable user-intent latch (silent-write self-heal).
// The row below records every toggle as USER INTENT so the per-frame guard
// never fights legitimate edits and the value persists across world entry.
extern void cfEnableSetUserIntent(Config *c, RwBool v);
void
cfEnableRowIntent(void) { cfEnableSetUserIntent(config, config->colorFilterEnable); }

// Diagnostics row onEdit — the logger's throttle gates read g_diagLevel
// (debug_handl.cpp), which readIniFile syncs from the Config field only at
// INI load. Re-assert it here so a menu edit takes effect this session.
void
diagLevelRowEdit(void) { g_diagLevel = config->diagLevel; }

#define MENUSETTINGS \
	X(ps2ModulateGlobal)		\
	X(ps2ModulateBuilding)		\
	X(ps2ModulateGrass)			\
	X(dualPassGlobal)				\
	X(dualPassDefault)				\
	X(dualPassBuilding)			\
	X(dualPassVehicle)			\
	X(dualPassPed)			\
	X(dualPassGrass)				\
	X(buildingPipe)				\
	X(detailMaps)				\
	X(vehiclePipe)				\
	X(leedsShininessMult)				\
	X(neoShininessMult)				\
	X(neoSpecularityMult)			\
	X(envShininessMult)				\
	X(envSpecularityMult)			\
	X(envPower)			\
	X(envFresnel)			\
	X(vehEnvIntensity)		\
	X(ambientNightClamp)	\
	X(vehChromeEnvThreshold)	\
	X(pbrIblAmbientWeight)		\
	X(tonemapAutoExposure)	\
	X(tonemapAdaptSpeed)	\
	X(tonemapKeyStrength)	\
	X(tonemapMinExposure)	\
	X(tonemapMaxExposure)	\
	X(doglare)						\
	X(sunCoronaIntensity)			\
	X(sunCoreIntensity)				\
	X(sunStreakIntensity)			\
	X(sunStreakSize)				\
	X(fixGrassPlacement)			\
	X(grassAddAmbient)			\
	X(backfaceCull)			\
	X(colorFilter)					\
	X(doRadiosity)					\
	X(radiosity)					\
	X(lightningIlluminatesWorld)		\
	X(neoWaterDrops)			\
	X(neoBloodDrops)			\
	X(infraredVision)				\
	X(nightVision)					\
	X(grainFilter)					\
	X(offLeft)					\
	X(offRight)				\
	X(offTop)					\
	X(offBottom)				\
	X(radiosityFilterPasses)		\
	X(radiosityRenderPasses)		\
	X(radiosityIntensity)			\
	X(zwriteThreshold)			\
	X(coronaZtest)				\
	X(bYCbCrFilter)				\
	X(lumaScale)				\
	X(lumaOffset)				\
	X(cbScale)				\
	X(cbOffset)				\
	X(crScale)				\
	X(crOffset)				\
	X(envMapSize)			\
	X(envMapUseLODs)			\
	X(envMapFarClipMult)		\
	X(ssaoEnable)			\
	X(ssaoRadius)			\
	X(ssaoPower)			\
	X(ssaoKernelSize)			\
	X(ssaoSampleCount)			\
	X(smaaEnable)

struct SkyGfxMenu
{
#define X(NAME) DebugMenuEntry *NAME;
MENUSETTINGS
#undef X
};
SkyGfxMenu menu;
bool hasMenu = false;

void
refreshMenu(void)
{
	if(hasMenu && config){
		// Some entries are only registered conditionally (feature flags,
		// commented-out rows such as envMapUseLODs), so menu.NAME can be
		// NULL. Never hand a NULL entry to the debugmenu DLL.
#define X(NAME) if(menu.NAME) DebugMenuEntrySetAddress(menu.NAME, &config->NAME);
MENUSETTINGS
#undef X
	}
}

void
toggledDual(void)
{
	// override, we can't do better
	config->dualPassBuilding = config->dualPassGlobal;
	config->dualPassVehicle = config->dualPassGlobal;
	config->dualPassPed = config->dualPassGlobal;
	config->dualPassGrass = config->dualPassGlobal;
	config->dualPassDefault = config->dualPassGlobal;
}

void
toggledModulation(void)
{
	// override, we can't do better
	config->ps2ModulateBuilding = config->ps2ModulateGlobal;
	config->ps2ModulateGrass = config->ps2ModulateGlobal;
}

void
changeEnvMapSize(void)
{
	// Round the value to the legal power-of-two range [4, 2048] (the same
	// bounds the row is registered with). A power-of-two value steps down to
	// half; any other value steps up to the next power of two.
	int n = config->envMapSize;
	if(n < 4) n = 4;
	if(n > 2048) n = 2048;
	int i = 1;
	if((n - 1) & n){	// not a power of two -> next power of two up
		while(i < n && i < 2048) i *= 2;
	}else{			// power of two -> halve (floor 4 below)
		while(i < n/2 && i < 2048) i *= 2;
	}
	if(i < 4) i = 4;
	if(i > 2048) i = 2048;
	config->envMapSize = i;
}

void
installMenu(void)
{
	DebugMenuEntry *e;
	if(DebugMenuLoad()){
		static const char *ps2pcStr[] = { "PS2", "PC" };
		static const char *buildPipeStr[] = { "PS2", "Xbox", "GTAIV", "Mobile" };
		static const char *vehPipeStr[] = { "PS2", "PC", "Xbox", "Spec", "Mobile", "Neo", "LCS", "VCS", "Env", "GTAIV" };
		static const char *colFilterStr[] = { "None", "PS2", "PC", "Mobile", "III", "VC", "VCS", "GTAIV" };
		static const char *lightningStr[] = { "Sky only", "Sky and objects" };
		static const char *radStr[] = { "PS2", "Shader" };
		static const char *coronaStr[] = { "-", "default (PS2)", "Force (PC)" };
		const int cfgMax = (numConfigs > 0) ? (numConfigs - 1) : 0;
		e = DebugMenuAddVar("Graphics", "Config", &currentConfig, setConfig, 1, 0, cfgMax, nil);
		if(e) DebugMenuEntrySetWrap(e, true);
		DebugMenuAddCmd("Graphics", "Reload Inis", reloadAllInis);

		menu.dualPassGlobal = DebugMenuAddVarBool32("Graphics", "Dual-pass Global", &config->dualPassGlobal, toggledDual);
		menu.ps2ModulateGlobal = DebugMenuAddVarBool32("Graphics", "PS2-modulate Global", &config->ps2ModulateGlobal, toggledModulation);
		if(iCanHasbuildingPipe){
			menu.buildingPipe = DebugMenuAddVar("Graphics", "Building Pipeline", &config->buildingPipe, nil, 1, BUILDING_PS2, NUMBUILDINGPIPES-1, buildPipeStr);
			if(menu.buildingPipe) DebugMenuEntrySetWrap(menu.buildingPipe, true);
		//menu.tagsBuildingPipe = DebugMenuAddVar("Graphics", "Tags Building Pipeline", &config->tagsBuildingPipe, nil, 1, BUILDING_PS2, NUMBUILDINGPIPES - 1, buildPipeStr);
		//DebugMenuEntrySetWrap(menu.tagsBuildingPipe, true);
		menu.detailMaps = DebugMenuAddVarBool32("Graphics", "Detail Maps", &config->detailMaps, nil);
		//menu.stochastic = DebugMenuAddVarBool32("Graphics", "Stochastic Texturing", &config->stochastic, nil);
		}
		if(iCanHasvehiclePipe){
			menu.vehiclePipe = DebugMenuAddVar("Graphics", "Vehicle Pipeline", &config->vehiclePipe, nil, 1, CAR_PS2, NUMCARPIPES-1, vehPipeStr);
			if(menu.vehiclePipe) DebugMenuEntrySetWrap(menu.vehiclePipe, true);
		}
		menu.envMapSize = DebugMenuAddVar("Graphics", "Vehicle Env Map Size", &config->envMapSize, changeEnvMapSize, 1, 4, 2048, nil);
		menu.envMapFarClipMult = DebugMenuAddVar("Graphics|Misc", "Vehicle Env Map Far Clip Mult", &config->envMapFarClipMult, nil, 0.1f, 0.0f, 10.0f);
		//menu.envMapUseLODs = DebugMenuAddVarBool32("Graphics", "Vehicle Env Map Use LODs", &config->envMapUseLODs, nil);
		menu.grassAddAmbient = DebugMenuAddVarBool32("Graphics", "Add Ambient to Grass", &config->grassAddAmbient, nil);
		menu.backfaceCull = DebugMenuAddVarBool32("Graphics", "Grass Backface Culling", &config->backfaceCull, nil);
		// Ped Shadows / Stencil Shadows are not duplicated here: the unified
		// menu's Shadows section is their single home (see BuildSettingRows).
		// TODO: allow III/VC somehow?
		menu.colorFilter = DebugMenuAddVar("Graphics", "Colour filter", &config->colorFilter, resetValues, 1, COLORFILTER_NONE, COLORFILTER_MOBILE, colFilterStr);
		if(menu.colorFilter) DebugMenuEntrySetWrap(menu.colorFilter, true);
		menu.doRadiosity = DebugMenuAddVarBool32("Graphics", "Radiosity", &config->doRadiosity, resetValues);
		menu.radiosity = DebugMenuAddVar("Graphics", "Radiosity type", &config->radiosity, nil, 1, 0, 1, radStr);
		if(menu.radiosity) DebugMenuEntrySetWrap(menu.radiosity, true);
		if(iCanHasNeoDrops){
			menu.neoWaterDrops = DebugMenuAddVarBool32("Graphics", "Neo Water drops", &config->neoWaterDrops, nil);
			menu.neoBloodDrops = DebugMenuAddVarBool32("Graphics", "Neo-style Blood drops", &config->neoBloodDrops, nil);
#ifdef DEBUG
			DebugMenuAddVarBool8("Graphics", "Spray Water drops", (int8*)&WaterDrops::sprayWater, nil);
			DebugMenuAddVarBool8("Graphics", "Spray Blood drops", (int8*)&WaterDrops::sprayBlood, nil);
#endif
		}

		DebugMenuAddVarBool8("Graphics|Misc", "Blur PS2 Colour Filter", (int8_t*)&CPostEffects::m_bBlurColourFilter, nil);
		if(iCanHasSunGlare)
			menu.doglare = DebugMenuAddVarBool32("Graphics|Misc", "Sun Glare", &config->doglare, nil);
		menu.sunCoronaIntensity = DebugMenuAddVar("Graphics|Misc", "Sun Corona Intensity", &config->sunCoronaIntensity, nil, 0.01f, 0.0f, 10.0f);
		menu.sunCoreIntensity = DebugMenuAddVar("Graphics|Misc", "Sun Core Intensity", &config->sunCoreIntensity, nil, 0.01f, 0.0f, 10.0f);
		menu.sunStreakIntensity = DebugMenuAddVar("Graphics|Misc", "Sun Streak Intensity", &config->sunStreakIntensity, nil, 0.01f, 0.0f, 10.0f);
		menu.sunStreakSize = DebugMenuAddVar("Graphics|Misc", "Sun Streak Size", &config->sunStreakSize, nil, 0.01f, 0.0f, 10.0f);
		menu.leedsShininessMult = DebugMenuAddVar("Graphics|Misc", "Leeds Car Shininess", &config->leedsShininessMult, nil, 0.1f, 0.0f, 10.0f);
		menu.neoShininessMult = DebugMenuAddVar("Graphics|Misc", "Neo Car Shininess", &config->neoShininessMult, nil, 0.1f, 0.0f, 10.0f);
		menu.neoSpecularityMult = DebugMenuAddVar("Graphics|Misc", "Neo Car Specularity", &config->neoSpecularityMult, nil, 0.1f, 0.0f, 10.0f);
		menu.envShininessMult = DebugMenuAddVar("Graphics|Misc", "Env Car Shininess", &config->envShininessMult, nil, 0.1f, 0.0f, 10.0f);
		menu.envSpecularityMult = DebugMenuAddVar("Graphics|Misc", "Env Car Specularity", &config->envSpecularityMult, nil, 0.1f, 0.0f, 10.0f);
		menu.envPower = DebugMenuAddVar("Graphics|Misc", "Env Car Power", &config->envPower, nil, 1.0f, 0.0f, 2000.0f);
		menu.envFresnel = DebugMenuAddVar("Graphics|Misc", "Env Car Fresnel", &config->envFresnel, nil, 0.01f, 0.0f, 0.4f);
		menu.vehEnvIntensity = DebugMenuAddVar("Graphics|Misc", "Env Reflection Intensity", &config->vehEnvIntensity, nil, 0.01f, 0.0f, 0.4f);
		menu.ambientNightClamp = DebugMenuAddVarBool32("Graphics|Misc", "Night Ambient Clamp", &config->ambientNightClamp, nil);
		menu.vehChromeEnvThreshold = DebugMenuAddVar("Graphics|Misc", "Chrome Env Threshold", &config->vehChromeEnvThreshold, nil, 0.1f, 0.0f, 10.0f);
		menu.pbrIblAmbientWeight = DebugMenuAddVar("Graphics|Misc", "IBL Ambient Weight", &config->pbrIblAmbientWeight, nil, 0.05f, 0.0f, 2.0f);
		menu.tonemapAutoExposure = DebugMenuAddVarBool32("Graphics|Misc", "Frame-adaptive Tonemap", (int32*)&config->tonemapAutoExposure, nil);
		menu.tonemapAdaptSpeed = DebugMenuAddVar("Graphics|Misc", "Tonemap Adapt Speed", &config->tonemapAdaptSpeed, nil, 0.01f, 0.01f, 1.0f);
		menu.tonemapKeyStrength = DebugMenuAddVar("Graphics|Misc", "Tonemap Key Strength", &config->tonemapKeyStrength, nil, 0.05f, 0.0f, 1.0f);
		menu.tonemapMinExposure = DebugMenuAddVar("Graphics|Misc", "Tonemap Min Exposure", &config->tonemapMinExposure, nil, 0.05f, -0.5f, 0.5f);
		menu.tonemapMaxExposure = DebugMenuAddVar("Graphics|Misc", "Tonemap Max Exposure", &config->tonemapMaxExposure, nil, 0.05f, -0.5f, 1.0f);
		menu.fixGrassPlacement = DebugMenuAddVarBool32("Graphics|Misc", "Fix Grass Placement", &config->fixGrassPlacement, nil);
		menu.lightningIlluminatesWorld = DebugMenuAddVar("Graphics|Misc", "Lightning illuminates", &config->lightningIlluminatesWorld, nil, 1, 0, 1, lightningStr);
		if(menu.lightningIlluminatesWorld) DebugMenuEntrySetWrap(menu.lightningIlluminatesWorld, true);
		menu.coronaZtest = DebugMenuAddVar("Graphics|Misc", "Corona Z test", &config->coronaZtest, resetValues, 1, -1, 1, coronaStr);
		if(menu.coronaZtest) DebugMenuEntrySetWrap(menu.coronaZtest, true);

		menu.dualPassDefault = DebugMenuAddVarBool32("Graphics|Advanced", "Dual-pass Default", &config->dualPassDefault, nil);
		menu.dualPassBuilding = DebugMenuAddVarBool32("Graphics|Advanced", "Dual-pass Buildings", &config->dualPassBuilding, nil);
		menu.dualPassVehicle = DebugMenuAddVarBool32("Graphics|Advanced", "Dual-pass Vehicles", &config->dualPassVehicle, nil);
		menu.dualPassPed = DebugMenuAddVarBool32("Graphics|Advanced", "Dual-pass Peds", &config->dualPassPed, nil);
		menu.dualPassGrass = DebugMenuAddVarBool32("Graphics|Advanced", "Dual-pass Grass", &config->dualPassGrass, nil);
		menu.zwriteThreshold = DebugMenuAddVar("Graphics|Advanced", "Dual-pass Alpha Threshold", &config->zwriteThreshold, nil, 1, 0, 255, nil);
		//menu.zwriteThresholdGrass = DebugMenuAddVar("Graphics|Advanced", "Dual-pass Alpha Grass Threshold", &config->zwriteThresholdGrass, nil, 1, 0, 255, nil);
		//menu.zwriteThresholdPed = DebugMenuAddVar("Graphics|Advanced", "Dual-pass Alpha Ped Threshold", &config->zwriteThresholdPed, nil, 1, 0, 255, nil);
		menu.ps2ModulateBuilding = DebugMenuAddVarBool32("Graphics|Advanced", "PS2-modulate Buildings", &config->ps2ModulateBuilding, nil);
		menu.ps2ModulateGrass = DebugMenuAddVarBool32("Graphics|Advanced", "PS2-modulate Grass", &config->ps2ModulateGrass, nil);
		menu.infraredVision = DebugMenuAddVar("Graphics|Advanced", "Infrared vision", &config->infraredVision, nil, 1, 0, 1, ps2pcStr);
		if(menu.infraredVision) DebugMenuEntrySetWrap(menu.infraredVision, true);
		menu.nightVision = DebugMenuAddVar("Graphics|Advanced", "Night vision", &config->nightVision, nil, 1, 0, 1, ps2pcStr);
		if(menu.nightVision) DebugMenuEntrySetWrap(menu.nightVision, true);
		menu.grainFilter = DebugMenuAddVar("Graphics|Advanced", "Grain filter", &config->grainFilter, resetValues, 1, 0, 1, ps2pcStr);
		if(menu.grainFilter) DebugMenuEntrySetWrap(menu.grainFilter, true);

		//menu.rgb1Mult = DebugMenuAddVar("Graphics|Advanced", "RGB1 Mult", &config->rgb1Mult, resetValues, 1.0f, 0.0f, 10.0f);
		//menu.rgb2Mult = DebugMenuAddVar("Graphics|Advanced", "RGB2 Mult", &config->rgb2Mult, resetValues, 1.0f, 0.0f, 10.0f);

		menu.bYCbCrFilter = DebugMenuAddVarBool8("Graphics|ScreenFX", "Enable YCbCr tweak", (int8_t*)&config->bYCbCrFilter, resetValues);
		menu.lumaScale    = DebugMenuAddVar("Graphics|ScreenFX", "Y scale", &config->lumaScale, resetValues, 0.004f, 0.0f, 10.0f);
		menu.lumaOffset   = DebugMenuAddVar("Graphics|ScreenFX", "Y offset", &config->lumaOffset, resetValues, 0.004f, -1.0f, 1.0f);
		menu.cbScale      = DebugMenuAddVar("Graphics|ScreenFX", "Cb scale", &config->cbScale, resetValues, 0.004f, 0.0f, 10.0f);
		menu.cbOffset     = DebugMenuAddVar("Graphics|ScreenFX", "Cb offset", &config->cbOffset, resetValues, 0.004f, -1.0f, 1.0f);
		menu.crScale      = DebugMenuAddVar("Graphics|ScreenFX", "Cr scale", &config->crScale, resetValues, 0.004f, 0.0f, 10.0f);
		menu.crOffset     = DebugMenuAddVar("Graphics|ScreenFX", "Cr offset", &config->crOffset, resetValues, 0.004f, -1.0f, 1.0f);

		// SSAO Settings
		menu.ssaoEnable = DebugMenuAddVarBool32("Graphics|SSAO", "Enable SSAO", &config->ssaoEnable, nil);
		menu.ssaoRadius = DebugMenuAddVar("Graphics|SSAO", "SSAO Radius", &config->ssaoRadius, nil, 0.01f, 0.0f, 5.0f);
		menu.ssaoPower = DebugMenuAddVar("Graphics|SSAO", "SSAO Power", &config->ssaoPower, nil, 0.1f, 0.5f, 4.0f);
		menu.ssaoKernelSize = DebugMenuAddVar("Graphics|SSAO", "SSAO Kernel Size", &config->ssaoKernelSize, nil, 1.0f, 1.0f, 64.0f);
		menu.ssaoSampleCount = DebugMenuAddVar("Graphics|SSAO", "SSAO Sample Count", &config->ssaoSampleCount, nil, 1, 1, 64, nil);

		// SMAA Settings — single toggle
		menu.smaaEnable = DebugMenuAddVarBool32("Graphics|SMAA", "Enable SMAA", &config->smaaEnable, nil);

		// GTA IV rows are NOT duplicated here: the unified menu's Presets
		// combo ("GTA IV" -> ApplyPreset(PRESET_IV_PC)) and the separate
		// "GTA IV Grade" row (ivGradeEnable) are their single home - same
		// policy as the shadow family.

/*
		DebugMenuAddVarBool32("SkyGFX", "Timecycle usePC", &config->usePCTimecyc, nil);
		DebugMenuAddCmd("SkyGFX", "Timecycle PostFX Alpha *1", [](){
				Nop(0x5BBF6F, 2);
				Nop(0x5BBF83, 2);
			});
		DebugMenuAddCmd("SkyGFX", "Timecycle PostFX Alpha *2", [](){
				Patch<uint16>(0x5BBF6F, 0xC0DC);
				Patch<uint16>(0x5BBF83, 0xC0DC);
			});
		DebugMenuAddCmd("SkyGFX", "Load PS2 timecyc.dat", [](){ LoadTimecycle("timecyc.dat"); });
		DebugMenuAddCmd("SkyGFX", "Load PS2 timecyc_pc.dat", [](){ LoadTimecycle("timecyc_pc.dat"); });
*/

//#ifdef DEBUG
//		DebugMenuAddVar("Debug", "Mirror Z", &mirrorVal, fixMirrors, 0.05f, 200.0f, 250.0f);
//#endif

		hasMenu = true;
		//void privatepatches(void);
		//privatepatches();
	}
}

// ============================================================
// Unified Pipeline — ImGui debug menu + constants upload
// ============================================================

// DEAD CODE: This function is never called from anywhere in the codebase.
// The early return was added because the unified pipeline from the JuniorDjjr
// fork was never integrated. The implementation below is retained for reference
// in case the feature is revived. See docs/Future Features.md.
void UploadUnifiedConstants(IDirect3DDevice9 *device)
{
	return; // Not called — unified pipeline feature was never completed
	if(!config->unifiedEnable) return;
	if(!device) return;

	float vpW = 640, vpH = 480;
	D3DVIEWPORT9 vp;
	if(SUCCEEDED(device->GetViewport(&vp))){
		vpW = (float)vp.Width;
		vpH = (float)vp.Height;
	}

	float c37[4] = { vpW, vpH, 1.0f/vpW, 1.0f/vpH };
	device->SetPixelShaderConstantF(37, c37, 1);

	float c28[4] = { config->unifiedSatBoost, config->unifiedIblTintStrength, 0, 0 };
	device->SetPixelShaderConstantF(28, c28, 1);

	float c35[4] = {
		0.0f,	// unifiedShadowSoftness — removed (dead unified-pipe shadow block, cloud-system.md)
		0.0f,	// unifiedCloudShadowStr — removed (dead: never uploaded in production)
		0.0f,	// unifiedSunShadowStr — removed
		config->unifiedDayReduction
	};
	device->SetPixelShaderConstantF(35, c35, 1);

	float c36[4] = { config->unifiedVertexAOBoost, config->unifiedPointLightOverride, 0, 0 };
	device->SetPixelShaderConstantF(36, c36, 1);

	float c40[4] = {
		config->unifiedEnablePrePass ? 1.0f : 0.0f,
		config->unifiedEnableEdgeDetect ? 1.0f : 0.0f,
		config->unifiedEnableOcclusion ? 1.0f : 0.0f,
		1.0f
	};
	device->SetPixelShaderConstantF(40, c40, 1);

	float c41[4] = {
		0.0f,	// unifiedEnableStoredShadows — removed (dead unified-pipe shadow block)
		0.0f,	// unifiedEnableCloudShadows — removed (dead: no render consumer)
		0.0f,	// unifiedEnableSunShadows — removed
		config->unifiedEnableTimeOfDay ? 1.0f : 0.0f
	};
	device->SetPixelShaderConstantF(41, c41, 1);

	float c42[4] = {
		config->unifiedEnableVertexAO ? 1.0f : 0.0f,
		config->unifiedEnablePointLightOverride ? 1.0f : 0.0f,
		config->unifiedEnableIBL ? 1.0f : 0.0f,
		config->unifiedEnableIBLTint ? 1.0f : 0.0f
	};
	device->SetPixelShaderConstantF(42, c42, 1);

	float c43[4] = {
		config->unifiedEnableSurfaceWeights ? 1.0f : 0.0f,
		config->unifiedEnableGrading ? 1.0f : 0.0f,
		config->unifiedEnableGamma ? 1.0f : 0.0f,
		1.0f
	};
	device->SetPixelShaderConstantF(43, c43, 1);

	float c6[4] = { (float)config->unifiedVersion, 1.0f, 0, 0 };
	device->SetPixelShaderConstantF(6, c6, 1);
}

// debugMenuOpen is UI state that happens to live in Config. ModeManager's
// apply/restore replaces the WHOLE Config from a per-slot snapshot taken when
// the mode was latched - often while this window was closed, so the snapshot
// carries debugMenuOpen == 0. Letting that land closed the settings window on
// the frame after any mode click. The menu owns this flag; keep it across the
// apply and let ModeManager own every render key. No heap, no D3D, no state.
struct ModeKeepMenuOpen
{
	RwBool saved;
	ModeKeepMenuOpen(void) : saved(config ? config->debugMenuOpen : 0) {}
	~ModeKeepMenuOpen(void) { if(config) config->debugMenuOpen = saved; }
};

// ---- Profiler snapshot surface (src/core/diagnostics.cpp) ------------------
// diagnostics.h carries the declarations; this TU does not include it, so they
// are repeated here: plain C functions with caller-provided arrays, no struct
// has to be shared across TUs. PfNote writes the note ring these read back.
extern "C" {
	void PfNote(const char *fmt, ...);
	int  PfSnapshotNames(const char **names, float *cpuMs, float *cpuMin, float *cpuAvg,
	                     float *cpuMax, float *gpuMs, int max);
	void PfFrameInfo(float *ms, float *mn, float *avg, float *mx,
	                 long long *draws, long long *verts, long long *tris,
	                 int *psBinds, int *vsBinds);
	const float *PfFrameHistory(int *count);
	int  PfBindSnapshot(const char **tags, void **lastPS, void **lastVS,
	                    int *ps, int *vs, int max);
	int  PfNotesSnapshot(char *out, int outSize);
	void PfResetStats(void);
}

// Profiler row onEdit — the Config fields must reach the live globals the
// instrumented code reads (PF_SCOPE / PfFrame early-out on g_pfEnable).
void
profilerEnableRowEdit(void)
{
	g_pfEnable = config->profilerEnable ? 1 : 0;
	if(dbglog_throttle("pf_row_enable"))
		dbglog("[Menu] profiler enable=%ld", g_pfEnable);
}

void
profilerGpuRowEdit(void)
{
	g_pfGpuTimers = config->profilerGpuTimers ? 1 : 0;
	if(dbglog_throttle("pf_row_gpu"))
		dbglog("[Menu] profiler gpuTimers=%ld", g_pfGpuTimers);
}

// ============================================================
// Unified Pipeline — ImGui debug menu
// (the dead UploadUnifiedConstants constants-upload path was removed
// 2026-11-01, source-inventory §2 — the JuniorDjjr unified pipeline was
// never integrated)
// ============================================================

// Forward-declare ImGui's WndProc handler
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static bool unifiedImGuiInited = false;
static WNDPROC s_originalWndProc = nullptr;

static LRESULT CALLBACK ImGuiWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	// Quiet-window rule: while the settings window is closed, skip the ImGui
	// handler entirely instead of feeding it every window message (mouse
	// moves arrive hundreds of times a second) for a menu nobody is looking
	// at. DrawUnifiedDebugMenu skips the whole ImGui frame while closed, so
	// there is no queue to drain - and none piles up, because nothing is
	// added to it. config can be unbound before readIniFile runs (the
	// subclass outlives init), which also lands here.
	if(config && config->debugMenuOpen && unifiedImGuiInited && ImGui::GetCurrentContext()){
		ImGui::GetIO().SetAppAcceptingEvents(true);
		if(ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
			return 0;	// menu is open: ImGui owns the input
	}
	// Vanilla WM_ACTIVATEAPP race (gta_sa.exe+0x3480DB): during the logo/intro
	// the game calls VideoPlayer::GetMediaControl()->GetState(10,..) even when
	// the DirectShow media control is still NULL -> NULL deref at startup.
	// ImGui subclasses the window, so guard it here and drop that one focus
	// message until the media control exists. Both states are harmless to
	// skip focus handling for; all other messages (and all normal game states)
	// go through untouched.
	if(msg == WM_ACTIVATEAPP && (gGameState == 2 || gGameState == 4) && !g_pvMediaControl)
		return 0;
	if(!s_originalWndProc)
		return DefWindowProc(hWnd, msg, wParam, lParam);
	return CallWindowProc(s_originalWndProc, hWnd, msg, wParam, lParam);
}

// EARLIEST install - the only point that actually beats the crash. The game
// registers its WndProc as the window-class proc in WinMain's window-creation
// helper (0x7486A0): `mov dword ptr [esp+0x10], 0x747EB0` (gta_sa.exe 1.0 US;
// verified bytes C7 44 24 10 B0 7E 74 00). Patching that immediate from
// DllMain puts ImGuiWndProc in place BEFORE CreateWindowEx, so every message
// from window creation onward goes through the guard. This matters because
// the crash states (gGameState 2/4, logo/intro movie) run in WinMain's state
// machine before CGame::Initialise creates the D3D device - at that point
// d3d9device is still NULL, so the device-based installer below can never act
// in time (InitialiseGame_hook and afterStreamIni are both state-8, i.e.
// after the movies).
void UI_InstallWndProcGuardEarly(void)
{
	if(s_originalWndProc) return;
	const DWORD site = 0x7486C1;	// imm32 operand of WNDCLASS.lpfnWndProc
	const DWORD vanilla = 0x747EB0;	// game WndProc (WM_ACTIVATEAPP handler)
	if(*(const volatile DWORD*)site != vanilla){
		dbglog("[ovl] wndproc early install SKIPPED: 0x%08X holds 0x%08X (expect 0x%08X)",
		       site, *(const volatile DWORD*)site, vanilla);
		return;
	}
	s_originalWndProc = (WNDPROC)vanilla;	// latch first: keeps every install idempotent
	Patch<DWORD>(site, (DWORD)(DWORD_PTR)ImGuiWndProc);
	if(*(const volatile DWORD*)site != (DWORD)(DWORD_PTR)ImGuiWndProc){
		s_originalWndProc = nullptr;	// patch failed - let the device path retry
		return;
	}
	dbglog("[ovl] wndproc guard installed at class registration (0x%08X: 0x%08X -> %p)",
	       site, vanilla, (void*)ImGuiWndProc);
}

// Fallback install for loads where the class-registration patch above could
// not run (e.g. the ASI is injected after the window already exists). Never
// reaches the movie states on a normal startup - see the timeline note above.
// Called from afterStreamIni and InitialiseGame_hook (main.cpp) in addition
// to EnsureImGuiInit below; idempotent (s_originalWndProc latch), so double
// install is safe. Safe pre-ImGui: ImGuiWndProc only forwards to the ImGui
// handler when unifiedImGuiInited.
void UI_InstallWndProcGuard(IDirect3DDevice9 *device)
{
	if(s_originalWndProc || !device) return;
	D3DDEVICE_CREATION_PARAMETERS dcp;
	if(FAILED(device->GetCreationParameters(&dcp)) || !dcp.hFocusWindow) return;
	WNDPROC prev = (WNDPROC)SetWindowLongPtr(dcp.hFocusWindow, GWL_WNDPROC, (LONG_PTR)ImGuiWndProc);
	if(!prev){
		// Subclass failed: keep s_originalWndProc NULL so a later call retries.
		dbglog("[ovl] wndproc guard install FAILED (window=%p)", (void*)dcp.hFocusWindow);
		return;
	}
	s_originalWndProc = prev;
	dbglog("[ovl] wndproc guard installed early (window=%p)", (void*)dcp.hFocusWindow);
}

static void EnsureImGuiInit(IDirect3DDevice9 *device)
{
	if(unifiedImGuiInited) return;
	if(!device) return;
	if(ImGui::GetCurrentContext() == NULL)
		ImGui::CreateContext();
	ImGuiIO &io = ImGui::GetIO();
	// Null-guard the atlas BEFORE dereferencing it (CreateContext owns io.Fonts,
	// but never assume it succeeded).
	if(io.Fonts == NULL){
		if(dbglog_throttle("imgui_no_fonts"))
			dbglog("[ovl] font atlas MISSING after CreateContext (io.Fonts == NULL) - no ImGui text can render");
		return;
	}
	// ImGui 1.92 does NOT add a default font in CreateContext/BackendInit, and
	// the atlas TexData is built lazily on the first NewFrame(). Without an
	// explicit font the atlas has Fonts.Size == 0, so every frame is rejected
	// (see ImGuiDrawSurfaceValid) and the menu never appears. Add the built-in
	// bitmap font once, here, before any NewFrame.
	if(io.Fonts->Fonts.Size == 0)
		io.Fonts->AddFontDefault();
	// P3-8: park ImGui's own UI-state file (window size/pos, header open
	// state) next to skygfx.ini instead of the process CWD. asipath is set
	// by readIni before the first frame; if it is somehow empty, disable
	// persistence rather than litter the game dir with a bare imgui.ini.
	static char s_imguiIniPath[MAX_PATH];
	if(asipath[0]){
		snprintf(s_imguiIniPath, sizeof(s_imguiIniPath), "%sskygfx_imgui.ini", asipath);
		io.IniFilename = s_imguiIniPath;
	}else{
		io.IniFilename = NULL;
	}
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.MouseDrawCursor = true;  // GTA SA hides OS cursor — ImGui draws its own
	// Foundation theme (palette, metrics, ImGuiCol table). Installed
	// before any NewFrame/Begin, exactly once, so every window, child,
	// popup, table and tooltip inherits the same Aero glass style.
	DebugMenu_ApplyTheme();
	// Get game window handle for Win32 input. Bail out cleanly (without
	// latching either backend) if the device does not report one.
	D3DDEVICE_CREATION_PARAMETERS dcp;
	ZeroMemory(&dcp, sizeof(dcp));
	if(FAILED(device->GetCreationParameters(&dcp)) || !dcp.hFocusWindow){
		if(dbglog_throttle("imgui_no_hwnd"))
			dbglog("[ovl] imgui init deferred: device reports no focus window");
		return;
	}
	if(!ImGui_ImplWin32_Init(dcp.hFocusWindow)){
		dbglog("[ovl] imgui win32 backend init FAILED - will retry next frame");
		return;
	}
	// Tell the theme module the backend owns device objects now, so the
	// Reset wrapper in depthhook.cpp can invalidate/rebuild them. Only on
	// a successful init: the flag gates every ImGui device call.
	if(!ImGui_ImplDX9_Init(device)){
		ImGui_ImplWin32_Shutdown();	// keep retry clean (no half-init backend)
		dbglog("[ovl] imgui DX9 backend init FAILED - will retry next frame");
		return;
	}
	UI_ImGuiSetInitialized(true);
	// Subclass to forward input to ImGui (idempotent — usually already
	// installed early by UI_InstallWndProcGuard).
	UI_InstallWndProcGuard(device);
	// One-shot lifecycle receipt. The font atlas itself is built lazily by
	// the first ImGui::NewFrame(), and its D3D9 texture is created inside
	// ImGui_ImplDX9_RenderDrawData() (in ImGui 1.92 the backend's
	// CreateDeviceObjects() does no texture work). Log the backend state so
	// the later "[ovl] font atlas WxH tex=..." line can be correlated with
	// this init, and make a missing atlas impossible to miss.
	dbglog("[ovl] imgui init: device=%p fonts=%p fonts.Size=%d rendererHasTextures=%d window=%p",
	       (void*)device, (void*)io.Fonts, (int)io.Fonts->Fonts.Size,
	       (io.BackendFlags & ImGuiBackendFlags_RendererHasTextures) ? 1 : 0,
	       (void*)dcp.hFocusWindow);
	unifiedImGuiInited = true;
}

// Draw-surface validity: the ImGui font atlas texture is invalidated pre-Reset
// and rebuilt post-Reset (depthhook.cpp), and on a clean exit the game can
// release the device while our postfx hook still fires. Rendering with a lost
// device or a destroyed atlas produces psychedelic garbage on the menu. Skip
// the whole ImGui frame in that window. Conservative: WantCreate is allowed
// (the DX9 backend creates the texture on the first RenderDrawData call).
static bool ImGuiDrawSurfaceValid(IDirect3DDevice9 *device)
{
	if(!device || !unifiedImGuiInited) return false;
	HRESULT hr = device->TestCooperativeLevel();
	if(hr == D3DERR_DEVICELOST || hr == D3DERR_INVALIDCALL){
		if(dbglog_once("imgui_skip_dev"))
			dbglog("[ovl] menu skip: device lost/invalid (TestCooperativeLevel hr=0x%08X)",
			       (unsigned)hr);
		return false;
	}
	ImGuiIO &io = ImGui::GetIO();
	ImFontAtlas *atlas = io.Fonts;
	// Do NOT require atlas->TexData (or gate on ImTextureStatus_Destroyed /
	// WantCreate): in ImGui 1.92 the texture data is created lazily by the
	// first NewFrame()/RenderDrawData(), so TexData is NULL on the first frame
	// after init. Gating on it deadlocks the menu — Ctrl+4 toggles (the log
	// shows "Debug menu toggled: 1") but the frame is skipped forever and no
	// window ever appears. The device-lost test above is the real teardown
	// signal; a destroyed atlas is caught by !atlas / Fonts.Size == 0 (a font
	// must be added explicitly — EnsureImGuiInit calls AddFontDefault, ImGui
	// 1.92 does not add one itself), and the font-atlas tex is rebuilt
	// explicitly in UI_ImGuiCreateDeviceObjects() on Reset.
	if(!atlas || atlas->Fonts.Size == 0){
		if(dbglog_once("imgui_skip_atlas"))
			dbglog("[ovl] menu skip: atlas=%p fonts=%d (empty atlas — AddFontDefault did not run?)",
			       (void*)atlas, atlas ? (int)atlas->Fonts.Size : -1);
		return false;
	}
	return true;
}


// ============================================================
// Font-atlas diagnostics
// ============================================================
// One receipt per atlas texture generation (device-object creation): the
// first frame after init, and again after every DEVICE RESET recreate. The
// DX9 font texture is D3DPOOL_DEFAULT and dies on Reset; if the recreate
// path ever stops working, this line is the proof (tex=0000000000000000 or
// dims 0x0 / NOT READY) and every Menu/overlay glyph is garbage or blank.
static const void *s_ovLastAtlasTex = NULL;
static int s_ovLastAtlasW = -1;
static int s_ovLastAtlasH = -1;

static void
OvLogFontAtlas(const char *tag)
{
	if(ImGui::GetCurrentContext() == NULL)
		return;
	ImGuiIO &io = ImGui::GetIO();
	ImFontAtlas *atlas = io.Fonts;
	ImTextureData *tex = (atlas != NULL) ? atlas->TexData : NULL;
	const int w = (tex != NULL) ? tex->Width : 0;
	const int h = (tex != NULL) ? tex->Height : 0;
	const void *id = (tex != NULL) ? (void*)(intptr_t)tex->TexID : NULL;
	if(id == s_ovLastAtlasTex && w == s_ovLastAtlasW && h == s_ovLastAtlasH)
		return;	// same generation: stay one-shot
	s_ovLastAtlasTex = id;
	s_ovLastAtlasW = w;
	s_ovLastAtlasH = h;
	dbglog("[ovl] font atlas %dx%d tex=%p (%s, tag=%s fonts=%d font=%p)",
	       w, h, id,
	       (tex != NULL && w > 0 && h > 0 && id != NULL) ? "ready" : "NOT READY",
	       tag,
	       (atlas != NULL) ? atlas->Fonts.Size : 0,
	       (void*)ImGui::GetFont());
}

#define RB(x) reinterpret_cast<bool*>(&(x))

// F9 correlation-overlay runtime state, hoisted here so the Diagnostics
// section's row can bind it directly (DebugOverlayInit reads the INI key
// into this flag once at overlay init; DebugOverlayDraw polls it every
// frame, so a menu edit takes effect immediately). The Save INI writer
// (MenuWriteMissingIniKeys) persists the key, so it round-trips.
bool s_ovEnabled     = false;    // boot value read from INI (debugOverlay, default 0)

// ============================================================
// Named configs: files under <game>\configs\*.ini
// (Save as New Config / Saved configs selector)
// ============================================================
static char s_cfgNameBuf[MENUCORE_CFG_NAME_BUF] = "";
static bool s_cfgNewMode = false;	// "<new config...>" chosen: show the name box
static std::vector<std::string> s_cfgList;
static std::string s_cfgSel;

// Global settings filter (hides non-matching rows on every tab). The INI
// Keys tab keeps its own input too; both filters combine there.
char s_settingFilter[96] = "";
// "Changed only" (P3-1): hide rows still at their parser default. Combined
// with the text filter inside RowMatches, so every pane gets it for free.
bool s_filterChanged = false;

static void
RefreshCfgList(void)
{
	s_cfgList.clear();
	WIN32_FIND_DATAA fd;
	char pattern[MAX_PATH];
	snprintf(pattern, MAX_PATH, "%sconfigs\\*.ini", asipath);
	HANDLE h = FindFirstFileA(pattern, &fd);
	if(h == INVALID_HANDLE_VALUE)
		return;	// configs/ missing or empty — empty list, shown gracefully
	do{
		if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;
		std::string nm = fd.cFileName;
		size_t len = nm.size();
		if(len > 4 && _stricmp(nm.c_str() + len - 4, ".ini") == 0)
			nm.resize(len - 4);
		if(!nm.empty())
			s_cfgList.push_back(nm);
	}while(FindNextFileA(h, &fd));
	FindClose(h);
	std::sort(s_cfgList.begin(), s_cfgList.end());
}

// A13 (ch 84 step 1): the canonical named-config validator lives in
// menu_core.cpp (MenuCore_IsValidCfgName) and is called directly below: same
// 64-byte cap (MENUCORE_CFG_NAME_BUF), same ".", ".." and illegal-character
// rejection as the native page's bridge wrapper.

// Newest custom config resolution (Presets pane button): load the NEWEST
// file under <game>\configs\*.ini - the user's latest "Save as New Config".
// No configs directory yet (only skygfx.ini exists) => no-op: the current
// in-memory/INI state is kept. loadConfigFile re-runs readIniFile (incl. the
// envFresnel/vehEnvIntensity clamps) + refreshIni.
static void
LoadNewestCustomConfig(void)
{
	WIN32_FIND_DATAA fd;
	char pattern[MAX_PATH];
	snprintf(pattern, MAX_PATH, "%sconfigs\\*.ini", asipath);
	HANDLE h = FindFirstFileA(pattern, &fd);
	if(h == INVALID_HANDLE_VALUE){
		if(dbglog_throttle("preset_custom"))
			dbglog("[Menu] custom config: no configs\\*.ini found - keeping current state");
		return;
	}
	char newestPath[MAX_PATH] = "";
	FILETIME newest;
	ZeroMemory(&newest, sizeof(newest));
	do{
		if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;
		size_t len = strlen(fd.cFileName);
		if(len <= 4 || _stricmp(fd.cFileName + len - 4, ".ini") != 0)
			continue;
		if(newestPath[0] == '\0' || CompareFileTime(&fd.ftLastWriteTime, &newest) > 0){
			snprintf(newestPath, MAX_PATH, "%sconfigs\\%s", asipath, fd.cFileName);
			newest = fd.ftLastWriteTime;
		}
	}while(FindNextFileA(h, &fd));
	FindClose(h);
	if(newestPath[0] == '\0'){
		if(dbglog_throttle("preset_custom"))
			dbglog("[Menu] custom config: configs\\ empty - keeping current state");
		return;
	}
	loadConfigFile(newestPath);	// may overwrite config->preset; caller sets PRESET_CUSTOM after
	if(dbglog_throttle("preset_custom"))
		dbglog("[Menu] custom config loaded newest: %s", newestPath);
}

// ============================================================
// DEPLOYED-SETTINGS INVENTORY
//   Layout: ONE master-detail pair (no tab strips, nothing side-scrolls).
//   LEFT  s_menuSections — the section list, category-grouped
//     (Setup / Effects / World / Diagnostics / System / Reference), every
//     effect with a master switch carrying a colour-coded ON/OFF pill.
//   RIGHT the active section's pane: its SettingRow rows, or a custom body
//     (Switchboard, Presets, Profiler, INI Keys, All Settings).
//   The Switchboard section (tab "Main") carries the Unified pipeline ->
//   Rendering pipes -> Effects master switches -> Rendering features and
//   the folded detail groups (lighting, grass, sun, weather, dual-pass,
//   modulate, normal map/buffer, building reflection).
//   The PostFX section is the systematic post-processing checklist — ONE
//   individually-toggleable row per pass, grouped by effect, so a single
//   feature can be switched off at a time while hunting a full-screen black.
//   The Diagnostics section carries the debug readout switches (PostFX
//   dump, Forward+ debug view, F9 overlay, diagLevel verbosity).
//
// Goal (user): "I know what settings are actually deployed" — every key
// skygfx.ini can carry is listed in-game next to the INI key it maps to,
// and every edit writes the SAME variable readIniFile()/refreshIni() read,
// so F11 "Reload Inis" and this menu can never disagree.
//
// Rows whose INI key has NO live variable (startup-only patches, the
// load-time-only quality preset, keys readIniFile never parses) are listed
// GREYED so nothing is invisible.
//
// Rows are built lazily and REBUILT whenever `config` changes — `config`
// is a pointer that moves with the Config selector.
// ============================================================

// globals owned by main.cpp (non-static -> menu writes go through the very
// same variables readIniFile reads)
extern bool disableClouds, disableGamma, fixPcCarLight, privateHooks, forceWindShader;
extern int  transparentLockon, fixShadows, fixShadowDecalBias, fixShadowNearPlane;
extern int  explicitBuildingPipe_tmp;
// [General] NoiseQuality lives in a TU-static in main.cpp — accessors live
// in the debug-menu registration block of main.cpp.
extern int  menuGetNoiseQuality(void);
extern void menuSetNoiseQuality(int q);

// ============================================================
// Startup-only INI keys with no Config field (currently
// forwardPlusFallback, read once by forwardplus.cpp's FpFallbackEnabled).
// They are shown read-only with the value in the active INI file so a
// developer can see what the next launch will use instead of guessing.
// ============================================================
static bool
CurrentIniPath(char *out, int outSize)
{
	if(!out || outSize <= 0 || asipath[0] == '\0')
		return false;
	// Single slot -> filename mapping (shared with main.cpp readIni/saveConfig):
	// numConfigs==0 -> skygfx.ini, else slot k -> skygfx{k+1}.ini.
	IniPathForSlot(currentConfig, out, outSize);
	if(GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES)
		return true;
	// Older builds only had skygfx.ini; fall back so the row still shows a
	// real value instead of "missing".
	snprintf(out, outSize, "%sskygfx.ini", asipath);
	return GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES;
}

int
ReadCurrentIniInt(const char *key, int def)
{
	// The coverage/diagnostics views call this every frame for startup-only
	// keys; cache for 2 s so the menu never turns into a per-frame disk read.
	static char cachedKey[64] = "";
	static int cachedVal = 0;
	static DWORD cachedTick = 0;
	DWORD now = GetTickCount();
	if(!key) return def;
	if(strcmp(cachedKey, key) != 0 || now - cachedTick > 2000){
		char path[MAX_PATH];
		int v = def;
		if(CurrentIniPath(path, sizeof(path)))
			v = (int)GetPrivateProfileIntA("SkyGfx", key, def, path);
		strncpy(cachedKey, key, sizeof(cachedKey) - 1);
		cachedKey[sizeof(cachedKey) - 1] = '\0';
		cachedVal = v;
		cachedTick = now;
	}
	return cachedVal;
}

std::string
CurrentIniPathString(void)
{
	char path[MAX_PATH];
	if(CurrentIniPath(path, sizeof(path)))
		return std::string(path);
	return std::string("(INI path unavailable)");
}

// Left column of the main pane: the switchboard.
void
DrawMainPane(void)
{
	DrawGlassHeader("Main", ImVec2(0.0f, 28.0f));
	ImGui::TextDisabled("Switch effects on and off here.\nOpen an effect in the list to fine-tune its settings.");
	DrawAccentSeparator();
	DrawRowsForTab("Main", s_settingFilter);
}

// ============================================================
// SYSTEM tool pane bodies (GTA VI 7-tab map): Presets, Custom configs,
// Reset defaults, Modified settings, System tools.
// Moved here from the old Main-pane header block and the root action rows;
// every control keeps its original write/persist path.
// ============================================================
void
ImGuiTool_DrawPresets(void)
{
	if(!config){
		ImGui::TextDisabled("Settings unavailable");
		return;
	}
	// Preset list is driven by the shared preset table (presetNames[] in
	// presets_table.cpp), the same source the native Presets browser reads,
	// so names (incl. "Maximum (Default)" idx 14) and apply order never drift.
	int cur = config->preset;
	if(cur < 0 || cur >= NUM_PRESETS)
		cur = PRESET_CUSTOM;
	const char *curName = (cur >= 0 && cur < NUM_PRESETS && presetNames[cur])
		? presetNames[cur] : "Custom";
	ImGui::TextDisabled("Current preset: %s", curName);
	ImGui::PushItemWidth(360.0f);
	if(ImGui::BeginCombo("Preset##presetstyle", curName)){
		for(int i = 0; i < NUM_PRESETS; i++){
			const char *nm = presetNames[i] ? presetNames[i] : "?";
			const bool selected = (i == cur);
			if(ImGui::Selectable(nm, selected)){
				ApplyPreset(config, i);
				resetValues();
				derivePipelineFromPipes(config);
			}
			if(selected)
				ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
	ImGui::PopItemWidth();
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("Applies a complete preset. Saved with the configuration.");
	ImGui::Separator();
	if(ImGui::Button("Load newest custom config")){
		__try { LoadNewestCustomConfig(); }
		__except(EXCEPTION_EXECUTE_HANDLER){
			if(dbglog_throttle("preset_custom_load"))
				dbglog("[ImGuiMenu] custom config load raised an exception - kept current state");
		}
		if(config) config->preset = PRESET_CUSTOM;
	}
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("Loads the newest file under configs\\ as a custom configuration (no-op when none exist).");
	DrawAccentSeparator();
	ImGui::TextDisabled("Presets apply immediately. Use SYSTEM -> System tools -> Save settings to keep them.");
}

void
ImGuiTool_DrawCustomConfigs(void)
{
	if(!config){
		ImGui::TextDisabled("Settings unavailable");
		return;
	}
	ImGui::TextDisabled("Active profile: %d of %d", currentConfig, numConfigs);
	ImGui::PushItemWidth(200.0f);
	if(ImGui::BeginCombo("Custom config##cfg", s_cfgSel.empty() ? "(select config...)" : s_cfgSel.c_str())){
		RefreshCfgList();
		if(ImGui::Selectable("<new config...>", false)){
			s_cfgNewMode = true;
			s_cfgNameBuf[0] = 0;
		}
		for(int ci = 0; ci < (int)s_cfgList.size(); ci++){
			if(ImGui::Selectable(s_cfgList[ci].c_str(), s_cfgList[ci] == s_cfgSel)){
				s_cfgSel = s_cfgList[ci];
				s_cfgNewMode = false;
			}
		}
		if(s_cfgList.empty())
			ImGui::TextDisabled("(no saved configs)");
		ImGui::EndCombo();
	}
	ImGui::PopItemWidth();
	if(s_cfgNewMode || s_cfgNameBuf[0]){
		ImGui::SameLine();
		ImGui::PushItemWidth(140.0f);
		ImGui::InputText("##cfgname", s_cfgNameBuf, sizeof(s_cfgNameBuf));
		ImGui::PopItemWidth();
	}
	if(ImGui::Button("Save##cfgsave")){
		char cfgPath[MAX_PATH];
		if(s_cfgNewMode || s_cfgNameBuf[0]){
			if(MenuCore_IsValidCfgName(s_cfgNameBuf)){
				char cfgDir[MAX_PATH];
				snprintf(cfgDir, MAX_PATH, "%sconfigs", asipath);
				CreateDirectoryA(cfgDir, NULL);
				snprintf(cfgPath, MAX_PATH, "%sconfigs\\%s.ini", asipath, s_cfgNameBuf);
				saveConfigTo(cfgPath);
				MenuWriteMissingIniKeys(cfgPath);
				RefreshCfgList();
				s_cfgSel = s_cfgNameBuf;
				s_cfgNameBuf[0] = 0;
				s_cfgNewMode = false;
			}else if(dbglog_throttle("cfg_name_invalid")){
				dbglog("[Menu] Save: invalid config name rejected");
			}
		}else if(!s_cfgSel.empty() && MenuCore_IsValidCfgName(s_cfgSel.c_str())){
			snprintf(cfgPath, MAX_PATH, "%sconfigs\\%s.ini", asipath, s_cfgSel.c_str());
			saveConfigTo(cfgPath);
			MenuWriteMissingIniKeys(cfgPath);
		}
	}
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("Writes the current settings to configs\\<name>.ini.\nChoose <new config...> or type a name to create a new config; otherwise the selected config is overwritten.");
	ImGui::SameLine();
	if(ImGui::Button("Load##cfgload") && !s_cfgSel.empty() && MenuCore_IsValidCfgName(s_cfgSel.c_str())){
		char cfgPath[MAX_PATH];
		snprintf(cfgPath, MAX_PATH, "%sconfigs\\%s.ini", asipath, s_cfgSel.c_str());
		loadConfigFile(cfgPath);
	}
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("Loads the selected configs\\<name>.ini into the running game.");
	ImGui::Spacing();
	ImGui::TextDisabled("Custom configs are files under configs\\. Save settings writes the active profile.");
}

void
ImGuiTool_DrawResetDefaults(void)
{
	if(!config){
		ImGui::TextDisabled("Settings unavailable");
		return;
	}
	if(s_activeSection < 0 || s_activeSection >= kSectionCount)
		s_activeSection = 0;
	ImGui::TextDisabled("Choose a section, then reset the settings in that section to their defaults.");
	ImGui::PushItemWidth(320.0f);
	if(ImGui::BeginCombo("Section##resetsec",
			s_menuSections[s_activeSection].label ? s_menuSections[s_activeSection].label : "?")){
		for(int i = 0; i < kSectionCount; i++){
			const char *nm = s_menuSections[i].label ? s_menuSections[i].label : "?";
			char lid[128];
			snprintf(lid, sizeof(lid), "%s###resetsi_%d", nm, i);
			if(ImGui::Selectable(lid, i == s_activeSection))
				s_activeSection = i;
		}
		ImGui::EndCombo();
	}
	ImGui::PopItemWidth();
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("Target section for Reset section.");
	if(ImGui::Button("Reset section..."))
		ImGui::OpenPopup("ResetSectionConfirm");
	if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Resets every resettable setting in the chosen section to its default.\nYou will be asked to confirm first.");
	// Press-twice style confirm modal (same flow as the native reset confirm).
	if(ImGui::BeginPopupModal("ResetSectionConfirm", NULL, ImGuiWindowFlags_AlwaysAutoResize)){
		const MenuSection &sec = s_menuSections[s_activeSection];
		const SettingRow *targets[512];
		int targetN = 0;
		int considered = 0;
		std::vector<SettingRow> &rows = GetSettingRows();
		for(size_t i = 0; i < rows.size(); i++){
			const SettingRow &r = rows[i];
			if(!r.tab || !sec.id || strcmp(r.tab, sec.id) != 0)
				continue;
			if(RowHiddenByUiSkinGate(r))
				continue;
			if(!RowMatches(r, s_settingFilter))
				continue;
			if(RowIsGrey(r) || (!r.ptr && r.kind != RK_NOISEQ))
				continue;
			float dv;
			if(!RowDefaultValue(r, &dv))
				continue;
			considered++;
			if(RowIsChanged(r) && targetN < 512)
				targets[targetN++] = &r;
		}
		ImGui::Text("Reset %d changed setting(s) in \"%s\" to their defaults?",
			targetN, sec.label ? sec.label : "?");
		ImGui::TextDisabled(
			"Only settings shown in this section (current filter applied) that differ\n"
			"from their default are reset. Read-only settings are never touched.");
		ImGui::Separator();
		if(considered == 0){
			ImGui::TextDisabled("This section has no directly resettable settings.");
		}else if(targetN == 0){
			ImGui::TextDisabled("Nothing to reset - every setting is already at its default.");
		}else if(ImGui::Button("Reset", ImVec2(120, 0))){
			int n = 0;
			for(int i = 0; i < targetN; i++)
				if(targets[i] && ResetRowToDefault(*targets[i]))
					n++;
			dbglog("[Menu] reset section %s: %d row(s) -> parser defaults",
				sec.label ? sec.label : "?", n);
			PfNote("reset section %s (%d)", sec.label ? sec.label : "?", n);
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if(ImGui::Button("Cancel", ImVec2(120, 0)))
			ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::Spacing();
	ImGui::TextDisabled("To reset one setting at a time, right-click its control.");
}

void
ImGuiTool_DrawModifiedSettings(void)
{
	if(!config){
		ImGui::TextDisabled("Settings unavailable");
		return;
	}
	ImGui::PushItemWidth(320.0f);
	ImGui::InputTextWithHint("##settingfilter",
		"Search settings (key, label, group)...", s_settingFilter, sizeof(s_settingFilter));
	ImGui::PopItemWidth();
	ImGui::SameLine();
	if(ImGui::Button("Clear filter"))
		s_settingFilter[0] = '\0';
	ImGui::SameLine();
	ImGui::Checkbox("Changed only", &s_filterChanged);
	if(ImGui::IsItemHovered())
		ImGui::SetTooltip("Hides settings that still match their default value.\nFilters every tab. Settings with no known default always show.");
	ImGui::SameLine();
	ImGui::TextDisabled("Filters every tab.");
	DrawAccentSeparator();

	std::vector<SettingRow> &rows = GetSettingRows();
	const char *seen[512];
	int seenN = 0;
	int shown = 0;
	char curTab[64] = "", curGrp[128] = "";
	bool haveHeader = false, headerOpen = false;
	for(size_t i = 0; i < rows.size(); i++){
		const SettingRow &r = rows[i];
		if(!r.key)
			continue;
		// UI-look visibility gate (plan §2.2): the shared predicate is
		// permissive (ui_preset always shown in UI Settings), so nothing is
		// skipped today. Row stays in registry; gate only affects draw.
		if(RowHiddenByUiSkinGate(r))
			continue;
		if(!RowIsChanged(r))
			continue;
		if(!RowMatches(r, s_settingFilter))
			continue;
		bool dup = false;
		for(int k = 0; k < seenN; k++)
			if(seen[k] && strcmp(seen[k], r.key) == 0){ dup = true; break; }
		if(dup)
			continue;
		if(seenN < 512)
			seen[seenN++] = r.key;
		shown++;
		const char *t = r.tab ? r.tab : "";
		const char *g = r.grp ? r.grp : "";
		if(!haveHeader || strcmp(t, curTab) != 0 || strcmp(g, curGrp) != 0){
			strncpy(curTab, t, sizeof(curTab) - 1);
			curTab[sizeof(curTab) - 1] = '\0';
			strncpy(curGrp, g, sizeof(curGrp) - 1);
			curGrp[sizeof(curGrp) - 1] = '\0';
			haveHeader = true;
			char title[224];
			snprintf(title, sizeof(title), "%s / %s", curTab, curGrp);
			headerOpen = DrawGlassCollapsingHeader(title, true);
		}
		if(headerOpen)
			DrawSettingRow(r);
	}
	if(shown == 0)
		ImGui::TextDisabled("No modified settings match the current filter.");
	else
		ImGui::TextDisabled("%d modified key(s) listed", shown);
}

void
ImGuiTool_DrawSystemTools(void)
{
	if(!config){
		ImGui::TextDisabled("Settings unavailable");
		return;
	}
	if(ImGui::Button("Save settings")){
		PfNote("save INI (cfg %d)", currentConfig);
		// Write the ACTIVE slot (skygfx.ini when there are no numbered
		// configs, else skygfx{N+1}.ini) - the same file Reload/F11 and
		// every row read.
		char savePath[MAX_PATH];
		IniPathForSlot(currentConfig, savePath, sizeof(savePath));
		bool saved = saveConfigTo(savePath);
		MenuWriteMissingIniKeys(savePath);
		if(!saved)
			PfNote("save INI FAILED: %s", savePath);
	}
	if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Writes every setting to the active profile INI file.\nThis is what the game reads on the next launch.");
	ImGui::SameLine();
	if(ImGui::Button("Reload settings")){
		PfNote("reload INI");
		reloadAllInis();
	}
	if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Discards unsaved edits and reloads the INI files.");
	ImGui::SameLine();
	if(ImGui::Button("Apply to engine")){
		PfNote("apply to engine");
		resetValues();
	}
	if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("Pushes the values currently in the menu into the engine's cached copies.\nThis does not reset anything to defaults - use Reset defaults for that.");
	ImGui::Spacing();
	ImGui::TextDisabled("Save settings writes the active profile. Custom configs live under SYSTEM -> Custom configs.");
}

// Mode-chip row and its banner helpers were removed with the chip UI
// (2026-11-28) and the remaining dead definitions dropped 2026-12-20: no
// caller referenced kModeChips, ModeUiName, ModeHasChip, ModeChipLabel or
// ModeUpper. The mode/profile system itself stays in modeManager.h and the
// MODE-owned badge (DrawModeOwnedBadge) still reads it.

static void DebugOverlayAppendTextIfEnabled(void);

// True while a popup opened by the menu is still alive in ImGui's popup
// stack. A popup outlives config->debugMenuOpen (a combo or the reset
// confirmation can be open when the window is closed or toggled off), and
// ImGui retires an unsubmitted popup after a couple of frames - so the frame
// loop keeps running until this drains instead of leaving a stale popup to
// block input on the next open. No context => no popup possible.
static bool
MenuPopupStillAlive(void)
{
	if(!unifiedImGuiInited || ImGui::GetCurrentContext() == NULL)
		return false;
	return ImGui::IsPopupOpen(NULL, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
}

// ============================================================
// U6 (P4): top-tab cycling input — Q/E (keyboard) and L1/R1 (controller).
// Edge-triggered, skipped while a text field/popup is active, and bounded.
// XInput is resolved dynamically (no link dependency): xinput1_4/1_3/9_1_0
// are optional; when absent only keyboard cycling is active. One cached
// module handle per process (never per frame, no heap).
// ============================================================
struct XInputGamepadLocal {
	WORD  wButtons;
	BYTE  bLeftTrigger;
	BYTE  bRightTrigger;
	SHORT sThumbLX;
	SHORT sThumbLY;
	SHORT sThumbRX;
	SHORT sThumbRY;
};
struct XInputStateLocal {
	DWORD dwPacketNumber;
	XInputGamepadLocal Gamepad;
};
typedef DWORD (WINAPI *XInputGetStateLocal_t)(DWORD, XInputStateLocal *);
static HMODULE s_xinputModule = NULL;
static XInputGetStateLocal_t s_xinputGetState = NULL;
static bool s_xinputResolved = false;

static void ImGuiMenu_ResolveXInput(void)
{
	if(s_xinputResolved)
		return;
	s_xinputResolved = true;
	static const char *kXInputDlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
	for(int i = 0; i < 3; i++){
		HMODULE m = GetModuleHandleA(kXInputDlls[i]);
		bool owned = false;
		if(!m){
			m = LoadLibraryA(kXInputDlls[i]);
			owned = true;
		}
		if(!m)
			continue;
		FARPROC p = GetProcAddress(m, "XInputGetState");
		if(p){
			s_xinputModule = m;	// cached for process lifetime (fn ptr stays valid)
			s_xinputGetState = (XInputGetStateLocal_t)(void*)p;
			return;
		}
		if(owned)
			FreeLibrary(m);
	}
}

static void ImGuiMenu_PollTabInput(void)
{
	static WORD s_prevButtons = 0;
	static bool s_navReceipt = false;
	ImGuiIO &io = ImGui::GetIO();
	const bool blocked = io.WantTextInput ||
		ImGui::IsPopupOpen(NULL, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);

	// Poll pad state every frame the menu is open so the edge baseline stays
	// fresh even while a text field is focused.
	ImGuiMenu_ResolveXInput();
	WORD pressed = 0;
	if(s_xinputGetState){
		XInputStateLocal st;
		ZeroMemory(&st, sizeof(st));
		if(s_xinputGetState(0, &st) == 0){
			pressed = (WORD)(st.Gamepad.wButtons & ~s_prevButtons);
			s_prevButtons = st.Gamepad.wButtons;
		}else{
			s_prevButtons = 0;
		}
	}

	int delta = 0;
	if(!blocked){
		if(!io.KeyCtrl && !io.KeyAlt && !io.KeySuper){
			if(ImGui::IsKeyPressed(ImGuiKey_Q, false)) delta -= 1;
			if(ImGui::IsKeyPressed(ImGuiKey_E, false)) delta += 1;
		}
		if(pressed & 0x0100) delta -= 1;	// XINPUT_GAMEPAD_LEFT_SHOULDER (L1)
		if(pressed & 0x0200) delta += 1;	// XINPUT_GAMEPAD_RIGHT_SHOULDER (R1)
	}
	if(!s_navReceipt){
		s_navReceipt = true;
		dbglog("[ImGuiMenu] tabnav qe=1 l1r1=%d wrap=1",
			(s_xinputGetState != NULL && s_xinputModule != NULL) ? 1 : 0);
	}
	if(delta != 0)
		ImGuiMenu_TabCycle(delta);
}

void DrawUnifiedDebugMenu(IDirect3DDevice9 *device)
{
	if(!device) return;

	// PERF: while the menu is closed and none of its popups is still alive
	// there is nothing to draw - skip the ENTIRE ImGui frame (Win32/DX9
	// NewFrame, ImGui::NewFrame, Render, RenderDrawData) instead of building
	// and throwing away a frame on every call.
	//
	// State stays balanced by construction: ImGui_ImplDX9_NewFrame() touches
	// no device state, and the DX9 backend's save/restore
	// (CreateStateBlock(D3DSBT_ALL) .. Apply) lives entirely inside
	// ImGui_ImplDX9_RenderDrawData() - a skipped frame skips both halves
	// together. ImGuiWndProc keeps working without a frame: it checks
	// ImGui::GetCurrentContext(), and the input queue is gated while the
	// menu is closed. Font atlas and D3D9 textures stay lazy: EnsureImGuiInit
	// (and the first NewFrame/RenderDrawData that build the atlas texture)
	// only run once the menu is actually shown.
	const bool menuOpen = (config != NULL && config->debugMenuOpen);
	if(!menuOpen && !MenuPopupStillAlive())
		return;

	EnsureImGuiInit(device);
	if(!ImGuiDrawSurfaceValid(device)){
		if(dbglog_throttle("imgui_surface_skip"))
			dbglog("[ovl] menu frame skipped: device/atlas not drawable (reason logged once above)");
		return;
	}
	if(dbglog_once("menu_frame_ok"))
		dbglog("[ovl] menu frame drawable — ImGui frame will render (fonts=%d)",
		       (int)ImGui::GetIO().Fonts->Fonts.Size);

	ImGui_ImplWin32_NewFrame();
	ImGui_ImplDX9_NewFrame();
	// Same zero-delta guard as the standalone overlay frame: ImGui::NewFrame
	// asserts on DeltaTime <= 0, which back-to-back calls in one tick can hit.
	if(ImGui::GetIO().DeltaTime <= 0.0f)
		ImGui::GetIO().DeltaTime = 1.0f / 60.0f;
	ImGui::NewFrame();

	// Apply UI theme each frame (cheap) so preset/config changes take effect live.
	DebugMenu_ApplyTheme();
	{
		static char s_lastPreset[16] = "";
		static int s_lastSkin = -1;
		const char *preset = (config && config->uiPreset[0]) ? config->uiPreset : "SA";
		int skin = config ? config->customSkinning : 0;
		if(strncmp(s_lastPreset, preset, sizeof(s_lastPreset) - 1) != 0 || s_lastSkin != skin){
			strncpy(s_lastPreset, preset, sizeof(s_lastPreset) - 1);
			s_lastPreset[sizeof(s_lastPreset) - 1] = '\0';
			s_lastSkin = skin;
			if(dbglog_throttle("ImGuiMenu_skin"))
				dbglog("[ImGuiMenu] skin ui_preset=%s customSkinning=%d", s_lastPreset, s_lastSkin);
		}
	}

	if(menuOpen){
		bool open = true;

		// U6: Q/E + L1/R1 top-tab cycling (edge-triggered, text/popup gated).
		ImGuiMenu_PollTabInput();

		// Editor-style window: master-detail (section list left, settings
		// pane right). Feed last frame's size back so the window
		// can be enlarged freely but never shrunk below a usable minimum —
		// SetNextWindowSizeConstraints only clamps interactive resizes.
		static ImVec2 s_lastSize(0.0f, 0.0f);
		// Fit the active display (1080p or 640x448) without overflowing it;
		// keep the roomy master-detail size when the display allows.
		ImVec2 want = (s_lastSize.x > 0.0f) ? s_lastSize : ImVec2(1480.0f, 880.0f);
		const ImVec2 disp = ImGui::GetIO().DisplaySize;
		const float maxW = (disp.x > 320.0f) ? (disp.x - 16.0f) : 1464.0f;
		const float maxH = (disp.y > 240.0f) ? (disp.y - 16.0f) : 864.0f;
		float minW = 1120.0f, minH = 680.0f;
		if(minW > maxW) minW = maxW;
		if(minH > maxH) minH = maxH;
		if(want.x < minW) want.x = minW;
		if(want.y < minH) want.y = minH;
		if(want.x > maxW) want.x = maxW;
		if(want.y > maxH) want.y = maxH;
		if(want.x < 320.0f) want.x = 320.0f;
		if(want.y < 240.0f) want.y = 240.0f;
		ImGui::SetNextWindowSize(want, ImGuiCond_Always);
		if(ImGui::Begin("Graphics", &open)){
			s_lastSize = ImGui::GetWindowSize();

			// Root shell banner (native uses the same root title GRAPHICS).
			DrawGlassHeader("GRAPHICS", ImVec2(0.0f, 34.0f));
			DrawAccentSeparator();

			// Menu-side range guards (SSAO power, env/chrome, tonemap
			// exposure window) — see ClampMenuRanges().
			ClampMenuRanges();

			// One-shot style receipt (hash slot verified free: 24).
			if(config && dbglog_first("ImGuiMenu_style_once")){
				int rowCount = (int)GetSettingRows().size();
				dbglog("[ImGuiMenu] style spec=style-v1 tabs=%d sections=%d rows=%d debrand=1 ui_preset=%s customSkinning=%d",
					ImGuiMenu_TabCount(), kSectionCount, rowCount,
					(config->uiPreset[0] ? config->uiPreset : "SA"), config->customSkinning);
			}

			// GTA VI 7-tab strip (DISPLAY ... SYSTEM). Each tab lists its
			// sections and tool panes in the nav below.
			ImGuiMenu_DrawTabs();

			// Presets/mode-chip UI removed (2026-11-28): the mode/profile
			// system stays in the config layer but is no longer exposed in
			// the menu � the chip row + preset tab were fighting the live
			// config and causing regressions.

			// === Master-detail area ====================================
			// LEFT: the section list (category-grouped Selectables with
			// ON/OFF pills). RIGHT: the active section's pane. The old
			// two-level tab hierarchy (nine top-level tabs + the fourteen
			// -tab FittingPolicyScroll strip inside Main) is folded into
			// this pair - no tab strip side-scrolls any more, and every
			// section is one click / two arrow presses away.
			//
			// The area lives in a fixed-height child so the Save/Reload row
			// below is always on screen no matter which section is open;
			// scrolling happens inside the nav and detail children.
			// Space for the three action rows below (Save/Reload/Reset +
			// config name + saved-configs combo) plus the window padding.
			float tabH = ImGui::GetContentRegionAvail().y;
			if(tabH < 120.0f)
				tabH = 120.0f;
			ImGui::BeginChild("TabArea", ImVec2(0.0f, tabH), 0,
				ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

			// Clamp the selection against the registry (a stale session
			// index can never index past the table).
			if(s_activeSection < 0 || s_activeSection >= kSectionCount)
				s_activeSection = 0;

			DrawSectionNav();
			ImGui::SameLine();
			ImGui::BeginChild("DetailPane", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
			ImGuiMenu_DrawActivePane();
			ImGui::EndChild();	// DetailPane
			ImGui::EndChild();	// TabArea

			// Pipe-conjunction #4: re-derive every frame the menu is open,
			// AFTER all widgets above have written config — covers the
			// Main pane's building/vehicle/colour-filter combos and the
			// Style combo's ApplyPreset in one call. (ColourFilter_switch's
			// every-frame derive also covers these next frame; this makes
			// the update same-frame for save/display and matches the spec'd
			// call site.)
			derivePipelineFromPipes(config);

		}
		ImGui::End();
		if(!open) config->debugMenuOpen = 0;
	}

	// Correlation readout rides on THIS frame's foreground draw list while
	// the menu is open. DebugOverlayDraw suppresses its standalone frame in
	// that state, so the readout stays visible without a second ImGui frame
	// competing for the shared input-event queue. (Rendered at the menu's
	// draw point rather than screen-final - acceptable while the menu, which
	// is the thing being photographed alongside it, is itself drawn here.)
	// Popup-retirement frames (menu closed) must not append: with the menu
	// closed DebugOverlayDraw runs its own frame and owns the readout.
	if(menuOpen)
		DebugOverlayAppendTextIfEnabled();
	ImGui::Render();
	ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
	OvLogFontAtlas("menu");
}

// ============================================================
// ==== Debug correlation overlay (diagnostic readout) =========
// ============================================================
// One line, top-left: "F <frameId> | C 0x<code>". The SAME numbers are
// stamped by the debug-handl lane on EVERY skygfx_dbg.log line as
// [#<frameId>:<code>], so a photo of the screen can be matched to the
// log lines of that exact frame.
//
// Draw point: DebugOverlayDraw() runs at the very end of the
// DrawFinalEffects_pf thunk (main.cpp, the 0x53EBE9 hook) - after the
// whole PostFX chain (colour filter, tonemap, SMAA, YCbCr) - so the
// readout is never colour-filtered, tonemapped or blurred. With the debug
// menu CLOSED it runs its OWN ImGui frame (foreground draw-list text
// only, no window/panel) - the only ImGui frame of that frame. With the
// menu OPEN it must NOT run a second ImGui frame: both frames share one
// context and one input-event queue, and the second frame's NewFrame()
// drains that queue and consumes the menu's mouse-down edge
// (io.MouseClicked is a per-frame derivative; an edge spent in this
// windowless frame also latches io.MouseDownOwned=false, which then
// clears HoveredWindow in every menu frame while the button is held) -
// that is exactly how menu clicks died. While the menu is open the
// readout is instead appended to the menu frame's foreground draw list
// (DebugOverlayAppendTextIfEnabled, called from DrawUnifiedDebugMenu
// before its Render), so it stays visible either way.
//
// Toggle:  INI  [SkyGfx] debugOverlay = 0/1  (default 0 = OFF — the full
//          ImGui frame every game frame measured 3-7% CPU before the
//          4 Hz throttle below; F9 still toggles at runtime, and the
//          menu's Save INI writer persists the flag)
//          hotkey F9 (edge-triggered)
// F9 audited free in this repo: F5 = config->keys[0], F8 = main.cpp,
// F10 = postfx dump arming, F4/F7 commented out, Ctrl+4 = debug menu.
//
// TODO(debug-handl lane): DebugFrameId()/DebugFrameCode() move into
// src/core/debug_handl.h when that lane lands. The local decls below are
// a deliberate stand-in (identical redeclaration stays legal C++).
unsigned DebugFrameId(void);
unsigned DebugFrameCode(void);

#define DEBUG_OVERLAY_HOTKEY    VK_F9

static bool s_ovInited      = false;
// (s_ovEnabled is defined at the top of this file so BuildSettingRows can
//  bind the Diagnostics row to it; s_ovKeyPrevDown stays overlay-local.)
static bool s_ovKeyPrevDown = false;

// ---- 4 Hz standalone-frame throttle (see DebugOverlayDraw) -----------
// The standalone overlay used to run a COMPLETE ImGui frame per game frame
// (Win32/DX9 NewFrame + NewFrame + Render + RenderDrawData incl. a full DX9
// state-block capture) just to draw one ~160-char line; its own notes
// measured 3-7% CPU. The readout is a diagnostic instrument, not an
// animation: it is rebuilt at most 4x per second. Between rebuilds the
// previous frame's vertices are still valid and are re-submitted as-is
// (no NewFrame/Render at all), so the line stays on screen every frame.
static char        s_ovText[160];         // last formatted readout line
static bool        s_ovTextValid   = false;
static double      s_ovTextStampMs = 0.0; // perfNow() of the last format
static ImDrawData *s_ovCachedDraw  = NULL; // ImGui::GetDrawData() of the cached frame
static int         s_ovCachedFrame = -1;  // ImGui::GetFrameCount() at cache time
// FPS readout: 500 ms rolling average, fed once per game frame from
// DebugOverlayDraw - NOT per 4 Hz rebuild, which would report "4 FPS".
static float       s_ovFps        = 0.0f;

// Runtime toggle (also callable from a main.cpp key-routing hunk if the
// orchestrator prefers polling there instead of inside the draw call).
void
DebugOverlayToggle(void)
{
	s_ovEnabled = !s_ovEnabled;
	s_ovTextValid = false;	// force a fresh format/frame on re-enable
	dbglog("[ovl] correlation overlay toggled -> %d", s_ovEnabled);
}

static void
DebugOverlayInit(void)
{
	if(s_ovInited) return;
	s_ovInited = true;
	// Same mechanism as the other debug flags: read the active
	// skygfx*.ini once, at overlay init. Default 0 = OFF (PERF R2: the
	// always-on ImGui frame cost 3-7% CPU per game frame; the standalone
	// frame is now throttled to 4 Hz, see DebugOverlayDraw).
	char path[MAX_PATH];
	int v = 0;
	if(CurrentIniPath(path, sizeof(path)))
		v = (int)GetPrivateProfileIntA("SkyGfx", "debugOverlay", 0, path);
	s_ovEnabled = (v != 0);
	dbglog("[ovl] correlation overlay init: enabled=%d (F9 toggles; INI debugOverlay)", s_ovEnabled);
}

// Build fingerprint watermark (2026-12-04): ties every screenshot to the exact
// binary (compile date/time) plus the frame id/code. __DATE__ is "Mmm dd yyyy",
// __TIME__ "hh:mm:ss" -- compacted to "B MM-DD hh:mm".
static const char *
DebugBuildStamp(void)
{
	// REAL build time: the ASI file's last-write time (the TU compile date
	// was stale whenever this file was not the one recompiled in a build).
	extern HMODULE dllModule;
	static char s[24];
	if(!s[0]){
		char path[MAX_PATH] = {};
		DWORD n = dllModule ? GetModuleFileNameA(dllModule, path, MAX_PATH) : 0;
		WIN32_FILE_ATTRIBUTE_DATA fad = {};
		if(n && GetFileAttributesExA(path, GetFileExInfoStandard, &fad)){
			SYSTEMTIME st;
			FileTimeToSystemTime(&fad.ftLastWriteTime, &st);
			snprintf(s, sizeof(s), "B %02d-%02d %02d:%02d",
				st.wMonth, st.wDay, st.wHour, st.wMinute);
		}else{
			snprintf(s, sizeof(s), "B unknown");
		}
	}
	return s;
}

static void
DebugWallClockStamp(char *out, size_t cap)
{
	if(!out || cap == 0) return;
	SYSTEMTIME st;
	GetLocalTime(&st);
	snprintf(out, cap, "T %02d:%02d:%02d.%03d", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
}

// Feed the FPS estimator once per game frame. Kept out of the format/draw
// throttle: counting only the 4 Hz rebuilds would report "4 FPS".
static void
DebugOverlayTickFps(void)
{
	static ULONGLONG s_fpsTick = 0;
	static unsigned s_fpsFrames = 0;
	ULONGLONG now = GetTickCount64();
	s_fpsFrames++;
	if(!s_fpsTick)
		s_fpsTick = now;
	ULONGLONG elapsed = now - s_fpsTick;
	if(elapsed >= 500){
		s_ovFps = (float)s_fpsFrames * 1000.0f / (float)elapsed;
		s_fpsFrames = 0;
		s_fpsTick = now;
	}
}

static void
DebugOverlayFormatText(char *out, size_t cap)
{
	if(!out || cap == 0) return;
	char wallclock[24];
	DebugWallClockStamp(wallclock, sizeof(wallclock));
	snprintf(out, cap, "%s | %s | %.0f FPS | F %u | C 0x%04X",
		DebugBuildStamp(), wallclock, s_ovFps, DebugFrameId(), DebugFrameCode());
}

// Append the "F <id> | C 0x<code>" readout to the CURRENT ImGui frame's
// foreground draw list (top-left, 1px outline - same style as the standalone
// overlay below). Called from DrawUnifiedDebugMenu right before its Render
// while the debug menu is open; must only run between NewFrame and Render of
// an existing frame. No frame machinery here - no EnsureImGuiInit, no
// NewFrame, no Render (the caller's frame owns all of that).
static void
DebugOverlayAppendTextIfEnabled(void)
{
	DebugOverlayInit();
	if(!s_ovEnabled) return;

	char txt[160];
	DebugOverlayFormatText(txt, sizeof(txt));

	// Small monospace, top-left. The default ImGui font (ProggyClean) is a
	// monospace bitmap face; 14 px keeps the readout tiny but photo-legible.
	ImDrawList *dl = ImGui::GetForegroundDrawList();
	ImFont *font = ImGui::GetFont();
	ImFontAtlas *atlas = ImGui::GetIO().Fonts;
	// Never submit glyphs without a live font + atlas texture. A null font,
	// an empty atlas or a texture that has not been recreated after a device
	// Reset makes AddText() sample garbage (boxes/blank) or assert.
	if(dl == NULL || font == NULL || atlas == NULL ||
	   atlas->Fonts.Size == 0 || atlas->TexData == NULL)
		return;
	const float fs = 14.0f;
	const ImVec2 pos(12.0f, 10.0f);
	// 1 px full outline (8 offsets), near-black: contrast on bright sky
	// comes from the outline, on dark night from the light core. No panel,
	// no box - this is a diagnostic instrument, not a menu.
	const ImU32 shadow = IM_COL32(0, 0, 0, 235);
	for(int dy = -1; dy <= 1; dy++)
		for(int dx = -1; dx <= 1; dx++)
			if(dx != 0 || dy != 0)
				dl->AddText(font, fs, ImVec2(pos.x + (float)dx, pos.y + (float)dy), shadow, txt);
	dl->AddText(font, fs, pos, IM_COL32(238, 244, 232, 255), txt);
}

void
DebugOverlayDraw(IDirect3DDevice9 *device)
{
	// Hotkey first, so the overlay can be brought back while hidden. Polled
	// every frame, menu open or closed: GetAsyncKeyState is a passive status
	// query - it consumes nothing and cannot swallow menu key events, and F9
	// is audited free of menu/game keys (see the F9 audit note above).
	{
		const bool down = (GetAsyncKeyState(DEBUG_OVERLAY_HOTKEY) & 0x8000) != 0;
		if(down && !s_ovKeyPrevDown)
			DebugOverlayToggle();
		s_ovKeyPrevDown = down;
	}
	// Once per game frame, before every early return: the FPS average
	// counts game frames, not 4 Hz rebuilds.
	DebugOverlayTickFps();
	if(!device) return;
	DebugOverlayInit();
	if(!s_ovEnabled) return;
	// Menu open -> the menu's own ImGui frame already carried the readout
	// (DebugOverlayAppendTextIfEnabled from DrawUnifiedDebugMenu). Do NOT
	// run a second ImGui frame here: it would drain the shared input-event
	// queue and consume the menu's mouse-down edge, killing menu clicks
	// (full mechanism in the section header comment above). With the menu
	// closed this standalone frame is the only ImGui frame of the frame, so
	// it is safe - and running it is the overlay's whole purpose.
	if(config && config->debugMenuOpen) return;
	EnsureImGuiInit(device);
	if(!ImGuiDrawSurfaceValid(device)) return;

	// ---- 4 Hz throttle: re-format at most every 250 ms --------------
	// The readout's inputs (wall clock ms, frame id/code) change every
	// frame, so an unconditional format would rebuild every frame and
	// defeat the throttle. perfNow() is the QPC clock in ms.
	const double nowMs = perfNow();
	if(!s_ovTextValid || (nowMs - s_ovTextStampMs) >= 250.0){
		char txt[160];
		DebugOverlayFormatText(txt, sizeof(txt));
		s_ovTextStampMs = nowMs;
		s_ovTextValid = true;
		if(strcmp(txt, s_ovText) != 0){
			strncpy(s_ovText, txt, sizeof(s_ovText) - 1);
			s_ovText[sizeof(s_ovText) - 1] = '\0';
			s_ovCachedDraw = NULL;	// new text -> must run a fresh frame
		}
	}

	// Text unchanged and no other ImGui frame ran since the cache was
	// taken: the cached vertices are still valid (nothing resets the draw
	// lists between NewFrame/Render), so re-submit them and skip
	// Win32/DX9 NewFrame, NewFrame and Render - the expensive part.
	// ImGui::GetFrameCount() is the invalidation guard: our own frames and
	// the debug menu's frames both bump it, and a menu frame recycles the
	// draw-list buffers the cached ImDrawData points into.
	if(s_ovCachedDraw != NULL && s_ovCachedDraw->Valid &&
	   s_ovCachedFrame == ImGui::GetFrameCount()){
		ImGui_ImplDX9_RenderDrawData(s_ovCachedDraw);
		return;
	}

	// Standalone ImGui frame - foreground draw-list text only. This frame
	// must leave cursor behaviour untouched: GTA SA hides the OS cursor
	// and the menu draws its own software cursor only while it is open.
	ImGuiIO &io = ImGui::GetIO();
	const bool prevDrawCursor = io.MouseDrawCursor;
	const ImGuiConfigFlags prevFlags = io.ConfigFlags;
	io.MouseDrawCursor = false;
	io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
	ImGui_ImplWin32_NewFrame();
	ImGui_ImplDX9_NewFrame();
	// Back-to-back frames (menu + overlay) can see a 0-tick QPC delta;
	// ImGui::NewFrame asserts on DeltaTime <= 0. Still reachable on the
	// frame where the menu closes mid-frame (menu frame ran, then this one).
	if(io.DeltaTime <= 0.0f) io.DeltaTime = 1.0f / 60.0f;
	ImGui::NewFrame();

	// Small monospace, top-left. The default ImGui font (ProggyClean) is a
	// monospace bitmap face; 14 px keeps the readout tiny but photo-legible.
	// Same atlas guard as the menu-open path: with no built font / no atlas
	// texture the readout would be boxes or blank - skip it, but still close
	// the frame below (NewFrame without Render trips ImGui's frame assert).
	ImDrawList *dl = ImGui::GetForegroundDrawList();
	ImFont *font = ImGui::GetFont();
	ImFontAtlas *atlas = ImGui::GetIO().Fonts;
	const bool atlasOk = (dl != NULL && font != NULL && atlas != NULL &&
	                      atlas->Fonts.Size > 0 && atlas->TexData != NULL);
	const float fs = 14.0f;
	const ImVec2 pos(12.0f, 10.0f);
	// 1 px full outline (8 offsets), near-black: contrast on bright sky
	// comes from the outline, on dark night from the light core. No panel,
	// no box - this is a diagnostic instrument, not a menu.
	const ImU32 shadow = IM_COL32(0, 0, 0, 235);
	if(atlasOk){
		for(int dy = -1; dy <= 1; dy++)
			for(int dx = -1; dx <= 1; dx++)
				if(dx != 0 || dy != 0)
					dl->AddText(font, fs, ImVec2(pos.x + (float)dx, pos.y + (float)dy), shadow, s_ovText);
		dl->AddText(font, fs, pos, IM_COL32(238, 244, 232, 255), s_ovText);
	}

	ImGui::Render();
	ImDrawData *dd = ImGui::GetDrawData();
	ImGui_ImplDX9_RenderDrawData(dd);
	// Cache for the frames until the next 250 ms window: still valid until
	// the next NewFrame (ours or the menu's - GetFrameCount detects both).
	s_ovCachedDraw = dd;
	s_ovCachedFrame = ImGui::GetFrameCount();
	OvLogFontAtlas("overlay");
	io.MouseDrawCursor = prevDrawCursor;
	io.ConfigFlags = prevFlags;
}


// ============================================================
// BACKPORT support implementations (menu-side only).
// Everything in this block is a stub or a pure-ImGui draw helper:
// no render pipeline reads it.
// ============================================================

// ---- Theme (debugmenu_theme.h) --------------------------------
// Style Spec v1 (docs/reports/gta6-menu-visual-research.md): vi-night ground,
// vi-panel panels, cream/lavender text, pastel state markers, sunset accent.
const DmPalette g_dmPalette = {
	0x0D0C1A,	// bgDeep (vi-night)
	0x141326,	// bgPanel (vi-panel solid)
	0x1F1F38,	// bgRaised (vi-dusk-top)
	0x2C2B4A,	// bgHover
	0x38365C,	// bgActive
	0xCCC2F5,	// border (lavender)
	0xCCC2F5,	// borderLight (lavender)
	0xCCC2F5,	// separator (lavender; low alpha at draw)
	0xFFF9CB,	// textPrimary (vi-text-title cream)
	0xCCC2F5,	// textSecondary (vi-text-body lavender)
	0x55516E,	// textDisabled
	0xFF885F,	// accent (sunset tangerine)
	0xFFA948,	// accentHover (sunset amber)
	0xCC46A0,	// accentDim (sunset flamingo)
	0xE6FFA3,	// ok (vi-lime)
	0xFFD4A8,	// warn (vi-peach)
	0xFF8C70,	// error (vi-coral)
	0xB8F0EA,	// info (vi-aqua)
	0xFFF9CB,	// glassSheen (cream)
	0x000000,	// shadow
};

const DmMetrics g_dmMetrics = {
	4.0f, 4.0f, 3.0f, 3.0f, 3.0f, 3.0f,	// modest roundings
	1.0f, 1.0f, 12.0f,			// border sizes, scrollbar
	ImVec2(8.0f, 5.0f),			// itemSpacing
	ImVec2(12.0f, 10.0f),			// windowPadding
	ImVec2(8.0f, 4.0f),			// framePadding
	ImVec2(10.0f, 6.0f),			// headerPadding
};

ImVec4 DmCol(ImU32 rgb, float alpha)
{
	return ImVec4(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f,
	              (rgb & 0xFF) / 255.0f, alpha);
}

ImU32 DmColU32(ImU32 rgb, float alpha)
{
	int a = (int)(alpha * 255.0f + 0.5f);
	if(a < 0) a = 0;
	if(a > 255) a = 255;
	return (rgb & 0x00FFFFFF) | ((ImU32)a << 24);
}

ImU32 DmMix(ImU32 a, ImU32 b, float t)
{
	float r = ((a >> 16) & 0xFF) * (1.0f - t) + ((b >> 16) & 0xFF) * t;
	float g = ((a >> 8) & 0xFF) * (1.0f - t) + ((b >> 8) & 0xFF) * t;
	float bl = (a & 0xFF) * (1.0f - t) + (b & 0xFF) * t;
	return ((ImU32)(r + 0.5f) << 16) | ((ImU32)(g + 0.5f) << 8) | (ImU32)(bl + 0.5f);
}

static void UiTheme_Apply(const Config *cfg)
{
	ImGuiStyle &st = ImGui::GetStyle();
	st.WindowRounding = g_dmMetrics.windowRounding;
	st.ChildRounding = g_dmMetrics.childRounding;
	st.FrameRounding = g_dmMetrics.frameRounding;
	st.GrabRounding = g_dmMetrics.grabRounding;
	st.TabRounding = g_dmMetrics.tabRounding;
	st.WindowBorderSize = g_dmMetrics.windowBorderSize;
	st.FrameBorderSize = g_dmMetrics.frameBorderSize;
	st.ScrollbarSize = g_dmMetrics.scrollbarSize;
	st.ItemSpacing = g_dmMetrics.itemSpacing;
	st.WindowPadding = g_dmMetrics.windowPadding;
	st.FramePadding = g_dmMetrics.framePadding;
	ImVec4 *c = st.Colors;

	const bool useV = (cfg && cfg->uiPreset[0] == 'V' && cfg->uiPreset[1] == '\0');
	if(useV){
		// Style Spec v1 token table (vi-*). Alpha values follow the research spec
		// (panel 0.88, border 0.22, divider 0.14, selected bar 0.16).
		const ImVec4 night(13.0f / 255.0f, 12.0f / 255.0f, 26.0f / 255.0f, 1.0f);
		const ImVec4 duskTop(31.0f / 255.0f, 31.0f / 255.0f, 56.0f / 255.0f, 1.0f);
		const ImVec4 panel(20.0f / 255.0f, 19.0f / 255.0f, 38.0f / 255.0f, 1.0f);
		const ImVec4 lav(204.0f / 255.0f, 194.0f / 255.0f, 245.0f / 255.0f, 1.0f);
		const ImVec4 cream(1.0f, 249.0f / 255.0f, 203.0f / 255.0f, 1.0f);
		c[ImGuiCol_WindowBg] = ImVec4(panel.x, panel.y, panel.z, 0.97f);
		c[ImGuiCol_ChildBg] = ImVec4(panel.x, panel.y, panel.z, 0.88f);
		c[ImGuiCol_PopupBg] = ImVec4(panel.x, panel.y, panel.z, 0.98f);
		c[ImGuiCol_Border] = ImVec4(lav.x, lav.y, lav.z, 0.22f);
		c[ImGuiCol_FrameBg] = ImVec4(duskTop.x, duskTop.y, duskTop.z, 1.0f);
		c[ImGuiCol_FrameBgHovered] = ImVec4(cream.x, cream.y, cream.z, 0.08f);
		c[ImGuiCol_FrameBgActive] = ImVec4(cream.x, cream.y, cream.z, 0.14f);
		c[ImGuiCol_Text] = ImVec4(lav.x, lav.y, lav.z, 1.0f);
		c[ImGuiCol_TextDisabled] = ImVec4(lav.x, lav.y, lav.z, 0.72f);
		c[ImGuiCol_Button] = ImVec4(duskTop.x, duskTop.y, duskTop.z, 1.0f);
		c[ImGuiCol_ButtonHovered] = ImVec4(cream.x, cream.y, cream.z, 0.10f);
		c[ImGuiCol_ButtonActive] = ImVec4(cream.x, cream.y, cream.z, 0.18f);
		c[ImGuiCol_Header] = ImVec4(cream.x, cream.y, cream.z, 0.16f);
		c[ImGuiCol_HeaderHovered] = ImVec4(cream.x, cream.y, cream.z, 0.09f);
		c[ImGuiCol_HeaderActive] = ImVec4(cream.x, cream.y, cream.z, 0.24f);
		c[ImGuiCol_CheckMark] = cream;
		c[ImGuiCol_SliderGrab] = ImVec4(255.0f / 255.0f, 136.0f / 255.0f, 95.0f / 255.0f, 0.90f);
		c[ImGuiCol_SliderGrabActive] = ImVec4(255.0f / 255.0f, 169.0f / 255.0f, 72.0f / 255.0f, 1.0f);
		c[ImGuiCol_Separator] = ImVec4(lav.x, lav.y, lav.z, 0.14f);
		c[ImGuiCol_SeparatorHovered] = ImVec4(lav.x, lav.y, lav.z, 0.28f);
		c[ImGuiCol_SeparatorActive] = ImVec4(lav.x, lav.y, lav.z, 0.40f);
		c[ImGuiCol_TitleBg] = ImVec4(panel.x, panel.y, panel.z, 1.0f);
		c[ImGuiCol_TitleBgActive] = ImVec4(duskTop.x, duskTop.y, duskTop.z, 1.0f);
		c[ImGuiCol_ScrollbarBg] = ImVec4(night.x, night.y, night.z, 0.60f);
		c[ImGuiCol_ScrollbarGrab] = ImVec4(lav.x, lav.y, lav.z, 0.28f);
		c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(lav.x, lav.y, lav.z, 0.45f);
		c[ImGuiCol_ScrollbarGrabActive] = ImVec4(255.0f / 255.0f, 136.0f / 255.0f, 95.0f / 255.0f, 0.85f);
		c[ImGuiCol_Tab] = ImVec4(duskTop.x, duskTop.y, duskTop.z, 1.0f);
		c[ImGuiCol_TabHovered] = ImVec4(cream.x, cream.y, cream.z, 0.10f);
		c[ImGuiCol_TabActive] = ImVec4(cream.x, cream.y, cream.z, 0.16f);
	}else{
		// San Andreas classic (default): title/selected cream-blue (172,203,241),
		// normal text (74,90,107), disabled (14,30,47), background dark navy (19,25,32).
		// Readable contrast is preserved by using the cream-blue as primary text/accent
		// and the muted grey-blue as disabled/secondary on the dark navy background.
		const ImVec4 bg(19.0f / 255.0f, 25.0f / 255.0f, 32.0f / 255.0f, 1.0f);
		const ImVec4 panel(24.0f / 255.0f, 30.0f / 255.0f, 40.0f / 255.0f, 1.0f);
		const ImVec4 frame(34.0f / 255.0f, 42.0f / 255.0f, 54.0f / 255.0f, 1.0f);
		const ImVec4 sel(172.0f / 255.0f, 203.0f / 255.0f, 241.0f / 255.0f, 1.0f);
		const ImVec4 text(190.0f / 255.0f, 210.0f / 255.0f, 230.0f / 255.0f, 1.0f);
		const ImVec4 muted(74.0f / 255.0f, 90.0f / 255.0f, 107.0f / 255.0f, 1.0f);
		const ImVec4 dim(48.0f / 255.0f, 60.0f / 255.0f, 74.0f / 255.0f, 1.0f);
		c[ImGuiCol_WindowBg] = ImVec4(bg.x, bg.y, bg.z, 0.97f);
		c[ImGuiCol_ChildBg] = ImVec4(panel.x, panel.y, panel.z, 0.92f);
		c[ImGuiCol_PopupBg] = ImVec4(bg.x, bg.y, bg.z, 0.98f);
		c[ImGuiCol_Border] = ImVec4(muted.x, muted.y, muted.z, 0.45f);
		c[ImGuiCol_FrameBg] = ImVec4(frame.x, frame.y, frame.z, 1.0f);
		c[ImGuiCol_FrameBgHovered] = ImVec4(sel.x, sel.y, sel.z, 0.10f);
		c[ImGuiCol_FrameBgActive] = ImVec4(sel.x, sel.y, sel.z, 0.18f);
		c[ImGuiCol_Text] = ImVec4(text.x, text.y, text.z, 1.0f);
		c[ImGuiCol_TextDisabled] = ImVec4(muted.x, muted.y, muted.z, 1.0f);
		c[ImGuiCol_Button] = ImVec4(frame.x, frame.y, frame.z, 1.0f);
		c[ImGuiCol_ButtonHovered] = ImVec4(sel.x, sel.y, sel.z, 0.16f);
		c[ImGuiCol_ButtonActive] = ImVec4(sel.x, sel.y, sel.z, 0.28f);
		c[ImGuiCol_Header] = ImVec4(sel.x, sel.y, sel.z, 0.18f);
		c[ImGuiCol_HeaderHovered] = ImVec4(sel.x, sel.y, sel.z, 0.12f);
		c[ImGuiCol_HeaderActive] = ImVec4(sel.x, sel.y, sel.z, 0.30f);
		c[ImGuiCol_CheckMark] = sel;
		c[ImGuiCol_SliderGrab] = ImVec4(sel.x, sel.y, sel.z, 0.75f);
		c[ImGuiCol_SliderGrabActive] = ImVec4(sel.x, sel.y, sel.z, 1.0f);
		c[ImGuiCol_Separator] = ImVec4(muted.x, muted.y, muted.z, 0.35f);
		c[ImGuiCol_SeparatorHovered] = ImVec4(sel.x, sel.y, sel.z, 0.55f);
		c[ImGuiCol_SeparatorActive] = ImVec4(sel.x, sel.y, sel.z, 0.75f);
		c[ImGuiCol_TitleBg] = ImVec4(bg.x, bg.y, bg.z, 1.0f);
		c[ImGuiCol_TitleBgActive] = ImVec4(frame.x, frame.y, frame.z, 1.0f);
		c[ImGuiCol_ScrollbarBg] = ImVec4(bg.x, bg.y, bg.z, 0.70f);
		c[ImGuiCol_ScrollbarGrab] = ImVec4(muted.x, muted.y, muted.z, 0.55f);
		c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(sel.x, sel.y, sel.z, 0.55f);
		c[ImGuiCol_ScrollbarGrabActive] = ImVec4(sel.x, sel.y, sel.z, 0.80f);
		c[ImGuiCol_Tab] = ImVec4(frame.x, frame.y, frame.z, 1.0f);
		c[ImGuiCol_TabHovered] = ImVec4(sel.x, sel.y, sel.z, 0.16f);
		c[ImGuiCol_TabActive] = ImVec4(sel.x, sel.y, sel.z, 0.26f);
		// (dim used implicitly via muted/disabled choices; keep palette grounded)
		(void)dim;
	}
}

void DebugMenu_ApplyTheme(void)
{
	UiTheme_Apply(config);
}

static bool s_uiImGuiInitialized = false;
bool UI_ImGuiIsInitialized(void) { return s_uiImGuiInitialized; }
void UI_ImGuiSetInitialized(bool initialized) { s_uiImGuiInitialized = initialized; }
// Called from the depthhook Reset path before the device resets: the ImGui
// D3D9 backend owns D3DPOOL_DEFAULT vertex/index buffers and the font
// texture, which keep a Reset from succeeding if they are alive.
void UI_ImGuiInvalidateDeviceObjects(void)
{
	if(!s_uiImGuiInitialized) return;
	ImGui_ImplDX9_InvalidateDeviceObjects();
}
// Called after Reset; ImGui also recreates lazily on the next NewFrame, so
// this only rebuilds eagerly and re-applies the theme style.
void UI_ImGuiCreateDeviceObjects(void)
{
	if(!s_uiImGuiInitialized) return;
	ImGui_ImplDX9_CreateDeviceObjects();
}

void DrawGlassHeader(const char *label, ImVec2 size)
{
	if(!label) label = "";
	ImDrawList *dl = ImGui::GetWindowDrawList();
	ImVec2 p = ImGui::GetCursorScreenPos();
	float w = size.x > 0.0f ? size.x : ImGui::GetContentRegionAvail().x;
	float h = size.y > 0.0f ? size.y : ImGui::GetTextLineHeight() + 10.0f;
	dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), DmColU32(g_dmPalette.bgRaised, 0.96f), g_dmMetrics.headerRounding);
	dl->AddRect(p, ImVec2(p.x + w, p.y + h), DmColU32(g_dmPalette.borderLight, 0.22f), g_dmMetrics.headerRounding);
	// 3 px left rail: vi-pink -> vi-coral -> tangerine (sunset accent, 1 px bands).
	dl->AddRectFilled(ImVec2(p.x, p.y), ImVec2(p.x + 1.0f, p.y + h), IM_COL32(255, 178, 198, 255));
	dl->AddRectFilled(ImVec2(p.x + 1.0f, p.y), ImVec2(p.x + 2.0f, p.y + h), IM_COL32(255, 140, 112, 255));
	dl->AddRectFilled(ImVec2(p.x + 2.0f, p.y), ImVec2(p.x + 3.0f, p.y + h), IM_COL32(255, 145, 77, 255));
	dl->AddText(ImVec2(p.x + g_dmMetrics.headerPadding.x, p.y + (h - ImGui::GetTextLineHeight()) * 0.5f),
	            DmColU32(g_dmPalette.textPrimary, 1.0f), label);
	ImGui::Dummy(ImVec2(w, h));
}

bool DrawGlassCollapsingHeader(const char *label, bool defaultOpen)
{
	ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth;
	if(defaultOpen) flags |= ImGuiTreeNodeFlags_DefaultOpen;
	return ImGui::CollapsingHeader(label, flags);
}

void DrawAccentSeparator(void)
{
	ImGui::Dummy(ImVec2(0.0f, 2.0f));
	ImDrawList *dl = ImGui::GetWindowDrawList();
	ImVec2 p = ImGui::GetCursorScreenPos();
	float w = ImGui::GetContentRegionAvail().x;
	dl->AddLine(p, ImVec2(p.x + w, p.y), DmColU32(g_dmPalette.separator, 0.14f));
	if(w > 0.0f)
		dl->AddLine(p, ImVec2(p.x + (w < 42.0f ? w : 42.0f), p.y), DmColU32(g_dmPalette.accent, 0.90f), 2.0f);
	ImGui::Dummy(ImVec2(0.0f, 2.0f));
}

static const char *BadgeText(DmBadgeKind kind)
{
	// Native GTA VI state marker vocabulary: uppercase brackets + colour.
	switch(kind){
	case DM_BADGE_OVERRIDDEN: return "[LOCKED]";
	case DM_BADGE_INACTIVE:   return "[GATED]";
	case DM_BADGE_RESTART:    return "[RESTART]";
	case DM_BADGE_NEW:        return "[NEW]";
	case DM_BADGE_OK:         return "[OK]";
	case DM_BADGE_WARN:       return "[WARN]";
	case DM_BADGE_ERROR:      return "[ERROR]";
	}
	return "";
}

static ImU32 BadgeColor(DmBadgeKind kind)
{
	switch(kind){
	case DM_BADGE_OVERRIDDEN: return 0xFFB2C6;			// vi-pink
	case DM_BADGE_INACTIVE:   return g_dmPalette.info;		// vi-aqua
	case DM_BADGE_RESTART:    return g_dmPalette.warn;		// vi-peach
	case DM_BADGE_NEW:        return g_dmPalette.textSecondary;	// lavender
	case DM_BADGE_OK:         return g_dmPalette.ok;		// vi-lime
	case DM_BADGE_WARN:       return g_dmPalette.warn;		// vi-peach
	case DM_BADGE_ERROR:      return g_dmPalette.error;		// vi-coral
	}
	return g_dmPalette.textSecondary;
}

ImVec2 StatusBadgeSize(DmBadgeKind kind)
{
	const char *t = BadgeText(kind);
	float tw = ImGui::CalcTextSize(t).x;
	return ImVec2(tw + 10.0f, ImGui::GetTextLineHeight() + 2.0f);
}

void DrawStatusBadge(DmBadgeKind kind, float rightScreenX)
{
	ImDrawList *dl = ImGui::GetWindowDrawList();
	ImVec2 sz = StatusBadgeSize(kind);
	ImVec2 p = ImGui::GetCursorScreenPos();
	if(rightScreenX > 0.0f) p.x = rightScreenX - sz.x;
	ImU32 col = BadgeColor(kind);
	dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), DmColU32(col, 0.22f), 3.0f);
	dl->AddRect(p, ImVec2(p.x + sz.x, p.y + sz.y), DmColU32(col, 0.9f), 3.0f);
	dl->AddText(ImVec2(p.x + 5.0f, p.y + 1.0f), DmColU32(col, 1.0f), BadgeText(kind));
}

ImVec2 ModeOwnedBadgeSize(void)
{
	return ImVec2(ImGui::CalcTextSize("MODE").x + 8.0f, ImGui::GetTextLineHeight() + 2.0f);
}

void DrawModeOwnedBadge(const char *tip, float rightScreenX)
{
	ImDrawList *dl = ImGui::GetWindowDrawList();
	ImVec2 sz = ModeOwnedBadgeSize();
	ImVec2 p = ImGui::GetCursorScreenPos();
	if(rightScreenX > 0.0f) p.x = rightScreenX - sz.x;
	ImU32 col = g_dmPalette.accent;
	dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), DmColU32(col, 0.18f), 3.0f);
	dl->AddRect(p, ImVec2(p.x + sz.x, p.y + sz.y), DmColU32(col, 0.9f), 3.0f);
	dl->AddText(ImVec2(p.x + 4.0f, p.y + 1.0f), DmColU32(col, 1.0f), "MODE");
	if(tip && ImGui::IsMouseHoveringRect(p, ImVec2(p.x + sz.x, p.y + sz.y)))
		ImGui::SetTooltip("%s", tip);
}

// ---- Mode manager (modeManager.h) ---------------------------
// BACKPORT-TODO: mode profiles (per-slot Config snapshots, owned keys).
// Inert stub set: modeManager.cpp is absent from this tree, so EVERY entry
// point declared in modeManager.h has a no-op definition here. The active
// mode is always NONE and SetMode/ApplyMode write nothing, so these stubs
// can never change render state.
ModeId ModeManager_GetMode(void) { return MODE_NONE; }
void ModeManager_Init(void) {}
void ApplyMode(ModeId) {}
void ModeManager_SetMode(ModeId) {}
void ModeManager_Disengage(void) {}
void ModeManager_RefreshBase(void) {}
void ModeManager_ClearLatch(void) {}
void ModeManager_RegisterListener(void (*)(ModeId, ModeId)) {}
int ModeManager_GetOwnedCount(ModeId) { return 0; }
bool ModeManager_GetOwnedValue(const char *, float *) { return false; }
bool ModeManager_IsOwnedKey(const char *) { return false; }
const char *ModeManager_GetAlias(ModeId id)
{
	switch(id){
	case MODE_NONE:       return "None";
	case MODE_PS2:        return "PS2";
	case MODE_XBOX:       return "Xbox";
	case MODE_PC_VINTAGE: return "PC";
	case MODE_GTAIV:      return "GTAIV";
	case MODE_GTAV:       return "GTAV";
	case MODE_MODERN:     return "Modern";
	case MODE_CUSTOM:     return "Custom";
	case MODE_MOBILE:     return "Mobile";
	default:              return "None";
	}
}

// ---- main.cpp helpers the sibling menu expects -----------------
// Slot -> INI filename (same mapping as readIni in main.cpp).
void IniPathForSlot(int slot, char *out, int outSize)
{
	if(!out || outSize <= 0) return;
	if(numConfigs == 0)
		snprintf(out, outSize, "%sskygfx.ini", asipath);
	else
		snprintf(out, outSize, "%sskygfx%d.ini", asipath, slot + 1);
}

// Per-frame Forward+ counters. The array lives here because this file owns
// the debug readout surface; forwardplus.cpp is the writer (it externs it).
// Slots MUST match the FP_STAT_* order in forwardplus.cpp.
enum {
	FPUI_STAT_TILES_LIT = 0,	// tiles with >= 1 light
	FPUI_STAT_TILES_FULL,	// tiles pinned at the per-tile slot cap
	FPUI_STAT_INSTANCES,	// light instances tested (per tile per light)
	FPUI_STAT_INST_OVER,	// matches dropped once a tile hit the cap
	FPUI_STAT_CAP_DROPS,	// lights evicted by the 256-entry index cap
	FPUI_STAT_IDX256,	// slots lost to the 255-encodable index edge
};
int g_fpStats[6] = { 0, 0, 0, 0, 0, 0 };
void ForwardPlus_StatsText(char *out, int outSize)
{
	if(!out || outSize <= 0)
		return;
	// Light counts are the live globals from forwardplus.cpp. Its constant
	// upload/reuse counters (g_fpConstUploads/Reused) are file-static there,
	// so the menu cannot read them - reported as n/a instead of faked.
	snprintf(out, outSize,
	         "Forward+ stats: lights collected %d gpu %d | tiles lit %d full %d | instances %d over %d | capDrops %d idx256 %d | uploads/reused n/a",
	         g_fpNumLights, g_fpGpuLightCount,
	         g_fpStats[FPUI_STAT_TILES_LIT], g_fpStats[FPUI_STAT_TILES_FULL],
	         g_fpStats[FPUI_STAT_INSTANCES], g_fpStats[FPUI_STAT_INST_OVER],
	         g_fpStats[FPUI_STAT_CAP_DROPS], g_fpStats[FPUI_STAT_IDX256]);
}

// BACKPORT-TODO: debug_handl.cpp frame correlation counters
unsigned DebugFrameId(void) { return 0; }
unsigned DebugFrameCode(void) { return 0; }

