#include "skygfx.h"
#include "presets_internal.h"

// Q02 column audit: every PresetConfig column (skygfx.h:292-320) is accounted
// for in ApplyPreset():
//   name            -> receipt log line below (single "Preset/applied" receipt)
//   direct assign   -> buildingPipe, vehiclePipe, colorFilter, ps2ModulateGlobal,
//                      dualPassGlobal, radiosity, doRadiosity, vcsTrails,
//                      grainFilter, infraredVision, nightVision, ssaoEnable,
//                      ivGradeEnable, pedShadows, stencilShadows
//   sentinel-gated  -> smaaEnable, detailMaps, stochastic, doglare,
//                      neoWaterDrops, envMapSize (>=0), envMapFarClipMult (>=0.0f):
//                      -1 / <0 leaves the live Config value unchanged
//   dead/padding    -> smaaPreset is written to _reserved_smaaPreset (padding
//                      slot, no live consumer; kept so every column is applied)
// See docs/reports/q02-preset-columns.md for the full column table.

// Apply a preset to the config
void ApplyPreset(Config *c, int preset)
{
	if(c == NULL){
		if(dbglog_throttle("preset_null"))
			dbglog("[Preset] ApplyPreset(NULL, %d) ignored", preset);
		return;
	}

	if(preset < 0 || preset >= NUM_PRESETS){
		if(dbglog_throttle("preset_range"))
			dbglog("[Preset] preset=%d out of range [0,%d) -> CUSTOM", preset, NUM_PRESETS);
		c->preset = PRESET_CUSTOM;
		return;
	}

	const PresetConfig *p = &presetConfigs[preset];
	c->preset = preset;

	// Vanilla family: apply the complete baseline first so the result never
	// depends on which preset was active before.
	if(preset == PRESET_VANILLA || preset == PRESET_VANILLA_QOL)
		ApplyVanillaBaseline(c, preset == PRESET_VANILLA_QOL);

	c->buildingPipe = p->buildingPipe;
	c->vehiclePipe = p->vehiclePipe;
	c->colorFilter = p->colorFilter;
	c->tagsBuildingPipe = p->buildingPipe;	// tag pipe follows the preset pipe
	c->ps2ModulateGlobal = p->ps2ModulateGlobal;
	c->dualPassGlobal = p->dualPassGlobal;
	c->radiosity = p->radiosity;
	c->doRadiosity = p->doRadiosity;
	c->vcsTrails = p->vcsTrails;
	c->grainFilter = p->grainFilter;
	c->infraredVision = p->infraredVision;
	c->nightVision = p->nightVision;
	c->ssaoEnable = p->ssaoEnable;
	// smaaEnable: >=0 = assign, -1 = leave the live Config value unchanged
	if(p->smaaEnable >= 0)
		c->smaaEnable = p->smaaEnable;
	// smaaPreset is applied as well: the live shader preset is an internal
	// constant now and the Config slot is padding (_reserved_smaaPreset),
	// but every column of the preset table must actually be applied.
	c->_reserved_smaaPreset = p->smaaPreset;
	c->ivGradeEnable = p->ivGradeEnable;
	// Ordinary extras: -1 = leave the live Config value unchanged
	if(p->detailMaps >= 0) c->detailMaps = p->detailMaps;
	if(p->stochastic >= 0) c->stochastic = p->stochastic;
	if(p->doglare >= 0) c->doglare = p->doglare;
	if(p->neoWaterDrops >= 0) c->neoWaterDrops = p->neoWaterDrops;
	if(p->envMapSize >= 0) c->envMapSize = p->envMapSize;
	if(p->envMapFarClipMult >= 0.0f) c->envMapFarClipMult = p->envMapFarClipMult;

	// Apply cascading settings
	c->ps2ModulateBuilding = c->ps2ModulateGlobal;
	c->ps2ModulateGrass = c->ps2ModulateGlobal;
	c->dualPassBuilding = c->dualPassGlobal;
	c->dualPassVehicle = c->dualPassGlobal;
	c->dualPassPed = c->dualPassGlobal;
	c->dualPassGrass = c->dualPassGlobal;
	c->dualPassDefault = c->dualPassGlobal;

	// Ped/stencil shadows: assigned unconditionally. -1 still means "game
	// default", but it now RESETS the field instead of inheriting whatever the
	// previous preset wrote - the old `if(p->pedShadows >= 0)` guard was the
	// partial-preset bug.
	c->pedShadows = p->pedShadows;
	c->stencilShadows = p->stencilShadows;

	// Receipt contract (plan §6.3/§6.4): one line per successful apply. Callers
	// are INI load (main_config.cpp gamePreset) and menu buttons/Style combo
	// (debugmenu_ui.cpp) - never per-frame, so no throttle needed.
	dbglog("[Preset] applied=%s(%d) bp=%d vp=%d cf=%d grade=%d",
		p->name, preset, c->buildingPipe, c->vehiclePipe, c->colorFilter, c->ivGradeEnable);
}

