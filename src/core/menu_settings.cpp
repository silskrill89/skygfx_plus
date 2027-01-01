// menu_settings.cpp - part of the debug-menu family split.
// Core lives in debugmenu_ui.cpp; shared surface in menu_internal.h.
#include "menu_internal.h"


// Per-row "inactive" gates: enum RowGate (24 bits) + key ownership
// (MenuCore_RowGatesFor) live in menu_core.h/.cpp (shared with the native
// bridge; no ImGui dependency). RowInactiveReason below still consumes the
// precomputed r.gate bits in the original chain order.
// The key-list helper is MenuCore_KeyInList (menu_core.cpp), shared with the
// gate tables; CoverageGroupIndex below calls it directly.

// --- enum label tables (exact spellings readIniFile's StrAssoc maps use) ---
const char *const s_pipeNames[]   = { "PBR", "PS2", "Xbox", "Mobile", "GTAIV", "GTA5", NULL };
const char *const s_buildNames[]  = { "PS2", "Xbox", "GTAIV", "PBR", "Vanilla", NULL };
const char *const s_vehNames[]    = { "PS2", "PC", "Xbox", "Specular", "Mobile", "Neo", "Leeds", "VCS", "Env", "GTAIV", "Modern", "Vanilla", NULL };
const char *const s_cfNames[]     = { "None", "PS2", "PC", "Mobile", "III", "VC", "VCS", "GTAIV", "Modern", NULL };
const char *const s_waterSty[]    = { "Xbox", "IV", "V", NULL };
static const char *const s_waterQ[]      = { "Low", "Medium", "High", "Ultra", NULL };
static const char *const s_ps2pc[]       = { "PS2", "PC", NULL };
static const char *const s_shadow[]      = { "Default (key absent)", "0 / PS2", "1 / PC", NULL };	// base -1
static const char *const s_corona[]      = { "- (leave alone)", "PS2 (disable z-test)", "PC (force z-test)", NULL };	// base -1
static const char *const s_pedCull[]     = { "Default (leave game)", "0 (same as Default)", "CULLNONE", "CULLBACK", "CULLFRONT", NULL };	// base -1
static const char *const s_rad[]         = { "PS2", "Shader", NULL };
static const char *const s_lightning[]   = { "Sky only", "Sky and objects", NULL };
const char *const s_noise[]       = { "32 px", "128 px", "512 px", "1024 px", NULL };
// New post-effects: tonemapOperator (0 filmic .. 6 ACEScc) + bloomQuality (0-3)
// ACEScc (6) is the log GRADING encoding (docs.acescentral.com/encodings/
// acescc), not an output transform - see OpAcescc in TonemapLUT.hlsl and
// docs/reports/aces20-official-alignment.md. PERSISTENCE CAVEAT: the INI
// loader clamps tonemapOperator to 0..5 (main_config.cpp:2714), so 6 reverts
// to GT7 after a restart until that one-line clamp is widened (outside this
// lane's write scope); in-session selection works.
static const char *const s_tonemapOps[]  = { "Filmic", "ACES 1.3", "ACES 2.0", "AgX", "Frostbite", "GT7", "ACEScc", NULL };
static const char *const s_bloomQ[]      = { "Low (0)", "Medium (1)", "High (2)", "Ultra (3)", NULL };
// W8-2 tree alpha profile — TreeAlpha_SetProfile (0 Off, 1 PC, 2 PC+, 3 Console)
static const char *const s_treeFx[]      = { "Off (0)", "PC (1)", "PC+ (2)", "Console (3)", NULL };
// [Effects] stack tier (fireFxTier, clamp 0..3)
static const char *const s_fxTier[]      = { "Off (0)", "Billboard (1)", "Flipbook (2)", "Raymarch (3)", NULL };
// SSAO debug view (ssaoDebugView, clamp 0..2) — see docs/reports/ssao-integration.md
static const char *const s_ssaoDebug[]   = { "Off (apply to scene)", "AO buffer only", "Bypass", NULL };
// [Shadows] settings surface (shadowMode/filterQuality/blendMode + per-type
// overrides). Labels are the parser's documented meanings (main.cpp clamps).
static const char *const s_shadowMode[]  = { "Off (0)", "Legacy (1)", "Contract (2)", "Map (3)", NULL };	// base 0
static const char *const s_shadowStyle[] = { "Auto", "Legacy", "Modern", "MCLA", "GTA IV", "GTA V", NULL };	// base 0
static const char *const s_shadowCluster[] = { "Off", "Projected (stencil)", "Small map", NULL };	// base 0
static const char *const s_shadowFilt[]  = { "Raw / no PCF (0)", "PCF (1)", "Soft PCF (2)", NULL };	// base 0
static const char *const s_shadowBlend[] = { "Auto (0)", "Force multiply (1)", "Force source-alpha (2)", NULL };	// base 0
static const char *const s_shadowForce[] = { "Follow (default -1)", "Force off (0)", "Force on (1)", NULL };	// base -1
// R23 (MCLA-SA plan §8.3): race/world row enums (values match main_config.cpp clamps).
static const char *const s_raceUnlockNames[]    = { "Story (0)", "Always (1)", "Never (2)", NULL };	// base 0
static const char *const s_raceUnitsNames[]     = { "km/h (0)", "mph (1)", NULL };	// base 0
static const char *const s_raceDifficultyNames[] = { "Easy (0)", "Normal (1)", "Hard (2)", NULL };	// base 0

// UI look preset (U3): proxy bound to the row; synced from config->uiPreset.
int s_uiPresetIndex = 0;
static const char *const s_uiPresetNames[] = { "San Andreas (SA)", "GTA V (V)", NULL };

void UiPresetSyncFromConfig(void)
{
	if(!config){
		s_uiPresetIndex = 0;
		return;
	}
	// Canonical values are "V" or "SA" (normalized by main_config).
	const char *p = config->uiPreset;
	s_uiPresetIndex = (p && (p[0] == 'V' || p[0] == 'v') && p[1] == '\0') ? 1 : 0;
}

static void UiPresetRowEdit(void)
{
	if(!config)
		return;
	if(s_uiPresetIndex < 0) s_uiPresetIndex = 0;
	if(s_uiPresetIndex > 1) s_uiPresetIndex = 1;
	const char *canonical = (s_uiPresetIndex == 1) ? "V" : "SA";
	strncpy(config->uiPreset, canonical, sizeof(config->uiPreset) - 1);
	config->uiPreset[sizeof(config->uiPreset) - 1] = '\0';
	// No UiSkin_ApplyFromConfig() in tree (U2/U5 may add later); set config + receipt only.
	if(dbglog_throttle("UISkin.apply"))
		dbglog("[UISkin] applied customSkinning=%d ui_preset=\"%s\"",
			config->customSkinning, config->uiPreset);
}

// ============================================================
// reflectionMode row (parity sweep, docs/reports/menu-parity-gtav.md)
//
// The INI key reflectionMode has NO Config field: readIniFile parses it
// straight into vehicle_env.cpp's s_reflectionMode through
// vehiclePipe_setReflectionMode (Off/Specular/Balanced/Full, "" = Full),
// and saveConfigTo writes it back from vehiclePipe_getReflectionMode.
// The row therefore edits a proxy int that is re-read from the getter on
// every GetSettingRows() rebuild (same pattern as s_uiPresetIndex above),
// and its onEdit pushes the proxy through the same setter the parser uses.
// ============================================================
int s_reflectionModeProxy = 3;	// REFLECTION_MODE_FULL = the parser default
static const char *const s_reflectionModeNames[] = { "Off", "Specular", "Balanced", "Full", NULL };

static void
ReflectionModeRowEdit(void)
{
	vehiclePipe_setReflectionMode(s_reflectionModeProxy);
	if(dbglog_throttle("reflmode_row"))
		dbglog("[Menu] reflectionMode -> %d (%s)", s_reflectionModeProxy,
			(s_reflectionModeProxy >= 0 && s_reflectionModeProxy <= 3)
				? s_reflectionModeNames[s_reflectionModeProxy] : "?");
}

