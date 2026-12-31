// =============================================================================
// VehiclePBR_GTA5.hlsl - GTA V / RAGE vehicle shading model (forward, ps_3_0)
//
// Entry point: main
// Quality knob: the shared tier, SKYGFX_QUALITY (shaders/include/quality.hlsli).
// The legacy GTA5_QUALITY (1 = high, 0 = low) is kept as a compatibility alias.
//
// -----------------------------------------------------------------------------
// PROVENANCE (see docs/plans/gta5-mode-program.md doctrine: VERIFIED needs a
// path:line citation; everything else is UNVERIFIED and ships off by default)
// -----------------------------------------------------------------------------
// VERIFIED against real Rockstar GTA V source (this repo already uses this
// tree - docs/plans/water-refs.md:25,61,134):
//   ROOT = E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\
//   - fresnelSlick / fresnelSlick2 ..................... common.fxh:2442-2458
//   - calculateBlinnPhong ............................. Lighting\lighting_common.fxh:361-364
//   - spec normalisation, Kd/Ks, spec BRDF ............ Lighting\lighting.fxh:1580-1610
//   - punctual local-light loop (attenuation+BRDF) .... Lighting\lighting_common.fxh:605-720
//   - calculateAmbient (hemisphere up/down) ........... Lighting\lighting_common.fxh:406-460
//   - naturalAmbient ................................. common.fxh:2463-2466
//   - dual-paraboloid env UV .......................... common.fxh:2482-2490
//   - CalculateReflection (reflect+env, Fresnel Kr) ... Lighting\lighting.fxh:886-915
//   - calculateReflection (env tweaks) ................ Lighting\lighting_common.fxh:470-505
//   - spec-map linearisation (specSamp.xy *= xy) ...... Lighting\lighting.fxh:799-820
//   - second specular layer ........................... Vehicles\vehicle_common.fxh:3587-3618
//   - vehicle PS composition (forward path) ........... Vehicles\vehicle_common.fxh:3628-3980
//   - vehicle "max" forward path ...................... Vehicles\vehicle_common.fxh:4218-4321
//
// VERIFIED against real compiled RAGE shaders (GTA IV, FusionShaders asm):
//   E:\SDKs\GTAIV.EFLC.FusionShaders\win32_30_nv8\deferred_lighting\deferred_lightingPS1.asm
//   - hemisphere ambient blend ........................ :555-568
//   - paraboloid-style env UV from view vector ......... :541-553
//   - N.L diffuse + Blinn spec with spec-map exponent .. :470-481, :559-593
//
// UNVERIFIED (documented RAGE behaviour / wiring choices, no source citation):
//   - glossiness -> Blinn-Phong exponent bridge (RAGE reads the exponent from
//     the specular map; our VS contract has no spec map).
//   - s1 sampled with this project's perspective env projection (our s1 is a
//     perspective render, not RAGE's dual-paraboloid atlas).
//   - the dynamic-sky IBL (s3) used as RAGE's "artificial" ambient probe.
//   - wet-road boost from COLOR1.a.
//   - CPV pre-light caveat: RAGE's CPV is raw material colour; buildingPBRVS
//     pre-lights it (see WIRING notes at the bottom of this header).
//
// -----------------------------------------------------------------------------
// VERTEX SHADER CONTRACT (buildingPBRVS-style, shaders/vs/buildingPBRVS.hlsl)
// -----------------------------------------------------------------------------
//   TEXCOORD0 = texture UV          TEXCOORD1 = WorldNormal
//   TEXCOORD2 = WorldPos           TEXCOORD3 = ViewDir (surface -> eye)
//   TEXCOORD4 = SunDir            TEXCOORD5 = CamNormal (unused here)
//   COLOR0    = CPV (RAGE surface_baseColor)
//   COLOR1    = {0,0,0, wetRoads}
//
// -----------------------------------------------------------------------------
// PIXEL CONSTANT CONTRACT (mirrors main_building in VehiclePBR_Modern.hlsl)
// -----------------------------------------------------------------------------
//   c0  surfProps   {ambientScale, dynamicLightScale, diffuseScale, prelitFlag}
//   c1  fxParams    {spec2Intensity, spec2Exponent, spec2DirLerp, lightMult}
//   c3  iblParams   {_, _, tanHalfFovX, tanHalfFovY}
//   c5  directCol   sun colour * intensity
//   c6-c11  lightCol[6]   local light colours
//   c13-c18 lightDir[6]  local light directions (world, from surface)
//   c19 matCol      material colour (timecycle)
//   c20 iblAmbient  {naturalAmbScale, ambientDownWrap, artificialExtScale, skySpecWeight}
//   c22 pbrParams   {glossiness, specularIntensity, specularFresnel, metallicness}
//                   -> MUST be uploaded through pipeUploadPBR() (AGENTS.md)
//   c24 ambientColor{xyz natural ambient lower hemisphere, w normalBuf enable}
//   c25-c27 viewRight/viewUp/viewFwd (world -> view rotation rows)
//   c28 skyParams   {xyz sky top colour (upper hemisphere probe), w skyReflect}
//   c47 envParams   {enable, reflectionIntensity, reflectionTweak, _}
//
// Samplers: s0 diffuse, s1 env reflection, s2 RAGE spec map, s3 dynamic-sky IBL.
//
// -----------------------------------------------------------------------------
// WIRING (later lanes; line numbers as of 2026-12-20, may shift)
// -----------------------------------------------------------------------------
//   resources/resource.h:~next free id
//       #define IDR_VEHICLEPBR_GTA5   258   // 258/259 free; 260+ is the AA family
//   resources/Resource.rc
//       IDR_VEHICLEPBR_GTA5   RCDATA "cso/VehiclePBR_GTA5.cso"
//   src/skygfx.h:1276
//       extern void *buildingPBRVS, *buildingPBRPS;
//         -> add  extern void *vehicleGTA5PS;
//   src/render/buildingPipe.cpp:23
//       void *buildingPBRPS;
//         -> add  void *vehicleGTA5PS;
//   src/render/pipelinecommon.cpp:1100
//       makePS(IDR_BUILDINGPBRPS, &buildingPBRPS);
//         -> add  makePS(IDR_VEHICLEPBR_GTA5, &vehicleGTA5PS);
//   src/render/buildingPipe.cpp:2769
//       void *meshPS = buildingPBRPS;
//         -> if (gta5Mode) meshPS = vehicleGTA5PS;
//   tools/fast_build.py: NO change needed - shader_dir.rglob('*.hlsl') (:421)
//       auto-lists this file as a single-entry shader (entry main). Until the
//       IDR row exists the build prints "Skipping 1 shader(s) with no IDR entry"
//       (:522-529) and does not fail.
//
// -----------------------------------------------------------------------------
// SM3.0 notes (docs/plans/dx9-sm30-limits.md, docs/plans/sm30-optimization-rules.md)
// -----------------------------------------------------------------------------
//   - the 6-light loop is [unroll]ed: ps_3_0 has NO dynamic constant indexing.
//   - every texture fetch is unconditional and outside varying flow control,
//     so no gradient op is ever inside a branch (section 6 of the limits doc).
//   - all normalize() calls are zero-length guarded; all pow() bases saturate()d.
// =============================================================================

