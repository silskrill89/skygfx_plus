// VehiclePBR_Modern.hlsl - Unified VEHICLE pixel shader (ps_3_0).
// ALL vehicle rendering paths in one file. The building PBR entry is NOT here:
// it lives in shaders/ps/BuildingPBRPS.hlsl (its own translation unit).
//
// Entry points (6, all compiled from this one file):
//   main                - PBR vehicle (GGX/Smith/Schlick, IBL, cloud shadows)
//   main_rubber         - PBR rubber/tire (parametric roughness, dirt/wear tint, subsurface)
//   main_ps2EnvSpecFx   - PS2 env + spec dual-layer
//   main_specCarFx      - Specular car FX (env + specular)
//   main_mobileVehicle  - Mobile vehicle (env lerp + specular)
//   main_normMapVehicle - Normal-mapped vehicle (env blend)
//
// Compile with /E <entry> ps_3_0
//
// Building/vehicle separation (docs/reports/universal-specular.md):
//   The ONLY things this file shares with BuildingPBRPS.hlsl are includes:
//     ../include/PBR_Common.hlsl   - register-free PBR umbrella (microfacet /
//                                    env / rounded-edge helpers)
//     ../include/quality.hlsli     - SFX_* feature macros
//     ../include/SpecCommon.hlsl   - register-free universal direct-specular
//                                    lobe set (SpecLobe / ClearcoatSpec /
//                                    SpecMetalF0 / SpecSceneScale)
//     ../include/PBRSharedPS.hlsl  - shared PS registers + helpers (s0/s1/s3/s5,
//                                    c5/c6/c13/c20/c24/c45/c48/c80, Luma /
//                                    SkyHemisphereTint / ClusterResolve2 /
//                                    Burley / ClusterDiffuse)
//   No vehicle code is in the building file and no building code is here.
//
// Vehicle-only constants: c1 fxParams, c3 iblParams, c12 directDir, c19 matCol,
// c22/c23 (vehicle contract), c25-c28 view/sky, c43 vehAlphaParams,
// c44 chromeParams, c46 layerCfg. c0 (surfProps) and c2 (eyePos) are RETIRED:
// every entry went through them unused, so the declarations are gone. The CPU
// uploaders are untouched and simply leave those slots unread.

#include "../include/PBR_Common.hlsl"
#include "../include/quality.hlsli"	// SKYGFX_QUALITY tier -> SFX_CLUSTER_LIGHTS / SFX_ENV_REFLECTION
// Universal direct-specular lobe set (SpecLobe / ClearcoatSpec / SpecMetalF0 /
// SpecSceneScale) - the same include the building entry (BuildingPBRPS.hlsl)
// uses. Moved VERBATIM out of this file (SHA-256 identical CSOs:
// docs/reports/universal-specular.md section 6 R1).
#include "../include/SpecCommon.hlsl"
// Shared PS register block + helpers (both PBR pipelines): Luma, Content,
// FiniteSample, LightBlack, SafeNormalize, HalfVecSafe, SkyElevation*,
// BoundHueRatio, SkyHemisphereTint, ClusterDir, ClusterResolve2, BurleyDiffuse,
// ClusterDiffuse, and the registers they read. Moved VERBATIM out of this file.
#include "../include/PBRSharedPS.hlsl"

// Max env-map mip LOD for the gloss-driven blur in main(). The reflection
// target is envMapSize^2 (512 for the Custom/PBR preset, up to 512*2 when
// supersampled), so a full chain is log2(512)+1 = 10 levels, indices 0..9:
// MAX_ENV_LOD = 9. A larger probe only adds levels above this (harmless, the
// LOD is clamped to what exists). A single-mip probe - today's env camera
// texture has no mip chain - clamps every LOD to 0, so the sample degrades
// exactly to the old tex2D. The sampler also needs a mip filter for LOD
// selection to do anything; with one level there is nothing to select.
#define MAX_ENV_LOD 9.0

// ---- Vehicle-only samplers ----
// s0 diffuseTex / s1 envMapTex / s3 iblTex / s5 clusterTex are declared in
// PBRSharedPS.hlsl (shared with the building entry).
sampler2D maskTex      : register(s2);
// s4 was the screen-space normal buffer: no entry reads it any more (the N
// blend was removed - the buffer is view-space and depth-reconstructed, so it
// must not tilt world-space N). SSAO/PipeChain consume it on their own paths.
samplerCUBE envCubeTex : register(s6);  // BP dynamic cube snapshot (vehicles)

// ---- Vehicle-only constants ----
// c5 directCol / c6 lightCol[6] / c13 lightDir[6] / c20 iblAmbient /
// c24 ambientColor / c45 clusterParams / c48 clusterLightPos[32] /
// c80 clusterLightCol[32] are declared in PBRSharedPS.hlsl (shared with the
// building entry). c47 bldEnv / c112 edgeParams are building-only and live in
// shaders/ps/BuildingPBRPS.hlsl - they are NOT declared or read here.

// fxParams: .y = envPow (main, sun-glint exponent) / env lerp weight
// (main_mobileVehicle), .w = carcols shininess (main). .x/.z are unread.
float4 fxParams    : register(c1);
float4 iblParams   : register(c3);
float3 directDir   : register(c12);
float4 matCol      : register(c19);
// VEHICLE contract (vehiclePipe.cpp paints it): {glossiness, specular, specTint,
// metallicness}. The building entry declares its OWN c22/c23 (pipeUploadPBR
// contract) in BuildingPBRPS.hlsl - different meaning, different uploader.
float4 pbrParams   : register(c22);
float4 paintNoise  : register(c23); // x=wheel, y=noiseScale, z=edgeBlend
float3 viewRight    : register(c25); // view matrix row 0 (world→view rotation)
float3 viewUp       : register(c26); // view matrix row 1
float3 viewFwd      : register(c27); // view matrix row 2
float4 skyParams    : register(c28); // xyz=skyTop color (0-1), w=skyReflect strength
// Forward+ clustered lights: clusterTex (s5) / clusterParams (c45) /
// clusterLightPos (c48-c79) / clusterLightCol (c80-c111) live in
// PBRSharedPS.hlsl. c46 = vehPBRLayers layer bitmask + binding flags:
float4 layerCfg   : register(c46);  // x = vehPBRLayers layer bitmask, y = iblTex (s3) bound (1) / unbound (0), z = env cube snapshot bound on s6 (1) / unbound (0)
// Part A3/B: {chromeClearcoat (0.6=legacy identity), envSpecularityMult (1=identity), z, w}
// — uploaded ONCE per CustomPipeRenderCB_Env invocation before the mesh loop
// (vehiclePipe.cpp). c44 was VS-only (campos) repo-wide; free in every PS.
//   .z = vehEnvStrengthMode (0/1)   .w = vehEnvGlint strength (0..1)
// REFLECTION REGISTER CONTRACT: c44.{x,y,z,w} and c20.{y,z,w} are the only
// vehicle-reflection config inputs of main(); the rest ride iblParams (c3),
// fxParams (c1), layerCfg (c46) and skyParams (c28). (c20 is declared in
// PBRSharedPS.hlsl; main() reads all four components, the building entry
// only .x via SkyHemisphereTint.)
float4 chromeParams : register(c44);
// Per-texture alpha override (vehicle parity #2), uploaded per opaque vehicle
// mesh by vehiclePipe.cpp. w = 1 forces output alpha 1 (the texture alpha was
// proven unused/opaque), w = 0 keeps the sampled texture alpha (cutout, faded
// or unclassified legacy decision). c43 is outside every VS/PS range used by
// the legacy vehicle entry points in this file, so only main() reads it.
// x = chromeTextureDetail, y = metal class flag, z = rimGain.
float4 vehAlphaParams : register(c43);

// ---- Dead register COMPONENTS (documented, not removed) ----
// Whole registers with no reader at all were deleted (c0 surfProps, c2 eyePos,
// c4 cloudShadow, c29 screenSize, s4 normalBufTex). These components are still
// declared because the register is shared with live fields and the CPU
// uploaders keep their layout: fxParams.x/.z, iblParams.y, layerCfg.z/.w,
// paintNoise.w, matCol.a, vehAlphaParams.xyz, skyParams outside main().
// Changing the CPU side is out of this file's scope; nothing here reads them.

