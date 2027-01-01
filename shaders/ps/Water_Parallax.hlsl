// Water_Parallax.hlsl - Water surface shading (ps_3_0)
//
// FOUR STYLE ENTRY POINTS (compiled via tools/fast_build.py multi_entry,
// one CSO per style — selecting waterStyle in the INI switches the shader
// entry + constant preset in waterPipe.cpp, NOT a separate draw path):
//   main_xbox -> Water_Parallax.cso   (Xbox/PS2-style core — the rewritten base)
//   main_iv   -> Water_IV.cso         (GTA IV look, water-refs.md IV recipe)
//   main_v    -> Water_V.cso          (GTA V / RAGE look, water-refs.md V recipe)
//   main_gta5 -> Water_GTA5.cso        (dedicated RAGE port: the real GTA V
//                                      water shader sources, see WaterGTA5)
// One shared VS (Water_VS.hlsl) for all styles.
//
// SHARED CORE (all styles, the rewritten base):
//  * Geometry: flat by default; Water_VS can displace the plane with Gerstner
//    waves, OPT-IN via INI waterWaveHeight (default 0 = flat, so the plane can
//    never cut through coast/land). Its analytic normal arrives as TEXCOORD6
//    and is BLENDED into each style's normal N before lighting (never
//    replacing the detail-normal path).
//  * Wave motion = scrolling normal
//    detail sampled from a real mip-mapped detail texture — kills the
//    sub-pixel sparkle of the old procedural hash noise at distance).
//  * Distance-based blend to a calm/smooth far look (normal strength,
//    specular power and refraction offset all fade with view distance).
//  * Fresnel-weighted reflection: sky(timecycle) tint + analytic sun glint on
//    the reflected ray, reflectivity < 1 — NEVER a chrome mirror (V damps its
//    reflection normal, IV caps fresnel). One shared reflection block in the
//    spine (WaterReflection) serves all three styles: only the fresnel recipe
//    differs between them.
//  * Depth-based shallow->deep colour + translucency + soft shore blending
//    from the scene depth copy (thickness = sceneZ - waterZ).
//
// TIMECYCLE LIGHTING (defect "night water glows white"):
//  the body colour is lit by the timecycle ambient/directional (c12/c13) like
//  every other lighting model in the project, instead of a hardcoded
//  brightness ramp. Daylight frames reproduce the authored timecyc water
//  colour ~1:1; night frames collapse to ambient + a sky-luminance share, and
//  every white additive term (sun spec, foam, sun pierce, underwater shimmer)
//  is gated by a day factor derived from the timecycle sky luminance — ambient
//  is pinned near 0 and directional is 255 in EVERY slot of this install's
//  timecycle, so neither can tell day from night, the sky can (same signal
//  pipelinecommon's night ceiling uses).
//
// VANILLA COLOUR + GENTLE FAR BLEND (defect "turquoise + dark horizon band"):
//  the body colour comes straight from the timecycle WaterRGBA (C++ side
//  applies SA's own x*0.65+0.27 quirk) and converges over the far half of the
//  distance ramp toward deep colour + timecycle horizon colour — a ramp, not
//  the old hard shallow->deep step; distant reflections ride the horizon
//  colour instead of collapsing to flat grey (the murky band).
//
// FRESNEL SPLIT (defects "one-sided water" + "day transparency not great
// enough at steep angles"): the composite is
//   result = F * envReflect + (1-F) * [ bodyT * waterBody + (1-bodyT) * scene ]
// instead of the old lerp(scene, surf, bodyOpacity) — which multiplied the
// reflection lobe by a DEPTH-driven opacity and so could never show both at
// once (shallow water: scene through everywhere incl. grazing; deep water:
// opaque at every angle incl. a noon view of the bottom). F is each style's
// fresnel (floored with Schlick where a style curve is face-on-biased, capped
// < 1 so it can never go chrome; from below it is the TIR curve); bodyT is the
// water volume along the VIEW PATH (WaterBodyOpacity: steep/short path = clear
// bottom in shallows, grazing/long path = opaque, deep = timecyc alpha), so
// noon-shallow water now reads through while deep water stays tinted.
// INI `waterFresnelSplit` (c11.w) = 0 rolls the whole composite back to the
// legacy lerp(scene, surf, opacity) form without touching anything else.
// Tier 0/1 have no scene copy: WaterSplitBlend hands the same split to the
// hardware SRCALPHA blend (reflection live, the framebuffer behind shows
// through the alpha) so the refraction term degrades instead of killing
// reflection and vice versa.
//
// QUALITY TIERS (INI waterQuality 0-3, uniform branch on c11.x — no dynamic
// loops, no dependent reads; the tier ONLY removes cost, every tier renders
// correctly):
//   0 = 1 normal layer + timecyc colour + vertex-alpha translucency only
//       (no scene/depth copies, no s0/s2 fetches; output alpha hardware
//        blends against the framebuffer = live translucency at zero cost)
//   1 = + dual scrolling normals + shallow->deep depth ramp
//   2 = + refraction/scene copy + depth copy sampling + foam + shore blend
//   3 = + sun pierce + extra fine normal layer x3.7 + wide 5-tap shore depth
// Independent COMPILE-TIME tier (quality.hlsli SKYGFX_QUALITY, default HIGH):
// SFX_SSS gates the SSS crest scatter (WaterSSS) - ON at MEDIUM+, compiled out
// below it. The runtime waterQuality branch above is unchanged either way.
// The depth copy (PostFX_CopyDepthToTexture) only runs on the C++ side when
// tier >= 2; when it is unavailable the shader falls back to a distance
// driven column estimate so the ramp stays monotonic and artifact-free.
// PARTIAL depth (c8.z = 2, the quarter-res depth-prepass alias: PBR meshes
// only, clear = far) is clamped per-pixel in WaterColumnSetup - only samples
// near the water surface are trusted (shore junctions keep their foam/fade),
// far-clear "no info" pixels use the distance-graded fallback column.
//
// VIEW FROM BELOW (defects "underwater refraction/caustics wrong at some
// angles", "ped through water not refracted", "seams from underwater"):
//  SurfBase.below flags the camera being under the (flat, Z-up) surface. That
//  one flag drives: camera-facing normal flip (otherwise NdotV/fresnel collapse
//  to 0 and the underside renders as a solid mirror), the refraction offset
//  direction (the depth delta sign reverses when looking up), the opacity
//  (near-clear face-on, mirror at grazing = TIR) and the underwater shimmer
//  sampled along the refracted view ray (angle-correct, not screen-locked).
//  Refraction itself is gated on "there is scene behind this pixel"
//  (thickness ramp) rather than the 2 m shore fade, so ANY geometry under the
//  surface — a swimmer 0.5 m down included — gets distorted, not just seabed.
//
// c0  = (time, waveSpeed, foamThreshold, foamSoftness)
// c1  = (normalStrength, tileScale, fresnelPower, reflectionStrength)
// c2  = (specularPower, specularIntensity, translucency, shoreFadeRange)
// c3  = (shallowR, shallowG, shallowB, deepRange)
// c4  = (deepR, deepG, deepB, waterAlpha)
// c5  = (screenW, screenH, 1/screenW, 1/screenH)
// c6  = (sunDirX, sunDirY, sunDirZ, 1)     <- timecycle sun direction (toward sun)
// c7  = (camPosX, camPosY, camPosZ, underwaterFog)
//       .w = INI waterUnderwaterFog (0..4, 0 = off): the underwater volume
//       fog density consumed by WaterUnderwaterVolume (xyz kept as the
//       legacy camPos upload; the PS no longer reads them).
// c8  = (nearClip, farClip, depthSrc, refractScale)
//       depthSrc: 0 = no depth source, 1 = full-res INTZ window-z (full scene
//       coverage), 2 = PARTIAL depth (quarter-res depth-prepass alias: PBR
//       building/vehicle meshes only, clear = 1.0 = far). The shader trusts a
//       2-source only near the water surface (WaterColumnSetup trust clamp) -
//       uncovered far-clear pixels carry NO scene info and must never read as
//       a kilometres-deep ocean.
// c9  = (skyTopR, skyTopG, skyTopB, 0)      <- timecycle sky reflection tint
// c10 = (skyBotR, skyBotG, skyBotB, 0)      <- timecycle horizon tint/fog colour
// c11 = (qualityTier, distFadeK, sunPierceScale, fresnelSplitFlag)
// c12 = (ambientR, ambientG, ambientB, skyLuma)   <- timecycle ambient + sky
// c13 = (dirR, dirG, dirB, dayFactor 0..1)        <- timecycle directional + day
// c14 = (bodyType, edgeBlend, foamScale, shoreScale)   <- water body contract
// c15 = (normScale, opacityScale, glitterScale, spare) <- water body contract
// c16 = (foamTexValid, foamTexWeight, softIsecGain, reflMix)
//       reflMix: reflection mix weight (INI waterReflectionMix, default 0.7)
// c17 = (refractValidGain, causticsScale, causticsSpeed, isecFoamGain)
//       refractValidGain: depth-validated wave refraction gain
//       causticsScale: caustics intensity (0 = off)
//       causticsSpeed: caustics anim scroll-rate multiplier
// c18 = (sssScale, reflNormalDamp, volumeDensity, volumeFresnelBias)
//       sssScale: crest-scatter scale (2.0, 0 = off)
//       reflNormalDamp: WaterProfile::reflNormalDamp, the reflection-normal
//         lerp toward flat. Slot .y was reserved; 0 reads as "unset" (stale
//         pipe binary) -> the documented V default 5/6 (WaterReflDamp).
//       volumeDensity/volumeFresnelBias: INTERIOR volume-fog density + F0
// c19 = (layer1Scale, layer2Scale, flow1U, flow1V)
// c20 = (flow2U, flow2V, layer1Amp, layer2Amp)
// c21 = (layerBlend, fineScale, fineWeight, crossWeight)
// c22 = (cellMaskPower, waveMix, foamGain, foamThresh)
//       c19-c22: the RESOLVED water-style profile (waterStyle profile merged
//       with the user overrides), 16 shader-mapped tunables packed in
//       WaterProfile declaration order (src/render/waterPipe.h). Uploaded by
//       waterPipe.cpp every draw from the same build that embeds this CSO.
//
// s0 = scene colour (refraction capture)            [tier >= 2]
// s1 = water detail normal map (RGB=normal, A=height; mip-mapped)
// s2 = scene depth copy (raw window-space z, R32F)  [tier >= 2]
//     source: full INTZ (c8.z = 1) or partial quarter-res prepass (c8.z = 2)
// s4 = caustic/foam tile (.r foam mask, .g/.b caustic web scales)

// Shared noise base: canonical hash + value noise (Noise.hlsl). Only the
// ALU-only helpers are used here - no s9 fetch, so this shader keeps working
// with the noise tile absent.
#include "../include/Noise.hlsl"
#include "../include/quality.hlsli"	// SFX_SSS (SKYGFX_QUALITY tier) - SSS crest gate

sampler2D sceneTex   : register(s0);
sampler2D detailTex  : register(s1);
sampler2D depthTex   : register(s2);
sampler2D foamTex    : register(s4);

uniform float4 timeParams   : register(c0);
uniform float4 waterParams  : register(c1);
uniform float4 specParams   : register(c2);
uniform float4 shallowColor : register(c3);
uniform float4 deepColor    : register(c4);
uniform float4 screenSize   : register(c5);
uniform float4 sunDir       : register(c6);    // (sun xyz, toward sun; w unused)
uniform float4 underwaterParams : register(c7); // (camPos xyz legacy, waterUnderwaterFog .w)
uniform float4 clipPlanes   : register(c8);
uniform float4 skyTopColor  : register(c9);
uniform float4 skyBotColor  : register(c10);
uniform float4 qualityParams : register(c11);   // (tier, distFadeK, pierceScale, fresnelSplit)
uniform float4 timeLight0    : register(c12);   // (ambient rgb, skyLuma)
uniform float4 timeLight1    : register(c13);   // (directional rgb, dayFactor)
uniform float4 bodyParams0   : register(c14);   // (bodyType, edgeBlend, foamScale, shoreScale)
uniform float4 bodyParams1   : register(c15);   // (normScale, opacityScale, glitterScale, spare)
uniform float4 waterFxParams  : register(c16);  // (foamTexValid, foamTexWeight, softIsecGain, reflMix)
uniform float4 waterFxParams2 : register(c17);  // (refractValidGain, causticsScale, causticsSpeed, isecFoamGain)
uniform float4 waterFxParams3 : register(c18);  // (sssScale, reflNormalDamp, volumeDensity, volumeFresnelBias)
// Resolved water-style profile (water-modes unification): style profile merged
// with the user overrides, packed in WaterProfile declaration order.
uniform float4 profileParams0 : register(c19);  // (layer1Scale, layer2Scale, flow1U, flow1V)
uniform float4 profileParams1 : register(c20);  // (flow2U, flow2V, layer1Amp, layer2Amp)
uniform float4 profileParams2 : register(c21);  // (layerBlend, fineScale, fineWeight, crossWeight)
uniform float4 profileParams3 : register(c22);  // (cellMaskPower, waveMix, foamGain, foamThresh)

struct VS_OUTPUT {
    float4 position  : POSITION;
    float2 texCoord  : TEXCOORD0;
    float4 worldPos  : TEXCOORD1;
    float3 viewDir   : TEXCOORD2;
    float3 lightDir  : TEXCOORD3;
    float4 screenPos : TEXCOORD4;
    float4 vtxColor  : COLOR0;
    float4 bodyData  : TEXCOORD5;   // (bodyType, bodyBlend, signed aspect, 0)
    float3 waveNormal : TEXCOORD6;  // analytic Gerstner normal from Water_VS
};

// D3D9 window-space z -> view-space z (LH):  z = n*f / (f - d*(f-n))
float LinearizeDepth(float depth, float near, float far)
{
    float denom = far - depth * (far - near);
    return (near * far) / max(denom, 1e-3);
}

