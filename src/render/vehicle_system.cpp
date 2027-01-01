// vehicle_system.cpp - ONE vehicle resolver (docs/reports/vehicle-unification.md)
//
// Role contract: see vehicle_system.h. This file owns
//   * the title style preset table (ps2/xbox/vc/sa_classic/modern +
//     mcla/gtaiv/gtav/gta6 title looks - docs/reports/vehicle-presets-mcla.md),
//   * Veh_ResolveParams()  - style preset + config sliders -> VehParams,
//   * Veh_MaterialClass()  - the AUTHORITATIVE vehicle material class (one
//                            classifier; paint/glass/cabin/chrome/wheel/trim),
//   * Veh_ChromeAllowed()  - the one chrome promotion predicate (frame-name
//                            chrome must not turn paint/baked-diffuse meshes
//                            into mirrors),
//   * Veh_Receipt()        - the ONE [Veh] correlation receipt.
// No draw, no render-state write, no shader constant upload here.
#include "vehicle_system.h"
#include "diagnostics.h"
#include "brdfLibrary.h"	// SURFACE_CAR_* / strstri
#include "vehicle_glass.h"	// vehLegacyFaithful()

extern bool vehNameIsCabin(const char *n);	// vehicle_glass.cpp (one predicate)

// ===========================================================================
// 1. Style preset table ("looks from past titles") + cost tiers
// ---------------------------------------------------------------------------
// Gains are multipliers on the resolved values (1.0 = identity). MODERN is the
// identity row (layers = config->vehPBRLayers, every gain 1.0) so the shipped
// default reproduces the pre-resolver output bit-for-bit. Every other row is
// a documented delta, and its `layers` mask is also the PERFORMANCE tier: the
// shader decodes c46.x into 7 per-pixel layer gates (see VehiclePBR_Modern
// main()), and bits 4/6/7 also remove texture/BRDF work on the CPU side.
//
//   bit0 base(1) bit1 env(2) bit2 spec(4) bit3 rim(8) bit4 IBL(16)
//   bit5 sky(32) bit6 clearcoat(64) bit7 normalbuf(128)
// ===========================================================================
static const VehStylePreset kPresets[VEH_STYLE_COUNT] = {
	// AUTO is never consumed as-is (Veh_StyleForPipe resolves it); the row is a
	// copy of MODERN so a lookup can never read garbage.
	{ VEH_STYLE_AUTO, "auto", 0xFF, VEH_COST_TIER_MODERN,
	  1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.00f, 1.00f, 0.05f, 224.0f, 0.376f, 1.0f, 1.0f, 1.0f },
	// PS2 (GTA3/VC/SA PS2): vertex-lit + envmap bounce. Cheapest tier: base,
	// env, spec, sky only - no IBL, no clearcoat, no rim, no normal buffer.
	{ VEH_STYLE_PS2, "ps2", 0x27, VEH_COST_TIER_PS2,
	  0.75f, 0.60f, 0.50f, 0.85f, 0.0f, 0.0f, 0.80f, 0.30f, 0.05f, 224.0f, 0.376f, 0.0f, 0.0f, 1.0f },
	// Xbox: sharper direct-light spec + rim + clearcoat + IBL; lighter glass
	// fresnel. Mid tier.
	{ VEH_STYLE_XBOX, "xbox", 0x7F, VEH_COST_TIER_XBOX,
	  1.00f, 0.80f, 1.25f, 1.00f, 0.85f, 1.0f, 0.95f, 0.60f, 0.05f, 224.0f, 0.376f, 0.6f, 0.5f, 1.0f },
	// Vice City PC: heavy mirror env, no clearcoat/rim, glossier flatter chrome.
	{ VEH_STYLE_VC, "vc", 0x27, VEH_COST_TIER_VC,
	  1.25f, 1.15f, 0.80f, 0.95f, 0.0f, 0.0f, 0.90f, 0.85f, 0.05f, 224.0f, 0.376f, 0.25f, 0.0f, 0.85f },
	// San Andreas PC: original material response - moderate env, light
	// clearcoat + rim, half wet response, flat mirror chrome.
	{ VEH_STYLE_SA_CLASSIC, "sa_classic", 0x67, VEH_COST_TIER_SA,
	  0.85f, 1.00f, 0.75f, 0.90f, 0.35f, 0.35f, 1.00f, 0.45f, 0.05f, 224.0f, 0.376f, 0.5f, 0.0f, 1.0f },
	// MODERN (DEFAULT): combined best - PBR lighting + env reflections + IBL +
	// glass Fresnel + cabin fix + wheel clip + wet-night response + metal
	// albedo-texture chrome. All layers = config->vehPBRLayers (0xFF shipped).
	// INHERITANCE: modern is the superset identity row - it carries every
	// trait the four title rows below can express (mcla's texel chrome detail
	// and night wet response, gtaiv's restraint available by dialing down,
	// gtav's balanced clearcoat, gta6's strong clearcoat available by dialing
	// up) at gain 1.0; the title rows are documented deltas ON TOP of it.
	{ VEH_STYLE_MODERN, "modern", 0xFF, VEH_COST_TIER_MODERN,
	  1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.0f, 1.00f, 1.00f, 0.05f, 224.0f, 0.376f, 1.0f, 1.0f, 1.0f },
	// MCLA (Midnight Club: LA): dense chrome, high-gloss clearcoat, aggressive
	// spec, night-city reflections. Full layers (tier = modern cost class);
	// env/fresnel/spec/clearcoat all above identity, wet = full (night wet
	// streets), chrome detail full + tighter roughness (glossier chrome).
	// Sources: docs/plans/mcla-sa-definitive-edition-plan.md (primary spec),
	// docs/reports/mcla-drive-assets-inventory.md (ISO/xarchive leads),
	// docs/reports/vehicle-presets-mcla.md section "MCLA".
	{ VEH_STYLE_MCLA, "mcla", 0xFF, VEH_COST_TIER_MODERN,
	  1.35f, 1.25f, 1.40f, 1.10f, 1.30f, 1.10f, 1.05f, 1.20f, 0.05f, 224.0f, 0.376f, 1.0f, 1.0f, 0.80f },
	// GTA IV: muted/desaturated, low gloss, soft specular, grimy realism.
	// 0x67 (base+env+spec+sky+clearcoat; NO rim/IBL/normalbuf) = sa_classic
	// cost tier; env/spec/gloss/clearcoat/rim/wet all below identity, chrome
	// half-detail and rougher, matte demotion floor lowered (duller trim).
	// Sources: GTAIV.EFLC.FusionShaders gta_vehicle_paint*/chrome asm,
	// vehiclePipe.cpp frozen IV branch (:1758-1825), docs/GTA IV Mode.md.
	{ VEH_STYLE_GTAIV, "gtaiv", 0x67, VEH_COST_TIER_SA,
	  0.75f, 0.70f, 0.65f, 0.80f, 0.30f, 0.30f, 0.95f, 0.50f, 0.05f, 216.0f, 0.376f, 0.30f, 0.50f, 1.30f },
	// GTA V: balanced modern PBR, moderate clearcoat, clean reflections.
	// Full layers (RAGE parity report rage-source-vehicles.md: spec2 wide
	// lobe = our clearcoat at moderate gain, reflectivePower 0.45 ~ env 1.05).
	{ VEH_STYLE_GTAV, "gtav", 0xFF, VEH_COST_TIER_MODERN,
	  1.05f, 1.00f, 1.10f, 1.00f, 0.75f, 0.90f, 1.00f, 1.00f, 0.05f, 224.0f, 0.376f, 0.80f, 1.00f, 1.00f },
	// GTA VI - SPECULATIVE best-effort extrapolation (no GTA VI source/look
	// study exists in the tree: docs/plans/rockstar-parity-master-prompt.md:72
	// gap P4-1): warm/vibrant, strong clearcoat + env, filmic sheen.
	{ VEH_STYLE_GTA6, "gta6", 0xFF, VEH_COST_TIER_MODERN,
	  1.25f, 1.20f, 1.20f, 1.10f, 1.30f, 1.15f, 1.05f, 1.25f, 0.05f, 224.0f, 0.376f, 1.0f, 1.00f, 0.90f },
};

