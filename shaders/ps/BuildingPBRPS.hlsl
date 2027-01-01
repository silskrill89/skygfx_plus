// BuildingPBRPS.hlsl - PBR building pixel shader (ps_3_0). ONE entry point.
//   main_building - PBR building (material-driven, not arch-type)
//
// Compile with /E main_building ps_3_0 -> resources/cso/BuildingPBRPS.cso
// (embedded as IDR_BUILDINGPBRPS 239; tools/fast_build.py multi_entry).
//
// SEPARATION (docs/reports/universal-specular.md "Building/vehicle separation"):
// this entry used to be compiled out of VehiclePBR_Modern.hlsl, so the building
// pipeline lived in a file named "Vehicle", borrowed its helpers and shared a
// register header with it. It now has its own translation unit:
//   - shared, register-free lobe math ............ shaders/include/SpecCommon.hlsl
//   - shared registers + helpers (s0/s1/s3/s5, c5/c6/c13/c20/c24/c45/c48/c80,
//     Luma/SkyHemisphereTint/ClusterResolve2/Burley...) ... include/PBRSharedPS.hlsl
//   - building-only registers (c22 pipeUploadPBR block, c23 specularTint,
//     c47 bldEnv, c112 edgeParams) ............... declared below, own entry only
// No vehicle register (c1 fxParams, c3 iblParams, c12 directDir, c19 matCol,
// c25-c28, c43, c44, c46, s2 mask, s6 cube) is declared or read here.
//
// BRDF material properties uploaded via c22 (pipeUploadPBR contract,
// pipelinecommon.cpp — NEVER upload these by hand):
//   c22 = {glossiness, reflectance, clearcoat, subsurface}
//   c23 = {specularTintR, specularTintG, specularTintB, 0}
// clearcoat (c22_3) feeds SpecMaterial.cc; subsurface stays unread.
//
// Uses vertex color as base color (buildings use vertex color).
// Supports day/night blending via vertex alpha.

#include "../include/PBR_Common.hlsl"
#include "../include/quality.hlsli"	// SKYGFX_QUALITY tier -> SFX_CLUSTER_LIGHTS / SFX_ENV_REFLECTION
#include "../include/SpecCommon.hlsl"	// SpecLobe / ClearcoatSpec / SpecSceneScale
#include "../include/PBRSharedPS.hlsl"	// shared registers + helpers (see header)

// ---- Building-only registers -------------------------------------------------
// c22/c23: the pipeUploadPBR block (glossiness/reflectance/clearcoat/subsurface
// and the specular tint). Same register numbers as the vehicle entries but a
// DIFFERENT contract, uploaded by the building cb (buildingPipe.cpp).
float4 pbrParams   : register(c22); // {glossiness, reflectance, clearcoat, subsurface}
float4 paintNoise  : register(c23); // {specTintR, specTintG, specTintB, 0}
// PBR BUILDING env — uploaded per mesh by the PBR cb (buildingPipe.cpp).
// {x = enable, y = material env-map weight, z = sky reflect strength, w = 0}
// See the env block at the end of main_building().
float4 bldEnv      : register(c47);
// Rounded hard-edge normals (procedural), runtime-tunable. The strength is
// PS c112.x, uploaded per PBR building callback from [SkyGfx] edgeSmooth /
// edgeSmoothStrength by buildingPipe.cpp. 0 = OFF (EXACT identity: the blend
// and the normal-map combine both fall to no-ops), 1 = full face-normal blend.
// ON blends the derivative face normal into N where the interpolated normal
// disagrees (a hard edge), re-applies material normal detail through
// PBR_ApplyNormalMapEdge and nudges that UV by PBR_EdgeParaOffset. No new
// sampler: s0 doubles as the detail source (the only sampler this entry
// guarantees bound - the draw requires stage0Ok).
// c112 is free: c112-c116 were the dead per-mesh FX-profile uploads removed
// from buildingPipe.cpp (no shader declares them any more).
float4 edgeParams  : register(c112);