// ============================================================
// Vehicle-only helpers. The helpers BOTH PBR pipelines share (Luma,
// Content, FiniteSample, LightBlack, SafeNormalize, HalfVecSafe,
// SkyElevation*, BoundHueRatio, SkyHemisphereTint, ClusterDir,
// ClusterResolve2, BurleyDiffuse, ClusterDiffuse) live in
// ../include/PBRSharedPS.hlsl; the direct-specular lobes live in
// ../include/SpecCommon.hlsl. Nothing building-side is defined here.
// ============================================================

// Smooth stand-in for Content() where the value MULTIPLIES visible energy.
// A hard 0/1 test speckles at the edge of the env render (one texel flips the
// whole reflection term) and pops the reflection weight; this fades in over
// the first ~0.12 luma. NaN still yields 0 (the comparison is false).
float ContentW(float3 c){
    float l = Luma(c);
    return (l > 1e-3) ? saturate(l * 8.0) : 0.0;
}


// ---- ONE environment composite, shared by main() and main_rubber() ----
// Energy-conserving env over body, written as body + k*(env - body) so the
// body and the env are ONE weighted pair: a reflection can never be
// double-counted (added on top of the full body AND kept). Two hue-preserving
// bounds on the DELTA (the whole colour is scaled, never a channel):
//   * positive: capped at `cap` luma, so a blown-out sky cannot saturate a
//     panel into a mirror ball. The old per-channel min(env, 1.0) clipped to
//     white and shifted the hue (yellow/white highlights);
//   * negative: at most half the body is removed, so a dark env (night) can
//     dim a panel but never erase the paint.
// This is the successor of PBR_Common's PBR_EnvComposite (which is additive
// and per-channel clamped); migrating the include is outside this file.
float3 EnvComposite(float3 body, float3 envCol, float k, float cap){
    body = max(body, 0.0);
    float3 d = envCol - body;
    float dL = Luma(d);
    float c = max(cap, 1e-4);
    d *= (dL > c) ? c / dL : 1.0;   // NaN dL fails the test -> unchanged (caller guards)
    d = max(d, -body * 0.5);
    return body + d * saturate(k);
}


// World-space direction -> view space through the camera basis (c25-c27).
float3 ToViewDir(float3 R_world){
    return float3(dot(R_world, viewRight), dot(R_world, viewUp), dot(R_world, viewFwd));
}


// Perspective env-map projection of a world reflection vector. The env map is a
// PERSPECTIVE render from the camera's viewpoint (60m clip), so project with the
// main camera's view window (iblParams.zw = tanHalfFovX/Y) instead of a sphere-map
// formula: upward faces reflect the sky (top half of the env render) and side
// faces the world, instead of geometrically-arbitrary patches.
// BACK-FACE FOLD: the env map is ONE perspective render from the camera, so a
// ray pointing behind the camera (z < 0) has no texel at all. Fold it with
// |z| and KEEP xy: as z crosses 0 the lookup reaches the same clamp edge from
// either side, so the projection is continuous. The old fold negated xy, which
// jumped to the OPPOSITE edge at z = 0 (a visible pop) and flipped the
// hemisphere - an upward hood reflection (y > 0, z < 0) sampled the GROUND
// half of the render. rz is floored at 0.08 (not 1e-3) so grazing angles do not
// saturate UVs at the env edge and sample neon/stripe texels; the projection
// stays continuous and the back-face fold meaning is preserved.
float2 EnvReflUV(float3 R_world){
    float3 R_view = ToViewDir(R_world);
    float rz = max(abs(R_view.z), 0.08);
    return saturate(float2(
        0.5 + 0.5 * clamp(R_view.x / (rz * max(iblParams.z, 1e-7)), -1.0, 1.0),
        0.5 - 0.5 * clamp(R_view.y / (rz * max(iblParams.w, 1e-7)), -1.0, 1.0)));
}


float whiteNoise(float2 p){
    return frac(sin(dot(p, float2(12.9898, 78.233))) * 43758.5453);
}

// PBR layer toggle decode: 1 when the given bit is set in c46.x, else 0.
// bit0=base,1=env,2=spec,3=rim,4=ibl,5=sky,6=clearcoat,7=normalbuf
// main() does not call this: it unpacks the bits once at the top (lbm/lB0..lB6)
// because it used to evaluate this floor/exp2/frac chain 11 times per pixel.
// main_rubber still calls it once (bit 4).
float LF(float bit){
    float v = floor(layerCfg.x / exp2(bit));
    return frac(v * 0.5) * 2.0;
}


// ---- Specular lobes of ONE light ----
// MOVED VERBATIM to shaders/include/SpecCommon.hlsl (SpecLobe, SpecGGX_F,
// ClearcoatSpec). The building entry (shaders/ps/BuildingPBRPS.hlsl) includes
// the same file, so both pipelines call the same lobe products. Do not
// re-add local copies - docs/reports/universal-specular.md section 2.

struct PS_INPUT{
    float2 texcoord0 : TEXCOORD0;
    float3 WorldNormal : TEXCOORD1;
    float3 WorldPos    : TEXCOORD2;
    float3 ViewDir     : TEXCOORD3;
    float3 SunDir      : TEXCOORD4;
    float4 color       : COLOR0;
    float4 envColor    : COLOR1;
};

