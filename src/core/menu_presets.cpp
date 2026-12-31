// menu_presets.cpp - part of the debug-menu family split.
// Core lives in debugmenu_ui.cpp; shared surface in menu_internal.h.
#include "menu_internal.h"

// pipeline -> pipes mapping, byte-for-byte the switch readIniFile applies to
// the `pipeline` key. Without this the combo would write a value
// derivePipelineFromPipes() re-derives away on the next frame.
void
ApplyPipelineFromMenu(void)
{
	if(!config)
		return;

	// GTA V mode is a dedicated flag: any other pipeline selection must
	// clear it, or derivePipelineFromPipes keeps re-deriving PIPELINE_GTA5
	// (its top-priority rule). The GTA5 case below re-arms it.
	if(config->pipeline != PIPELINE_GTA5)
		config->gta5Mode = 0;

	switch(config->pipeline){
	case PIPELINE_PBR:
		config->buildingPipe = BUILDING_PBR;	config->vehiclePipe = CAR_MODERN;
		config->colorFilter = COLORFILTER_MODERN;
		break;
	case PIPELINE_PS2:
		config->buildingPipe = BUILDING_PS2;	config->vehiclePipe = CAR_PS2;
		break;
	case PIPELINE_XBOX:
		config->buildingPipe = BUILDING_XBOX;	config->vehiclePipe = CAR_XBOX;
		break;
	case PIPELINE_MOBILE:
		config->buildingPipe = BUILDING_XBOX;	config->vehiclePipe = CAR_MOBILE;
		break;
	case PIPELINE_GTAIV:
		config->buildingPipe = BUILDING_GTAIV;	config->vehiclePipe = CAR_GTAIV;
		config->colorFilter = COLORFILTER_GTAIV;
		// Grade is separate: the "GTA IV Grade" row toggles it; not implied by this pipeline.
		break;
	case PIPELINE_GTA5:
		// RAGE-9 stub: flag only, PBR base pipes until the later lanes bind
		// the GTA V shaders.
		GTA5_ApplyPipeline(config);
		config->buildingPipe = BUILDING_PBR;	config->vehiclePipe = CAR_MODERN;
		config->colorFilter = COLORFILTER_MODERN;
		break;
	default:
		config->buildingPipe = BUILDING_PBR;	config->vehiclePipe = CAR_MODERN;
		break;
	}
}

void
ApplyPipelineOverrideFromMenu(void)
{
	if(!config)
		return;
	// same gate readIniFile applies (0=PBR 1=PS2 2=Xbox 3=Mobile 4=GTAIV,
	// -1 = disabled); -1 keeps whatever the pipes say.
	if(config->pipelineOverride >= 0 && config->pipelineOverride <= 4){
		config->pipeline = config->pipelineOverride;
		ApplyPipelineFromMenu();
		if(dbglog_throttle("pipeline_override_menu"))
			dbglog("[Menu] pipelineOverride %d applied -> pipeline %d",
				config->pipelineOverride, config->pipeline);
	}
}

// Vanilla-mode master row onEdit (top of the PC Quality-of-Life group):
//   ON  -> snapshot the live Config once, then ApplyPreset(VANILLA) - or
//          VANILLA_QOL when a QoL sub-toggle is already on (see below).
//   OFF -> restore the snapshot verbatim.
// The checkbox is menu-local (Config has no "vanilla mode" field), the
// snapshot lives here outside Config, and repeated ON writes never stack.
int s_vanillaMode = 0;
static Config s_preVanillaConfig;
static bool s_vanillaSnapValid = false;

// "QoL sub-toggles on" = either fix PRESET_VANILLA_QOL turns on over
// PRESET_VANILLA is already enabled in the live Config (presets.cpp
// ApplyVanillaBaseline: doglare 1 vs 0, coronaZtest 1 vs -1; the sun-intensity
// sliders already default to the QoL values in readIniFile, so they cannot
// discriminate). Sampled BEFORE the preset is applied so a user's QoL choice
// is not silently clobbered by the plain Vanilla preset.
static bool
VanillaQolTogglesOn(void)
{
	if(!config)
		return false;
	return config->doglare == 1 || config->coronaZtest == 1;
}

void
vanillaModeRowEdit(void)
{
	if(!config)
		return;
	if(s_vanillaMode){
		if(!s_vanillaSnapValid){
			s_preVanillaConfig = *config;
			s_vanillaSnapValid = true;
		}
		int p = VanillaQolTogglesOn() ? PRESET_VANILLA_QOL : PRESET_VANILLA;
		ApplyPreset(config, p);
		if(dbglog_throttle("vanilla_on"))
			dbglog("[Menu] Vanilla mode ON -> ApplyPreset(%s) (pre-vanilla config captured)",
				presetNames[p]);
	}else{
		if(s_vanillaSnapValid){
			*config = s_preVanillaConfig;
			s_vanillaSnapValid = false;
		}
		if(dbglog_throttle("vanilla_off"))
			dbglog("[Menu] Vanilla mode OFF -> pre-vanilla config restored");
	}
}

// GTA V mode row onEdit (RAGE-9): turning the flag ON selects
// PIPELINE_GTA5 immediately (the combo mapping is not re-run, so the
// current building/vehicle pipes are kept as the base). Turning it OFF
// needs no write: derivePipelineFromPipes() re-derives from the pipes on
// the next frame.
void
Gta5ModeRowEdit(void)
{
	if(!config)
		return;
	if(config->gta5Mode){
		config->pipeline = PIPELINE_GTA5;
		GTA5_ApplyPipeline(config);
	}
	if(dbglog_throttle("gta5_menu"))
		dbglog("[Menu] GTA V mode -> %d (pipeline=%d, pipes bp=%d vp=%d)",
			config->gta5Mode, config->pipeline, config->buildingPipe, config->vehiclePipe);
}

void DrawEffectiveSummary(void);	// defined below (effective-value readout)

// W8-2 tree alpha profile row onEdit — forwards the Config value into
// treeWind.cpp's TreeAlpha_SetProfile (0 Off, 1 PC, 2 PC+, 3 Console), which
// sets TreeAlpha_profile / TreeAlpha_alphamul. Applied immediately: the CPU
// alpha-test ref moves in every pipe (TreeAlpha_ApplyAlphaRef) and the
// TreeAlpha.hlsl PS binds on the Console profile (TreeAlpha_Active).
void
treeFxRowEdit(void)
{
	if(!config)
		return;
	TreeAlpha_SetProfile(config->treeFx);
	if(dbglog_throttle("treefx_menu"))
		dbglog("[Menu] tree alpha profile=%d -> TreeAlpha_SetProfile", config->treeFx);
}