// Per-pixel setup shared by all styles. V points surface -> camera.
struct SurfBase {
    float3 V, L, H;
    float2 screenUV;
    float  viewZ;      // clip w = view-space depth of the water surface
    float  dist;
    float  distFactor; // 0 = near/detailed, 1 = far/calm
    float  hazeT;      // horizon-haze ramp: 0 near, 1 at the far-clip cut
    float  vtxA;
    float  below;      // 1 = camera under the surface (V.z < 0, flat Z-up plane)
};

SurfBase WaterSetup(VS_OUTPUT IN)
{
    SurfBase S;
    // ---- Vectors (guard zero-length: NaN renders black in SM3.0) ----
    float vLen = max(length(IN.viewDir), 1e-7);
    float lLen = max(length(IN.lightDir), 1e-7);
    S.dist = vLen;
    S.V = -IN.viewDir / vLen;
    S.L = IN.lightDir / lLen;
    float3 hv = S.V + S.L;
    S.H = hv / max(length(hv), 1e-7);

    // ---- Screen UV: clip -> NDC [-1,1] -> texture [0,1] (v=0 = top row) ----
    float ndcW = max(IN.screenPos.w, 1e-7);
    float2 ndc = IN.screenPos.xy / ndcW;
    S.screenUV = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    S.viewZ = ndcW;

    // ---- Distance factor: near = detailed, far = calm/smooth ----
    // Smooth-out range ~12% of the far clip plane.
    float smoothRange = max(clipPlanes.y * 0.12, 10.0);
    S.distFactor = saturate(vLen / smoothRange);

    // ---- Horizon haze ramp (art pass: "flat navy wedge + hard horizon edge"
    //      at altitude) ----
    // distFactor saturates at 12% of the far clip, so from a helicopter the
    // ENTIRE visible ocean sat at distFactor = 1: one uniform far colour with a
    // hard edge where the water plane's far cut met the sky. hazeT is a much
    // longer ramp (detail ramp -> 75% of the far clip) that grades the body/
    // reflection colour into the timecycle horizon tint so distance still
    // varies across the visible wedge and the far cut dissolves into skyBot.
    float hazeRange = max(clipPlanes.y * 0.75, smoothRange + 10.0);
    S.hazeT = smoothstep(smoothRange, hazeRange, vLen);

    // Vertex alpha: SA buffers carry a per-quad fade — treat exact 0 as
    // "no fade" so an unpopulated alpha can never erase the whole water.
    float a = saturate(IN.vtxColor.a);
    S.vtxA = a > 0.001 ? a : 1.0;

    // Which side of the surface the camera is on: V points surface->camera on
    // a flat Z-up plane, so its Z sign is exact for every water quad height.
    S.below = S.V.z < 0.0 ? 1.0 : 0.0;
    return S;
}

// ============================================================================
// Timecycle lighting gates (defect 1: night water glowed white)
// ============================================================================

// Body lighting: ambient*waterColor + daylight*waterColor + directional tint —
// the shape every other lighting model uses. Normalised so a daylight frame
// reproduces the authored timecyc colour ~1:1 (vanilla match), while a night
// frame collapses to ambient + a sky-luminance share (dark, never a glow).
float3 WaterBodyLight(float3 waterCol, float NdotL)
{
    float dayF = saturate(timeLight1.w);
    float skyL = timeLight0.w;
    float3 lit = timeLight0.xyz * 1.5                    // ambient * colour
               + dayF * (0.74 + 0.16 * NdotL)            // daylight restore
               + (1.0 - dayF) * skyL * 3.0               // night: sky share
               + timeLight1.xyz * (dayF * NdotL * 0.10); // directional tint
    return waterCol * lit;
}

// Sun specular tint: timecycle directional colour gated by the day factor —
// an unlit white sun sheen can never be pumped into a night frame.
float3 WaterSpecTint(void)
{
    return timeLight1.xyz * lerp(0.12, 1.0, saturate(timeLight1.w));
}

// Foam is a white highlight too — same night gate, gentler (shore foam must
// stay readable at night, just not glow).
float WaterFoamGate(void)
{
    return lerp(0.40, 1.0, saturate(timeLight1.w));
}

// ============================================================================
// Detail-normal mip-amplitude restore (defect: one normal layer "turns
// transparent" and the effect is lost)
// ============================================================================
// Hardware mips average the normal map's XY toward 0, and the higher-frequency
// layer reaches a coarser mip level first — it used to fade out alone while
// the base layer was still live, taking the wave detail with it (worst in the
// IV preset, where that layer carries 5x the amplitude). Measure the fetch's
// own footprint in texels/pixel with ddx/ddy (ps_3_0, no dependent reads, no
// loops) and hand back a bounded amplitude boost: it only applies where the
// fetch is already smooth (>= 1 texel/pixel), so it cannot re-alias, and both
// layers keep contributing instead of one vanishing.
float LayerAmpRestore(float2 uv)
{
    float2 fp = float2(length(ddx(uv)), length(ddy(uv))) * 256.0; // 256px tile
    float blur = saturate(max(fp.x, fp.y) - 1.0);
    return 1.0 + 1.5 * blur;
}

// Gentle far blend (defect: hard shallow->deep / near->far seam, dark band at
// the horizon). Converge the body colour toward the authored deep colour mixed
// with the timecycle horizon colour (the fog colour distant water fades into)
// over distance. Without a depth copy the water column estimate is approximate
// and the body can go opaque-dark, so blend harder toward horizon/fog; with
// depth keep the gentler authored mix. hazeT (the long horizon ramp, see
// WaterSetup) then converges the result onto the timecycle horizon tint
// (skyBot - the sky's own horizon colour) so the water plane's far cut meets
// the sky with no hard edge and no flat uniform wedge.
float3 FarBlendWater(float3 waterCol, float distFactor, float hazeT)
{
    float farT = smoothstep(0.20, 1.0, distFactor);
    float hasDepth = clipPlanes.z > 0.5 ? 1.0 : 0.0;
    float fogMix = lerp(0.75, 0.35, hasDepth);
    float3 farCol = lerp(deepColor.rgb, skyBotColor.rgb, fogMix);
    float strength = lerp(1.0, 0.90, hasDepth);
    float3 c = lerp(waterCol, farCol, saturate(farT * strength));
    // Horizon dissolve: pre-light (skyBot is a timecycle colour, WaterBodyLight
    // then darkens it with the water at night - the water and the horizon band
    // stay consistent hour by hour).
    return lerp(c, skyBotColor.rgb, saturate(hazeT) * 0.92);
}

// Opacity of the sheet seen from UNDER the surface: near-clear face-on (you
// look straight up through it) and a mirror at grazing angles (total internal
// reflection). This is the BELOW-side reflectance of the fresnel split below —
// it is what hands the grazing angles to the reflection lobe while the steep
// angles stay transmissive, so refraction AND reflection are both live. Takes
// the caller's already-evaluated Schlick x^5 term: every entry computes it as
// a mul chain (3 muls, no ps_3_0 pow base clamp) and shares the result with F.
float WaterBelowOpacitySchlick(float schlick5)
{
    return saturate(0.12 + 0.88 * (0.02 + 0.98 * schlick5));
}

// Schlick reflectance (F0 = 0.02 water) from the x^5 term, and the below-water
// TIR opacity that reuses the same term. Both styles evaluate one x^5.
float WaterSchlick(float t5)
{
    return 0.02 + 0.98 * t5;
}

// ============================================================================
// Fresnel split composite (defect: "reflection and refraction work one at a
// time — but not both ways!")
// ============================================================================
// The old composite was  lerp(sceneBehind, surf, bodyOpacity)  with the
// reflection weight living INSIDE surf — so the depth-driven body opacity
// multiplied the reflection too, and the two lobes could never both be live:
//   * shallow/medium water: bodyOpacity ~0.4 => the scene behind showed through
//     at EVERY angle (grazing included, where it should be a mirror) and the
//     reflection read as ~40% of its intended strength;
//   * deep water: bodyOpacity ~0.94 at every angle => a steep noon view of the
//     bottom stayed opaque ("day transparency not great enough").
// Split instead (energy-conserving, both lobes live at every view direction,
// above AND below the surface):
//   result = F * reflectedEnv + (1-F) * [ bodyT * waterBody + (1-bodyT) * scene ]
//   F     = the style's fresnel reflectance (capped < 1: never chrome)
//   bodyT = how much water sits along the VIEW path (depth x view angle)
// ============================================================================
float3 WaterSplitOpaque(float3 behind, float3 reflectC, float3 bodyC,
                        float F, float bodyT, float3 highlights)
{
    float bt = saturate(bodyT);
    float3 transmit = lerp(behind, bodyC, bt);
    return reflectC * F + transmit * (1.0 - F) + highlights;
}

// Tier 0/1 have no scene copy, so the hardware SRCALPHA blend has to
// approximate the same split against the framebuffer. Weight w = F+(1-F)*bodyT
// and the source carries the rest, so src*w + dst*(1-w) is algebraically the
// opaque formula (highlights ride w so they cannot blow up in a near-clear
// pixel, where dividing by a tiny w would turn foam into a white line).
float4 WaterSplitBlend(float3 reflectC, float3 bodyC, float F, float bodyT,
                       float3 highlights)
{
    float bt = saturate(bodyT);
    float w = saturate(F + (1.0 - F) * bt);
    float3 A = reflectC * F + bodyC * (1.0 - F) * bt + highlights * saturate(w * 4.0);
    float invW = 1.0 / max(w, 1e-4);
    return float4(saturate(A * invW), w);
}

// Water-volume opacity along the VIEW path through the water. This is the
// "day transparency" curve: a steep (noon) view takes a short path through the
// volume => the bottom reads clearly in the shallows; a grazing view takes a
// long path => the sheet goes opaque; deep water saturates to the authored
// timecyc alpha (vanilla-like). deepRange/2 (c3.w) is the half-opacity column.
// Under water there is no layer between the eye and the surface (we are inside
// it), so the body lobe is 0 there — fresnel alone decides, which is what makes
// the above-water world refract cleanly while the grazing TIR mirrors.
float WaterBodyOpacity(float thickness, float NdotV, float frontFade,
                       float vtxA, float below)
{
    float pathLen = thickness / max(NdotV, 0.12);   // guarded: grazing clamp
    float halfCol = max(shallowColor.w * 0.5, 0.5);
    float t = 1.0 - exp2(-pathLen / halfCol);       // 2^-x, x>=0 -> (0,1]
    t *= deepColor.w * specParams.z;                // timecyc alpha x translucency
    t *= saturate(1.0 - frontFade * 0.85);          // junction: reproduce the scene
    t *= saturate(vtxA);
    t *= (1.0 - saturate(below));
    return saturate(t);
}

// Reflection lobe (F) + transmission lobe (bodyT) of the fresnel split, shared
// by all three style bodies. F is the style reflectance or the TIR curve from
// below, gated by the refraction gate and the waterline junction fade; bodyT is
// how much water sits along the view path. Returns (F, bodyT).
float2 WaterSplitLobes(float thickness, float NdotV, float frontFade, float vtxA,
                       float below, float belowOp, float reflAmt, float rGate,
                       float opac)
{
    float F = (below > 0.5) ? belowOp : reflAmt;
    F *= rGate * saturate(1.0 - frontFade * lerp(0.85, 0.5, below));
    float bodyT = saturate(WaterBodyOpacity(thickness, NdotV, frontFade, vtxA, below)
                           * opac);
    return float2(F, bodyT);
}

// Water-column thickness (metres of water below this pixel) + the near-
// junction fade where ANOTHER surface (land or water drawn in an earlier
// buffer flush) meets this one + the centre-tap scene view-z (so a PARTIAL
// depth caller can decide how far to trust the sample). Only fetches depth
// when tier >= 2 AND a depth source is live (clipPlanes.z); when no depth
// source exists the caller (WaterColumnSetup) provides a distance-graded
// estimate instead of faking thickness from viewZ (viewZ is surface distance,
// not water depth, and saturates to "full deep" within metres -> flat dark
// wedge at altitude).
// Returns (thickness, frontFade, sceneZ).
float3 SampleWaterColumn(float2 screenUV, float waterViewZ, float tier)
{
    if(clipPlanes.z < 0.5)
        return float3(0.0, 0.0, 0.0);

    float2 px = screenSize.zw;
    float z0 = tex2D(depthTex, screenUV).x;
    float zmin = z0;
    if(tier >= 3){
        // Centre + 4-tap cross min (tier 3 "wider shore sampling"): the
        // closer neighbour depth pulls the fade in and blends the junction
        // instead of leaving a hard pop line.
        float z1 = tex2D(depthTex, screenUV + float2( px.x, 0)).x;
        float z2 = tex2D(depthTex, screenUV + float2(-px.x, 0)).x;
        float z3 = tex2D(depthTex, screenUV + float2(0,  px.y)).x;
        float z4 = tex2D(depthTex, screenUV + float2(0, -px.y)).x;
        zmin = min(min(min(z0, z1), min(z2, z3)), z4);
    }

    float sceneZ = LinearizeDepth(z0, clipPlanes.x, clipPlanes.y);
    float thickness = max(sceneZ - waterViewZ, 0.0);
    float frontFade = saturate((waterViewZ - LinearizeDepth(zmin, clipPlanes.x, clipPlanes.y))
                               / max(specParams.w, 1e-3));
    return float3(thickness, frontFade, sceneZ);
}

// Refraction gate: 0 exactly at the waterline (reproduce the scene behind, no
// smear onto land), 1 by ~0.33 m of water. Deliberately NOT the 2 m shore fade
// — any geometry under the surface (a swimmer, a rock 0.5 m down) must refract,
// not only the seabed.
float RefractGate(float thickness)
{
    return saturate(thickness * 3.0);
}