// ---- vs contract (buildingPBRVS) ----
struct PS_INPUT_BUILDING {
    float2 texcoord0 : TEXCOORD0;
    float3 WorldNormal : TEXCOORD1;
    float3 WorldPos    : TEXCOORD2;
    float3 ViewDir     : TEXCOORD3;
    float3 SunDir      : TEXCOORD4;
    // Camera-space normal from buildingPBRVS (TEXCOORD5) — MUST match the VS
    // output list or the halves drift and the env UV reads an undefined
    // interpolator. Ported from GTAIVBuilding_vs' Texcoord1.
    float3 CamNormal   : TEXCOORD5;
    float4 color       : COLOR0;  // vertex color (day/night blend in alpha)
    float4 dayNight    : COLOR1;  // day/night parameters
};

// ============================================================
// Pass: Building (unified PBR - material-driven, not arch-type)
// Entry: main_building
// ============================================================
float4 main_building(PS_INPUT_BUILDING IN, float4 vpos : VPOS) : COLOR
{
    // Base color from texture * vertex color
    float4 diff = tex2D(diffuseTex, IN.texcoord0);
    float3 baseColor = diff.rgb * IN.color.rgb;

    // BRDF material properties from library
    float glossiness   = pbrParams.x;  // from c22 (CryEngine glossiness workflow)
    float roughness    = 1.0 - glossiness;
    float reflectance  = pbrParams.y;
    float3 specularTint = paintNoise.xyz; // c23 = {specTintR, specTintG, specTintB}

    // Wet roads recovery: dayparam[3] = CWeather__WetRoads (0-1)
    // Passed via vertex color alpha from buildingPipe.cpp setDnParams()
    float wetRoads = IN.dayNight.a;

    // Wet surfaces: increase reflectance, decrease roughness, darken diffuse
    // This simulates water filling surface micro-structure (beta restoration)
    if(wetRoads > 0.01){
        // Wet surfaces are smoother (water fills gaps)
        roughness *= lerp(1.0, 0.3, wetRoads);
        // Wet surfaces are more reflective (higher F0)
        reflectance = lerp(reflectance, 0.04, wetRoads);  // water F0 = 0.04
        // Wet surfaces darken slightly (water absorption)
        baseColor *= lerp(1.0, 0.85, wetRoads);
        // Increase glossiness for wet surfaces
        glossiness = lerp(glossiness, 0.8, wetRoads);
    }

    // Normals
    float3 N = SafeNormalize(IN.WorldNormal, float3(0, 1, 0));
    float3 V = SafeNormalize(IN.ViewDir, float3(0, 0, 1));
    float3 L = SafeNormalize(IN.SunDir, float3(0, 0, -1));

    // ---- Rounded hard edges (procedural; strength = PS c112.x from
    // buildingPipe.cpp, 0 = exact identity) ----
    // Accepted baseline ships edge smoothing off (edgeSmoothEnable=0 => c112.x=0).
    // Skip ddx/ddy cross, edge UV/parallax offset (extra diffuseTex sample), and
    // normal-map combine when off; output is bit-identical (N stays normalized).
    const float edgeStrength = edgeParams.x;
    if (edgeStrength > 0.0) {
        // 1) Pull N toward the true face normal only where the interpolated normal
        //    disagrees with it: edgeF > 0 across a hard edge, 0 on a flat pixel.
        // Scale the detail-map combine by the same strength so 0 is an exact
        // identity (PBR_ApplyNormalMapEdge returns early at k == 0, no sample).
        const float edgeMapStrength = 0.35 * saturate(edgeStrength);
        const float edgeParaScale   = 0.01;   // 1% of a detail tile
        float3 Ns = PBR_EdgeSmoothNormal(N, IN.WorldPos, edgeStrength);
        // 2) Edge factor for the parallax nudge: how far Ns moved off N.
        float edgeF = saturate(1.0 - dot(Ns, N));
        // 3) Shift the detail UV by centred noise gated by edgeF (the parallax
        //    path's UV shift), then combine the normal map on the smoothed normal.
        float2 edgeUV = IN.texcoord0
                      + PBR_EdgeParaOffset(edgeF, IN.texcoord0 * 8.0, diffuseTex, edgeParaScale);
        N = PBR_ApplyNormalMapEdge(Ns, edgeUV, diffuseTex, edgeMapStrength);
    }

    // Native-first: N stays the geometry normal (screen-space s4 blend removed,
    // same reason as the vehicle entry: view-space depth-reconstructed buffer
    // must not tilt world-space N). SSAO/PipeChain keep their own s2/s6 consumers.

    // Core PBR vectors
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);

    // F0: dielectric reflectance, optionally tinted by specular tint
    float3 F0 = lerp(float3(reflectance, reflectance, reflectance), baseColor * reflectance, specularTint.r);

    // ---- Shared specular material block (SpecCommon.hlsl) ----
    // Universal-specular port (docs/reports/universal-specular.md section 3):
    // the same SpecMaterial inputs the vehicle entry builds (its own F0/sigma
    // semantics), so SpecLobe below evaluates the IDENTICAL D*F*V product for
    // the same roughness/F0/light.
    SpecMaterial sm;
    sm.F0    = F0;
    sm.sigma = roughness;              // = 1 - glossiness (wet-adjusted above)
    sm.cc    = saturate(pbrParams.z);  // c22_3 clearcoat - uploaded by
                                       // pipeUploadPBR since day one, previously DEAD

    // ---- Scene-lighting envelope (SpecSceneScale = the spec washout fix) ----
    // The vehicle entry scales direct spec by specEnvScale so highlights dim
    // WITH the scene at dusk/night; this entry never did, so facade highlights
    // stayed at raw sunContrib while everything else dimmed (the washout
    // vehicle-reflection-sync.md fixed for cars, never ported here).
    // The sky sample is the SAME fetch the composite below already made
    // (SkyElevationSample(N)) - hoisted, not added: 0 extra texture fetches.
    // FiniteSample first is identity for finite reads; for a NaN/unbound s3 it
    // yields 0 and SkyHemisphereTint's guard returns 1 - same as passing the
    // raw sample straight in (its own guard also returns 1 for NaN).
    float3 skyFillB = FiniteSample(SkyElevationSample(N));
    float specEnvScale = SpecSceneScale(max(Luma(ambientColor.rgb), Luma(skyFillB)));

    // Fresnel
    float3 F_atNdotV = F_Schlick(NdotV, F0);
    float3 kS = F_atNdotV;
    float3 kD = 1.0 - kS;  // dielectric: all non-reflected energy is diffuse

    // NOTE: Ambient is already baked into IN.color.rgb by the VS
    // (OUT.Color = (prelight*surfDiff + ambient*surfAmb) * matCol).
    // baseColor = tex * IN.color already contains ambient.
    // DO NOT add ambientColor again — that creates ambient² and washes out blacks.
    // Industry precedent: Skyrim Community Shaders fixed identical double-ambient bug
    // by setting vertexColor=1 for PBR paths.

    // Direct light from timecycle (PS c5) — 1:1 match with ped pipeline
    float3 sunContrib = directCol.rgb;

    // Diffuse lighting (Burley)
    float3 H = HalfVecSafe(V, L);
    float VdotH = max(dot(V, H), 0.0);
    float diffuse = BurleyDiffuse(NdotL, NdotV, VdotH, roughness);

    // Specular (GGX/Smith) - universal lobe (SpecCommon SpecLobe, the same lobe
    // the vehicle entry calls)
    float NdotH = max(dot(N, H), 0.0);
    float LdotH = max(dot(L, H), 0.0);

    float3 specTotal = SpecLobe(sm, NdotH, NdotV, NdotL, LdotH) * NdotL * sunContrib;
    // Clearcoat lobe (white dielectric F0=0.04, sigma 0.25).
    // Branchless x sm.cc exactly like the vehicle's x ccStr: cc == 0 (most
    // brdfLibrary rows) adds exactly 0, so no dynamic branch is introduced.
    specTotal += ClearcoatSpec(NdotH, NdotV, NdotL, LdotH, 0.25) * NdotL * sunContrib * sm.cc;

    // Multi-light accumulation
    for(int i = 0; i < 6; i++){
        float3 lightC = lightCol[i].rgb;
        // Black-light skip (shared rule): zero light adds exactly zero.
        if(LightBlack(lightC)) continue;
        float3 Ll = -lightDir[i];
        float NdotL_l = max(dot(N, Ll), 0.0);
        if(NdotL_l > 0.0){
            float3 Hl = HalfVecSafe(V, Ll);
            float NdotH_l = max(dot(N, Hl), 0.0);
            float LdotH_l = max(dot(Ll, Hl), 0.0);
            specTotal += SpecLobe(sm, NdotH_l, NdotV, NdotL_l, LdotH_l) * NdotL_l * lightC;
            specTotal += ClearcoatSpec(NdotH_l, NdotV, NdotL_l, LdotH_l, 0.25) * NdotL_l * lightC * sm.cc;
        }
    }

    // ---- Clustered Point Lights (Forward+) ----
    // Two nearest lights of this pixel's tile (ClusterResolve2, PBRSharedPS.hlsl).
