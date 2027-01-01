// PBRSharedPS.hlsl - shared PS register block + helpers for the PBR pixel
// shaders (ps_3_0):
//     shaders/ps/VehiclePBR_Modern.hlsl  - vehicle entries (main, main_rubber,
//                                           legacy vehicle FX)
//     shaders/ps/BuildingPBRPS.hlsl      - building entry (main_building)
//
// WHY THIS FILE EXISTS (docs/reports/universal-specular.md "Building/vehicle
// separation"): building PBR and vehicle PBR used to be two entries of ONE
// translation unit (VehiclePBR_Modern.hlsl), so every helper the building
// entry needed sat in a file named "Vehicle", the building registers (c47
// bldEnv, c112 edgeParams) sat in the vehicle register header, and the two
// pipelines read each other's declarations. The split puts the code BOTH
// pipelines genuinely share here, and nothing else:
//
//   - ONLY the registers/samplers that BOTH sides read (or that a helper in
//     THIS file reads) are declared here. Each PS file declares its own
//     pipeline-specific registers next to its own entry. Unused declarations
//     are dropped by FXC (no dcl, no constant-bank entry), so including this
//     file changes no layout for an entry that does not read a slot.
//   - Every helper body is VERBATIM from the pre-split VehiclePBR_Modern.hlsl
//     (same operand order, same literals, same guards) -> compiled output is
//     value-identical; the split receipts are in the report.
//   - Pure register-free lobe math lives in SpecCommon.hlsl; PBR_Common.hlsl
//     stays the register-free umbrella include.
//
// REGISTER OWNERSHIP (verified against the CPU uploaders; building callback =
// buildingPipe.cpp PBR cb, vehicle callback = vehiclePipe.cpp):
//   shared (this file)  s0 diffuseTex   s1 envMapTex   s3 iblTex   s5 clusterTex
//                       c5 directCol    c6-c11 lightCol[6]   c13-c18 lightDir[6]
//                       c20 iblAmbient  c24 ambientColor
//                       c45 clusterParams  c48-c79 clusterLightPos[32]
//                       c80-c111 clusterLightCol[32]
//   vehicle only        s2 maskTex   s6 envCubeTex
//                       c1 fxParams  c3 iblParams  c12 directDir  c19 matCol
//                       c22 pbrParams (vehicle meaning)  c23 paintNoise
//                       c25-c27 viewRight/Up/Fwd  c28 skyParams
//                       c43 vehAlphaParams  c44 chromeParams  c46 layerCfg
//   building only       c22 pbrParams (building meaning, pipeUploadPBR)
//                       c23 paintNoise (specTintRGB)  c47 bldEnv  c112 edgeParams

#ifndef PBR_SHARED_PS_INCLUDED
#define PBR_SHARED_PS_INCLUDED

#include "quality.hlsli"   // SFX_CLUSTER_LIGHTS (gate of ClusterResolve2)

// ============================================================
// Shared registers and samplers (read by both pipelines)
// ============================================================
sampler2D diffuseTex   : register(s0);
sampler2D envMapTex    : register(s1);
sampler2D iblTex       : register(s3);   // dynamic-sky capture / IBL
// Forward+ clustered lights (shared by vehicle main / building / rubber).
sampler2D clusterTex   : register(s5);   // 128x128 RGBA8 tile light index texture

float4 directCol   : register(c5);
float4 lightCol[6] : register(c6);
float3 lightDir[6] : register(c13);
// x = sky hemisphere ambient weight (config->pbrIblAmbientWeight)
// y = vehEnvFallback (0/1)   z = WetRoads 0..1 (CPU-gated by config->vehWetEnv)
// w = vehEnvMask (0/1)
// Uploaded once per Env cb; the building callback writes only a 1-float upload
// (buildingPipe.cpp), so buildings read .x only (via SkyHemisphereTint) and
// .y/.z/.w are stale-but-unread on that path.
float4 iblAmbient   : register(c20);
float4 ambientColor : register(c24); // xyz=ambient rgb from timecycle, w=normalBuf enable (0/1)
float4 clusterParams : register(c45);  // (tileSize, gridW, gridH, lightCount)
float4 clusterLightPos[32] : register(c48);  // (pos.x, pos.y, pos.z, radius) per light
float4 clusterLightCol[32] : register(c80);  // (col.r*intensity, col.g*intensity, col.b*intensity, 0) per light