const VehStylePreset *Veh_StylePreset(int style)
{
	if(style < 0 || style >= VEH_STYLE_COUNT)
		style = VEH_STYLE_MODERN;
	return &kPresets[style];
}

const char *Veh_StyleName(int style)
{
	return Veh_StylePreset(style)->name;
}

const char *Veh_CostTierName(int tier)
{
	switch(tier){
	case VEH_COST_TIER_PS2:    return "ps2";
	case VEH_COST_TIER_XBOX:   return "xbox";
	case VEH_COST_TIER_VC:     return "vc";
	case VEH_COST_TIER_SA:     return "sa";
	case VEH_COST_TIER_MODERN: return "modern";
	default:                   return "modern";
	}
}

// AUTO = follow the active vehicle pipe so an existing INI keeps its look.
int Veh_StyleForPipe(int vehiclePipe)
{
	switch(vehiclePipe){
	case CAR_PS2:    return VEH_STYLE_PS2;
	case CAR_PC:     return VEH_STYLE_SA_CLASSIC;
	case CAR_XBOX:   return VEH_STYLE_XBOX;
	case CAR_SPEC:   return VEH_STYLE_SA_CLASSIC;
	case CAR_MOBILE: return VEH_STYLE_XBOX;
	case CAR_LCS:    return VEH_STYLE_PS2;
	case CAR_VCS:    return VEH_STYLE_VC;
	case CAR_ENV:    return VEH_STYLE_SA_CLASSIC;
	case CAR_NEO:    return VEH_STYLE_MODERN;
	case CAR_GTAIV:  return VEH_STYLE_MODERN;
	case CAR_MODERN:
	default:         return VEH_STYLE_MODERN;
	}
}

static float vehFiniteGain(float v, float fallback)
{
	if(!(v == v) || v < 0.0f || v > 8.0f)
		return fallback;
	return v;
}