// =============================================================================
// Quality - the shared tier system (shaders/include/quality.hlsli)
// -----------------------------------------------------------------------------
// This file used to own a private GTA5_QUALITY switch (1 = high, 0 = low). It is
// now a compatibility alias for SKYGFX_QUALITY:
//
//   GTA5_QUALITY   SKYGFX_QUALITY             gates in this file
//   0              SKYGFX_QUALITY_LOW   (0)   2 local lights, no sky-spec probe,
//                                             no second specular lobe
//   1 (default)    SKYGFX_QUALITY_HIGH  (2)   6 local lights, sky-spec probe,
//                                             second specular lobe
//
// Precedence: an explicit /DSKYGFX_QUALITY=<tier> wins; otherwise GTA5_QUALITY
// (default 1) selects the tier, so /DGTA5_QUALITY=0|1 keeps working. Individual
// features can still be forced (/DSFX_ENV_REFLECTION=0, /DSFX_LIGHT_SPECULAR=0,
// /DSFX_CLUSTER_LIGHTS=1, ...).
// =============================================================================
#ifndef GTA5_QUALITY
#define GTA5_QUALITY 1          // legacy name: 1 = high, 0 = low
#endif

#ifndef SKYGFX_QUALITY
    #if GTA5_QUALITY
        #define SKYGFX_QUALITY 2    // SKYGFX_QUALITY_HIGH
    #else
        #define SKYGFX_QUALITY 0    // SKYGFX_QUALITY_LOW
    #endif