// Per-pixel water column state shared by all three style bodies. Pure unpack
// struct: the fields keep the bodies' local names, so the shading algebra is
// textually unchanged.
struct WaterColumn {
    float thickness;   // metres of water along the view ray (0 when no copy)
    float frontFade;   // junction fade where another surface meets this one
    float deepFactor;  // shallow->deep colour ramp
    float shoreFade;   // shore band width (pinned to 1 at tier < 2)
    float rGate;       // refraction gate (caustics, offset, F junction)
};

WaterColumn WaterColumnSetup(VS_OUTPUT IN, SurfBase S, float tier, float bodyShore)
{
    WaterColumn C;

    // ---- Robust no-info column (shared by the no-depth path and by every
    //      untrusted sample of a PARTIAL depth source) ----
    // NOT viewZ: viewZ is surface distance, not water depth, and saturates to
    // "full deep" within metres - that turned high-altitude/distant water into
    // a flat dark-navy wedge with a hard horizon edge. The estimate is
    // DISTANCE-GRADED like a coastal profile: modest near the camera
    // (shallows / inland lakes read translucent teal-green) growing to a real
    // deep column with distance (open water reads DEEP BLUE, the V intent),
    // so the body opacity and the deep ramp both behave like the real-depth
    // path instead of a flat teal field.
    float baseCol = max(shallowColor.w * 0.30, 1.5);
    float deepCol = max(shallowColor.w * 2.0, 40.0);
    float distGrade = saturate(S.distFactor * 1.25);
    float fbThick = lerp(baseCol, deepCol, distGrade);
    float fbDeep = (tier >= 1)
        ? smoothstep(0.0, 1.0, fbThick / max(shallowColor.w, 1e-3))
        : 0.45;

    C.thickness = fbThick;
    C.deepFactor = fbDeep;
    C.frontFade = 0.0;

    float depthSrc = clipPlanes.z;   // 0 none | 1 full INTZ | 2 partial prepass
    bool hasDepth = depthSrc > 0.5;
    if(tier >= 2 && hasDepth){
        float3 col = SampleWaterColumn(S.screenUV, S.viewZ, tier);
        float trust = 1.0;
        if(depthSrc > 1.5){
            // ---- PARTIAL depth clamp (art pass: flat teal polygons, dithered
            //      speckle, hard diagonal seams) ----
            // The quarter-res depth prepass covers PBR building/vehicle meshes
            // ONLY and clears to far (1.0). Read as full-screen depth those
            // pixels made every uncovered patch a kilometres-deep ocean (flat
            // navy wedge) or, at the coverage edges, per-pixel garbage
            // (quarter-res speckle, crisp polygon-shaped colour patches).
            // Trust a sample only while it sits within a water-column span
            // below the surface (real junctions - seawalls, piers, hulls -
            // keep their shore fade/foam); far-clear and deep-miss samples
            // fall back to the robust column above.
            float span = max(shallowColor.w * 4.0, 80.0);
            trust = saturate(1.0 - max(col.z - S.viewZ, 0.0) / span);

            // ---- Near-camera untrusted-depth fallback (shore/terrain not in
            //      the PBR prepass) ----
            // When trust is ~0 there is NO real scene depth for this pixel
            // (typical on sand/shore: prepass is far-clear). The distance-
            // graded fake column has no junction signal (frontFade=0), so a
            // close-up sheet meets the beach with a hard geometric edge.
            // Soften only the JUNCTION weights near the camera (frontFade,
            // below) — never the column itself: shrinking the column made
            // the transmission lobe collapse and the refracted sand take
            // over the whole surface (see BODY FLOOR). Far open water keeps
            // the normal distance-graded fallback (nearCam -> 0) and trusted
            // pixels (trust -> 1) are unchanged.
            float untrusted = 1.0 - trust;
            float nearCam = saturate(1.0 - S.distFactor * 3.0);
            float soften = untrusted * nearCam;

            // ---- BODY FLOOR (defect: "entire water surface renders as flat
            //      beige/sand, looks like dry sand") ----
            // The first version of this fallback SHRANK the fake column
            // (fbThick -> ~2.4 m, fbDeep -> 0.12) to thin the near-camera
            // sheet. With waterUseTimecycle=0 (alpha 1.0) and translucency
            // 1.25 that dropped WaterBodyOpacity's transmission lobe from
            // ~0.5 to ~0.2, so the split composite
            //   F*env + (1-F)*[ bodyT*body + (1-bodyT)*scene ]
            // became ~70% REFRACTED SCENE — the sand behind the sheet — and
            // the whole near surface read as dry sand. There is no scene
            // depth for an untrusted partial-prepass pixel at all, so the
            // column cannot be derived from it: floor it at a real
            // open-water column instead of collapsing it. The distance grade
            // above still wins further out (it crosses the floor at ~34 m),
            // trusted samples still win via the lerp below, and the
            // near-camera JUNCTION soften (frontFade) is kept — it is what
            // stops the sheet reading as a hard-edged slab.
            float fbFloor = max(shallowColor.w * 0.9, 15.0);
            fbThick = max(fbThick, fbFloor);
            // Re-derive the shallow->deep ramp from the floored column so the
            // body colour grades with the restored thickness (the old
            // lerp(fbDeep, 0.12, soften) collapse made the body the pale
            // shallow tint at the same time the scene leaked through).
            fbDeep = smoothstep(0.0, 1.0, fbThick / max(shallowColor.w, 1e-3));

            // Junction/edge soften only: thin the JUNCTION weights, never the
            // column itself. 0.25 caps the bodyT/F cost at ~21%.
            C.frontFade = 0.25 * soften;
        }
        C.thickness = lerp(fbThick, col.x, trust);
        C.frontFade = max(C.frontFade, col.y * trust);
        float realDeep = smoothstep(0.0, 1.0, col.x / max(shallowColor.w, 1e-3));
        C.deepFactor = lerp(fbDeep, realDeep, trust);
    }
    C.shoreFade = saturate(C.thickness / max(specParams.w * bodyShore, 1e-3));
    if(tier < 2 || !hasDepth) C.shoreFade = 1.0;
    // One refraction gate per pixel: the caustics band, the refraction offset
    // and the F junction gate all use the same saturate(thickness*3).
    C.rGate = RefractGate(C.thickness);
    return C;
}

// Sun mirror image on the reflected ray: R aligned with the sun gets a broad
// glow plus a tight core, as mul-chain powers (8 and 32, no pow). Day-gated and
// above-water only (from below the reflection is the underwater volume, not
// the sky). c6 is the timecycle sun direction (toward the sun), uploaded every
// water draw; a zero/stale uniform leaves the glint exactly 0 (length guard).
float WaterSunGlint(float3 R, float below, float dayF)
{
    float sunLen = max(length(sunDir.xyz), 1e-7);
    float sc = saturate(dot(R, sunDir.xyz / sunLen));
    float s2 = sc * sc;
    float s4 = s2 * s2;
    float s8 = s4 * s4;
    float s16 = s8 * s8;
    float s32 = s16 * s16;
    return (s8 * 0.25 + s32 * 0.75) * dayF * (1.0 - below);
}

// Timecycle sky reflection tint along reflect(-V, N) plus the sun glint above.
// World is Z-up so the horizon->zenith blend rides the reflected ray's Z
// component. From below the reflected ray points down into the water, so the
// environment it sees is the underwater volume (timecycle deep colour), not
// the sky. Distant reflections converge on the HORIZON colour (timecycle sky
// bottom = the fog colour the far field fades into) instead of collapsing to
// flat grey — the grey collapse is what turned the horizon band murky green.
// hazeT (the long horizon ramp) finishes the convergence so the reflection
// lobe at the far cut IS the horizon colour — no hard line against the sky.
float3 SkyReflection(float3 N, float3 V, float distFactor, float hazeT, float below, float dayF)
{
    float3 R = reflect(-V, N);
    float skyBlend = saturate(R.z);
    float3 skyReflect = lerp(skyBotColor.rgb, skyTopColor.rgb, skyBlend);
    // Sun mirror image, tinted by the timecycle directional colour (the same
    // light the speculars use). Bounded: at most 0.5 * the directional colour.
    skyReflect += timeLight1.xyz * WaterSunGlint(R, below, dayF) * 0.5;
    float3 underEnv = lerp(deepColor.rgb, skyBotColor.rgb, 0.35);
    // Night-visible underside reflection floor (same reason as
    // WaterUnderwaterVolume): the underneath lobe must read as dark water
    // from below at night, not pure black. Daytime (deepCol > floor) unchanged.
    underEnv = max(underEnv, shallowColor.rgb * 0.12);
    skyReflect = lerp(skyReflect, underEnv, below);
    // Without depth copy the body can read too dark; push the reflection/env
    // toward the horizon fog colour more aggressively so distant water meets sky.
    float fogAmt = (clipPlanes.z > 0.5) ? 0.45 : 0.75;
    float3 env = lerp(skyReflect, skyBotColor.rgb, saturate(distFactor * fogAmt));
    return lerp(env, skyBotColor.rgb, saturate(hazeT) * 0.90);
}

// Underwater shimmer (camera below the surface) — the "caustics" path.
// Reuses the height channel of the primary detail tap every style already
// fetches (t1.w). `below` is per-pixel (varying) flow control, and a tex2D
// with a temp UV inside it has undefined gradients (SM3.0 rule 2), so sharing
// the existing tap is the fix instead of branching a second fetch. Day-gated
// (there is no light to focus at night) and deliberately subtle; below = 0
// keeps it exactly 0, so the flat/above-water output is unchanged.
float WaterUnderShimmer(float height, float dayF, float below)
{
    float h = saturate(height);
    float h2 = h * h;
    return h2 * h2 * h * 0.20 * dayF * below;   // pow(h,5) as muls, no pow clamp
}

// White highlights of the composite, shared by all three style bodies: sun
// specular, foam, sun pierce, caustics, SSS crest scatter and the underwater
// shimmer, each already night-gated by its own term.
float3 WaterHighlights(float spec, float foam, float pierce, float caus,
                       float sss, float height, float dayF, float below)
{
    return spec * float3(1.0, 0.97, 0.9) * WaterSpecTint()
         + float3(0.85, 0.9, 0.95) * foam
         + float3(1.0, 0.97, 0.85) * pierce
         + float3(1.0, 0.97, 0.88) * caus
         + timeLight1.xyz * sss
         + float3(0.85, 0.92, 1.0) * WaterUnderShimmer(height, dayF, below);
}

// Tier-3 sun pierce (V recipe: pow(saturate(dot(refract(V,lerp(N,N0,.5),
// 1/1.5),-Sun)),2) * saturate(depth/10)) — the view ray continued into the
// water aligned with the sun's underwater propagation direction. Zero on
// total internal reflection (refract returns a zero vector).
float SunPierce(float3 V, float3 N, float3 L, float thickness)
{
    // Guarded: N can point straight down (below-water flip), so the midpoint
    // toward up can be exactly zero-length -> NaN -> black in SM3.0.
    float3 NmidV = lerp(N, float3(0.0, 0.0, 1.0), 0.5);
    float3 Nmid = NmidV / max(length(NmidV), 1e-7);
    float3 rd = refract(-V, Nmid, 1.0 / 1.5);
    float rdLen = length(rd);
    if(rdLen < 1e-4)
        return 0.0;
    float a = saturate(dot(rd / rdLen, -L));
    return a * a * saturate(thickness * 0.1);
}

// ============================================================================
// Water feature helpers (c14-c18 gates, s4 caustic tile)
// ============================================================================

// Soft-intersection feather (Cry Water.cfx softIsec shaping adapted to our
// depth copy): depthDiff IS the water column thickness already fetched from
// the depth copy. Where the water is shallow over geometry (piers, seawalls,
// the shoreline) the foam band widens/feathers; deep water leaves it
// untouched. 0 at the exact intersection line (thickness 0), 0 in deep water,
// peaking at softIsec = 0.5 (the x4 restores the peak to 1.0). All divides
// guarded; saturate of a squared saturated base -> NaN-safe.
float WaterSoftIsec(float thickness, float range)
{
    float softIsec = saturate(0.75 * max(thickness, 0.0) / max(range, 1e-3));
    return saturate(softIsec - softIsec * softIsec) * 4.0;
}

// ---------------------------------------------------------------------------
// C4 wave-foam parity ("water has waves ... foam"): whitecaps on steep waves
// ---------------------------------------------------------------------------
// Analytic wave-slope gate. waveNormal (TEXCOORD6) is the UNIT Gerstner normal
// from Water_VS: XY is the slope direction, |XY| the slope magnitude. On a flat
// plane (waterWaveHeight = 0) the VS emits exactly (0,0,1) -> |XY| = 0 -> this
// is exactly 0, so every SLOPE-boosted multiplier built from it below is
// exactly 1.0 (the flat-water slope response stays bit-identical to the
// pre-feature shader; the foam NOISE breakup in WaterFoamWave is deliberately
// always-on now - see water-foam-blend). saturate keeps a hugely steep normal
// from over-driving the foam; the gain maps the real slopes (amp * k, a few
// 1e-2) onto 0..1.
float WaterWaveSlope(float3 waveNormal)
{
    return saturate(length(waveNormal.xy) * 8.0);
}

// Foam whitecap modulation: steeper analytic waves -> more foam, broken up by
// a small world-anchored noise instead of a solid band.
// water-foam-blend: the noise breakup is now ALWAYS on. It used to be gated by
// slopeT, so on flat water (waterWaveHeight = 0 -> slopeT = 0) the lerp
// returned exactly 1.0 and the shore band rendered as a solid smooth white
// strip ("pasted white paint" - the 07:19 dawn complaint). The breakup now
// runs at every slope: 0.55 + 0.90*nz (range 0.55..1.45, MEAN ~1.0), giving
// the band lacy texture and soft, noise-dithered edges that melt into the
// water colour while keeping the night (23-05) average foam level unchanged.
// The slope BOOST stays gated ((1 + 0.8*slopeT) is exactly 1.0 on flat
// water), so WaterWaveSlope keeps its documented flat-plane semantics
// and wave crests still read as extra foam on top of the breakup.
float WaterFoamWave(float3 waveNormal, float2 worldXY, float time)
{
    float slopeT = WaterWaveSlope(waveNormal);
    float2 nuv = worldXY * 0.35 + float2(0.05, -0.037) * time;
    // ALU-only shared value noise (Noise.hlsl): used instead of the s4 foam
    // tile because s4 is only VALID when the caustics bake ran (c16.x =
    // needRT && g_foamTex && causOn) - fetching a possibly-unbound sampler is
    // exactly what the s2/clipPlanes.z guard avoids.
    float nz = NoiseValueNoise(nuv);
    float breakup = lerp(0.55 + 0.90 * nz, 0.70 + 0.90 * nz, slopeT);
    return (1.0 + 0.8 * slopeT) * breakup;
}