// ============================================================
// Shared helpers - read only the registers declared above.
// ============================================================

// Rec.601 luma: the single weighting used by every sky/ambient tint here.
float Luma(float3 c){ return dot(c, float3(0.299, 0.587, 0.114)); }

// Defined no-op rule for an OPTIONAL texture sample (s1/s2/s3 may be unbound):
// 1 when the sample carries content, 0 when it is black or undefined. NaN from
// an undefined read fails the comparison and yields 0 too.
float Content(float3 c){ return (dot(c, c) > 1e-6) ? 1.0 : 0.0; }

// SM3.0 NaN renders BLACK and NaN * 0 is still NaN, so a multiplicative
// Content() weight cannot drop an undefined texture read. Replace a NaN
// sample with a defined zero: the self-compare is false only for NaN; every
// finite value is returned unchanged.
float3 FiniteSample(float3 c){
    return (dot(c, c) == dot(c, c)) ? c : float3(0.0, 0.0, 0.0);
}

// Black-light skip test for the 6 game directional lights (most slots are
// zero at any time). Written as <= on purpose: an undefined/NaN colour is NOT
// skipped, which is the historical behaviour of all three loops.
bool LightBlack(float3 c){ return dot(c, c) <= 1e-6; }

// Normalize with a fallback for zero-length input (never returns NaN).
float3 SafeNormalize(float3 v, float3 fallback){
    float len = length(v);
    return len > 1e-6 ? v / len : fallback;
}

// Half vector, guarded: normalize(V+L) is NaN when V == -L (view looking
// straight along a light ray), so a zero-length sum falls back to a fixed axis.
float3 HalfVecSafe(float3 V, float3 L){
    float3 Hv = V + L;
    float hLen = length(Hv);
    return hLen > 1e-6 ? Hv / hLen : float3(0, 0, 1);
}

// Dynamic-sky capture sampled by ELEVATION only (zenith top, horizon bottom;
// azimuth ignored so the sun disc can't smear). Shared by the vehicle, rubber
// and building paths so they all read the same texel convention.
// GTA SA and RAGE are Z-UP: the world vertical axis is Z (RAGE's ambient
// hemisphere uses normal.z, Lighting/lighting_common.fxh:406-460), and the IBL
// capture's own gradient treats z as height (IBL_SkyCloud.hlsl sunFacing =
// sunData.z). Sampling by N.y followed north/south instead of up/down.
float SkyElevation(float3 N){ return saturate(N.z * 0.5 + 0.5); }
float3 SkySample(float v){ return tex2D(iblTex, float2(0.5, v)).rgb; }
float3 SkyElevationSample(float3 N){ return SkySample(SkyElevation(N)); }

// Universal dynamic-sky hemisphere ambient tint, shared by the vehicle and building
// PBR paths so both sit on one ambient/IBL timeline. Takes the ALREADY SAMPLED sky
// colour (SkyElevationSample) so a caller that needs the sample for another term
// (main's sky-lift) pays one texture fetch instead of two.
// Returns a MULTIPLICATIVE ratio skyCol/ambientColor centered at 1.0. Modulating the
// surface preserves shadows (near-black stays near-black) and can never lift blacks
// the way an additive deviation did. sky==ambient -> 1.0 -> no double-ambient.
// iblAmbient.x (config pbrIblAmbientWeight) is the tuning knob.

// Bound a unit-luma hue ratio to [lo, hi] per channel WITHOUT breaking unit luma:
// 1 + (r-1)*k with k <= 1 chosen so the largest upward/downward excursion just
// reaches hi/lo. luma(1 + (r-1)*k) = 1 + (luma(r)-1)*k = 1 for any k, so the result
// is EXACTLY unit luma: the tint can only change HUE, never the surface's overall
// brightness (a plain clamp-then-renormalise can push a channel back over the
// bound when the clamped ratio's luma is < 1 - this cannot). An in-bounds ratio
// returns unchanged (k = 1), so normal-scene tint is bit-identical.
float3 BoundHueRatio(float3 r, float lo, float hi){
    float up   = max(max(r.x, r.y), r.z) - 1.0;
    float down = 1.0 - min(min(r.x, r.y), r.z);
    float k = 1.0;
    if(up > 1e-6)   k = min(k, (hi - 1.0) / up);
    if(down > 1e-6) k = min(k, (1.0 - lo) / down);
    return float3(1.0, 1.0, 1.0) + (r - float3(1.0, 1.0, 1.0)) * saturate(k);
}