// Menu half of readIniFile's discrete-value contracts. The parser snaps
// these keys on load; without the same snap here the slider could park a
// value the consumer uses until the next reload rewrites it (or discards
// it), which is exactly the "menu shows one number, next launch shows
// another" defect class.
//
// envMapSize: readIniFile rounds UP to the next power of two (and clamps
// 1..4096). The row's slider runs 4..2048, so round the live edit the same
// way - rounding up is drag-friendly (the snapped value is always >= the
// cursor value, so it never fights the drag).
void
EnvMapSizeRowEdit(void)
{
	if(!config)
		return;
	int v = config->envMapSize;
	if(v < 4)
		v = 4;
	if(v > 2048)
		v = 2048;
	int i = 1;
	while(i < v)
		i *= 2;
	if(i > 2048)
		i = 2048;
	if(i != config->envMapSize){
		if(dbglog_throttle("envmap_snap"))
			dbglog("[Menu] envMapSize %d -> %d (power of two, readIni contract)",
				config->envMapSize, i);
		config->envMapSize = i;
	}
}

// reflectionMsaaLevel: readIniFile accepts only {0,2,4,8} and turns
// anything else into 0 on load. Snap the live edit to the nearest legal
// level (ties round UP so dragging right always climbs and dragging left
// always descends - a parser-exact "else -> 0" would make the slider unable
// to cross 2 -> 4 at all). Every value this row can now store is one the
// parser keeps, so the INI round-trip is exact.
void
MsaaLevelRowEdit(void)
{
	if(!config)
		return;
	int v = config->reflectionMsaaLevel;
	int snap;
	if(v <= 0)        snap = 0;		// 0 -> 0
	else if(v == 1)   snap = 2;		// 1 -> 2 (nearest, tie up)
	else if(v <= 3)   snap = (v == 2) ? 2 : 4;	// 2 -> 2, 3 -> 4
	else if(v <= 5)   snap = 4;		// 4 -> 4, 5 -> 4
	else              snap = 8;		// 6 -> 8 (tie up), 7 -> 8, 8 -> 8
	if(snap != config->reflectionMsaaLevel){
		if(dbglog_throttle("msaa_snap"))
			dbglog("[Menu] reflectionMsaaLevel %d -> %d (legal set {0,2,4,8})",
				config->reflectionMsaaLevel, snap);
		config->reflectionMsaaLevel = snap;
	}
}


static int
PresetChoiceSlots(const PresetChoice &pc)
{
	return (int)(sizeof(pc.custom) / sizeof(pc.custom[0]));
}

const char *
PresetChoiceName(const PresetChoice &pc, int idx)
{
	if(idx == pc.customIndex)
		return "Custom";
	if(pc.names && idx >= 0 && idx < pc.count)
		return pc.names[idx];
	return "(out of list)";
}

static void
PresetChoiceCapture(PresetChoice &pc, const float *values, int n)
{
	for(int i = 0; i < n && i < PresetChoiceSlots(pc); i++)
		pc.custom[i] = values[i];
	pc.haveCustom = true;
}

static bool
PresetChoiceRestore(const PresetChoice &pc, float *values, int n)
{
	if(!pc.haveCustom)
		return false;
	for(int i = 0; i < n && i < PresetChoiceSlots(pc); i++)
		values[i] = pc.custom[i];
	return true;
}

// A row value changed. While a preset is active, a value that no longer
// matches it flips the combo to Custom and seeds the custom set from that
// preset + this edit. While Custom is active the edit is folded into the
// saved set. Returns true when the selection flipped.
static bool
PresetChoiceNoteEdit(PresetChoice &pc, int slot, float value,
                     const float *presetValues, int n)
{
	if(slot < 0 || slot >= n || slot >= PresetChoiceSlots(pc))
		return false;
	if(pc.active == pc.customIndex){
		pc.custom[slot] = value;
		pc.haveCustom = true;
		return false;
	}
	if(presetValues){
		float d = value - presetValues[slot];
		if(d < 0.0f)
			d = -d;
		if(d <= 1e-4f)
			return false;	// still matches the active preset
		PresetChoiceCapture(pc, presetValues, n);
	}
	pc.custom[slot] = value;
	pc.haveCustom = true;
	pc.active = pc.customIndex;
	return true;
}

// Keep the choice honest against the live values: Custom mirrors them, and
// a preset that no longer matches (INI override, reset, slider edit) flips
// to Custom with the current set. Returns true when the selection flipped.
static bool
PresetChoiceSync(PresetChoice &pc, const float *values,
                 const float *presetValues, int n)
{
	if(pc.active == pc.customIndex){
		PresetChoiceCapture(pc, values, n);
		return false;
	}
	if(!presetValues)
		return false;
	for(int i = 0; i < n && i < PresetChoiceSlots(pc); i++){
		float d = values[i] - presetValues[i];
		if(d < 0.0f)
			d = -d;
		if(d > 1e-4f){
			PresetChoiceCapture(pc, values, n);
			pc.active = pc.customIndex;
			return true;
		}
	}
	return false;
}

// ============================================================
// REFLECTIONS STYLE PROFILE (menu-local fallback for R6)
//
// R6 (vehiclePipe ReflectionProfile) is NOT in this tree yet, so this block
// is the menu-side stand-in for the Vehicle > Reflections group - the same
// shape the Water tab already has with WaterProfile:
//   * a style selector (Off / Specular / Balanced / Full / Custom) that
//     stages the reflection-model Config fields,
//   * an amber [lock] marker on every row whose Config value differs from
//     the selected style's constant (the INI value overrides the profile),
//   * "Reset reflection override" (lock click / right-click item) writes the
//     style constant back.
// The selector is menu-local: no Config field exists for it in this write
// scope, so it starts at Full every launch. Full equals readIniFile's
// defaults for all six fields, so a fresh config opens lock-free.
// Custom is the virtual entry of the generic PresetChoice above: editing a
// reflection value under a style flips the combo to Custom and keeps the
// edited set, and switching styles never loses it.
// When R6 lands, s_reflPresets is replaced by ReflectionProfile and the
// writes below become override-mask bits - the row wiring (reflField, lock
// marker, reset item) stays as-is.
// ============================================================
enum ReflectionStyle {
	REFL_STYLE_OFF = 0,
	REFL_STYLE_SPECULAR,
	REFL_STYLE_BALANCED,
	REFL_STYLE_FULL,
	REFL_STYLE_COUNT,
	REFL_STYLE_CUSTOM = REFL_STYLE_COUNT	// virtual combo entry, not a preset
};

const char *const s_reflStyleNames[] = { "Off", "Specular", "Balanced", "Full", "Custom", NULL };


// The style constants. Plain floats (the bool slot is 0/1) so the generic
// value/compare/write helpers below each need one switch.
struct ReflectionPreset {
	float envIntensity;
	float strengthMode;
	float envPower;
	float envFresnel;
	float iblAmbient;
	float chromeThresh;
};