float4 main(PS_INPUT IN, float4 vpos : VPOS) : COLOR
{
    // ---- Layer bitmask (c46.x) decoded ONCE ----
    // LF(bit) was a floor/exp2/frac chain re-evaluated at every use (11x per
    // pixel). Unpack the bits main() reads here and use the scalars below.
    // bit7 (normalbuf) is not decoded: the normal-buffer blend is gone (s4).
    float lbm = floor(layerCfg.x + 0.5);
    float lB0 = frac(lbm * 0.5) * 2.0; lbm = floor(lbm * 0.5);
    float lB1 = frac(lbm * 0.5) * 2.0; lbm = floor(lbm * 0.5);
    float lB2 = frac(lbm * 0.5) * 2.0; lbm = floor(lbm * 0.5);
    float lB3 = frac(lbm * 0.5) * 2.0; lbm = floor(lbm * 0.5);
    float lB4 = frac(lbm * 0.5) * 2.0; lbm = floor(lbm * 0.5);
    float lB5 = frac(lbm * 0.5) * 2.0; lbm = floor(lbm * 0.5);
    float lB6 = frac(lbm * 0.5) * 2.0;

    float3 N = SafeNormalize(IN.WorldNormal, float3(0, 1, 0));
    float3 V = SafeNormalize(IN.ViewDir, float3(0, 0, 1));
    // Use PS c12 (directDir) — world-space sun direction.
    // IN.SunDir from VS is LOCAL-space (wrong for rotated vehicles).
    float3 L = SafeNormalize(-directDir, float3(0, 0, -1));

    // ---- Base color: game lighting from VS (matches building pipe) ----
    float4 diff = tex2D(diffuseTex, IN.texcoord0);
    // IN.color.rgb = VS-baked game lighting (ambient + 7 directional × matCol).
    // Same approach as the building entry (BuildingPBRPS.hlsl [main_building]):
    // vertex color IS the diffuse lighting.
    // Our PBR specular/env/reflection layers sit on top of this.
    float3 baseColor = diff.rgb * IN.color.rgb;

    // Native-first: N stays the geometry normal. The screen-space normal
    // buffer blend (s4) was removed - the buffer is view-space and
    // depth-reconstructed, so blending it into world-space N tilted shading
    // at silhouettes. SSAO/PipeChain still consume it on their own paths.

    // ---- PBR material properties (KHR_materials_pbrSpecularGlossiness workflow) ----
    // Everything is dielectric. No metallicness.
    // pbrParams.x = glossiness (1=smooth/shiny, 0=rough) — PRIMARY variable
    // pbrParams.y = specular reflectance (F0 at normal incidence, ~0.04 for dielectrics)
    // pbrParams.z = specular color tint (0=white, 1=tinted by paint)
    // pbrParams.w = metallicness (0=dielectric paint, 1=chrome/metal)
    // glTF KHR_materials_pbrSpecularGlossiness:
    //   α = (1 - glossiness)^2  — our D_GGX/V_SmithCorrelated square internally,
    //   so we pass (1 - glossiness) as σ, giving α² correctly.
    //   c_diff = diffuse * (1 - max(specular.r, specular.g, specular.b))
    // Layer weights from c22 are clamped at the read: saturate() maps NaN
    // to 0 in ps_3_0 (_sat) and pins the normalised ranges, so a stale or
    // out-of-range c22 upload can never poison F0 / gloss with NaN or make
    // the F0 lerp extrapolate. Legal CPU values (paintTable / brdfLibrary /
    // clampChromeParams) are all inside [0,1] -> bit-identical.
    float glossiness  = saturate(pbrParams.x);
    float specularF0  = saturate(pbrParams.y);
    float specTint    = saturate(pbrParams.z);
    // Metalness drives the env-reflection Fresnel F0 and the neutral reflection
    // tint. 0 = paint (dielectric, F0~0.04, paint-tinted reflections); >0 = chrome
    // / wheel metal (high F0, white mirror reflections). Set in vehiclePipe.cpp
    // from the BRDF surface type so metallic trim reads as metal, not tinted paint.
    float metallicness   = saturate(pbrParams.w);

    // ---- Chrome / metal albedo detail (docs/reports/vehicle-unification.md) ----
    // c43 = vehAlphaParams (written once per opaque draw, vehiclePipe.cpp):
    //   x = chromeTextureDetail (0..1), y = metal class flag (1 = SURFACE_CAR_CHROME),
    //   z = rimGain (rimLight slider), w = shaderAlpha (unchanged).
    // metallicness>0 AND the metal flag: the diffuse texel IS the metal's own
    // colour (SM3.0 albedo->metal: no metalness texture, no SM4 pipeline, no new
    // register). Bright polished texels mirror more and sharper; dark BAKED
    // detail (grille slots, bolts, lettering) reads as darker, rougher metal
    // instead of a flat mirror slab. metalW == 0 for every non-chrome draw
    // (paint, wheel alloy, trim) -> every lerp below is the identity.
    float metalDetail = saturate(vehAlphaParams.x) * saturate(vehAlphaParams.y);
    float metalW = metalDetail * saturate(metallicness);
    float3 texelRGB = saturate(diff.rgb);
    float diffLuma = Luma(texelRGB);
    float rimGain = (vehAlphaParams.z > 0.0) ? vehAlphaParams.z : 1.0;

    // Wheel roughness override: reduce glossiness for wheels (tires are rough).
    // saturate: c23.x is a 0/1 flag; clamp so a stale constant can neither
    // extrapolate the glossiness lerp nor carry NaN (saturate(NaN)=0).
    float isWheel = saturate(paintNoise.x);
    float wheelNoise = whiteNoise(IN.texcoord0 * 47.0);
    glossiness = lerp(glossiness, 0.85, isWheel * wheelNoise * 0.5);

    // Metal detail roughness: dark baked texels (bolts, grille slots, lettering)
    // are rougher -> blurrier env mip (tex2Dlod below) and a softer sun lobe;
    // bright polished texels keep the chrome gloss. Identity at metalW == 0.
    // Floor raised (0.60 -> 0.78) so chrome keeps a sharp mirror lobe at night
    // (dark texels otherwise made it read as wet plastic).
    glossiness = lerp(glossiness, glossiness * (0.78 + 0.22 * saturate(diffLuma * 1.35)), metalW);

    // ---- Wheel alpha clip (wheel holes / specular-over-holes, @592@) ----
    // The fixed-function alpha test was the only thing punching a wheel
    // texture's holes, and it can miss them: a TAC_OPAQUE verdict forces
    // output alpha 1 + func ALWAYS (vehiclePipe.cpp body alpha decision),
    // a transient classifier miss falls back on whatever entry test the
    // frame happens to carry, and the PipeChain classify draw runs after
    // the test restore - in every such draw the GGX spec, env and base
    // colour were painted straight across spoke holes. Discard BEFORE any
    // lighting/spec accumulates, so no specular can exist in a hole.
    // Ref matches the CPU cutout test exactly (vehiclePipe.cpp TAC_CUTOUT:
    // D3DCMP_GREATER @ 0x60 -> pass iff a*255 > 96): clip() discards when
    // a*255 <= 96.5 (the .5 sits inside the integer ref domain).
    // Gated on isWheel (c23.x = renderingWheel, set only for wheel-atomic
    // draws): body paint and every non-wheel mesh never reach this line, so
    // bright paint, glass (separate PS) and the night look are untouched.
    // Wheel textures that are opaque everywhere (alpha 255: X8 / opaque
    // DXT1 / vehicletyres-class, all the TAC=OPAQUE wheel receipts) pass at
    // every texel -> bit-identical. SM3.0 clip, no new register.
    // Color-key fallback: some wheel textures encode cutout holes as fully
    // opaque near-black RGB (alpha=255, TAC_OPAQUE) instead of alpha holes.
    // Clip only near-black fully-opaque texels on wheel atomics so legitimate
    // dark rims/spokes (non-zero luma / not fully opaque black) survive.
    if(isWheel > 0.5){
        float wheelA = diff.a * 255.0;
        clip(wheelA - 96.5);
        float wheelLuma = Luma(diff.rgb);
        float wheelMaxC = max(diff.r, max(diff.g, diff.b));
        if(wheelA >= 250.0 && wheelLuma < 0.035 && wheelMaxC < 0.045)
            clip(-1);
    }

    // ---- WET ROADS (ported from the building entry, BuildingPBRPS.hlsl) ----
    // [missing term] main_building damps the base and sharpens the surface in
    // the rain; main() had NO wet response at all, so cars stayed dry-looking
    // beside wet buildings. CPU folds config->vehWetEnv into PS c20.z, so this
    // block is a no-op (c20.z == 0) whenever the toggle is off.
    float wetRoadsVeh = saturate(iblAmbient.z);
    if(wetRoadsVeh > 0.01){
        baseColor *= lerp(1.0, 0.85, wetRoadsVeh);   // water absorption
        glossiness  = lerp(glossiness, 0.9, wetRoadsVeh);
    }

    // (paintNoise.y/z = noiseScale/edgeBlend, reserved for future reflection breakup)

    // ---- Paint tint from carcols ----
    float3 paintTint = matCol.rgb;

    // ---- Core PBR vectors ----
    float NdotV = max(dot(N, V), 0.0);

    // F0: dielectric reflectance, optionally tinted by paint color
    float3 F0 = lerp(float3(specularF0, specularF0, specularF0), paintTint * specularF0, specTint);
    // Chrome / metal (docs/reports/vehicle-unification.md): the metal's F0 is its
    // own texel colour (albedo -> specular), so the GGX sun / light / cluster
    // lobes of chrome carry the texture detail. Identity for metalW == 0.
    // Keep chrome F0 metallic even when the diffuse texel is dark (dark texels
    // previously crushed F0 to plastic range -> "wet plastic" chrome). Floor
    // preserves metal identity; tint still responds to coloured chrome texels.
    F0 = SpecMetalF0(F0, texelRGB, metalW);

    // Energy conservation for specular ONLY — diffuseScale is NOT applied to
    // baseColor because IN.color.rgb already has game lighting baked in.
    // Applying it to vertex-lit color would darken/wash out the paint.
    // (metallicFactor - a second, F0-derived metal measure - was folded into
    // metallicness: two metal weights in the reflection path disagreed.)

    // Fresnel for specular energy split (kD not used for the VS-baked directional
    // diffuse — that is already energy-managed by the game). It IS used for the
    // new cluster-light diffuse term further down.
    float3 F_atNdotV = F_Schlick(NdotV, F0);
    float3 kDv = saturate(1.0 - F_atNdotV);

    // ---- Daylight sky-lift (vehicle diffuse only) ----
    // The timecycle ambient reaching car materials is near-zero (live log:
    // raw=(0,0,0), final=0.034), so non-sunlit faces were lit almost entirely by
    // the baked prelight. Sample the dynamic-sky capture by elevation and apply a
    // small MULTIPLICATIVE lift: it scales the existing paint colour, so it can
    // never grey/wash the paint (the additive version pushed saturated colours
    // into the tonemap's desaturating top end) and never lifts true blacks.
    // Self-extinguishes at night, stronger on sky-facing surfaces.
    // s3 (iblTex) is unbound whenever g_iblTex is NULL (vehiclePipe.cpp clears
    // the stage then), so an unbound read must be a defined no-op: keep the
    // term only when the sample has content (same rule as SkyHemisphereTint
    // and ContentW below). NaN from an undefined read fails the
    // comparison and is rejected too. layerCfg.y (c46.y) is the CPU-side
    // availability flag (1 = s3 bound), so the term is also hard-gated on the
    // actual binding, not just on the LF(4) layer bit. Content present and
    // bound -> bit-identical.
    float skyElev = SkyElevation(N);
    // FiniteSample: an unbound s3 can be NaN; NaN * Content(NaN) is still NaN
    // (0 * NaN == NaN), so sanitize the sample once before every use.
    float3 skyFill = FiniteSample(SkySample(skyElev));
    baseColor *= 1.0 + Luma(skyFill) * 0.22 * lB4 * layerCfg.y * skyElev * Content(skyFill);

    // ---- Dark-paint lift (near-black carcols) ----
    // Root cause: VS bakes lighting as (ambient*surfAmb + sun*...)*matCol and PS does
    // baseColor = diff.rgb * IN.color.rgb, so matCol luma ~0.03 (black Sabre) crushes
    // the body to ~0.01-0.02 linear (~13-16 sRGB) regardless of ambient/sky.
    // The multiplicative sky-lift above can't recover true blacks. Add a bounded,
    // ambient-tinted sheen that only activates for very dark dielectric paints.
    //   paintLuma = Rec.601 luma of matCol (0.033 for the reported black Sabre,
    //               0.02-0.04 for true-black police/dark carcols).
    //   darkPaint = 1 at luma<=0.04, fades to 0 by luma>=0.12 (saturated/bright
    //               paints unchanged). metallicness gate keeps chrome/wheels out.
    //   lift = diff.rgb * ambientColor.rgb * darkLift * lB0.
    // TRUE-BLACK CAP (docs/reports/color-residue-fix.md): the uncapped
    // 0.18 * darkPaint lift added ~0.18*0.8 = 0.144 linear at ambient 0.8 even
    // for pure-black paint, so black police panels read grey/taupe (sRGB
    // 86-120). The lift is now bounded by the paint's OWN albedo luminance:
    //   liftCap = kDarkLiftMax * saturate(paintLuma / 0.037)
    //             (kDarkLiftMax = 0.060 linear at luma >= 0.037, and it goes to
    //              EXACTLY 0 as paintLuma -> 0: luma 0.00 -> 0,
    //              0.02 -> 0.032, 0.033 -> 0.053, 0.037+ -> 0.060).
    //   darkLift = min(0.18 * darkPaint, liftCap).
    // At matCol luma 0.033, ambient 0.8: lift = diff * ambient * 0.053
    //   = 0.8 * 0.053 = 0.042 linear added to the ~0.026 ambient*matCol body
    //   -> ~0.068 linear before tonemap/env (exposure 0.39 Hable -> ~0.01
    //   linear -> ~30-45 sRGB with the env/clearcoat sheen), vs the old
    //   0.144 lift -> ~115 sRGB grey. Reads black with sheen.
    // At night (ambient ~0.2): lift = 0.2 * 0.053 = 0.011 linear on a body of
    //   ambient*matCol ~0.0066 -> small sheen lift only (night not regressed).
    // Bright/saturated paint: darkPaint is still 0 for luma >= 0.12, so the
    //   term adds exactly zero (bit-identical); chrome/wheels gated by
    //   metallicness as before. reflTint / lobe floor / glossBand still key
    //   off darkPaint (the "sheen only" path for black paint) unchanged.
    // Gated on lB0 so vehPBRLayers base-bit-off still disables this contribution.
    float paintLuma = dot(matCol.rgb, float3(0.299, 0.587, 0.114));
    float darkPaint = saturate((0.12 - paintLuma) / 0.08) * (1.0 - saturate(metallicness * 4.0));
    float liftCap = 0.060 * saturate(paintLuma * (1.0 / 0.037));
    float darkLift = min(0.18 * darkPaint, liftCap);
    baseColor += diff.rgb * ambientColor.rgb * darkLift * lB0;

    // ---- Diffuse: VS vertex color already has full game lighting ----
    // Ambient + 7 directional lights baked into IN.color.rgb by the VS.
    // PBR specular and env reflection layer ON TOP of game-lit base.
    // Matches the building pipe approach (BuildingPBRPS.hlsl [main_building]).
    float3 layer1 = baseColor * lB0;

    // Sun direction for specular (from PS c12; buildings read theirs from the VS)
    float3 sunContrib = directCol.rgb;
    float NdotL_sun = max(dot(N, L), 0.0);

    // ---- Environment Reflection: clearcoat Fresnel drives visibility ----
    // Car paint has a clearcoat — env reflections visible at all angles, stronger at grazing
    // QUALITY GATE (quality.hlsli SFX_ENV_REFLECTION, ON at MEDIUM+):
    // SFX_ENV_REFLECTION == 0 (LOW) skips the whole env/IBL composite; layer2
    // falls back to the body colour (the #else at the end of this block).
    // Scene-lighting envelope shared by env reflection (R-11) and direct specular:
    // keeps specular and env reflection energy-consistent at dusk/night so the
    // specular highlight doesn't wash out while the env is dimmed. Floor 0.15
    // matches the env path (dark/night still reads, but not blown out).
    float ambScale = max(Luma(ambientColor.rgb), Luma(skyFill));
    float specEnvScale = SpecSceneScale(ambScale);
#if SFX_ENV_REFLECTION
    float3 R_world = reflect(-V, N);
    // Env reflection strength knob. iblParams.x was the (dead) specular slot;
    // it is now repurposed so reflection tuning needs no extra register.
    // Ordered positive test: floor c3.x at 0 (a stale negative value would
    // extrapolate legacy-mode envCol, which multiplies by envIntensity
    // directly). fxc treats a constant read as non-NaN (X3577) and folds this
    // to max(c3.x, 0), so there is no NaN branch to keep here.
    float envIntensity = (iblParams.x > 0.0f) ? iblParams.x : 0.0f;
    // Strength placement [energy-consistent composite].
    // Legacy scaled the env CONTENT by envIntensity while kr still REMOVED kr
    // of the body, so turning the strength slider down darkened the paint by
    // kr instead of weakening the reflection (lerp(body, dim*env, kr) =
    // body*(1-kr) + dim*env*kr). Energy mode keeps the content at full scale
    // and puts the knob on the Fresnel COVERAGE (kr *= intensity): bit-
    // identical at intensity 1.0, body fully intact at low intensity.
    // chromeParams.z carries the mode (0 = legacy). See config->vehEnvStrengthMode.
    // ONE source -> ONE tint -> ONE composite (EnvComposite at the top).
    // BP cube path: sample dynamic cube snapshot by world reflection vector.
    // Fallback to legacy 2D perspective env map when cube is unavailable.
    float envRawW = 0.0;
    float3 envRefl = float3(0.0, 0.0, 0.0);
    if(layerCfg.z > 0.5){
        // Cube snapshot has 1 mip level (levels=1); use LOD 0.
        envRefl = texCUBElod(envCubeTex, float4(R_world, 0.0)).rgb;
        envRawW = ContentW(envRefl);
        envRefl = FiniteSample(envRefl);
    }else{
        // Project the reflection vector into the perspective env render (EnvReflUV).
        float2 envReflUV = EnvReflUV(R_world);
        // Gloss-driven env mip (RAGE's CalculateDualParabMapMIP): the probe is
        // sampled at LOD = (1 - gloss) * MAX_ENV_LOD so glossy paint gets a
        // blurred reflection and chrome a sharp one. saturate guards a material
        // gloss outside [0,1] and keeps LOD >= 0 (negative LOD is undefined in
        // D3D9). tex2Dlod is ps_3_0-legal; on a single-mip probe the LOD clamps
        // to level 0, which is exactly the previous tex2D behaviour.
        float envLod = (1.0 - saturate(glossiness)) * MAX_ENV_LOD;
        envRefl = tex2Dlod(envMapTex, float4(envReflUV, 0.0, envLod)).rgb;
        // Content decided BEFORE the mask: a masked-to-black region means "the mask
        // says no reflection here", not "reflectionTex failed to render" - so it
        // must NOT trigger the fallback chain below (that fade stays a fade).
        envRawW = ContentW(envRefl);
        // Mask: authored in reflection-RT UV space == envReflUV. Gated on the CPU
        // flag only (uniform per draw) - the old per-pixel Content() gate switched
        // the mask on/off along the env render's dark edges (speckle).
        if(iblAmbient.w > 0.5)
            envRefl *= tex2D(maskTex, envReflUV).rgb;
        // NaN guard: an undefined s1 sample or mask read must be a defined zero.
        // The source lerps below keep NaN at weight 0 (NaN * 0 == NaN), so
        // sanitize the sample itself instead of relying on envRawW.
        envRefl = FiniteSample(envRefl);
    }
    // IBL / dynamic-sky sample: s3 is a SKY CAPTURE laid out by elevation, not
    // a perspective render, so it is read with SkySample's convention (the old
    // tex2D(iblTex, envReflUV) read it as if it were the env map). layerCfg.y =
    // s3 actually bound; NaN * 0 is still NaN, so sanitize before scaling.
    float3 iblSample = FiniteSample(SkyElevationSample(R_world)) * layerCfg.y;
    // Source-validity fallback env -> ibl -> sky, with a SMOOTH source weight:
    // a hard Content() test flips the source between neighbouring pixels.
    float3 envSrc = envRefl;
    if(iblAmbient.y > 0.5){
        // Smooth ibl -> sky choice (no per-pixel ternary pop).
        float3 fallback = lerp(skyParams.rgb, iblSample, ContentW(iblSample));
        envSrc = lerp(fallback, envRefl, envRawW);
    }
    // Toggle off => weight pinned to 1 (legacy); on => an empty environment
    // replaces nothing. envW also gates the composite coverage below.
    float envW = (iblAmbient.y > 0.5) ? ContentW(envSrc) : 1.0;
    envSrc = (envW > 0.0) ? envSrc : float3(0.0, 0.0, 0.0);  // NaN-safe for the composite

    // Constant per-material reflection tint: paint keeps its hue at EVERY
    // angle. The old lerp(matCol, white, F) shifted the reflection's hue across
    // the panel as the Fresnel rose (red paint -> white mirror at the edge).
    // Metals reflect neutrally. Mix paint colour modestly (0.35) so reflections
    // carry the body hue (not untinted neon chrome) but stay bright enough to
    // read on dark paints. 0.50 was too dark on brown/maroon; 0.25 was too white.
    // Dark-paint relaxation: for near-black matCol (darkPaint>0, computed above)
    // the 0.35 tint drove reflTint to ~0.66 and hid sky/env on black paint.
    // Ease tint to 0.19 at darkPaint==1 (reflTint ~0.81) so reflections read
    // while still carrying a hint of body hue. No-op for normal/bright paints.
    float tintStrength = 0.35 * (1.0 - metallicness) * (1.0 - 0.45 * darkPaint);
    float3 reflTint = lerp(float3(1,1,1), matCol.rgb, tintStrength);
    // Metal reflection hue = the texel's own colour (chrome detail), identity at metalW == 0.
    // Floor prevents dark baked texels from turning chrome into dark/wet plastic while
    // still allowing texture-driven hue/detail (polished metal, not matte black).
    reflTint = lerp(reflTint, max(texelRGB, float3(0.30, 0.30, 0.30)), metalW);
    // Sun glint: hue-preserving boost where the mirror direction hits the sun.
    // The env render already contains the sun, so this is a lift for a blurry
    // capture - not a second light - and it is gated on the spec layer (lB2).
    // Ordered positive test: fxParams.y is the pow() exponent; floor at 1 so
    // a stale c1.y can never reach pow(x, 0) (NaN in ps_3_0) or steepen the
    // glint. fxc treats a constant read as non-NaN (X3577) and folds this to
    // max(c1.y, 1), so there is no NaN branch to keep here.
    float envPow = (fxParams.y > 1.0f) ? fxParams.y : 1.0f;
    float envGlint = pow(saturate(dot(R_world, L)), envPow);
    float3 envCol = envSrc * reflTint * (1.0 + 0.20 * envGlint * lB2);
    // Sky tie: ONE multiplicative hue tie (SkyHemisphereTint). The old code
    // ALSO lerped a flat sky colour into the reflection, but the env render
    // already contains the sky (double sky). lB5 keeps the sky layer
    // switchable; c28.w is the skyReflect strength. Scaled down (0.35) so the
    // tie tints gently instead of saturating reflections into flat cyan/neon.
    envCol *= lerp(float3(1,1,1), SkyHemisphereTint(skyFill), lB5 * saturate(skyParams.w) * 0.35);
    // ---- RAGE ambient-scaled reflection + exponent softening (R-11) ----
    // RAGE anchor: lighting_common.fxh:494-501 (calculateReflection):
    //   refl *= max(naturalAmbientScale, artificialAmbientScale);
    //   refl  = lerp(refl / PI, refl, saturate(specularExponent / 563));
    // RAGE's ambient scales are material scalars; the equivalents here are the
    // timecycle ambient level (ambientColor, PS c24) and the captured sky
    // (skyFill). Floor raised modestly (0.15) so dusk/night ambient doesn't
    // erase the cube/env reflection entirely (the cube already carries scene
    // brightness); still dims heavily vs day. Chrome/paint remain grounded.
    // The 563 Blinn-Phong constant is already remapped inside
    // PBR_ReflLobeWeight (env.hlsli:194) from our GGX roughness, so this adds
    // NO register and NO constant: the scale rides c24 + skyFill, the lobe
    // weight rides c22.x (pbrParams.x, glossiness).
    // Identity limits: ambScale == 1 and glossiness == 1 give max(1,0.15)==1
    // and PBR_ReflLobeWeight(0) == 1.
    // NOTE: ambScale/specEnvScale is hoisted outside #if SFX_ENV_REFLECTION so
    // the direct specular lobe can use the same scene-lighting envelope (keeps
    // spec and env reflection in-scene/energy-consistent at dusk; prevents
    // specular washout when env is dimmed but sunContrib is still bright).
    envCol *= specEnvScale;                                     // :494-495, modest floor
    // Dark-paint lobe floor: PBR_ReflLobeWeight drops to ~0.32 for gloss 0.15
    // (rough clearcoat lobe), which makes black low-gloss paint lose sky shape.
    // Lift floor only for dark dielectric paints; normal/metallic unchanged.
    float lobeW = PBR_ReflLobeWeight(1.0 - glossiness);
    envCol *= max(lobeW, lerp(0.0, 0.42, darkPaint));           // :498-501 + dark-paint floor
    // Clearcoat Fresnel: physical F0 (0.04 dielectric -> material F0 for
    // metal). fxParams.y is envPower and drives ONLY the glint above - it must
    // never drive gloss (c22.x) or saturate to a flat 1.0.
    // LA1992 polish: the clear coat sits at the dielectric-water/glass range
    // (F0 0.06) instead of the bare 0.04 pigment interface.
    float clearcoatFresnel = SchlickFresnelScalar(NdotV, lerp(0.06, max(specularF0, 0.06), metallicness));
    // carcols shininess (fxParams.w, 0..4) WIDENS the band, bounded: the old
    // (1 + 2*shine) tripled F and saturated kr to 1.0 by ~80 deg on every car -
    // the mirror-ball edge.
    // Ordered positive test: clamp the weight to [0,4] (a stale negative c1.w
    // would otherwise be passed to min() unclamped; the old saturate already
    // collapsed it to shineK 1.0, so this is value-identical).
    float carcolsShine = (fxParams.w > 0.0f) ? min(fxParams.w, 4.0f) : 0.0f;
    float shineK = 1.0 + 0.5 * saturate(carcolsShine * 0.25);
    // Chrome clearcoat highlight strength (c44.x; 0.6 = legacy identity).
    // saturate: clampChromeParams pins c44.x to [0,1]; clamping here keeps
    // the clearcoat weight in [0,1] and turns a NaN constant into 0.
    float ccStr = lerp(0.6, saturate(chromeParams.x), metallicness);
    // Reflection COVERAGE (kr) = clearcoat Fresnel widened by shininess, plus a
    // GLOSS-DRIVEN clearcoat band. The old flat 0.03 base band left glossy
    // paint with only the ~4% physical Fresnel face-on: a parked/side-on car
    // (NdotV ~0.6-0.85) showed almost no sky on hood/roof/trunk and read matte
    // against the LA1992 references. The band scales with glossiness^2 so
    // matte/trim rows (glossiness 0.25 -> ~0.015) stay nearly reflection-free
    // while gloss/clearcoat paint (0.90..0.95 -> ~0.20-0.24) carries a visible
    // but controlled sky/env sheen across the panel, peaking at grazing angles
    // with Fresnel. Tuned up from 0.02+0.12*g^2 (too flat) while keeping below
    // the old neon 0.04+0.34*g^2. Chrome/wheel keep the metallic floor.
    // Dark-paint boost: +0.04*darkPaint gives black low-gloss paint a small
    // clearcoat band (0.0345 -> 0.0745 at gloss 0.15) so sky reflection reads.
    // Bounded, dielectric-only, no-op for normal paints (darkPaint==0).
    float glossSmooth = saturate(glossiness);
    float glossBand = 0.03 + 0.20 * glossSmooth * glossSmooth + 0.04 * darkPaint * (1.0 - metallicness);
    float kr = saturate(clearcoatFresnel * shineK + glossBand * (1.0 - 0.45 * metallicness));
    // Metal coverage: the texel albedo decides how much hemisphere the metal
    // mirrors (dark baked detail = less mirror, bright polished = full mirror).
    // metalW == 0 -> the old flat metallicness * 0.65 literal (bit-identical).
    // Floor raised (0.30 -> 0.60) so dark-chrome texels stay mirror-metallic at
    // night instead of collapsing to dark plastic (wet-plastic defect).
    kr = max(kr, metallicness * 0.65 * lerp(1.0, lerp(0.60, 1.0, saturate(diffLuma * 1.25)), metalW));
    // Strength knob (c44.z mode): exactly ONE of coverage/content, never both.
    // Energy mode (default) scales the COVERAGE, legacy scales the CONTENT.
    float kScale = 1.0;
    float eScale = 1.0;
    if(chromeParams.z > 0.5) kScale = saturate(envIntensity);
    else                    eScale = envIntensity;
    // Wet roads widen the band (a glassy film mirrors more of the hemisphere).
    kScale *= lerp(1.0, 1.5, wetRoadsVeh);
    kr = saturate(kr * kScale * envW * lB1);
    // Cap reflection coverage: paint capped below chrome so body paint reads as
    // clearcoat (not mirror-ball) while chrome/wheels stay readable. Raised
    // modestly from 0.45 so the cube/env reads on hood/roof; still tamed.
    kr = min(kr, lerp(0.58, 0.88, metallicness));
    // Wheel env policy (@43@ "env on the wheel doesn't abide by the masks or
    // the cut out and just slowly rotates"): vanilla suppresses env/spec on
    // wheel atomics entirely (vehiclePipe hasSpec = flags&4 && !renderingWheel
    // at 7 sites), while the PBR path binds env anyway and the metallic floor
    // above (metallicness*0.65, wheel row = 0.6 -> 0.39) composited a strong
    // sky/env blob over hub and wire faces - golden reflection imposed across
    // spoke cutouts, pale-blue wash over dark wire gaps (day), rotating with
    // the spinning spoke normals. Scale the COVERAGE (not the content) down
    // for wheel draws so the wheel texture's own design stays readable; the
    // alpha clip at the top of main() already kills the term entirely in
    // cutout holes, and grazing-angle Fresnel keeps a subtle alloy sheen.
    // Metalness-aware: metal rims (metallicness ~0.6) keep more reflection
    // than a flat tire-like surface so they read as metal; chrome rims keep
    // a bit more. Still capped below body paint to avoid the spinning-blob.
    // Non-wheel draws (body paint / chrome / trim) never see isWheel ->
    // byte-identical. SM3.0 lerp, no new register.
    float wheelEnvKeep = lerp(0.25, 0.55, saturate(metallicness));
    kr *= lerp(1.0, wheelEnvKeep, isWheel);
    // ONE composite: the env COVERS kr of the body (energy split, no double
    // count), delta luma-capped so a bright sky cannot blow out the panel.
    // Paint cap raised modestly (0.62) for visible sky/world detail; metal cap
    // keeps chrome readable. EnvComposite still limits negative darkening.
    float envCap = lerp(0.62, 1.25, metallicness);
    float3 layer2 = EnvComposite(layer1, envCol * eScale, kr, envCap);

    // [missing term: standalone MOBILE sun glint]
    // main_mobileVehicle adds pow(dot(reflectV, sunDir), 10) * strength * 2
    // * sunColor directly on top of its env lerp — texture-INDEPENDENT, so the
    // highlight survives a dead reflectionTex (Modern's envGlint is multiplied
    // by the env source and dies with it). Off by default
    // (config->vehEnvGlint = 0) because Modern already carries the GGX sun lobe
    // and envGlint; also gated by LF(2) (sun/spec layer) so the existing layer
    // bitmask can switch it off independently.
    if(chromeParams.w > 0.0){
        float mobileGlint = pow(saturate(dot(R_world, L)), 10.0);
        layer2 += reflTint * sunContrib * (mobileGlint * chromeParams.w * 2.0) * lB2;
    }
#else
    // SFX_ENV_REFLECTION == 0 (SKYGFX_QUALITY < MEDIUM): body colour only.
    // No envMapTex/maskTex/iblTex sample, no Fresnel coverage, no glint: the
    // reflection block above (R_world, envSrc, kr, envCol, layer2) is not
    // compiled at all. EnvComposite(body, ..., k = 0) is exactly `body`, so
    // this is the same value the composite returns with zero coverage.
    float3 layer2 = layer1;
    // Clearcoat strength is shared with the sun / 6-light / cluster lobes
    // below, so the LOW variant still computes it (the HIGH variant computes
    // the identical expression inside the block above).
    float ccStr = lerp(0.6, chromeParams.x, metallicness);
#endif

    // ---- Shared specular material block (SpecCommon.hlsl) ----
    // Captures the lobe inputs ONCE for all three light loops below. Values
    // are the exact expressions the call sites used inline (F0 after the
    // chrome floor, 1.0 - glossiness with glossiness untouched since the wet
    // block, ccStr defined by both #if variants above) -> bit-identical.
    SpecMaterial sm;
    sm.F0    = F0;
    sm.sigma = 1.0 - glossiness;
    sm.cc    = ccStr;

    // ---- Specular: GGX/Smith for direct sun highlight ----
    // glTF KHR_materials_pbrSpecularGlossiness: D_GGX and V_SmithCorrelated
    // take σ = (1 - glossiness) and square internally to get α = σ²
    float3 specTotal = float3(0, 0, 0);
    if(NdotL_sun > 0.0){
        float3 H = HalfVecSafe(V, L);
        float NdotH = max(dot(N, H), 0.0);
        float LdotH = max(dot(L, H), 0.0);
        specTotal += SpecLobe(sm, NdotH, NdotV, NdotL_sun, LdotH) * NdotL_sun * sunContrib;
        // Clearcoat specular: white dielectric highlight on top of paint
        float3 ccLobe = ClearcoatSpec(NdotH, NdotV, NdotL_sun, LdotH, 0.25) * NdotL_sun * sunContrib * sm.cc * lB6;
        // ---- RAGE wide second specular lobe (R-10) ----
        // Anchor: vehicle_common.fxh:3587-3618 (forward), :3826-3869, :4470-4514.
        //   spec2Factor = 15.0 ; spec2Intensity = 0.75
        //   _spec2Intensity = spec2Intensity * secondSpecIntScale * baseColor.r * specMap.xyz
        //   _spec2Factor   *= specMap.w
        //   secondSpecular  = spec2Color * _spec2Intensity * pow(NdotH, _spec2Factor)
        //   diffuseColor   += secondSpecular          // no NdotL, no Fresnel in RAGE
        // Ported without a spec map (specMap -> 1, secondSpecIntScale folded into
        // the fixed 0.75), spec2Color = sun colour (directCol, c12).
        // GATE: the existing clearcoat/second-spec weight - c44.x through ccStr,
        // masked by the clearcoat layer bit (lB6). w == 0 keeps the old line
        // verbatim (the else branch), so the output is bit-identical.
        // ENERGY: the wide lobe is paid for out of the clearcoat lobe
        // (scale by 1-w), so the second lobe redistributes the highlight
        // instead of adding a second one on top.
        // The shared sun half-vector H above is reused: no extra normalize.
        // DEVIATION (allowed by the brief's risk note): it sits inside the
        // NdotL_sun branch, so it is implicitly NdotL-gated; RAGE is not.
        float spec2W = saturate(ccStr) * lB6;
        if(spec2W > 0.0){
            float wideSpec = pow(NdotH, 15.0) * 0.75 * baseColor.r;
            specTotal += ccLobe * (1.0 - spec2W) + sunContrib * (wideSpec * spec2W);
        } else {
            specTotal += ccLobe;
        }
    }
    for(int i = 0; i < 6; i++){
        float3 lightC = lightCol[i].rgb;
        // Skip lights the game left black (most of the 6 slots at any time):
        // a zero light adds exactly zero, but the full GGX+Smith+Schlick body
        // below is ~40 instructions. Threshold is sub-LSB (|colour| < 1e-3).
        if(LightBlack(lightC)) continue;
        float3 Ll = -lightDir[i];
        float3 H = HalfVecSafe(V, Ll);
        float NdotL = max(dot(N, Ll), 0.0);
        float NdotH = max(dot(N, H), 0.0);
        float LdotH = max(dot(Ll, H), 0.0);
        if(NdotL > 0.0){
            specTotal += SpecLobe(sm, NdotH, NdotV, NdotL, LdotH) * NdotL * lightC;
            // Clearcoat per-light
            specTotal += ClearcoatSpec(NdotH, NdotV, NdotL, LdotH, 0.25) * NdotL * lightC * sm.cc * lB6;
        }
    }

    // ---- Clustered Point Lights (Forward+) ----
    // ClusterResolve2 (PBRSharedPS.hlsl) returns the two nearest in-range lights of
    // this pixel's tile; the loop is capped at 2 (see its header for why the
    // dynamic constant index cannot become a texture fetch).
#if SFX_CLUSTER_LIGHTS
    float3 clusterDiffuse = float3(0, 0, 0);
    float3 clLc[2]; float clAt[2]; float3 clCol[2];
    ClusterResolve2(vpos.xy, IN.WorldPos.xyz, clLc, clAt, clCol);
    [unroll] for(int ck = 0; ck < 2; ck++) {
        if(clAt[ck] > 0.0) {  // in range, lit, non-black
            float3 Lc = clLc[ck];
            float atten = clAt[ck];
            float NdotLc = max(dot(N, Lc), 0.0);
            if(NdotLc > 0.0) {
                float3 Hc = HalfVecSafe(V, Lc);  // guard: normalize(V+Lc) is NaN when V == -Lc
                float NdotHc = max(dot(N, Hc), 0.0);
                float LdotHc = max(dot(Lc, Hc), 0.0);
                specTotal += SpecLobe(sm, NdotHc, NdotV, NdotLc, LdotHc) * NdotLc * clCol[ck] * atten;
                // Clearcoat per-cluster-light (0.05, not the 0.25 of the sun /
                // 6-light paths, and NOT gated by lB6 - kept as-is).
                specTotal += ClearcoatSpec(NdotHc, NdotV, NdotLc, LdotHc, 0.05) * NdotLc * clCol[ck] * atten * sm.cc;
                // Diffuse from cluster lights. Vehicles accumulated ONLY specular
                // before this, so street lamps lit the road but left car bodies as
                // black silhouettes at night. Mirrors the building entry's
                // clusterDiffuse (BuildingPBRPS.hlsl [main_building]).
                clusterDiffuse += ClusterDiffuse(Lc, atten, clCol[ck], N, V, NdotV, baseColor, kDv, 1.0 - glossiness);
            }
        }
    }
#else
    // SFX_CLUSTER_LIGHTS == 0 (SKYGFX_QUALITY < HIGH): zero light contribution.
    // The resolver, its tile texture (s5), its constants (c45/c48/c80) and the
    // per-light BRDF bodies are not compiled; the composite below adds nothing.
    float3 clusterDiffuse = float3(0, 0, 0);
#endif

    // Edge highlight: subtle Fresnel rim catches sun at grazing angles.
    // Reduced from 0.45 — game lighting already has edge detail from VS.
    float rimFresnel = pow(1.0 - saturate(NdotV), 2.0);
    // c43.z = rimGain (vehRimLight slider / style preset; default 1.0 = identity).
    float3 rimLight = sunContrib * rimFresnel * 0.10 * rimGain * lB3;

    specTotal *= 1.0 * lB2;  // visible sun glints
    // Part A3 (envSpecularityMult, PS c44.y): the CPU surfProps.specular mult was
    // dead (main() never reads surfProps.y / c0.z), so the slider did nothing.
    // Scale the final spec combine here instead — c44.y default 1.0 = identity.
    // (Global specular scale approximation; chromeEnvBoost rides c3.x separately.)
    // Ordered positive test: c44.y is a non-negative multiplier (default 1.0
    // = identity); a stale negative value reads as 0 = no specular.
    specTotal *= (chromeParams.y > 0.0f) ? chromeParams.y : 0.0f;
    // Energy/scene consistency: direct specular uses the same ambient/sky
    // envelope as env reflection (R-11). Without this, dusk/night ambient dims
    // env (specEnvScale ~0.15-0.4) but specular stays at raw sunContrib and
    // washes the paint out with white highlights. Floor 0.15 keeps night
    // light-pickup alive.
    specTotal *= specEnvScale;

    // ---- COMPOSITE ----
    // layer1 = VS game lighting (ambient + 7 directional × matCol, matches building pipe)
    // layer2 = layer1 + additive env gloss (glass-style: env × intensity, added on top)
    // specTotal and rimLight are additive on top
    float3 color = layer2;
    color += specTotal;                                // specular highlights (base + clearcoat)
    color += rimLight;                                 // Fresnel rim on top of clearcoat
    color += clusterDiffuse;                           // street-lamp diffuse (was missing)

    // Output linear HDR — PostFX TonemapPass handles everything
    // c43.w = per-texture alpha override (1 = force opaque, 0 = texture alpha).
    return float4(max(color, 0.0), lerp(diff.a, 1.0, vehAlphaParams.w));
}