float3 SkyHemisphereTint(float3 skyCol){
    // NaN-safe guard: NaN fails the `>` test (a `<=` test passes NaN through
    // into BoundHueRatio and then lerp(white, NaN, w) is NaN for every w),
    // and a black / undefined s3 sample is a no-op tint of 1.
    if(!(dot(skyCol, skyCol) > 1e-6)) return float3(1.0, 1.0, 1.0);
    // ZERO-AMBIENT SKIP: the ratio divides by the ambient hue, so with no ambient
    // light there is nothing to tint and the ratio is meaningless. 1e-4 is the same
    // floor the denominator below uses - this is exactly the "ambient was ~0" case
    // that used to turn the whole frame mega-blue.
    float ambL = Luma(ambientColor.rgb);
    if(ambL <= 1e-4) return float3(1.0, 1.0, 1.0);
    // CHROMATIC ratio only: normalize sky and ambient to UNIT LUMINANCE before dividing
    // so a dark / near-zero timecycle ambient can never explode the magnitude. Magnitude
    // is intentionally dropped here - this is a hue tie between sky and ambient, centered
    // at 1.0. Multiplicative, never lifts blacks; sky==ambient -> 1.0.
    float skyL = max(Luma(skyCol), 1e-4);
    float3 ratio = (skyCol / skyL) / max(ambientColor.rgb / ambL, 1e-4);
    // Re-normalise the hue to unit luma, then bound the excursion to [0.5, 2.0]
    // (reciprocal bounds = symmetric in log space around 1.0). A blue-pinned sky
    // sample can now tint at most 2x on one channel, and the POST-bound luma is
    // still exactly 1, so the tint stays a pure hue tie.
    ratio /= max(Luma(ratio), 1e-4);
    ratio = BoundHueRatio(ratio, 0.5, 2.0);
    return lerp(float3(1.0, 1.0, 1.0), ratio, iblAmbient.x * 0.15);
}

// Direction + squared-window attenuation of one resolved cluster light.
// atten is 0 for a black light (the game leaves most of the 32 slots zero),
// so the caller's BRDF becomes a no-op instead of a full GGX evaluation.
float3 ClusterDir(float4 cpos, float3 worldPos, float dist, float3 lightC, out float atten){
    float3 L = (cpos.xyz - worldPos) / max(dist, 1e-6);
    float a = saturate(1.0 - dist / max(cpos.w, 1e-6));
    atten = Content(lightC) * a * a;
    return L;
}