static std::vector<SettingRow>
BuildSettingRows(void)
{
	std::vector<SettingRow> v;
	const char *tab = "";
	const char *grp = "";

	#define G(T, GR)	do { tab = (T); grp = (GR); } while(0)
	#define A(K,L,KD,P,LO,HI,NM,BS,OE,NT) \
		v.push_back(SettingRow{ tab, grp, (K), (L), (KD), (void*)(P), (float)(LO), (float)(HI), (NM), (BS), (OE), (NT), MenuCore_RowGatesFor((K)), -1, -1 })
	#define rW(K,L,P)					A(K,L,RK_BOOL,(P),0,0,NULL,0,NULL,NULL)
	#define rW8(K,L,P)					A(K,L,RK_BOOL8,(P),0,0,NULL,0,NULL,NULL)
	#define rW8n(K,L,P,NT)				A(K,L,RK_BOOL8,(P),0,0,NULL,0,NULL,(NT))
	#define rI(K,L,P,LO,HI)				A(K,L,RK_INT,(P),(LO),(HI),NULL,0,NULL,NULL)
	#define rF(K,L,P,LO,HI)				A(K,L,RK_FLOAT,(P),(LO),(HI),NULL,0,NULL,NULL)
	// Float row that also carries its WaterProfileField index, so the Water tab
	// can show the style-profile lock (water-modes unification, step 2). The
	// onEdit keeps the Water preset combo in step (PresetChoice user #3).
	#define rFw(K,L,P,LO,HI,WF) \
		do { A(K,L,RK_FLOAT,(P),(LO),(HI),NULL,0,WaterPresetSyncChoice,NULL); v.back().waterField = (int)(WF); } while(0)
	// Float/bool rows that also carry their ReflectionField index, so the
	// Vehicle > Reflections group can show the style-profile lock (R6 fallback:
	// see the REFLECTIONS STYLE PROFILE block above BuildSettingRows).
	#define rFr(K,L,P,LO,HI,RF,NT) \
		do { A(K,L,RK_FLOAT,(P),(LO),(HI),NULL,0,NULL,(NT)); v.back().reflField = (int)(RF); } while(0)
	#define rWr(K,L,P,RF,NT) \
		do { A(K,L,RK_BOOL,(P),0,0,NULL,0,NULL,(NT)); v.back().reflField = (int)(RF); } while(0)
	#define rE(K,L,P,NM,BS)				A(K,L,RK_ENUM,(P),0,0,(NM),(BS),NULL,NULL)
	#define rS(K,L,P)						A(K,L,RK_STATIC,(P),0,0,NULL,0,NULL,NULL)
	#define rS8(K,L,P)						A(K,L,RK_STATICB,(P),0,0,NULL,0,NULL,NULL)
	#define rN(K,L,NT)						A(K,L,RK_NONE,NULL,0,0,NULL,0,NULL,(NT))
	#define rWn(K,L,P,NT)					A(K,L,RK_BOOL,(P),0,0,NULL,0,NULL,(NT))
	#define rIn(K,L,P,LO,HI,NT)			A(K,L,RK_INT,(P),(LO),(HI),NULL,0,NULL,(NT))
	#define rFn(K,L,P,LO,HI,NT)			A(K,L,RK_FLOAT,(P),(LO),(HI),NULL,0,NULL,(NT))
	#define rEn(K,L,P,NM,BS,NT)			A(K,L,RK_ENUM,(P),0,0,(NM),(BS),NULL,(NT))
	#define rSn(K,L,P,NT)						A(K,L,RK_STATIC,(P),0,0,NULL,0,NULL,(NT))
	#define rSFn(K,L,P,NT)						A(K,L,RK_STATICF,(P),0,0,NULL,0,NULL,(NT))
	#define rIo(K,L,P,LO,HI,OE,NT)		A(K,L,RK_INT,(P),(LO),(HI),NULL,0,(OE),(NT))
	#define rEo(K,L,P,NM,BS,OE,NT)		A(K,L,RK_ENUM,(P),0,0,(NM),(BS),(OE),(NT))
	// One stage bit of Config::ivGradeMask: base carries the bit, the control
	// sets/clears it through IvGradeMaskSet and the onEdit flips the grade
	// preset combo to Custom.
	#define rM(K,L,BIT,NT)				A(K,L,RK_MASK,&config->ivGradeMask,0,0,NULL,(BIT),IvGradeMaskRowEdit,(NT))

	// ================= TAB: Main — the end-user switchboard =================
	// Top to bottom: Unified pipeline -> Rendering pipes -> Effects. Every
	// effect that can be switched off has its master toggle in this section;
	// the detailed sliders for each one live on the matching EFFECTS section
	// in the master-detail list (s_menuSections). Those sections show an
	// OFF pill while their effect is off but stay selectable, so settings
	// can be tuned before switching the effect on.
	G("Main", "Unified pipeline");
	rEo("pipeline", "Unified pipeline", &config->pipeline, s_pipeNames, 0, ApplyPipelineFromMenu,
		"readIniFile maps this key onto buildingPipe+vehiclePipe+colorFilter;\nthe menu applies the identical mapping, then derivePipelineFromPipes()\nre-derives it from the pipes each frame.");
	rIo("pipelineOverride", "Pipeline override", &config->pipelineOverride, -1, 4, ApplyPipelineOverrideFromMenu,
		"-1 = off. 0=PBR 1=PS2 2=Xbox 3=Mobile 4=GTAIV - forces `pipeline` at load;\nhere it applies the same mapping immediately.");
	rN("qualityPreset", "Quality preset",
		"LOAD-TIME ONLY: seeds feature defaults before individual keys override them.\nreadIniFile reads it into a local - there is no live Config field to edit.");
	rSn("gamePreset", "Game preset (index)", &config->preset,
		"config->preset - written by the Presets list and saved as gamePreset.\nRaw index shown; use the Presets list to change it.");

	G("Main", "Rendering pipes");
	rEo("buildingPipe", "Building pipe", &config->buildingPipe, s_buildNames, 0, NULL,
		"Raw pipe edit: selects the building render callback only; it does not\nchange any effect switch (the IV grade is its own toggle).");
	rEo("vehiclePipe", "Vehicle pipe", &config->vehiclePipe, s_vehNames, 0, NULL,
		"Raw pipe edit: selects the vehicle render callback only; it does not\nchange any effect switch (the IV grade is its own toggle).");
	rE("waterStyle", "Water style", &config->waterStyle, s_waterSty, 0);
	rE("colorFilter", "Colour filter", &config->colorFilter, s_cfNames, 0);
	rIo("gta5Mode", "GTA V mode", &config->gta5Mode, 0, 1, Gta5ModeRowEdit,
		"RAGE-9 dedicated GTA V pipeline flag (0=off, 1=on), saved as the gta5Mode INI key.\n"
		"ON selects the GTA5 unified pipeline; the stub rides the PBR base pipes\n"
		"until the RAGE-3/4/5/7 lanes bind the concrete GTA V shaders.\n"
		"OFF lets derivePipelineFromPipes() re-derive the pipeline from the pipes.");
	// colorFilterEnable gate: bound here in the Effects group (it used to be
	// duplicated as a second identical row — fix-6). The PostFX tab carries a
	// mirror of the same row with the same intent latch.

	// --- Effects: the master switchboard. One row per switchable effect;
	// the comment names the tab that carries that effect's detail sliders.
	G("Main", "Effects");
	// (ui_preset row removed 2026-12-31, menu-parity sweep: UI look is not an
	// effect and its one home is UISettings > "UI style" - the duplicate here
	// was one of the 14 intentionally-duplicated keys and made the switchboard
	// group read wrong. Same key/pointer/onEdit; nothing else referenced it.)
	rW("ssaoEnable", "SSAO", &config->ssaoEnable);			// mirror: SSAO tab
	rW("smaaEnable", "SMAA", &config->smaaEnable);			// mirror: SMAA tab
	rW("fxaaEnable", "FXAA3", &config->fxaaEnable);			// mirror: SMAA tab
	rW("godRaysEnable", "God rays", &config->godRaysEnable);
	rW("heightFogEnable", "Height fog", &config->heightFogEnable);
	rW("motionBlurEnable", "Motion blur", &config->motionBlurEnable);
	rW("doRadiosity", "Radiosity", &config->doRadiosity);
	rW("radiosityEnable", "Radiosity (post-processing)", &config->radiosityEnable);
	A("colorFilterEnable", "Use colour filter", RK_BOOL, &config->colorFilterEnable, 0, 0, NULL, 0, cfEnableRowIntent,
		"Postfx switch for the colour-filter pass (which filter is used is the\n"
		"Colour filter dropdown on Rendering pipes).\n"
		"0 = bypass the pass entirely (black-screen isolation). Toggles record\n"
		"user intent via main.cpp's latch (silent-write self-heal).\n"
		"Main > Effects is the one home for this switch.");
	A("ivGradeEnable", "GTA IV grade", RK_BOOL, &config->ivGradeEnable, 0, 0, NULL, 0, NULL,
		"Runs the IV colour-grade pass (the ordinary effect toggle for the grade).\n"
		"Independent of the pipes: pick the GTA IV look by selecting the GTA IV\n"
		"preset from the Presets list, or tune pipes and grade separately.\n"
		"Main > Effects is the one home for this switch.");
	rW("grainEnable", "Film grain", &config->grainEnable);
	rW("sssEnable", "Screen-space SSS", &config->sssEnable);	// mirror: SSS tab
	rW("sssPostProcessEnable", "SSS post-process blur", &config->sssPostProcessEnable);
	rW("vcsTrails", "VCS trails", &config->vcsTrails);
	rWn("pipeChainEnable", "Pipe chain / SSR", &config->pipeChainEnable,
		"BRDF-classified screen-space reflections packed by the geometry pipes.");
	rWn("waterParallaxEnable", "Water parallax", &config->waterParallaxEnable,
		"Master switch (its scale and the rest of the water look live on the Water tab).");
	rWn("sunGlare", "Sun glare", &config->doglare,
		"config->doglare - hook installed at startup when the game has sun glare.");
	rE("infraredVision", "Infrared vision", &config->infraredVision, s_ps2pc, 0);
	rE("nightVision", "Night vision", &config->nightVision, s_ps2pc, 0);
	rW("neoWaterDrops", "Neo water drops", &config->neoWaterDrops);
	rW("neoBloodDrops", "Neo blood drops", &config->neoBloodDrops);

	// [Effects] stack (M1 config surface). INERT on purpose: no render path
	// reads these fields yet, so every row is a persisted preference only.
	// The family/tier/budget rows are dimmed with the inactive-reason
	// mechanism (RG_EFFECTS_FX) while the master is off, but stay editable so
	// a value can be staged before switching the stack on.
	G("Main", "Effects - particles");
	rW("effectsEnable", "Effects stack (master)", &config->effectsEnable);
	rWn("fireFxEnable", "Fire FX", &config->fireFxEnable,
		"Fire particle family gate (inert: no draw path consumes it yet).\n"
		"Dimmed while the master switch is off; the value is still stored.");
	rWn("smokeFxEnable", "Smoke FX", &config->smokeFxEnable,
		"Smoke particle family gate (inert: no draw path consumes it yet).\n"
		"Dimmed while the master switch is off; the value is still stored.");
	rWn("emberFxEnable", "Ember FX", &config->emberFxEnable,
		"Ember particle family gate (inert: no draw path consumes it yet).\n"
		"Dimmed while the master switch is off; the value is still stored.");
	rEn("fireFxTier", "Fire FX tier", &config->fireFxTier, s_fxTier, 0,
		"0 = off, 1 = billboard, 2 = flipbook, 3 = raymarch volume.\n"
		"Clamped 0..3 at INI load and save (inert: no tier is implemented yet).");
	rIn("fireFxMaxPuffs", "Fire FX max puffs", &config->fireFxMaxPuffs, 16, 1024,
		"Puff budget, clamped 16..1024 (default 96). Inert: the budget is not "
		"consumed yet.");
	rWn("fireFxHalfRes", "Fire FX half-res", &config->fireFxHalfRes,
		"1 = accumulate at half resolution (default), 0 = full resolution.\n"
		"Inert: no accumulation pass exists yet.");

	G("Lighting", "Lighting");
	rW("forwardPlusEnable", "Forward+ cluster lighting", &config->forwardPlusEnable);
	rIn("forwardPlusDebug", "Forward+ debug view", &config->forwardPlusDebug, 0, 2,
		"0 = off, 1 = tile overlay, 2 = tiles + legend.");
	G("Main", "Rendering features");
	rWn("normalMapEnable", "Normal mapping", &config->normalMapEnable,
		"Needs the RW normal-map plugin (gHasExternalNormalMapPlugin).");
	rWn("normalBufferEnable", "Normal buffer", &config->normalBufferEnable,
		"Screen-space normal target (SSAO/SSR input).");
	// velocityBufferEnable retagged to the Motion blur section (its buffer
	// feeds the motion-blur reprojection).
	rW("detailMaps", "Detail maps", &config->detailMaps);
	rW("buildingPBRWetGGX", "Building PBR wet GGX + bump", &config->buildingPBRWetGGX);
	rWn("noiseDetail", "Noise-detail texturing", &config->noiseDetail,
		"config->noiseDetail - blue-noise jitter on tiled detail textures to hide repeats.\n"
		"Legacy INI names are read as this key too: stochasticTexturing, then stochastic\n"
		"(readIniFile's alias fallback); Save writes the canonical noiseDetail name.");
	// Texture pattern breakup / de-tile (noise-engine lane): fades repeating
	// tile patterns on tileable textures. Lives with detailMaps/noiseDetail
	// (same tab+group), so native + ImGui both render it from the shared
	// registry. Not preset-owned: the live INI value toggles it directly.
	rWn("textureDetile", "Pattern breakup (de-tile textures)", &config->textureDetile,
		"config->textureDetile - break up repeating tile patterns on tileable\n"
		"textures by fading into an un-tiled base using the project noise\n"
		"engine (clean detail, no seam artefacts). 0 = off, 1 = on (default).\n"
		"Not preset-owned; legacyFaithful forces 0 (byte-identical legacy path).\n"
		"Effective strength comes from SkyDetileStrength(config).");
	rFn("textureDetileStrength", "Breakup strength", &config->textureDetileStrength, 0.0f, 1.0f,
		"config->textureDetileStrength - how hard the pattern breakup blends\n"
		"the repeat away. 0..1, default 0.65 (native step 0.05, ImGui slider).\n"
		"Inert while Pattern breakup is off; stored and round-tripped either way.");
	// Detail-map intensity multiplier: scales the detail-map modulation
	// strength (terrain splat detailGain base 0.45, simpleDetail* base 0.55).
	// 1.0 = pre-multiplier baseline; default 1.15. Not preset-owned.
	rFn("detailMapIntensity", "Detail map intensity", &config->detailMapIntensity, 0.0f, 3.0f,
		"config->detailMapIntensity - multiplier on the detail-map modulation\n"
		"strength (roads/terrain splat + PS2/Xbox detail buildings).\n"
		"1.0 = original baseline, 0 = off, 0..3 clamped, default 1.15\n"
		"(native step 0.05, ImGui slider). Effective value is clamped again\n"
		"by SkyDetailMapIntensity(config); legacyFaithful keeps 1.0.");
	rIn("anisoLevel", "Anisotropic filtering", &config->anisoLevel, 0, 16,
		"config->anisoLevel - anisotropic filtering level for every world\n"
		"texture (0 = off/trilinear, 1..16 = AF taps, default 16).\n"
		"Enforced device-wide by the SetSamplerState rewrite in\n"
		"pipeline_state.cpp, so RW's per-draw filter resets keep it on;\n"
		"point-sampled passes (depth/shadow/postfx) are never touched.\n"
		"Clamped to the driver's MaxAnisotropy at arm; legacyFaithful\n"
		"forces 0 (SkyAnisoLevel). Not preset-owned. Live next frame.");
	rWn("dualPass", "Dual-pass global", &config->dualPassGlobal,
		"Master; the per-type rows and alpha thresholds are in the Dual-pass detail group below.");
	rWn("ps2Modulate", "PS2 modulate global", &config->ps2ModulateGlobal,
		"Master; the per-type rows are in the PS2 modulate detail group below.");
	rW("usePCTimecyc", "PC timecyc", &config->usePCTimecyc);
	// Coverage-gap row (same class as waterReflectionMix below): the wave-12
	// GPU particle module parses and saves gpuParticlesEnable but the menu had
	// no row for it, so the feature was only reachable by hand-editing the INI.
	// particles_gpu.cpp reads the Config field at every entry point, so this
	// checkbox is live on the next spawn/frame.
	rWn("gpuParticlesEnable", "GPU particles (wake foam path)", &config->gpuParticlesEnable,
		"GPU-resident particle sprite path (particles_gpu.cpp): boat-wake foam "
		"sprites sampled from the wake flush, shaded by WakeParticlePS.\n"
		"Default 0 (OFF) - every entry point no-ops with zero device-state "
		"traffic (stable-config rule: new features ship inert).\n"
		"Live gate: toggling applies to the next spawn/update, no restart.");

	// State-integrity lane — render-state repairs at the frame / pipe
	// boundaries. Started as the three keys read at main.cpp:4513-4527; the
	// m0970 bisect block below adds the shields that used to be compiled ON
	// with no gate. All are 0/1 (clamped at parse) and live: every consumer
	// reads the Config field directly, so toggling here changes the next frame.
	G("Main", "State integrity");
	rWn("texAlphaClassify", "Texture alpha classification", &config->texAlphaClassify,
		"1 = classify texture alpha into the PBR alpha channel instead of\n"
		"relying on vertex alpha alone (fixes cutout foliage/decals).\n"
		"0 = legacy vertex-alpha-only path. Clamped [0..1] by readIniFile.");
	rWn("stateBaselineEnable", "Frame state baseline", &config->stateBaselineEnable,
		"1 = pipeApplyWorldBaseline at the four frame boundaries (RenderScene entry,\n"
		"RenderEffects exit, CPostEffects::Render exit, DrawFinalEffects) so every\n"
		"frame starts from the canonical three-layer world state. 0 = off.");
	rWn("defaultCbShaderHygiene", "Default-callback shader hygiene", &config->defaultCbShaderHygiene,
		"1 = unbind stale VS/PS in myDefaultCallback before a default-pipeline\n"
		"atomic draws (RW value-compare caches otherwise inherit the previous\n"
		"pass's shader). 0 = legacy behaviour.");
	// Cloud system (2026-12-31 unification, docs/reports/cloud-system.md §6/§9):
	// one master switch + style selector. Per-fix nodes removed (baked in).
	G("Clouds", "Cloud system");
	rWn("cloudsEnable", "Cloud system on", &config->cloudsEnable,
		"The one switch for the whole cloud system (render-state hygiene + SkyGFX noise layer).\n"
		"0 = vanilla inherited states (minimal leak repair).\n"
		"The former per-fix keys are part of the system now and are ignored. Live next frame.");
	{
		static const char *const s_cloudStyle[] = { "vanilla", "skygfx", "blend", NULL };
		rEn("cloudStyle", "Cloud style", &config->cloudStyle, s_cloudStyle, 0,
			"How vanilla clouds are drawn: vanilla = untouched fixed-function,\n"
			"skygfx = SkyGFX noise/erosion layer over vanilla sprites (default),\n"
			"blend = mix by Cloud blend. Live at the next cloud draw.");
	}
	rF("cloudBlend", "Cloud blend", &config->cloudBlend, 0.0f, 1.0f);
	rS8("disableClouds", "Disable vanilla clouds (startup)", &disableClouds);
	// m0970 bisect lane — render-state systems that were compiled ON with no
	// gate at all. Every default is 1 (= current behaviour), so nothing
	// renders differently until one is switched off. Turn them off one at a
	// time to bisect renderer-wide corruption; each note names what it gates.
	// (Retagged to the Shields section — see the same group there.)
	// shadowContractEnable moved to the Shadows section (one home for the
	// whole shadow family).
	G("Shields", "Render-state bisect levers");
	rWn("effectsAlphaBlock", "Effects alpha block", &config->effectsAlphaBlock,
		"Gates effectsForceAlphaBlock: the canonical alpha push (pipeForceAlphaBlock) at "
		"RenderEffects enter/exit, PostFX exit, both corona reflection hooks and CClouds, "
		"plus the stale Im2D override sweep. The old 3-layer evidence sampling and the "
		"ONE/ONE substitution net were removed in the 2026-11-10 reduction pass. "
		"0 = no push. Bisect lever.");
	rWn("camRasterRepair", "Camera-raster repair", &config->camRasterRepair,
		"Gates the scene-entry repair that replaces a non-screen camera raster "
		"with the game's (m0170/m0171 blank-world fix); detection still logs. "
		"0 = swap left live. Bisect lever.");
	rWn("moonMaskAlpha", "Moon-mask alpha bracket", &config->moonMaskAlpha,
		"Gates the SEPARATEALPHA/ALPHAFUNC bracket around the 0x70D000 moon-mask "
		"draw. 0 = game alpha states kept. Bisect lever.");
	rWn("skidmarkAlphaFix", "Skidmark alpha fix", &config->skidmarkAlphaFix,
		"Gates the alpha-test force + restore around the skidmark draw "
		"(pipeForceAlphaBlock). 0 = inherited alpha state. Bisect lever.");

	// --- ped/shadow family: pedShadows / stencilShadows / shadowContractEnable
	// all live on the Shadows section now (single home, no duplicate rows).

	// m0970 bisect lane — ped-path render-state systems, all INI keys that
	// previously had no menu row (defaults = the compiled behaviour).
	G("Peds", "Ped render-state contracts");
	rWn("pedOpaqueContract", "Ped opaque contract", &config->pedOpaqueContract,
		"Gates the blend-off / zwrite-on / GREATEREQUAL@1 contract forced for the "
		"skin pipeline in myDefaultCallback. Default 1 = contract on. Bisect lever.");
	rWn("pedAlphaTestEnable", "Ped alpha test", &config->pedAlphaTestEnable,
		"Gates the canonical GREATEREQUAL@1 alpha test inside the ped contract "
		"(0 = alpha test off for peds). Default 1 = on. Bisect lever.");
	rEn("pedCullMode", "Ped cull mode", &config->pedCullMode, s_pedCull, -1,
		"Forces CULLMODE through all three layers for the ped span. Default -1 = "
		"leave the game's raw cull; 0 is accepted by the menu but behaves as -1 "
		"at parse and at the gate. Bisect lever.");
	rWn("pedTexResync", "Ped stage-0 texture resync", &config->pedTexResync,
		"Gates the park/set stage-0 texture-raster resync in myDefaultCallback "
		"(cache<->device split repair). Default 1 = on. Bisect lever.");


	// ================= Shadows =================
	// One home for the shadow family: these keys used to be listed twice
	// (Peds / Shields / General-QoL / Advanced-startup and the legacy DebugMenu)
	// with diverging help text. The legacy DebugMenu's Ped Shadows / Stencil
	// Shadows rows are gone for the same reason. fixShadows is the legacy master
	// over the two split halves below (fixShadowDecalBias / fixShadowNearPlane,
	// both startup-only).
	//
	// [Shadows] surface rows (shadowMode/filterQuality/darkness/blendMode/
	// stencilVolumes/decalPass + the ped/vehicle/static overrides) bind the
	// Config fields added by the [Shadows] config lane. They are INERT today:
	// main.cpp parses/clamps/round-trips them but no render path consumes them
	// (skygfx.h says so in the [Shadows] block). Every row carries the exact
	// INI key, its parser default in kKeyDefaults, and is dimmed by
	// RG_SHADOW_OFF while shadowMode=0.
	G("Shadows", "Mode");
	rEn("shadowMode", "Shadow mode", &config->shadowMode, s_shadowMode, 0,
		"[Shadows] mode surface (skygfx.h): 0=Off, 1=Legacy (default), 2=Contract,\n"
		"3=Map. INERT in this tree - parsed, clamped and round-tripped, but no\n"
		"render path reads it yet. main_config.cpp derives it from\n"
		"shadowContractEnable only when the shadowMode key is absent\n"
		"(pedShadows/stencilShadows fill shadowPed/shadowVehicle instead);\n"
		"an explicit [Shadows] shadowMode always wins.\n"
		"Legacy<->Contract switches live; turning shadows fully Off needs a\n"
		"restart (shadows-module-design.md INI table).\n"
		"Detail rows below are dimmed while this is Off.");
	rEn("shadowStyle", "Shadow style", &config->shadowStyle, s_shadowStyle, 0,
		"Shadow preset umbrella (shadow-system-mcla-rage.md): Auto/Legacy/Modern/MCLA/GTA IV/GTA V.\n"
		"Modern+ composes the best-of shadow stack; Legacy/Auto preserve legacy behaviour.");
	rEn("clusterShadowTier", "Cluster light shadows", &config->clusterShadowTier, s_shadowCluster, 0,
		"Forward+ per-light shadow tier: 0=off, 1=projected/stencil, 2=small map (stub until consumer lands).");
	rEn("pedShadows", "Ped shadows", &config->pedShadows, s_shadow, -1,
		"Consumer: FX::GetFxQuality_ped (main.cpp): -1 = leave the game value,\n"
		"0 = no ped shadows, 1 = full (returns quality 3). Vanilla = Default.\n"
		"INI accepts bool keywords and numerics; clamped to [-1..1].\n"
		"Independent of shadowMode (not dimmed while Off).");
	rEn("stencilShadows", "Stencil shadows", &config->stencilShadows, s_shadow, -1,
		"Consumer: FX::GetFxQuality_stencil (main.cpp): -1 = leave the game\n"
		"value, 0 = off, 1 = on (returns quality 3). Vanilla = Default.\n"
		"INI accepts bool keywords and numerics; clamped to [-1..1].\n"
		"Independent of shadowMode (not dimmed while Off).");

	G("Shadows", "Filter & bias");
	rEn("shadowFilterQuality", "Filter quality", &config->shadowFilterQuality, s_shadowFilt, 0,
		"[Shadows] surface (inert): 0 = raw/no PCF (default, today), 1 = PCF,\n"
		"2 = soft PCF. Clamped 0..2 at parse; no render path consumes it yet.");
	rIn("fixShadows", "Shadow z-fight fix (startup master)", &fixShadows, 0, 1,
		"Consumer: main.cpp InjectDelayedPatches (process init only).\n"
		"Legacy master over the two halves below: 1 = redirect the fadd\n"
		"operand at the 13 shadow sites (0x709B2D, 0x709B8C, 0x709BC5,\n"
		"0x709BF4, 0x709C91, 0x709E9C, 0x709EBA, 0x709ED5, 0x70B21F,\n"
		"0x70B371, 0x70B4CF, 0x70B633, 0x7085A7) from [0x859934] (0.06) and\n"
		"patch the z-hack near-plane multiplier at 0x8CD4F0 (2.0 -> 256.0).\n"
		"Only followed when a split key is -1. STARTUP-ONLY: restart\n"
		"required. Receipt: [ShadowFix] in skygfx_dbg.log.");
	rIn("fixShadowDecalBias", "Decal z-offset bias (startup)", &fixShadowDecalBias, -1, 2,
		"Consumer: main.cpp shadow-constants block (process init only).\n"
		"-1 = follow fixShadows, 0 = vanilla 0.06 z-offset, 1 = static 0.0 on\n"
		"the 13 shadow sites, 2 = slope-scaled dynamic offset\n"
		"(UpdateDynamicShadowBias + InterceptCall on 0x53DDD6/0x53E0BE).\n"
		"STARTUP-ONLY: restart required.\n"
		"Receipt: [ShadowFix] ... decal=<mode> z-offset <v>.\n"
		"Runbook: docs/reports/shadow-receipts-runbook.md (INI lever table).");
	rIn("fixShadowNearPlane", "Near-plane z-hack (startup)", &fixShadowNearPlane, -1, 1,
		"Consumer: main.cpp shadow-constants block (process init only).\n"
		"-1 = follow fixShadows, 0 = vanilla 2.0 multiplier, 1 = 256.0 at\n"
		"0x8CD4F0 - the temporary near-plane raise around stencil draws\n"
		"(0x53E02B-0x53E0B2), the 'shadow stops at the ground' class.\n"
		"STARTUP-ONLY: restart required.\n"
		"Receipt: [ShadowFix] ... near=<mode> z-hack mult <v>.\n"
		"Runbook: docs/reports/shadow-receipts-runbook.md (INI lever table).");

	G("Shadows", "Blend & darkness");
	rIn("shadowDarkness", "Shadow darkness", &config->shadowDarkness, 0, 100,
		"[Shadows] surface (inert): 0..100, 50 = today's decal alpha as-is.\n"
		"Clamped at parse; no render path consumes it yet.");
	rEn("shadowBlendMode", "Blend mode", &config->shadowBlendMode, s_shadowBlend, 0,
		"[Shadows] surface (inert): 0=auto (default), 1=force multiply,\n"
		"2=force source-alpha. Clamped 0..2; no render path consumes it yet.");

	G("Shadows", "Pass toggles");
	rWn("shadowStencilVolumes", "Stencil volume pass", &config->shadowStencilVolumes,
		"[Shadows] surface (inert): 1 = today (stencil shadow volumes), 0 = off.\n"
		"No render path consumes it yet.");
	rWn("shadowDecalPass", "Decal pass", &config->shadowDecalPass,
		"[Shadows] surface (inert): 1 = today (decal shadow pass), 0 = off.\n"
		"No render path consumes it yet.");
	rEn("shadowPed", "Ped shadow override", &config->shadowPed, s_shadowForce, -1,
		"[Shadows] surface (inert): -1 = follow pedShadows (default),\n"
		"0/1 = force off/on. main.cpp fills it from pedShadows only when the\n"
		"[Shadows] shadowPed key is absent.");
	rEn("shadowVehicle", "Vehicle shadow override", &config->shadowVehicle, s_shadowForce, -1,
		"[Shadows] surface (inert): -1 = follow stencilShadows (default),\n"
		"0/1 = force off/on. main.cpp fills it from stencilShadows only when the\n"
		"[Shadows] shadowVehicle key is absent.");
	rEn("shadowStatic", "Static shadow override", &config->shadowStatic, s_shadowForce, -1,
		"[Shadows] surface (inert): -1 = follow the game (default), 0/1 = force.");
	rWn("shadowContractEnable", "Shadow render-state contract", &config->shadowContractEnable,
		"Consumer: shadowContract.cpp ShadowContract_Run(): wraps the four\n"
		"CShadows call sites and the 0x7113B0 stencil pass in a three-layer\n"
		"StateTxn. 1 = contract on, 0 = vanilla shadow passes (default).\n"
		"shadowMode=Contract(2) is the mode surface for this same switch.\n"
		"Hooks latch once installed - a full off needs a restart.");

	G("Shadows", "Diagnostics (log-based)");
	rN("shadowStateProbe", "Shadow receipts (no live counters)",
		"pipeProbeShadowState (pipelinecommon.cpp) logs the shadow-pass\n"
		"stencil/depth block at tag shadow_state (main.cpp); buildingPipe.cpp\n"
		"adds [ShadowState] bld_shadow_in / bld_shadow_out; shadowContract.cpp\n"
		"adds [ShadowContract] install and fault lines. No shadow counter is\n"
		"exposed to the menu, so nothing is shown live here: watch\n"
		"skygfx_dbg.log. drift=0xNNN is the per-column L2 driver-cache vs L3\n"
		"device disagreement mask (bit i = render state i).\n"
		"Runbook: docs/reports/shadow-receipts-runbook.md - receipt inventory,\n"
		"drift masks bit by bit, INI bisect levers and the decision tree.");
	rN("interiorShadowBracket", "Interior shadow bracket (always on)",
		"InteriorShadows_FrameEnter()/FrameLeave() bracket RenderScene\n"
		"(enter at scene start, leave at the end): indoors (CGame::currArea\n"
		"!= 0) the real-time contact-shadow sun vector is forced vertical and\n"
		"restored verbatim afterwards. No INI key and no toggle - the bracket\n"
		"is unconditional. Watch [InteriorShadows] in skygfx_dbg.log for the\n"
		"applied/currArea line.");

	G("Lighting & Sky", "Lighting & ambient");
	rFn("ambientMult", "Ambient multiplier", &config->ambientMult, 0.0f, 2.0f,
		"Global multiplier applied to timecycle ambient at upload\n"
		"(GetTimecycleAmbient, pipelinecommon.cpp). 1.0 = vanilla; 0.0-2.0.");
	rFn("ambientFloor", "Absolute ambient floor", &config->ambientFloor, 0.0f, 0.2f,
		"ClampAmbientToSky tail (pipelinecommon.cpp): minimum ambient luminance.\n"
		"Default 0.10; clamped [0..0.2]. 0 = disabled.");
	A("ambientClampEnable", "Ambient clamp (night ceiling)", RK_BOOL, &config->ambientClampEnable, 0, 0, NULL, 0, NULL,
		"ClampAmbientToSky night ceiling: ambient can never exceed sky luminance."
		"Default 0 = disabled (matches original game). 1 = enable (night-only).");
	A("transparencyEnable", "Transparency (park-restore)", RK_BOOL, &config->transparencyEnable, 0, 0, NULL, 0, NULL,
		"Park-restore cache-flush pattern for ZENABLE. Default 0 = off (AAP parity)."
		"1 = enable park-restore (legacy compatibility).");
	rFn("pbrAmbientFloor", "PBR ped/vehicle ambient floor", &config->pbrAmbientFloor, 0.0f, 1.0f,
		"Minimum ambient luminance for ped/vehicle PBR paths (0.0-1.0, default 0.0).\n"
		"Keeps peds/vehicles visible at night without a grey veil.");
	rFn("pbrIblAmbientWeight", "IBL ambient weight", &config->pbrIblAmbientWeight, 0.0f, 2.0f,
		"Dynamic-sky hemisphere ambient weight (0 = off, 0.5 default, 1 = full).");

	G("Vegetation", "Grass");
	rW("grassAddAmbient", "Add ambient", &config->grassAddAmbient);
	rW("grassBackfaceCull", "Backface cull", &config->backfaceCull);
	rW("grassFixPlacement", "Fix placement", &config->fixGrassPlacement);

	G("Lighting & Sky", "Sun & lens");
	rFn("sunCoronaIntensity", "Corona intensity", &config->sunCoronaIntensity, 0.0f, 2.0f,
		"Scales the timecycle sun corona RGB (documented range 0.0-2.0, default 0.4).");
	rFn("sunCoreIntensity", "Core intensity", &config->sunCoreIntensity, 0.0f, 2.0f,
		"Scales the sun core RGB (documented range 0.0-2.0, default 0.6).");
	rFn("sunStreakIntensity", "Streak intensity", &config->sunStreakIntensity, 0.0f, 2.0f,
		"Scales spriteBrightness / lens-flare streak brightness (0.0-2.0, default 0.5).");
	rFn("sunStreakSize", "Streak size", &config->sunStreakSize, 0.0f, 2.0f,
		"Scales spriteSize / lens-flare streak size (0.0-2.0, default 0.6).");

	G("Lighting & Sky", "Weather & timecycle");
	rE("lightningIlluminatesWorld", "Lightning illuminates", &config->lightningIlluminatesWorld, s_lightning, 0);
	rEn("coronaZtest", "Corona z-test", &config->coronaZtest, s_corona, -1,
		"No code patch is written (SilentPatchSA owns the corona z-test bytes at 0x6FB17C).\n"
		"Drives the runtime z-test enforcement in the corona shield (CCoronas::Render):\n"
		"-1 = leave alone, 0 = PS2 (disable z-test), 1 = PC (force z-test).\n"
		"readIniFile clamps this key to [-1..1].");
	// altTimecycEnable removed (exp-19 test toggle deleted, atmosphere-unification.md §5)

	G("Advanced", "Dual-pass detail");
	rW("dualPassDefault", "Dual-pass default", &config->dualPassDefault);
	rW("dualPassBuilding", "Dual-pass buildings", &config->dualPassBuilding);
	rW("dualPassVehicle", "Dual-pass vehicles", &config->dualPassVehicle);
	rW("dualPassPed", "Dual-pass peds", &config->dualPassPed);
	rW("dualPassGrass", "Dual-pass grass", &config->dualPassGrass);
	rI("zwriteThreshold", "Alpha threshold", &config->zwriteThreshold, 0, 255);
	rI("zwriteThresholdGrass", "Alpha threshold (grass)", &config->zwriteThresholdGrass, 0, 255);
	rI("zwriteThresholdPed", "Alpha threshold (ped)", &config->zwriteThresholdPed, 0, 255);

	G("Advanced", "PS2 modulate detail");
	rW("ps2ModulateBuilding", "PS2 modulate buildings", &config->ps2ModulateBuilding);
	rW("ps2ModulateGrass", "PS2 modulate grass", &config->ps2ModulateGrass);

	G("Advanced", "Normal mapping detail");
	rFn("normalMapIntensity", "Normal map intensity", &config->normalMapIntensity, 0.0f, 2.0f,
		"Live when normalMapEnable=1 and the RW normal-map plugin is present.\n"
		"readIniFile does not clamp this key; 1.0 is the default.");
	// Parity sweep (menu-row-gaps §A #5 correction): this key had NO ImGui
	// row either - the earlier audit only found it in the gate lists. It is a
	// real parsed+saved Config bool (default 1) and binds to the existing
	// RG_NORMMAP_PLG / RG_NORMMAP_ON gate lists automatically, so it dims
	// with the rest of the group when the plugin or the switch is missing.
	rWn("normalMapPlayerOnly", "Player-only normal maps", &config->normalMapPlayerOnly,
		"readIniFile / saveConfigTo: 1 (default) = apply normal maps to the\n"
		"player ped only, 0 = every ped. Dimmed while the RW normal-map plugin\n"
		"is missing or Normal mapping is off (shared gate lists own this key);\n"
		"the value is stored and round-tripped either way.");

	// (Normal buffer offset/scale rows retired with the native-first normal
	//  plan - the fields no longer exist.)

	// (Building reflection retagged to the new Buildings section, where the
	//  building-pipe selector and its reflection terms live together.)

	// Diagnostics section (postfxDumpDebug retagged out of the Switchboard;
	// diagLevel + debugOverlay rows live there too).
	G("Advanced", "Debug switches");
	rW("postfxDumpDebug", "PostFX dump debug", &config->postfxDumpDebug);
	// diagLevel: debug_handl.cpp's g_diagLevel verbosity latch (0=full,
	// 1=throttled, 2=silent). The Config field is live but the global the
	// logger reads is only synced at INI load, so the onEdit re-asserts it
	// for this session. saveConfigTo currently omits the key; the menu's
	// Save INI writer (MenuWriteMissingIniKeys) covers it.
	rIo("diagLevel", "Diagnostic verbosity", &config->diagLevel, 0, 2, diagLevelRowEdit,
		"0 = full logging, 1 = throttled, 2 = silent (dbglog_throttle lanes).\n"
		"Session-live via the onEdit sync into g_diagLevel; INI round-trip is\n"
		"covered by the menu's Save INI writer.");
	// debugOverlay: the F9 "F <id> | C 0x<code>" correlation readout. The
	// runtime flag is read once from the INI at overlay init and polled
	// every frame, so this row takes effect immediately; F9 still toggles.
	rW8n("debugOverlay", "Debug overlay (F9 readout)", &s_ovEnabled,
		"Top-left 'F <frameId> | C 0x<code>' correlation readout, drawn on the\n"
		"PostFX-final hook. Rebuilt at most 4x per second (250 ms throttle; the\n"
		"line is re-submitted unchanged in between). Default 0 (OFF) - the full\n"
		"ImGui frame cost 3-7% CPU per game frame before the throttle.\n"
		"F9 toggles it too; the menu row edits the same flag.\n"
		"Persisted as the debugOverlay INI key by the menu's Save INI writer.");

	// (velocityBufferEnable retagged to the Motion blur section, where its
	// consumer lives.)

	// ================= TAB: SSAO =================
	// Lighting-aware SSAO (2026-12-31): AO only darkens areas NOT directly lit
	// by the game's directional light (see docs/reports/ssao-integration.md).
	G("SSAO", "SSAO");
	rW("ssaoEnable", "SSAO on", &config->ssaoEnable);	// mirrors Main > Effects (same var; one write per click)
	rF("ssaoIntensity", "Strength", &config->ssaoIntensity, 0.0f, 1.0f);
	rF("ssaoRadius", "Radius (m)", &config->ssaoRadius, 0.0f, 5.0f);
	rF("ssaoPower", "Power (gamma)", &config->ssaoPower, 0.5f, 4.0f);
	rF("ssaoBias", "Depth bias (m)", &config->ssaoBias, 0.0f, 0.5f);

	G("SSAO", "SSAO lighting gate (sun-aware)");
	rF("ssaoLightGate", "Sun-lit exclusion", &config->ssaoLightGate, 0.0f, 1.0f);
	rF("ssaoFadeStart", "Distance fade start (m)", &config->ssaoFadeStart, 10.0f, 300.0f);
	rF("ssaoFadeEnd", "Distance fade end (m)", &config->ssaoFadeEnd, 11.0f, 400.0f);

	G("SSAO", "SSAO temporal & blur");
	rW("ssaoTemporalEnable", "Temporal", &config->ssaoTemporalEnable);
	rF("ssaoTemporalBlend", "Temporal blend", &config->ssaoTemporalBlend, 0.01f, 0.95f);
	rI("ssaoBlurPasses", "Blur passes (quality)", &config->ssaoBlurPasses, 0, 3);
	rF("ssaoBlurRadius", "Blur radius", &config->ssaoBlurRadius, 1.0f, 8.0f);
	rF("ssaoDepthThreshold", "Depth threshold", &config->ssaoDepthThreshold, 0.001f, 0.1f);

	G("SSAO", "SSAO debug");
	rEn("ssaoDebugView", "Debug view", &config->ssaoDebugView, s_ssaoDebug, 0,
		"0 = AO applied to the scene.\n"
		"1 = show the AO(+sun gate) buffer only - dark = occluded, white = unoccluded\n"
		"    (sun-facing pixels stay white because the gate suppressed their AO).\n"
		"2 = bypass (SSAO pass runs, nothing is composited).");

	// ================= TAB: Motion blur =================
	// Master switch lives HERE (was only on Main > Effects + PostFX): the
	// section's own pane is where a user looks to toggle the effect, and the
	// ON/OFF pill in the nav promised a switch this pane did not carry.
	// Same variable the pass gate reads (postfx.cpp skips the MotionBlur pass
	// while motionBlurEnable=0), so the toggle is live this frame.
	G("Motion blur", "Motion blur");
	rWn("motionBlurEnable", "Motion blur on", &config->motionBlurEnable,
		"Master switch of the motion-blur pass. 0 = postfx.cpp skips the pass\n"
		"entirely (PFG_MOTIONBLUR). Mirror of the Main > Effects and PostFX\n"
		"checklist rows - same variable, one write path.");
	rFn("motionBlurStrength", "Strength", &config->motionBlurStrength, 0.0f, 1.0f,
		"Overall blur intensity. 0 = no blur even with the switch on.");
	rFn("motionBlurRadial", "Radial", &config->motionBlurRadial, 0.0f, 1.0f,
		"Radial component from the screen centre (speed-line style smear).");
	rFn("motionBlurSpeedFactor", "Speed factor", &config->motionBlurSpeedFactor, 0.0f, 2.0f,
		"How much camera velocity feeds the blur.");
	rWn("motionBlurCameraAware", "Camera-aware", &config->motionBlurCameraAware,
		"Reduces blur while the camera itself is moving fast.");

	// Velocity buffer feeds the reprojection - retagged here from the
	// Switchboard's rendering features so the effect and its input live
	// in one section.
	G("Motion blur", "Velocity buffer");
	rWn("velocityBufferEnable", "Velocity buffer", &config->velocityBufferEnable,
		"Screen-space velocity target the motion-blur reprojection reads.\n"
		"Retagged here from the Switchboard's rendering features.");

	// ================= TAB: God rays =================
	G("God rays", "God rays");
	rWn("godRaysEnable", "God rays on", &config->godRaysEnable,
		"Master switch (mirror of Main > Effects).\n0 = the shaft pass is skipped this frame.");
	rF("godRaysExposure", "Exposure", &config->godRaysExposure, 0.0f, 0.05f);
	rF("godRaysDecay", "Decay", &config->godRaysDecay, 0.0f, 2.0f);
	rF("godRaysDensity", "Density", &config->godRaysDensity, 0.0f, 2.0f);
	rF("godRaysWeight", "Weight", &config->godRaysWeight, 0.0f, 5.0f);
	rI("godRaysNumSamples", "Samples", &config->godRaysNumSamples, 1, 64);

	// ================= TAB: Height fog =================
	G("Height fog", "Height fog");
	rWn("heightFogEnable", "Height fog on", &config->heightFogEnable,
		"Master switch (mirror of Main > Effects).\n0 = the fog pass is skipped this frame.");
	rFn("heightFogDensity", "Density", &config->heightFogDensity, 0.0f, 0.01f,
		"Exponential distance density. 0 = default 0.0015; clamped to 0.004 in-game so fog never becomes a wall.");
	rFn("heightFogHeightFalloff", "Height falloff", &config->heightFogHeightFalloff, 0.0f, 5.0f,
		"exp(-falloff * height). 0 = default 0.1 in-game - a literal 0 means NO height falloff (fog at every altitude), that was the blue-wash bug.");
	rF("heightFogStartHeight", "Start height", &config->heightFogStartHeight, -100.0f, 500.0f);
	rF("heightFogR", "Fog R", &config->heightFogR, 0.0f, 1.0f);
	rF("heightFogG", "Fog G", &config->heightFogG, 0.0f, 1.0f);
	rF("heightFogB", "Fog B", &config->heightFogB, 0.0f, 1.0f);
	rFn("heightFogTimecycleScale", "Timecycle scale", &config->heightFogTimecycleScale, 0.0f, 5.0f,
		"All-zero R/G/B = use the timecycle horizon colour.\nAdds timecycleScale/fogStart density (capped at 0.001) - atmosphere, not the main density.");

	// ================= TAB: SMAA =================
	G("SMAA", "SMAA");
	rWn("smaaEnable", "SMAA on", &config->smaaEnable,
		"Mirror of the switch on the main pane. SMAA has no other settings - \nquality is fixed by the implementation, so this switch is the whole feature.");

	// ================= TAB: Pipe chain =================
	G("Pipe chain", "Pipe chain");
	rWn("pipeChainEnable", "Pipe chain / SSR on", &config->pipeChainEnable,
		"Master switch (mirror of Main > Effects).\nIntensity and the reflection kill-switch below are inactive while this is 0.");
	rFn("pipeChainIntensity", "Intensity", &config->pipeChainIntensity, 0.0f, 1.0f,
		"Strength of the screen-space reflections packed by the geometry pipes\n(dull wood/road ~invisible, chrome mirror, car paint a clearcoat hint).");
	rWn("pipeChainReflEnable", "Reflection pass", &config->pipeChainReflEnable,
		"1 = the pipe-chain reflection composite runs. 0 = the reflection\n"
		"kill-switch in postfx.cpp skips it even when PipeChain is on.\n"
		"Clamped [0..1] by readIniFile.");

	// ================= TAB: Radiosity =================
	// The style combo is PresetChoice user #1 (see RADIOSITY STYLE PROFILE
	// above BuildSettingRows): it stages the switches/knobs below as one
	// preset and shows "Custom" when any of them diverges. RAGE (GTA V)
	// maps onto the landed RAGE-SS path in postfx.cpp.
	G("Radiosity", "Radiosity");
	rEo("radiosityType", "Radiosity style", &s_radChoice.active, s_radTypeNames, 0,
		RadiosityTypeRowEdit,
		"Preset over the radiosity switches and tuning knobs below:\n"
		"Off / SA classic (PS2 path) / SA VCS (shader path, the one the VCS PS2 preset uses) /\n"
		"RAGE (GTA V) (RAGE-SS: shader path, 4 accumulation passes, AO-gated indirect).\n"
		"Editing any bound row flips the combo to Custom and keeps the edited set;\n"
		"re-selecting Custom restores it, selecting a preset re-applies it.\n"
		"Menu-local selector: it stages the Config fields, nothing is persisted.");
	A("doRadiosity", "Radiosity on", RK_BOOL, &config->doRadiosity, 0, 0, NULL, 0, RadiosityFieldRowEdited,
		"Master switch (mirror of Main > Effects).\nThe post-processing half has its own switch (radiosityEnable, below).");
	A("radiosityEnable", "Radiosity (post-processing)", RK_BOOL, &config->radiosityEnable, 0, 0, NULL, 0, RadiosityFieldRowEdited,
		"Post-processing composite gate (postfx.cpp Radiosity): 0 skips the pass even with\n"
		"Radiosity on. Mirror of Main > Effects; non-legacy INIs default it to 0.");
	rEo("radiosity", "Radiosity type", &config->radiosity, s_rad, 0, RadiosityFieldRowEdited,
		"Raw path selector: PS2 = SA classic, Shader = the shader radiosity path.");
	rIo("radiosityFilterPasses", "Filter passes", &config->radiosityFilterPasses, 0, 8, RadiosityFieldRowEdited, NULL);
	rIo("radiosityRenderPasses", "Render passes", &config->radiosityRenderPasses, 0, 8, RadiosityFieldRowEdited, NULL);
	rIo("radiosityIntensity", "Intensity", &config->radiosityIntensity, 0, 255, RadiosityFieldRowEdited, NULL);
	A("radiosityAO", "AO-gated indirect", RK_BOOL, &config->radiosityAO, 0, 0, NULL, 0, RadiosityFieldRowEdited,
		"1 = modulate the RAGE-SS indirect by the SSAO buffer; 0 = exact old output.");
	A("radiosityAOStrength", "AO strength", RK_FLOAT, &config->radiosityAOStrength, 0.0f, 1.0f, NULL, 0, RadiosityFieldRowEdited,
		"Blend of the AO multiply (c2.x in radiosityPS): 0 = no darkening, 1 = full AO.");
	rN("rageRadiosity", "RAGE (GTA V) radiosity",
		"RAGE-SS screen-space indirect: shader path with multi-iteration accumulation\n"
		"(render passes, geometric falloff), cos-weighted solid-angle mask, AO-gated indirect.");

	// ================= TAB: Colour filter =================
	G("Colour filter", "Colour filter / YCbCr");
	// Mirror of the Main > Effects master switch. MUST carry the same
	// cfEnableRowIntent onEdit hook: main_config.cpp's cfEnableHeal() repairs
	// any colorFilterEnable write that did not record user intent (called every
	// frame from derivePipelineFromPipes -> ColourFilter_switch), so a plain
	// rWn row here was silently reverted to the latched value on the very next
	// frame - the "Use colour filter toggle does nothing / is permanent" bug.
	A("colorFilterEnable", "Use colour filter", RK_BOOL, &config->colorFilterEnable, 0, 0, NULL, 0, cfEnableRowIntent,
		"Pass gate (mirror of the Main pane row, same user-intent latch):\n0 = bypass the pass entirely - the first thing to try when the screen\ngoes black. Which filter runs is the Colour filter dropdown on\nRendering pipes.");
	rW8("YCbCrCorrection", "YCbCr correction", &config->bYCbCrFilter);
	rF("lumaScale", "Y scale", &config->lumaScale, 0.0f, 10.0f);
	rF("lumaOffset", "Y offset", &config->lumaOffset, -1.0f, 1.0f);
	rF("CbScale", "Cb scale", &config->cbScale, 0.0f, 10.0f);
	rF("CbOffset", "Cb offset", &config->cbOffset, -1.0f, 1.0f);
	rF("CrScale", "Cr scale", &config->crScale, 0.0f, 10.0f);
	rF("CrOffset", "Cr offset", &config->crOffset, -1.0f, 1.0f);
	rF("rgb1Mult", "RGB1 mult", &config->rgb1Mult, 0.0f, 2.0f);
	rF("rgb2Mult", "RGB2 mult", &config->rgb2Mult, 0.0f, 2.0f);

	G("Colour filter", "Colour filter crop (blur offsets)");
	rIn("blurLeft", "Crop offset left", &config->offLeft, -1000, 1000, "config->offLeft");
	rIn("blurTop", "Crop offset top", &config->offTop, -1000, 1000, "config->offTop");
	rIn("blurRight", "Crop offset right", &config->offRight, -1000, 1000, "config->offRight");
	rIn("blurBottom", "Crop offset bottom", &config->offBottom, -1000, 1000, "config->offBottom");
	G("Colour filter", "Lens group");
	rFn("caIntensity", "Chromatic aberration", &config->caIntensity, 0.0f, 1.0f,
		"0 = off. RGB channel offset toward the screen edges.");
	rFn("vignetteIntensity", "Vignette", &config->vignetteIntensity, 0.0f, 1.0f,
		"0 = off. Radius/contrast are hard-coded 0.85/0.45 in FxVignette and have\n"
		"no INI key or reader; the live vignette is the IV grade's [Vignette\n"
		"intensity] row (inscribed clean circle + falloff, see that row).");

	// (grainFilter retagged to the Film grain section - both halves of the
	// grain feature share one pane now.)

	// ================= TAB: Tonemap =================
	// Slider bounds match the authoritative clamps: main_config.cpp
	// clampTonemapExposureRanges and menu_sections.cpp ClampMenuRanges.
	// Exposure window: Min [-0.5..0.5], Max [-0.5..1.0], Min <= Max (negatives
	// legal for deliberate darkening; Min pinned to Max if it exceeds it).
	// Curve intensities: [-1..1]; PivotCurve builds the gain ramp as
	// 1 + lows*(1 - saturate(x/m)) + highs*saturate((x-m)/(1-m)) with no
	// extra identity cutoff.
	G("Tonemap", "Tonemap");
	rW("tonemapAutoExposure", "Frame-adaptive exposure", &config->tonemapAutoExposure);
	rF("tonemapAdaptSpeed", "Adapt speed", &config->tonemapAdaptSpeed, 0.01f, 1.0f);
	rF("tonemapKeyStrength", "Key strength", &config->tonemapKeyStrength, 0.0f, 1.0f);
	rFn("tonemapMinExposure", "Min exposure", &config->tonemapMinExposure, -0.5f, 0.5f,
		"Floor of the auto-exposure window; clamped [-0.5..0.5].\nNegative values darken deliberately; Min is pinned to Max if it exceeds it.");
	rFn("tonemapMaxExposure", "Max exposure", &config->tonemapMaxExposure, -0.5f, 1.0f,
		"Ceiling of the auto-exposure window; clamped [-0.5..1.0].\nMin is pinned to Max if it exceeds this value.");
	rFn("tonemapCurveLows", "Curve lows", &config->tonemapCurveLows, -1.0f, 1.0f,
		"Shadows (region below Curve Mid Point): negative darkens, positive lifts.\nClamped [-1..1]; 0 = passive (gain stays 1.0 on the low side).");
	rFn("tonemapCurveHighs", "Curve highs", &config->tonemapCurveHighs, -1.0f, 1.0f,
		"Highlights (region above Curve Mid Point): negative pulls down, positive boosts.\nClamped [-1..1]; 0 = passive (gain stays 1.0 on the high side).");
	rFn("tonemapCurveMid", "Curve Mid Point", &config->tonemapCurveMid, 0.0f, 1.0f,
		"Pivot where the low-curve region ends and the high-curve region begins.");
	rF("tonemapBlackLift", "Black lift", &config->tonemapBlackLift, 0.0f, 0.1f);
	rEn("tonemapOperator", "Operator", &config->tonemapOperator, s_tonemapOps, 0,
		"0 = filmic (default), 1 = ACES 1.3, 2 = ACES 2.0, 3 = AgX, 4 = Frostbite, 5 = GT7,\n"
		"6 = ACEScc (log grading encoding: encode -> grade in log -> decode, spec Eq.1/Eq.3).\n"
		"Swap only when > 0 - the stock Hable/Uncharted2 filmic curve stays put at 0.\n"
		"Applied by postfx_colourfilter.cpp (FxTonemapLut pass).\n"
		"NOTE: 6 works in-session but reverts to GT7 (5) after a restart until the\n"
		"tonemapOperator INI loader clamp 0..5 is widened to 0..6 (main_config.cpp:2714).");
	rFn("chromaSaturation", "Saturation (op 2)", &config->chromaSaturation, 0.5f, 2.0f,
		"Luma-preserving saturation trim for the ACES 2.0 hue-preserving grade.\n"
		"1.0 = neutral (vanilla-matching: our levels land ~0.8x scene chroma).\n"
		"Values > ~1.1 re-crush the foliage blue channel (yellow return).\n"
		"Operators 0/1/3/4/5/6 ignore it.");
	rFn("chromaContrast", "Contrast trim (op 2)", &config->chromaContrast, 0.8f, 1.4f,
		"Multiplier on the timecycle pivot contrast (c6.y) inside the hue-preserving\n"
		"grade. 1.0 = unchanged. Contrast is otherwise timecycle-driven and already\n"
		"receipted by [Contrast].");
	// --- ACES / eye-adaptation hard-coded knobs (note rows, RK_NONE) -------
	// Report-only proposals live in docs/reports/aces20-official-alignment.md;
	// no INI key exists for any of these, so they render as greyed notes.
	rN("aces20Tonescale", "ACES 2.0 tonescale [hard-coded]",
		"Operator 2 (OpAces20, shaders/ps/TonemapLUT.hlsl) - Michaelis-Menten tone\n"
		"scale + flare term, constants m2=24.9763073 s2=9.93461981\n"
		"g=1.09839444 t1=0.0448692404, white renorm invWhite=1/1.7616 so scene\n"
		"white (1.0) lands on display white, ACES20_TOE_FLOOR=0 (dark-end floor\n"
		"off). Verified vs docs.acescentral.com tone-mapping spec: S-shaped,\n"
		"monotonic, mid-grey log-log slope 1.220 < 1.55 bound. OFFICIAL preset:\n"
		"ACES20_OFFICIAL_SDR=1 compiles the Academy aces-core 100-nit constants\n"
		"(m2=1.047104 s2=0.919858 g=1.15 t1=0.04, no renorm) that reproduce the\n"
		"docs table exactly (0.18->10.000 nits, 1.0->45.757) - ships OFF so the\n"
		"restored look is untouched. Runtime key aces20Preset = report-only.");
	rN("acesccMode", "ACEScc mode [hard-coded]",
		"Operator 6 (OpAcescc) - spec-exact ACEScc encode/decode\n"
		"(docs.acescentral.com/encodings/acescc: 9.72/17.52, 2^-16/2^-15\n"
		"branches) with a CDL-linear log contrast (slope 1.15, mid-grey 0.18\n"
		"fixed point) and an exponential shoulder to ACEScc(1.0). ACEScc is a\n"
		"GRADING encoding, not an output transform - see the report for why the\n"
		"operator slot is the pragmatic exposure. Report-only keys: acesccSlope,\n"
		"acesccShoulder. Restart caveat in the Operator row above.");
	rN("eyeAdaptEase", "Eye adaptation (asymmetric) [DISABLED - killed]",
		"DISABLED 2027-01-01: kSceneAdaptKillSwitch = true\n"
		"(postfx_luminance.cpp) turns the whole eye-adaptation design OFF in\n"
		"general gameplay - zone ease (dwell/ramp), shelter dampen/latch, the\n"
		"sceneLuma slew, the CPU ease state machine and auto exposure are all\n"
		"unreachable; the log proves it with [DarkKill] adapt=off stretch=off\n"
		"and [EyeAdapt] ... killed=1. Report: docs/reports/darkening-disable.md.\n"
		"The original design text below is kept for a possible re-enable:\n"
		"CPU-side exposure ease (postfx_colourfilter_modern.cpp, auto=0 path):\n"
		"deadband +-15% around the current exposure = no movement (stops random\n"
		"dark/bright swings in normal play); slow dark fade only while the dark\n"
		"latch is set (interior blend >= 0.5 or sceneLuma < 0.08, exit above\n"
		"0.14 - hysteresis); bright direction always instant (9.0/s vs 0.8/s\n"
		"dark, ~2.9 s to 90%). sceneLuma feeding [Contrast]/PostGrade is\n"
		"slew-limited ASYMMETRIC (8.0/s up, 0.5/s down).\n"
		"PEAK-HOLD: the eye targets the recent MAX of the raw target - held\n"
		"100% for 3 s, then decays at the dark rate - so brightness jumps up\n"
		"instantly but never drops suddenly (camera-turn proof, report section\n"
		"13). BOUNDS (waterproof): eye output stays within 0.60x..1.60x of the\n"
		"peak-held target, absolute clamp [0.15, 8.0], adaptation dt capped at\n"
		"100 ms. Receipts: [EyeAdapt] ease ... pk=... clamp=0/1 (2 s).\n"
		"Report-only keys: eyeDeadband / eyeLightRate / eyeDarkRate /\n"
		"eyeDarkEnter / eyeDarkExit / eyeLumaRate / eyeLumaUpRate / eyeBandLo /\n"
		"eyeBandHi / eyePeakHoldMs.");

	// Brightness-slider contract (docs/reports/aces-tonemap-chain.md). Read-only
	// on the game side: there is no Config field and nothing to persist, so this
	// is an RK_NONE note row (the qualityPreset / rageRadiosity pattern) that
	// surfaces the wiring and its identity point in the pane.
	rN("gtaPrefsBrightness", "In-game brightness (read-only)",
		"GTA SA's own BRIGHTNESS slider - CMenuManager::m_PrefsBrightness (0xBA6784),\n"
		"default/middle 256. READ-ONLY: neither this menu nor the tonemap writes it\n"
		"or gta_sa.set.\n"
		"postfx_colourfilter_modern.cpp maps it to the tonemap baseline:\n"
		"  baseExposure = 0.30 * (prefs / 256)\n"
		"so MID (256) = the tuned baseline (identity), below 256 = darker, above =\n"
		"brighter, applied exactly once in the exposure product. SA exposes no\n"
		"contrast/gamma preference at all - its only display gamma is CGamma's ramp\n"
		"(power 1.2 - 0.7*prefs/512), which is pinned to the baseline power 1.2 so\n"
		"the slider drives the tonemap once, not twice.\n"
		"Bottom bound: exposure can never fall below the 0.15 guard (tonemapMinExposure\n"
		"/ Tonemap.hlsli), so downward range is smallest in the darkest scenes.");
	rN("tonemapRangeStretch", "Levels stretch (range/contrast) [DISABLED - killed]",
		"DISABLED 2027-01-01: kTonemapRangeKill = 1 (Tonemap.hlsli) forces\n"
		"rangeAmt = 0 (identity) - the scene-luma-driven stretch no longer steps\n"
		"the whole frame while driving; [Contrast]/[Sat] print amt=0.00 killed=1.\n"
		"Report: docs/reports/darkening-disable.md. Design text kept below:\n"
		"PostGrade's black-anchored levels stretch - the daylight range/contrast\n"
		"control - is still HARD-CODED: kTonemapRangeLo/Hi/Black/Gain =\n"
		"0.28 / 0.46 / 0.05 / 0.45 (shaders/include/Tonemap.hlsli), mirrored by the\n"
		"[Contrast] receipt in postfx_colourfilter_modern.cpp. No INI key exists;\n"
		"a `tonemapRangeGain`/`tonemapRangeWindow` key pair is a report-only\n"
		"proposal (docs/reports/aces-tonemap-chain.md) - new keys are not added\n"
		"from this lane.");

	// ================= GTA IV (grade) =================
	// The IV grade's stage bits/sliders live here (the former "IV grade" tab
	// was merged in). ivGradeEnable is intentionally keyed twice: the
	// "GTA IV grade" row on Main > Effects and the "IV grade on" row below,
	// both bound to &config->ivGradeEnable. GetCoverageRows dedupes by key,
	// so the "All Settings" tab lists it once. The grade is an ordinary
	// PostFX effect toggle, independent of the selected pipes.
	G("GTA IV", "Grade");
	// Grade master switch lives here and on Main > Effects (same field): the
	// section's pane is where the grade is tuned, so the on/off lives next to
	// its sliders. Plain bool, no onEdit.
	A("ivGradeEnable", "IV grade on", RK_BOOL, &config->ivGradeEnable, 0, 0, NULL, 0, NULL,
		"Mirror of the Main-pane GTA IV grade switch (same field): runs the IV\ncolour-grade pass. Independent of the pipes.");

	G("GTA IV", "Grade components");
	// Per-stage ON/OFF bits (postfx un-bulking; postfx.cpp's stage map):
	// bit0 exposure, bit1 desaturation, bit2 gamma, bit3 vignette
	// (intensity+radius+contrast), bit4 bloom. Each row is one bit of
	// Config::ivGradeMask (RK_MASK) - all bits on = today's look.
	rM("ivGradeMaskExposure", "Exposure stage", IVGMB_EXPOSURE,
		"IV grade stage: exposure (Config::ivGradeMask bit0).\n"
		"Off feeds the shader the neutral exposure 1.0.");
	rM("ivGradeMaskDesaturation", "Desaturation stage", IVGMB_DESATURATION,
		"IV grade stage: desaturation (Config::ivGradeMask bit1).\n"
		"Off feeds the shader the neutral 0.0.");
	rM("ivGradeMaskGamma", "Gamma stage", IVGMB_GAMMA,
		"IV grade stage: gamma (Config::ivGradeMask bit2).\n"
		"Off feeds the shader the neutral gamma 1.0.");
	rM("ivGradeMaskVignette", "Vignette stage", IVGMB_VIGNETTE,
		"IV grade stage: vignette - intensity, radius and contrast share one\n"
		"bit (Config::ivGradeMask bit3). Off zeroes the intensity only\n"
		"(radius/contrast stay uploaded: the shader does rcp(radius)).");
	rM("ivGradeMaskBloom", "Bloom stage", IVGMB_BLOOM,
		"IV grade stage: bloom (Config::ivGradeMask bit4).\n"
		"Off feeds the shader the neutral 0.0 bloom intensity.");
	// Reserved bits: no shader stage exists for them (g_ivGradePSBytes has no
	// saturation/curves input), so the rows stay greyed with the reason.
	rN("ivGradeMaskSaturation", "Saturation stage [reserved]",
		"Reserved: Config::ivGradeMask bit5. postfx.cpp has no saturation stage -\n"
		"ivSaturation is a stored field with no shader consumer. The bit keeps\n"
		"its number so a future stage can claim it without a renumber.");
	rN("ivGradeMaskCurves", "Curves stage [reserved]",
		"Reserved: Config::ivGradeMask bit6. postfx.cpp has no curves stage -\n"
		"ivCurves is a stored field with no shader consumer. The bit keeps\n"
		"its number so a future stage can claim it without a renumber.");

	rEo("ivGradePreset", "Grade preset", &s_ivGradeChoice.active, s_ivGradePresetNames, 0,
		IvGradePresetRowEdit,
		"Stages the grade knobs and stage bits as one set (PresetChoice user #4):\n"
		"IV Full = every stage on (the IV-mode defaults, today's look), mask 0x7F.\n"
		"IV Grade-only = the colour-grade bits only (exposure, desaturation,\n"
		"gamma), mask 0x07; vignette and bloom are switched off.\n"
		"IV Off = neutral grade (no desaturation/saturation/curves/vignette/\n"
		"bloom, gamma and exposure 1), mask 0.\n"
		"Editing any grade knob or stage bit flips the combo to Custom and keeps\n"
		"that set (mask included); re-selecting Custom restores it, selecting a\n"
		"preset re-applies it.");

	// The Config-backed stage knobs. rFg marks the rows tracked by the grade
	// preset; dead rows are RK_STATICF (stored + saved, no consumer).
	#define rFg(K,L,P,LO,HI,NT) A(K,L,RK_FLOAT,(P),(LO),(HI),NULL,0,IvGradePresetSyncChoice,(NT))
	rFg("ivDesaturation", "Desaturation", &config->ivDesaturation, 0.0f, 2.0f,
		"Colour wash toward grey. 0 = full colour, 1 = heavily desaturated IV-grade look.");
	rFg("ivGamma", "Gamma", &config->ivGamma, 0.5f, 2.0f,
		"Midtone brightness curve of the IV grade (1.0 = neutral).");
	rSFn("ivSaturation", "Saturation [dead]", &config->ivSaturation,
		"[dead] postfx.cpp does not read ivSaturation: the value is stored, saved,\n"
		"logged as [IVDeadKey] at parse and staged by the grade preset, but no\n"
		"render path consumes it yet.");
	rSFn("ivCurves", "Curves [dead]", &config->ivCurves,
		"[dead] postfx.cpp does not read ivCurves: the value is stored, saved,\n"
		"logged as [IVDeadKey] at parse and staged by the grade preset, but no\n"
		"render path consumes it yet.");
	rFg("ivVignetteIntensity", "Vignette intensity", &config->ivVignetteIntensity, 0.0f, 2.0f,
		"Vignette-shaped darkening strength (0 = off, 1.0 = corners fully black).\n"
		"EFFECTIVE SHAPE = the inscribed clean circle: centre of the screen is\n"
		"never darkened, circle touches the top and bottom edges, then a smooth\n"
		"falloff to the corners (eye-focus model; shaders/include/\n"
		"VignetteCommon.hlsli, applied by the tonemap pass). Gated by the IV\n"
		"grade enable + the [Vignette stage] bit; off in cutscenes.");
	rFg("ivVignetteRadius", "Vignette radius", &config->ivVignetteRadius, 0.0f, 2.0f,
		"LEGACY radial shape only: used only on pipelines that draw no tonemap\n"
		"pass (legacyFaithful / PS2 / Xbox / VC-S). The inscribed-circle shape\n"
		"ignores it - the clean circle is fixed at half the screen height.");
	rFg("ivVignetteContrast", "Vignette contrast", &config->ivVignetteContrast, 0.0f, 5.0f,
		"LEGACY radial shape only (see [Vignette radius]); the inscribed-circle\n"
		"shape has a fixed quintic falloff with no hardness knob.");
	rFg("ivBloomIntensity", "Bloom", &config->ivBloomIntensity, 0.0f, 2.0f,
		"Highlight bloom strength around bright pixels.");
	rFg("ivExposure", "Exposure", &config->ivExposure, 0.0f, 3.0f,
		"Overall exposure multiplier (1.0 = neutral).");
	#undef rFg

	// ================= GTA IV legacy keys (inert storage) =================
	// [dead] rows below (ivWater / ivShadows / ivPeds / ivWeather): these keys
	// are stored, saved and logged as [IVDeadKey] at parse, but no consumer
	// reads them. They are RK_STATIC so RowIsGrey() greys them out instead of
	// showing a working switch; promote back to rEo only when a consumer with
	// a receipt exists.
	G("GTA IV", "Legacy keys");
	rSn("ivWater", "Water [dead]", &config->ivWater,
		"[dead] stored, saved and logged as [IVDeadKey] at parse; no consumer.\n"
		"Live water controls: the waterStyle row and the Water section.");
	rSn("ivShadows", "Shadows [dead]", &config->ivShadows,
		"[dead] stored, saved and logged as [IVDeadKey] at parse; no consumer.\n"
		"Live shadow controls are in the Shadows section.");
	rSn("ivPeds", "Peds [dead]", &config->ivPeds,
		"[dead] stored, saved and logged as [IVDeadKey] at parse; no consumer.\n"
		"Live ped contracts are in the Peds section.");
	rSn("ivWeather", "Weather [dead]", &config->ivWeather,
		"[dead] stored, saved and logged as [IVDeadKey] at parse; no consumer.");

	// ================= TAB: SSS =================
	G("SSS", "Screen-space SSS");
	rW("sssEnable", "SSS on", &config->sssEnable);		// mirrors Main > Effects
	rF("sssIntensity", "Global intensity", &config->sssIntensity, 0.0f, 1.0f);
	rF("sssVegIntensity", "Vegetation", &config->sssVegIntensity, 0.0f, 1.0f);
	rF("sssSkinIntensity", "Skin", &config->sssSkinIntensity, 0.0f, 1.0f);
	rF("sssClothIntensity", "Cloth", &config->sssClothIntensity, 0.0f, 1.0f);
	rW("sssPostProcessEnable", "Post-process blur", &config->sssPostProcessEnable);
	rF("sssPostProcessStrength", "Post-process strength", &config->sssPostProcessStrength, 0.0f, 1.0f);
	rF("sssPostProcessRadius", "Post-process radius", &config->sssPostProcessRadius, 0.0f, 20.0f);
	rF("sssPostProcessThreshold", "Post-process threshold", &config->sssPostProcessThreshold, 0.0f, 1.0f);
	rF("sssAmbientBoost", "Ambient boost", &config->sssAmbientBoost, 0.0f, 2.0f);

	G("SSS", "Material enhancement (skin)");
	rW("skinEnhanceEnable", "Skin enhance", &config->skinEnhanceEnable);
	rF("skinWrapFactor", "Skin wrap factor", &config->skinWrapFactor, 0.0f, 1.0f);
	rF("skinSpecularPower", "Skin specular power", &config->skinSpecularPower, 0.0f, 100.0f);
	rF("skinSpecularStrength", "Skin specular strength", &config->skinSpecularStrength, 0.0f, 2.0f);
	rF("skinSSSStrength", "Skin SSS strength", &config->skinSSSStrength, 0.0f, 1.0f);
	// ROUGH CLEANUP (2026-11-10): the Hair and Vegetation enhancement rows were
	// removed together with their Config fields - dead levers for features with
	// zero render consumers.

	// ================= TAB: VCS trails =================
	G("VCS trails", "VCS trails");
	rWn("vcsTrails", "VCS trails on", &config->vcsTrails,
		"Master switch (mirror of Main > Effects).\n0 = no trail draws at all.");
	rI("trailsLimit", "Trail limit", &config->trailsLimit, 0, 255);
	rI("trailsIntensity", "Trail intensity", &config->trailsIntensity, 0, 255);
	rI("trailsResolution", "Trail resolution", &config->trailsResolution, 1, 4);

	// ================= TAB: Water =================
	G("Water", "Water style & quality");
	rE("waterStyle", "Water style", &config->waterStyle, s_waterSty, 0);
	rEo("waterPreset", "Water preset (tunables)", &s_waterChoice.active, s_waterPresetNames, 0,
		WaterPresetRowEdit,
		"Stages the 8 most-edited water tunables as one set (PresetChoice user #3):\n"
		"tile scale, fresnel power, specular power/intensity, foam threshold,\n"
		"normal strength, reflection strength and reflection mix.\n"
		"Xbox / IV / V / GTA5 stage the matching WaterProfile constants (GTA5 is\n"
		"the RAGE profile; the Water style row above selects the shader entry).\n"
		"Editing any tracked row flips the combo to Custom and keeps that set;\n"
		"re-selecting Custom restores it, selecting a preset re-applies it.\n"
		"Menu-local selector: it only stages the Config rows, nothing is persisted\n"
		"(the hidden waterOverrides key stays the persistence owner).");
	rE("waterQuality", "Water quality", &config->waterQuality, s_waterQ, 0);
	rWn("waterUseTimecycle", "Colour from timecycle", &config->waterUseTimecycle,
		"1 = water colour/alpha from timecyc, 0 = the Deep/Shallow keys below win.");

	G("Water", "Water appearance");
	rW("waterParallaxEnable", "Parallax", &config->waterParallaxEnable);
	rF("waterParallaxScale", "Parallax scale", &config->waterParallaxScale, 0.0f, 4.0f);
	A("waterNormalStrength", "Normal strength", RK_FLOAT, &config->waterNormalStrength, 0.0f, 4.0f, NULL, 0, WaterPresetSyncChoice, NULL);
	rFw("waterFresnelPower", "Fresnel power", &config->waterFresnelPower, 0.0f, 12.0f, WATER_FIELD_FRESNEL_POWER);
	rFw("waterSpecularPower", "Specular power", &config->waterSpecularPower, 1.0f, 1024.0f, WATER_FIELD_SPEC_POWER);
	rFw("waterSpecularIntensity", "Specular intensity", &config->waterSpecularIntensity, 0.0f, 4.0f, WATER_FIELD_SPEC_INT);
	rF("waterUnderwaterFog", "Underwater fog", &config->waterUnderwaterFog, 0.0f, 4.0f);
	rFw("waterFoamThreshold", "Foam threshold", &config->waterFoamThreshold, 0.0f, 1.0f, WATER_FIELD_FOAM_THRESH);
	rF("waterFoamSoftness", "Foam softness", &config->waterFoamSoftness, 0.0f, 1.0f);
	rF("waterShallowR", "Shallow R", &config->waterShallowR, 0.0f, 1.0f);
	rF("waterShallowG", "Shallow G", &config->waterShallowG, 0.0f, 1.0f);
	rF("waterShallowB", "Shallow B", &config->waterShallowB, 0.0f, 1.0f);
	rF("waterDeepR", "Deep R", &config->waterDeepR, 0.0f, 1.0f);
	rF("waterDeepG", "Deep G", &config->waterDeepG, 0.0f, 1.0f);
	rF("waterDeepB", "Deep B", &config->waterDeepB, 0.0f, 1.0f);

	// --- Water feature switches: every water feature one row, so the water
	// pipe can be treated one piece at a time. (The two formerly greyed W7-A
	// / W7-B rows are live now — Config fields + parse/save landed; the staged
	// diff they came from is .serena/agent-reports/dbg-menu-categories.md.)
	G("Water", "Water feature switches");
	rWn("waterParallaxEnable", "Water pipe (master)", &config->waterParallaxEnable,
		"Master switch of the whole custom water pipe (main.cpp's draw gate).\n0 = the game's original water draw.");
	rWn("mirrorDistortionFix", "Mirror distortion fix", &config->mirrorDistortionFix,
		"CMirrors composite: overdraws the mirror blit with a per-pixel\n"
		"projective fetch (FusionFix mirrorPS1.asm port, mirrorPass.cpp).\n"
		"0 = the game's fixed-UV fullscreen blit (vanilla).");
	rIo("reflectionMsaaLevel", "Reflection MSAA level", &config->reflectionMsaaLevel, 0, 8,
		MsaaLevelRowEdit,
		"0/2/4/8. RW3.6 rasters have no multisample API, so the level\n"
		"SUPERsamples the vehicle env-map raster (envMapSize x level, cap 2048).\n"
		"readIniFile keeps only {0,2,4,8} and discards anything else on load;\n"
		"the row's onEdit snaps your edit to the nearest legal level (mirror of\n"
		"the Vehicle section's row - same variable, one write path).");
	rFn("waterUnderwaterFog", "Underwater fog strength", &config->waterUnderwaterFog, 0.0f, 4.0f,
		"Depth/blue wash when the camera is below the surface (postfx_underwater.cpp).\n0 = no underwater fog at all.");
	// (waterFoamThreshold / waterFoamSoftness deduped: they live in the
	// "Water appearance" group above, next to the other water shading knobs.)
	rWn("waterShoreFoam", "Shorelines / foam (W7-A)", &config->waterShoreFoam,
		"W7-A smooth-shoreline coverage + multi-octave foam band\n"
		"(LibertyRecomp/Fusion port in Water_Parallax.hlsl).\n"
		"0 = ranges pushed out of reach in waterPipe.cpp (no shader edit).");
	rWn("waterBodyClassify", "Body classification gate (classifyGate)", &config->waterBodyClassify,
		"W7-B per-vertex bodyType/edgeBlend channel (VS c10.x + PS c14).\n"
		"0 = WbClassifyFlush skipped, every WaterBodyContract scale pinned\n"
		"to 1.0 = exact vanilla water shading.");
	rWn("waterFresnelSplit", "Fresnel-split composite", &g_waterFresnelSplit,
		"waterPipe.cpp c11.w: 1 = reflection AND refraction live at every view\n"
		"direction (default), 0 = legacy lerp(scene, surf, bodyOpacity) composite.\n"
		"Live global. The menu's Save INI writer now covers this key; the old\n"
		"saveConfigTo omitted it.");
	// M4/M5/M7/M8 (water lane handoff 2026-11-08): parsed + saved by
	// readIniFile/saveConfigTo, default ON (stable-config rule: new features
	// ship enabled only because each entry point no-ops when its consumer
	// path is absent). waterPipe.cpp reads the Config fields live, so a
	// toggle applies to the next water draw - no restart.
	rWn("waterRefractionValid", "Depth-validated refraction (M4)", &config->waterRefractionValid,
		"M4: wave refraction fetch validated against the depth buffer so\n"
		"geometry above the surface cannot smear into the refraction.\n"
		"1 = on (default), 0 = unvalidated refraction (legacy look).");
	rWn("waterCaustics", "Caustics sharpen (M5)", &config->waterCaustics,
		"M5: caustics upgrade - forward 2-tap sharpen on the G-channel\n"
		"caustics sample (utility-noise consumer in Water_Parallax.hlsl).\n"
		"1 = on (default), 0 = unsharpened caustics.");
	rWn("waterSss", "Crest SSS polish (M7)", &config->waterSss,
		"M7: subsurface-scattering crest polish + sun-pierce on wave tops.\n"
		"1 = on (default), 0 = no crest SSS.");
	rWn("waterVolume", "Volume/surface split (M8)", &config->waterVolume,
		"M8: interior water-volume vs surface split (INTERIOR flag path).\n"
		"1 = on (default), 0 = surface-only shading everywhere.");

	// W7-C: replaced the dead waterReflectionFarClip row (key deleted — zero
	// consumers) with the CMirrors composite fix. (The mirrorDistortionFix
	// row lives in the "Water feature switches" group above — deduped here.)
	A("waterReflectionStrength", "Reflection strength", RK_FLOAT, &config->waterReflectionStrength, 0.0f, 1.0f, NULL, 0, WaterPresetSyncChoice, NULL);
	// waterReflectionMix: coverage-gap row — the key was parsed and saved
	// (readIniFile + saveConfigTo) but had no menu row, so it was only
	// reachable by hand-editing the INI. waterPipe.cpp reads it live.
	A("waterReflectionMix", "Reflection mix", RK_FLOAT, &config->waterReflectionMix, 0.0f, 1.0f, NULL, 0, WaterPresetSyncChoice,
		"Reflection/colour mix of the custom water pipe (waterPipe.cpp).\n"
		"0 = colour only, 1 = full mirror. Default 0.7.");
	rFw("waterTileScale", "Tile scale", &config->waterTileScale, 0.1f, 8.0f, WATER_FIELD_LAYER1_SCALE);
	rF("waterShoreFade", "Shore fade", &config->waterShoreFade, 0.0f, 20.0f);
	rF("waterTranslucency", "Translucency", &config->waterTranslucency, 0.0f, 2.0f);

	// Bloom / Sun shafts / DOF / Film grain each own an Effects section.
	// checklist into their own Effects sections (the checklist keeps the
	// One home per key - no duplicate checklist pane.
	G("Bloom", "Bloom");
	rW("bloomEnable", "Bloom on", &config->bloomEnable);
	rEn("bloomQuality", "Quality", &config->bloomQuality, s_bloomQ, 0,
		"0-3 = 2..6 mips in the bloom down/up chain.");
	rF("bloomThreshold", "Threshold", &config->bloomThreshold, 0.0f, 2.0f);
	rF("bloomIntensity", "Intensity", &config->bloomIntensity, 0.0f, 3.0f);

	G("Sun shafts", "Sun shafts");
	rW("sunShaftsEnable", "Sun shafts on", &config->sunShaftsEnable);
	rF("sunShaftsDensity", "Density", &config->sunShaftsDensity, 0.0f, 1.0f);
	rF("sunShaftsDecay", "Decay", &config->sunShaftsDecay, 0.0f, 1.0f);

	G("DOF", "Depth of field");
	rW("dofEnable", "DOF on", &config->dofEnable);
	rF("dofFocusDistance", "Focus distance", &config->dofFocusDistance, 0.0f, 100.0f);
	rF("dofFocusRange", "Focus range", &config->dofFocusRange, 0.1f, 50.0f);
	rF("dofBokehRadius", "Bokeh radius", &config->dofBokehRadius, 1.0f, 10.0f);
	rF("dofMaxBlur", "Max blur", &config->dofMaxBlur, 0.0f, 1.0f);

	// Film grain family: the new FX grain pass rows and the legacy grainFilter
	// kernel combo share one section - both halves of the feature.
	G("Film grain", "Film grain (FX pass)");
	// Label fix (parity sweep): this row IS the master switch - "Grain filter"
	// collided with the legacy kernel combo below (grainFilter), which is the
	// one that actually picks a filter/kernel type.
	rW("grainEnable", "Film grain on", &config->grainEnable);
	rFn("grainIntensity", "Intensity", &config->grainIntensity, 0.0f, 1.0f,
		"0 = off. The new FX grain pass (postfx_newfx.cpp) - separate from the\n"
		"legacy grainFilter type combo, which only picks the grain kernel.");

	// Legacy grain kernel type (retagged from the Colour filter tab so both
	// halves of the grain feature live in one section).
	G("Film grain", "Grain kernel (legacy type)");
	rE("grainFilter", "Grain filter", &config->grainFilter, s_ps2pc, 0);

	// ================= TAB: Vegetation =================
	// Everything grass/tree in one category: the W8-3 instancing gate, the
	// W8-2 tree wind / alpha lane and the grass shading switches (mirrors of
	// the Main pane's Grass group).
	G("Vegetation", "Vegetation features");
	// grassInstancing row re-added 2026-12-31 (menu-parity sweep): it was
	// removed 2026-12-20 as inert, but the key is parsed + saved and is a
	// user-facing lever (menu-row-gaps §A #1), so it gets an honest
	// stored-preference row instead of staying INI-only. main.cpp still logs
	// the field as "zero readers" - the note says so; the row exists so the
	// key is visible, correctly labelled and in its right category.
	rWn("grassInstancing", "Grass instancing", &config->grassInstancing,
		"readIniFile / saveConfigTo, default 0. INERT in this tree: no render\n"
		"path reads the field yet (main.cpp logs it as 'zero readers'), so the\n"
		"toggle only stores the preference - the grass path runs unchanged\n"
		"either way. Kept for INI parity with GrassSystem.h's instancing gate.");
	rWn("treeWind", "Tree wind (game hook 0x534E90)", &config->treeWind,
		"1 = install the ModifyMatrixForTreeInWind port (TreeWind_OnEntity),\n"
		"0 = the stock routine. STARTUP-ONLY: the hook install in InjectDelayedPatches\n"
		"reads the flag once, so changing it here needs a restart. Default 0 (OFF)\n"
		"for the current debugging round. The PBR/IV CPU tilt (TreeWind_ApplyToTransform)\n"
		"is independent of this flag.");
	rEo("treeFx", "Tree alpha profile", &config->treeFx, s_treeFx, 0, treeFxRowEdit,
		"0 Off, 1 PC, 2 PC+, 3 Console - FusionFix TreeFxText values, forwarded\n"
		"to TreeAlpha_SetProfile immediately. PC/PC+ move the CPU alpha-test ref\n"
		"in every pipe; Console also binds TreeAlpha.hlsl.");

	G("Vegetation", "Grass intensity variance");
	// W8-1 per-plant intensity variance is always-on (no Config field yet):
	// greyed so the gap is visible instead of silently missing. The exact
	// skygfx.h / main.cpp / grass draw-path diff is staged in
	// .serena/agent-reports/dbg-menu-categories.md (its PC_GrassRenderer /
	// PC_GrassInstancer target names predate this tree's grasssys.cpp
	// CGrassRenderer / CGrassInstancer classes; no variance block landed here).
	rN("grassIntensityVar", "Per-plant intensity variance",
		"STAGED - no live variable yet: W8-1 applies intensity variance per plant\n"
		"(final_I = I + VarI*rand01()) with a vanilla guard and no INI toggle.\n"
		"Exact field + parse/save + render diff: .serena/agent-reports/dbg-menu-categories.md");

	G("Vegetation", "Grass shading");
	rW("grassAddAmbient", "Add ambient", &config->grassAddAmbient);
	rW("grassBackfaceCull", "Backface cull", &config->backfaceCull);
	rW("grassFixPlacement", "Fix placement", &config->fixGrassPlacement);
	rW("dualPassGrass", "Dual-pass grass", &config->dualPassGrass);
	rW("ps2ModulateGrass", "PS2 modulate grass", &config->ps2ModulateGrass);
	rI("zwriteThresholdGrass", "Alpha threshold (grass)", &config->zwriteThresholdGrass, 0, 255);

	// ROUGH CLEANUP (2026-11-10): the Vegetation enhancement group (SSS / wrap)
	// was removed with its dead Config fields - no render consumer ever read
	// them, so the group only round-tripped values.

	// ================= TAB: Buildings =================
	// The building-pipe selector, one click from Vehicle in the WORLD
	// category. The Switchboard's "Rendering pipes" group stays the
	// pipeline-mapping home; this section is the per-domain home the nav
	// actually suggests. Same raw-edit contract as the Main row: the pipe
	// only selects the render callback (no effect switch is touched).
	G("Buildings", "Building pipe");
	rEo("buildingPipe", "Building pipe", &config->buildingPipe, s_buildNames, 0, NULL,
		"Mirror of the Switchboard row (same variable).\n"
		"0 PS2, 1 Xbox, 2 GTAIV, 3 PBR - the enum readIniFile's StrAssoc maps.");
	// Parity sweep (menu-row-gaps §A #4): deprecated but still parsed + saved,
	// so it gets an honest read-only row instead of being INI-invisible.
	rSn("tagsBuildingPipe", "Tags building pipe (deprecated)", &config->tagsBuildingPipe,
		"Deprecated mirror of buildingPipe (readIniFile forces it to follow\n"
		"buildingPipe unless a preset owns the key; saveConfigTo writes the\n"
		"name back). Read-only here - edit 'Building pipe' above; the row only\n"
		"exists so the key round-trips visibly instead of silently.");
	G("Buildings", "Building reflection");
	rWn("bldEnvReflect", "Env-mapped materials", &config->bldEnvReflect,
		"Restores the additive Envcolor = 192/128 * shininess reflection that the GTA IV / PS2\n"
		"/ Xbox building cbs run for materials with the envmap flag - the PBR cb had no\n"
		"branch for them, so Building=PBR rendered those materials flat.\n"
		"0 = legacy PBR (no building reflections at all).");
	rFn("bldSkyReflect", "Sky reflection strength", &config->bldSkyReflect, 0.0f, 1.0f,
		"Superset term the GTA IV pipe does NOT have: Fresnel-weighted reflection of the\n"
		"IBL sky capture for materials without their own env map. Energy-consistent\n"
		"(F*env + (1-F)*body, weight forced to 0 when the capture is empty). 0 = off.");

	// ================= TAB: Vehicle / Chrome =================
	// Vehicle-pipe selector first: the same discoverability fix as the
	// Buildings section - the pipe dropdown lives at the top of the vehicle
	// pane instead of only inside the Switchboard's pipeline mapping.
	G("Vehicle", "Vehicle pipe");
	rEo("vehiclePipe", "Vehicle pipe", &config->vehiclePipe, s_vehNames, 0, NULL,
		"Mirror of the Switchboard row (same variable).\n"
		"0 PS2, 1 PC, 2 Xbox, 3 Specular, 4 Mobile, 5 Neo, 6 Leeds, 7 VCS,\n"
		"8 Env, 9 GTAIV, 10 Modern - the enum readIniFile's StrAssoc maps.");
	G("Vehicle", "Vehicle style (PBR)");
	{
		static const char *const s_vehStyle[] = { "Auto", "PS2", "Xbox", "Vice City", "SA Classic", "Modern", "Night Street", "GTA IV", "GTA V", "GTA VI", NULL };
		rEn("vehicleStyle", "Vehicle style", &config->vehicleStyle, s_vehStyle, 0,
			"Auto follows the selected vehicle pipe. Named styles are title looks\n"
			"(MCLA/IV/V/VI are past-title presets; docs/reports/vehicle-presets-mcla.md).");
	}
	rFn("vehGlassOpacity", "Glass opacity", &config->vehGlassOpacity, 0.0f, 1.0f,
		"0 = inherit preset. Glass tint alpha (higher = darker tint).");
	rFn("vehGlassFresnel", "Glass fresnel", &config->vehGlassFresnel, 0.0f, 1.0f,
		"0 = inherit preset. Edge Fresnel on vehicle glass.");
	rFn("vehCabinLight", "Cabin light", &config->vehCabinLight, 0.0f, 0.1f,
		"0 = inherit preset. Interior cabin glow (additive, kept subtle).");
	rFn("vehMatteThreshold", "Matte threshold", &config->vehMatteThreshold, 0.0f, 1.0f,
		"0 = inherit preset. Below this spec the car reads as matte (env suppressed).");
	rFn("vehWheelClipAlpha", "Wheel clip alpha", &config->vehWheelClipAlpha, 0.0f, 1.0f,
		"0 = inherit preset. Alpha-test cutoff for wheel spokes (no halos).");
	rFn("vehRimLight", "Rim light", &config->vehRimLight, 0.0f, 1.0f,
		"0 = inherit preset. Edge rim on body (0 = none).");
	rFn("vehPaintClearcoat", "Paint clearcoat", &config->vehPaintClearcoat, 0.0f, 1.0f,
		"0 = inherit preset. Car-paint clearcoat strength.");
	rFn("vehChromeTexDetail", "Chrome texture detail", &config->vehChromeTexDetail, 0.0f, 1.0f,
		"0 = inherit preset. Modulates chrome env by diffuse texel (baked detail).");
	rFn("vehChromeRoughness", "Chrome roughness", &config->vehChromeRoughness, 0.0f, 1.0f,
		"0 = inherit preset. Chrome BRDF roughness (lower = sharper mirror).");

	G("Vehicle", "Chrome BRDF");
	rF("chromeF0", "Chrome F0", &config->chromeF0, 0.0f, 1.0f);
	rF("chromeGloss", "Chrome gloss", &config->chromeGloss, 0.0f, 1.0f);
	rF("chromeMetallic", "Chrome metallic", &config->chromeMetallic, 0.0f, 1.0f);
	rF("chromeEnvBoost", "Chrome env boost", &config->chromeEnvBoost, 0.0f, 4.0f);
	rF("chromeClearcoat", "Chrome clearcoat", &config->chromeClearcoat, 0.0f, 1.0f);
	rW("vehAutoChrome", "Auto chrome (part names)", &config->vehAutoChrome);

	// ================= Reflections =================
	// One subsection for the whole reflection model. The INI mode row comes
	// first (parity sweep - the persisted vehiclePipe preset); the next seven
	// rows are the style-profile surface: the combo stages the six fields and
	// a row shows an amber [lock] while its value overrides the style
	// constant. R6 (vehiclePipe ReflectionProfile) is not in this tree yet, so
	// the presets are menu-local - see the REFLECTIONS STYLE PROFILE block
	// above.
	G("Vehicle", "Reflections");
	rEo("reflectionMode", "Reflection mode (INI)", &s_reflectionModeProxy, s_reflectionModeNames, 0,
		ReflectionModeRowEdit,
		"Persisted vehicle-pipe reflection preset (Off/Specular/Balanced/Full,\n"
		"default Full): parsed at load straight into vehicle_env.cpp through\n"
		"vehiclePipe_setReflectionMode and saved back from the getter - there\n"
		"is no Config field, so the row edits a proxy synced from the getter.\n"
		"Live: ResolveReflectionProfile() re-reads the mode on every vehicle\n"
		"draw. Distinct from the menu-local 'Reflection style' combo below,\n"
		"which stages the Config fields; a Config value moved off its shipped\n"
		"default pins over the mode preset (REFLECTION_SEED).");
	rEo("reflectionStyle", "Reflection style", &s_reflChoice.active, s_reflStyleNames, 0,
		ReflectionStyleRowEdit,
		"R6 ReflectionProfile is not in this tree yet: this menu-local selector\n"
		"stages the six reflection-model fields below (Off/Specular/Balanced/Full).\n"
		"Not persisted - starts at Full every launch (Full == parser defaults).\n"
		"Editing any field while a style is active flips the combo to Custom,\n"
		"which keeps the edited set; picking another style never loses it.\n"
		"A [lock] next to a row means its value overrides the style constant;\n"
		"click the lock or right-click the control to reset it.");
	rFr("vehEnvIntensity", "Env reflection intensity", &config->vehEnvIntensity, 0.0f, 0.4f,
		REFL_FIELD_ENV_INTENSITY,
		"PS c3.x (iblParams.x), per mesh: vehiclePipe.cpp:3393-3400 uploads\n"
		"slider * 2.5 (slider [0..0.4] -> shader intensity [0..1]).");
	rWr("vehEnvStrengthMode", "Energy-consistent strength (F-coverage)", &config->vehEnvStrengthMode,
		REFL_FIELD_STRENGTH_MODE,
		"PS c44.z: vehiclePipe.cpp:2699-2702. Intensity moves to Fresnel\n"
		"coverage instead of env content (identical at intensity 1.0).");
	rFr("envPower", "Env power", &config->envPower, 1.0f, 128.0f, REFL_FIELD_ENV_POWER,
		"fxParams.power -> VS c21 / PS c1: set at vehiclePipe.cpp:2680-2681,\n"
		"uploaded :3292-3293; second car path :3830-3831, uploaded :3914-3916.");
	rFr("envFresnel", "Env fresnel", &config->envFresnel, 0.0f, 0.4f, REFL_FIELD_ENV_FRESNEL,
		"fxParams.fresnel -> VS c21 / PS c1: set at vehiclePipe.cpp:2680-2681,\n"
		"uploaded :3292-3293; second car path :3830-3831, uploaded :3914-3916.");
	rFr("pbrIblAmbientWeight", "IBL ambient weight", &config->pbrIblAmbientWeight, 0.0f, 2.0f,
		REFL_FIELD_IBL_AMBIENT,
		"PS c20.x: vehiclePipe.cpp:3490-3495 (0 indoors); building path\n"
		"buildingPipe.cpp:2342-2343.");
	rFr("vehChromeEnvThreshold", "Chrome env threshold", &config->vehChromeEnvThreshold, 0.0f, 10.0f,
		REFL_FIELD_CHROME_THRESH,
		"CPU chrome classification on raw env-map shininess:\n"
		"vehiclePipe.cpp:3328-3337. 0 = disabled.");

	// Modern/Env reflection-model terms that are plain switches (the style
	// profile above does not pin them): rationale lives in skygfx.h next to
	// each field and in the "reflection register contract" note in
	// VehiclePBR_Modern.hlsl (consumed through PS c44.w and c20.y/z/w).
	// 0 = exact legacy Modern behaviour, so the old look is always one click
	// away while testing.
	rW("vehEnvFallback", "Env validity fallback (no black lerp)", &config->vehEnvFallback);
	rW("vehEnvMask", "Reflection mask (CarReflectionMask)", &config->vehEnvMask);
	rW("vehWetEnv", "Wet-road reflections", &config->vehWetEnv);
	rFn("vehEnvGlint", "Mobile sun glint strength", &config->vehEnvGlint, 0.0f, 1.0f,
		"Ported from main_mobileVehicle: pow(dot(reflectV, sunDir), 10) * 2 * sunColor,\n"
		"texture-independent so it survives a dead reflectionTex. 0 = off (Modern already\n"
		"has the GGX sun lobe and envGlint); also gated by layer bitmask bit2.");

	G("Vehicle", "Env map target");
	rIo("envMapSize", "Env map size", &config->envMapSize, 4, 2048, EnvMapSizeRowEdit,
		"readIniFile rounds the key up to the next power of two; the env-map\n"
		"raster is capped at 2048. The row's onEdit applies the same snap\n"
		"(EnvMapSizeRowEdit), so a drag can never store a non-power-of-two\n"
		"size that only the next reload would fix.");
	rW("envMapUseLODs", "Env map use LODs", &config->envMapUseLODs);
	rF("envMapFarClipMult", "Env far clip mult", &config->envMapFarClipMult, 0.1f, 10.0f);
	rIo("reflectionMsaaLevel", "Reflection MSAA (supersample)", &config->reflectionMsaaLevel, 0, 8,
		MsaaLevelRowEdit,
		"0/2/4/8. RW3.6 rasters have no multisample API, so the level\n"
		"SUPERsamples the vehicle env-map raster (envMapSize x level, cap 2048).\n"
		"readIniFile keeps only {0,2,4,8} and discards anything else on load;\n"
		"the row's onEdit snaps your edit to the nearest legal level, so what\n"
		"you see is what the next launch loads.");
	rF("envShininessMult", "Env shininess mult", &config->envShininessMult, 0.0f, 10.0f);
	rF("envSpecularityMult", "Env specularity mult", &config->envSpecularityMult, 0.0f, 10.0f);

	G("Vehicle", "PBR vehicle");
	rIn("vehPBRLayers", "PBR layer bitmask", &config->vehPBRLayers, 0, 255,
		"bit0 diffuse, 1 env, 2 sun/spec, 3 rim, 4 IBL, 5 sky tint, 6 clearcoat, 7 normal buffer. 255 = all on.");
	// pbrIblAmbientWeight moved to Vehicle > Reflections (one reflection-model
	// home; the Lighting & Sky tab keeps its ambient-context row).
	rF("pbrAmbientFloor", "Ambient floor", &config->pbrAmbientFloor, 0.0f, 1.0f);
	rF("vehPrelightFallback", "Non-prelit prelight floor", &config->vehPrelightFallback, 0.0f, 1.0f);

	G("Vehicle", "Legacy car-pipe shading");
	rF("leedsShininessMult", "Leeds shininess", &config->leedsShininessMult, 0.0f, 10.0f);
	rF("neoShininessMult", "Neo shininess", &config->neoShininessMult, 0.0f, 10.0f);
	rF("neoSpecularityMult", "Neo specularity", &config->neoSpecularityMult, 0.0f, 10.0f);

	// ================= TAB: Profiler =================
	// The two switches live here (plain toggles, no mode semantics); the live
	// readout below them is drawn by DrawProfilerTab().
	G("Advanced", "Profiler switches");
	A("profilerEnable", "Profile", RK_BOOL, &config->profilerEnable, 0, 0, NULL, 0, profilerEnableRowEdit,
		"Profiler master switch (default ON this testing round).\n"
		"Collects PF_SCOPE CPU (QPC) timings, frame time, draw/vert/tri and\n"
		"shader-bind counters, writes a ~1/s summary to skygfx_dbg.log and feeds\n"
		"the table below. Disabled costs one volatile read per scope.");
	A("profilerGpuTimers", "GPU timers (D3D9)", RK_BOOL, &config->profilerGpuTimers, 0, 0, NULL, 0, profilerGpuRowEdit,
		"Brackets every scope with D3DQUERYTYPE_TIMESTAMP + TIMESTAMPDISJOINT queries.\n"
		"Off by default: timestamp queries are not supported by every driver and\n"
		"each span costs driver round-trips. The profiler abandons them for the\n"
		"session and falls back to CPU timings if CreateQuery fails.");

	// ================= TAB: Utility =================
	G("Advanced", "Utility noise texture");
	A("NoiseQuality", "Noise quality", RK_NOISEQ, NULL, 0, 0, s_noise, 0, NULL,
		"[General] NoiseQuality -> tile resolution 0=32, 1=128, 2=512, >=3=1024.\nStatic in main.cpp, written through the menu accessors. The old regen that\napplied it is gone (SkyNoise owns the tile, built lazily at first bind), so\nthe value is round-tripped through the INI only.");

	G("Advanced", "Hotkeys");
	rIn("keySwitch", "Menu hotkey (scan code)", &config->keys[0], 0, 512,
		"Hex in the INI (readhex). Applied live - the key poll reads config->keys.");
	rIn("keyReload", "Reload hotkey (scan code)", &config->keys[1], 0, 512,
		"Hex in the INI (readhex). Applied live - the key poll reads config->keys.");

	G("Advanced", "Startup-only keys (restart required)");
	rS8("disableGamma", "disableGamma", &disableGamma);
	rS8("fixPcCarLight", "fixPcCarLight", &fixPcCarLight);
	rSn("privateHooks", "privateHooks", &privateHooks,
		"Startup-only hook gate; readIniFile overwrites it on reload but the\n"
		"InjectDelayedPatches consumer only runs during process init.");
	rSn("forceWindShader", "forceWindShader", &forceWindShader,
		"Only ever set true by readIniFile (==1); never cleared by a reload.");
	rS("transparentLockon", "transparentLockon", &transparentLockon);
	// fixShadows moved to the Shadows section (single row, startup-only pill
	// comes from RowNeedsRestart).
	rSn("explicitBuildingPipe", "explicitBuildingPipe", &explicitBuildingPipe_tmp,
		"Copied to explicitBuildingPipe once at startup (InjectDelayedPatches).\nShown greyed: the live variable only moves on restart.");
	A("forwardPlusFallback", "Forward+ empty-tile fallback", RK_INIINT, NULL, 0, 0, NULL, 0, NULL,
		"Read ONCE at startup by forwardplus.cpp (FpFallbackEnabled) from the\n"
		"active INI; there is no live Config field or runtime global to bind.\n"
		"1 = legacy 7-light path when the tile list is empty (default),\n"
		"0 = always bind the cluster path. Restart required.");

	G("Advanced", "Read by readIniFile but absent from skygfx.ini");
	rN("ps2grassFiles", "ps2grassFiles",
		"PARSER DISABLED: the read line is commented out in readIniFile.\nListed so it is not silently invisible.");

	// Rows carried over from the pre-port menu (target lacks them).
	G("Advanced", "Backported (ours-only)");
	rWn("ambientNightClamp", "Night ambient clamp (sky ceiling)", &config->ambientNightClamp,
		"1 = clamp night ambient to sky luminance (new default), 0 = legacy unclamped.");
	rWn("legacyCompat", "Legacy INI parity mode", &config->legacyCompat,
		"1 = a legacy/vanilla INI profile was detected at load: legacy defaults and\nrelaxed clamps apply.");
	rWn("stochasticTexturing", "Stochastic texturing", &config->stochastic,
		"Legacy alias of noiseDetail (tiled-texture noise randomisation).");
	// Hair/Vegetation enhancement rows removed (2026-12-20): the Config
	// fields have no render consumer - only readIniFile/saveConfigTo and the
	// custom-mode presets touch them - so the rows were dead levers.

	// Parity sweep (docs/reports/menu-parity-gtav.md, gap table): parsed
	// user-visible INI keys with no live variable to bind. They get the same
	// documented read-only treatment as worldDataDir (rN) instead of being
	// invisible in the menu - the value is edited in skygfx.ini, the row
	// exists so the key is discoverable, correctly labelled and in a category.
	G("Advanced", "INI-only keys (documented)");
	rN("reflectionOverrides", "Reflection override mask",
		"Hex mask (readIniFile / saveConfigTo) pinning individual reflection\n"
		"fields over the reflectionMode preset - the hidden half of the\n"
		"waterStyle/waterOverrides pair. 0 = no overrides. Edit it in\n"
		"skygfx.ini [SkyGfx]; the Vehicle > Reflections rows expose the\n"
		"individual fields and their [lock] markers.");
	rN("waterOverrides", "Water override mask",
		"Override mask (readIniFile / saveConfigTo) pinning single water fields\n"
		"over the waterStyle profile. The amber [lock] markers on Water rows\n"
		"show which fields it pins; clicking a [lock] clears that bit. Edit the\n"
		"mask itself in skygfx.ini [SkyGfx].");
	rN("ivMode", "IV mode (migration alias)",
		"Read-only migration alias (readIniFile): ivMode seeds the IV family\n"
		"at load only and is never saved - the GTA IV section's rows are the\n"
		"real controls. Listed so the key is not silently invisible.");
	rN("stochastic", "Stochastic texturing (legacy alias)",
		"Legacy alias of noiseDetail (read only when noiseDetail is absent\n"
		"from the INI). Save always writes the canonical noiseDetail name -\n"
		"edit 'Noise-detail texturing' (Main > Rendering features) instead.");
	rN("raceDataDir", "Race data folder",
		"[Race] path key (default \"race\"). Startup-only folder name - path\n"
		"strings are INI-only by design. Edit it in skygfx.ini [Race].");
	rN("uiPreset", "uiPreset (internal UI-state key)",
		"Internal camelCase alias read at load when ui_preset is absent; the\n"
		"menu itself writes ui_preset (see the 'UI look' row in UI Settings).\n"
		"No row value of its own - listed so the key is discoverable.");
	// ================= TAB: General -> PC Quality-of-Life =================
	// Membership: fixes that make the PC build behave like the console build
	// (or keep the PC build from regressing). One row per fix, each bound to
	// the variable its consumer actually reads; the note names that consumer
	// and which side is vanilla:
	//   fix rows   : 0 = vanilla PC behaviour, 1 = the fix
	//   sunGlare   : 1 = the game's own glare draw (vanilla), 0 = disabled
	//   enum rows  : "Default" = the game's own value (vanilla)
	// Rows tagged [no toggle yet] are GREYED on purpose: the consumer runs
	// unconditionally and there is no Config field to bind. The note names
	// the wiring needed in skygfx.h + main.cpp (owned by other lanes).
	G("General", "PC Quality-of-Life");
	A("vanillaMode", "Vanilla mode (master)", RK_BOOL, &s_vanillaMode, 0, 0, NULL, 0, vanillaModeRowEdit,
		"Master switch for this group: ON applies the Vanilla preset - or\n"
		"Vanilla+QoL when a QoL sub-toggle (sun glare / corona z-test) is\n"
		"already on - and OFF restores the Config captured just before.\n"
		"The checkbox itself is menu-local; the applied preset rides the\n"
		"normal gamePreset key when saved.");
	// Parity sweep (menu-row-gaps §A #2): the INI master of the same idea had
	// no row at all. It is a real parsed+saved Config int (default 0), so it
	// gets a live checkbox right under its session cousin above.
	rWn("legacyFaithful", "Legacy faithful parity (vanilla SA)", &config->legacyFaithful,
		"INI master switch (readIniFile / saveConfigTo), default 0.\n"
		"1 = skip every mod-only divergence (vanilla SA path): the\n"
		"applyLegacyFaithfulOverrides() block rewrites the divergent fields in\n"
		"memory at every INI load/reload (never your file) and helpers like\n"
		"SkyDetileStrength / SkyAnisoLevel read the flag live. Toggle, then\n"
		"Reload settings (SYSTEM -> System tools) or restart for the full\n"
		"effect. Session-only cousin: 'Vanilla mode (master)' above.");
	rN("qolVanillaProfile", "Vanilla profile",
		"Every fix row OFF and every mode row at Default = unmodified PC\n"
		"behaviour. sunGlare is the one inverted row: 1 restores the game's\n"
		"own glare draw. Rows tagged [no toggle yet] are already always-on\n"
		"and have no switch to turn them off.");

	G("General", "QoL: Sun, glare & sprites");
	rWn("sunGlare", "Vehicle sun glare", &config->doglare,
		"Consumer: main.cpp doglare() (naked asm) reads config+12 at the\n"
		"CVehicle::DoSunGlare call site hooked at 0x6ABCFD (install needs\n"
		"iCanHasSunGlare). 1 = call the game's CVehicle::DoSunGlare (vanilla),\n"
		"0 = skip it. The hook is only installed when sunGlare != -1 at load,\n"
		"so turning this back ON after a -1 load needs a restart.");
	rFn("sunCoronaIntensity", "Sun corona intensity", &config->sunCoronaIntensity, 0.0f, 2.0f,
		"PS2->PC sun-flare conversion fix (skygfx.h Sun flare control):\n"
		"scales the timecycle sun corona RGB. 0.4 = documented default.");
	rFn("sunCoreIntensity", "Sun core intensity", &config->sunCoreIntensity, 0.0f, 2.0f,
		"PS2->PC sun-flare conversion fix: scales the sun core RGB (default 0.6).");
	rFn("sunStreakIntensity", "Sun streak intensity", &config->sunStreakIntensity, 0.0f, 2.0f,
		"PS2->PC sun-flare conversion fix: scales spriteBrightness / lens-flare\nstreak brightness (default 0.5).");
	rFn("sunStreakSize", "Sun streak size", &config->sunStreakSize, 0.0f, 2.0f,
		"PS2->PC sun-flare conversion fix: scales spriteSize / lens-flare streak\nsize (default 0.6).");
	rWn("cutsceneGlareFix", "Cutscene glare fix", &config->cutsceneGlareFix,
		"Consumer: main.cpp doglare() naked asm: 1 = draw the vehicle sun glare\n"
		"inside cutscenes too (vanilla PC), 0 = skip it while\n"
		"CCutsceneMgr::ms_running. sunGlare above is the master glare switch.");
	rWn("pointLightSpriteFix", "Point-light sprite fog/colour fix", &config->pointLightSpriteFix,
		"Consumer: main.cpp InjectDelayedPatches hooks 0x700B6B to\n"
		"CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect (docs/obsidian/\n"
		"Hook Architecture.md:34 'point light fog fix'): saturates the\n"
		"point-light sprite colour and scales the fog bias by alpha.\n"
		"0 = vanilla sprite call. STARTUP-ONLY: restart required.");

	G("General", "QoL: Vegetation & trees");
	rWn("grassFixPlacement", "Grass placement fix", &config->fixGrassPlacement,
		"Consumer: main.cpp fixSeed() asm (pinned config offset +8) replaces\n"
		"the grass-plant seed site 0x5DADB7. 1 = fixed placement seed,\n"
		"0 = vanilla PC placement.");
	rWn("grassBackfaceCull", "Grass backface cull", &config->backfaceCull,
		"Consumer: main.cpp grass render callback: 1 = keep the game's cull\n"
		"mode, 0 = force CULLNONE for grass atoms.");
	rWn("grassAddAmbient", "Grass add ambient", &config->grassAddAmbient,
		"Consumer: main.cpp grass material-colour path: adds the timecycle\n"
		"ambient RGB to the plant colour. 0 = vanilla colour.");
	rEo("treeFx", "Tree alpha profile", &config->treeFx, s_treeFx, 0, treeFxRowEdit,
		"Consumer: treeWind.cpp TreeAlpha_SetProfile (applied at startup by\n"
		"main.cpp:5325 and per edit by this row): 0 Off (vanilla), 1 PC,\n"
		"2 PC+, 3 Console (binds TreeAlpha.hlsl).");
	rWn("treeWind", "Tree wind hook", &config->treeWind,
		"Consumer: main.cpp InjectDelayedPatches installs the 0x534E90 hook\n"
		"into TreeWind_ModifyMatrixForTreeInWind only when 1. 0 = vanilla wind\n"
		"routine. STARTUP-ONLY: restart required.");

	G("General", "QoL: Reflections & startup patches");
	rWn("mirrorDistortionFix", "Mirror distortion fix", &config->mirrorDistortionFix,
		"Consumer: mirrorPass.cpp CMirrors composite: 1 = per-pixel projective\n"
		"fetch (FusionFix mirrorPS1.asm port), 0 = vanilla fixed-UV blit.");
	rIo("reflectionMsaaLevel", "Reflection MSAA (supersample)", &config->reflectionMsaaLevel, 0, 8,
		MsaaLevelRowEdit,
		"Consumer: envmap.cpp MakeEnvmapRasters: supersamples the vehicle\n"
		"env-map raster (envMapSize x level, cap 2048). Legal {0,2,4,8};\n"
		"0 = vanilla 1x. The raster is created at startup, so a live edit\n"
		"applies to the next env-map raster creation.");
	rEo("reflectionStyle", "Reflection style (R6 fallback)", &s_reflChoice.active, s_reflStyleNames, 0,
		ReflectionStyleRowEdit,
		"Menu-local profile (R6 ReflectionProfile is not in this tree):\n"
		"Off/Specular/Balanced/Full stage the six reflection-model fields.\n"
		"Full == parser defaults. See Vehicle > Reflections for the locks.");
	rEn("coronaZtest", "Corona z-test", &config->coronaZtest, s_corona, -1,
		"Consumer: coronaShield.cpp CCoronas::Render enforcement: -1 = leave\n"
		"the game alone (vanilla), 0 = PS2 (disable z-test), 1 = PC (force z-test).");
	rW8n("fixPcCarLight", "PC car-light fix (startup)", &fixPcCarLight,
		"Consumer: main.cpp InjectDelayedPatches patches six sites from\n"
		"0x5D88D1 on. 1 = PC car-light fix, 0 = vanilla. STARTUP-ONLY:\n"
		"restart required.");
	rIn("transparentLockon", "Transparent lock-on fix (startup)", &transparentLockon, 0, 1,
		"Consumer: main.cpp InjectDelayedPatches hooks 0x742E33 / 0x742FE0\n"
		"when > 0. 0 = vanilla. STARTUP-ONLY: restart required.");

	G("General", "QoL: Building shading");
	rWn("edgeSmooth", "Edge smoothing", &config->edgeSmoothEnable,
		"Consumer: buildingPipe.cpp PBR building callback uploads PS c112.x\n"
		"(main_building in VehiclePBR_Modern.hlsl). 0 = off (exact identity,\n"
		"vanilla shading), 1 = on: derives the face normal from geometry\n"
		"derivatives (ddx/ddy of world position) and rounds hard edges by\n"
		"blending it in where it disagrees with the interpolated normal.");
	rFn("edgeSmoothStrength", "Edge smoothing strength", &config->edgeSmoothStrength, 0.0f, 4.0f,
		"Blend weight for the rounded-edge normal, PS c112.x: 0 = identity,\n"
		"1 = full face-normal blend (default), >1 over-drives. Only used when\n"
		"Edge smoothing is on.");

	G("General", "QoL: HUD & interior");
	rWn("interiorAmbientFix", "Interior ambient exemption", &config->interiorAmbientFix,
		"Consumer: pipelinecommon.cpp AmbientIsInterior(): 1 = exempt interiors\n"
		"(CGame::currArea != 0) from the sky-luminance night clamp/floor,\n"
		"0 = vanilla PC (clamps indoors too).");
	rN("hudSpriteFix", "HUD / sprite alpha fixes",
		"[no toggle yet] Always-on state shields cover the HUD sprite path:\n"
		"effectsForceAlphaBlock at the RenderEffects / PostFX boundaries\n"
		"(main.cpp) plus the point-light sprite fix above. Corona/sprite\n"
		"fix-nodes are baked into the render path (no per-row toggles).\n"
		"There is no single HUD-fix master toggle.");

	// UI Settings / accommodations (V4). Display-facing UI style + radar HUD options.
	G("UISettings", "UI style");
	rEo("ui_preset", "UI look", &s_uiPresetIndex, s_uiPresetNames, 0, UiPresetRowEdit,
		"UI look preset. SA = San Andreas (default). V = GTA V look.\n"
		"Stored as ui_preset in the active INI.");
	{
		static const char *const s_onOff[] = { "Off", "On", NULL };
		rEn("customSkinning", "Show UI look option", &config->customSkinning, s_onOff, 0,
			"INI flag customSkinning (0 = off, 1 = on). The UI look row is always\n"
			"shown in UI Settings: MenuCore_RowHiddenBySkinGate is permissive, so\n"
			"this key is stored, clamped and saved for INI parity/receipts only.");
	}
	G("UISettings", "Accommodations");
	{
		static const char *const s_squareModes[] = { "Auto", "Off", "Square", NULL };
		static const char *const s_overlayModes[] = { "Auto", "Off", "On", NULL };
		rEn("ui_radar_square", "Square map", &config->uiRadarSquare, s_squareModes, -1,
			"Auto follows the selected UI look. Square shows the full square minimap.");
		rEn("ui_radar_overlay", "Oval overlay", &config->uiRadarOverlay, s_overlayModes, -1,
			"Show or hide the round radar overlay. Auto hides it when Square map is active.");
		rEn("ui_radar_compass", "North marker", &config->uiRadarCompass, s_overlayModes, -1,
			"Show or hide the north marker on the radar. Auto follows Oval overlay.");
	}

	// R23 (MCLA-SA plan §8.3): race/world startup toggles. Live values come
	// from config (parsed/clamped in main_config.cpp). 4 dev keys
	// (raceRubberbandStrength/raceDataDir/raceProgress/raceGateDebug) stay
	// INI-only by design.
	G("RaceWorld", "Race mode");
	rWn("raceEnable", "Enable race mode", &config->raceEnable,
		"Turn on race features. Takes effect immediately.");
	rEn("raceUnlockMode", "Race unlock mode", &config->raceUnlockMode,
		s_raceUnlockNames, 0,
		"Choose how races are unlocked: follow story progress, unlock all, or keep locked.");
	rWn("raceHudEnable", "Show race HUD", &config->raceHudEnable,
		"Show race information on screen during races.");
	rWn("raceRouteLineEnable", "Show route line", &config->raceRouteLineEnable,
		"Draw the route line to the next checkpoint during races.");
	rEn("raceUnits", "Speed units", &config->raceUnits,
		s_raceUnitsNames, 0,
		"Choose the speed unit shown by race features.");
	rEn("raceDifficulty", "Race difficulty", &config->raceDifficulty,
		s_raceDifficultyNames, 0,
		"Set the overall race difficulty.");
	rWn("raceOpponentsEnable", "Enable opponents", &config->raceOpponentsEnable,
		"Turn computer-controlled opponents on or off in races.");
	rWn("raceRubberbandEnable", "Enable catch-up assist", &config->raceRubberbandEnable,
		"Allow opponents to catch up so races stay close.");
	G("RaceWorld", "World add-ons");
	rWn("worldAssetPackEnable", "Enable asset packs", &config->worldAssetPackEnable,
		"Load optional world asset packs. Save and restart the game to apply this change.");
	rWn("worldZoneEnable", "Enable zone add-ons", &config->worldZoneEnable,
		"Load optional zone add-ons. Save and restart the game to apply this change.");
	rWn("betaRestoreEnable", "Enable beta restores", &config->betaRestoreEnable,
		"Restore selected beta content. Save and restart the game to apply this change.");
	rN("worldDataDir", "World data folder",
		"Startup-only folder name for world asset packs (default: asset_packs). "
		"Edit worldDataDir in skygfx.ini [RaceWorld] to change it.");

	#undef G
	#undef A
	#undef rW
	#undef rW8
	#undef rW8n
	#undef rI
	#undef rF
	#undef rE
	#undef rS
	#undef rS8
	#undef rN
	#undef rWn
	#undef rIn
	#undef rFn
	#undef rEn
	#undef rSn
	#undef rSFn
	#undef rIo
	#undef rEo
	#undef rFr
	#undef rWr
	return v;
}

