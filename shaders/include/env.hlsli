// env.hlsli - Environment mapping, reflection sampling/composite and the
// sun/environment lighting helpers. Split out of PBR_Common.hlsl.
// NOTE: ComputeSunContribution calls F_Schlick, so PBR_Common.hlsl includes
// microfacet.hlsli BEFORE this file.

#ifndef ENV_HLSLI_INCLUDED
#define ENV_HLSLI_INCLUDED

// SFX_ENV_REFLECTION (SKYGFX_QUALITY tier). Pure macros: quality.hlsli
// declares no registers, samplers or functions, so it is safe to include here
// before anything else - every entry point that pulls env.hlsli gets the same
// macro definitions, guarded once.
#include "quality.hlsli"

// ---- Sphere Environment Mapping (no pole pinching) ----
// CONVENTION: the env texture is a D3D9 perspective render of the scene from the
// camera (u right, v DOWN). Every caller maps a view-space reflection vector
// with v = 0.5 - 0.5*ndcY (see VehiclePBR_Modern main_normMapVehicle /
// Glass_Vehicle main). This helper must match that: x is +0.5, y is 0.5 - (not
// +). A +y here reads the texture vertically mirrored versus the callers.
float2 SphereEnvMapUV(float3 normal, float3 viewDir)
{
    // m has a 1e-6 floor, so the divide is always safe (m >= 2e-3).
    float m = 2.0 * sqrt(max(dot(normal.xy, normal.xy) + (normal.z + 1.0) * (normal.z + 1.0), 1e-6));
    float2 envUV = float2(normal.x / m + 0.5, 0.5 - normal.y / m);
    // Parallax offset lives in the same v-down space, so its y is negated too.
    envUV += float2(viewDir.x, -viewDir.y) * 0.04;
    return envUV;
}

// ---- Sun Contribution (sunspot + broad + Fresnel hotspot) ----
// Returns sun color contribution; NdotL passed in to avoid recomputation
float3 ComputeSunContribution(float3 N, float3 V, float3 L, float3 F0, float NdotL)
{
    float3 H = V + L;
    float Hlen = length(H);
    H = Hlen > 1e-6 ? H / Hlen : float3(0, 1, 0);
    float NdotH = max(dot(N, H), 0.0);
    float3 reflVec = reflect(-V, N);
    float reflDot = max(dot(reflVec, L), 0.0);
    float NdotV = max(dot(N, V), 0.0);

    float sunSpot = pow(NdotH, 128.0) * 1.5;
    float sunBroad = pow(reflDot, 16.0) * 0.3;
    float fresnelHotspot = F_Schlick(NdotV, F0).r * NdotL * 0.2;

    float sunTotal = saturate(sunSpot + sunBroad + fresnelHotspot);
    float3 sunColor = float3(1.0, 0.95, 0.9);
    return sunColor * sunTotal;
}

// Environment map Fresnel with roughness-dependent grazing damping.
// At roughness=0: full Schlick curve. At roughness=1: heavily dampened.
// From CryEngine GetEnvmapFresnel: pow(1-NdotV,5) / (40 - 39*gloss)
float3 GetEnvmapFresnel(float3 F0, float gloss, float NdotV)
{
    return lerp(F0, float3(1,1,1), pow(1.0 - saturate(NdotV), 5.0) / (40.0 - 39.0 * max(gloss, 1e-7)));
}

// ============================================================
// ---- Unified reflection sampling (single source of truth) ----
// ============================================================
// These helpers are ADDITIVE: every function above is unchanged. Consumers
// (VehiclePBR_Modern body/rubber, Glass_Vehicle, CarPaint_Reflections,
// VehiclePaint_GTAIV) currently carry their own env UV / Fresnel / composite
// math; they can migrate to these one term at a time.
//
// Space convention shared by all three helpers: vectors are in VIEW (camera)
// space - +x right, +y up, +z forward into the screen - the space in which the
// env texture was rendered. World-space vectors must be projected through the
// camera basis first (VehiclePBR_Modern ToViewDir). The env texture itself is
// a D3D9 perspective render, so UV is u right, v DOWN.

// ---- Perspective reflection UV with back-face fold ----
// Contract:
//   worldNormal - surface normal, VIEW space (need not be unit length).
//   viewDir     - direction from surface to eye, VIEW space (same space).
//   screenSize  - projection half-extents (tanHalfFovX, tanHalfFovY). If you
//                 only have pixel dimensions pass float2(aspect, 1.0); the
//                 pair is used purely as the per-axis divisor, so aspect is
//                 baked into screenSize.x.
// Returns env-map UV in [0,1]^2, v DOWN, always finite.
//
// Behaviour: reflect the view vector about N, then BACK-FACE FOLD (same as
// VehiclePBR_Modern EnvReflUV / Glass_Vehicle): take |z| with a 1e-3 floor and
// KEEP xy, so a ray behind the camera reaches the same clamp edge from either
// side as z crosses 0 (continuous). Mirroring XY when z < 0 (the old hemisphere
// fold) jumped to the opposite edge at z = 0 and flipped the hemisphere - an
// upward reflection (y > 0, z < 0) sampled the ground half of the render.
// Clamp NDC to +/-1 and map to UV (u right, v DOWN). Non-positive / zero
// extents fall back to 1.0 per axis.
float2 PBR_ReflectionUV(float3 worldNormal, float3 viewDir, float2 screenSize)
{
    float nLen = length(worldNormal);
    float3 N = nLen > 1e-6 ? worldNormal / nLen : float3(0.0, 0.0, 1.0);
    float vLen = length(viewDir);
    float3 V = vLen > 1e-6 ? viewDir / vLen : float3(0.0, 0.0, 1.0);

    float3 R = reflect(-V, N);

    // Back-face fold: keep XY, take |z| with a floor so the divide cannot blow up.
    float rz = max(abs(R.z), 1e-3);

    // Per-axis divisor: <=0 or NaN falls back to 1.0 (never divides by zero).
    float2 ext = float2(
        (screenSize.x > 1e-7) ? screenSize.x : 1.0,
        (screenSize.y > 1e-7) ? screenSize.y : 1.0);

    float2 ndc = float2(
        clamp(R.x / (rz * ext.x), -1.0, 1.0),
        clamp(R.y / (rz * ext.y), -1.0, 1.0));

    return saturate(float2(0.5 + 0.5 * ndc.x, 0.5 - 0.5 * ndc.y));
}