// ============================================================
// LEGACY VEHICLE ENTRY POINTS
// Each compiled independently via /E <entry>
// ============================================================

// ============================================================
// Pass: PS2 env + spec dual-layer
// Entry: main_ps2EnvSpecFx
// ============================================================
struct PS_INPUT_PS2SPEC {
    float4 position : POSITION;
    float3 texcoord1 : TEXCOORD0;
    float3 texcoord2 : TEXCOORD1;
    float4 envcolor  : COLOR0;
    float4 speccolor : COLOR1;
};

float4 main_ps2EnvSpecFx(PS_INPUT_PS2SPEC IN) : COLOR
{
    float4 color = tex2D(envMapTex, IN.texcoord1.xy) * IN.envcolor;

    // Specular mask (s2) is bound ONLY by the vehicle FX path and only when
    // hasSpec (vehiclePipe.cpp); the building FX path binds s1 alone and its
    // VS (ps2BuildingFxVS) never writes COLOR1, so both the mask sample and
    // speccolor are undefined there. Gate the term on real weights so an
    // unbound read is a defined no-op: with a bound mask and a non-zero spec
    // colour the math is unchanged (mask * spec * 1). NaN weights fail the
    // comparisons and drop the term.
    float4 maskSample = tex2D(maskTex, IN.texcoord2.xy);
    // Branch instead of a 0/1 multiplicative weight: a NaN sample times 0 is
    // still NaN (NaN * 0 == NaN) and would reach saturate() as black.
    if(Content(maskSample.rgb) > 0.5 && Content(IN.speccolor.rgb) > 0.5)
        color += maskSample * IN.speccolor;

    return saturate(color);
}