// Forward decls are unnecessary here: menu_internal.h declares RowIsGrey /
// RowDefaultValue (and FinishRowEdit) for the whole family.

std::vector<SettingRow> &
GetSettingRows(void)
{
	static std::vector<SettingRow> rows;
	static Config *rowsCfg = NULL;
	static bool s_defaultsAudited = false;
	if(!config)
		return rows;
	UiPresetSyncFromConfig();
	// reflectionMode proxy: the value lives in vehicle_env.cpp, not Config.
	// Re-read from the getter on every rebuild so an INI reload ([IniWatch])
	// or an external setter is reflected; combo edits go back through
	// ReflectionModeRowEdit -> vehiclePipe_setReflectionMode, so the next
	// sync reads exactly what the row just wrote.
	{
		int rm = vehiclePipe_getReflectionMode();
		if(rm < 0) rm = 0;
		if(rm > 3) rm = 3;
		s_reflectionModeProxy = rm;
	}
	if(rows.empty() || rowsCfg != config){	// Config selector moved -> re-resolve pointers
		rows = BuildSettingRows();
		rowsCfg = config;
		// P2-15 coverage audit (once per build): every live row must have a
		// kKeyDefaults entry, otherwise its right-click menu says "No parser
		// default" and the reset path silently skips it. Greyed rows are
		// exempt (no edit path). Logged, not fatal - the table is
		// hand-maintained and this line is how the next gap surfaces.
		if(!s_defaultsAudited){
			s_defaultsAudited = true;
			std::string missing;
			int live = 0;
			for(size_t i = 0; i < rows.size(); i++){
				const SettingRow &r = rows[i];
				if(RowIsGrey(r) || (!r.ptr && r.kind != RK_NOISEQ))
					continue;
				live++;
				float dv;
				if(r.key && !RowDefaultValue(r, &dv)){
					if(!missing.empty())
						missing += ", ";
					missing += r.key;
				}
			}
			if(!missing.empty())
				dbglog("[Menu] defaults audit: %d live rows, missing kKeyDefaults: %s",
					live, missing.c_str());
			else
				dbglog("[Menu] defaults audit: %d live rows, all have parser defaults", live);
		}
	}
	return rows;
}

