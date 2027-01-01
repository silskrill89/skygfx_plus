#pragma once
#include "skygfx.h"

// vehicle_system.h - ONE vehicle resolver (docs/reports/vehicle-unification.md)
//
// Same pattern as the atmosphere resolver (atmos_system.h,
// docs/reports/atmosphere-unification.md): every vehicle-side decision that
// used to be made by an independent side-channel in its own file (glass route
// + glass predicate, cabin veto, alpha policy, matte demotion, chrome
// detection, reflection weight, clearcoat/rim/spec gains, wheel alpha clip,
// PBR layer mask) is resolved ONCE here from (material class + style preset +
// sliders) into ONE VehParams block + ONE VehRoute verdict, and every
// consumer reads that block instead of a scattered global / literal.
//
// Scope: the Env/Modern vehicle callback family (CCustomCarEnvMapPipeline__
// CustomPipeRenderCB_EnvPBR), which is the PBR pipe the `modern` preset is
// built on. The legacy PS2/Spec/Xbox/leeds/Mobile callbacks keep their own
// code paths (legacy preserved); their shared reflection scalars still come
// from ResolveReflectionProfile() as before. legacyFaithful never reaches
// EnvPBR (the callback head forwards to the game's own callback), so the
// resolver is inert under legacyFaithful -> byte-identical legacy output.
//
// Style presets ("looks from past titles"):
//   VEH_STYLE_PS2        GTA3/VC/SA PS2: vertex-lit + envmap bounce only
//   VEH_STYLE_XBOX       Xbox: sharper direct-light spec + env
//   VEH_STYLE_VC         Vice City PC: heavy mirror env, no clearcoat
//   VEH_STYLE_SA_CLASSIC San Andreas PC: original material response
//   VEH_STYLE_MODERN     DEFAULT: combined best (PBR lighting + env + IBL +
//                        glass fresnel + cabin + wheel clip + wet-night + the
//                        frame-bake fix) = all layers of the older pipes
//                        (modern INHERITS the best of the four title rows
//                        below - see docs/reports/vehicle-presets-mcla.md
//                        "inheritance table")
//   VEH_STYLE_MCLA       Midnight Club: LA look (dense chrome, high-gloss
//                        clearcoat, aggressive spec, night-city reflections)
//   VEH_STYLE_GTAIV      GTA IV look (muted/desaturated, low gloss, soft
//                        specular, grimy realism)
//   VEH_STYLE_GTAV       GTA V look (balanced modern PBR, moderate clearcoat,
//                        clean reflections)
//   VEH_STYLE_GTA6       GTA VI look (SPECULATIVE best-effort extrapolation:
//                        warm/vibrant, strong clearcoat+env, filmic sheen)
// The four title rows are EXPLICIT selections only (vehicleStyle=6..9); the
// `auto` contract ("follow the active pipe's shipped look") never resolves to
// them, so existing INIs keep their exact look.

enum VehStyle {
	VEH_STYLE_AUTO = 0,		// follow the active config->vehiclePipe (default)
	VEH_STYLE_PS2 = 1,
	VEH_STYLE_XBOX = 2,
	VEH_STYLE_VC = 3,
	VEH_STYLE_SA_CLASSIC = 4,
	VEH_STYLE_MODERN = 5,
	VEH_STYLE_MCLA = 6,		// docs/reports/vehicle-presets-mcla.md
	VEH_STYLE_GTAIV = 7,
	VEH_STYLE_GTAV = 8,
	VEH_STYLE_GTA6 = 9,		// speculative extrapolation (labelled in report)
	VEH_STYLE_COUNT
};

// Performance tiers (EVERY preset is also a cost tier: the preset's layer
// mask + feature set decide which shader work is compiled/executed per pixel).
enum VehCostTier {
	VEH_COST_TIER_PS2 = 0,		// base + env + spec + sky  (no IBL/clearcoat/rim/normal)
	VEH_COST_TIER_XBOX = 1,		// + rim + IBL + clearcoat
	VEH_COST_TIER_VC = 2,		// base + env + spec + sky, heavier env weight
	VEH_COST_TIER_SA = 3,		// base + env + spec + sky + light clearcoat
	VEH_COST_TIER_MODERN = 4,	// config->vehPBRLayers (default 0xFF = everything)
	VEH_COST_TIER_COUNT
};