static const ReflectionPreset s_reflPresets[REFL_STYLE_COUNT] = {
	/* Off      */ { 0.00f, 1.0f, 20.0f, 0.00f, 0.00f, 0.0f },
	/* Specular */ { 0.10f, 1.0f, 64.0f, 0.15f, 0.15f, 1.5f },
	/* Balanced */ { 0.25f, 1.0f, 32.0f, 0.30f, 0.35f, 0.0f },
	/* Full     */ { 0.40f, 1.0f, 20.0f, 0.40f, 0.50f, 0.0f },
};
PresetChoice s_reflChoice = {
	s_reflStyleNames, REFL_STYLE_COUNT, REFL_STYLE_CUSTOM, REFL_STYLE_FULL,
	{ 0.0f }, false
};	// starts at Full (parser defaults) -> no locks initially

static float
ReflectionPresetValue(int style, ReflectionField f)
{
	if(style < 0 || style >= REFL_STYLE_COUNT)
		style = REFL_STYLE_FULL;
	const ReflectionPreset &p = s_reflPresets[style];
	switch(f){
	case REFL_FIELD_ENV_INTENSITY: return p.envIntensity;
	case REFL_FIELD_STRENGTH_MODE: return p.strengthMode;
	case REFL_FIELD_ENV_POWER:     return p.envPower;
	case REFL_FIELD_ENV_FRESNEL:   return p.envFresnel;
	case REFL_FIELD_IBL_AMBIENT:   return p.iblAmbient;
	case REFL_FIELD_CHROME_THRESH: return p.chromeThresh;
	default:                      return 0.0f;
	}
}

static float
ReflectionFieldValue(ReflectionField f)
{
	if(!config)
		return 0.0f;
	switch(f){
	case REFL_FIELD_ENV_INTENSITY: return config->vehEnvIntensity;
	case REFL_FIELD_STRENGTH_MODE: return config->vehEnvStrengthMode ? 1.0f : 0.0f;
	case REFL_FIELD_ENV_POWER:     return config->envPower;
	case REFL_FIELD_ENV_FRESNEL:   return config->envFresnel;
	case REFL_FIELD_IBL_AMBIENT:   return config->pbrIblAmbientWeight;
	case REFL_FIELD_CHROME_THRESH: return config->vehChromeEnvThreshold;
	default:                      return 0.0f;
	}
}

static bool
ReflectionFieldWrite(ReflectionField f, float v)
{
	if(!config)
		return false;
	switch(f){
	case REFL_FIELD_ENV_INTENSITY: config->vehEnvIntensity = v; break;
	case REFL_FIELD_STRENGTH_MODE: config->vehEnvStrengthMode = v != 0.0f; break;
	case REFL_FIELD_ENV_POWER:     config->envPower = v; break;
	case REFL_FIELD_ENV_FRESNEL:   config->envFresnel = v; break;
	case REFL_FIELD_IBL_AMBIENT:   config->pbrIblAmbientWeight = v; break;
	case REFL_FIELD_CHROME_THRESH: config->vehChromeEnvThreshold = v; break;
	default:                      return false;
	}
	return true;
}

// The value "overrides" the profile while it differs from the selected
// style's constant. The preset writes exact values, so the epsilon only
// absorbs slider display rounding (%.3f) - it can never hide a deliberate edit.
// Custom is the divergent state itself: per-field locks would only be noise.
bool
ReflectionFieldOverridden(ReflectionField f)
{
	if(s_reflChoice.active == s_reflChoice.customIndex)
		return false;
	float d = ReflectionFieldValue(f) - ReflectionPresetValue(s_reflChoice.active, f);
	if(d < 0.0f)
		d = -d;
	return d > 1e-4f;
}

bool
ReflectionFieldReset(ReflectionField f)
{
	if(!config || s_reflChoice.active == s_reflChoice.customIndex)
		return false;
	float want = ReflectionPresetValue(s_reflChoice.active, f);
	if(!ReflectionFieldWrite(f, want))
		return false;
	resetValues();	// config -> CPostEffects copy, same as a row edit
	if(dbglog_throttle("refl_override"))
		dbglog("[Menu] reflection override reset: field %d -> %g (%s)",
		       (int)f, (double)want, PresetChoiceName(s_reflChoice, s_reflChoice.active));
	return true;
}

// Live values as the generic PresetChoice sees them.
static void
ReflectionCaptureValues(float *out)
{
	for(int f = 0; f < (int)REFL_FIELD_COUNT; f++)
		out[f] = ReflectionFieldValue((ReflectionField)f);
}

static void
ReflectionPresetValues(int style, float *out)
{
	for(int f = 0; f < (int)REFL_FIELD_COUNT; f++)
		out[f] = ReflectionPresetValue(style, (ReflectionField)f);
}

// Style combo onEdit: stage every field of the selected style, or restore
// the saved custom set. Same write path as a slider edit - FinishRowEdit
// runs resetValues after the hook.
void
ReflectionStyleRowEdit(void)
{
	if(!config)
		return;
	if(s_reflChoice.active == s_reflChoice.customIndex){
		float vals[REFL_FIELD_COUNT];
		if(PresetChoiceRestore(s_reflChoice, vals, REFL_FIELD_COUNT)){
			for(int f = 0; f < (int)REFL_FIELD_COUNT; f++)
				ReflectionFieldWrite((ReflectionField)f, vals[f]);
		}else{
			// No custom set yet: what is on screen becomes it.
			ReflectionCaptureValues(vals);
			PresetChoiceCapture(s_reflChoice, vals, REFL_FIELD_COUNT);
		}
	}else{
		for(int f = 0; f < (int)REFL_FIELD_COUNT; f++)
			ReflectionFieldWrite((ReflectionField)f,
				ReflectionPresetValue(s_reflChoice.active, (ReflectionField)f));
	}
	resetValues();
	if(dbglog_throttle("refl_style"))
		dbglog("[Menu] reflection style -> %s (%d): staged %d field(s)",
		       PresetChoiceName(s_reflChoice, s_reflChoice.active), s_reflChoice.active,
		       (int)REFL_FIELD_COUNT);
}

// One reflection-model row changed: feed it into the style choice so an edit
// made under a preset flips the combo to Custom (and keeps the edit).
void
ReflectionFieldRowEdited(ReflectionField f)
{
	if(!config)
		return;
	float preset[REFL_FIELD_COUNT];
	const bool custom = s_reflChoice.active == s_reflChoice.customIndex;
	if(!custom)
		ReflectionPresetValues(s_reflChoice.active, preset);
	if(PresetChoiceNoteEdit(s_reflChoice, (int)f, ReflectionFieldValue(f),
	                        custom ? NULL : preset, REFL_FIELD_COUNT) &&
	   dbglog_throttle("refl_style"))
		dbglog("[Menu] reflection edit -> Custom (field %d)", (int)f);
}