// Preset ownership companion to ApplyPreset(): checks every field the preset
// table owns (the columns ApplyPreset assigns, including the cascade fields
// and the sentinel-gated extras) against the live Config. Column values of -1
// (-1.0f) mean "leave the live value unchanged" and are therefore NOT owned
// by that row. Returns the first diverging field name, or NULL when the
// Config still matches its preset (or preset is CUSTOM/out of range).
// Used by saveConfigTo() to persist gamePreset=CUSTOM when a live edit (or an
// explicit INI key applied over the preset by skipPresetOwned's override
// contract) has moved a preset-owned field away from the preset, so the edit
// survives the next load (the preset only seeds absent keys on load; explicit
// modern-INI keys layer on top).
const char *
PresetDivergentField(const Config *c)
{
	if(!c)
		return NULL;
	int preset = c->preset;
	if(preset < 0 || preset >= NUM_PRESETS)
		return NULL;
	const PresetConfig *p = &presetConfigs[preset];

	if(c->buildingPipe != p->buildingPipe) return "buildingPipe";
	if(c->vehiclePipe != p->vehiclePipe) return "vehiclePipe";
	if(c->colorFilter != p->colorFilter) return "colorFilter";
	if(c->ps2ModulateGlobal != p->ps2ModulateGlobal) return "ps2Modulate";
	if(c->dualPassGlobal != p->dualPassGlobal) return "dualPass";
	if(c->radiosity != p->radiosity) return "radiosity";
	if(c->doRadiosity != p->doRadiosity) return "doRadiosity";
	if(c->vcsTrails != p->vcsTrails) return "vcsTrails";
	if(c->grainFilter != p->grainFilter) return "grainFilter";
	if(c->infraredVision != p->infraredVision) return "infraredVision";
	if(c->nightVision != p->nightVision) return "nightVision";
	if(c->ssaoEnable != p->ssaoEnable) return "ssaoEnable";
	if(p->smaaEnable >= 0 && c->smaaEnable != p->smaaEnable) return "smaaEnable";
	if(c->ivGradeEnable != p->ivGradeEnable) return "ivGradeEnable";
	if(p->detailMaps >= 0 && c->detailMaps != p->detailMaps) return "detailMaps";
	if(p->stochastic >= 0 && c->stochastic != p->stochastic) return "stochasticTexturing";
	if(p->doglare >= 0 && c->doglare != p->doglare) return "sunGlare";
	if(p->neoWaterDrops >= 0 && c->neoWaterDrops != p->neoWaterDrops) return "neoWaterDrops";
	if(p->envMapSize >= 0 && c->envMapSize != p->envMapSize) return "envMapSize";
	if(p->envMapFarClipMult >= 0.0f && c->envMapFarClipMult != p->envMapFarClipMult) return "envMapFarClipMult";

	// Cascade fields: ApplyPreset derives them from the global switches.
	if(c->ps2ModulateBuilding != c->ps2ModulateGlobal) return "ps2ModulateBuilding";
	if(c->ps2ModulateGrass != c->ps2ModulateGlobal) return "ps2ModulateGrass";
	if(c->dualPassBuilding != c->dualPassGlobal) return "dualPassBuilding";
	if(c->dualPassVehicle != c->dualPassGlobal) return "dualPassVehicle";
	if(c->dualPassPed != c->dualPassGlobal) return "dualPassPed";
	if(c->dualPassGrass != c->dualPassGlobal) return "dualPassGrass";
	if(c->dualPassDefault != c->dualPassGlobal) return "dualPassDefault";

	if(c->pedShadows != p->pedShadows) return "pedShadows";
	if(c->stencilShadows != p->stencilShadows) return "stencilShadows";
	// tagsBuildingPipe follows the preset's building pipe (not a table column,
	// but owned by the preset on load: see the presetOwned tagsBuildingPipe
	// read in main_config.cpp).
	if(c->tagsBuildingPipe != c->buildingPipe) return "tagsBuildingPipe";
	return NULL;
}