// Material class - the AUTHORITATIVE branch key (never the raw material alpha
// byte, never a frame-name keyword on its own). Same defect class as the
// paint/glass side-channel fixes (docs/reports/upstream-rootcause-veflect-
// yellow.md): a per-mesh branch must be chosen from what the material IS.
enum VehMaterialClass {
	VEH_MAT_UNKNOWN = 0,
	VEH_MAT_PAINT,		// car paint body (paint marker / paint texture name)
	VEH_MAT_CHROME,		// chrome / bare metal hardware
	VEH_MAT_GLASS,		// window glazing
	VEH_MAT_LIGHT,		// head/tail lens
	VEH_MAT_TIRE,		// tyre / rubber
	VEH_MAT_WHEEL,		// alloy wheel / hub
	VEH_MAT_CABIN,		// interior / dash / seat / carpet (solid geometry)
	VEH_MAT_TRIM,		// unpainted white trim (matte plastic hardware)
	VEH_MAT_DIRT,		// grunge / dirt overlay
	VEH_MAT_DECAL,		// liveries / decals
	VEH_MAT_MATTE,		// matte painted panel
	VEH_MAT_PLASTIC,	// exterior plastic
	VEH_MAT_OTHER		// carbon / leather / fabric / rust / clearcoat
};

// One row per style: the documented "preset param block" of the report §5.
// Relative gains are multipliers on the resolved reflection profile / the
// slider values; MODERN is the identity row (every gain 1.0, layers = the
// user's config->vehPBRLayers) so the shipped default is bit-identical.
struct VehStylePreset {
	int style;
	const char *name;
	int layers;			// c46.x layer bitmask for this style (MODERN: config->vehPBRLayers)
	int costTier;
	float envGain;			// c3.x (env reflection strength) multiplier
	float fresnelGain;		// envFresnel weight multiplier (documented; legacy Env cb only)
	float specGain;			// c44.y (GGX spec combine) multiplier
	float glossGain;		// c22.x (paint glossiness) multiplier
	float clearcoatGain;	// c44.x (clearcoat lobe) multiplier
	float rimGain;			// c43.z (rim highlight) multiplier
	float glassOpacity;		// Glass_Vehicle opacity multiplier (c22.w)
	float glassFresnel;		// Glass_Vehicle c23.z (glass reflection strength) multiplier
	float cabinLight;		// cabin tint-lift threshold (matCol luma below this -> neutral)
	float matteThreshold;	// unpainted-trim demotion threshold (0..255 colour floor)
	float wheelClip;		// wheel alpha clip reference 0..1 (0.376 = 96 = 0x60)
	float wetGain;			// wet-road reflection gain (0 = dry, 1 = config->vehWetEnv)
	float chromeTexDetail;	// c43.x 0..1: diffuse texel drives metal hue/coverage
	float chromeRoughMult;	// multiplier on chrome roughness (1 = config->chromeGloss)
};

struct VehParams {
	int style;			// resolved style (never AUTO)
	const char *styleName;
	int costTier;
	int layers;			// effective c46.x layer mask (style override or config)
	// gains (1.0 = identity)
	float envGain, fresnelGain, specGain, glossGain, clearcoatGain, rimGain, wetGain;
	// absolute knobs
	int   wheelClipRef;		// D3D9 ALPHAREF for wheel/rubber cutout (0..255)
	int   matteThreshold;		// integer colour floor 0..255
	float glassOpacity, glassFresnel;
	float cabinLight;
	float cabinLift;		// matCol the lifted cabin tint lands on (1.0)
	float chromeTexDetail;		// 0..1 -> c43.x
	float chromeRoughMult;		// -> chrome gloss shaping
	bool  legacy;			// true = legacyFaithful (resolver inert)
	// Scaffold audit (docs/reports/vehicle-presets-mcla.md, vehicle-scaffold-impl.md):
	// bitmask of title-scaffold adjustments actually applied this resolve.
	// 0 = no scaffold body changed a field (preset-row only / legacy / non-title).
	// Per-title bits let [Veh] sc= prove which scaffold ran without changing
	// the resolver signature or the vehiclePipe call sites.
	unsigned int scaffoldFlags;
};