// Runs before the style combo draws: an active preset that no longer matches
// the live values (INI override, another tab's reset) flips to Custom and
// keeps the values, and Custom keeps mirroring them.
void
ReflectionStyleSyncChoice(void)
{
	if(!config)
		return;
	float vals[REFL_FIELD_COUNT], preset[REFL_FIELD_COUNT];
	ReflectionCaptureValues(vals);
	if(s_reflChoice.active == s_reflChoice.customIndex){
		PresetChoiceSync(s_reflChoice, vals, NULL, REFL_FIELD_COUNT);
		return;
	}
	const char *wasName = PresetChoiceName(s_reflChoice, s_reflChoice.active);
	ReflectionPresetValues(s_reflChoice.active, preset);
	if(PresetChoiceSync(s_reflChoice, vals, preset, REFL_FIELD_COUNT) &&
	   dbglog_throttle("refl_style"))
		dbglog("[Menu] reflection values diverged from %s -> Custom", wasName);
}

// ============================================================
// RADIOSITY STYLE PROFILE (PresetChoice user #1)
//
// The radiosity family has three live switches in Config:
//   doRadiosity      - pre-lighting half (CPostEffects::m_bRadiosity)
//   radiosityEnable  - post-processing composite half (postfx.cpp gate)
//   radiosity        - path: 0 = SA classic (PS2), 1 = shader path
//                      (the VCS PS2 preset pairs the shader path with the
//                      VCS-trails pass - presets.cpp)
// plus the tuning knobs (filter passes, render passes, intensity) and the
// RAGE-SS AO gate (radiosityAO, radiosityAOStrength).
// The style combo stages all eight as one preset and shows the virtual
// "Custom" entry the moment any of them diverges (PresetChoice above).
// RAGE (GTA V) now maps onto the landed RAGE-SS path in postfx.cpp:
// multi-iteration accumulation driven by radiosityRenderPasses with a
// geometric falloff, the analytic cos-weighted solid-angle blur mask and
// the AO-gated indirect (radiosityAO/radiosityAOStrength). See
// docs/plans/radiosity-rollout.md ## Status (landed).
// ============================================================
enum RadiosityPreset {
	RAD_PRESET_OFF = 0,
	RAD_PRESET_CLASSIC,
	RAD_PRESET_VCS,
	RAD_PRESET_RAGE,	// RAGE-SS: shader path, 4 iterations, AO gate
	RAD_PRESET_COUNT,
	RAD_PRESET_CUSTOM = RAD_PRESET_COUNT	// virtual combo entry, not a preset
};

const char *const s_radTypeNames[] = {
	"Off", "SA classic", "SA VCS", "RAGE (GTA V)", "Custom", NULL
};

// One slot per radiosity field the style profile stages.
enum RadiosityField {
	RAD_FIELD_DO = 0,			// doRadiosity
	RAD_FIELD_ENABLE,			// radiosityEnable
	RAD_FIELD_PATH,				// radiosity (0 = classic, 1 = shader)
	RAD_FIELD_FILTER_PASSES,		// radiosityFilterPasses
	RAD_FIELD_RENDER_PASSES,		// radiosityRenderPasses
	RAD_FIELD_INTENSITY,		// radiosityIntensity
	RAD_FIELD_AO,				// radiosityAO
	RAD_FIELD_AO_STRENGTH,		// radiosityAOStrength
	RAD_FIELD_COUNT
};

// One value per preset per field, in RadiosityField order. Intensity 35 ==
// the parser default 0x23; passes match presets.cpp's baseline. The RAGE row
// is the landed RAGE-SS configuration: shader path, 4 accumulation passes
// (kRadiosityMaxIterations), AO-gated indirect at the 0.5 parser default.
static const float s_radPresets[RAD_PRESET_COUNT][RAD_FIELD_COUNT] = {
	/* Off        */ { 0.0f, 0.0f, 0.0f, 2.0f, 1.0f, 35.0f, 0.0f, 0.5f },
	/* SA classic */ { 1.0f, 1.0f, 0.0f, 2.0f, 1.0f, 35.0f, 0.0f, 0.5f },
	/* SA VCS     */ { 1.0f, 1.0f, 1.0f, 2.0f, 1.0f, 35.0f, 0.0f, 0.5f },
	/* RAGE       */ { 1.0f, 1.0f, 1.0f, 2.0f, 4.0f, 35.0f, 1.0f, 0.5f },
};

PresetChoice s_radChoice = {
	s_radTypeNames, RAD_PRESET_COUNT, RAD_PRESET_CUSTOM, RAD_PRESET_OFF,
	{ 0.0f }, false
};
static bool s_radChoiceInit = false;	// first sync adopts the live INI values

static void
RadiosityCaptureValues(float *out)
{
	if(!config || !out)
		return;
	out[RAD_FIELD_DO] = config->doRadiosity ? 1.0f : 0.0f;
	out[RAD_FIELD_ENABLE] = config->radiosityEnable ? 1.0f : 0.0f;
	out[RAD_FIELD_PATH] = (float)config->radiosity;
	out[RAD_FIELD_FILTER_PASSES] = (float)config->radiosityFilterPasses;
	out[RAD_FIELD_RENDER_PASSES] = (float)config->radiosityRenderPasses;
	out[RAD_FIELD_INTENSITY] = (float)config->radiosityIntensity;
	out[RAD_FIELD_AO] = config->radiosityAO ? 1.0f : 0.0f;
	out[RAD_FIELD_AO_STRENGTH] = config->radiosityAOStrength;
}

static void
RadiosityPresetValues(int preset, float *out)
{
	if(!out)
		return;
	if(preset < 0 || preset >= RAD_PRESET_COUNT)
		preset = RAD_PRESET_OFF;
	for(int i = 0; i < RAD_FIELD_COUNT; i++)
		out[i] = s_radPresets[preset][i];
}

static void
RadiosityWriteValues(const float *in)
{
	if(!config || !in)
		return;
	config->doRadiosity = in[RAD_FIELD_DO] != 0.0f;
	config->radiosityEnable = in[RAD_FIELD_ENABLE] != 0.0f;
	config->radiosity = (int)(in[RAD_FIELD_PATH] + 0.5f);
	config->radiosityFilterPasses = (int)(in[RAD_FIELD_FILTER_PASSES] + 0.5f);
	config->radiosityRenderPasses = (int)(in[RAD_FIELD_RENDER_PASSES] + 0.5f);
	config->radiosityIntensity = (int)(in[RAD_FIELD_INTENSITY] + 0.5f);
	config->radiosityAO = in[RAD_FIELD_AO] != 0.0f;
	config->radiosityAOStrength = in[RAD_FIELD_AO_STRENGTH];
}