// ===========================================================================
// 2. ONE resolver: style preset + config sliders -> VehParams
// ---------------------------------------------------------------------------
// Config fields appended for this system are zero-initialised: 0 means
// "inherit the style preset default", so an INI without these keys resolves
// to the MODERN identity row (bit-identical to the pre-resolver output).
// ===========================================================================
void Veh_ResolveParams(VehParams &out)
{
	memset(&out, 0, sizeof(out));
	const Config *c = config;
	int style = VEH_STYLE_MODERN;
	if(c){
		style = c->vehicleStyle;
		if(style <= VEH_STYLE_AUTO || style >= VEH_STYLE_COUNT)
			style = Veh_StyleForPipe((int)c->vehiclePipe);
	}
	const VehStylePreset *p = Veh_StylePreset(style);
	out.style = p->style;
	out.styleName = p->name;
	out.costTier = p->costTier;
	out.layers = (out.style == VEH_STYLE_MODERN && c) ? (int)c->vehPBRLayers : p->layers;
	out.envGain = p->envGain;
	out.fresnelGain = p->fresnelGain;
	out.specGain = p->specGain;
	out.glossGain = p->glossGain;
	out.clearcoatGain = p->clearcoatGain;
	out.rimGain = p->rimGain;
	out.glassOpacity = p->glassOpacity;
	out.glassFresnel = p->glassFresnel;
	out.cabinLight = p->cabinLight;
	out.cabinLift = 1.0f;
	out.matteThreshold = (int)p->matteThreshold;
	out.wheelClipRef = (int)(p->wheelClip * 255.0f + 0.5f);
	out.wetGain = p->wetGain;
	out.chromeTexDetail = p->chromeTexDetail;
	out.chromeRoughMult = p->chromeRoughMult;
	out.legacy = vehLegacyFaithful();
	if(c && !out.legacy){
		// --- user slider overrides (0 = inherit preset default) ------------
		if(c->vehGlassOpacity > 0.0f)
			out.glassOpacity = vehFiniteGain(c->vehGlassOpacity, out.glassOpacity);
		if(c->vehGlassFresnel > 0.0f)
			out.glassFresnel = vehFiniteGain(c->vehGlassFresnel, out.glassFresnel);
		if(c->vehCabinLight > 0.0f)
			out.cabinLight = vehFiniteGain(c->vehCabinLight, out.cabinLight);
		if(c->vehMatteThreshold > 0.0f){
			int t = (int)(c->vehMatteThreshold + 0.5f);
			out.matteThreshold = (t < 32) ? 32 : (t > 255 ? 255 : t);
		}
		if(c->vehWheelClipAlpha > 0.0f){
			float wc = vehFiniteGain(c->vehWheelClipAlpha, 0.376f);
			if(wc > 1.0f) wc = 1.0f;
			out.wheelClipRef = (int)(wc * 255.0f + 0.5f);
		}
		if(c->vehRimLight > 0.0f)
			out.rimGain = vehFiniteGain(c->vehRimLight, out.rimGain);
		if(c->vehPaintClearcoat > 0.0f)
			out.clearcoatGain = vehFiniteGain(c->vehPaintClearcoat, out.clearcoatGain);
		// chromeTextureDetail accepts an EXPLICIT 0: negative = flat mirror
		// chrome (legacy PS2 look), >0 = that value, 0 = inherit the preset.
		if(c->vehChromeTexDetail < 0.0f)
			out.chromeTexDetail = 0.0f;
		else if(c->vehChromeTexDetail > 0.0f)
			out.chromeTexDetail = (c->vehChromeTexDetail > 1.0f) ? 1.0f : c->vehChromeTexDetail;
		if(c->vehChromeRoughness > 0.0f)
			out.chromeRoughMult = vehFiniteGain(c->vehChromeRoughness, out.chromeRoughMult);
	}
	// Title scaffold hooks (docs/reports/vehicle-presets-mcla.md section 4):
	// compile-safe NO-OP stubs today, skipped under legacyFaithful so the
	// legacy identity contract stays exact for any future stub body too.
	if(!out.legacy)
		Veh_TitleScaffold(out.style, out);
	if(out.layers <= 0 && out.style == VEH_STYLE_MODERN)
		out.layers = 0xFF;
}

// ===========================================================================
// 3. Material class - the ONE authoritative branch key
// ---------------------------------------------------------------------------
// Order is the resolution priority; every rule is a PROPERTY of the material
// (texture name / surface class / paint marker / node name), never the raw
// material alpha byte alone. The alpha byte only survives as the glass
// fallback for names the table does not know (same rule as
// VehShaders_IsGlassTexture).
// ===========================================================================
VehMaterialClass Veh_MaterialClass(const char *texName, int surfType,
	int matAlpha, bool paintMarker, const char *nodeName)
{
	const bool windscreenNode = nodeName && _strnicmp(nodeName, "windscreen", 10) == 0;
	const bool cabin = !windscreenNode && vehNameIsCabin(texName);
	if(windscreenNode)
		return VEH_MAT_GLASS;
	if(cabin)
		return VEH_MAT_CABIN;
	if(paintMarker || vehNameIsPaintTexture(texName))
		return VEH_MAT_PAINT;
	if(surfType == SURFACE_CAR_HEADLIGHT || surfType == SURFACE_CAR_TAILLIGHT)
		return VEH_MAT_LIGHT;
	if(surfType == SURFACE_CAR_TIRE)
		return VEH_MAT_TIRE;
	if(VehShaders_IsGlassTexture(texName, matAlpha != 255, (unsigned char)matAlpha))
		return VEH_MAT_GLASS;
	if(surfType == SURFACE_CAR_CHROME || Veh_ChromeName(texName))
		return VEH_MAT_CHROME;
	if(surfType == SURFACE_CAR_WHEEL)
		return VEH_MAT_WHEEL;
	if(surfType == SURFACE_CAR_DIRT)
		return VEH_MAT_DIRT;
	if(surfType == SURFACE_CAR_MATTE)
		return VEH_MAT_MATTE;
	if(surfType == SURFACE_CAR_PLASTIC)
		return VEH_MAT_PLASTIC;
	if(surfType == SURFACE_CAR_BODY)
		return VEH_MAT_TRIM;	// body class without paint evidence (trim candidate)
	return VEH_MAT_OTHER;
}