// ============================================================
// Clustered-light resolver (Forward+), shared by VehiclePBR_Modern
// main / main_rubber and BuildingPBRPS main_building.
//
// WHY CONSTANTS AND NOT A TEXTURE: the only cluster texture bound is s5, a
// 128x128 RGBA8 tile->index map (forwardplus.cpp UploadTileTexture) carrying
// 1-based light INDICES, not light data. Position/radius and colour live in PS
// constants c48-c79 / c80-c111 (UploadLightConstants). There is no float
// texture to fetch them from, so ps_3_0's static-constant-indexing rule still
// applies: every texture-derived index compiles to a 32-way compare/select
// cascade.
//
// This resolver caps the per-tile work at the TWO nearest lights: positions
// are fetched for all 4 candidates (needed to rank them), colours only for the
// 2 winners, and the costly BRDF bodies run twice instead of four times. A
// tile holds at most FP_LIGHTS_PER_TILE (4) lights and almost always only 1-2
// are in range of a given pixel, so the dropped lights contributed ~nothing.
// Out parameters are zero-attentuation when there is nothing to shade.
// QUALITY GATE (quality.hlsli SFX_CLUSTER_LIGHTS, ON at HIGH+):
// SFX_CLUSTER_LIGHTS == 0 (LOW/MEDIUM) compiles this resolver OUT entirely.
// Every call site is gated with the same macro and contributes zero light in
// the #else, so s5 (clusterTex), c45 (clusterParams) and the c48/c80 light
// arrays are never read in that variant and cost nothing.
#if SFX_CLUSTER_LIGHTS
void ClusterResolve2(float2 vpos, float3 worldPos,
                     out float3 Lc[2], out float atten[2], out float3 col[2])
{
    Lc[0] = float3(0.0, 0.0, 1.0); atten[0] = 0.0; col[0] = float3(0.0, 0.0, 0.0);
    Lc[1] = float3(0.0, 0.0, 1.0); atten[1] = 0.0; col[1] = float3(0.0, 0.0, 0.0);
    // Gate on >= 1: rejects disabled (0), negative, NaN and sub-1 fractional
    // counts (cast to 0 would make ci0/ci1 index clusterLightCol[-1]).
    if(!(clusterParams.w >= 1.0)) return;
    // Real light count this frame (c45.w, forwardplus.cpp UploadLightConstants).
    // The tile texture stores indices into the CPU's COLLECTED list, which can
    // be longer than the 32 lights actually uploaded to c48-c79, so every read
    // of those registers is bounded by this count; clamp it to the 32 declared
    // array slots so a stale/oversized w can never index past c79/c111.
    int lightCount = min((int)clusterParams.w, 32);

    // Screen-space tile: the CPU culler bins lights into a 16px screen tile
    // grid (CullLightsToTiles). VPOS gives the current pixel; derive the same
    // tile the CPU filled (world XZ used to always land in the corner tile).
    // Divisors are floored so a missing c45 upload can never divide by zero.
    float2 tileUV = (floor(vpos / max(clusterParams.x, 1e-7)) + 0.5)
                  / max(float2(clusterParams.y, clusterParams.z), float2(1.0, 1.0));
    float4 clusterSample = tex2D(clusterTex, tileUV);

    // RGBA8 texel: the CPU memcpy's 4 index BYTES into an A8R8G8B8 texture, so
    // slot n lands in channel {B,G,R,A}[n] on little-endian. The resolver treats
    // the 4 candidates as a SET (ranked by distance), so the permutation is
    // harmless.
    int idx[4];
    idx[0] = (int)(clusterSample.r * 255.0 + 0.5);
    idx[1] = (int)(clusterSample.g * 255.0 + 0.5);
    idx[2] = (int)(clusterSample.b * 255.0 + 0.5);
    idx[3] = (int)(clusterSample.a * 255.0 + 0.5);

    // Candidate positions + in-range distances (world-space sphere test, the
    // same one the pre-cap loop ran per candidate). 1e30 marks "unusable".
    float4 cpos[4];
    float  cdist[4];
    [unroll] for(int ci = 0; ci < 4; ci++){
        int li = idx[ci] - 1;  // 0-based (0 in the texture = no light)
        cpos[ci]  = float4(0.0, 0.0, 0.0, 0.0);
        cdist[ci] = 1e30;
        if(li >= 0 && li < lightCount){
            cpos[ci] = clusterLightPos[li];
            float3 ToLight = cpos[ci].xyz - worldPos;
            float d = length(ToLight);
            if(d > 1e-6 && d < cpos[ci].w) cdist[ci] = d;
        }
    }

    // Rank the candidates branch-free: n0 = nearest, n1 = second nearest
    // (min/max sort network, top-2 of 4).
    float m01 = min(cdist[0], cdist[1]);
    float q01 = max(cdist[0], cdist[1]);
    float m23 = min(cdist[2], cdist[3]);
    float q23 = max(cdist[2], cdist[3]);
    float n0  = min(m01, m23);
    float n1  = min(max(m01, m23), min(q01, q23));

    float4 p0 = (n0 == cdist[0]) ? cpos[0] : ((n0 == cdist[1]) ? cpos[1] : ((n0 == cdist[2]) ? cpos[2] : cpos[3]));
    float4 p1 = (n1 == cdist[0]) ? cpos[0] : ((n1 == cdist[1]) ? cpos[1] : ((n1 == cdist[2]) ? cpos[2] : cpos[3]));
    int i0 = (n0 == cdist[0]) ? idx[0] : ((n0 == cdist[1]) ? idx[1] : ((n0 == cdist[2]) ? idx[2] : idx[3]));
    int i1 = (n1 == cdist[0]) ? idx[0] : ((n1 == cdist[1]) ? idx[1] : ((n1 == cdist[2]) ? idx[2] : idx[3]));
    int ci0 = min(max(i0 - 1, 0), lightCount - 1);
    int ci1 = min(max(i1 - 1, 0), lightCount - 1);
    float4 ccol0 = clusterLightCol[ci0];
    float4 ccol1 = clusterLightCol[ci1];

    if(n0 < 1e29){
        Lc[0] = ClusterDir(p0, worldPos, n0, ccol0.rgb, atten[0]);
        col[0] = ccol0.rgb;
    }
    if(n1 < 1e29 && i1 != i0){
        Lc[1] = ClusterDir(p1, worldPos, n1, ccol1.rgb, atten[1]);
        col[1] = ccol1.rgb;
    }
}
#endif // SFX_CLUSTER_LIGHTS


