// ============================================================================
// quality.hlsli - the ONE place that translates a quality tier into the
// feature macros the shaders gate on.
// ----------------------------------------------------------------------------
// This owns the SFX_LIGHT_* switches that shaders/include/gta5/RageLighting.hlsl
// used to derive locally (RAGE_LIGHTING_QUALITY 0/1/2 + RAGE_LIGHT_* overrides),
// and mirrors the structure of Atom's ShaderQualityOptions.azsli:13-73
// (a quality enum with each feature enabled by a tier comparison).
//
// DESIGN RULES
//   * PURE MACROS. No uniforms, no registers, no samplers, no functions and no
//     GPU state are declared here, so the file can be included by ps_3_0 and
//     vs_3_0 alike, before or after any other include.
//   * Every macro is #ifndef-guarded: a build can override the tier
//     (/DSKYGFX_QUALITY=0) or any single feature (/DSFX_SSS=0) without editing
//     this file or the shaders.
//   * After preprocessing each SFX_* macro is the integer 0 or 1, so it is
//     valid both in `#if SFX_SSS` and in HLSL arithmetic (`float k = SFX_SSS;`).
//
// TIERS
//   SKYGFX_QUALITY_LOW     0
//   SKYGFX_QUALITY_MEDIUM  1
//   SKYGFX_QUALITY_HIGH    2   <- default (matches RAGE_LIGHTING_QUALITY = 2)
//   SKYGFX_QUALITY_ULTRA   3
//
// FEATURE TABLE (threshold = lowest tier at which the feature is ON)
//   Macro                 From    Consumer(s) in this tree
//   SFX_SSS               MEDIUM  shaders/ps/SSS_Blur.hlsl,
//                                 shaders/ps/SkinSSS.hlsl,
//                                 shaders/vs/ps2BuildingSSSVS.hlsl,
//                                 shaders/ps/Water_Parallax.hlsl (SSS crest)
//   SFX_ENV_REFLECTION    MEDIUM  shaders/ps/CarPaint_Reflections.hlsl,
//                                 shaders/ps/VehiclePaint_GTAIV.hlsl,
//                                 shaders/include/PBR_Common.hlsl
//                                 (PBR_EnvComposite)
//   SFX_SOFT_CUTOUT       MEDIUM  shaders/ps/TreeAlpha.hlsl
//                                 (kCutoutBandLo/kCutoutBandHi stipple band)
//   SFX_CLUSTER_LIGHTS    HIGH    shaders/include/PBRSharedPS.hlsl
//                                 (ClusterResolve2; consumers
//                                 VehiclePBR_Modern.hlsl main/main_rubber and
//                                 BuildingPBRPS.hlsl main_building),
//                                 src/render/forwardplus.cpp
//   SFX_MULTI_WAVE        HIGH    shaders/vs/Water_VS.hlsl (two Gerstner waves),
//                                 shaders/include/VegBend.hlsl (wave sums)
//   SFX_PAINT_RAMP        HIGH    shaders/ps/VehiclePBR_Modern.hlsl paint tint
//                                 (PBR_EnvComposite paint argument); no
//                                 dedicated ramp lookup exists yet - reserved
//   SFX_CLEARCOAT         ULTRA   shaders/ps/VehiclePaint_GTAIV.hlsl
//                                 (spec2Params.z = clearCoatStrength)
//   SFX_LIGHT_SPECULAR    MEDIUM  shaders/include/gta5/RageLighting.hlsl
//                                 (Blinn-Phong lobe in RAGE_ShadePointLight /
//                                 RAGE_ShadeDirectionalLight)
//   SFX_LIGHT_SPOT        MEDIUM  shaders/include/gta5/RageLighting.hlsl
//                                 (cone term in RAGE_SpotAttenuation)
//   SFX_LIGHT_CULL_PLANE  MEDIUM  shaders/include/gta5/RageLighting.hlsl
//                                 (cull-plane reject in RAGE_Point/SpotAttenuation)
//   SFX_LIGHT_CLOUD_SHADOW HIGH   shaders/include/gta5/RageLighting.hlsl
//                                 (cloud multiply in RAGE_ShadowTerm)
//   SFX_LIGHT_BACKLIGHTING always shaders/include/gta5/RageLighting.hlsl
//                                 (back-face flip in RAGE_ShadeDirectionalLight)
//
// RAGE LIGHTING PRECEDENCE
//   The RAGE lighting model keeps its legacy tier name RAGE_LIGHTING_QUALITY
//   (0 = fast, 1 = standard, 2 = high) and its per-feature RAGE_LIGHT_*
//   overrides. Each SFX_LIGHT_* is resolved with this precedence:
//     explicit SFX_LIGHT_* > explicit RAGE_LIGHT_* > tier
//   where the tier is an explicit RAGE_LIGHTING_QUALITY if a build sets it,
//   otherwise SKYGFX_QUALITY. RageLighting.hlsl still defines the compatibility
//   aliases RAGE_LIGHTING_QUALITY = SKYGFX_QUALITY and
//   RAGE_QUALITY_FAST/STANDARD/HIGH = SKYGFX_QUALITY_LOW/MEDIUM/HIGH.
//
// USAGE
//   #include "quality.hlsli"
//   #if SFX_SSS
//       ...
//   #endif
// ============================================================================
#ifndef SKYGFX_QUALITY_INCLUDED
#define SKYGFX_QUALITY_INCLUDED