// Reflection mix weight (c16.w = INI waterReflectionMix, default 0.7):
// moderate global reduction of the reflection lobe. 0/unset (older pipe
// binary + new shader mismatch) -> the caller's fallback, so a stale pipe can
// never zero the lobe.
float WaterReflMix(float fallback)
{
    return waterFxParams.w > 1e-4 ? saturate(waterFxParams.w) : fallback;
}

// ============================================================================
// Shared reflection block (all three style bodies)
// ============================================================================
// What each body used to repeat: the TIR opacity from below, the style fresnel
// floored by the physical Schlick curve, the reflectivity cap, the INI
// reflection mix, the damped reflection normal and the environment tint (sun
// glint included). Only the style fresnel RECIPE differs, so it is an argument.
//
// Profile fields this block reads: WaterProfile::reflNormalDamp via c18.y
// (WaterReflDamp below). The reflection mix is not a WaterProfile field at
// all (INI c16.w, WaterReflMix).
#define WATER_REFL_DAMP_V (5.0 / 6.0)   // WaterProfile::reflNormalDamp, style V

// Reflection-normal damp (c18.y = the resolved WaterProfile::reflNormalDamp,
// packed by water_upload.cpp). The slot used to be reserved, so a stale pipe
// binary leaves it 0: the macro above is the documented default for that case
// (the V/GTA5 profile value - the only styles that read this helper). Same
// 0-reads-as-unset guard idiom as WaterReflMix. An explicit 0 override is
// indistinguishable from unset and falls back to the default; damp is a lerp
// weight in [0,1] where 0 means "no damp".
float WaterReflDamp()
{
    return waterFxParams3.y > 1e-4 ? waterFxParams3.y : WATER_REFL_DAMP_V;
}

struct WaterReflect {
    float3 sky;      // environment reflection tint (sun glint included)
    float  amt;      // reflection lobe weight above water
    float  belowOp;  // TIR opacity from below (the below-side lobe)
};

// t5   = (1 - NdotV)^5, the caller's shared Schlick term
// styleAmt = the style's fresnel recipe already multiplied by the c1.w cap
// reflDamp = reflection normal lerp toward flat (profile reflNormalDamp)
WaterReflect WaterReflection(float3 N, SurfBase S, float t5, float styleAmt,
                             float reflDamp, float dayF)
{
    WaterReflect R;
    float schlick = WaterSchlick(t5);
    // Style curve floored by the physical Schlick curve (a face-on-biased
    // recipe can never starve grazing angles), capped by the reflectivity
    // (c1.w), then weighted by the INI reflection mix (c16.w): 1.0 = the
    // authored per-style strength.
    R.amt = saturate(max(styleAmt, schlick * waterParams.w)) * WaterReflMix(1.0);
    R.belowOp = WaterBelowOpacitySchlick(t5);
    // Reflection normal: lerped toward the flat plane by the profile's
    // reflNormalDamp (anti-chrome). From below the flat reference must be the
    // camera-facing side too, or the reflection goes dead. Guarded: N equal to
    // -flatN makes the lerp zero-length -> NaN -> black in SM3.0.
    float3 flatN = S.below > 0.5 ? float3(0.0, 0.0, -1.0) : float3(0.0, 0.0, 1.0);
    float3 reflN = lerp(N, flatN, reflDamp);
    reflN /= max(length(reflN), 1e-7);
    R.sky = SkyReflection(reflN, S.V, S.distFactor, S.hazeT, S.below, dayF);
    return R;
}

// Depth-validated wave refraction (RAGE water_common.fxh `cannotRefract`
// port, screen-space form). The refract UV was only CLAMPED to the screen: at
// screen edges the clamp stretches the last texel row/column across the whole
// offset (edge smear), and an offset sample that lands on geometry IN FRONT of
// the water surface bleeds that geometry into the sheet. Returns 1 = the
// refracted sample is a valid scene sample, 0 = the caller fades refraction to
// the base water colour. Smooth in both failure modes:
//   * OFF-SCREEN: fade over the distance the clamp had to move the sample
//     (~4% of the screen -> fully invalid).
//   * DEPTH MISMATCH: the scene at the (clamped) refracted position sits in
//     FRONT of the water surface -> fully invalid 0.2 m in front of it. At and
//     behind the surface (incl. the waterline, thickness ~ 0) the sample stays
//     VALID so the junction keeps reproducing the scene behind.
// The depth term only runs when the s2 depth copy is live (clipPlanes.z) —
// s2 is unbound when the copy failed, so an ungated fetch would read a null
// sampler. The CALLER scales the fade by the c17.x gate: gate 0 -> the fade
// is exactly 0 -> pre-feature sample bit-identical.
float WaterRefractValid(float2 rawUV, float waterViewZ)
{
    float2 clamped = clamp(rawUV, float2(0.001, 0.001), float2(0.999, 0.999));
    float2 off = abs(rawUV - clamped);
    float offT = saturate(max(off.x, off.y) * 24.0);
    float depthOK = 1.0;
    if(clipPlanes.z > 0.5){
        float z = LinearizeDepth(tex2D(depthTex, clamped).x,
                                 clipPlanes.x, clipPlanes.y);
        // valid at/behind the surface, fully invalid 0.2 m in front of it.
        depthOK = saturate(1.0 + (z - waterViewZ) * 5.0);
    }
    return saturate((1.0 - offT) * depthOK);
}

// Caustics (CryEngine WaterCausticsPass.cfi port). Cry's recipe: 2 scrolling
// taps + sharpen `c = saturate(5.65*c - 4.66); c *= c` + the PB_time rate
// stack + RGB dispersion. Fetch budget is one: BOTH caustic fields ride the
// s4 tile (.g = ridged fBm "web", .b = a second ridged scale) and come back in
// ONE fetch at a world-anchored scrolling UV. The rate stack becomes a single
// scroll (c17.z speed); the RGB dispersion is folded into the call-site warm
// tint. Callers gate the result by tier >= 2 + day + the shallow band;
// c17.y = 0 -> exactly 0 (pre-feature bit-identical).
// water-foam-blend: the sharpen is SOFTENED (see the constants below) and the
// term is trimmed to 0.5 - the shipped Cry constants threshold the ridged web
// at n.x > 0.824 and square it, i.e. near-binary white lace with hard edges
// that composited as white paint on a bright frame.
float WaterCaustics(float2 wxy, float time, float speed)
{
    float2 uv = wxy * 0.065 + float2(0.028, -0.017) * (time * speed);
    // Footprint anti-alias fade (same doctrine as LayerAmpRestore): the web
    // is high frequency and the Cry sharpen turns sub-pixel fetches into grey
    // dithered speckle on distant shallows. Fade the term out once the tile
    // spans more than ~1.5 texels per pixel; identity 1.0 whenever the fetch
    // is comfortably filtered (near water unchanged).
    float2 fp = float2(length(ddx(uv)), length(ddy(uv))) * 256.0;
    float aliasFade = 1.0 - saturate((max(fp.x, fp.y) - 1.5) / 3.0);
    float2 n = tex2D(foamTex, uv).gb;
    // Softened sharpen (water-foam-blend): 5.65/-4.66 (threshold n.x > 0.824,
    // ramp width 0.177) -> 2.5/-1.5 (threshold 0.60, width 0.40, ~2.3x
    // gentler). Same lace STRUCTURE, but the ridges fade in gradually instead
    // of snapping to white; the 0.5 trim caps the term so caustics read as a
    // subtle subsurface shimmer layer even at full shallow-band coverage.
    float c = saturate(2.5 * n.x - 1.5);
    c = c * c;                               // squared falloff (softer ramp)
    return c * (0.55 + 0.45 * n.y) * aliasFade * 0.5;
}

// SSS crest scatter (Cry Water.cfx:1202-1210): refract += SSS * EdotL^2 *
// (fog*Sun) * waveHeight * softIsec, SubSurfaceScatteringScale = 2.0. V and L
// are both surface-outward, so EdotL = dot(V,L) peaks when the camera looks
// toward the sun. Pure ALU (dot + WaterSoftIsec), no fetches, no divides. The
// CALLER gates on tier >= 2 + day + above-water and tints with the timecycle
// directional; c18.x = 0 -> the term is exactly 0.
//
// QUALITY GATE (quality.hlsli SFX_SSS, ON at MEDIUM+): the crest term is
// compiled out below MEDIUM.
float WaterSSS(float3 V, float3 L, float waveH, float thickness, float range)
{
#if SFX_SSS
    float edotl = saturate(dot(V, L));
    float crest = saturate(waveH);
    float isec  = WaterSoftIsec(thickness, range);
    return waterFxParams3.x * edotl * edotl * crest * isec;
#else
    // SFX_SSS == 0 (SKYGFX_QUALITY < MEDIUM): cheapest correct path - no SSS
    // crest scatter. Returning exactly 0 is what the c18.x = 0 uniform gate
    // already produces, so the caller's algebra, the composite and every other
    // water term are unchanged; the dot / soft-intersection ALU is not emitted.
    return 0.0;
#endif
}

// INTERIOR volume/surface split (Cry WaterVolume.cfx): INTERIOR bodies
// (pools) want opaque-tinted volume fog, not the ocean sheet. The weight is
// BodyContract::interior (exclusive code-2 weight, 0 when c18.z = 0), so the
// lerps below stay identity outside pools (pre-feature bit-identical).

// Branchless Cry volume fog:
//   waterVolumeFog = exp2(-density * volumeDepth)        (opaque within ~1 m)
//   bias-Schlick fresnel F0 = volumeFresnelBias           (calm, anti-chrome)
// applied to the body colour + body-opacity + reflection lobes in place.
float3 WaterApplyInterior(float3 waterCol, float thickness, float NdotV,
                          inout float bodyT, inout float F, float w)
{
    float density = max(waterFxParams3.z, 1e-4);
    float volOp   = saturate(1.0 - exp2(-density * max(thickness, 0.0)));
    float3 volCol = lerp(waterCol, deepColor.rgb, volOp);
    float f0      = saturate(waterFxParams3.w);
    float vt      = saturate(1.0 - NdotV);
    float vt2     = vt * vt;
    float volFres = saturate(f0 + (1.0 - f0) * (vt2 * vt2 * vt)) * 0.85;
    bodyT = lerp(bodyT, volOp,   w);
    F     = lerp(F,     volFres, w);
    return lerp(waterCol, volCol, w);
}

// ============================================================================
// Body-type contract (waterBodyClassify -> PS side)
// ============================================================================
// The CPU pass classifies each water quad (OCEAN/SHALLOW/INTERIOR/RIVER/POND/
// LAKE) and writes (bodyType, edgeBlend) into the Im3D vertex normal;
// Water_VS forwards it as TEXCOORD5 = (bodyType, edgeBlend, aspect, 0).
// Draw-level fallback/override:
//   c14 = (bodyType, edgeBlend, foamScale, shoreScale)
//   c15 = (normScale, opacityScale, glitterScale, spare)
// c14.z..c15.z are OPTIONAL C++ fine-tune multipliers: 0 = unset = 1.0.
// Codes: 0=OCEAN 1=SHALLOW/SHORE 2=INTERIOR/POOL 3=RIVER 4=POND 5=LAKE.
//
// VANILLA GUARD (never-regress): when TEXCOORD5 AND c14/c15 are all zero
// (classification off / plain water.dat planes) B.active = 0 and every
// derived scale is pinned to exactly 1.0 — the shading algebra is the
// pre-contract one, bit for bit. A code outside the enum range (undefined
// interpolator garbage, NaN — NaN fails both comparisons) also forces
// active = 0.
struct BodyContract {
    float active;     // 0 = vanilla path (all contract data zero)
    float foam;       // foam amount multiplier
    float shore;      // shore-fade range multiplier (<1 = tighter band)
    float norm;       // normal strength multiplier
    float opac;       // body opacity multiplier
    float glitter;    // sun-glitter multiplier (spare: no consumer here)
    float interior;   // INTERIOR weight (peaks on code 2), 0 when volume off
};

// 0-unset convention: an optional multiplier of exactly 0 means "not
// uploaded" and resolves to the neutral 1.0.
float BodyScaleOr(float v, float def)
{
    return v > 1e-4 ? v : def;
}

