// ============================================================================
// RageLighting.hlsl - RAGE (GTA V / RAGE 8-9) lighting model as a reusable
// SM3.0-safe include.  ps_3_0 / vs_3_0 only - no SM4/5 features.
// ----------------------------------------------------------------------------
// PROVENANCE (see docs/reports/rage-lighting-model.md for the full mapping):
//   The GTA V functions marked [V] below are ported from the shipped GTA V
//   shader source (game/shader_source/Lighting/*.fxh, common.fxh and
//   rage_common.fxh), recovered from the local GTA V shader source tree at
//     <GTA5>/build/dev_ng/common/shaders/fx_max/*.fx
//   (preprocessed, includes inlined with #line markers).  [IV] marks maths
//   recovered from GTA IV shader asm (deferred_lightingPS1/PS30, gta_defaultPS8
//   in GTAIV.EFLC.FusionShaders/snippets/reference_shaders.7z).  [D] marks
//   documented behaviour that could not be checked against a shader source.
//
// SPACE CONVENTION - every function takes WORLD-space inputs, and every
// parameter that is world space is suffixed WS:
//   positionWS  - surface position, world space
//   NWS/LWS/VWS - normal / surface-to-light / surface-to-eye, world space,
//                 need not be unit length (functions normalise where needed)
//   lightPosWS  - light position, world space
//   lightDirWS  - light FORWARD direction (from light into the scene), world
//   cullPlane   - world-space plane, (xyz, w); positive side is lit
// The IBL helpers take an already-built WORLD-space reflection vector (our
// VehiclePBR_Modern already has R_world).  Functions never assume view space,
// so callers that work in view space must transform first.
//
// QUALITY SWITCHES (compile-time, override with /D or #define before include):
//   The tier vocabulary is ../quality.hlsli: SKYGFX_QUALITY (LOW/MEDIUM/HIGH/
//   ULTRA, default HIGH).  RAGE_LIGHTING_QUALITY is the legacy name for the
//   same tier (0 = fast, 1 = standard, 2 = high) and still wins if a build sets it.
//   The lighting switches SFX_LIGHT_SPECULAR / SFX_LIGHT_SPOT /
//   SFX_LIGHT_CULL_PLANE (MEDIUM and up), SFX_LIGHT_CLOUD_SHADOW (HIGH and up)
//   and SFX_LIGHT_BACKLIGHTING (always) are defined in ../quality.hlsli.
//   RAGE_LIGHT_* are kept as per-feature overrides of the same switches; each
//   can be forced 0/1 independently of the quality preset (an explicit
//   SFX_LIGHT_* wins over an explicit RAGE_LIGHT_*, which wins over the tier).
//
// SUGGESTED CONSTANT LAYOUT (consumer owns the cbuffer; no registers are
// declared here, so the include can be dropped into any shader):
//   c5  directCol        -> lightColor (gDirectionalColour)              [V]
//   c12 directDir        -> lightDirWS (gDirectionalLight, negated once)
//   c24 ambientColor     -> RAGE_AmbientParams.naturalA1 / down offset
//   c3  iblParams        -> specular exponent / env mip inputs
//   c20 iblAmbient       -> hemisphere weight (RAGE_CalculateAmbient)
//   c51..c58             -> local light: position, direction, radius,
//                           invSqrRadius, falloff exponent, cone scale/offset
//
// SM3.0 NOTES
//   - pow() bases are always saturate()d and exponents floored: a negative
//     base is undefined in SM3.0 and NaN propagates as black.
//   - No dynamic array indexing, no loops, no texture sampling (no samplers
//     are declared), so the include links into ps_3_0 and vs_3_0 alike.
//   - Branches are on uniforms only; every helper is also valid fully inlined.
// ============================================================================

#ifndef RAGE_LIGHTING_INCLUDED
#define RAGE_LIGHTING_INCLUDED

#define RAGE_PI 3.14159265358979f

// ---- Quality preset --------------------------------------------------------
// The tier vocabulary lives in ../quality.hlsli (SKYGFX_QUALITY_*).  This file
// keeps the RAGE preset names as compatibility aliases: a build that still sets
// RAGE_LIGHTING_QUALITY=0|1|2 selects the matching SKYGFX tier.
#include "../quality.hlsli"

#ifndef RAGE_LIGHTING_QUALITY
    #define RAGE_LIGHTING_QUALITY SKYGFX_QUALITY
#endif

#ifndef RAGE_QUALITY_FAST
    #define RAGE_QUALITY_FAST     SKYGFX_QUALITY_LOW