// Runs before the style combo draws and after any bound row edit. First use
// adopts the live INI values (matching preset, else Custom with a snapshot);
// afterwards a preset that no longer matches flips to Custom and keeps the
// values, and Custom keeps mirroring them.
void
RadiositySyncChoice(void)
{
	if(!config)
		return;
	float vals[RAD_FIELD_COUNT], preset[RAD_FIELD_COUNT];
	RadiosityCaptureValues(vals);
	if(!s_radChoiceInit){
		s_radChoiceInit = true;
		int match = s_radChoice.customIndex;
		for(int p = 0; p < RAD_PRESET_COUNT; p++){
			RadiosityPresetValues(p, preset);
			bool same = true;
			for(int i = 0; i < RAD_FIELD_COUNT && same; i++){
				float d = vals[i] - preset[i];
				if(d < 0.0f)
					d = -d;
				same = d <= 1e-4f;
			}
			if(same){ match = p; break; }
		}
		s_radChoice.active = match;
		if(match == s_radChoice.customIndex)
			PresetChoiceCapture(s_radChoice, vals, RAD_FIELD_COUNT);
		if(dbglog_first("rad_choice_init"))
			dbglog("[Menu] radiosity preset sync init -> %s (%d)",
				PresetChoiceName(s_radChoice, s_radChoice.active), s_radChoice.active);
		return;
	}
	if(s_radChoice.active == s_radChoice.customIndex){
		PresetChoiceSync(s_radChoice, vals, NULL, RAD_FIELD_COUNT);
		return;
	}
	const char *wasName = PresetChoiceName(s_radChoice, s_radChoice.active);
	RadiosityPresetValues(s_radChoice.active, preset);
	if(PresetChoiceSync(s_radChoice, vals, preset, RAD_FIELD_COUNT) &&
	   dbglog_throttle("rad_style"))
		dbglog("[Menu] radiosity values diverged from %s -> Custom", wasName);
}

// Style combo onEdit: a preset stages all eight fields, the virtual Custom
// entry restores the divergent set PresetChoice saved.
void
RadiosityTypeRowEdit(void)
{
	if(!config)
		return;
	if(s_radChoice.active == s_radChoice.customIndex){
		float vals[RAD_FIELD_COUNT];
		if(PresetChoiceRestore(s_radChoice, vals, RAD_FIELD_COUNT)){
			RadiosityWriteValues(vals);
		}else{
			// No custom set yet: what is on screen becomes it.
			RadiosityCaptureValues(vals);
			PresetChoiceCapture(s_radChoice, vals, RAD_FIELD_COUNT);
		}
	}else{
		float vals[RAD_FIELD_COUNT];
		RadiosityPresetValues(s_radChoice.active, vals);
		RadiosityWriteValues(vals);
	}
	resetValues();
	if(dbglog_throttle("rad_style"))
		dbglog("[Menu] radiosity style -> %s (%d)",
		       PresetChoiceName(s_radChoice, s_radChoice.active), s_radChoice.active);
}

// One bound radiosity row changed: keep the style combo in step (an edit
// under a preset flips it to Custom and keeps the edit).
void
RadiosityFieldRowEdited(void)
{
	RadiositySyncChoice();
}

// ============================================================
// WATER PRESET CHOICE (PresetChoice user #3)
//
// The Water tab already has a persisted override surface: WaterOverrides
// (mask + values, saved as the hidden `waterOverrides` key, merged into the
// profile upload by waterPipe.cpp). This block is only the UI layer on top:
// the combo stages the eight most-edited water tunables as one set and the
// virtual Custom entry keeps the user's edits. It never writes the mask -
// the WaterOverrides persistence stays exactly as it is (one owner).
//
// Tracked fields (the 8 most-edited rows of the Water tab):
//   1 waterTileScale          (WaterProfile layer1Scale)
//   2 waterFresnelPower       (WaterProfile fresnelPower)
//   3 waterSpecularPower      (WaterProfile specPowerMul)
//   4 waterSpecularIntensity  (WaterProfile specIntMul)
//   5 waterFoamThreshold      (WaterProfile foamThresh)
//   6 waterNormalStrength     (PS c1.x - no profile constant)
//   7 waterReflectionStrength (PS c1.w base - the style multiplies it at draw)
//   8 waterReflectionMix      (reflection/colour mix - no profile constant)
// The first five are the rows that carry a WaterProfileField (the [lock]
// surface). The last three are the shader uniforms next to them in c1/c2;
// WaterProfile has no per-style constant for them, so every preset stages
// the parser default and the draw-time style code applies the style
// behaviour (documented below).
// ============================================================
enum WaterPreset {
	WATER_PRESET_XBOX = 0,
	WATER_PRESET_IV,
	WATER_PRESET_V,
	WATER_PRESET_GTA5,
	WATER_PRESET_COUNT,
	WATER_PRESET_CUSTOM = WATER_PRESET_COUNT	// virtual combo entry, not a preset
};

const char *const s_waterPresetNames[] = {
	"Xbox", "IV", "V", "GTA5", "Custom", NULL
};

// One slot per tracked tunable, in the order documented above.
enum WaterPresetField {
	WPF_TILE_SCALE = 0,
	WPF_FRESNEL_POWER,
	WPF_SPEC_POWER,
	WPF_SPEC_INTENSITY,
	WPF_FOAM_THRESHOLD,
	WPF_NORMAL_STRENGTH,
	WPF_REFLECTION_STRENGTH,
	WPF_REFLECTION_MIX,
	WPF_COUNT	// == 8, inside PresetChoice's 12 slots
};

// One value per preset per field, in WaterPresetField order.
// Slots 0-4 are the WaterProfile constants: waterProfileForStyle()
// (waterPipe.h) for Xbox/IV/V, WaterGTA5Profile() (waterPipe.cpp:1630) for
// GTA5. Xbox specular power stages the parser default 512: the profile's 0
// is the "INI value passes through" marker and 0 is outside the row's
// 1..1024 slider. Slots 5-7 have no per-style constant - the draw-time style
// code multiplies the c1/c2 base - so every preset stages the parser default
// and the preset only keeps them inside the tracked set.
static const float s_waterPresets[WATER_PRESET_COUNT][WPF_COUNT] = {
	/* Xbox */ { 1.00f, 0.0f,  512.0f, 1.0f, 0.55f, 1.0f, 0.55f, 0.7f },
	/* IV   */ { 0.02f, 5.0f,  250.0f, 0.6f, 0.55f, 1.0f, 0.55f, 0.7f },
	/* V    */ { 1.00f, 0.0f, 1118.0f, 0.3f, 0.45f, 1.0f, 0.55f, 0.7f },
	/* GTA5 */ { 0.04f, 5.0f, 1118.0f, 1.0f, 0.44f, 1.0f, 0.55f, 0.7f },
};