#if SFX_CLUSTER_LIGHTS
    float3 clusterDiffuse = float3(0, 0, 0);
    float3 clLc[2]; float clAt[2]; float3 clCol[2];
    ClusterResolve2(vpos.xy, IN.WorldPos.xyz, clLc, clAt, clCol);
    [unroll] for(int ck = 0; ck < 2; ck++) {
        if(clAt[ck] > 0.0) {
            float3 Lc = clLc[ck];
            float atten = clAt[ck];
            float NdotLc = max(dot(N, Lc), 0.0);
            if(NdotLc > 0.0) {
                float3 Hc = HalfVecSafe(V, Lc);
                float NdotHc = max(dot(N, Hc), 0.0);
                float LdotHc = max(dot(Lc, Hc), 0.0);
                specTotal += SpecLobe(sm, NdotHc, NdotV, NdotLc, LdotHc) * NdotLc * clCol[ck] * atten;
                // Clearcoat per-cluster-light: same 0.05 sigma (and no layer
                // gate) as the vehicle cluster path - universal parity.
                specTotal += ClearcoatSpec(NdotHc, NdotV, NdotLc, LdotHc, 0.05) * NdotLc * clCol[ck] * atten * sm.cc;
                // Diffuse from cluster lights (Burley)
                clusterDiffuse += ClusterDiffuse(Lc, atten, clCol[ck], N, V, NdotV, baseColor, kD, roughness);
            }
        }
    }