#endif
#ifndef RAGE_QUALITY_STANDARD
    #define RAGE_QUALITY_STANDARD SKYGFX_QUALITY_MEDIUM
#endif
#ifndef RAGE_QUALITY_HIGH
    #define RAGE_QUALITY_HIGH     SKYGFX_QUALITY_HIGH
#endif

// Per-feature switches: SFX_LIGHT_* are defined by ../quality.hlsli, which also
// documents the precedence (explicit SFX_LIGHT_* > explicit RAGE_LIGHT_* >
// tier).  RAGE_LIGHT_* stay as per-feature override names and, once resolved,
// as aliases of the SFX_LIGHT_* switches.
#ifndef RAGE_LIGHT_SPECULAR
    #define RAGE_LIGHT_SPECULAR SFX_LIGHT_SPECULAR
#endif
#ifndef RAGE_LIGHT_SPOT
    #define RAGE_LIGHT_SPOT SFX_LIGHT_SPOT
#endif
#ifndef RAGE_LIGHT_CULL_PLANE
    #define RAGE_LIGHT_CULL_PLANE SFX_LIGHT_CULL_PLANE
#endif
#ifndef RAGE_LIGHT_CLOUD_SHADOW
    #define RAGE_LIGHT_CLOUD_SHADOW SFX_LIGHT_CLOUD_SHADOW
#endif
#ifndef RAGE_LIGHT_BACKLIGHTING
    #define RAGE_LIGHT_BACKLIGHTING SFX_LIGHT_BACKLIGHTING
#endif

// ============================================================================
// 0. Small SM3.0-safe utilities
// ============================================================================

// Guarded reciprocal: never divides by zero / denormal.
float RAGE_SafeRcp(float x)
{
    return 1.0 / max(x, 1e-7);
}

// Guarded normalise.  A zero-length vector returns the fallback.
float3 RAGE_SafeNormalize(float3 v, float3 fallback)
{
    float len2 = dot(v, v);
    return (len2 > 1e-12) ? v * rsqrt(len2) : fallback;
}

// Guarded pow for a saturate()d base and a non-negative exponent.
// [D] GTA V calls __powapprox (console approximation); on PC we use pow.
float RAGE_SafePow(float base, float exponent)
{
    float b = saturate(base);
    float e = max(exponent, 0.0);
    // pow(0,0) is undefined in SM3.0 -> return the limit explicitly.
    return (e == 0.0) ? 1.0 : pow(b, e);
}

// ============================================================================
// 1. Punctual lights (point / spot) - GTA V Lighting/Lights/{point,spot}.fxh
// ============================================================================

// [V] distanceFalloff, lighting_common.fxh:
//     pow(saturate(1 - distSqr * invMaxDistSqr), exponent)
// This is a WINDOW falloff, not inverse-square: it reaches exactly zero at
// the light radius.  invMaxDistSqr = 1 / radius^2 (lightInvSqrFalloffDist).
float RAGE_DistanceFalloff(float distSqr, float invMaxDistSqr, float exponent)
{
    float window = saturate(1.0 - distSqr * invMaxDistSqr);
    return RAGE_SafePow(window, exponent);
}

// [V] angularFalloff, lighting_common.fxh:
//     saturate(angle * lightConeScale + lightConeOffset)
// angle = dot(surfaceToLightDir, -lightForwardDir) = cos of the cone angle.
// The CPU precomputes scale/offset from the inner/outer cone cosines:
//   scale  = 1 / (cosInner - cosOuter)
//   offset = -cosOuter * scale
// so the term is 1 inside the inner cone and 0 outside the outer cone.
float RAGE_AngularFalloff(float cosAngle, float coneScale, float coneOffset)
{
    return saturate(cosAngle * coneScale + coneOffset);
}

// [V] cull-plane test from point.fxh / spot.fxh: the light only shades the
// positive side of its culling plane.  Returns a 0/1 mask.
float RAGE_CullPlaneMask(float3 positionWS, float4 cullPlane)
{
    return (dot(float4(positionWS, 1.0), cullPlane) >= 0.0) ? 1.0 : 0.0;
}