// ============================================================
// COVERAGE MATRIX — built from src/skygfx.h `struct Config` and the
// authoritative parser at src/core/main.cpp readIniFile (2026-10-24).
//
// Total Config fields: 436. Live/render-relevant: 235.
// The "All Settings" tab (GetCoverageRows) shows every live key exactly
// once, grouped by subsystem; the per-subsystem tabs above remain the
// editable homes. Startup-only globals with no Config field are included
// where a live variable exists (cloud sub-fix fields, waterFresnelSplit,
// forwardPlusFallback is shown read-only from the active INI).
//
// INTENTIONALLY HIDDEN (201 fields, none of them read by a render/frame
// path outside skygfx.h):
//  * version — internal ABI field.
//    (tagsBuildingPipe is NO LONGER hidden: the 2026-12-31 parity sweep gave
//    it a read-only row in Buildings > Building pipe - see
//    docs/reports/menu-parity-gtav.md.)
//  * debugMenuOpen — the ImGui window state itself, not a render setting.
//  * _reserved_smaaPreset, _reserved_smaaPredication, _reserved_smaaTemporal
//    — padding only; SMAA has no user-tunable preset any more.
//  * The whole Expanded Weather/Timecycle block, skyZenithR through
//    lensChromaticAberrationCubeCoeff — 155 fields. Grep finds no reader
//    outside skygfx.h; readIniFile has no keys for them. Of the three
//    vignette fields inside that block (vignetteIntensity/Radius/Contrast)
//    only vignetteIntensity is live and exposed (the FxVignette row):
//    Radius/Contrast have no INI key and no reader (FxVignette hard-codes
//    0.85/0.45), so their rows were removed instead of staying editable
//    but inert — use ivVignetteRadius/Contrast on the GTA IV section.
//  * currentWeatherType, weatherTransition, weatherCycleEnabled,
//    timecycleOverrideHour, timecycleOverrideEnabled — 5 fields, no reader.
//  * lensArtefactsInten, lensArtefactsIntenMinExp, lensArtefactsIntenMaxExp
//    — 3 fields immediately after the block, also zero readers.
//  * The dead JuniorDjjr unified-pipeline block, unifiedEnable through
//    unifiedEnableGamma — 32 fields. Zero readers: their only consumer,
//    UploadUnifiedConstants (never called, unconditional early return), was
//    removed 2026-11-01 (source-inventory §2). The fields themselves live in
//    skygfx.h (other lane) and readIniFile has no keys for them.
// This comment is the required explicit hidden-with-reason list: if one of
// these gains a reader, move it into BuildSettingRows instead of leaving it
// invisible.
// ============================================================