BodyContract WaterBodyContract(VS_OUTPUT IN)
{
    BodyContract B;
    float4 dv = IN.bodyData;   // per-vertex (scheme 1)
    float4 p0 = bodyParams0;   // draw-level (quad-level scheme / override)
    float4 p1 = bodyParams1;

    // All-zero guard: no per-vertex code/blend and no draw constants.
    float mag = abs(dv.x) + abs(dv.y)
              + abs(p0.x) + abs(p0.y) + abs(p0.z) + abs(p0.w)
              + abs(p1.x) + abs(p1.y) + abs(p1.z) + abs(p1.w);
    B.active = mag > 1e-4 ? 1.0 : 0.0;

    // Per-vertex code/blend win when present; c14 is the draw-level fallback.
    float type = abs(dv.x) > 1e-4 ? dv.x : p0.x;
    float edge = abs(dv.y) > 1e-4 ? dv.y : p0.y;

    // Sanity: a code outside the enum = garbage interpolator (the VS side of
    // this contract may not land in the same build) -> vanilla.
    B.active *= (type >= -0.25 && type <= 5.25) ? 1.0 : 0.0;
    B.active *= (edge >= -0.25 && edge <= 1.25) ? 1.0 : 0.0;

    // Per-code step weights. Interpolated fractional codes at quad borders
    // (two neighbouring bodies sharing a vertex row) blend smoothly between
    // the two tables instead of stepping. The old version materialised the
    // six EXCLUSIVE weights (c0..c5 = differences of these steps) and then
    // table-dotted them; the telescoped form below is the same polynomial
    // with the exclusive weights never materialised: 5 mad per table instead
    // of 6 mul + 5 add, and 6 fewer weight subtracts.
    float isShore = saturate(type);         // type >= 1
    float isPool  = saturate(type - 1.0);   // type >= 2
    float isRiver = saturate(type - 2.0);   // type >= 3
    float isPond  = saturate(type - 3.0);   // type >= 4
    float isLake  = saturate(type - 4.0);   // type >= 5

    // Per-body deviation table (1.00 = style default), written as the running
    // delta between neighbouring codes so each row is base + Σ delta*step:
    //            foam  shore  norm  opac  glitter
    // OCEAN  0:  1.00  1.00   1.00  1.00  1.00
    // SHORE  1:  1.45  0.70   1.00  1.20  1.00  (strong band, tight fade)
    // POOL   2:  0.15  0.80   0.55  1.15  0.60  (calm, near-clear, still)
    // RIVER  3:  1.20  0.85   0.90  1.00  0.80
    // POND   4:  0.45  0.90   0.70  1.05  0.70
    // LAKE   5:  0.80  1.00   0.85  1.00  0.90
    // Edge ramp: body deviations fade back to the style default at quad
    // borders so neighbouring quads of different bodies cannot seam.
    float w = saturate((abs(dv.y) > 1e-4 || abs(p0.y) > 1e-4) ? edge : 1.0);
    float foamT = 1.00 + isShore * 0.45 + isPool * -1.30 + isRiver * 1.05
                       + isPond * -0.75 + isLake * 0.35;
    float shoreT = 1.00 + isShore * -0.30 + isPool * 0.10 + isRiver * 0.05
                        + isPond * 0.05 + isLake * 0.10;
    float normT  = 1.00 + isPool * -0.45 + isRiver * 0.35 + isPond * -0.20
                       + isLake * 0.15;
    float opacT  = 1.00 + isShore * 0.20 + isPool * -0.05 + isRiver * -0.15
                        + isPond * 0.05 + isLake * -0.05;
    float glitT  = 1.00 + isPool * -0.40 + isRiver * 0.20 + isPond * -0.10
                       + isLake * 0.20;
    B.foam    = lerp(1.0, foamT, w);
    B.shore   = lerp(1.0, shoreT, w);
    B.norm    = lerp(1.0, normT, w);
    B.opac    = lerp(1.0, opacT, w);
    B.glitter = lerp(1.0, glitT, w);

    // INTERIOR weight (exclusive code-2 weight, 0 when the volume feature is
    // off), decoded ONCE here from the step weights above and handed to
    // WaterApplyInterior.
    B.interior = (isPool - isRiver) * step(1e-4, waterFxParams3.z);

    // Optional C++ fine-tunes (0 = unset -> 1.0).
    B.foam    *= BodyScaleOr(p0.z, 1.0);
    B.shore   *= BodyScaleOr(p0.w, 1.0);
    B.norm    *= BodyScaleOr(p1.x, 1.0);
    B.opac    *= BodyScaleOr(p1.y, 1.0);
    B.glitter *= BodyScaleOr(p1.z, 1.0);

    // Inactive contract -> pin every scale to exact vanilla identity.
    float on = B.active;
    B.foam    = lerp(1.0, B.foam,    on);
    B.shore   = lerp(1.0, B.shore,   on);
    B.norm    = lerp(1.0, B.norm,    on);
    B.opac    = lerp(1.0, B.opac,    on);
    B.glitter = lerp(1.0, B.glitter, on);
    return B;
}

// ============================================================================
// Style-body spine
// ============================================================================
// The three style bodies run the same per-pixel blocks in the same order:
// frame unpack, detail-normal base taps, below-view normal flip, N dots, body
// colour, foam modulation, sun pierce, caustics, SSS crest, split lobes +
// interior volume, legacy surface, refraction UVs and the final composite.
// Only the style RECIPE inside a block differs (layer UVs, fresnel curve, foam
// band, legacy opacity, V's exp translucency), so each block lives here ONCE
// and the style passes its recipe in as data. Every helper keeps the callers'
// guards and the exact expression order of the code it replaces.

// Per-pixel frame every style body unpacks first (WaterColumn precedent: a
// pure unpack struct whose fields keep the bodies' local names).
struct WaterFrame {
    SurfBase S;
    BodyContract B;
    float tier;
    float time;
    float below;
    float dayF;
    float split;
    float thickness;
    float frontFade;
    float deepFactor;
    float shoreFade;
    float rGate;
};

WaterFrame WaterFrameSetup(VS_OUTPUT IN)
{
    WaterFrame W;
    W.S = WaterSetup(IN);
    W.tier = qualityParams.x;
    W.time = timeParams.x * timeParams.y;
    W.below = W.S.below;
    W.dayF = saturate(timeLight1.w);
    W.split = saturate(qualityParams.w);   // 1 = fresnel split, 0 = legacy
    W.B = WaterBodyContract(IN);           // all scales = 1.0 until classify data lands
    WaterColumn C = WaterColumnSetup(IN, W.S, W.tier, W.B.shore);
    W.thickness = C.thickness;
    W.frontFade = C.frontFade;
    W.deepFactor = C.deepFactor;
    W.shoreFade = C.shoreFade;
    W.rGate = C.rGate;
    return W;
}

// Detail-normal base taps, shared by all styles: the primary layer fetch and
// the tier >= 1 secondary layer, each with the mip-amplitude restore. The
// tier >= 3 fine layer stays in the style body (its UV recipe is the style
// difference).
struct WaterNormalSample {
    float4 t1;   // primary tap: rgb = normal, a = height
    float3 n1;   // primary normal
    float3 n2;   // secondary normal stack
};

WaterNormalSample WaterSampleNormals(float2 uv1, float2 uv2, float tier)
{
    WaterNormalSample D;
    float amp1 = LayerAmpRestore(uv1);
    float amp2 = LayerAmpRestore(uv2);

    D.t1 = tex2D(detailTex, uv1);
    D.n1 = D.t1.xyz * 2.0 - 1.0;
    D.n1.xy *= amp1;
    D.n2 = float3(0.0, 0.0, 0.0);
    if(tier >= 1){
        float4 t2 = tex2D(detailTex, uv2);
        D.n2 = t2.xyz * 2.0 - 1.0;
        D.n2.xy *= amp2;
    }
    return D;
}

// Gerstner wave normal from the VS (TEXCOORD6) blended into the detail normal
// (never replacing it). Exactly zero on a flat plane (displacement off) leaves
// N untouched; N.z >= 1 keeps the normalize defined.
float3 WaterBlendWaveNormal(float3 N, float3 waveNormal)
{
    return normalize(N + float3(waveNormal.xy * profileParams3.y, 0.0));
}

// Camera-facing normal: from below the shading normal points up, away from an
// underwater camera - flip it or NdotV/fresnel collapse to 0 and the underside
// renders as one solid mirror with no refraction. The flipped XY also reverses
// the refraction offset direction, which is what the depth delta does when you
// look up through the surface.
float3 WaterFaceViewer(float3 N, float below)
{
    if(below > 0.5)
        N = -N;
    return N;
}

// N dot V/L/H, floored at 0. Returns (NdotV, NdotL, NdotH).
float3 WaterNDots(float3 N, SurfBase S)
{
    float NdotV = max(dot(N, S.V), 0.0);
    float NdotL = max(dot(N, S.L), 0.0);
    float NdotH = max(dot(N, S.H), 0.0);
    return float3(NdotV, NdotL, NdotH);
}

// Water body colour: depth ramp + gentle far blend + horizon haze + timecycle
// light.
float3 WaterBodyColour(float deepFactor, float distFactor, float NdotL, float hazeT)
{
    float3 waterCol = lerp(shallowColor.rgb, deepColor.rgb, deepFactor);
    waterCol = FarBlendWater(waterCol, distFactor, hazeT);
    waterCol = WaterBodyLight(waterCol, NdotL);
    return waterCol;
}

// Distance-attenuated Blinn sun specular: roughness grows with distance (no
// sparkle), power floored at 8, and the saturate base keeps the unclamped
// per-draw exponent safe (ps_3_0 pow clamps its base anyway).
// A broad base lobe at 1/16 of the style power rides under the tight one: the
// V recipe's 1118-power needle is sub-pixel past a few metres ("no sun
// glint"), so the same intensity is also spread wide. powDistFade/distFade
// are the profile's per-style distance terms (WaterProfile::specDistFade:
// Xbox/V 0.6, IV 0).
float WaterSunSpec(float NdotH, float distFactor, float powDistFade, float distFade)
{
    float specPow = max(specParams.x * (1.0 - powDistFade * distFactor), 8.0);
    // SM3.0 pow(0,y) = exp2(y*log2(0)) is NaN on D3D9 hardware (black
    // quads); clamp the base away from 0 while keeping the saturate ceiling.
    float nh = max(saturate(NdotH), 1e-4);
    float tight = pow(nh, specPow);
    float wide = pow(nh, max(specPow * 0.0625, 8.0)) * 0.3;
    // Distance kills spec harder at far/grazing views to avoid dither/sparkle
    // (especially when the no-depth fallback is active).
    float distKill = (1.0 - distFade * distFactor) * (1.0 - 0.75 * distFactor);
    return (tight + wide) * specParams.y * saturate(distKill);
}

// Scrolling UVs of the two detail layers: base * layer scale + per-layer flow.
float4 WaterLayerUVs(float2 base, float time)
{
    return float4(base * profileParams0.x + float2(profileParams0.z, profileParams0.w) * time,
                  base * profileParams0.y + float2(profileParams1.x, profileParams1.y) * time);
}

// Soft response curve for the white foam term (water-foam-blend pass). The
// band used to reach the composite as raw additive white, so on a mid-bright
// frame (07:19 dawn) foam + caustics + spec stacked past 1.0 and the band
// clipped to a flat white plate with hard edges. The knee is identity below
// 0.30 - night frames (gate 0.40 * gain 0.65 * shore 1.45 * band <= ~0.38)
// land at or just above it, so the 23-05 golden-reference night foam only
// moves a few percent - and rolls off above with an asymptote of 0.55: even a
// full-strength day band adds at most ~0.55 of the foam colour, keeps its
// internal noise contrast, and blends into the water instead of painting it.
float WaterFoamSoft(float foam)
{
    float x = max(foam, 0.0);
    float knee = max(x - 0.30, 0.0);
    return min(x, 0.30) + 0.25 * (1.0 - exp2(-3.0 * knee));
}

// White-foam modulation shared by every foam band: body contract, night
// gate, wave/noise breakup, then the soft response curve.
float WaterFoamModulate(float band, float bodyFoam, float3 waveNormal,
                        float2 worldXY, float time)
{
    float foam = band * bodyFoam * WaterFoamGate()
               * WaterFoamWave(waveNormal, worldXY, time);
    return WaterFoamSoft(foam);
}

// Foam band shared by every style. The band is a WINDOW on the shore fade
// (0 at the waterline, 1 in open water) - a depth signal from the scene copy,
// never the detail normal's height average, which sits near 0.5 and collapsed
// the old height gate to ~0 (no foam anywhere). foamThresh (c22.w) is the
// style's window edge, foamGain (c22.z) the band gain; the INI foamThreshold
// can only widen the window and foamSoftness opens its inner edge, so both
// knobs stay live. The waterShoreFoam off-gate still works through shoreFade:
// c2.w = 1e6 pushes the fade to ~0 and the inner smoothstep closes the band.
// depthScale > 0 adds the V depth mask saturate((512 - thickness*depthScale)/512)
// (0 = no mask, the shore-band styles).
float WaterFoamBand(float thickness, float shoreFade, float depthScale)
{
    float thresh = max(profileParams3.w, timeParams.z);
    float band = smoothstep(0.02, 0.02 + max(timeParams.w, 0.01), shoreFade)
               * (1.0 - smoothstep(max(thresh, 0.05) * 0.5, max(thresh, 0.1), shoreFade));
    if(depthScale > 0.0)
        band *= saturate((512.0 - thickness * depthScale) / 512.0);
    return band * profileParams3.z;
}

// Tier-gated foam: 0 at tier < 2 (no depth copy -> no band), else the band
// through the shared foam chain (body contract, night gate, wave breakup).
float WaterShoreFoam(float thickness, float shoreFade, float tier, float bodyFoam,
                     float3 waveNormal, float2 worldXY, float time, float depthScale)
{
    float foam = 0.0;
    if(tier >= 2)
        foam = WaterFoamModulate(WaterFoamBand(thickness, shoreFade, depthScale),
                                 bodyFoam, waveNormal, worldXY, time);
    return foam;
}

// Tier-3 sun pierce, day-gated, above water only.
float WaterSunPierce(SurfBase S, float3 N, float tier, float below,
                     float thickness, float dayF)
{
    float pierce = 0.0;
    if(tier >= 3 && below < 0.5)
        pierce = SunPierce(S.V, N, S.L, thickness) * qualityParams.z * dayF;
    return pierce;
}

// Shallow-band caustics, tier >= 2, day-gated, above water only. c17.y = 0 ->
// the uniform gate skips the fetch entirely (zero cost) and the term is
// exactly 0 (pre-feature output).
float WaterCausticsTerm(float2 worldXY, float time, float tier, float below,
                        float thickness, float rGate, float dayF)
{
    float caus = 0.0;
    if(tier >= 2 && below < 0.5 && waterFxParams2.y > 1e-4)
        caus = WaterCaustics(worldXY, time, waterFxParams2.z)
             * saturate(1.0 - thickness / max(shallowColor.w, 1e-3))
             * rGate
             * saturate(waterFxParams2.y) * dayF;
    return caus;
}