// ============================================================
// Pass: Specular car FX
// Entry: main_specCarFx
// ============================================================
struct PS_INPUT_SPECCAR {
    float4 position : POSITION;
    float3 texcoord1 : TEXCOORD0;
    float4 envcolor  : COLOR0;
    float4 speccolor : COLOR1;
};

float4 main_specCarFx(PS_INPUT_SPECCAR IN) : COLOR
{
    float4 color = tex2D(envMapTex, IN.texcoord1.xy) * IN.envcolor + IN.speccolor;
    return saturate(color);
}

// ============================================================
// Pass: Mobile vehicle
// Entry: main_mobileVehicle
// ============================================================
struct PS_INPUT_MOBILE {
    float2 texcoord0 : TEXCOORD0;
    float3 texcoord1 : TEXCOORD1;
    float4 color     : COLOR0;
    float3 spec      : COLOR1;
};

float4 main_mobileVehicle(PS_INPUT_MOBILE IN) : COLOR
{
    float4 col = tex2D(diffuseTex, IN.texcoord0) * IN.color;

    float reflLen = length(IN.texcoord1.xy);
    float2 ReflPos = (reflLen > 1e-6 ? IN.texcoord1.xy / reflLen : float2(0, 0)) * (IN.texcoord1.z * 0.5 + 0.5);
    ReflPos = ReflPos * float2(0.5, -0.5) + float2(0.5, 0.5);
    float4 ReflCol = tex2D(envMapTex, ReflPos);
    // NOTE: fxParams.y is the env lerp weight HERE, while main() uses the same
    // component as the sun-glint exponent (envPow). One register, two meanings
    // per entry - the CPU uploads per pipeline, so they never mix at runtime.
    col.rgb = lerp(col.rgb, ReflCol.rgb, fxParams.y);
    col.a += ReflCol.b * 0.125;

    col.rgb += IN.spec;
    col.rgb = saturate(col.rgb);
    return col;
}