// [V] point light attenuation (point.fxh pointCMCalcAttenuation):
//     distanceFalloff * cullPlane
float RAGE_PointAttenuation(float3 positionWS, float3 lightPosWS,
                            float invSqrFalloffDist, float falloffExponent,
                            float4 cullPlane)
{
    float3 surfaceToLight = lightPosWS - positionWS;
    float distSqr = dot(surfaceToLight, surfaceToLight);

    float atten = RAGE_DistanceFalloff(distSqr, invSqrFalloffDist, falloffExponent);
#if SFX_LIGHT_CULL_PLANE
    atten *= RAGE_CullPlaneMask(positionWS, cullPlane);
#endif
    return atten;
}

// [V] spot light attenuation (spot.fxh spotCMCalcAttenuation):
//     distanceFalloff * angularFalloff * cullPlane
// lightDirWS is the light's forward axis (gDeferredLightDirection).
float RAGE_SpotAttenuation(float3 positionWS, float3 lightPosWS, float3 lightDirWS,
                           float invSqrFalloffDist, float falloffExponent,
                           float coneScale, float coneOffset, float4 cullPlane)
{
    float3 surfaceToLight = lightPosWS - positionWS;
    float distSqr = dot(surfaceToLight, surfaceToLight);
    float3 surfaceToLightDir = RAGE_SafeNormalize(surfaceToLight, float3(0.0, 0.0, 1.0));

    float atten = RAGE_DistanceFalloff(distSqr, invSqrFalloffDist, falloffExponent);
#if SFX_LIGHT_SPOT
    atten *= RAGE_AngularFalloff(dot(surfaceToLightDir, -lightDirWS), coneScale, coneOffset);
#endif
#if SFX_LIGHT_CULL_PLANE
    atten *= RAGE_CullPlaneMask(positionWS, cullPlane);
#endif
    return atten;
}

// [V] GTA IV/RAGE light-volume attenuation cross-check (deferred_lightingPS30.asm
// [IV]): atten = radius / (radius + distance) alongside a saturate(1 - d/r)
// window.  Kept as a distinct "legacy" flavour because GTA IV used it for
// volume lights while GTA V uses RAGE_DistanceFalloff.
//   atten = (radius / (radius + dist)) * saturate(1 - dist / radius)
float RAGE_LegacyVolumeAttenuation(float dist, float radius)
{
    float r = max(radius, 1e-4);
    float inv = RAGE_SafeRcp(r + max(dist, 0.0));
    return (r * inv) * saturate(1.0 - dist * RAGE_SafeRcp(r));
}

// ============================================================================
// 2. BRDF terms - lighting_common.fxh / lighting.fxh
// ============================================================================

// [V] calculateDiffuse: saturate(dot(N, L))
float RAGE_Diffuse(float3 N, float3 L)
{
    return saturate(dot(N, L));
}

// [V] calculateBlinnPhong:
//     pow(saturate(dot(N, H) + 1e-8), specularExponent + 1e-8)
// The 1e-8 offsets are GTA V's own NaN guards - do not remove them.
float RAGE_BlinnPhong(float3 N, float3 H, float specularExponent)
{
    return RAGE_SafePow(dot(N, H) + 1e-8, max(specularExponent, 0.0) + 1e-8);
}

// [V] populateSurfaceProperties: H = normalize(eyeDir + lightDir)
float3 RAGE_HalfVector(float3 VWS, float3 LWS)
{
    return RAGE_SafeNormalize(VWS + LWS, float3(0.0, 0.0, 1.0));
}

// [V] populateMaterialProperties{Deferred,Forward}:
//     expandRange = max(0, exp - 500);
//     exp = (exp - expandRange) * 3 + expandRange * 558;
// RAGE remaps exponents above 500 to keep the GGX-like tail resolvable.
float RAGE_ExpandSpecularExponent(float specularExponent)
{
    float expandRange = max(0.0, specularExponent - 500.0);
    return (specularExponent - expandRange) * 3.0 + expandRange * 558.0;
}

// ============================================================================
// 3. Fresnel - RAGE variants
// ============================================================================

// [V] fresnelSlick, common.fxh:
//     (1 - F0) + F0 * pow5(1 - angle)
// NOTE the polarity: this is NOT textbook Schlick. At angle = 1 it returns
// 1 - F0, at angle = 0 it returns 1.  It is the function GTA V uses for its
// "slick" surfaces; keep it separate from RAGE_FresnelSchlick.
float RAGE_FresnelSlick(float F0, float cosAngle)
{
    float num = 1.0 - saturate(cosAngle);
    float pow5 = num * num * num * num * num;
    return (1.0 - F0) + F0 * pow5;
}