const char *Veh_MaterialClassName(VehMaterialClass c)
{
	switch(c){
	case VEH_MAT_PAINT:   return "paint";
	case VEH_MAT_CHROME:  return "chrome";
	case VEH_MAT_GLASS:   return "glass";
	case VEH_MAT_LIGHT:   return "light";
	case VEH_MAT_TIRE:    return "tire";
	case VEH_MAT_WHEEL:   return "wheel";
	case VEH_MAT_CABIN:   return "cabin";
	case VEH_MAT_TRIM:    return "trim";
	case VEH_MAT_DIRT:    return "dirt";
	case VEH_MAT_DECAL:   return "decal";
	case VEH_MAT_MATTE:   return "matte";
	case VEH_MAT_PLASTIC: return "plastic";
	case VEH_MAT_OTHER:   return "other";
	default:              return "unknown";
	}
}

// ===========================================================================
// 4. Chrome detection (docs/reports/vehicle-unification.md "Chrome detection")
// ---------------------------------------------------------------------------
// What exists today (three independent detectors, consolidated here):
//   a. name table row "chrome" -> SURFACE_CAR_CHROME (brdfLibrary.h:654,
//      first-match-wins; texdb logs `classify 'chromepipe2_32hv' surfaceType
//      =161 (Car Chrome)`).  -> Veh_ChromeName below, authoritative.
//   b. frame-name keyword walk (veh_shaders.cpp chromeFrameKeywords:
//      chrome/bumper/trim/exhaust/grille/muffler/wing/spoiler, up to 16
//      parent frames) -> marks bit 3 on ALL materials of the atomic and
//      promotes the whole atomic to SURFACE_CAR_CHROME.
//   c. env-map shininess threshold (vehiclePipe.cpp chromeShiny, default 0).
// Defect (b) is the "randomly reflective" one: a frame name is an
// ORDINATION keyword, not a material property - a bumper/wing/trim atomic
// that also carries car paint, a livery decal, a cabin or glass mesh got the
// chrome mirror Row (metallic 1, F0 0.56, gloss 0.90, env*chromeEnvBoost)
// because of its parent frame's name. Veh_ChromeAllowed() is the one
// predicate the promotion site asks before it may assign CHROME.
// ===========================================================================
bool Veh_ChromeName(const char *texName)
{
	return texName && strstri(texName, "chrome") != NULL;
}

bool Veh_ChromeAllowed(int surfType, const char *texName, bool paintMarker,
	bool cabinMesh, bool unpaintedBodyTrim, bool modulateColour)
{
	(void)modulateColour;
	// Never chrome: cabin, carcols paint, paint-texture bodies.
	if(cabinMesh)
		return false;
	if(paintMarker)
		return false;
	if(vehNameIsPaintTexture(texName))
		return false;
	// A chrome NAME always wins, whatever the frame is called.
	if(Veh_ChromeName(texName))
		return true;
	switch(surfType){
	case SURFACE_CAR_CHROME:
		return true;
	case SURFACE_CAR_GLASS:
	case SURFACE_CAR_HEADLIGHT:
	case SURFACE_CAR_TAILLIGHT:
	case SURFACE_CAR_TIRE:
	case SURFACE_CAR_DIRT:
	case SURFACE_CAR_RUST:
	case SURFACE_CAR_LEATHER:
	case SURFACE_CAR_FABRIC:
	case SURFACE_CAR_CARBON:
	case SURFACE_CAR_WHEEL:
		return false;
	case SURFACE_CAR_BODY:
		// Frame-name chrome is only legitimate for the unpainted white TRIM
		// signature (the same test the unpaintedBodyTrim demotion uses): a
		// body panel with carcols colour / a modulate flag is PAINT.
		return unpaintedBodyTrim;
	default:
		return false;
	}
}

// ===========================================================================
// 5. ONE receipt: [Veh]
// ---------------------------------------------------------------------------
// Change-gated on quantized params + route/class/tex pointer, throttled to
// one line per 2 s (tag "Veh"), capped at 96 lines/session. Legacy tokens
// ([VehRefl], [VehGlassRoute], [VehInterior], [VehPaint], [CopPaint],
// [VehGlass2], [CopTrim], [VehBlack]) are untouched.
// ===========================================================================
void Veh_Receipt(const VehParams &vp, const char *route, const char *cls,
	const char *texName, int chrome, int metal)
{
	static unsigned int s_n = 0;
	static const char *s_route = NULL, *s_cls = NULL, *s_tex = NULL;
	static int s_chrome = -1, s_metal = -1;
	static int s_q[13];
	if(s_n >= 96u)
		return;
	const int q[13] = {
		vp.style, vp.layers,
		(int)(vp.envGain * 100.0f + 0.5f),
		(int)(vp.specGain * 100.0f + 0.5f),
		(int)(vp.glossGain * 100.0f + 0.5f),
		(int)(vp.clearcoatGain * 100.0f + 0.5f),
		(int)(vp.glassOpacity * 100.0f + 0.5f),
		(int)(vp.glassFresnel * 100.0f + 0.5f),
		(int)(vp.cabinLight * 1000.0f + 0.5f),
		vp.matteThreshold,
		vp.wheelClipRef,
		(int)(vp.rimGain * 100.0f + 0.5f),
		(int)vp.scaffoldFlags
	};
	bool changed = (route != s_route || cls != s_cls || texName != s_tex
		|| chrome != s_chrome || metal != s_metal);
	if(s_n == 0)
		changed = true;
	else
		for(int i = 0; i < 13 && !changed; i++)
			if(q[i] != s_q[i])
				changed = true;
	if(s_n > 0){
		if(!changed)
			return;
		if(!dbglog_throttle("Veh"))
			return;
	}
	s_n++;
	s_route = route; s_cls = cls; s_tex = texName;
	s_chrome = chrome; s_metal = metal;
	for(int i = 0; i < 13; i++)
		s_q[i] = q[i];
	dbglog("[Veh] style=%s(%s) tier=%d layers=0x%X route=%s class=%s tex='%s' mat=%s chrome=%d metal=%d "
	       "envGain=%.2f fresnelGain=%.2f specGain=%.2f glossGain=%.2f clearcoatGain=%.2f "
	       "glass=(op=%.2f fres=%.2f) cabinLight=%.3f matteThr=%d wheelClip=%d rimGain=%.2f wetGain=%.2f "
	       "chrome=(detail=%.2f rough=%.2f) legacy=%d sc=0x%X n=%u/96",
	       vp.styleName ? vp.styleName : "?", Veh_CostTierName(vp.costTier),
	       vp.costTier, (unsigned)vp.layers,
	       route ? route : "?", cls ? cls : "?", texName ? texName : "",
	       (metal ? "chrome" : "non-metal"), chrome, metal,
	       vp.envGain, vp.fresnelGain, vp.specGain, vp.glossGain, vp.clearcoatGain,
	       vp.glassOpacity, vp.glassFresnel, vp.cabinLight, vp.matteThreshold,
	       vp.wheelClipRef, vp.rimGain, vp.wetGain,
	       vp.chromeTexDetail, vp.chromeRoughMult,
	       vp.legacy ? 1 : 0, vp.scaffoldFlags, s_n);
}

