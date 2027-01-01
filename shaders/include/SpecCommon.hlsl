// SpecCommon.hlsl - Universal DIRECT-SPECULAR lobe set (ps_3_0).
// Single source of truth for the GGX/Fresnel/visibility products shared by the
// vehicle PBR entry (shaders/ps/VehiclePBR_Modern.hlsl [main]) and the building
// PBR entry (shaders/ps/BuildingPBRPS.hlsl [main_building]), and the migration
// target for every other spec user (Rubber_Vehicle, CarPaint_Reflections,
// Glass_Vehicle, SkinSSS - see docs/reports/universal-specular.md phase 3).
//
// WHY THIS FILE EXISTS (docs/reports/universal-specular.md):
// The GGX PRIMITIVES (D_GGX / V_SmithCorrelated / F_Schlick / F_SchlickLH)
// were already universal in microfacet.hlsli, but the LOBE PRODUCTS
// (D*F*V with the per-entry Fresnel choice) and the scene-lighting envelope
// (specEnvScale - the spec washout fix) lived as local helpers inside
// VehiclePBR_Modern.hlsl, so consumers outside that file re-derived their own
// math and the washout fix never reached the building entry. This file hosts
// the products + envelope so both pipelines literally call the same code.
// (After the building/vehicle split the two consumers are two files -
// VehiclePBR_Modern.hlsl and BuildingPBRPS.hlsl - and this include is the
// only spec code they share.)
// ALSO HOSTS: HeadroomAdd - the shared harmonic headroom law (yellow
// zero-tolerance invariant, docs/reports/final-fixes-approval.md 5c Y-D),
// so any composite path in either pipeline inherits the no-clip guarantee
// by including this file.
//
// CONTRACT:
//   - PURE functions: no registers, no samplers, no globals. Including this
//     file changes no constant/sampler layout, and FXC drops unused functions,
//     so an entry that never calls them compiles byte-identically to one that
//     does not include the file at all (same rule as PBR_Common.hlsl).
//   - Math moved VERBATIM from VehiclePBR_Modern.hlsl (phase 1 of the parity
//     port): same operand order, same literals, same guards - proven by
//     SHA-256 of all 7 entry CSOs before/after the move (report section 6 R1).
//     Unchanged by the building/vehicle split (all 7 pre-split CSOs are
//     byte-identical after it - report "Building/vehicle separation").
//   - Differences between pipelines are PARAMETERS (SpecMaterial struct,
//     explicit clearcoat sigma), never forks of the product expression.
//
// sigma CONVENTION (glTF KHR_materials_pbrSpecularGlossiness): callers pass
// sigma = 1 - glossiness; D_GGX / V_SmithCorrelated square it internally to
// alpha = sigma^2.

#ifndef SPEC_COMMON_INCLUDED
#define SPEC_COMMON_INCLUDED

#include "microfacet.hlsli"   // D_GGX / V_SmithCorrelated / F_Schlick / F_SchlickLH

// ---- Material parameter block ----
// Carries the per-material inputs of the lobe set; per-lobe constants that a
// single entry varies per call site (clearcoat sigma: 0.25 sun/6-light,
// 0.05 cluster) stay explicit arguments instead of struct fields.
struct SpecMaterial {
    float3 F0;    // normal-incidence reflectance, chrome floor ALREADY applied
                  // (see SpecMetalF0); dielectric ~0.04, metal up to ~0.70
    float  sigma; // 1 - glossiness; D/V square it -> alpha = sigma^2
    float  cc;    // clearcoat weight, 0 = no clearcoat contribution
                  // (vehicle: lerp(0.6, c44.x, metallic) * layer bit;
                  //  building: saturate(c22_3) - the previously-dead upload)
};

// ---- THE universal direct lobe: D * F * V (no NdotL, no light colour) ----
// Callers apply x NdotL x lightC in their own association order so each call
// site's float arithmetic stays bit-identical to its pre-port body.
// Fresnel is F_SchlickLH (LdotH, F90 micro-occlusion): for F0 >= 0.0201 the
// f90 term saturates to exactly 1 and lerp(F0, 1, p) == F0 + (1 - F0) * p,
// i.e. bit-identical to plain Schlick - so this is a drop-in for the building
// entry's old SpecGGX_F on every brdfLibrary row except sub-0.02 tinted F0
// (max delta 0.001, report section 3 D1).
float3 SpecLobe(SpecMaterial m, float NdotH, float NdotV, float NdotL, float LdotH)
{
    return D_GGX(NdotH, m.sigma) * F_SchlickLH(LdotH, m.F0) * V_SmithCorrelated(NdotV, NdotL, m.sigma);
}