// Per-row reset defaults (kKeyDefaults) moved verbatim to menu_core.cpp;
// RowDefaultValue below is a thin wrapper over MenuCore_DefaultValue.

bool
RowDefaultValue(const SettingRow &r, float *out)
{
	return MenuCore_DefaultValue(r.key, out);
}

// Safe enum-name lookup is MenuCore_EnumNameAt (menu_core.cpp): the index
// comes from readint-parsed Config fields that can hold unclamped values, so
// the lookup scans to the terminator instead of indexing r.names[i] directly.

void
RowDefaultStr(const SettingRow &r, float d, char *buf, int n)
{
	MenuCore_FormatDefault(r.kind, r.names, r.base, d, buf, n);
}

// Hard runtime override: the value is rewritten every frame by a writer the
// menu cannot win against. Only the PBR -> Modern colour-filter lock is in
// this class today (readIniFile + derivePipelineFromPipes + the postfx gate
// all force it). Returns the effective value string and the reason.
bool
RowHardOverride(const SettingRow &r, char *eff, int effSize, const char **why)
{
	return MenuCore_HardOverride(r.gate, config, eff, effSize, why);
}

// "Stored but not currently in effect" marker for detail controls whose
// master switch / mode gate is off. These stay editable (so a developer can
// stage a value before enabling the effect) but are dimmed and the tooltip
// says why the live value is not doing anything yet.
const char *
RowInactiveReason(const SettingRow &r)
{
	if(!config)
		return NULL;
	// Gate bits are precomputed from the key in BuildSettingRows (RowGatesFor)
	// - no strcmp chain per row per frame. The checks below keep the exact
	// order (and text) of the original chain.
	const unsigned g = r.gate;
	if((g & RG_COLORFILTER) && !config->colorFilterEnable)
		return "The colour-filter pass is bypassed (colorFilterEnable=0); the selected filter is not applied.";
	if((g & RG_WATER_TC) && config->waterUseTimecycle)
		return "waterUseTimecycle=1: water colour comes from the timecycle, so this override is inactive.";
	if((g & RG_PIPECHAIN) && !config->pipeChainEnable)
		return "Pipe chain is off (pipeChainEnable=0).";
	if((g & RG_NORMMAP_PLG) && !gHasExternalNormalMapPlugin)
		return "No RW normal-map plugin detected (gHasExternalNormalMapPlugin=0).";
	if((g & RG_NORMMAP_ON) && !config->normalMapEnable)
		return "Normal mapping is off (normalMapEnable=0).";
	if((g & RG_SUNGLARE) && !iCanHasSunGlare)
		return "This game build has no sun-glare hook (iCanHasSunGlare=0).";
	if((g & RG_NEODROPS) && !iCanHasNeoDrops)
		return "Neo water drops are unavailable in this game build (iCanHasNeoDrops=0).";
	if((g & RG_FP_DEBUG) && !config->forwardPlusEnable)
		return "Forward+ is off (forwardPlusEnable=0); the debug overlay is a no-op.";
	if((g & RG_TONEMAP) && !config->tonemapAutoExposure)
		return "Frame-adaptive exposure is off (tonemapAutoExposure=0): timecyc exposure wins.";
	if((g & RG_IVGRADE) && !config->ivGradeEnable)
		return "IV grade is off (ivGradeEnable=0); the IV grade pass does not run.";
	if((g & RG_MOTIONBLUR) && !config->motionBlurEnable)
		return "Motion blur is off (motionBlurEnable=0).";
	if((g & RG_BLOOM) && !config->bloomEnable)
		return "Bloom is off (bloomEnable=0).";
	if((g & RG_SUNSHAFTS) && !config->sunShaftsEnable)
		return "Sun shafts are off (sunShaftsEnable=0).";
	if((g & RG_DOF) && !config->dofEnable)
		return "Depth of field is off (dofEnable=0).";
	if((g & RG_GODRAYS) && !config->godRaysEnable)
		return "God rays are off (godRaysEnable=0).";
	if((g & RG_HEIGHTFOG) && !config->heightFogEnable)
		return "Height fog is off (heightFogEnable=0).";
	if((g & RG_SSSPOST) && !config->sssPostProcessEnable)
		return "SSS post-process blur is off (sssPostProcessEnable=0).";
	if((g & RG_SKIN) && !config->skinEnhanceEnable)
		return "Skin enhancement is off (skinEnhanceEnable=0).";
	if((g & RG_TRAILS) && !config->vcsTrails)
		return "VCS trails are off (vcsTrails=0).";
	if((g & RG_GRAIN) && !config->grainEnable)
		return "Film grain is off (grainEnable=0).";
	// texAlphaClassify is consumed at exactly two sites: the PBR building
	// callback (CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR,
	// buildingPipe.cpp) and the vehicle body path
	// (CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR via
	// vehClassifyTextureAlpha, vehiclePipe.cpp). The vehicle Switch
	// dispatches EnvPBR only for CAR_MODERN (and only with a neo car
	// available; otherwise CAR_MODERN falls back to the PS2 callback).
	// CAR_ENV runs the legacy Env callback and CAR_NEO runs
	// CarPipe::RenderCallback (neoCarpipe.cpp) - neither reaches the
	// classifier.
	if((g & RG_TEXALPHA) &&
	   config->buildingPipe != BUILDING_PBR &&
	   config->vehiclePipe != CAR_MODERN)
		return "The texture-alpha classifier runs only in the PBR building callback "
		       "and the CAR_MODERN vehicle callback; the active pipes do not call it.";
	if((g & RG_WATER_PLX) && !config->waterParallaxEnable)
		return "The custom water pipe is off (waterParallaxEnable=0): the game's water draw runs.";
	if((g & RG_EFFECTS_FX) && !config->effectsEnable)
		return "The effects stack is off (effectsEnable=0): this family is inert and nothing draws yet.";
	// shadowMode is the [Shadows] mode surface (0 Off / 1 Legacy / 2 Contract /
	// 3 Map). Today it has no render-path consumer, so this dim is a statement
	// about the settings surface, not a hard runtime gate: the value is still
	// stored, saved and parsed.
	if((g & RG_SHADOW_OFF) && config->shadowMode == 0)
		return "Shadow mode is Off (shadowMode=0): this shadow setting is stored but not applied. "
		       "Pick Legacy, Contract or Map to use it.";
	return NULL;
}