// [V] rageCalcFresnelTerm, rage_common.fxh:
//     f = pow(|1 - saturate(|dot(E,N)|)|, exponent); return lerp(low, hi, f)
float RAGE_CalcFresnelTerm(float3 N, float3 E, float exponent, float low, float hi)
{
    float f = 1.0 - saturate(abs(dot(E, N)));
    f = RAGE_SafePow(abs(f), max(exponent, 1e-4));
    return lerp(low, hi, f);
}

// [V] rageCalcFresnelTermVdotN, rage_common.fxh (same, precomputed VdotN)
float RAGE_CalcFresnelTermVdotN(float VdotN, float exponent, float low, float hi)
{
    float f = 1.0 - saturate(VdotN);
    f = RAGE_SafePow(abs(f), max(exponent, 1e-4));
    return lerp(low, hi, f);
}

// [D] Standard Schlick, the form RAGE's slick/IBL curves approximate.
// Provided for IBL F0 blending; PBR_Common.hlsl already has F_Schlick.
float3 RAGE_FresnelSchlick(float3 F0, float cosTheta)
{
    float f = RAGE_SafePow(1.0 - saturate(cosTheta), 5.0);
    return F0 + (1.0 - F0) * f;
}

// ============================================================================
// 4. Ambient - natural / artificial hemisphere - common.fxh, lighting_common
// ============================================================================

// [V] Hemisphere weight.  Two shipped variants exist:
//   lighting_common.fxh: downMult = max(0, (nz + gLightNaturalAmbient0.w)
//                                        * gLightNaturalAmbient1.w)
//   common.fxh:          downMult = max(0, (nz + gLightNaturalAmbient0.w)
//                                        * gLightArtificialIntAmbient0.w)
// Callers choose which w slots they pass; this helper is the shared ramp.
// nz is the WORLD normal Z (RAGE works in world space; GTA IV used view Z).
float RAGE_AmbientDownMult(float nz, float amb0w, float amb1w)
{
    return max(0.0, (nz + amb0w) * amb1w);
}

// [V] naturalAmbient:      A0.rgb * downMult + A1.rgb
float3 RAGE_NaturalAmbient(float downMult, float3 A0rgb, float3 A1rgb)
{
    return A0rgb * downMult + A1rgb;
}

// [V] artificialInteriorAmbient
float3 RAGE_ArtificialInteriorAmbient(float downMult, float3 A0rgb, float3 A1rgb)
{
    return A0rgb * downMult + A1rgb;
}

// [V] artificialExteriorAmbient
float3 RAGE_ArtificialExteriorAmbient(float downMult, float3 A0rgb, float3 A1rgb)
{
    return A0rgb * downMult + A1rgb;
}

// [V] directional ambient from calculateAmbient:
//     gDirectionalAmbientColour.rgb * saturate(dot(weights, N))
// weights = (gLightArtificialIntAmbient1.w, gLightArtificialExtAmbient0.w,
//            gLightArtificialExtAmbient1.w)
float3 RAGE_DirectionalAmbient(float3 NWS, float3 colour, float3 weights)
{
    return colour * saturate(dot(weights, NWS));
}

// Timecycle-style ambient bundle (GTA V register names in the comments).
struct RAGE_AmbientParams
{
    float3 naturalA0;               // gLightNaturalAmbient0.rgb
    float3 naturalA1;               // gLightNaturalAmbient1.rgb
    float3 artificialIntA0;         // gLightArtificialIntAmbient0.rgb
    float3 artificialIntA1;         // gLightArtificialIntAmbient1.rgb
    float3 artificialExtA0;         // gLightArtificialExtAmbient0.rgb
    float3 artificialExtA1;         // gLightArtificialExtAmbient1.rgb
    float3 directionalAmbientColour;// gDirectionalAmbientColour.rgb
    float3 directionalAmbientWeights;// (IntAmb1.w, ExtAmb0.w, ExtAmb1.w)
    float  naturalDownOffset;       // gLightNaturalAmbient0.w
    float  downScale;               // gLightNaturalAmbient1.w (or IntAmb0.w)
    float  inInterior;              // globalScalars2.z
};

