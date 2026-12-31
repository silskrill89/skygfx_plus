// PBR_Common.hlsl - Shared PBR umbrella for all vehicle shaders (ps_3_0).
// Split by concern (AT11): the definitions now live in four homes under
// shaders/include/. This file is kept as the single include point so every
// consumer keeps working unchanged:
//   - microfacet.hlsli  : F_Schlick / SchlickFresnelScalar / D_GGX /
//                         V_SmithCorrelated / F_SchlickLH / SmoothnessToRoughness /
//                         EnergyConservation
//   - env.hlsli         : SphereEnvMapUV / ComputeSunContribution /
//                         GetEnvmapFresnel / PBR_Reflection* / PBR_EnvComposite /
//                         PBR_ReflLobeWeight
//   - noise_cloud.hlsli : NoiseHashSin2 / NoiseCloudWorks3D / NoiseCloudWorksFBM
//                         (CloudWorks by Brian Tu)
//   - rage_helpers.hlsli: PBR_ComputeTangentFrame / PBR_ReconstructNormal2Ch /
//                         PBR_ReflectParallax
//   - this file          : PBR_SafeUnit / PBR_EdgeSmoothNormal /
//                         PBR_ApplyNormalMapEdge / PBR_EdgeParaOffset
//                         (rounded hard edges; additive, no registers,
//                         unused = compiled away)
//
// Include ORDER is a dependency, not cosmetics: microfacet.hlsli must come
// first because ComputeSunContribution (env.hlsli) calls F_Schlick.

#ifndef PBR_COMMON_INCLUDED
#define PBR_COMMON_INCLUDED

#include "microfacet.hlsli"
#include "env.hlsli"
#include "noise_cloud.hlsli"
#include "rage_helpers.hlsli"

// ============================================================
// ---- Rounded-edge helpers (procedural, no new registers) ----
// ============================================================
// Add-on helpers for hard-edge shading: recover the true face normal from the
// screen-space derivatives of the world position, re-apply a normal map on top
// of it, and nudge the detail UV by centred noise. They declare no globals,
// constants or samplers, so including this file changes no constant layout and
// an entry that never calls them compiles to the same code (FXC drops unused
// functions).

// Unit-length scale with the SM3.0 zero/NaN guard - the ONE duplicated
// clamp/NaN helper this file had (both edge helpers below ended with this
// exact expression, epsilon 1e-14 included).
//   len2 >= 1e-14  <=>  len >= 1e-7, i.e. rsqrt(max(len2, 1e-14)) never sees
//   a negative or zero radicand: a degenerate / near-cancelling vector scales
//   by 1e7 instead of normalize()'ing to NaN (NaN renders black on ps_3_0).
// FXC inlines this at both call sites, so the generated code is unchanged.
float3 PBR_SafeUnit(float3 v)
{
    return v * rsqrt(max(dot(v, v), 1e-14));
}

// Rounded-edge normal.
//   Nv           - interpolated (vertex) normal, SAME space as worldPos.
//   worldPos     - shaded position (world space; the ddx/ddy source).
//   edgeStrength - 0 = identity (returns Nv), 1 = full face-normal blend,
//                  >1 over-drives (clamped by the saturate below).
// Returns a UNIT normal. Across a hard edge the interpolated normal disagrees
// with the true face normal (cross of the position derivatives); the result is
// pulled toward that face normal by the disagreement, which rounds the shading
// corner instead of following split/softened vertex normals. On a flat pixel
// Nf == Nv, so edgeF == 0 and the input is returned unchanged.
float3 PBR_EdgeSmoothNormal(float3 Nv, float3 worldPos, float edgeStrength)
{
    // Accepted config ships edge smoothing off (edgeParams.x / edgeStrength == 0):
    // skip ddx/ddy cross + normalize + lerp. Bit-identical for the off case.
    if (edgeStrength <= 0.0) return Nv;
    float3 Nf = normalize(cross(ddx(worldPos), ddy(worldPos)));
    // SM3.0 zero-derivative guard: normalize(0) is NaN and NaN renders black.
    // A degenerate cross (constant position in the pixel quad) fails the
    // length test, so Nf falls back to Nv and the blend below is an identity.
    Nf = (dot(Nf, Nf) > 0.5) ? Nf : Nv;
    // Orient the face normal to the shaded side (two-sided geometry).
    Nf = dot(Nf, Nv) < 0 ? -Nf : Nf;
    // 0 on a flat pixel (Nf == Nv), 1 where the normals are perpendicular.
    float edgeF = saturate((1.0 - saturate(dot(Nf, Nv))) * edgeStrength);
    float3 N = lerp(Nv, Nf, edgeF);
    // Guard the lerp length (max(len, 1e-7) == max(len2, 1e-14)): a short
    // vector from a near-cancelling Nv/Nf pair would normalize to NaN.
    return PBR_SafeUnit(N);
}