// ---- Legacy plain-Schlick variant (building pre-parity) ----
// Kept for A/B rollback during the phase-2 window; no call site remains once
// main_building has been ported (both VehiclePBR_Modern and BuildingPBRPS
// include it, neither calls it -> dropped by FXC).
float3 SpecGGX_F(float NdotH, float NdotV, float NdotL, float LdotH, float3 F0, float sigma)
{
    return D_GGX(NdotH, sigma) * F_Schlick(LdotH, F0) * V_SmithCorrelated(NdotV, NdotL, sigma);
}

// ---- Clearcoat lobe: white dielectric F0 = 0.04 on top of the base lobe ----
// sigma explicit per call site (0.25 sun/6-light, 0.05 cluster - the vehicle
// values; building port uses the same two). Weight (SpecMaterial.cc and/or the
// layer bit) is applied by the CALLER, verbatim from the original sites.
float3 ClearcoatSpec(float NdotH, float NdotV, float NdotL, float LdotH, float sigma)
{
    return D_GGX(NdotH, sigma) * F_SchlickLH(LdotH, float3(0.04, 0.04, 0.04)) * V_SmithCorrelated(NdotV, NdotL, sigma);
}

// ---- Chrome / metal albedo -> F0 floor (vehicle :611, moved verbatim) ----
// The metal's F0 is its own texel colour (albedo -> specular) so chrome lobes
// carry texture detail; the 0.45 floor keeps dark baked texels metallic
// instead of collapsing to "wet plastic". Identity at metalW == 0, so
// consumers without a metal concept (building) pass metalW = 0.
float3 SpecMetalF0(float3 F0, float3 texelRGB, float metalW)
{
    return lerp(F0, F0 * max(texelRGB, float3(0.45, 0.45, 0.45)), metalW);
}

// ---- THE harmonic headroom law: the yellow zero-tolerance invariant (Y-D) ----
// Single source of truth for "no additive colour accumulation may clip past
// 1.0" (docs/reports/final-fixes-approval.md section 5c, row Y-D). Every
// composite path passes its additive terms through this ONE function, so
// clipping is impossible BY CONSTRUCTION rather than capped - a future path
// (vehicle twin main() composite, glass additions, new effects) inherits the
// law just by including this file and calling HeadroomAdd, with no bridge and
// no per-path re-derivation.
//   head    = 1 - base            (per channel)
//   addUsed = min(add, head*head / max(add, 1e-7))
// While add FITS the headroom, min() picks `add` itself, so the result is the
// exact plain sum base + add - non-clipped surfaces are bit-identical to the
// unbounded additive code. Once add would overflow, the headroom compresses
// the excess (head*head/add < head), so base + addUsed can never reach 1.0:
// the over-lit surface keeps its shading gradient instead of saturating to a
// flat white/yellow plate, on EVERY mesh, with no class gate.
// base is folded into the law via saturate(): an over-1 base (the IBL
// multiply SkyHemisphereTint can push a white texel to ~1.15) is itself the
// clipped regime, and clamping keeps head >= 0 so the law holds for every
// input - only already-clipped bases change; any base <= 1 is untouched.
// SM3.0 ops only (min/max/mul/saturate), no registers, no samplers. PURE
// function: FXC drops it when unused, so an entry that includes this file but
// never calls HeadroomAdd compiles byte-identically to one that does not
// (same rule as the rest of this file's contract above).
float3 HeadroomAdd(float3 base, float3 add)
{
    float3 b = saturate(base);
    float3 head = 1.0 - b;
    float3 addUsed = min(add, head * head / max(add, 1e-7));   // add==0 -> rcp(large) -> min picks add
    return b + addUsed;
}

// ---- Scene-lighting envelope: THE spec washout fix (vehicle :705, moved verbatim) ----
// Keeps direct specular and env reflection energy-consistent at dusk/night:
// ambScale = max(luma(timecycle ambient), luma(captured sky)) computed by the
// caller, floored at 0.15 so night light-pickup stays alive. Without this the
// env dims with the scene while specular stays at raw sunContrib and washes
// the surface out with white highlights (docs/reports/vehicle-reflection-sync.md).
float SpecSceneScale(float ambScale)
{
    return max(ambScale, 0.15);
}

#endif // SPEC_COMMON_INCLUDED