// ---- Tier constants --------------------------------------------------------
#define SKYGFX_QUALITY_LOW     0
#define SKYGFX_QUALITY_MEDIUM  1
#define SKYGFX_QUALITY_HIGH    2
#define SKYGFX_QUALITY_ULTRA   3

// ---- Selected tier (override from the build with /DSKYGFX_QUALITY=<tier>) ---
#ifndef SKYGFX_QUALITY
    #define SKYGFX_QUALITY SKYGFX_QUALITY_HIGH
#endif

// ---- Feature switches ------------------------------------------------------
// Each is ON at/above its threshold and OFF below; force one with /DSFX_<name>=0|1.

// SSS: separable blur + skin/water subsurface terms.
#ifndef SFX_SSS
    #define SFX_SSS (SKYGFX_QUALITY >= SKYGFX_QUALITY_MEDIUM)
#endif

// Environment reflection: env cube sample + Fresnel composite.
#ifndef SFX_ENV_REFLECTION
    #define SFX_ENV_REFLECTION (SKYGFX_QUALITY >= SKYGFX_QUALITY_MEDIUM)
#endif

// Soft cutout: stippled alpha band instead of a hard alpha test.
#ifndef SFX_SOFT_CUTOUT
    #define SFX_SOFT_CUTOUT (SKYGFX_QUALITY >= SKYGFX_QUALITY_MEDIUM)
#endif

// Forward+ clustered point lights (tile resolve + light loop).
#ifndef SFX_CLUSTER_LIGHTS
    #define SFX_CLUSTER_LIGHTS (SKYGFX_QUALITY >= SKYGFX_QUALITY_HIGH)
#endif

// Multi-wave water/vegetation motion (second Gerstner wave).
#ifndef SFX_MULTI_WAVE
    #define SFX_MULTI_WAVE (SKYGFX_QUALITY >= SKYGFX_QUALITY_HIGH)
#endif

// Paint ramp: per-pixel car-paint tint/ramp.
#ifndef SFX_PAINT_RAMP
    #define SFX_PAINT_RAMP (SKYGFX_QUALITY >= SKYGFX_QUALITY_HIGH)
#endif

// Clearcoat: extra specular lobe on top of the base material.
#ifndef SFX_CLEARCOAT
    #define SFX_CLEARCOAT (SKYGFX_QUALITY >= SKYGFX_QUALITY_ULTRA)
#endif

// ---- RAGE lighting switches ------------------------------------------------
// Migrated from gta5/RageLighting.hlsl. Precedence per feature:
//   explicit SFX_LIGHT_* > explicit RAGE_LIGHT_* > tier
// The tier is the legacy RAGE_LIGHTING_QUALITY when a build sets it (same
// 0/1/2 scale), otherwise SKYGFX_QUALITY.
#ifndef SFX_LIGHT_TIER
    #ifdef RAGE_LIGHTING_QUALITY
        #define SFX_LIGHT_TIER RAGE_LIGHTING_QUALITY
    #else
        #define SFX_LIGHT_TIER SKYGFX_QUALITY
    #endif
#endif

// Blinn-Phong specular in the punctual path.
#ifndef SFX_LIGHT_SPECULAR
    #ifdef RAGE_LIGHT_SPECULAR
        #define SFX_LIGHT_SPECULAR RAGE_LIGHT_SPECULAR
    #else
        #define SFX_LIGHT_SPECULAR (SFX_LIGHT_TIER >= SKYGFX_QUALITY_MEDIUM)
    #endif
#endif

// Spot cone term.
#ifndef SFX_LIGHT_SPOT
    #ifdef RAGE_LIGHT_SPOT
        #define SFX_LIGHT_SPOT RAGE_LIGHT_SPOT
    #else
        #define SFX_LIGHT_SPOT (SFX_LIGHT_TIER >= SKYGFX_QUALITY_MEDIUM)
    #endif
#endif

// Cull-plane reject for punctual lights.
#ifndef SFX_LIGHT_CULL_PLANE
    #ifdef RAGE_LIGHT_CULL_PLANE
        #define SFX_LIGHT_CULL_PLANE RAGE_LIGHT_CULL_PLANE
    #else
        #define SFX_LIGHT_CULL_PLANE (SFX_LIGHT_TIER >= SKYGFX_QUALITY_MEDIUM)
    #endif
#endif

// Cloud-shadow multiply inside the shadow term.
#ifndef SFX_LIGHT_CLOUD_SHADOW
    #ifdef RAGE_LIGHT_CLOUD_SHADOW
        #define SFX_LIGHT_CLOUD_SHADOW RAGE_LIGHT_CLOUD_SHADOW
    #else
        #define SFX_LIGHT_CLOUD_SHADOW (SFX_LIGHT_TIER >= SKYGFX_QUALITY_HIGH)
    #endif
#endif

// Back-lighting: no tier gate, on at every quality level.
#ifndef SFX_LIGHT_BACKLIGHTING
    #ifdef RAGE_LIGHT_BACKLIGHTING
        #define SFX_LIGHT_BACKLIGHTING RAGE_LIGHT_BACKLIGHTING
    #else
        #define SFX_LIGHT_BACKLIGHTING 1
    #endif
#endif

#endif // SKYGFX_QUALITY_INCLUDED