// Burley Diffuse (Disney 2012) — returns BRDF × NdotL (energy-conserved cosine weighting)
// Paper form: FD90 = 0.5 + 2 * roughness * LdotH², scatter = lerp(1, FD90, (1 - NdotX)^5),
// times the energy scale lerp(1, 1/1.51, roughness).
// This does NOT match CryEngine: CE5 (shadeLib.cfi:600) and Atom (Brdf.azsli:46) bias FD90
// by 0.5 * roughness instead of 2 * roughness, so their lobe is never brighter than ours.
// Delta (theirs vs ours), measured at NdotV = 1, LdotH = sqrt((1 + NdotL) / 2):
//   roughness | NdotL=0.10  NdotL=0.25  NdotL=0.50  NdotL>=0.75
//   ----------+------------------------------------------------
//      0.10   |    -35%       -12%        -1.4%        ~0%
//      0.25   |    -26%       -9.3%       -1.2%        ~0%
//      0.50   |    -14%       -5.8%       -0.8%        ~0%
//      0.75   |    -6.2%      -2.7%       -0.4%        ~0%
//      1.00   |  identical (both forms coincide)
// The gap peaks for SMOOTH surfaces at grazing angles and closes as NdotL -> 1.
// RAGE (GTA V, lighting_common.fxh:368) has no Burley lobe at all (plain Lambert),
// so there is nothing in the original renderer to match either.
float BurleyDiffuse(float NdotL, float NdotV, float VdotH, float roughness){
    NdotV = max(NdotV, 0.1);  // Prevent overly dark edges (CryEngine convention)
    float fd90 = 0.5 + 2.0 * VdotH * VdotH * roughness;
    // saturate: a normalized dot can exceed 1 by FP error and pow() of a
    // negative base is undefined (NaN -> black in SM3.0), same rule as F_Schlick.
    float scatterL = lerp(1.0, fd90, pow(saturate(1.0 - NdotL), 5.0));
    float scatterV = lerp(1.0, fd90, pow(saturate(1.0 - NdotV), 5.0));
    return scatterL * scatterV * lerp(1.0, 1.0/1.51, roughness) * NdotL;
}

// ---- Burley diffuse of ONE resolved Forward+ cluster light ----
// vehicle main / main_rubber and building main_building each re-wrote this
// same expression (baseColor * Burley * colour * atten * kD / PI); only kD and
// sigma differ:
//   vehicle main: kD = kDv, sigma = 1-glossiness
//   main_rubber:  kD = 0.5, roughness
//   main_building: kD, roughness
// The multiplication order matches the inline bodies exactly (bit-identical),
// and the half vector is zero-length guarded for every caller.
float3 ClusterDiffuse(float3 Lc, float atten, float3 lightC, float3 N, float3 V,
                      float NdotV, float3 baseColor, float3 kD, float sigma){
    float NdotL = max(dot(N, Lc), 0.0);
    float3 H = HalfVecSafe(V, Lc);
    return baseColor * BurleyDiffuse(NdotL, NdotV, max(dot(V, H), 0.0), sigma) * lightC * atten * kD / 3.14159;
}

#endif // PBR_SHARED_PS_INCLUDED