#endif

#include "../../include/quality.hlsli"

// 1 = RAGE dual-paraboloid env atlas; 0 = this project's perspective env render.
// Not a tier: it selects an env projection convention, so no shared SFX_* macro
// matches. Local name, candidate for quality.hlsli as SFX_ENV_DUAL_PARABOLOID.
#ifndef GTA5_ENV_DUALPARABOLOID
#define GTA5_ENV_DUALPARABOLOID 0
#endif
#ifndef SFX_GTA5_ENV_DUALPARABOLOID
    #define SFX_GTA5_ENV_DUALPARABOLOID GTA5_ENV_DUALPARABOLOID
#endif

// Light budget for the [unroll]ed local-light loop. The loop is the only
// "many lights" feature here, so it follows the shared forward+ switch
// (SFX_CLUSTER_LIGHTS, ON at HIGH+). No shared macro names a light COUNT:
// candidate for quality.hlsli as SFX_LIGHT_COUNT.
#if SFX_CLUSTER_LIGHTS
    #define GTA5_NUM_LIGHTS 6
#else
    #define GTA5_NUM_LIGHTS 2
#endif

#define GTA5_PI          3.14159265
#define GTA5_EPS         1e-7
#define GTA5_MAX_SPECEXP 512.0

// =============================================================================
// Resources - same slots as main_building so this can replace IDR_BUILDINGPBRPS
// =============================================================================
sampler2D diffuseTex : register(s0);
sampler2D envMapTex  : register(s1);
sampler2D specMapTex : register(s2);
sampler2D iblTex     : register(s3);

float4 surfProps    : register(c0);
float4 fxParams     : register(c1);
float4 iblParams    : register(c3);
float4 directCol    : register(c5);
float4 lightCol[6]  : register(c6);
float3 lightDir[6]  : register(c13);   // c12 (directDir) is unread here: the VS
                                      // contract already hands us SunDir
float4 matCol       : register(c19);
float4 iblAmbient   : register(c20);
float4 pbrParams    : register(c22);   // c23 (paintNoise) is unread: no dirt layer
float4 ambientColor : register(c24);
float3 viewRight    : register(c25);
float3 viewUp       : register(c26);
float3 viewFwd      : register(c27);
float4 skyParams    : register(c28);
float4 envParams    : register(c47);

// =============================================================================
// Input - must stay in sync with buildingPBRVS' output list
// =============================================================================
struct GTA5_PS_INPUT
{
    float2 texcoord0   : TEXCOORD0;
    float3 WorldNormal : TEXCOORD1;
    float3 WorldPos    : TEXCOORD2;
    float3 ViewDir     : TEXCOORD3;
    float3 SunDir      : TEXCOORD4;
    float3 CamNormal   : TEXCOORD5;   // declared by the VS; unused here
    float4 color       : COLOR0;     // CPV
    float4 dayNight    : COLOR1;     // .a = wetRoads
};