// SSS crest scatter, tier >= 2, day, above water; c18.x = 0 -> 0.
float WaterSSSTerm(SurfBase S, float waveH, float thickness, float shore,
                   float tier, float below, float dayF)
{
    return WaterSSS(S.V, S.L, waveH, thickness, specParams.w * shore)
         * dayF * (1.0 - below) * saturate(tier - 1.0);
}

// Split lobes (F, bodyT) followed by the INTERIOR volume-fog shading, in the
// order the style bodies run them; the lobes are updated in place.
float2 WaterLobesAndInterior(float thickness, float NdotV, float frontFade,
                             float vtxA, float below, float belowOp,
                             float reflAmt, float rGate, float opac,
                             float interiorW, inout float3 waterCol)
{
    float2 lobes = WaterSplitLobes(thickness, NdotV, frontFade, vtxA, below,
                                   belowOp, reflAmt, rGate, opac);
    waterCol = WaterApplyInterior(waterCol, thickness, NdotV, lobes.y, lobes.x,
                                  interiorW);
    return lobes;
}

// Legacy composite surface (INI waterFresnelSplit = 0): the pre-split
// lerp(scene, surf, bodyOpacity) form, kept as a per-user rollback.
float3 WaterLegacySurf(float3 waterCol, float reflAmt, float3 skyReflect,
                       float3 highlights)
{
    return waterCol * (1.0 - reflAmt) + skyReflect * reflAmt + highlights;
}

// Refraction UVs: offset along the shading normal, then clamped to the screen.
struct WaterRefract {
    float2 raw;      // before the clamp (validity test)
    float2 clamped;  // fetch UV
};

WaterRefract WaterRefractUV(float3 N, float2 screenUV, float rGate,
                            float distFactor)
{
    WaterRefract R;
    float2 refractOffset = N.xy * clipPlanes.w * rGate
                         * (1.0 - 0.7 * distFactor);
    R.raw = screenUV + refractOffset;
    R.clamped = clamp(R.raw, float2(0.001, 0.001), float2(0.999, 0.999));
    return R;
}

// Refracted scene sample: offset along the shading normal, then faded to the
// base water colour where the offset is invalid (off-screen clamp smear or
// geometry in front of the surface) by the c17.x gate. c17.x = 0 -> no fade.
float3 WaterSampleBehind(float3 N, float2 screenUV, float rGate, float distFactor,
                         float viewZ, float3 waterCol)
{
    WaterRefract R = WaterRefractUV(N, screenUV, rGate, distFactor);
    float3 behind = tex2D(sceneTex, R.clamped).rgb;
    return lerp(behind, waterCol,
                (1.0 - WaterRefractValid(R.raw, viewZ)) * saturate(waterFxParams2.x));
}

// ---- Underwater volume fog (camera BELOW the surface) ----------------------
// The INI `waterUnderwaterFog` (c7.w, 0..4) was read by the config/menu but
// never uploaded or consumed: a submerged view got NO volume between the eye
// and the surface, so every water-covered pixel passed the (often dark)
// scene copy straight through — bodyT is 0 below the surface by design (no
// layer between eye and sheet) — and the underwater view read pitch black
// with only a faint greenish sliver. Beer-Lambert on the eye->surface
// distance S.dist, tinting the scene toward the LIT body colour so a dive
// reads as a greenish water volume. below = 0 -> factor is exactly 0 ->
// above-water output bit-identical; strength 0 -> exactly 0 -> pre-feature
// identity. Guarded: density >= 0 and dist >= 0 -> exp2 of a non-positive
// number is finite (no SM3.0 NaN), lerp t = 0 returns the scene exactly.
float3 WaterUnderwaterVolume(float3 scene, float3 bodyCol, float dist,
                             float below, float strength)
{
    float density = max(strength, 0.0) * 0.06;          // half-vis ~11.7 m at 1.0
    float fogT = saturate((1.0 - exp2(-max(dist, 0.0) * density))
                          * saturate(below));
    // Night-visible volume tint floor: bodyCol is the timecycle-lit body and
    // collapses to ~0.02 at night (WaterBodyLight ~0.24), so tinting toward
    // it turned the submerged view into a black murk ("from below = almost
    // black"). Floor the tint at a fraction of the authored shallow colour
    // (0.2,0.44,0.42 default -> ~(0.04,0.10,0.09) teal at night): the volume
    // stays dark and readable as water, never a black hole. Daytime bodyCol
    // is normally above the floor, so the daylight tint is unchanged; below
    // == 0 keeps the whole term exactly 0 (above-water bit-identical).
    float3 tint = max(bodyCol, shallowColor.rgb * 0.22);
    return lerp(scene, tint, fogT);
}

// Final composite when a scene copy exists (tier >= 2): the legacy lerp when
// the split is off, else the energy-conserving split.
float4 WaterFinish(float3 behind, float3 skyReflect, float3 waterCol,
                   float3 legacySurf, float legacyOp, float F, float bodyT,
                   float3 highlights, float split)
{
    if(split < 0.5)
        return float4(saturate(lerp(behind, legacySurf, legacyOp)), 1.0);
    return float4(saturate(WaterSplitOpaque(behind, skyReflect, waterCol,
                                             F, bodyT, highlights)), 1.0);
}

// Final composite without a scene copy (tier 0/1): hardware SRCALPHA blend.
float4 WaterFinishBlend(float3 skyReflect, float3 waterCol, float3 legacySurf,
                        float legacyOp, float F, float bodyT, float3 highlights,
                        float split)
{
    if(split < 0.5)
        return float4(saturate(legacySurf), legacyOp);
    return WaterSplitBlend(skyReflect, waterCol, F, bodyT, highlights);
}

// ============================================================================
// main_xbox — Xbox/PS2-style core (the rewritten base, tier-gated)
// ============================================================================

float4 WaterXbox(VS_OUTPUT IN)
{
    WaterFrame W = WaterFrameSetup(IN);
    SurfBase S = W.S;
    BodyContract B = W.B;
    // Float tier: the (int) cast cost a frc/add/cmp/cmp chain per pixel for
    // nothing - c11.x is an exact 0..3 integer from the INI, so float compares
    // select the identical paths.
    float tier = W.tier;
    float time = W.time;
    float distFactor = S.distFactor;
    float below = W.below;
    float dayF = W.dayF;
    float split = W.split;
    float thickness = W.thickness;
    float frontFade = W.frontFade;
    float deepFactor = W.deepFactor;
    float shoreFade = W.shoreFade;
    float rGate = W.rGate;

    // ---- Scrolling detail normals (mip-mapped texture -> mip-correct LOD
    //      from screen-space derivatives; no sub-pixel sparkle). One fetch
    //      per layer; tier 3 adds the fine x3.7 layer. Both live layers get
    //      the mip-amplitude restore so neither can fade out alone. ----
    float2 uv = IN.texCoord * waterParams.y;
    float2 flow1 = float2(profileParams0.z, profileParams0.w) * time;
    float2 flow2 = float2(profileParams1.x, profileParams1.y) * time;
    float2 tuv1 = uv * profileParams0.x + flow1;
    float2 tuv2 = uv * profileParams0.y + flow2;

    WaterNormalSample D = WaterSampleNormals(tuv1, tuv2, tier);
    float4 t1 = D.t1;
    float3 n1 = D.n1;
    float3 n2 = D.n2;
    if(tier >= 3){
        float4 t3 = tex2D(detailTex, uv * profileParams2.y - flow1 * 1.7);
        n2 += (t3.xyz * 2.0 - 1.0) * profileParams2.z;
    }

    // Strength fades with distance -> far water goes calm/smooth.
    float strength = waterParams.x * B.norm * (1.0 - 0.95 * distFactor);
    // Flat XY water plane: tangent space == world space (z up).
    float3 N = normalize(float3((n1.xy + n2.xy * profileParams2.x) * strength, 1.0));

    // Gerstner wave normal from the VS (TEXCOORD6): blended into the detail
    // normal, not replacing it (see WaterBlendWaveNormal).
    N = WaterBlendWaveNormal(N, IN.waveNormal);

    // ---- View from below ----
    N = WaterFaceViewer(N, below);

    float3 nd = WaterNDots(N, S);
    float NdotV = nd.x;
    float NdotL = nd.y;
    float NdotH = nd.z;
    // x^5 as a mul chain (no ps_3_0 pow base clamp), shared by the Fresnel
    // floor, the TIR opacity and the reflection block.
    float vSch = saturate(1.0 - NdotV);
    float vSch2 = vSch * vSch;
    float t5 = vSch2 * vSch2 * vSch;

    // ---- Fresnel (Schlick, F0 = 0.02 water) ----
    // Weak face-on, moderate at grazing; reflectionStrength is the
    // reflectivity cap (< 1) so it can never read as chrome. One shared
    // reflection block computes the lobe and the environment tint (see
    // WaterReflection); only the style curve differs.
    float fresnel = 0.02 + 0.98 * pow(max(saturate(1.0 - NdotV), 1e-4), max(waterParams.z, 1.0));
    WaterReflect RF = WaterReflection(N, S, t5, saturate(fresnel * waterParams.w),
                                     0.0, dayF);
    float reflAmt = RF.amt;
    float belowOp = RF.belowOp;
    float3 skyReflect = RF.sky;

    // ---- Water body colour: depth ramp + gentle far blend + timecycle light --
    float3 waterCol = WaterBodyColour(deepFactor, distFactor, NdotL, S.hazeT);

    // ---- Sun specular (roughness grows with distance -> no sparkle) ----
    float spec = WaterSunSpec(NdotH, distFactor, 0.85, 0.6);

    // ---- Foam band (tier >= 2; profile-driven window on the shore fade) ----
    float foam = WaterShoreFoam(thickness, shoreFade, tier, B.foam,
                                IN.waveNormal, IN.worldPos.xy, time, 0.0);

    // ---- Sun pierce (tier 3, subtle; day-gated, above-water only) ----
    float pierce = WaterSunPierce(S, N, tier, below, thickness, dayF);

    // ---- Caustics (shallow band, tier >= 2, day-gated, above water only) ----
    float caus = WaterCausticsTerm(IN.worldPos.xy, time, tier, below, thickness,
                                   rGate, dayF);

    // ---- SSS crest scatter (tier >= 2, day, above water; c18.x = 0 -> 0) ----
    float sss = WaterSSSTerm(S, t1.w, thickness, B.shore, tier, below, dayF);

    // ---- Composite -------------------------------------------------------
    // Both lobes of the fresnel split, plus the night-gated white highlights.
    float3 highlights = WaterHighlights(spec, foam, pierce, caus, sss, t1.w, dayF, below);

    // Reflection lobe + transmission lobe, then INTERIOR body shading (see
    // WaterLobesAndInterior).
    float2 lobes = WaterLobesAndInterior(thickness, NdotV, frontFade, S.vtxA,
                                        below, belowOp, reflAmt, rGate,
                                        B.opac, B.interior, waterCol);
    float F = lobes.x;
    float bodyT = lobes.y;

    // Legacy composite (INI waterFresnelSplit = 0).
    float3 legacySurf = WaterLegacySurf(waterCol, reflAmt, skyReflect, highlights);
    float legacyOp = saturate(deepColor.w * specParams.z * lerp(0.35, 1.0, deepFactor)
                              * shoreFade * S.vtxA) * saturate(1.0 - frontFade * 0.85);
    if(below > 0.5)
        legacyOp = saturate(belowOp * saturate(1.0 - frontFade * 0.5));

    if(tier >= 2){
        // Depth-validated refraction (RAGE cannotRefract port): fade the
        // refracted sample to the base water colour when it falls off-screen
        // (clamp smear) or onto scene depth in front of the water (foreground
        // bleed). c17.x = 0 -> the fade is exactly 0 -> pre-feature identical.
        float3 behind = WaterSampleBehind(N, S.screenUV, rGate, distFactor,
                                          S.viewZ, waterCol);
        // Underwater volume between eye and surface (below = 0 -> identity).
        behind = WaterUnderwaterVolume(behind, waterCol, S.dist, below,
                                       underwaterParams.w);
        return WaterFinish(behind, skyReflect, waterCol, legacySurf, legacyOp,
                           F, bodyT, highlights, split);
    }
    // Tier 0/1: no scene/depth copies — hardware SRCALPHA blend approximates
    // the same split against the framebuffer (reflection still live, the
    // scene behind shows through the alpha instead of being fetched).
    // Kept inline in this entry: folding it into WaterFinishBlend flips fxc's
    // instruction selection here (IV/V use the helper).
    if(split < 0.5)
        return float4(saturate(legacySurf), legacyOp);
    return WaterSplitBlend(skyReflect, waterCol, F, bodyT, highlights);
}

// ============================================================================
// main_iv — GTA IV look (water-refs.md IV section)
//   * 2 scrolling normal layers at IV scales/amps (0.002/0.0512 + 0.01/0.256
//     rescaled x10 for SA world units: 0.02 / 0.1 per metre, world XY mapping)
//   * fresnel mix = 0.2 + 0.6*(NdotV)^5 (c4=0.6/0.2 asm constants)
//   * shore alpha saturate(opacity^0.25 + 0.125), opacity = depthDiff*alpha
//   * distance normal fade 1 - dist^2*4e-4 (floored so the detail never
//     disappears completely — that was the "effect lost" defect)
// ============================================================================