// [V] calculateAmbient, lighting_common.fxh:
//   environmental = extAmbient * (1 - inInterior) + intAmbient * inInterior
//   naturalDir    = naturalAmbient + directionalAmbient
//   result        = (naturalDir * natScale + environmental * artScale)
//                   * Kd * diffuseColor
float3 RAGE_CalculateAmbient(float3 NWS, float naturalAmbientScale,
                             float artificialAmbientScale,
                             RAGE_AmbientParams p,
                             float Kd, float3 diffuseColor)
{
    float downMult = RAGE_AmbientDownMult(NWS.z, p.naturalDownOffset, p.downScale);
    float inInt = saturate(p.inInterior);

    float3 environmental =
        RAGE_ArtificialExteriorAmbient(downMult, p.artificialExtA0, p.artificialExtA1) * (1.0 - inInt) +
        RAGE_ArtificialInteriorAmbient(downMult, p.artificialIntA0, p.artificialIntA1) * inInt;
    environmental *= artificialAmbientScale;

    float3 naturalDir = RAGE_NaturalAmbient(downMult, p.naturalA0, p.naturalA1);
    naturalDir += RAGE_DirectionalAmbient(NWS, p.directionalAmbientColour, p.directionalAmbientWeights);
    naturalDir *= naturalAmbientScale;

    return (naturalDir + environmental) * Kd * max(diffuseColor, 0.0);
}

// [IV] GTA IV hemisphere ambient, gta_defaultPS8.asm:
//     hemi    = saturate(N.z * -0.5 + 0.5)
//     ambient = gLightAmbient0 + gLightAmbient1 * hemi
// A classic sky/ground ramp: hemi = 1 when N points down (-z).
float3 RAGE_HemisphereAmbient(float3 NWS, float3 ambient0, float3 ambient1, float horizonBias)
{
    float hemi = saturate(NWS.z * -0.5 + 0.5 + horizonBias);
    return ambient0 + ambient1 * hemi;
}

// ============================================================================
// 5. IBL - specular / diffuse split with RAGE weights - common.fxh
// ============================================================================

// [V] CalculateDualParabMapMIP, common.fxh:
//     refMip = 1 - saturate(specExp / 1500)
//     offset = numMips - 5
//     mip    = (refMip*numMips < offset)
//              ? refMip*numMips - 5
//              : offset + refMip*refMip*5
// DEVIATION: GTA V can return a negative mip (its sampler clamps); we clamp
// to [0, numMips] here because a negative tex2Dlod LOD is undefined in D3D9.
float RAGE_EnvMipLevel(float specularExponent, float numMips)
{
    float refMip = 1.0 - saturate(specularExponent / 1500.0);
    float offset = numMips - 5.0;
    float scaled = refMip * numMips;
    float mip = (scaled < offset) ? (scaled - 5.0) : (offset + refMip * refMip * 5.0);
    return clamp(mip, 0.0, numMips);
}

// [V] calculateReflection tail, lighting_common.fxh:
//     reflected *= max(naturalAmbientScale, artificialAmbientScale);
//     reflected  = lerp(reflected / PI, reflected, saturate(specExp / 563));
// The lerp is RAGE's roughness-driven move from a diffuse-like (1/PI) lobe to
// a full mirror lobe.
float3 RAGE_ReflectionWeight(float3 reflectedLight, float naturalScale,
                             float artificialScale, float specularExponent)
{
    float3 r = reflectedLight * max(naturalScale, artificialScale);
    return lerp(r / RAGE_PI, r, saturate(specularExponent / 563.0));
}

// [V] calculateReflection: reflectedLight *= reflectionIntensity^2 unless
// back-lighting is in use (dir.fxh keeps full intensity there).
float3 RAGE_IBLSpecular(float3 reflectedLight, float3 F0, float NdotV,
                        float reflectionIntensity, float naturalScale,
                        float artificialScale, float specularExponent,
                        float useBackLighting)
{
    float3 F = RAGE_FresnelSchlick(F0, NdotV);
    float3 r = RAGE_ReflectionWeight(reflectedLight, naturalScale,
                                     artificialScale, specularExponent);
    float intensity = (useBackLighting > 0.5) ? 1.0
                                             : reflectionIntensity * reflectionIntensity;
    return r * F * intensity;
}

// [V] calcReflectionDiffuse: the diffuse IBL is the parab map sampled along
// the normal at the max mip, scaled by 0.5.
float3 RAGE_IBLDiffuse(float3 irradiance, float3 albedo, float Kd)
{
    return irradiance * 0.5 * albedo * Kd;
}

// ============================================================================
// 6. Shadow terms - cascade + cloud, and the material modulation
// ============================================================================