// ============================================================
// Pass: Normal-mapped vehicle
// Entry: main_normMapVehicle
// ============================================================
struct PS_INPUT_NORMMAP {
    float2 texcoord0 : TEXCOORD0;
    float3 WorldNormal : TEXCOORD1;
    float3 WorldPos    : TEXCOORD2;
    float4 color       : COLOR0;
    float4 envColor    : COLOR1;
};

float4 main_normMapVehicle(PS_INPUT_NORMMAP IN) : COLOR
{
    float4 diff = tex2D(diffuseTex, IN.texcoord0) * IN.color;
    // Compute view-space reflection vector for camera-rendered sphere map
    float3 N = SafeNormalize(IN.WorldNormal, float3(0, 1, 0));
    // V is a LITERAL here, so SphereEnvMapUV's parallax offset (viewDir.xy *
    // 0.04) is provably zero for this entry - the call is kept for the shared
    // no-pinch sphere formula. IN.WorldPos is also unused (no VPOS needed).
    float3 V = float3(0, 0, 1);  // approximate view dir in view space
    float3 R_world = reflect(-V, N);
    float3 R_view = ToViewDir(R_world);
    float2 envUV = SphereEnvMapUV(R_view, V);
    float4 env = tex2D(envMapTex, envUV);
    // Lerp-replace: env replaces diffuse at grazing angles (clearcoat behavior)
    float envBlend = saturate(IN.envColor.a * 0.8);
    float3 color = lerp(diff.rgb, env.rgb * IN.envColor.rgb, envBlend);
    color.rgb = saturate(color.rgb);
    return float4(color.rgb, diff.a);
}