// ===========================================================================
// 6. Title scaffolds (docs/reports/vehicle-presets-mcla.md, vehicle-scaffold-impl.md)
// ---------------------------------------------------------------------------
// Per title: (a) SOURCED facts (file:line), (b) params wired through kPresets[]
// (section 1) as the documented base, (c) scaffold body = fact-backed, slider-
// respecting refinements that are expressible through VehParams today, plus
// (d) TODOs for deeper ports that need other files (envmap/HLSL/vehiclePipe/
// main_config/menu) - reported as §9 snippets in vehicle-scaffold-impl.md.
//
// Rules enforced by every body:
//   - only runs for mcla/gtaiv/gtav/gta6 (dispatcher) and never under
//     legacyFaithful (Veh_ResolveParams gates) -> legacy identity exact;
//   - MUST honour explicit user slider overrides: config field > 0 means the
//     user owns that knob (chromeTexDetail: != 0, because < 0 means "force
//     flat mirror" which is also an explicit user choice);
//   - only mutates VehParams fields the EnvPBR callback / VehiclePBR_Modern
//     already consume (no new registers, no side effects);
//   - sets p.scaffoldFlags bits so [Veh] sc= proves what ran.
//
// MCLA follows the structure of its primary spec
// docs/plans/mcla-sa-definitive-edition-plan.md (evidence labels
// [V]/[D]/[R]/[O]/[INF]/[OPEN] reused below).
// ===========================================================================

enum VehScaffoldFlag : unsigned int {
	VEH_SCF_MCLA_CHROME   = 1u << 0,  // dense/polished chrome (detail/roughness)
	VEH_SCF_MCLA_ENV      = 1u << 1,  // night-city reflection / env response
	VEH_SCF_MCLA_GLASS    = 1u << 2,  // night glass reflection
	VEH_SCF_MCLA_WET      = 1u << 3,  // wet-street response floor
	VEH_SCF_IV_GRIME      = 1u << 8,  // grimy chrome (rough/detail)
	VEH_SCF_IV_MUTED      = 1u << 9,  // muted env/spec/gloss
	VEH_SCF_IV_COAT       = 1u << 10, // restrained clearcoat/rim
	VEH_SCF_IV_TRIM       = 1u << 11, // duller trim/matte floor
	VEH_SCF_IV_WET        = 1u << 12, // restrained wet response
	VEH_SCF_V_BALANCED    = 1u << 16, // RAGE-balanced env/spec
	VEH_SCF_V_CLEARCOAT   = 1u << 17, // RAGE spec2 clearcoat band
	VEH_SCF_V_WET         = 1u << 18, // RAGE wet/dirt restraint
};

void Veh_TitleScaffold(int style, VehParams &p)
{
	switch(style){
	case VEH_STYLE_MCLA:  Veh_Scaffold_MCLA(p);  break;
	case VEH_STYLE_GTAIV: Veh_Scaffold_GTAIV(p); break;
	case VEH_STYLE_GTAV:  Veh_Scaffold_GTAV(p);  break;
	case VEH_STYLE_GTA6:  Veh_Scaffold_GTA6(p);  break;
	default: break;	// auto/ps2/xbox/vc/sa_classic/modern: no scaffold
	}
}