// =============================================================================
// Small shared helpers
// =============================================================================
float3 GTA5_SafeNormalize(float3 v, float3 fallback)
{
    float len = length(v);
    return (len > GTA5_EPS) ? v / len : fallback;
}

// RAGE and the GTA SA world are Z-up: RAGE's ambient term uses normal.z
// (Lighting\lighting_common.fxh:418). The project's VehiclePBR_Modern.hlsl:158
// uses N.y for the same probe - see the lane report.
float GTA5_SkyElevation(float3 N)
{
    return saturate(N.z * 0.5 + 0.5);
}

// =============================================================================
// Fresnel - VERIFIED: common.fxh:2452-2458 (fresnelSlick) and :2442-2448
// (fresnelSlick2). NOTE the RAGE convention: the material constant is the
// GRAZING tint, so face-on reflectance is (1 - F0), i.e. a material fresnel of
// 0.96 means F(0 deg) = 0.04. Ported exactly, not "fixed" to textbook Schlick.
// =============================================================================
float GTA5_FresnelSlick(float F0, float angle)
{
    float n  = 1.0 - saturate(angle);
    float n2 = n * n;
    float n5 = n2 * n2 * n;          // n^5 in 3 mul (same slot cost as pow)
    return (1.0 - F0) + F0 * n5;
}

float2 GTA5_FresnelSlick2(float2 F0, float2 angle)
{
    float2 n  = 1.0 - saturate(angle);
    float2 n2 = n * n;
    float2 n5 = n2 * n2 * n;
    return (1.0 - F0) + F0 * n5;
}

// =============================================================================
// Blinn-Phong - VERIFIED: Lighting\lighting_common.fxh:361-364
//   return pow(saturate(dot(N, H) + 1e-8), exponent + 1e-8);
// =============================================================================
float GTA5_BlinnPhong(float3 N, float3 H, float exponent)
{
    return pow(saturate(dot(N, H) + 1e-8), exponent + 1e-8);
}

// Specular normalisation - VERIFIED: Lighting\lighting.fxh:1595
//   specNormalisation = (2 + specularExponent) / 8
float GTA5_SpecNormalisation(float exponent)
{
    return (2.0 + exponent) * 0.125;
}

// =============================================================================
// Punctual attenuation - VERIFIED: Lighting\lighting_common.fxh:372-400
// (distanceFalloff / angularFalloff). Our c13-c18 lights are directional and
// carry no radius/cone, so main passes (1, 1); a future point-light path passes
// the real values.
// =============================================================================
float GTA5_DistanceFalloff(float distSqr, float invMaxDistSqr, float exponent)
{
    return pow(saturate(1.0 - distSqr * invMaxDistSqr), exponent);
}

float GTA5_AngularFalloff(float angle, float coneScale, float coneOffset)
{
    return saturate(angle * coneScale + coneOffset);
}

// =============================================================================
// Environment UVs
// =============================================================================
// VERIFIED: common.fxh:2482-2490 - RAGE dual-paraboloid atlas mapping.
// The atlas is 2x1: front hemisphere in .xy, back hemisphere in .zw for R.z<=0.
float2 GTA5_DualParaboloidUV(float3 R, float scale)
{
    float4 fb = float4(0.75, 0.5, 0.25, 0.5)
              - float4(-0.25, 0.5, 0.25, 0.5) * R.xyxy
              / (scale * (1.0 + abs(R.zzzz)));
    return (R.z > 0.0) ? fb.xy : fb.zw;
}