#else
    // SFX_CLUSTER_LIGHTS == 0 (SKYGFX_QUALITY < HIGH): zero light contribution.
    // Same gate as the vehicle entry: no resolver, no tile fetch, no per-light BRDF.
    float3 clusterDiffuse = float3(0, 0, 0);
#endif

    // Universal dynamic-sky ambient tint — MULTIPLICATIVE (see SkyHemisphereTint):
    // modulates the surface so black stays black and shadows are preserved.
    // Reuses the hoisted skyFillB sample (same single s3 fetch as before).
    float3 ibl = SkyHemisphereTint(skyFillB);

    // Composite (F-Y2 / Y-B, docs/reports/final-fixes-approval.md 5c): the
    // base colour = VS-lit vertex colour modulated by the sky tint
    // (multiplicative => shadows preserved), and EVERY additive term of this
    // composite (direct spec + cluster diffuse + env add) rides ONE
    // application of the shared harmonic headroom law (SpecCommon's
    // HeadroomAdd - the same min(add, head*head/max(add,1e-7)) the VS applies
    // at buildingPBRVS.hlsl:140-146, head taken from the base):
    //   add = specTotal + clusterDiffuse + envAdd; head = 1 - base;
    //   color = base + min(add, head*head/max(add, 1e-7))
    // Non-clipped surfaces: HeadroomAdd returns base + add unchanged (min
    // picks `add` itself) - exactly the old plain sum. Clipped surfaces keep
    // their gradient instead of saturating to the flat white/yellow plate,
    // and clipping past 1.0 is impossible BY CONSTRUCTION (no cap to hit) -
    // this kills the unbounded spec+cluster+env yellow clip/flicker on
    // bark/bush/LOD vegetation. The IBL multiply is folded into the law:
    // HeadroomAdd saturates `base`, so an over-1 tinted base
    // (SkyHemisphereTint can reach ~1.15 on a white texel) enters the law
    // already in-domain; only already-clipped bases change.
    float3 base = baseColor * ibl;
    // Scene envelope on direct spec (same rule as the vehicle entry's
    // specTotal *= specEnvScale): highlights dim with ambient/sky at dusk/night
    // instead of washing the facade out. specEnvScale <= 1 in daylight
    // (identity-ish), floor 0.15 keeps night light-pickup alive.
    specTotal *= specEnvScale;
    float3 add = specTotal + clusterDiffuse;

    // ==== ENVIRONMENT REFLECTION — PORTED FROM THE GTA IV BUILDING PATH ====
    // [the gap this closes] IV, PS2 and Xbox ALL give materials flagged with
    // the envmap bit (`*(int*)&material->surfaceProps.specular & 1`) a
    // reflection: their callbacks bind CustomEnvMapPipeMaterialData::texture
    // to s1 and run a second additive Envcolor = 192/128 * shininess pass
    // (buildingPipe.cpp PS2 :683 / Xbox :809). The PBR cb had no equivalent
    // branch at all, so under Building=PBR those materials rendered FLAT —
    // PBR's reflection path was strictly WEAKER than IV's, which is what this
    // ports (plus a superset term IV does not have).
    //
    // c47 = {enable, materialEnvWeight, skyReflectStrength, 0}:
    //   .x  config->bldEnvReflect   — 0 disables the whole block
    //   .y  1.5 * envData->GetShininess() for an env-mapped material, else 0
    //       (192/128 == 1.5 is the exact Envcolor scale the IV/PS2 FX pass
    //       uses; the CPU only fills it when s1 really holds an env map)
    //   .z  config->bldSkyReflect   — Fresnel-weighted sky reflection from the
    //       already-bound IBL capture, for materials with NO env map
    //   UV  TEXCOORD5 = camera-space normal, `n.xy * 0.5 + 0.5` — IV's model
    //       (GTAIVBuilding_ps does exactly this remap; its c0 = {0.5,0,0,0}
    //       is the same affine map, folded into the expression here).
    // CONSTANT BRANCH NOTE: c47.y and c47.z are filled mutually exclusively by
    // the CPU (y only when s1 really holds an env map, z only for materials
    // with NO env map), so per draw this if/else-if collapses to ONE constant
    // arm. Kept dynamic because it differs per material batch, not per frame.
    // QUALITY GATE (quality.hlsli SFX_ENV_REFLECTION, ON at MEDIUM+):
    // SFX_ENV_REFLECTION == 0 (LOW) drops the env/IBL reflection for buildings
    // too; `color` keeps the body + specular + cluster result (see #else).