// --- MCLA (Midnight Club: LA) ---------------------------------------------
// (a) SOURCED [R]/[V]:
//   * Primary spec: docs/plans/mcla-sa-definitive-edition-plan.md - clean-room
//     rules (§4, §14 D1: no LARecomp/CodeX code, BYO-copy assets only),
//     asset ladder §7, race/world TU list §8.1. UI branding ban §2 pillar 4
//     (drawn copy never says MCLA/Midnight Club) applies to the menu LABEL,
//     not this internal INI value.
//   * docs/reports/mcla-drive-assets-inventory.md:52 - MCLA ISO
//     xarchive_cache.rpf holds a `shaders` dir (423 named entries) + `tune`
//     (4953) + `tune/vehicle/*` (wheel_models.list, vinyl_shapes.list,
//     OpponentVinylList.list) :61; `resources/vehicle/vp_*|va_*` 107+ model
//     dirs :61; RPF3/RSC5 format notes :44-47 (BYO-local, never committed).
//   * docs/reports/rusty-mcla-scaffold-analysis.md:41 - MCLA's own shader
//     set includes a dedicated **night road** shader (mcla-shaders translates
//     sky/road/night road/ocean/cloud microcode) - the night-city look is a
//     first-class MCLA surface, GPL-3.0-only repo, FACTS ONLY.
//   * github.com/mzzvxm/LARecomp [R §1.1] (GPL-3.0-only, reference
//     architecture only) + github.com/Foxyyy/CodeX.Games.MCLA (no LICENSE =
//     all-rights-reserved, format facts only).
// (b) WIRED TODAY (kPresets[VEH_STYLE_MCLA] base + this scaffold):
//   env 1.40 / fresnel 1.25 / spec 1.40 / gloss 1.10 / clearcoat 1.30 /
//   rim 1.10, glass 1.05 / 1.25, wet 1.00 (night wet streets), chrome detail
//   1.00 + rough x0.80 (dense polished chrome), layers 0xFF.
// (c) DEEPER PORTS (need other files -> report §9, not hacked here):
//   TODO(mcla-1): night-city reflection weighting - env capture/cadence in
//     envmap.cpp (night neon gain beyond scalar wetGain/envGain).
//   TODO(mcla-2): wet-road clearcoat interplay - VehiclePBR_Modern main()
//     currently uses wetGain only for c20.z; needs HLSL wet-lobe shaping.
//   TODO(mcla-3): vinyl/livery-aware chrome coverage (MCLA vinyls.list ->
//     per-decal chrome suppression); needs vehiclePipe/Veh_ChromeAllowed.
void Veh_Scaffold_MCLA(VehParams &p)
{
	// Fact-backed scalar refinements expressible through existing VehParams.
	// "Dense polished chrome + strong night-city reflections + wet streets"
	// (plan + night-road shader fact). No HLSL/envmap/vehiclePipe edits.
	const Config *c = config;
	unsigned int f = 0;
	const bool userChromeDetail = c && (c->vehChromeTexDetail != 0.0f); // <0 or >0 = explicit
	const bool userChromeRough  = c && (c->vehChromeRoughness > 0.0f);
	const bool userGlassFresnel = c && (c->vehGlassFresnel > 0.0f);

	// Dense polished chrome: keep texel-driven metal detail high and roughness
	// tight (night-road/chrome reads as bright polished metal, not matte).
	if(!userChromeDetail && p.chromeTexDetail < 0.90f){
		p.chromeTexDetail = 0.90f; f |= VEH_SCF_MCLA_CHROME;
	}
	if(!userChromeRough && p.chromeRoughMult > 0.85f){
		p.chromeRoughMult = 0.85f; f |= VEH_SCF_MCLA_CHROME;
	}

	// Strong night-city reflections (scalar proxy for mcla-1): raise env
	// response above preset baseline. envGain has no direct user slider;
	// vehEnvIntensity (existing) still multiplies in vehiclePipe, so this
	// stacks as intended and remains user-tunable.
	if(p.envGain < 1.40f){
		p.envGain = 1.40f; f |= VEH_SCF_MCLA_ENV;
	}
	// Keep aggressive spec/gloss coupling for night sparkle.
	if(p.specGain < 1.35f){ p.specGain = 1.35f; f |= VEH_SCF_MCLA_ENV; }
	if(p.glossGain < 1.10f){ p.glossGain = 1.10f; f |= VEH_SCF_MCLA_ENV; }

	// Glass: stronger night reflection read (glass shader uses c23.z * gain).
	if(!userGlassFresnel && p.glassFresnel < 1.25f){
		p.glassFresnel = 1.25f; f |= VEH_SCF_MCLA_GLASS;
	}

	// Wet streets: keep full wet response when wet roads are enabled by config
	// (vehiclePipe gates on vehWetEnv > 0 then multiplies by vp.wetGain).
	if(p.wetGain < 1.0f){ p.wetGain = 1.0f; f |= VEH_SCF_MCLA_WET; }

	p.scaffoldFlags |= f;
}