// Project convention (VehiclePBR_Modern.hlsl:174-180): s1 is a D3D9
// perspective render from the camera, so project the world reflection vector
// through the view basis and the main camera's half-FOV tan (iblParams.zw).
// UNVERIFIED as RAGE: RAGE uses dual-paraboloid/spherical/cubemap instead.
float2 GTA5_EnvUV(float3 R)
{
#if SFX_GTA5_ENV_DUALPARABOLOID
    return GTA5_DualParaboloidUV(R, 1.0);
#else
    float3 Rv = float3(dot(R, viewRight), dot(R, viewUp), dot(R, viewFwd));
    float  rz = max(abs(Rv.z), 1e-3);            // floor: divide can never blow up
    return saturate(float2(
        0.5 + 0.5 * clamp(Rv.x / (rz * max(iblParams.z, 1e-7)), -1.0, 1.0),
        0.5 - 0.5 * clamp(Rv.y / (rz * max(iblParams.w, 1e-7)), -1.0, 1.0)));
#endif
}

// =============================================================================
// The RAGE punctual BRDF - VERIFIED: Lighting\lighting.fxh:1580-1610
// (GetLightValues) + Lighting\lighting_common.fxh:361-364, 692-699.
//
//   EdotN  = saturate(dot(V, N))
//   f      = fresnelSlick2(fresnel.xx, float2(EdotN, HdotL))
//   Kd     = 1 - specularIntensity * f.x
//   Ks     = specularIntensity
//   spec   = blinnPhong(N,H,exp) * f.y * specNorm * Ks * NdotL
//   diff   = NdotL * Kd
//
// Returns lightColor * attenuation * (diffuseColor*diff + spec).
// Kd is returned for the ambient/reflection energy split (RAGE passes it to
// calculateAmbient and uses Kr = 1-Kd for calculateReflection).
// =============================================================================
float3 GTA5_PunctualBRDF(
    float3 N, float3 V, float3 L,
    float3 lightColor, float attenuation, float3 diffuseColor,
    float specIntensity, float fresnel, float specExponent,
    out float Kd)
{
    float NdotL = saturate(dot(N, L));
    float NdotV = saturate(dot(N, V));

    float3 Hv = V + L;
    float  hLen = length(Hv);
    float3 H = (hLen > GTA5_EPS) ? Hv / hLen : N;
    float  HdotL = saturate(dot(H, L));

    float2 f = GTA5_FresnelSlick2(fresnel.xx, float2(NdotV, HdotL));

    Kd = 1.0 - specIntensity * f.x;

    float blinn = GTA5_BlinnPhong(N, H, specExponent);
    float spec  = blinn * f.y * GTA5_SpecNormalisation(specExponent) * specIntensity * NdotL;

    return lightColor * attenuation * (diffuseColor * NdotL * Kd + spec);
}

// =============================================================================
// Hemisphere ambient - VERIFIED: Lighting\lighting_common.fxh:406-460 and
// common.fxh:2463-2466.
//   downMult  = max(0, (N.z + wrap) / (1 + wrap))
//   natural   = gLightNaturalAmbient0 * downMult + gLightNaturalAmbient1
//   ambient   = (natural + artificial) * Kd * diffuseColor
// The "artificial" exterior probe is our dynamic-sky capture (UNVERIFIED
// mapping: RAGE reads it from constants).
// =============================================================================
float3 GTA5_Ambient(
    float3 N, float3 skyProbe, float3 diffuseColor, float Kd,
    float naturalScale, float artificialScale)
{
    float wrap = iblAmbient.y;
    float downMult = max(0.0, (N.z + wrap) / (1.0 + wrap));

    // Natural: upper hemisphere probe (sky top) fading to the lower probe.
    float3 natural = skyParams.rgb * downMult + ambientColor.rgb;

    // Artificial: dynamic-sky capture at this normal.
    float3 artificial = skyProbe * artificialScale;

    return (natural * naturalScale + artificial) * Kd * diffuseColor;
}