PresetChoice s_waterChoice = {
	s_waterPresetNames, WATER_PRESET_COUNT, WATER_PRESET_CUSTOM, WATER_PRESET_XBOX,
	{ 0.0f }, false
};
static bool s_waterChoiceInit = false;	// first sync adopts the live INI values

static float
WaterPresetFieldValue(WaterPresetField f)
{
	if(!config)
		return 0.0f;
	switch(f){
	case WPF_TILE_SCALE:          return config->waterTileScale;
	case WPF_FRESNEL_POWER:       return config->waterFresnelPower;
	case WPF_SPEC_POWER:          return config->waterSpecularPower;
	case WPF_SPEC_INTENSITY:      return config->waterSpecularIntensity;
	case WPF_FOAM_THRESHOLD:      return config->waterFoamThreshold;
	case WPF_NORMAL_STRENGTH:     return config->waterNormalStrength;
	case WPF_REFLECTION_STRENGTH: return config->waterReflectionStrength;
	case WPF_REFLECTION_MIX:      return config->waterReflectionMix;
	default:                     return 0.0f;
	}
}

static bool
WaterPresetFieldWrite(WaterPresetField f, float v)
{
	if(!config)
		return false;
	switch(f){
	case WPF_TILE_SCALE:          config->waterTileScale = v; break;
	case WPF_FRESNEL_POWER:       config->waterFresnelPower = v; break;
	case WPF_SPEC_POWER:          config->waterSpecularPower = v; break;
	case WPF_SPEC_INTENSITY:      config->waterSpecularIntensity = v; break;
	case WPF_FOAM_THRESHOLD:      config->waterFoamThreshold = v; break;
	case WPF_NORMAL_STRENGTH:     config->waterNormalStrength = v; break;
	case WPF_REFLECTION_STRENGTH: config->waterReflectionStrength = v; break;
	case WPF_REFLECTION_MIX:      config->waterReflectionMix = v; break;
	default:                     return false;
	}
	return true;
}

static void
WaterPresetCaptureValues(float *out)
{
	for(int f = 0; f < (int)WPF_COUNT; f++)
		out[f] = WaterPresetFieldValue((WaterPresetField)f);
}

static void
WaterPresetValues(int preset, float *out)
{
	if(preset < 0 || preset >= WATER_PRESET_COUNT)
		preset = WATER_PRESET_XBOX;
	for(int f = 0; f < (int)WPF_COUNT; f++)
		out[f] = s_waterPresets[preset][f];
}

// One [WaterPreset] receipt per flip (dbglog_throttle tag "water_preset"),
// carrying the tracked field values that became the Custom set.
static void
WaterPresetReceipt(const char *why)
{
	if(!dbglog_throttle("water_preset"))
		return;
	float v[WPF_COUNT];
	WaterPresetCaptureValues(v);
	dbglog("[WaterPreset] %s -> %s: tile=%.3f fresnel=%.3f specPow=%.3f "
	       "specInt=%.3f foam=%.3f nrm=%.3f refl=%.3f mix=%.3f",
	       why ? why : "flip", PresetChoiceName(s_waterChoice, s_waterChoice.active),
	       (double)v[WPF_TILE_SCALE], (double)v[WPF_FRESNEL_POWER],
	       (double)v[WPF_SPEC_POWER], (double)v[WPF_SPEC_INTENSITY],
	       (double)v[WPF_FOAM_THRESHOLD], (double)v[WPF_NORMAL_STRENGTH],
	       (double)v[WPF_REFLECTION_STRENGTH], (double)v[WPF_REFLECTION_MIX]);
}

// Runs before the preset combo draws and after any tracked row edit: first
// use adopts the live INI values (matching preset, else Custom + snapshot),
// afterwards a preset that no longer matches flips to Custom and keeps the
// values, and Custom keeps mirroring them.
void
WaterPresetSyncChoice(void)
{
	if(!config)
		return;
	float vals[WPF_COUNT], preset[WPF_COUNT];
	WaterPresetCaptureValues(vals);
	if(!s_waterChoiceInit){
		s_waterChoiceInit = true;
		int match = s_waterChoice.customIndex;
		for(int p = 0; p < WATER_PRESET_COUNT; p++){
			WaterPresetValues(p, preset);
			bool same = true;
			for(int i = 0; i < (int)WPF_COUNT && same; i++){
				float d = vals[i] - preset[i];
				if(d < 0.0f)
					d = -d;
				same = d <= 1e-4f;
			}
			if(same){ match = p; break; }
		}
		s_waterChoice.active = match;
		if(match == s_waterChoice.customIndex)
			PresetChoiceCapture(s_waterChoice, vals, WPF_COUNT);
		if(dbglog_first("water_choice_init"))
			dbglog("[Menu] water preset sync init -> %s (%d)",
				PresetChoiceName(s_waterChoice, s_waterChoice.active), s_waterChoice.active);
		return;
	}
	if(s_waterChoice.active == s_waterChoice.customIndex){
		PresetChoiceSync(s_waterChoice, vals, NULL, WPF_COUNT);
		return;
	}
	const char *wasName = PresetChoiceName(s_waterChoice, s_waterChoice.active);
	WaterPresetValues(s_waterChoice.active, preset);
	if(PresetChoiceSync(s_waterChoice, vals, preset, WPF_COUNT))
		WaterPresetReceipt(wasName);
}

// Preset combo onEdit: stage the preset's tunable set, or restore the saved
// Custom set. Same write path as a row edit; the WaterOverrides mask is not
// touched (the hidden key stays its only owner).
void
WaterPresetRowEdit(void)
{
	if(!config)
		return;
	if(s_waterChoice.active == s_waterChoice.customIndex){
		float vals[WPF_COUNT];
		if(PresetChoiceRestore(s_waterChoice, vals, WPF_COUNT)){
			for(int f = 0; f < (int)WPF_COUNT; f++)
				WaterPresetFieldWrite((WaterPresetField)f, vals[f]);
		}else{
			// No custom set yet: what is on screen becomes it.
			WaterPresetCaptureValues(vals);
			PresetChoiceCapture(s_waterChoice, vals, WPF_COUNT);
		}
	}else{
		float vals[WPF_COUNT];
		WaterPresetValues(s_waterChoice.active, vals);
		for(int f = 0; f < (int)WPF_COUNT; f++)
			WaterPresetFieldWrite((WaterPresetField)f, vals[f]);
	}
	resetValues();
	WaterPresetReceipt("row apply");
}


// One set/clear path for the mask: the bit rows (RK_MASK) and the grade
// preset both write through it.
void
IvGradeMaskSet(int bit, bool on)
{
	if(!config)
		return;
	if(on)
		config->ivGradeMask |= bit;
	else
		config->ivGradeMask &= ~bit;
}