// --- GTA IV ----------------------------------------------------------------
// (a) SOURCED:
//   * E:\SDKs\GTAIV.EFLC.FusionShaders\win32_30_nv8\gta_vehicle_paint1..3,
//     gta_vehicle_chrome, gta_vehicle_rubber, gta_vehicle_interior* (decompiled
//     IV PS/VS asm, 206 shader dirs) - the IV material vocabulary.
//   * Our frozen IV branch: vehiclePipe.cpp:1758-1776 (`out = 2*diff*lit*matCol`)
//     and :1781-1825 (matCol halved) - documented in
//     docs/reports/vehicle-unification.md and docs/GTA IV Mode.md.
//   * docs/reports/vehicle-reflections-iv-fix.md (CAR_GTAIV -> EnvPBR dispatch,
//     vehiclePipe.cpp:4830,4839,4843).
//   * E:\SDKs\LibertyRecomp-main (GTA IV recomp) - postfx reference only
//     (docs/plans/2026-09-10-libertyrecomp-postfx-port.md:6).
// (b) WIRED TODAY (kPresets[VEH_STYLE_GTAIV] base + this scaffold):
//   env 0.70 / fresnel 0.65 / spec 0.60 / gloss 0.75 / clearcoat 0.28 /
//   rim 0.25, glass 0.95 / 0.45, wet 0.25, chrome detail 0.40 + rough x1.35
//   (grimy dull chrome), matte floor 216, layers 0x67 (no rim/IBL/normalbuf)
//   = sa cost tier.
// (c) DEEPER PORTS (need other files -> report §9, not hacked here):
//   TODO(iv-1): handling-dirt material response (IV grimy per-part spec kill;
//     RAGE equivalent vehicle_common.fxh:3276-3310) - needs dirt overlay stage
//     in shader/vehiclePipe, not a scalar.
//   TODO(iv-2): blur-era reflection softness (IV low-gloss env blur; needs
//     gloss->env-mip link from rage-source-vehicles.md adoption #1).
//   TODO(iv-3): frame-chrome suppression for grime (baked grime should not
//     mirror) - needs Veh_ChromeAllowed/vehiclePipe gate; snippet in report §9.
void Veh_Scaffold_GTAIV(VehParams &p)
{
	// Fact-backed scalar refinements: "muted/desaturated, low gloss, soft
	// specular, grimy realism" (FusionShaders IV material vocabulary + frozen
	// IV branch docs). No shader/vehiclePipe/main_config edits.
	const Config *c = config;
	unsigned int f = 0;
	const bool userChromeDetail = c && (c->vehChromeTexDetail != 0.0f);
	const bool userChromeRough  = c && (c->vehChromeRoughness > 0.0f);
	const bool userClearcoat    = c && (c->vehPaintClearcoat > 0.0f);
	const bool userRim          = c && (c->vehRimLight > 0.0f);
	const bool userMatte        = c && (c->vehMatteThreshold > 0.0f);
	const bool userGlassFresnel = c && (c->vehGlassFresnel > 0.0f);

	// Grimy chrome: low texel detail, rougher surface (IV chrome is utilitarian,
	// not show-car mirror). FusionShaders gta_vehicle_chrome is the anchor.
	if(!userChromeDetail && p.chromeTexDetail > 0.40f){
		p.chromeTexDetail = 0.40f; f |= VEH_SCF_IV_GRIME;
	}
	if(!userChromeRough && p.chromeRoughMult < 1.35f){
		p.chromeRoughMult = 1.35f; f |= VEH_SCF_IV_GRIME;
	}

	// Muted reflections/spec: IV frozen branch is flatter/darker than modern
	// (vehiclePipe.cpp:1758-1825 -> 2*diff*lit*matCol, matCol halved).
	if(p.envGain > 0.70f){ p.envGain = 0.70f; f |= VEH_SCF_IV_MUTED; }
	if(p.fresnelGain > 0.65f){ p.fresnelGain = 0.65f; f |= VEH_SCF_IV_MUTED; }
	if(p.specGain > 0.60f){ p.specGain = 0.60f; f |= VEH_SCF_IV_MUTED; }
	if(p.glossGain > 0.75f){ p.glossGain = 0.75f; f |= VEH_SCF_IV_MUTED; }

	// Restrained clearcoat/rim (IV paint reads flatter; layers already drop rim/IBL).
	if(!userClearcoat && p.clearcoatGain > 0.28f){
		p.clearcoatGain = 0.28f; f |= VEH_SCF_IV_COAT;
	}
	if(!userRim && p.rimGain > 0.25f){
		p.rimGain = 0.25f; f |= VEH_SCF_IV_COAT;
	}

	// Duller trim/plastic floor (grimy realism). Keep user matte threshold if set.
	if(!userMatte && p.matteThreshold > 216){
		p.matteThreshold = 216; f |= VEH_SCF_IV_TRIM;
	}

	// Restrained glass reflection + wet response (grimy, not glossy showcase).
	if(!userGlassFresnel && p.glassFresnel > 0.45f){
		p.glassFresnel = 0.45f; f |= VEH_SCF_IV_GRIME;
	}
	if(p.wetGain > 0.25f){ p.wetGain = 0.25f; f |= VEH_SCF_IV_WET; }

	p.scaffoldFlags |= f;
}

