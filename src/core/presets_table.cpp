#include "skygfx.h"

// Preset name strings (NULL-terminated array for UI)
const char *presetNames[NUM_PRESETS + 1] = {
	"III PS2",
	"III Xbox",
	"III PC",
	"VC PS2",
	"VC Xbox",
	"VC PC",
	"SA PS2",
	"SA Xbox",
	"SA PC",
	"LCS PS2",
	"VCS PS2",
	"IV Xbox 360",
	"IV PC",
	"Best PC (Default)",
	"Maximum (Default)",
	"Vanilla",
	"Vanilla+QoL",
	NULL
};

// Preset configurations
// Format: name, buildingPipe, vehiclePipe, colorFilter, ps2ModulateGlobal, dualPassGlobal, radiosity, doRadiosity, vcsTrails, pedShadows, stencilShadows, grainFilter, infraredVision, nightVision, ssaoEnable, smaaEnable, smaaPreset, ivGradeEnable (grade),
//         detailMaps, stochastic, doglare, neoWaterDrops, envMapSize, envMapFarClipMult
// Sentinel: smaaEnable >= 0 = assign, -1 = leave the live Config value unchanged.
//           detailMaps/stochastic/doglare/neoWaterDrops/envMapSize >= 0 = assign, -1 = leave unchanged;
//           envMapFarClipMult >= 0.0f = assign, -1.0f = leave unchanged.
const PresetConfig presetConfigs[NUM_PRESETS] = {
	// GTA III presets
	{ "III PS2",
		BUILDING_PS2, CAR_PS2, COLORFILTER_III, 1, 0, 0, 1, 0, -1, -1, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },
	{ "III Xbox",
		BUILDING_XBOX, CAR_PS2, COLORFILTER_III, 0, 0, 0, 1, 0, -1, -1, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },
	{ "III PC",
		BUILDING_XBOX, CAR_PC, COLORFILTER_III, 0, 0, 0, 1, 0, -1, -1, 1, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },

	// GTA Vice City presets
	{ "VC PS2",
		BUILDING_PS2, CAR_PS2, COLORFILTER_VC, 1, 0, 0, 1, 0, -1, -1, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },
	{ "VC Xbox",
		BUILDING_XBOX, CAR_PS2, COLORFILTER_VC, 0, 0, 0, 1, 0, -1, -1, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },
	{ "VC PC",
		BUILDING_XBOX, CAR_PC, COLORFILTER_VC, 0, 0, 0, 1, 0, -1, -1, 1, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },

	// GTA San Andreas presets
	{ "SA PS2",
		BUILDING_PS2, CAR_PS2, COLORFILTER_PS2, 1, 0, 0, 1, 0, -1, -1, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },
	{ "SA Xbox",
		BUILDING_XBOX, CAR_XBOX, COLORFILTER_PC, 0, 1, 1, 1, 0, -1, -1, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },
	{ "SA PC",
		BUILDING_XBOX, CAR_PC, COLORFILTER_PC, 0, 1, 1, 1, 0, -1, -1, 1, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },

	// GTA Liberty City Stories
	{ "LCS PS2",
		BUILDING_PS2, CAR_LCS, COLORFILTER_VCS, 1, 0, 0, 1, 0, -1, -1, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },

	// GTA Vice City Stories
	{ "VCS PS2",
		BUILDING_PS2, CAR_VCS, COLORFILTER_VCS, 1, 0, 1, 1, 1, -1, -1, 0, 0, 0, 0, 0, 0, 0, -1, -1, -1, -1, -1, -1.0f },

	// GTA IV presets
	{ "IV Xbox 360",
		BUILDING_GTAIV, CAR_GTAIV, COLORFILTER_GTAIV, 0, 0, 0, 0, 0, -1, -1, 0, 0, 0, 0, -1, 0, 1, 0, 0, 0, 0, 256, 1.0f },
	{ "IV PC",
		BUILDING_GTAIV, CAR_GTAIV, COLORFILTER_GTAIV, 0, 0, 0, 0, 0, -1, -1, 0, 0, 0, 0, -1, 0, 1, 0, 0, 0, 0, 256, 1.0f },

	// Best PC - combines best settings from all versions (default)
	{ "Best PC (Default)",
		BUILDING_XBOX,    // Xbox building pipe (better than PS2)
		CAR_NEO,          // Neo vehicle pipe (best car rendering)
		COLORFILTER_VCS,  // VCS color filter (modern, clean)
		0,                // No PS2 modulation (cleaner look)
		1,                // Dual-pass enabled (better alpha rendering)
		1,                // Shader radiosity (better quality)
		1,                // Radiosity enabled
		0,                // No VCS trails (cleaner)
		-1,               // Default ped shadows
		-1,               // Default stencil shadows
		1,                // PC grain filter (subtle)
		0,                // PS2 infrared (more accurate)
		0,                // PS2 night vision (more accurate)
		1,                // SSAO enabled
		1,                // SMAA enabled
		3,                // SMAA ULTRA
		0,                // No IV mode
		-1, -1, -1, -1, -1, -1.0f, // leave live values unchanged
	},

	// Maximum (Default) — maxed-out modern preset. Composes the best
	// modern components (PBR building + Modern PBR vehicle + Modern colour
	// filter) and folds in the IV grade as a component (ivGradeEnable=1).
	// This is the default when gamePreset is absent on load; IV PC remains a
	// separate optional preset. Extras are explicit (owned) so the preset
	// is fully self-describing / round-trips cleanly.
	{ "Maximum (Default)",
		BUILDING_PBR,     // Modern PBR building pipe
		CAR_MODERN,       // Modern PBR vehicle pipe
		COLORFILTER_MODERN, // Modern colour filter
		0,                // No PS2 modulation
		1,                // Dual-pass enabled
		1,                // Shader radiosity
		1,                // Radiosity enabled (doRadiosity)
		0,                // VCS trails OFF: vcsTrails=1 short-circuits RadiosityBody
		                  // into Radiosity_VCS and RETURNS before the doRadiosity /
		                  // radiosity=Shader path, so "Shader radiosity" + the AO gate
		                  // never ran. The VCS composite draws the 256x128 high-passed
		                  // (limit/2) blur-twice frame additively twice at BLENDFACTOR
		                  // 127/255 -> ~0.90x additive veil (measured blur-chain gain
		                  // 0.974^4, overshoot threshold at 40/255), washing mids/highs
		                  // to near white. With 0 the normalized (<= intensity/255 = 13.7%)
		                  // AO-gated shader radiosity runs, matching Best PC (row 13).
		                  // VCS PS2 (row 10) keeps its trail look.
		1,                // Ped shadows ON
		1,                // Stencil shadows ON
		1,                // Grain filter ON (PC)
		0,                // No infrared
		0,                // No night vision
		1,                // SSAO enabled
		1,                // SMAA enabled
		3,                // SMAA ULTRA
		1,                // IV grade component ON
		1,                // detail maps ON
		1,                // stochastic texturing ON
		0,                // sun glare OFF (additive flare sprite caused pink/yellow chroma speckles at edges)
		0,                // neo water drops OFF (default-on caused sunny-weather splash spam; rain still works when enabled)
		256,              // env map size (max component default)
		1.0f,             // env map far clip mult
	},

	// Vanilla - stock-game graphics. The complete field list is applied by
	// ApplyVanillaBaseline() (every visual toggle is enumerated there from
	// Config in skygfx.h); these columns are the core of that baseline and
	// agree with it.
	{ "Vanilla",
		BUILDING_PS2,     // Legacy/vanilla building pipe
		CAR_PS2,          // Legacy/vanilla vehicle pipe
		COLORFILTER_NONE, // No colour filter
		0,                // No PS2 modulation
		0,                // No dual pass
		0,                // No radiosity
		0,                // Radiosity off
		0,                // No VCS trails
		-1,               // Game-default ped shadows
		-1,               // Game-default stencil shadows
		0,                // No grain
		0,                // No infrared
		0,                // No night vision
		0,                // No SSAO
		0,                // No SMAA
		0,                // SMAA preset n/a
		0,                // No IV mode
		-1, -1, -1, -1, -1, -1.0f, // leave live values unchanged
	},

	// Vanilla+QoL - vanilla plus the PC quality-of-life fixes (sun/cutscene
	// glare + PC corona z-test). HUD/widescreen have no Config fields in this
	// tree, so nothing to toggle for them. All graphics enhancements stay off.
	{ "Vanilla+QoL",
		BUILDING_PS2,
		CAR_PS2,
		COLORFILTER_NONE,
		0,
		0,
		0,
		0,
		0,
		-1,
		-1,
		0,
		0,
		0,
		0,
		0,
		0,
		0,
		-1, -1, -1, -1, -1, -1.0f,
	},
};