// A setting that is live but currently disagrees with the pipe family it
// belongs to. No key has such a coupling anymore: the grade is an ordinary
// effect toggle and the pipes only select render callbacks. Kept as the
// stable hook for the rows renderer (menu_rows.cpp).
const char *
RowWarnReason(const SettingRow &r)
{
	(void)r;
	return NULL;
}

// Do the reset with the same write path a normal edit takes, so onEdit hooks
// (pipeline remap, IV-mode manager, profiler globals, tree profile) stay in
// sync instead of leaving a half-applied UI. (RowIsGrey / FinishRowEdit are
// declared in menu_internal.h for the whole family.)

// One write path for a numeric row value, shared by "Reset to default" and
// "Reset to mode default". Callers do the grey/pointer checks. RK_NOISEQ is
// not a Config field, so it stays in ResetRowToDefault.
static bool
RowStoreNumeric(const SettingRow &r, float d)
{
	if(!r.ptr)
		return false;
	switch(r.kind){
	case RK_BOOL:      *(int*)r.ptr = d != 0.0f ? 1 : 0; break;
	case RK_BOOL8:     *(bool*)r.ptr = d != 0.0f; break;
	case RK_MASK:
		if(d != 0.0f)
			*(int*)r.ptr |= r.base;
		else
			*(int*)r.ptr &= ~r.base;
		break;
	case RK_INT:       *(int*)r.ptr = (int)d; break;
	case RK_FLOAT:     *(float*)r.ptr = d; break;
	case RK_ENUM:      *(int*)r.ptr = (int)d; break;
	default:
		return false;
	}
	return FinishRowEdit(r, true);
}