// ============================================================
// RUBBER/TIRE ENTRY POINT
// Entry: main_rubber
// Rubber/tire: diffuse-dominant (matte) - no specular lobe, plus a small
// grazing sky sheen through the shared EnvComposite (see the entry body).
// c22 = {roughness, F0, tintR, tintG}  (tireParams)
// c23 = {tintB, dirtLevel, wearFactor, 0}  (tireParams2)
// ============================================================
float4 main_rubber(PS_INPUT IN, float4 vpos : VPOS) : COLOR
{
    float3 N = SafeNormalize(IN.WorldNormal, float3(0, 1, 0));
    float3 V = SafeNormalize(IN.ViewDir, float3(0, 0, 1));
    float3 L = SafeNormalize(IN.SunDir, float3(0, 0, -1));

    float4 diff = tex2D(diffuseTex, IN.texcoord0);
    float3 baseColor = diff.rgb * matCol.rgb;

    float roughness  = pbrParams.x;
    float dirtLevel  = paintNoise.y;
    float wearFactor = paintNoise.z;

    // Wet mud DARKENS tires (not brightens). Dry dust is the only brightener.
    float3 wetMud = float3(0.15, 0.12, 0.10);  // dark wet mud
    float3 dryDust = float3(0.35, 0.30, 0.25);  // light dry dust
    baseColor = lerp(baseColor, wetMud, dirtLevel * 0.5);    // wet mud darkens
    baseColor = lerp(baseColor, dryDust * baseColor, wearFactor * 0.15);  // dry dust lightens slightly

    float NdotV = max(dot(N, V), 0.0);
    float NdotL_sun = max(dot(N, L), 0.0);

    // Sky sheen through the SAME composite as the body: a grazing-only Fresnel
    // band (rubber is a dielectric, F0 = 0.04) instead of the old flat
    // multiplicative lift, which brightened every texel equally and ignored the
    // viewing angle. Same s3 rule as the body: unbound (layerCfg.y = 0) or
    // content-less -> no sheen. Kept small - tyres must stay dark and matte.
#if SFX_ENV_REFLECTION
    float3 rubberSky = FiniteSample(SkyElevationSample(N));
    float rubberF = SchlickFresnelScalar(NdotV, 0.04);
    // Sheen weight folded with the diffuse alpha: this draw can run with
    // blending OFF (the CPU rubber TAC reconcile disables it for OPAQUE/
    // CUTOUT textures), so the output alpha cannot hide the sheen - it
    // painted texels whose diffuse alpha is 0 (the flat wheel oval). c43
    // (vehAlphaParams) is NOT uploaded on the rubber path (vehiclePipe.cpp
    // writes it only in the opaque branch), so main()'s lerp(diff.a, 1.0,
    // c43.w) attenuation is not available here; the sampled diffuse alpha is
    // the only alpha this entry can trust. At diff.a == 1 the weight is
    // unchanged.
    float rubberSheen = rubberF * 0.10 * LF(4) * layerCfg.y * ContentW(rubberSky) * diff.a;
    baseColor = EnvComposite(baseColor, rubberSky, rubberSheen, 0.55);
#else
    // SFX_ENV_REFLECTION == 0 (SKYGFX_QUALITY < MEDIUM): body colour only -
    // the sky sheen (iblTex sample + Fresnel band) is not compiled, so tyres
    // keep their dirt/wear-tinted diffuse.
#endif

    // Ambient: rubber is dark and matte — reduce ambient to 35% of timecycle value
    // so tires don't glow brighter than hub caps or wheel wells
    float3 ambient = ambientColor.rgb * baseColor * 0.35;

    // Wrap diffuse — tighter wrap than before, rubber shouldn't scatter this much
    float subsurface = 0.08;
    float wrapDiffuse = saturate((NdotL_sun + subsurface) / (1.0 + subsurface));
    float3 color = baseColor * wrapDiffuse * directCol.rgb + ambient;

    // Point lights — reduced contribution, rubber should stay dark
    for(int i = 0; i < 6; i++){
        float3 lightC = lightCol[i].rgb;
        if(LightBlack(lightC)) continue;  // black-light skip (see main)
        float3 Ll = -lightDir[i];
        float NdL = max(dot(N, Ll), 0.0);
        float wrap = saturate((NdL + subsurface) / (1.0 + subsurface));
        color += baseColor * wrap * lightC * 0.08;
    }

    // Cluster (street) lights — tyres were lit ONLY by the 6 directional lobes,
    // so at night they went pure black while the body received cluster diffuse.
    // Matching the body keeps wheel shading in step with the paint.
    // Two nearest lights of this pixel's tile (ClusterResolve2, PBRSharedPS.hlsl).
#if SFX_CLUSTER_LIGHTS
    float3 tireLc[2]; float tireAt[2]; float3 tireCol[2];
    ClusterResolve2(vpos.xy, IN.WorldPos.xyz, tireLc, tireAt, tireCol);
    [unroll] for(int tck = 0; tck < 2; tck++) {
        if(tireAt[tck] > 0.0) {
            float3 Lc = tireLc[tck];
            float NdotLc = max(dot(N, Lc), 0.0);
            if(NdotLc > 0.0) {
                color += ClusterDiffuse(Lc, tireAt[tck], tireCol[tck], N, V, NdotV, baseColor, 0.5, roughness);
            }
        }
    }
#else
    // SFX_CLUSTER_LIGHTS == 0 (SKYGFX_QUALITY < HIGH): zero light contribution.
    // Tyres keep the directional + ambient result above; nothing is resolved.
#endif

    // Alpha: main() (:811) returns lerp(diff.a, 1.0, vehAlphaParams.w) - the
    // texture alpha, with c43.w forcing the output opaque for an OPAQUE
    // texture. c43 is NOT uploaded on the rubber path (vehiclePipe.cpp writes
    // it only in the opaque branch), so reading it here would consume the
    // previous mesh's value; the CPU rubber TAC reconcile already owns the
    // blend/alpha-test decision from the same verdict. Mirror the rest of the
    // policy: attenuate the texture alpha by the per-vertex (IN.color.a) and
    // per-material (matCol.a) alpha, so a translucent tire material fades the
    // tire instead of only flipping the blend state. Both terms are 1 for the
    // default opaque tire, so the output stays diff.a.
    return float4(color, saturate(diff.a * IN.color.a * matCol.a));
}