// ---- Reflection Fresnel (Schlick, scalar) ----
// Contract:
//   NdotV - saturate(dot(N, V)), any finite value (clamped internally).
//   f0    - normal-incidence reflectance (0.04 dielectric, paint/metal tint).
// Returns the scalar reflectance in [0,1]. saturate() on the base keeps pow()
// from seeing a negative base (undefined -> NaN -> black in SM3.0).
float PBR_ReflectionFresnel(float NdotV, float f0)
{
    float c = saturate(NdotV);
    float f0s = saturate(f0);
    return f0s + (1.0 - f0s) * pow(1.0 - c, 5.0);
}

// ---- Capped-additive environment composite ----
// Contract:
//   env     - primary mirror sample (s1 reflection / scene render), linear RGB.
//   ibl     - IBL / dynamic-sky sample (s3), linear RGB; tints for depth.
//   paint   - body/base colour under the reflection, linear RGB.
//   fresnel - reflection coverage (PBR_ReflectionFresnel or clearcoat lobe),
//             0 = face-on, 1 = grazing.
//   cap     - luminance ceiling on the ADDED reflection (e.g. 0.55..1.5).
// Returns paint + capped(env contribution): the body is never darkened, the
// reflection can only brighten it, and grazing views (fresnel -> 1) become
// env-dominant while face-on keeps the paint. The added term is luma-capped so
// a bright mirror band cannot blow out the frame.
//
// This mirrors VehiclePBR_Modern's additive-with-cap mode:
//   reflTint  = lerp(paint, white, fresnel)      (paint-tinted face-on)
//   envTerm   = min(refl * reflTint, 1.0)
//   envAdd    = envTerm * fresnel
//   envAdd   *= min(1, cap / luma(envAdd))
// Negative / NaN samples are floored to 0 before they can poison the sum.
//
// QUALITY TIERS (quality.hlsli, SKYGFX_QUALITY):
//   SFX_ENV_REFLECTION (MEDIUM+)  the capped-additive env/IBL composite below.
//   LOW                          body colour only: return max(paint, 0), which
//                                is exactly the composite above at fresnel = 0.
// This is a pure function (no registers, samplers or globals), so the gate is
// macro-only and every including entry point stays valid at every tier.
float3 PBR_EnvComposite(float3 env, float3 ibl, float3 paint, float fresnel, float cap)
{
#if SFX_ENV_REFLECTION
    float f = saturate(fresnel);
    float3 e = max(env, 0.0);
    float3 i = max(ibl, 0.0);

    // IBL only tints (0.08 weight at the vehicle's 0.4 lerp weight = 0.032).
    float3 refl = e + i * 0.032;
    // Paint-tinted at normal incidence, neutral white at grazing (mirror).
    float3 tint = lerp(max(paint, 0.0), float3(1.0, 1.0, 1.0), f);
    float3 envTerm = min(refl * tint, 1.0);

    float3 envAdd = envTerm * f;
    float addLuma = dot(envAdd, float3(0.299, 0.587, 0.114));
    envAdd *= min(1.0, max(cap, 1e-4) / max(addLuma, 1e-4));

    return max(paint, 0.0) + envAdd;
#else
    // SFX_ENV_REFLECTION == 0 (SKYGFX_QUALITY < MEDIUM): cheapest correct path.
    // The reflection term is additive and can only brighten the body (see the
    // contract above), so dropping it is exactly fresnel = 0: body colour only.
    // env/ibl/fresnel/cap are not referenced.
    return max(paint, 0.0);
#endif
}

// ---- Roughness-aware env lobe weight (RAGE calculateReflection shape) ----
// RAGE anchors: <RAGE>/game/shader_source/Lighting/lighting_common.fxh:470
//               (lobe-width LOD idea: importance_sampling.fxh:139)
// Contract:
//   roughness - perceptual GGX roughness in [0,1] (clamped internally).
// Returns the env-radiance multiplier in [1/PI, 1]:
//   w = lerp(1/PI, 1, saturate(specExp / 563))
// with specExp the Blinn-Phong exponent equivalent to our GGX alpha
// (alpha = roughness*roughness as in D_GGX, n = 2/alpha^2 - 2; 563 is RAGE's
// gloss constant and is Blinn-Phong specific, so it is remapped here rather
// than taken from a specular-exponent map).
// Limits: roughness 0 -> w = 1 (env is radiance, mirror), roughness 1 ->
// w = 1/PI (env is irradiance, diffuse). Multiply a non-prefiltered env sample
// by this before adding it to the specular term so rough paint stops mirroring
// the sky at full strength. Pure function: no globals, registers or textures.
float PBR_ReflLobeWeight(float roughness)
{
    float a = saturate(roughness);
    a = a * a;                                     // GGX alpha, same as D_GGX
    float specExp = 2.0 / max(a * a, 1e-7) - 2.0;   // GGX alpha -> Blinn exponent
    return lerp(1.0 / 3.14159265, 1.0, saturate(specExp / 563.0));
}

#endif // ENV_HLSLI_INCLUDED