// True when the row binds a numeric Config field (bool/int/float; enums are
// int-backed). RK_NOISEQ, static and INI-only rows fail, which is what the
// disabled "Reset to mode default" item explains. Kind set is the shared
// MenuCore_RowIsNumericKind predicate (same six kinds as RowNeedsLivePtr).
static bool
RowModeValueWritable(const SettingRow &r)
{
	return r.ptr && MenuCore_RowIsNumericKind(r.kind);
}

bool
ResetRowToDefault(const SettingRow &r)
{
	if(RowIsGrey(r) || (!r.ptr && r.kind != RK_NOISEQ))
		return false;
	float d = 0.0f;
	if(!RowDefaultValue(r, &d))
		return false;
	if(r.kind == RK_NOISEQ){
		menuSetNoiseQuality((int)d);
		return true;
	}
	return RowStoreNumeric(r, d);
}

// Right-click context menu on the row label. "Reset to default" is only
// offered when kKeyDefaults carries a parser default for the key.
void
RowResetPopup(const SettingRow &r)
{
	if(RowIsGrey(r) || (!r.ptr && r.kind != RK_NOISEQ))
		return;
	char id[128];
	snprintf(id, sizeof(id), "##rowreset_%s_%s", r.key, r.grp ? r.grp : "");
	if(!ImGui::BeginPopupContextItem(id))
		return;
	float d = 0.0f;
	if(RowDefaultValue(r, &d)){
		char val[64];
		RowDefaultStr(r, d, val, sizeof(val));
		char item[96];
		snprintf(item, sizeof(item), "Reset to default (%s)", val);
		if(ImGui::MenuItem(item)){
			ResetRowToDefault(r);
			if(dbglog_throttle("row_reset"))
				dbglog("[Menu] reset %s -> %g", r.key, (double)d);
		}
	}else{
		ImGui::MenuItem("No parser default for this key", NULL, false, false);
	}

	// Second item: the active mode's profile value for THIS row's INI key
	// (r.key is the exact skygfx.ini name, the same string the manager
	// matches). Mode-owned values are one-shot defaults - the control stays
	// editable and a user edit simply overrides the seeded value.
	if(ModeManager_GetMode() != MODE_NONE && ModeManager_IsOwnedKey(r.key)){
		float mv = 0.0f;
		const bool haveValue = ModeManager_GetOwnedValue(r.key, &mv);
		if(haveValue && RowModeValueWritable(r)){
			char val[64];
			RowDefaultStr(r, mv, val, sizeof(val));
			char item[112];
			snprintf(item, sizeof(item), "Reset to mode default (%s)", val);
			if(ImGui::MenuItem(item)){
				ModeId mode = ModeManager_GetMode();
				if(RowStoreNumeric(r, mv) && dbglog_throttle("row_mode_reset"))
					dbglog("[Menu] mode reset %s -> %g (%s)", r.key, (double)mv,
						ModeManager_GetAlias(mode));
			}
		}else{
			ImGui::MenuItem("Reset to mode default", NULL, false, false);
			if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
				ImGui::SetTooltip("This row does not bind a numeric Config field "
					"(int/float/bool), so the mode value cannot be written here.");
		}
	}
	// Water-modes unification (step 2): reset the style-profile override bit
	// from the same context menu (the lock marker next to the label is the
	// one-click path). Nothing consumes the mask yet - step 6 does.
	if(r.waterField >= 0 && config &&
	   config->waterOverrides.IsOverridden((WaterProfileField)r.waterField)){
		if(ImGui::MenuItem("Reset water style override")){
			config->waterOverrides.ClearOverride((WaterProfileField)r.waterField);
			if(dbglog_throttle("water_override"))
				dbglog("[Menu] water override cleared: %s", r.key);
		}
	}
	// Reflections style-profile fallback (R6 pending): a [lock]ed row's value
	// overrides the selected style constant. Same write path as the lock click;
	// the style row offers the whole-profile reset.
	if(r.reflField >= 0 && config &&
	   ReflectionFieldOverridden((ReflectionField)r.reflField)){
		if(ImGui::MenuItem("Reset reflection override"))
			ReflectionFieldReset((ReflectionField)r.reflField);
	}
	if(r.key && !strcmp(r.key, "reflectionStyle") && config){
		bool any = false;
		for(int f = 0; f < (int)REFL_FIELD_COUNT && !any; f++)
			any = ReflectionFieldOverridden((ReflectionField)f);
		if(ImGui::MenuItem("Reset reflection override (all fields)", NULL, false, any))
			ReflectionStyleRowEdit();
	}
	ImGui::EndPopup();
}