// =============================================================================
// Environment reflection - VERIFIED: Lighting\lighting.fxh:886-915
// (CalculateReflection) and Lighting\lighting_common.fxh:470-505
// (calculateReflection):
//   R  = normalize(reflect(-V, N))
//   reflectedLight = env(R) * reflectivePower
//   reflectedLight *= max(naturalAmbientScale, artificialAmbientScale)
//   reflectedLight  = lerp(refl/PI, refl, saturate(specExp/563))
//   return reflectedLight * Kr      (Kr = 1 - Kd)
// =============================================================================
float3 GTA5_EnvSpecular(
    float3 envSample, float3 skySpecSample,
    float specExponent, float Kr,
    float naturalScale, float artificialScale)
{
    float3 refl = envSample * envParams.y;                 // reflectivePower
    refl *= max(naturalScale, artificialScale);
    refl  = lerp(refl / GTA5_PI, refl, saturate(specExponent / 563.0));

    // IBL specular: dynamic-sky sample along the reflection vector, Fresnel
    // weighted. Project addition, UNVERIFIED vs RAGE (RAGE's reflection is the
    // env atlas only).
    refl += skySpecSample * saturate(envParams.w) * saturate(Kr);

    return refl * Kr;
}

// =============================================================================
// MATERIAL DERIVATION
// =============================================================================
// VERIFIED pieces: spec map linearisation (lighting.fxh:799-801),
// intensity/exponent modulation (:811-820).
// UNVERIFIED bridge: glossiness -> Blinn-Phong exponent. RAGE gets the exponent
// from the specular map times a material falloff; our VS contract has no spec
// map, so the standard GGX<->Blinn-Phong relation is used instead.
float GTA5_SpecExponentFromGloss(float gloss)
{
    float rough = 1.0 - saturate(gloss);
    float alpha = max(rough * rough, 1e-3);        // GGX alpha = roughness^2
    float exp   = 2.0 / (alpha * alpha) - 2.0;     // standard Blinn-Phong match
    return clamp(exp, 1.0, GTA5_MAX_SPECEXP);
}