#if SFX_ENV_REFLECTION
    // The sky-capture arm below REPLACES the body (energy-consistent lerp,
    // not an addition), so it cannot ride the additive law; it is recorded
    // here and applied to the bounded composite after HeadroomAdd. Zero
    // initialisation = arm compiled out / bldEnv off / dead sky capture.
    float3 skyBlendCol = float3(0.0, 0.0, 0.0);
    float skyBlendW = 0.0;
    if(bldEnv.x > 0.0){
        if(bldEnv.y > 0.0){
            float2 envUV = saturate(IN.CamNormal.xy * 0.5 + 0.5);
            float3 envSample = tex2D(envMapTex, envUV).rgb;
            // Never let a dead/empty sample touch the body: an unbound or
            // black s1 would ADD nothing anyway, but a NaN would poison it
            // (NaN * w is still NaN and renders black) — the same defined-
            // sample rule the IV callback applies by binding the diffuse to s1.
            //
            // ENERGY MODEL: weight the additive env term by the Schlick
            // Fresnel F(NdotV) (PBR_Common F_Schlick) instead of adding a FLAT
            // envSample * bldEnv.y. The PBR base above is already fully lit, so
            // a flat add saturated env-mapped glass/metal facades to white.
            // F is the physically correct reflectance lobe: face-on dielectrics
            // barely add (F -> F0 ~= 0.04) while only grazing views approach a
            // mirror (F -> 1); tinted F0 also keeps metals colour-correct.
            // bldEnv.y remains the CPU-supplied intensity input — it is now
            // gated by F, so a high shininess (1.5 * shininess) no longer
            // blows out. F_atNdotV is guaranteed finite (F0 in [0,1], NdotV in
            // [0,1]) so no NaN can reach the additive. F-Y2: the env term
            // accumulates into `add` so ONE HeadroomAdd below bounds it with
            // the rest of the composite (it used to be `color +=`, i.e. the
            // one additive term that could still clip past 1.0).
            if(Content(envSample) > 0.5)
                add += envSample * F_atNdotV * bldEnv.y;
        }else if(bldEnv.z > 0.0){
            // Superset term (NOT in IV): reflect the sky capture along the
            // mirrored view vector. s3 is already bound by the cb, and y is
            // sampled as ELEVATION — the same convention skyFill and
            // SkyHemisphereTint already use, so no new sampler or UV scheme.
            float3 R = reflect(-V, N);
            // FiniteSample: a NaN sky sample at envW == 0 still poisons
            // lerp(color, NaN, 0) (NaN * 0 == NaN).
            float3 skyEnv = FiniteSample(SkyElevationSample(R));
            float skyValid = Content(skyEnv);
            // Energy-consistent F*env + (1-F)*body (same rule the vehicle
            // lane uses): an environment with no content replaces NOTHING, so
            // a dead IBL can never darken a wall the way a raw lerp would.
            float envW = saturate(bldEnv.z * saturate(F_atNdotV.r) * skyValid);
            skyBlendCol = skyEnv;
            skyBlendW = envW;
        }
    }