float4 WaterIV(VS_OUTPUT IN)
{
    WaterFrame W = WaterFrameSetup(IN);
    SurfBase S = W.S;
    BodyContract B = W.B;
    float tier = W.tier;
    float time = W.time;
    float below = W.below;
    float dayF = W.dayF;
    float split = W.split;
    float thickness = W.thickness;
    float frontFade = W.frontFade;
    float deepFactor = W.deepFactor;
    float shoreFade = W.shoreFade;
    float rGate = W.rGate;

    // ---- IV normal layers: world-space XZ mapping (SA: water plane spans
    //      world XY), layer scales 0.002/0.01 x10 rescale, amps 0.0512/0.256
    //      + mip-amplitude restore on BOTH layers ----
    float2 wuv = IN.worldPos.xy * waterParams.y;
    float4 luv = WaterLayerUVs(wuv, time);
    float2 uv1 = luv.xy;
    float2 uv2 = luv.zw;
    WaterNormalSample D = WaterSampleNormals(uv1, uv2, tier);
    float4 t1 = D.t1;
    float3 n1 = D.n1;
    float3 n2 = D.n2;
    if(tier >= 3){
        float4 t3 = tex2D(detailTex, uv1 * profileParams2.y + float2(0.023, -0.017) * time);
        n2 += (t3.xyz * 2.0 - 1.0) * profileParams2.z;
    }

    // IV: N = (dx, dy, 1.00001) with per-layer amplitudes 0.0512 / 0.256.
    // Distance normal fade: 1 - dist^2 * distFadeK (IV: 4e-4) — FLOORED at
    // 0.25: the raw curve hit zero at ~50 m and both layers vanished together
    // ("the effect is lost" well inside the view).
    float nFade = 0.10 + 0.90 * saturate(1.0 - S.dist * S.dist * max(qualityParams.y, 0.0));
    float2 dN = (n1.xy * profileParams1.z + n2.xy * profileParams1.w) * waterParams.x * B.norm;
    float3 N = normalize(float3(dN * nFade, 1.00001));

    // Gerstner wave normal from the VS (TEXCOORD6), blended into the IV layers
    // (never replacing them). Zero when displacement is off.
    N = WaterBlendWaveNormal(N, IN.waveNormal);

    // View from below: face the camera (see WaterFaceViewer).
    N = WaterFaceViewer(N, below);

    float3 nd = WaterNDots(N, S);
    float NdotV = nd.x;
    float NdotL = nd.y;
    float NdotH = nd.z;

    // ---- IV fresnel: mix = 0.2 + 0.6*(NdotV)^5 — planar-style reflection,
    //      strong face-on, deliberately DImmed at grazing (anti-chrome).
    //      Taken alone that curve is face-on-only: at grazing it stays at
    //      ~0.11 and the split would hand those angles entirely to the
    //      transmission lobe ("reflection missing from above at most angles").
    //      Floor it with the physical Schlick curve so grazing still reflects —
    //      the cap (waterParams.w < 1) still guarantees never-chrome. ----
    float ivN = saturate(NdotV);
    float ivN2 = ivN * ivN;
    float ivSch = saturate(1.0 - NdotV);
    float ivSch2 = ivSch * ivSch;
    float ivAmt = saturate((0.2 + 0.6 * (ivN2 * ivN2 * ivN)) * waterParams.w);
    float ivT5 = ivSch2 * ivSch2 * ivSch;
    WaterReflect RF = WaterReflection(N, S, ivT5, ivAmt, 0.0, dayF);
    float reflAmt = RF.amt;
    float belowOp = RF.belowOp;
    float3 skyReflect = RF.sky;

    // ---- Water body colour: depth ramp + gentle far blend + timecycle light --
    float3 waterCol = WaterBodyColour(deepFactor, S.distFactor, NdotL, S.hazeT);

    // ---- Sun specular (Blinn, preset power from the IV constant set; no
    //      distance attenuation in the IV profile: specDistFade = 0) ----
    float spec = WaterSunSpec(NdotH, S.distFactor, 0.0, 0.0);

    // ---- Foam band (tier >= 2) ----
    float foam = WaterShoreFoam(thickness, shoreFade, tier, B.foam,
                                IN.waveNormal, IN.worldPos.xy, time, 0.0);

    float pierce = WaterSunPierce(S, N, tier, below, thickness, dayF);

    // ---- Caustics (shallow band, tier >= 2, day, above water; c17.y = 0 ->
    //      uniform gate skips the fetch, term exactly 0). ----
    float caus = WaterCausticsTerm(IN.worldPos.xy, time, tier, below, thickness,
                                   rGate, dayF);

    // ---- SSS crest scatter (tier >= 2, day, above water; c18.x = 0 -> 0) ----
    float sss = WaterSSSTerm(S, t1.w, thickness, B.shore, tier, below, dayF);

    // ---- Composite (fresnel split — see the block comment by WaterSplitOpaque)
    float3 highlights = WaterHighlights(spec, foam, pierce, caus, sss, t1.w, dayF, below);

    // Split lobes + INTERIOR body shading (see WaterLobesAndInterior).
    float2 lobes = WaterLobesAndInterior(thickness, NdotV, frontFade, S.vtxA,
                                        below, belowOp, reflAmt, rGate,
                                        B.opac, B.interior, waterCol);
    float F = lobes.x;
    float bodyT = lobes.y;

    // Legacy composite (INI waterFresnelSplit = 0) — IV's own
    // depthDiff x alpha / shore alpha = opacity^0.25 + 0.125 curve.
    float3 legacySurf = WaterLegacySurf(waterCol, reflAmt, skyReflect, highlights);
    float lop = deepFactor * deepColor.w * specParams.z;
    float legacyOp = saturate(pow(max(saturate(lop), 1e-4), 0.25) + 0.125);
    legacyOp = saturate(legacyOp * shoreFade * S.vtxA * saturate(1.0 - frontFade * 0.85));
    if(below > 0.5)
        legacyOp = saturate(belowOp * S.vtxA * saturate(1.0 - frontFade * 0.5));

    if(tier >= 2){
        // Depth-validated refraction (RAGE cannotRefract port) in WaterSampleBehind.
        float3 behind = WaterSampleBehind(N, S.screenUV, rGate, S.distFactor,
                                          S.viewZ, waterCol);
        // Underwater volume between eye and surface (below = 0 -> identity).
        behind = WaterUnderwaterVolume(behind, waterCol, S.dist, below,
                                       underwaterParams.w);
        return WaterFinish(behind, skyReflect, waterCol, legacySurf, legacyOp,
                           F, bodyT, highlights, split);
    }
    return WaterFinishBlend(skyReflect, waterCol, legacySurf, legacyOp,
                            F, bodyT, highlights, split);
}

// ============================================================================
// main_v — GTA V / RAGE look (water-refs.md V section)
//   * damped reflection normal lerp(N, (0,0,1), 5/6) (anti-chrome)
//   * fresnel = lerp(NdotV, 1, 0.3) (flattened curve)
//   * exp depth colour blend (2*WaterColor*refr <-> refr), e = RefractionExponent 0.25
//   * cell-mask pow(...,32) anti-tiling
//   * foam band: shared shore window (profile foamThresh/foamGain) x the
//     saturate((512-depth*100)/512) depth mask (foamWeight 0.65)
//   * Blinn spec power ~1118 (watertune SpecularFalloff) low intensity
//   * sun pierce (tier 3), fine layer x3.7 + crossed low-freq layers (tier 3)
// ============================================================================

float4 WaterV(VS_OUTPUT IN)
{
    WaterFrame W = WaterFrameSetup(IN);
    SurfBase S = W.S;
    BodyContract B = W.B;
    float tier = W.tier;
    float time = W.time;
    float below = W.below;
    float dayF = W.dayF;
    float split = W.split;
    float thickness = W.thickness;
    float frontFade = W.frontFade;
    float deepFactor = W.deepFactor;
    float shoreFade = W.shoreFade;
    float rGate = W.rGate;

    // ---- GetOceanBump stack (V recipe): 2 main taps at worldXZ*scale +
    //      crossed low-freq layers scrolling at time/10 + fine layer x3.7.
    //      One fetch per layer, no dynamic loops, mip-amplitude restore on
    //      both live layers. ----
    float2 wuv = IN.worldPos.xy * waterParams.y * 0.02;
    float4 luv = WaterLayerUVs(wuv, time);
    float2 uv1 = luv.xy;
    float2 uv2 = luv.zw;
    WaterNormalSample D = WaterSampleNormals(uv1, uv2, tier);
    float4 t1 = D.t1;
    float3 n1 = D.n1;
    float3 n2 = D.n2;
    if(tier >= 3){
        // Fine detail layer at x3.7 + the two crossed low-freq swell layers
        // (V /448 and /512 recipe, rescaled to SA world units).
        float4 t3 = tex2D(detailTex, uv1 * profileParams2.y + float2(0.019, 0.015) * time);
        n2 += (t3.xyz * 2.0 - 1.0) * profileParams2.z;
        float4 t4 = tex2D(detailTex, wuv * 0.1 + float2( 0.025,  0.020) * time * 0.1);
        float4 t5 = tex2D(detailTex, wuv * 0.088 + float2(-0.020, 0.025) * time * 0.1);
        n1 += (t4.xyz * 2.0 - 1.0) * profileParams2.w;
        n2 += (t5.xyz * 2.0 - 1.0) * profileParams2.w;
    }

    // Cell-mask anti-tiling: pow(...,32) of the height channel produces a
    // sparse mask that breaks the normal-map repeat pattern.
    // pow(0,0) is NaN in ps_3_0 (2^(0*log2(0)) = 0*-inf), so an unset c22.x
    // (0 = stale pipe binary / profile's "0 = no mask") would turn every
    // zero-height texel black; an exponent < 1 makes it worse. Floor the
    // exponent at 1 like the sibling GTA5 path (WaterGTA5 cell mask) so the
    // exponent is always > 0 and pow(0, >0) is a defined 0. Also clamp the
    // base away from 0: SM3.0 pow(0, positive) is NaN on D3D9 hardware.
    float cellMask = pow(max(saturate(t1.w), 1e-4), max(profileParams3.x, 1.0));

    float strength = waterParams.x * B.norm * (1.0 - 0.95 * S.distFactor);
    float2 dN = (n1.xy + n2.xy * profileParams2.x) * strength * (0.75 + 0.5 * cellMask);
    float3 N = normalize(float3(dN, 1.0));

    // Gerstner wave normal from the VS (TEXCOORD6), blended into the V layers
    // (never replacing them). Zero when displacement is off.
    N = WaterBlendWaveNormal(N, IN.waveNormal);

    // View from below: face the camera (see WaterFaceViewer).
    N = WaterFaceViewer(N, below);

    float3 nd = WaterNDots(N, S);
    float NdotV = nd.x;
    float NdotL = nd.y;
    float NdotH = nd.z;

    // ---- Anti-chrome reflection: flattened fresnel lerp(NdotV, 1, 0.3) and
    //      the reflection normal damped toward flat by the profile's
    //      reflNormalDamp (c18.y via WaterReflDamp).
    //      One shared block does the Schlick floor, the mix and the tint. ----
    float vAmt = saturate(lerp(NdotV, 1.0, 0.3) * waterParams.w);
    float vSch = saturate(1.0 - NdotV);
    float vSch2 = vSch * vSch;
    float vT5 = vSch2 * vSch2 * vSch;
    WaterReflect RF = WaterReflection(N, S, vT5, vAmt, WaterReflDamp(), dayF);
    float reflAmt = RF.amt;
    float belowOp = RF.belowOp;
    float3 skyReflect = RF.sky;

    // ---- Water body colour: depth ramp + gentle far blend + timecycle light --
    float3 waterCol = WaterBodyColour(deepFactor, S.distFactor, NdotL, S.hazeT);

    // ---- Blinn specular (watertune SpecularFalloff ~1118, low intensity,
    //      never wide GGX = chrome; the shared wide base lobe restores the
    //      glint the needle power made invisible) ----
    float spec = WaterSunSpec(NdotH, S.distFactor, 0.85, 0.6);

    // ---- Foam band: shore window (profile foamThresh/foamGain) x the V
    //      depth mask saturate((512-depth*100)/512) ----
    float foam = WaterShoreFoam(thickness, shoreFade, tier, B.foam,
                                IN.waveNormal, IN.worldPos.xy, time, 100.0);

    float pierce = WaterSunPierce(S, N, tier, below, thickness, dayF);

    // ---- Caustics (shallow band, tier >= 2, day, above water; c17.y = 0 ->
    //      uniform gate skips the fetch, term exactly 0). ----
    float caus = WaterCausticsTerm(IN.worldPos.xy, time, tier, below, thickness,
                                   rGate, dayF);

    // ---- SSS crest scatter (tier >= 2, day, above water; c18.x = 0 -> 0) ----
    float sss = WaterSSSTerm(S, t1.w, thickness, B.shore, tier, below, dayF);

    // ---- Composite: fresnel split (V's exp depth colour blend becomes the
    //      BODY colour of the transmission lobe — see WaterSplitOpaque) ----
    float3 highlights = WaterHighlights(spec, foam, pierce, caus, sss, t1.w, dayF, below);

    // Split lobes + INTERIOR body shading (see WaterLobesAndInterior).
    float2 lobes = WaterLobesAndInterior(thickness, NdotV, frontFade, S.vtxA,
                                        below, belowOp, reflAmt, rGate,
                                        B.opac, B.interior, waterCol);
    float F = lobes.x;
    float bodyT = lobes.y;

    // Legacy composite (INI waterFresnelSplit = 0).
    float3 legacySurf = WaterLegacySurf(waterCol, reflAmt, skyReflect, highlights);
    float legacyOp = saturate(deepColor.w * specParams.z
                              * lerp(0.35, 1.0, deepFactor) * S.vtxA);
    if(below > 0.5)
        legacyOp = saturate(belowOp * S.vtxA);

    // ---- V translucency: exp depth colour blend ----
    //      depthBlend = exp(float2(-20, -60*|V.z|) * WaterColor.a * depth * e)
    //      litRefr = lerp(2*WaterColor*refr, refr, depthBlend.y)
    //      water   = lerp(waterCol, litRefr, depthBlend.x)
    if(tier >= 2){
        WaterRefract R = WaterRefractUV(N, S.screenUV, rGate, S.distFactor);
        float3 refr = tex2D(sceneTex, R.clamped).rgb;
        // Depth-validated refraction (RAGE cannotRefract port) — V's exp
        // translucency mix gets the SAME fade on its refraction weight
        // (depthBlend.x), so at full invalidity baseCol is exactly waterCol.
        // c17.x = 0 -> the fade is exactly 0 -> pre-feature identical.
        float refrInval = (1.0 - WaterRefractValid(R.raw, S.viewZ))
                        * saturate(waterFxParams2.x);
        refr = lerp(refr, waterCol, refrInval);
        // Underwater volume between eye and surface (below = 0 -> identity).
        refr = WaterUnderwaterVolume(refr, waterCol, S.dist, below,
                                     underwaterParams.w);

        float2 depthBlend = exp(float2(-20.0, -60.0 * abs(S.V.z))
                                * deepColor.w * thickness * 0.25);
        float3 litRefr = lerp(2.0 * waterCol * refr, refr, depthBlend.y);
        float3 baseCol = lerp(waterCol, litRefr, depthBlend.x * (1.0 - refrInval));

        if(split < 0.5){
            float3 surfV = baseCol * (1.0 - reflAmt)
                         + skyReflect * reflAmt + highlights;
            // Junction blend: at the waterline the pixel reproduces the scene
            // behind it (refractOffset -> 0 there, so refr = the exact scene).
            float junction = saturate(shoreFade * (1.0 - frontFade * 0.85));
            // From below the sheet is see-through face-on / a mirror at grazing —
            // the depth-driven junction would paint the underside solid.
            if(below > 0.5)
                junction = saturate(belowOp * (1.0 - frontFade * 0.5));
            return float4(saturate(lerp(refr, surfV, junction)), 1.0);
        }
        return float4(saturate(WaterSplitOpaque(refr, skyReflect, baseCol,
                                                 F, bodyT, highlights)), 1.0);
    }

    return WaterFinishBlend(skyReflect, waterCol, legacySurf, legacyOp,
                            F, bodyT, highlights, split);
}