// [V] directionalCalculateLighting / ApplyLightToSurface:
//   shadowAmount = cascadeShadow (when receiveShadows)
//   shadowAmount *= cloudShadow (when useCloudShadows)
//   final = brdf * lightColor * attenuation * shadowAmount
float RAGE_ShadowTerm(float cascadeShadow, float cloudShadow,
                      float receiveShadows, float useCloudShadows)
{
    float s = 1.0;
    if (receiveShadows > 0.5)
    {
        s = saturate(cascadeShadow);
#if SFX_LIGHT_CLOUD_SHADOW
        if (useCloudShadows > 0.5)
        {
            s *= saturate(cloudShadow);
        }
#endif
    }
    return s;
}

// [V] tiled_lighting.fx (material modulation by shadow):
//     reflectionIntensity *= shadow; specularIntensity *= shadow;
//     specularExponent  *= shadow;
void RAGE_ApplyShadowToMaterial(float shadowAmount,
                                inout float reflectionIntensity,
                                inout float specularIntensity,
                                inout float specularExponent)
{
    float s = saturate(shadowAmount);
    reflectionIntensity *= s;
    specularIntensity *= s;
    specularExponent *= s;
}

// [V] ApplyLightToSurface: finalColor = brdf * lightColor * atten * shadow
float3 RAGE_ApplyLight(float3 brdfDiffuse, float3 lightColor,
                       float attenuation, float shadowAmount)
{
    return brdfDiffuse * max(lightColor, 0.0) * max(attenuation, 0.0) * saturate(shadowAmount);
}

// ============================================================================
// 7. Back-lighting (dir.fxh) - thin/translucent surfaces (foliage, cloth, skin)
// ============================================================================

// [V] BackLightingRequired = dot(N, L) < 0 ? -1 : 1; the normal is flipped
// for the light and the sign is carried out for the caller's tint.
float RAGE_BackLightingSign(float3 NWS, float3 LWS)
{
    return (dot(NWS, LWS) < 0.0) ? -1.0 : 1.0;
}

// [V] dir.fxh translucency tint: lerp(diffuse, 1, translucency)
float3 RAGE_BackLightingTint(float3 diffuseColor, float translucency)
{
    return lerp(diffuseColor, float3(1.0, 1.0, 1.0), saturate(translucency));
}

// ============================================================================
// 8. Composite helpers (small, so consumers can adopt term by term)
// ============================================================================

// Punctual diffuse+specular for one point light, RAGE flavoured.
// Returns the shaded colour BEFORE the 0/1 cull and shadow masks are applied.
float3 RAGE_ShadePointLight(float3 positionWS, float3 NWS, float3 VWS,
                            float3 lightPosWS, float3 lightColour,
                            float invSqrFalloffDist, float falloffExponent,
                            float3 diffuseColor, float specularExponent)
{
    float3 LWS = RAGE_SafeNormalize(lightPosWS - positionWS, float3(0.0, 0.0, 1.0));
    float NdotL = RAGE_Diffuse(NWS, LWS);
    float3 result = diffuseColor * NdotL;
#if SFX_LIGHT_SPECULAR
    float3 H = RAGE_HalfVector(VWS, LWS);
    result += RAGE_BlinnPhong(NWS, H, specularExponent).xxx * NdotL;
#endif
    float3 surfaceToLight = lightPosWS - positionWS;
    float atten = RAGE_DistanceFalloff(dot(surfaceToLight, surfaceToLight),
                                      invSqrFalloffDist, falloffExponent);
    return result * lightColour * atten;
}

// Sun/directional term matching the GTA V PC deferred path: diffuse only is
// authoritative (the shipped deferred PS sets Ks = 0 and gets its specular from
// the reflection/IBL path).  Specular is opt-in via SFX_LIGHT_SPECULAR (or the
// RAGE_LIGHT_SPECULAR override).
float3 RAGE_ShadeDirectionalLight(float3 NWS, float3 VWS, float3 LWS,
                                  float3 lightColour, float3 diffuseColor,
                                  float specularExponent, float shadowAmount)
{
    float3 N = NWS;
    float backSign = 1.0;
#if SFX_LIGHT_BACKLIGHTING
    backSign = RAGE_BackLightingSign(NWS, LWS);
#endif
    float NdotL = RAGE_Diffuse(N, LWS * backSign);

    float3 result = diffuseColor * NdotL;
#if SFX_LIGHT_SPECULAR
    float3 H = RAGE_HalfVector(VWS, LWS);
    result += RAGE_BlinnPhong(N, H, specularExponent).xxx * NdotL;
#endif
    return RAGE_ApplyLight(result, lightColour, 1.0, shadowAmount);
}

#endif // RAGE_LIGHTING_INCLUDED