#else
    // SFX_ENV_REFLECTION == 0 (SKYGFX_QUALITY < MEDIUM): body colour only.
    // c47 (bldEnv) and both env branches above are not compiled, so an
    // env-mapped facade is exactly as lit as a non-env one in this variant.
#endif

    // ONE application of the shared harmonic headroom law over the full
    // additive set (base + spec + cluster + env), head from the base — the
    // Y-D "never again" mechanism: any future term folded into `add` above
    // inherits the no-clip guarantee automatically.
    float3 color = HeadroomAdd(base, add);

#if SFX_ENV_REFLECTION
    // Sky-capture blend applied to the ALREADY-BOUNDED composite (it is a
    // replacement, not an addition, so it sits outside the law; both of its
    // operands are <= 1 here: the law bounds `color`, the capture is an 8-bit
    // RT). skyBlendW == 0 makes this an exact identity (lerp(c, x, 0) == c),
    // so non-sky draws are untouched.
    if(skyBlendW > 0.0)
        color = lerp(color, skyBlendCol, skyBlendW);
#endif

    // Output linear HDR — PostFX TonemapPass handles tonemapping uniformly.
    // Alpha must match PS2 simplePS (tex * IN.color * colorscale → a = tex.a
    // * color.a): vertex/material alpha (WIND fade, decal vertex fade) was
    // dropped → alpha-blended road decals rendered opaque → black marks.
    return float4(max(color, 0.0), saturate(diff.a * IN.color.a));
}
