// ---------------------------------------------------------------------------
// shadow_system.h - ONE shadow resolver, past-title presets, cost tiers.
//
// Mirror of the vehicle-unification pattern (docs/reports/vehicle-unification.md
// section 2): a pure read of Config (shadowStyle + the existing shadow levers)
// into a ShadowStack the shadow facade applies. Design + preset table:
// docs/reports/shadow-system-mcla-rage.md section 3.
//
// Doctrine:
//   * PURE: no D3D, no device, no hidden state; idempotent; called from
//     Shadows_ConfigureFromIni (shadows.cpp) and available to the menu later.
//   * DEFAULT-OFF: shadowStyle absent/0 (auto) resolves to a report-only stack
//     that mirrors today's levers exactly - the resolver never turns a
//     technique ON unless the INI explicitly asks for style >= 2 or the
//     existing keys already did (shadowMode=3 / sunShadowEnable=1).
//   * legacyFaithful floor: with legacyFaithful=1 the stack is always the
//     LEGACY row (byte-identical legacy path; no new technique may activate).
//   * POD only, render thread only. Receipts funnel through
//     Shadows_Receiptf (shadows.h section "receipts" - single writer).
// ---------------------------------------------------------------------------
#pragma once

// Style presets. Ordered so a style >= SHADOW_STYLE_MODERN means "the modern
// best-of stack, title-flavoured"; AUTO never activates anything by itself.
enum ShadowStyle
{
	SHADOW_STYLE_AUTO   = 0,  // report-only: mirror the existing levers
	SHADOW_STYLE_LEGACY = 1,  // byte-identical legacy floor
	SHADOW_STYLE_MODERN = 2,  // contract + sun map + bias model + decal fade
	SHADOW_STYLE_MCLA   = 3,  // modern + RAGE paraboloid/cluster intent (section 4)
	SHADOW_STYLE_GTAIV  = 4,  // modern + IV 4-cascade atlas intent (single cascade shipped)
	SHADOW_STYLE_GTAV   = 5   // modern + V PCSS/soft-filter intent (wider PCF tier)
};

// Cost tiers (look <-> GPU cost), same idea as VehCostTier.
enum ShadowCostTier
{
	SHADOW_TIER_LEGACY   = 0,  // game passes untouched + legacy patches
	SHADOW_TIER_CONTRACT = 1,  // + three-layer state contract on shadow passes
	SHADOW_TIER_MAP      = 2,  // + single-cascade sun shadow map (sunShadow.cpp)
	SHADOW_TIER_CSM      = 3   // + multi-cascade atlas (NOT shipped: see report 2)
};

// Resolved composition. POD; all technique flags are intents - the facade
// (shadows.cpp) is what applies them.
struct ShadowStack
{
	int         style;            // ShadowStyle (resolved; never AUTO on output)
	const char *styleName;        // "auto"/"legacy"/"modern"/"mcla"/"gtaiv"/"gtav"
	int         explicitStyle;    // 1 when config->shadowStyle >= 1 (INI asked)
	int         legacy;           // 1 = byte-identical legacy floor in force
	int         costTier;         // ShadowCostTier
	int         useContract;      // three-layer state contract on shadow passes
	int         useSunMap;        // single-cascade sun map scaffold (sunShadow.cpp)
	int         sunCascades;      // 0/1 shipped; 2+ = TODO CSM atlas (report 2)
	int         pcfQuality;       // 0=shipped 4-tap, 2=soft/wide (gtav tier)
	int         useBiasModel;     // runtime slope/depth bias model (shadow-bias-model.md)
	int         decalFade;        // V-model distance/edge fade on stored decals
	int         useStencilVolume; // engine stencil volumes (peds/vehicles) kept
	int         clusterShadowTier;// 0/1/2 per cluster/forward-plus light (report 4)
	// Shadow darkness scale against the vanilla cast-shadow law (exe 0x711642
	// `a = crgba * m_nShadowStrength >> 8`, plus AffectColourWithLighting's DN
	// multiplier). 1.000 = vanilla-equivalent and PINNED for every style row
	// (docs/reports/shadow-shading-parity.md): a style row may widen the PCF
	// filter (softness) but must never darken or lighten the shadow. Kept as a
	// field so the pin is visible in [ShadowSys]/[ShadowParity] instead of
	// being an unwritten assumption; sunShadow.cpp consumes it.
	float       alphaScale;
};

// ONE resolver: pure read of `c` (or the global config when NULL) -> out.
// Never writes anything back; the caller applies the stack.
void ShadowSys_Resolve(ShadowStack *out, const struct Config *c);

// Row names for receipts/menu (static storage).
const char *ShadowSys_StyleName(int style);
const char *ShadowSys_TierName(int tier);

// ONE receipt, change-gated + throttled: `[ShadowSys] ...`.
// route = "ini" / "menu" / "preset".
void ShadowSys_Receipt(const ShadowStack *s, const char *route);

// Vanilla-parity proof, throttled + bounded: `[ShadowParity] ...`.
// Carries the pinned shadow alpha, the exe's own composite alpha for the
// vanilla CRGBA seed (0x32) against the live timecycle strength, the decal
// z-offset/bias state and the direct-light pin mode, so one line proves the
// default profile still matches the executable. route = "ini" / "menu".
void ShadowSys_ParityReceipt(const ShadowStack *s, const char *route);