// ============================================================================
// main_gta5 — dedicated GTA V / RAGE water style (real-source port)
// ============================================================================
// Ported from the shipped RAGE water shader set in the GTAV Source tree
// (shader_source/Water/water_common.fxh + water.fx). What is ported 1:1
// (CONFIRMED against the source):
//  * GetOceanBump layering (water_common.fxh:586-622): two main bump taps at
//    tex and tex*3.7 summed with no per-layer amps, the world-space
//    pow(cellMask,32) anti-tiling mask (2*abs(.5-frac(tex)) maxed) and two
//    crossed low-frequency layers at world/448 and world/512 scrolling
//    +-time/10.
//  * Reflection normal damp lerp(N, (0,0,1), 5/6) (water_common.fxh:965);
//    the reflection ray's horizon clamp (:971) is implicit in SkyReflection's
//    saturate(R.z) sky blend.
//  * Depth-based absorption (water_common.fxh:939-941): depthBlend =
//    saturate(exp(float2(-20,-60*|V.z|) * WaterColor.a * depth * e)) and the
//    2*WaterColor*refr <-> refr lit-refraction lerp.
//  * Foam (water_common.fxh:953-956): FoamMask*(len(flatNormal.xy)*0.27+0.44)
//    and the depth mask, plus a crest term driven by the analytic wave slope.
//  * Fresnel with the proper water F0: Schlick 0.02 + 0.98*x^5. RAGE feeds a
//    BlendSampler LUT (:993) whose contents are a texture asset we cannot
//    port (UNVERIFIED values) - the physical curve is used instead.
// NOT ported (documented):
//  * The animated 256x256 bump simulation (WaterBumpTexture): our detail map
//    is static, so the main taps drift gently instead (ADAPTED).
//  * WaterColor^2 * fogLight body lighting (:930): RAGE's WaterColor is a
//    linear HDR albedo while ours is the LDR timecyc colour that already goes
//    through WaterBodyLight (UNVERIFIED colour-space match).
//  * Parallax (:855): GetParallaxIntensity returns 0 in the shipped build.
// Flat-water identity: every RAGE term added on top of the shared spine is
// multiplied by a wave-slope factor that is exactly 0 when Water_VS emits the
// flat (0,0,1) normal, so with displacement off this entry shades like the
// spine with the GTA5 profile constants.

float4 WaterGTA5(VS_OUTPUT IN)
{
    WaterFrame W = WaterFrameSetup(IN);
    SurfBase S = W.S;
    BodyContract B = W.B;
    float tier = W.tier;
    float time = W.time;
    float below = W.below;
    float dayF = W.dayF;
    float split = W.split;
    float thickness = W.thickness;
    float frontFade = W.frontFade;
    float deepFactor = W.deepFactor;
    float shoreFade = W.shoreFade;
    float rGate = W.rGate;

    // ---- GetOceanBump (water_common.fxh:586-622): world-anchored stack ----
    // tex = WorldPos * OceanRippleScale; the profile carries 0.04 (watertune
    // RippleScale) and the second main tap is tex * 3.7.
    float2 wuv = IN.worldPos.xy * waterParams.y;
    float2 tex = wuv * profileParams0.x;          // OceanRippleScale
    float4 luv = WaterLayerUVs(wuv, time);
    float2 uv1 = luv.xy;                           // = tex + flow1
    float2 uv2 = luv.zw;                           // = tex * 3.7 + flow2

    // Cell mask (water_common.fxh:590-594): 2*abs(.5-frac(tex)) maxed, then
    // pow(...,32). No fetch - this is RAGE's anti-tiling signal.
    float2 cellVal = 2.0 * abs(0.5 - frac(tex));
    float cellMask = pow(max(max(cellVal.x, cellVal.y), 1e-4), max(profileParams3.x, 1.0));

    WaterNormalSample D = WaterSampleNormals(uv1, uv2, tier);
    float4 t1 = D.t1;
    float3 n1 = D.n1;
    float3 n2 = D.n2;

    if(tier >= 3){
        // Crossed low-frequency swell layers (RAGE lowBump at :617-618):
        // StaticBump(WorldPos.yx/448 + time/10) and (WorldPos.xy/512 - time/10).
        // Relative to tex = WorldPos*0.04 those scales are 0.0558 / 0.0488.
        float4 t4 = tex2D(detailTex, wuv * 0.0558 + float2( 0.025,  0.020) * time * 0.1);
        float4 t5 = tex2D(detailTex, wuv * 0.0488 + float2(-0.020,  0.025) * time * 0.1);
        n1 += (t4.xyz * 2.0 - 1.0) * profileParams2.w;
        n2 += (t5.xyz * 2.0 - 1.0) * profileParams2.w;
    }

    // RAGE high-detail sum (bumpHigh.xy + bumpHigh.zw). The cell mask damps the
    // repeat where its cells are low: RAGE lerps two noise-offset taps by this
    // mask because its bump sim animates; our detail map is static (ADAPTED).
    float2 bumpXY = (n1.xy + n2.xy * profileParams2.x) * (1.0 - 0.5 * cellMask);

    // RAGE normal composition (:852) N = (bump.xy*bump.z*BumpIntensity, N.z);
    // the strength path below already carries our distance fade.
    float strength = waterParams.x * B.norm * (1.0 - 0.95 * S.distFactor);
    float3 N = normalize(float3(bumpXY * strength, 1.0));

    // Gerstner wave normal from the VS, blended into the detail stack.
    N = WaterBlendWaveNormal(N, IN.waveNormal);

    // View from below: face the camera (see WaterFaceViewer).
    N = WaterFaceViewer(N, below);

    float3 nd = WaterNDots(N, S);
    float NdotV = nd.x;
    float NdotL = nd.y;
    float NdotH = nd.z;

    // ---- Fresnel with the proper water F0 (Schlick, x^5 as a mul chain) ----
    float vSch = saturate(1.0 - NdotV);
    float vSch2 = vSch * vSch;
    float t5 = vSch2 * vSch2 * vSch;
    float fresnel = WaterSchlick(t5);              // 0.02 + 0.98 * x^5
    WaterReflect RF = WaterReflection(N, S, t5, saturate(fresnel * waterParams.w),
                                     WaterReflDamp(), dayF);
    float reflAmt = RF.amt;
    float belowOp = RF.belowOp;
    float3 skyReflect = RF.sky;

    // ---- Water body colour: depth ramp + gentle far blend + timecycle light --
    float3 waterCol = WaterBodyColour(deepFactor, S.distFactor, NdotL, S.hazeT);

    // ---- Blinn specular: DEFAULT_SPECULARFALLOFF 1118, RAGE has no distance
    //      term (the profile's specDistFade = 0), so both fades are 0 here. ----
    float spec = WaterSunSpec(NdotH, S.distFactor, 0.0, 0.0);

    // ---- Foam: shore window x depth mask (profile foamThresh/foamGain,
    //      depth scale 100 = the profile's foamDepthScale) + RAGE crest foam ----
    float foam = WaterShoreFoam(thickness, shoreFade, tier, B.foam,
                                IN.waveNormal, IN.worldPos.xy, time, 100.0);
    if(tier >= 2){
        // RAGE foam texture mask (StaticFoam, s4.r). c16.x = foamTexValid is
        // the dormant M2 slot (0 in this build) -> no fetch, mask stays 1.
        if(waterFxParams.x > 0.5)
            foam *= tex2D(foamTex, IN.worldPos.xy * 0.05).r;   // OceanFoamScale
        // Crest foam: whitecaps on steep analytic waves, depth-gated like
        // RAGE's foam * refraction alpha. Exactly 0 on the flat plane
        // (slope 0 -> saturate(0 - thresh) = 0).
        float crest = saturate(WaterWaveSlope(IN.waveNormal) - profileParams3.w)
                    * profileParams3.z * WaterFoamGate()
                    * saturate(thickness / max(shallowColor.w, 1e-3))
                    * (1.0 - below);
        foam += crest;
    }

    float pierce = WaterSunPierce(S, N, tier, below, thickness, dayF);

    // ---- Caustics (shallow band, tier >= 2, day, above water) ----
    float caus = WaterCausticsTerm(IN.worldPos.xy, time, tier, below, thickness,
                                   rGate, dayF);

    // ---- SSS crest scatter (tier >= 2, day, above water; c18.x = 0 -> 0) ----
    float sss = WaterSSSTerm(S, t1.w, thickness, B.shore, tier, below, dayF);

    // ---- Composite -------------------------------------------------------
    float3 highlights = WaterHighlights(spec, foam, pierce, caus, sss, t1.w, dayF, below);

    // Split lobes + INTERIOR body shading (see WaterLobesAndInterior).
    float2 lobes = WaterLobesAndInterior(thickness, NdotV, frontFade, S.vtxA,
                                        below, belowOp, reflAmt, rGate,
                                        B.opac, B.interior, waterCol);
    float F = lobes.x;
    float bodyT = lobes.y;

    // Legacy composite (INI waterFresnelSplit = 0).
    float3 legacySurf = WaterLegacySurf(waterCol, reflAmt, skyReflect, highlights);
    float legacyOp = saturate(deepColor.w * specParams.z
                              * lerp(0.35, 1.0, deepFactor) * S.vtxA);
    if(below > 0.5)
        legacyOp = saturate(belowOp * S.vtxA);

    if(tier >= 2){
        // ---- Refraction + depth-based absorption (water_common.fxh:939-941) --
        WaterRefract R = WaterRefractUV(N, S.screenUV, rGate, S.distFactor);
        float3 refr = tex2D(sceneTex, R.clamped).rgb;
        // Depth-validated refraction (RAGE cannotRefract port) - the same fade
        // as the V entry so an off-screen or foreground sample never bleeds.
        float refrInval = (1.0 - WaterRefractValid(R.raw, S.viewZ))
                        * saturate(waterFxParams2.x);
        refr = lerp(refr, waterCol, refrInval);
        // Underwater volume between eye and surface (below = 0 -> identity).
        refr = WaterUnderwaterVolume(refr, waterCol, S.dist, below,
                                     underwaterParams.w);

        // depthBlend = saturate(exp(float2(-20, -60*|V.z|) * WaterColor.a *
        //                           depth * e))
        // The e constant is the GTA5 profile's refractExponent (2.71828183,
        // the RAGE literal). UNVERIFIED units: RAGE's WaterColor.a is a linear
        // albedo alpha, ours is the timecyc water alpha, so the absorption is
        // stronger here than the V entry's 0.25-scaled recipe.
        float2 depthBlend = saturate(exp(float2(-20.0, -60.0 * abs(S.V.z))
                                         * deepColor.w * thickness * 2.71828183));
        float3 litRefr = lerp(2.0 * waterCol * refr, refr, depthBlend.y);
        float3 baseCol = lerp(waterCol, litRefr, depthBlend.x * (1.0 - refrInval));

        if(split < 0.5){
            float3 surfG = baseCol * (1.0 - reflAmt)
                         + skyReflect * reflAmt + highlights;
            float junction = saturate(shoreFade * (1.0 - frontFade * 0.85));
            if(below > 0.5)
                junction = saturate(belowOp * (1.0 - frontFade * 0.5));
            return float4(saturate(lerp(refr, surfG, junction)), 1.0);
        }
        return float4(saturate(WaterSplitOpaque(refr, skyReflect, baseCol,
                                                 F, bodyT, highlights)), 1.0);
    }

    return WaterFinishBlend(skyReflect, waterCol, legacySurf, legacyOp,
                            F, bodyT, highlights, split);
}

// ---- Entry points (one CSO per style, multi_entry compilation) ----
float4 main_xbox(VS_OUTPUT IN) : COLOR { return WaterXbox(IN); }
float4 main_iv(VS_OUTPUT IN)   : COLOR { return WaterIV(IN); }
float4 main_v(VS_OUTPUT IN)    : COLOR { return WaterV(IN); }
float4 main_gta5(VS_OUTPUT IN) : COLOR { return WaterGTA5(IN); }

// Default entry kept as an alias of the Xbox core for standalone compiles.
float4 main(VS_OUTPUT IN) : COLOR { return WaterXbox(IN); }