// ---- ONE resolver: style preset + config sliders -> VehParams ------------
// Pure read of live config; no hidden state, idempotent per callback.
void Veh_ResolveParams(VehParams &out);
// Preset table accessors
const VehStylePreset *Veh_StylePreset(int style);
const char *Veh_StyleName(int style);
int  Veh_StyleForPipe(int vehiclePipe);		// AUTO -> concrete style
const char *Veh_CostTierName(int tier);

// ---- Material classification (the ONE branch key) ------------------------
// texName     - material->texture->name ("" when untextured)
// surfType    - VehShaders_GetSurfaceType(texName) (name table, first match)
// matAlpha    - material->color.alpha (SA DFF byte; NEVER a branch key alone)
// paintMarker - VehShaders_ClassifyPaintMarker said P1/P2 carcols colour
// nodeName    - atomic frame node name (windscreen* = vanilla's glass rule)
VehMaterialClass Veh_MaterialClass(const char *texName, int surfType,
	int matAlpha, bool paintMarker, const char *nodeName);
const char *Veh_MaterialClassName(VehMaterialClass c);
// Chrome detection - ONE predicate for the frame-name promotion site.
// Full docs: docs/reports/vehicle-unification.md "Chrome detection".
bool Veh_ChromeAllowed(int surfType, const char *texName, bool paintMarker,
	bool cabinMesh, bool unpaintedBodyTrim, bool modulateColour);
bool Veh_ChromeName(const char *texName);	// "chrome" noun in the texture name

// ---- ONE receipt: [Veh] ---------------------------------------------------
// Change-gated + throttled (2 s tag "Veh", 96 lines/session). Legacy tokens
// [VehRefl] / [VehGlassRoute] / [VehInterior] / [VehPaint] / [CopPaint] are
// untouched - [Veh] is appended, not a replacement.
void Veh_Receipt(const VehParams &vp, const char *route, const char *cls,
	const char *texName, int chrome, int metal);

// ---- Title scaffolds (docs/reports/vehicle-presets-mcla.md, vehicle-scaffold-impl.md) ----
// Per-title hooks that adjust the resolved VehParams AFTER the preset row +
// user sliders. Dispatched from Veh_ResolveParams() via Veh_TitleScaffold().
// Rules:
//   * only mcla/gtaiv/gtav/gta6 (dispatcher no-ops for auto/ps2/xbox/vc/sa_classic/modern);
//   * never runs under legacyFaithful (Veh_ResolveParams gates it) -> legacy identity exact;
//   * MUST re-honour explicit user slider overrides (config value > 0 / chrome < 0);
//   * only writes VehParams fields consumed by the existing EnvPBR/VS contract;
//   * non-scalar / cross-file ports (envmap night cadence, HLSL lobe, dirt overlay,
//     main_config/menu) are NOT hacked here - reported as §9 snippets in the impl report.
// The preset row remains the documented base; scaffolds add fact-backed refinements.
void Veh_TitleScaffold(int style, VehParams &p);	// dispatcher (title styles only)
void Veh_Scaffold_MCLA(VehParams &p);
void Veh_Scaffold_GTAIV(VehParams &p);
void Veh_Scaffold_GTAV(VehParams &p);
void Veh_Scaffold_GTA6(VehParams &p);
// Per-title source-lead / TODO note (static string; report §4 correlation).
const char *Veh_ScaffoldNote(int style);