// =============================================================================
// MAIN
// =============================================================================
float4 main(GTA5_PS_INPUT IN) : COLOR
{
    // ---- Geometry ----
    float3 N = GTA5_SafeNormalize(IN.WorldNormal, float3(0.0, 0.0, 1.0));
    float3 V = GTA5_SafeNormalize(IN.ViewDir,     float3(0.0, 0.0, 1.0));
    float3 L = GTA5_SafeNormalize(IN.SunDir,      float3(0.0, 0.0, -1.0));

    float3 R = GTA5_SafeNormalize(reflect(-V, N), N);

    // ---- Texture fetches: ALL unconditional, outside any varying branch ----
    float4 diff     = tex2D(diffuseTex, IN.texcoord0);
    float4 specSamp = tex2D(specMapTex, IN.texcoord0);
    float3 skyProbe = tex2D(iblTex, float2(0.5, GTA5_SkyElevation(N))).rgb;
    float3 envProbe = tex2D(envMapTex, GTA5_EnvUV(R)).rgb;
// QUALITY GATE (quality.hlsli SFX_ENV_REFLECTION, ON at MEDIUM+): the second
// IBL fetch along the reflection vector. SFX_ENV_REFLECTION == 0 (LOW) reuses
// the normal's probe instead of paying a second fetch.
#if SFX_ENV_REFLECTION
    float3 skySpec  = tex2D(iblTex, float2(0.5, GTA5_SkyElevation(R))).rgb;
#else
    float3 skySpec  = skyProbe;
#endif

    // ---- RAGE spec map: VERIFIED lighting.fxh:799-801 (specSamp.xy *= xy) ----
    specSamp.xy *= specSamp.xy;
    // Guard for an unbound s2 (reads 0,0,0,1): keep neutral instead of killing
    // all specular. UNVERIFIED vs RAGE, which always binds the map.
    float specMapValid = step(1e-4, specSamp.x + specSamp.y + specSamp.z);

    // ---- Material ----
    float gloss     = saturate(pbrParams.x);
    float specInt   = saturate(pbrParams.y);
    float fresnel   = saturate(pbrParams.z);
    float specExp   = GTA5_SpecExponentFromGloss(gloss);

    specInt *= lerp(1.0, specSamp.x, specMapValid);            // VERIFIED :811-820
    fresnel *= lerp(1.0, 1.0 - specSamp.z, specMapValid);      // VERIFIED :814-817
    specExp *= lerp(1.0, max(specSamp.y, 0.1), specMapValid);  // VERIFIED :811-820

    // ---- Diffuse albedo: RAGE surface_diffuseColor * surface_baseColor ----
    // VERIFIED: Vehicles\vehicle_common.fxh:3480-3486 (base color factor).
    float3 cpv = IN.color.rgb;
    float3 diffuseColor = diff.rgb * cpv * matCol.rgb * surfProps.z;

    // CPV master scale: RAGE uses surface_baseColor.r for both ambient scales
    // (Vehicles\vehicle_common.fxh:3492-3493).
    float baseScale = saturate(IN.color.r);
    float naturalScale    = baseScale * iblAmbient.x;
    float artificialScale = baseScale * iblAmbient.z;

    // ---- Sun (directional) ----
    float3 sunColor = directCol.rgb * fxParams.w;
    float KdSun;
    float3 lit = GTA5_PunctualBRDF(N, V, L, sunColor, 1.0, diffuseColor,
                                  specInt, fresnel, specExp, KdSun);

    // ---- Local lights: [unroll] REQUIRED (no dynamic c# indexing in ps_3_0) ----
    [unroll]
    for (int i = 0; i < GTA5_NUM_LIGHTS; i++)
    {
        float3 Lc = -lightDir[i];
        float3 lc = lightCol[i].rgb;
        // Black-light skip: no light contributes nothing, and this keeps the
        // unrolled body from running the full BRDF for empty slots.
        if (dot(lc, lc) > 1e-6)
        {
            float NdotLc = saturate(dot(N, Lc));
            if (NdotLc > 0.0)
            {
                float KdL;
                lit += GTA5_PunctualBRDF(N, V, Lc, lc, 1.0, diffuseColor,
                                        specInt, fresnel, specExp, KdL);
            }
        }
    }

    // ---- Second specular layer ----
    // VERIFIED: Vehicles\vehicle_common.fxh:3587-3618 and :3826-3869.
// QUALITY GATE (quality.hlsli SFX_LIGHT_SPECULAR, ON at MEDIUM+): the closest
// shared switch for an extra Blinn-Phong lobe (quality-tiers.md section 4.6).
// SFX_CLEARCOAT is the semantic long-term home but is ULTRA-gated, which would
// drop this lobe at the default tier.
#if SFX_LIGHT_SPECULAR
    {
        float3 L2 = lerp(L, float3(0.0, 0.0, -1.0), saturate(fxParams.z));
        float3 H2v = V + L2;
        float  h2Len = length(H2v);
        float3 H2 = (h2Len > GTA5_EPS) ? H2v / h2Len : N;
        float  spec2 = GTA5_BlinnPhong(N, H2, max(fxParams.y, 1.0)) * fxParams.x;
        lit += spec2 * matCol.rgb * directCol.rgb;
    }
#endif

    // ---- Ambient ----
    float3 ambient = GTA5_Ambient(N, skyProbe, diffuseColor, KdSun,
                                 naturalScale, artificialScale);

    // ---- Environment reflection ----
    // Wet roads (COLOR1.a, project convention) lifts reflection coverage.
    // UNVERIFIED: RAGE wetness is not this simple.
    float wet = saturate(IN.dayNight.a);
    float Kr  = saturate(1.0 - KdSun) * lerp(1.0, 1.35, wet);
    float3 reflection = GTA5_EnvSpecular(envProbe, skySpec, specExp, Kr,
                                        naturalScale, artificialScale);

    // ---- Composite ----
    float3 color = lit + ambient + reflection;

    // Alpha: texture alpha * CPV alpha (main_building convention).
    return float4(max(color, 0.0), saturate(diff.a * IN.color.a));
}