// --- GTA V -----------------------------------------------------------------
// (a) SOURCED:
//   * E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\
//     shader_source\Vehicles\ - 57 files (vehicle_paint1..9, vehicle_common).
//     Verified anchors (docs/reports/rage-source-vehicles.md, [V-V]):
//     reflectivePower default 0.45 (vehicle_common.fxh:939-947, spot-checked
//     on disk), spec defaults specularIntensityMult 0.15 / falloff 180
//     (vehicle_common.fxh:815-835), second broad spec lobe exp=15 int=0.75
//     (:3826-3869) = the RAGE "clearcoat", fresnel F0=0.03
//     (common.fxh:2452), dirt/wetness layer (:3276-3310).
//   * Full term mapping + adoption top-10: docs/reports/rage-source-vehicles.md.
// (b) WIRED TODAY (kPresets[VEH_STYLE_GTAV] base + this scaffold):
//   env 1.05 / fresnel 1.00 / spec 1.00 / gloss 1.00 / clearcoat 0.75
//   (RAGE spec2 intensity) / rim 0.90, glass 1.00 / 1.00, wet 0.80,
//   chrome detail 1.00, layers 0xFF.
// (c) DEEPER PORTS (need other files -> report §9, not hacked here):
//   TODO(v-1): gloss-driven env mip blur (adoption #1) - the one change that
//     makes c22.x govern both GGX lobe and reflection sharpness (needs envmap mip).
//   TODO(v-2): wide second specular lobe (adoption #7) beyond our clearcoat
//     (needs VehiclePBR_Modern.hlsl lobe; pairs with RAGE spec2 anchor).
//   TODO(v-3): dirt layer with specular kill (adoption #3) - needs dirt overlay
//     stage (also feeds iv-1); RAGE dirt/wetness vehicle_common.fxh:3276-3310.
void Veh_Scaffold_GTAV(VehParams &p)
{
	// Fact-backed scalar refinements: "balanced modern PBR, moderate clearcoat,
	// clean reflections" (RAGE anchors only). No HLSL/envmap/vehiclePipe edits.
	const Config *c = config;
	unsigned int f = 0;
	const bool userClearcoat    = c && (c->vehPaintClearcoat > 0.0f);
	const bool userRim          = c && (c->vehRimLight > 0.0f);
	const bool userChromeDetail = c && (c->vehChromeTexDetail != 0.0f);
	const bool userChromeRough  = c && (c->vehChromeRoughness > 0.0f);

	// RAGE reflectivePower default 0.45 (vehicle_common.fxh:939-947) = moderate
	// reflection response; keep env/fresnel in balanced band (not MCLA-strong).
	if(p.envGain > 1.10f){ p.envGain = 1.10f; f |= VEH_SCF_V_BALANCED; }
	if(p.fresnelGain > 1.00f){ p.fresnelGain = 1.00f; f |= VEH_SCF_V_BALANCED; }
	// RAGE spec defaults: specularIntensityMult 0.15 / falloff 180 (815-835)
	// -> restrained direct spec; keep our gain near balanced identity.
	if(p.specGain > 1.10f){ p.specGain = 1.10f; f |= VEH_SCF_V_BALANCED; }
	if(p.glossGain > 1.05f){ p.glossGain = 1.05f; f |= VEH_SCF_V_BALANCED; }

	// RAGE second spec lobe: spec2Factor 15.0, spec2Intensity 0.75 (3826-3869)
	// = moderate clearcoat/wide-lobe intent. Anchor clearcoat to 0.75 when the
	// user has not explicitly set vehPaintClearcoat.
	if(!userClearcoat){
		if(p.clearcoatGain > 0.85f || p.clearcoatGain < 0.65f){
			p.clearcoatGain = 0.75f; f |= VEH_SCF_V_CLEARCOAT;
		}
	}
	if(!userRim && p.rimGain > 0.95f){ p.rimGain = 0.90f; f |= VEH_SCF_V_CLEARCOAT; }

	// RAGE dirt/wetness layer exists (3276-3310) but our port is scalar-only;
	// keep wet response moderate (not dry, not MCLA showcase).
	if(p.wetGain > 0.85f){ p.wetGain = 0.80f; f |= VEH_SCF_V_WET; }
	if(p.wetGain < 0.60f){ p.wetGain = 0.80f; f |= VEH_SCF_V_WET; }

	// Clean chrome (RAGE has no grime-by-default chrome scalar): keep detail on,
	// roughness near identity when not overridden.
	if(!userChromeDetail && p.chromeTexDetail < 0.90f){
		p.chromeTexDetail = 1.0f; f |= VEH_SCF_V_BALANCED;
	}
	if(!userChromeRough && p.chromeRoughMult > 1.10f){
		p.chromeRoughMult = 1.0f; f |= VEH_SCF_V_BALANCED;
	}

	p.scaffoldFlags |= f;
}

// --- GTA VI (SPECULATIVE) --------------------------------------------------
// (a) SOURCED: NONE - [INF] extrapolation only. No GTA VI source, screenshot
//   study or vehicle look plan exists in the tree
//   (docs/plans/rockstar-parity-master-prompt.md:72 - "Honest boundary",
//   gap P4-1). Closest in-tree flavour source: the GTA VI-bundle menu Style
//   Spec v1 (docs/plans/gta6-look-menu-rearrangement-plan.md) = warm/sunset
//   palette direction for UI only. Vehicle numbers below are best-effort.
// (b) WIRED TODAY (kPresets[VEH_STYLE_GTA6]): env 1.25 / fresnel 1.20 /
//   spec 1.20 / gloss 1.10 / clearcoat 1.30 (strong) / rim 1.15,
//   glass 1.05/1.25 (filmic sheen), wet 1.00, chrome rough x0.90,
//   layers 0xFF.
// (c) DEEPER PORTS (need other files -> report §9, not hacked here):
//   TODO(vi-1): author a real GTA VI vehicle look study first (gap P4-1) and
//     re-derive every gain from it - the row is explicitly best-effort until
//     then.
//   TODO(vi-2): warm/vibrant grade tie-in (VI colour grade on vehicles would
//     live in the colour-filter/PostFX chain, not VehParams).
void Veh_Scaffold_GTA6(VehParams &p)
{
	// SPECULATIVE / no source: intentionally no parameter mutation.
	// The preset row carries the best-effort extrapolation; this scaffold
	// exists as the documented hook for a future evidence-backed pass (vi-1).
	(void)p;
}

const char *Veh_ScaffoldNote(int style)
{
	switch(style){
	case VEH_STYLE_MCLA:  return "MCLA: night-city/wet reflections + vinyl-aware chrome (mcla-sa-definitive-edition-plan.md; mcla-drive-assets-inventory.md:52,61)";
	case VEH_STYLE_GTAIV: return "GTAIV: handling-dirt + blur-era env softness (FusionShaders gta_vehicle_paint*/chrome; vehiclePipe.cpp:1758-1825)";
	case VEH_STYLE_GTAV:  return "GTAV: gloss->env mip, wide 2nd spec lobe, dirt layer (GTAV Source Vehicles/; rage-source-vehicles.md adoptions #1,#3,#7)";
	case VEH_STYLE_GTA6:  return "GTA6: SPECULATIVE - author look study first (rockstar-parity-master-prompt.md:72 gap P4-1)";
	default:              return "no scaffold (identity/preset-row only)";
	}
}