// ============================================================
// Coverage view grouping. Every live key gets exactly one group so the
// "All Settings" tab is a complete, searchable inventory rather than a
// second copy of the per-subsystem tabs.
// ============================================================
static const char *const kCoverageGroupOrder[] = {
	"Pipelines & Presets",
	"Lighting & Ambient",
	"Coronas & Light Sprites",
	"Alpha/Blend/State",
	"Water",
	"PostFX",
	"PipeChain & Reflections",
	"Normal Maps",
	"Forward+",
	"Vehicles & Chrome",
	"Vegetation & Grass",
	"World & Weather",
	"Shadows",
	"Performance & Logging",
	"Debug Probes",
	"Utility & Hotkeys",
	"Other",
};
enum {
	CG_PIPELINES = 0, CG_LIGHT, CG_CORONA, CG_STATE, CG_WATER, CG_POSTFX,
	CG_PIPECHAIN, CG_NORMAL, CG_FORWARD, CG_VEHICLE, CG_VEG, CG_WORLD,
	CG_SHADOW, CG_PERF, CG_DEBUG, CG_UTIL, CG_OTHER
};

static int
CoverageGroupIndex(const char *k)
{
	if(!k)
		return CG_OTHER;
	// exact keys first (prefix tests would catch several of these wrongly)
	// Shadow family: one group, matching the Shadows menu section.
	static const char *const kShadowKeys[] = {
		"pedShadows", "stencilShadows", "fixShadows",
		"fixShadowDecalBias", "fixShadowNearPlane",
		"shadowContractEnable", "shadowStateProbe", "interiorShadowBracket",
		// [Shadows] settings surface (exact INI keys bound by the Shadows rows).
		"shadowMode", "shadowFilterQuality", "shadowDarkness", "shadowBlendMode",
		"shadowStencilVolumes", "shadowDecalPass", "shadowPed", "shadowVehicle",
		"shadowStatic", NULL
	};
	if(MenuCore_KeyInList(k, kShadowKeys))
		return CG_SHADOW;
	if(!strcmp(k, "pipeline") || !strcmp(k, "pipelineOverride") ||
	   !strcmp(k, "qualityPreset") || !strcmp(k, "gamePreset") ||
	   !strcmp(k, "buildingPipe") || !strcmp(k, "vehiclePipe") ||
	   !strcmp(k, "tagsBuildingPipe") ||
	   !strcmp(k, "waterStyle") || !strcmp(k, "waterQuality") ||
	   !strcmp(k, "colorFilter") ||
	   !strcmp(k, "gta5Mode"))
		return CG_PIPELINES;
	// The grade switch (ivGradeEnable) is an ordinary PostFX effect
	// toggle; the "iv" prefix test in the CG_POSTFX block below groups it.
	if(!strcmp(k, "sunShaftsEnable") || !strcmp(k, "sunShaftsDensity") ||
	   !strcmp(k, "sunShaftsDecay"))
		return CG_POSTFX;
	if(!strncmp(k, "sun", 3) || strstr(k, "corona"))
		return CG_CORONA;
	if(!strcmp(k, "waterFresnelSplit"))
		return CG_WATER;
	if(!strncmp(k, "water", 5))
		return CG_WATER;
	if(!strcmp(k, "forwardPlusFallback"))
		return CG_FORWARD;
	if(!strncmp(k, "forwardPlus", 11))
		return CG_FORWARD;
	if(!strncmp(k, "pipeChain", 9) || !strncmp(k, "vehEnv", 6) ||
	   !strncmp(k, "vehWet", 6) ||
	   !strncmp(k, "envMap", 6) || !strncmp(k, "reflectionMsaa", 14) ||
	   !strcmp(k, "reflectionStyle") || !strcmp(k, "reflectionMode") ||
	   !strcmp(k, "reflectionOverrides") ||
	   !strcmp(k, "mirrorDistortionFix") || !strncmp(k, "bld", 3) ||
	   !strcmp(k, "envPower") || !strcmp(k, "envFresnel") ||
	   !strcmp(k, "envShininessMult") || !strcmp(k, "envSpecularityMult"))
		return CG_PIPECHAIN;
	if(!strncmp(k, "chrome", 6) || !strcmp(k, "vehAutoChrome") ||
	   !strcmp(k, "vehPBRLayers") || !strcmp(k, "vehPrelightFallback") ||
	   !strcmp(k, "vehChromeEnvThreshold") || !strncmp(k, "veh", 3) ||
	   !strncmp(k, "leeds", 5) || !strncmp(k, "neo", 3))
		return CG_VEHICLE;
	if(!strncmp(k, "normal", 6) || !strncmp(k, "velocity", 8))
		return CG_NORMAL;
	if(!strncmp(k, "profiler", 8) || !strcmp(k, "postfxDumpDebug") ||
	   !strcmp(k, "NoiseQuality") || !strcmp(k, "diagLevel"))
		return CG_PERF;
	if(!strcmp(k, "debugOverlay"))
		return CG_DEBUG;
	if(!strncmp(k, "ssao", 4) || !strncmp(k, "smaa", 4) || !strcmp(k, "fxaaEnable") ||
	   !strncmp(k, "motionBlur", 10) || !strncmp(k, "tonemap", 7) ||
	   !strncmp(k, "iv", 2) || !strncmp(k, "bloom", 5) || !strncmp(k, "dof", 3) ||
	   !strcmp(k, "grainIntensity") || !strcmp(k, "grainEnable") ||
	   !strcmp(k, "grainFilter") || !strcmp(k, "caIntensity") ||
	   !strncmp(k, "vignette", 8) || !strncmp(k, "radiosity", 9) ||
	   !strcmp(k, "doRadiosity") || !strncmp(k, "sss", 3) ||
	   !strncmp(k, "skin", 4) || !strncmp(k, "hair", 4) ||
	   !strncmp(k, "godRays", 7) || !strncmp(k, "heightFog", 9) ||
	   // Colour-filter crop / YCbCr grade, VCS trails and the two
	   // vision filters have no prefix in common with the groups
	   // above, so they used to fall through to "Other".
	   !strcmp(k, "vcsTrails") || !strncmp(k, "trails", 6) ||
	   !strcmp(k, "infraredVision") || !strcmp(k, "nightVision") ||
	   !strcmp(k, "YCbCrCorrection") || !strncmp(k, "luma", 4) ||
	   !strncmp(k, "Cb", 2) || !strncmp(k, "Cr", 2) ||
	   !strncmp(k, "rgb1Mult", 8) || !strncmp(k, "rgb2Mult", 8) ||
	   !strncmp(k, "blur", 4))
		return CG_POSTFX;
	if(!strcmp(k, "texAlphaClassify") || !strcmp(k, "stateBaselineEnable") ||
	   !strcmp(k, "defaultCbShaderHygiene") ||
	   !strcmp(k, "colorFilterEnable") || !strncmp(k, "dualPass", 8) ||
	   !strncmp(k, "ps2Modulate", 11) || !strncmp(k, "zwriteThreshold", 15) ||
	   !strcmp(k, "backfaceCull") || !strcmp(k, "detailMaps") ||
	   !strcmp(k, "noiseDetail") || !strcmp(k, "stochastic") ||
	   // Texture pattern breakup (de-tile): same texture/state family.
	   !strcmp(k, "textureDetile") || !strcmp(k, "textureDetileStrength") ||
	   // Detail-map intensity multiplier: same detail/texture family.
	   !strcmp(k, "detailMapIntensity") ||
	   // Anisotropic filtering: same texture/sampler family.
	   !strcmp(k, "anisoLevel"))
		return CG_STATE;
	if(!strncmp(k, "grass", 5) || !strncmp(k, "tree", 4) ||
	   !strncmp(k, "vegetation", 10))
		return CG_VEG;
	if(!strncmp(k, "ambient", 7) || !strcmp(k, "pbrIblAmbientWeight") ||
	   !strncmp(k, "pbrAmbient", 10) || !strcmp(k, "lightningIlluminatesWorld"))
		return CG_LIGHT;
	if(!strncmp(k, "keySwitch", 9) || !strncmp(k, "keyReload", 9) ||
	   !strcmp(k, "ps2grassFiles"))
		return CG_UTIL;
	if(!strncmp(k, "disable", 7) || !strcmp(k, "privateHooks") ||
	   !strcmp(k, "forceWindShader") || !strcmp(k, "transparentLockon") ||
	   !strcmp(k, "fixPcCarLight") ||
	   !strcmp(k, "explicitBuildingPipe"))
		return CG_DEBUG;
	if(!strcmp(k, "usePCTimecyc") ||
	   !strcmp(k, "lightningIlluminatesWorld"))
		return CG_WORLD;
	return CG_OTHER;
}

std::vector<SettingRow> &
GetCoverageRows(void)
{
	static std::vector<SettingRow> rows;
	static Config *rowsCfg = NULL;
	static size_t srcCount = 0;
	if(!config)
		return rows;
	std::vector<SettingRow> &src = GetSettingRows();
	if(rows.empty() || rowsCfg != config || srcCount != src.size()){
		rows.clear();
		std::vector<std::string> seen;
		for(size_t i = 0; i < src.size(); i++){
			const SettingRow &r = src[i];
			bool dup = false;
			for(size_t j = 0; j < seen.size(); j++)
				if(seen[j] == r.key){ dup = true; break; }
			if(dup)
				continue;
			seen.push_back(r.key);
			SettingRow c = r;
			c.tab = "All Settings";
			c.grp = kCoverageGroupOrder[CoverageGroupIndex(r.key)];
			rows.push_back(c);
		}
		std::stable_sort(rows.begin(), rows.end(), [](const SettingRow &a, const SettingRow &b){
			return CoverageGroupIndex(a.key) < CoverageGroupIndex(b.key);
		});
		rowsCfg = config;
		srcCount = src.size();
	}
	return rows;
}

bool
RowIsGrey(const SettingRow &r)
{
	return MenuCore_RowIsGrey(r.kind);
}

const char *
RowSection(const SettingRow &r)
{
	return r.kind == RK_NOISEQ ? "General" : "SkyGfx";
}

void
RowValueStr(const SettingRow &r, char *buf, int n)
{
	MenuCore_FormatImGui(r.kind, r.key, r.ptr, r.names, r.base, buf, n);
}


// ---- Controlled INI save (ImGui "Save settings" button) --------------------
// Persists the active INI via saveConfigTo() (keeps CUSTOM-on-divergence
// semantics; never writes a fake preset id), rotates a bounded backup, and
// best-effort mirrors to configs\LA 1992.ini when that repo copy exists.
// Never touches gta_sa.set. CPU/file only.
struct MenuCfgSaveState {
	bool ok;
	bool attempted;
	bool mirrorOk;
	DWORD tick;
	char path[MAX_PATH];
	char mirror[MAX_PATH];
	char preset[64];
	char err[96];
};
static MenuCfgSaveState g_menuCfgSave = { false, false, false, 0, {0}, {0}, {0}, {0} };

static int
MenuCfgSave_CountKeys(const char *path)
{
	int keys = 0;
	FILE *f = fopen(path, "r");
	if(!f)
		return 0;
	char line[1024];
	while(fgets(line, sizeof(line), f)){
		char *p = line;
		while(*p == ' ' || *p == '\t') p++;
		if(*p == '\0' || *p == '\n' || *p == '\r' || *p == ';' || *p == '#' || *p == '[')
			continue;
		if(strchr(p, '='))
			keys++;
	}
	fclose(f);
	return keys;
}

static void
MenuCfgSave_RotateBackups(const char *iniPath)
{
	if(!iniPath || !iniPath[0])
		return;
	char pattern[MAX_PATH];
	snprintf(pattern, sizeof(pattern), "%s.bak_save_*", iniPath);
	pattern[sizeof(pattern) - 1] = '\0';
	char names[16][MAX_PATH];
	int count = 0;
	WIN32_FIND_DATAA fd;
	HANDLE h = FindFirstFileA(pattern, &fd);
	if(h == INVALID_HANDLE_VALUE)
		return;
	do{
		if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;
		if(count < 16){
			strncpy(names[count], fd.cFileName, MAX_PATH - 1);
			names[count][MAX_PATH - 1] = '\0';
			count++;
		}
	}while(FindNextFileA(h, &fd));
	FindClose(h);
	if(count <= 4)
		return;
	for(int i = 0; i < count - 1; i++){
		for(int j = i + 1; j < count; j++){
			if(strcmp(names[i], names[j]) > 0){
				char tmp[MAX_PATH];
				memcpy(tmp, names[i], MAX_PATH);
				memcpy(names[i], names[j], MAX_PATH);
				memcpy(names[j], tmp, MAX_PATH);
			}
		}
	}
	char dir[MAX_PATH];
	strncpy(dir, iniPath, sizeof(dir) - 1);
	dir[sizeof(dir) - 1] = '\0';
	char *slash = strrchr(dir, '\\');
	char *slash2 = strrchr(dir, '/');
	if(slash2 > slash) slash = slash2;
	if(slash) slash[1] = '\0'; else dir[0] = '\0';
	int toDelete = count - 4;
	for(int i = 0; i < toDelete && i < count; i++){
		char full[MAX_PATH];
		snprintf(full, sizeof(full), "%s%s", dir, names[i]);
		full[sizeof(full) - 1] = '\0';
		DeleteFileA(full);
	}
}

static void
MenuCfgSave_Backup(const char *iniPath)
{
	if(!iniPath || !iniPath[0])
		return;
	DWORD attr = GetFileAttributesA(iniPath);
	if(attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY))
		return;
	MenuCfgSave_RotateBackups(iniPath);
	SYSTEMTIME st;
	GetLocalTime(&st);
	char bak[MAX_PATH + 64];
	snprintf(bak, sizeof(bak), "%s.bak_save_%04u%02u%02u_%02u%02u%02u",
		iniPath, (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
		(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond);
	bak[sizeof(bak) - 1] = '\0';
	CopyFileA(iniPath, bak, FALSE);
}

static bool
MenuCfgSave_Mirror(const char *srcPath, char *outMirror, int outMirrorSize)
{
	if(outMirror && outMirrorSize > 0) outMirror[0] = '\0';
	if(!srcPath || !srcPath[0])
		return false;
	const char *candidates[4];
	char pCwd[MAX_PATH];
	char pAsi[MAX_PATH];
	const char *pRepo = "C:\\Dev\\shaisse_hub\\skygfx_plus\\configs\\LA 1992.ini";
	snprintf(pCwd, sizeof(pCwd), "configs\\LA 1992.ini");
	pCwd[sizeof(pCwd) - 1] = '\0';
	snprintf(pAsi, sizeof(pAsi), "%sconfigs\\LA 1992.ini", asipath ? asipath : "");
	pAsi[sizeof(pAsi) - 1] = '\0';
	candidates[0] = pCwd;
	candidates[1] = pAsi;
	candidates[2] = pRepo;
	candidates[3] = NULL;
	for(int i = 0; candidates[i]; i++){
		DWORD attr = GetFileAttributesA(candidates[i]);
		if(attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY))
			continue;
		if(CopyFileA(srcPath, candidates[i], FALSE)){
			if(outMirror && outMirrorSize > 0){
				strncpy(outMirror, candidates[i], outMirrorSize - 1);
				outMirror[outMirrorSize - 1] = '\0';
			}
			return true;
		}
	}
	return false;
}

static void
MenuCfgSave_PresetName(char *out, int outSize)
{
	if(!out || outSize <= 0) return;
	out[0] = '\0';
	if(!config){ strncpy(out, "unknown", outSize-1); out[outSize-1] = '\0'; return; }
	int p = config->preset;
	if(p >= 0 && p < NUM_PRESETS && presetNames[p])
		snprintf(out, outSize, "%s(%d)", presetNames[p], p);
	else
		snprintf(out, outSize, "custom(%d)", p);
	out[outSize - 1] = '\0';
}

static bool
MenuSaveActiveConfig(void)
{
	g_menuCfgSave.attempted = true;
	g_menuCfgSave.ok = false;
	g_menuCfgSave.mirrorOk = false;
	g_menuCfgSave.err[0] = '\0';
	g_menuCfgSave.mirror[0] = '\0';
	g_menuCfgSave.path[0] = '\0';
	g_menuCfgSave.preset[0] = '\0';
	g_menuCfgSave.tick = GetTickCount();

	if(!config){
		strncpy(g_menuCfgSave.err, "config unavailable", sizeof(g_menuCfgSave.err)-1);
		dbglog("[CfgSave] save failed: config unavailable");
		return false;
	}

	char savePath[MAX_PATH];
	IniPathForSlot(currentConfig, savePath, sizeof(savePath));
	strncpy(g_menuCfgSave.path, savePath, sizeof(g_menuCfgSave.path) - 1);
	g_menuCfgSave.path[sizeof(g_menuCfgSave.path) - 1] = '\0';

	MenuCfgSave_Backup(savePath);

	PfNote("save INI (cfg %d)", currentConfig);
	bool saved = false;
	__try {
		saved = saveConfigTo(savePath);
		MenuWriteMissingIniKeys(savePath);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		saved = false;
		strncpy(g_menuCfgSave.err, "exception during save", sizeof(g_menuCfgSave.err)-1);
	}

	if(!saved){
		if(g_menuCfgSave.err[0] == '\0')
			strncpy(g_menuCfgSave.err, "saveConfigTo failed", sizeof(g_menuCfgSave.err)-1);
		MenuCfgSave_PresetName(g_menuCfgSave.preset, sizeof(g_menuCfgSave.preset));
		PfNote("save INI FAILED: %s", savePath);
		dbglog("[CfgSave] save FAILED path=\"%s\" err=\"%s\"", savePath, g_menuCfgSave.err);
		g_menuCfgSave.ok = false;
		return false;
	}

	char mirrorPath[MAX_PATH] = {0};
	g_menuCfgSave.mirrorOk = MenuCfgSave_Mirror(savePath, mirrorPath, sizeof(mirrorPath));
	if(g_menuCfgSave.mirrorOk){
		strncpy(g_menuCfgSave.mirror, mirrorPath, sizeof(g_menuCfgSave.mirror)-1);
		g_menuCfgSave.mirror[sizeof(g_menuCfgSave.mirror)-1] = '\0';
	}

	MenuCfgSave_PresetName(g_menuCfgSave.preset, sizeof(g_menuCfgSave.preset));
	int keys = MenuCfgSave_CountKeys(savePath);
	g_menuCfgSave.ok = true;
	dbglog("[CfgSave] path=\"%s\" mirror=\"%s\" preset=%s keys=%d",
		savePath,
		g_menuCfgSave.mirrorOk ? g_menuCfgSave.mirror : "skipped",
		g_menuCfgSave.preset,
		keys);
	return true;
}

void
ImGuiMenu_DrawSaveButton(void)
{
	if(ImGui::GetCurrentContext() == NULL)
		return;
	const bool ok = g_menuCfgSave.ok;
	const bool attempted = g_menuCfgSave.attempted;
	const DWORD now = GetTickCount();
	const bool recent = attempted && (now - g_menuCfgSave.tick) < 4000;

	char label[64];
	if(recent && ok)
		snprintf(label, sizeof(label), "Save settings  Saved!");
	else if(recent && !ok)
		snprintf(label, sizeof(label), "Save settings  FAILED");
	else
		snprintf(label, sizeof(label), "Save settings");
	label[sizeof(label) - 1] = '\0';

	if(recent && ok) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.42f, 0.24f, 1.0f));
	else if(recent && !ok) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.18f, 0.18f, 1.0f));
	bool clicked = ImGui::Button(label);
	if(recent) ImGui::PopStyleColor();

	if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)){
		ImGui::BeginTooltip();
		ImGui::TextUnformatted("Save live settings to the active INI (controlled save).");
		ImGui::TextDisabled("Writes skygfx.ini (or active slot). Backs up previous file (.bak_save_*), keeps last 5.");
		ImGui::TextDisabled("Best-effort mirror to configs\\LA 1992.ini when that repo copy exists.");
		ImGui::TextDisabled("Preset semantics preserved (diverged edits save as CUSTOM; never touches gta_sa.set).");
		ImGui::EndTooltip();
	}
	if(clicked)
		MenuSaveActiveConfig();

	if(recent){
		ImGui::SameLine();
		if(ok)
			ImGui::TextDisabled("Saved to active INI%s", g_menuCfgSave.mirrorOk ? " + mirror" : "");
		else
			ImGui::TextDisabled("Save failed: %s", g_menuCfgSave.err[0] ? g_menuCfgSave.err : "unknown");
	}
}