// Edge-aware normal-map combine.
//   Nsmoothed   - UNIT normal from PBR_EdgeSmoothNormal (any space).
//   uv          - normal-map coordinates (the shifted / parallaxed ones).
//   map         - normal map sampler: xy = tangent-space normal, z ignored.
//   mapStrength - blend weight: 0 = EXACT identity (returns Nsmoothed and
//                 does not sample map), 1 = full map.
// Returns a UNIT normal. The tangent frame comes from PBR_ComputeTangentFrame;
// the two stored channels are unpacked with an explicit z = sqrt(1 - x^2 - y^2)
// so the TBN transform stays an orthonormal rotation (see
// PBR_ReconstructNormal2Ch for why dropping z over-brightens at tilt).
// The bounded signature carries no position for the UV Jacobian, so the normal
// field itself is the ddx/ddy source: the derivatives of a unit normal lie in
// its tangent plane, exactly the plane the UV gradient must be projected onto.
// (PBR_ComputeTangentFrame documents positionVS as "the ddx/ddy source";
// passing world space is the established use - see SkinSSS.hlsl:69.)
float3 PBR_ApplyNormalMapEdge(float3 Nsmoothed, float2 uv, sampler2D map, float mapStrength)
{
    float k = saturate(mapStrength);
    if(k <= 0.0) return Nsmoothed;   // exact identity at 0, no sampler read

    float3 T, B;
    float handedness;
    PBR_ComputeTangentFrame(Nsmoothed, Nsmoothed, uv, T, B, handedness);

    float2 xy = tex2D(map, uv).xy * 2.0 - 1.0;
    xy *= k;                                        // k = 1 -> the full map
    float z = sqrt(saturate(1.0 - dot(xy, xy)));
    float3 n = xy.x * T + xy.y * B + z * Nsmoothed;
    n = (dot(n, n) > 1e-12) ? n : Nsmoothed;         // degenerate T/B guard
    return PBR_SafeUnit(n);
}

// Small procedural UV offset for a parallax path.
//   edgeF    - edge factor (0 flat, 1 hard edge), from PBR_EdgeSmoothNormal.
//   uv       - noise-texture coordinates (typically a scaled detail UV).
//   noiseTex - noise sampler: only .r is read.
//   scale    - UV amplitude in texture units (e.g. 0.01 = 1% of a tile).
// Returns (noise.r - 0.5) * scale * edgeF: centred noise, so an average texel
// shifts nothing, gated by edgeF so flat surfaces keep their exact UV. Add it
// to the UV of the existing parallax shift.
float PBR_EdgeParaOffset(float edgeF, float2 uv, sampler2D noiseTex, float scale)
{
    float n = tex2D(noiseTex, uv).r;
    // NaN guard: an unbound/undefined sampler can return NaN, and a NaN offset
    // would poison every UV it is added to (renders black on SM3.0).
    n = (n == n) ? n : 0.5;
    return (n - 0.5) * scale * edgeF;
}

#endif