// Every stage bit, in postfx.cpp's numbering (IvGradeMaskBit).
static const int s_ivGradeMaskBits[] = {
	IVGMB_EXPOSURE, IVGMB_DESATURATION, IVGMB_GAMMA, IVGMB_VIGNETTE,
	IVGMB_BLOOM, IVGMB_SATURATION, IVGMB_CURVES
};

// Explicit per-bit clear through IvGradeMaskSet - the same write path the bit
// rows (RK_MASK) take. Mask 0 means no IV grade: ResolveIvGradeMask
// (postfx_ivgrade_draw.cpp) returns raw & IVG_ALL, so clearing every bit gates
// every stage off. The absent/unset INI key still defaults to 0x7F (all-on,
// main_config.cpp readIniFile); 0 is a real off, not rewritten to IVG_ALL.
// The IV Off preset also stages the neutral values, and DrawIVGrade feeds every
// gated stage its neutral uniform.
static void
IvGradeMaskClearAll(void)
{
	for(int i = 0; i < (int)(sizeof(s_ivGradeMaskBits) / sizeof(s_ivGradeMaskBits[0])); i++)
		IvGradeMaskSet(s_ivGradeMaskBits[i], false);
}

static void
IvGradeMaskWrite(int mask)
{
	if(!config)
		return;
	if(mask == 0){
		IvGradeMaskClearAll();
		return;
	}
	config->ivGradeMask = mask;
}

enum IvGradeField {
	IGF_DESATURATION = 0,
	IGF_GAMMA,
	IGF_SATURATION,
	IGF_CURVES,
	IGF_VIGNETTE_INTENSITY,
	IGF_VIGNETTE_RADIUS,
	IGF_VIGNETTE_CONTRAST,
	IGF_BLOOM,
	IGF_EXPOSURE,
	IGF_COUNT
};

enum IvGradePreset {
	IVG_PRESET_FULL = 0,
	IVG_PRESET_GRADEONLY,
	IVG_PRESET_OFF,
	IVG_PRESET_COUNT,
	IVG_PRESET_CUSTOM = IVG_PRESET_COUNT	// virtual combo entry, not a preset
};

const char *const s_ivGradePresetNames[] = {
	"IV Full", "IV Grade-only", "IV Off", "Custom", NULL
};

// One value per preset per field, in IvGradeField order. Full is the
// readIniFile default set (kKeyDefaults), i.e. today's IV look; Grade-only
// keeps the colour grade and neutralises the screen-space extras; Off is the
// neutral grade.
static const float s_ivGradePresets[IVG_PRESET_COUNT][IGF_COUNT] = {
	/* Full       */ { 0.15f, 1.0f, 0.3f, 1.0f, 0.15f, 0.70f, 1.5f, 0.05f, 2.5f },
	/* Grade-only */ { 0.15f, 1.0f, 0.3f, 1.0f, 0.00f, 0.70f, 1.5f, 0.00f, 2.5f },
	/* Off        */ { 0.00f, 1.0f, 0.0f, 0.0f, 0.00f, 0.70f, 1.5f, 0.00f, 1.0f },
};

// Mask staged by each preset, in the same order. Full keeps every bit (0x7F,
// the readIniFile default); Grade-only keeps the colour-grade bits
// (exposure|desaturation|gamma); Off clears every bit (IvGradeMaskClearAll).
// Custom keeps whatever the user has (s_ivGradeCustomMask).
//
// Off is a real off mask: ResolveIvGradeMask (postfx_ivgrade_draw.cpp)
// returns raw & IVG_ALL, so mask 0 applies no IV grade. The absent/unset INI
// key defaults to 0x7F in main_config.cpp readIniFile, i.e. all-on. Off also
// stages the neutral grade values (exposure/gamma 1, desaturation/vignette/
// bloom 0) and DrawIVGrade feeds each gated stage its neutral uniform. The bit
// rows stay the fine-grained control.
static const int s_ivGradePresetMasks[IVG_PRESET_COUNT] = {
	IVGMB_ALL,											// IV Full
	IVGMB_EXPOSURE | IVGMB_DESATURATION | IVGMB_GAMMA,	// IV Grade-only
	0	// IV Off: all bits cleared -> mask 0 = no IV grade (see IvGradeMaskClearAll)
};

PresetChoice s_ivGradeChoice = {
	s_ivGradePresetNames, IVG_PRESET_COUNT, IVG_PRESET_CUSTOM, IVG_PRESET_FULL,
	{ 0.0f }, false
};
static int s_ivGradeCustomMask = IVGMB_ALL;	// Custom's saved mask
static bool s_ivGradeChoiceInit = false;	// first sync adopts the live values

// ivVignetteRadius physical range [0.05, 2.0] - same range as main_config.cpp
// parse clamp and postfx.cpp DrawIVGrade: the embedded libIV IVGrade bytecode
// (c1.y) uses radius as the divisor rcp(radius) with a shader floor at 0.01
// (the RCP/CMP pair substitutes 100 below that); normalised UV corner
// distance is 0.7071 and the menu/docs range is 0..2. Grade row edits can
// carry a raw value through the shared rFg onEdit; snap it here so the row
// can never store NaN/0/out-of-range. Fallback 0.70 = shipped ULTRA default.
static void
IvVignetteRadiusClampMenu(void)
{
	if(!config)
		return;
	float raw = config->ivVignetteRadius;
	float v = raw;
	if(!(raw == raw) || raw > 3.402823466e+38F || raw < -3.402823466e+38F)
		v = 0.70f;
	else if(v < 0.05f)
		v = 0.05f;
	else if(v > 2.0f)
		v = 2.0f;
	if(v != raw){
		config->ivVignetteRadius = v;
		if(dbglog_first("iv_vignette_menu_clamp"))
			dbglog("[IvVignette] raw=%g clamped=%g src=menu", raw, v);
	}
}

static float
IvGradeFieldValue(IvGradeField f)
{
	if(!config)
		return 0.0f;
	switch(f){
	case IGF_DESATURATION:       return config->ivDesaturation;
	case IGF_GAMMA:              return config->ivGamma;
	case IGF_SATURATION:         return config->ivSaturation;
	case IGF_CURVES:             return config->ivCurves;
	case IGF_VIGNETTE_INTENSITY: return config->ivVignetteIntensity;
	case IGF_VIGNETTE_RADIUS:    return config->ivVignetteRadius;
	case IGF_VIGNETTE_CONTRAST:  return config->ivVignetteContrast;
	case IGF_BLOOM:              return config->ivBloomIntensity;
	case IGF_EXPOSURE:           return config->ivExposure;
	default:                     return 0.0f;
	}
}

static bool
IvGradeFieldWrite(IvGradeField f, float v)
{
	if(!config)
		return false;
	switch(f){
	case IGF_DESATURATION:       config->ivDesaturation = v; break;
	case IGF_GAMMA:              config->ivGamma = v; break;
	case IGF_SATURATION:         config->ivSaturation = v; break;
	case IGF_CURVES:             config->ivCurves = v; break;
	case IGF_VIGNETTE_INTENSITY: config->ivVignetteIntensity = v; break;
	case IGF_VIGNETTE_RADIUS:    config->ivVignetteRadius = v; IvVignetteRadiusClampMenu(); break;
	case IGF_VIGNETTE_CONTRAST:  config->ivVignetteContrast = v; break;
	case IGF_BLOOM:              config->ivBloomIntensity = v; break;
	case IGF_EXPOSURE:           config->ivExposure = v; break;
	default:                     return false;
	}
	return true;
}

static void
IvGradeCaptureValues(float *out)
{
	for(int f = 0; f < (int)IGF_COUNT; f++)
		out[f] = IvGradeFieldValue((IvGradeField)f);
}

static void
IvGradePresetValues(int preset, float *out)
{
	if(preset < 0 || preset >= IVG_PRESET_COUNT)
		preset = IVG_PRESET_FULL;
	for(int f = 0; f < (int)IGF_COUNT; f++)
		out[f] = s_ivGradePresets[preset][f];
}

static int
IvGradePresetMask(int preset)
{
	if(preset < 0 || preset >= IVG_PRESET_COUNT)
		return IVGMB_ALL;
	return s_ivGradePresetMasks[preset];
}

// Runs before the preset combo draws and after any grade row edit: first
// use adopts the live values (matching preset, else Custom + snapshot),
// afterwards a preset that no longer matches (sliders OR mask) flips to
// Custom and keeps the values, and Custom keeps mirroring them.
void
IvGradePresetSyncChoice(void)
{
	if(!config)
		return;
	IvVignetteRadiusClampMenu();
	float vals[IGF_COUNT], preset[IGF_COUNT];
	IvGradeCaptureValues(vals);
	const int mask = config->ivGradeMask;
	if(!s_ivGradeChoiceInit){
		s_ivGradeChoiceInit = true;
		int match = s_ivGradeChoice.customIndex;
		for(int p = 0; p < IVG_PRESET_COUNT; p++){
			IvGradePresetValues(p, preset);
			bool same = mask == IvGradePresetMask(p);
			for(int i = 0; i < (int)IGF_COUNT && same; i++){
				float d = vals[i] - preset[i];
				if(d < 0.0f)
					d = -d;
				same = d <= 1e-4f;
			}
			if(same){ match = p; break; }
		}
		s_ivGradeChoice.active = match;
		if(match == s_ivGradeChoice.customIndex){
			PresetChoiceCapture(s_ivGradeChoice, vals, IGF_COUNT);
			s_ivGradeCustomMask = mask;
		}
		if(dbglog_first("iv_grade_choice_init"))
			dbglog("[Menu] IV grade preset sync init -> %s (%d), mask 0x%02X",
				PresetChoiceName(s_ivGradeChoice, s_ivGradeChoice.active),
				s_ivGradeChoice.active, mask);
		return;
	}
	if(s_ivGradeChoice.active == s_ivGradeChoice.customIndex){
		PresetChoiceSync(s_ivGradeChoice, vals, NULL, IGF_COUNT);
		s_ivGradeCustomMask = mask;	// Custom mirrors the user's mask
		return;
	}
	const char *wasName = PresetChoiceName(s_ivGradeChoice, s_ivGradeChoice.active);
	IvGradePresetValues(s_ivGradeChoice.active, preset);
	const int presetMask = IvGradePresetMask(s_ivGradeChoice.active);
	bool flipped = PresetChoiceSync(s_ivGradeChoice, vals, preset, IGF_COUNT);
	if(mask != presetMask){
		if(!flipped)
			PresetChoiceCapture(s_ivGradeChoice, vals, IGF_COUNT);
		s_ivGradeChoice.active = s_ivGradeChoice.customIndex;
		s_ivGradeCustomMask = mask;
		flipped = true;
	}
	if(flipped && dbglog_throttle("iv_grade_preset"))
		dbglog("[Menu] IV grade diverged from %s -> Custom", wasName);
}

// Bit row onEdit (RK_MASK): any mask edit under a preset flips the grade
// combo to Custom and keeps the edited mask - the same contract a slider
// edit has through IvGradePresetSyncChoice.
void
IvGradeMaskRowEdit(void)
{
	if(!config)
		return;
	bool flipped = false;
	if(s_ivGradeChoice.active != s_ivGradeChoice.customIndex){
		float vals[IGF_COUNT];
		IvGradeCaptureValues(vals);
		PresetChoiceCapture(s_ivGradeChoice, vals, IGF_COUNT);
		s_ivGradeChoice.active = s_ivGradeChoice.customIndex;
		flipped = true;
	}
	s_ivGradeCustomMask = config->ivGradeMask;
	if(flipped && dbglog_throttle("iv_grade_mask"))
		dbglog("[Menu] IV grade stage-bit edit -> Custom (mask 0x%02X)", config->ivGradeMask);
}

// Preset combo onEdit: stage the preset's grade set (sliders + mask), or
// restore the saved Custom set through the same Config writes a row edit
// takes. Custom keeps the user's mask (s_ivGradeCustomMask).
void
IvGradePresetRowEdit(void)
{
	if(!config)
		return;
	float vals[IGF_COUNT];
	if(s_ivGradeChoice.active == s_ivGradeChoice.customIndex){
		if(!PresetChoiceRestore(s_ivGradeChoice, vals, IGF_COUNT)){
			// No custom set yet: what is on screen (values + mask) becomes it.
			// Without capturing the current mask here, the default ALL mask
			// would overwrite e.g. Grade-only's 0x07 on a Custom select.
			IvGradeCaptureValues(vals);
			s_ivGradeCustomMask = config->ivGradeMask;
			PresetChoiceCapture(s_ivGradeChoice, vals, IGF_COUNT);
		}
		IvGradeMaskWrite(s_ivGradeCustomMask);
	}else{
		IvGradePresetValues(s_ivGradeChoice.active, vals);
		IvGradeMaskWrite(IvGradePresetMask(s_ivGradeChoice.active));
	}
	for(int f = 0; f < (int)IGF_COUNT; f++)
		IvGradeFieldWrite((IvGradeField)f, vals[f]);
	resetValues();
	if(dbglog_throttle("iv_grade_preset"))
		dbglog("[Menu] IV grade preset -> %s (%d), mask 0x%02X",
		       PresetChoiceName(s_ivGradeChoice, s_ivGradeChoice.active),
		       s_ivGradeChoice.active, config->ivGradeMask);
}

                                                                                        