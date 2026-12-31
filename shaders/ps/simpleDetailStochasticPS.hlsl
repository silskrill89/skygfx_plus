// simpleDetailStochasticPS.hlsl - Stochastic building with detail map (ps_3_0)
// Compiled via /E main -> simpleDetailStochasticPS.cso
// Used by PS2/Xbox building pipes when detail + stochastic sampling are enabled.
// c3 = texture de-tile (Detile.hlsli): .x strength (0 = off), .y scale,
// .z detailMapIntensity multiplier, .w 0.
//
// TILING-BREAKUP PIER FIX (docs/reports/tiling-breakup-pier.md):
//  * Base sample is WARP-ONLY detile: one fetch on the smooth noise-warped
//    UV (DetileUV). The old 2-tap DetileBlend prime/secondary pair fetched a
//    second tap half a tile DIAGONALLY offset (0.5, 0.5) and let the k=4
//    height blend pick the brighter texel -> hard diagonal seams across wood
//    grain / plank gaps ("diagonal smeared banding" on the pier panels).
//    That tap pair and the winner-take-most blend are gone.
//  * Sub-texel stochastic jitter now comes from C1-smooth value noise
//    (DetileNoise, sine-free IGN hash in Detile.hlsli) instead of the old
//    per-pixel sin-hash white noise: no trig precision banding on SM3.0, no
//    speckle, coherent and footprint-faded so wood reads as wood at glancing
//    angles. The dead sin-hash helper was removed with it.
#include "../include/Detile.hlsli"

// The old sin-hash helper hash2D2D_stoch was removed: the sin-hash
// (frac(sin(fmod(dot, 3.14159)) * 43758.5453)) is band-prone in ps_3_0
// (limited sin range reduction) -> structured diagonal shimmer, and the
// coherent DetileNoise jitter below replaced it. The IGN sine-free hash
// family lives in Detile.hlsli (DetileHash12).

float4 tex2DStochastic(sampler2D tex, float2 UV)
{
    // Distance/mip-aware SMOOTH sub-texel jitter: stays coherent (value-noise
    // lattice, ~4-texel cells at 256px) and fades out when far/aliased, so
    // there is no white-noise speckle and no per-pixel hash banding.
    float2 fp = float2(length(ddx(UV)), length(ddy(UV)));
    float maxFp = max(fp.x, fp.y);
    float fade = 1.0 - saturate((maxFp - 0.25) / 1.25);
    // Guard footprint: NaN/inf footprint falls back to zero jitter.
    float amp = (maxFp > 0.0 && maxFp < 1e4) ? maxFp : 0.0;
    float2 n = float2(DetileNoise(UV * 64.0), DetileNoise(UV * 64.0 + float2(31.7, 11.3)));
    float2 jitter = (n - 0.5) * (amp * 0.25 * fade);
    return tex2D(tex, UV + jitter);
}

// Warp-only detile around the stochastic tap (base sample). Identity when
// off: single tap on the exact legacy UV. When on, ONE smooth smoothstep-free
// C1 warp path (DetileUV) is used - no second tap, no half-tile diagonal
// offset, no height-winner blend, so no seam and no double image.
float4 tex2DStochasticDetile(sampler2D tex, float2 UV, float4 dP)
{
    float s = DetileStrength(dP);
    if (s <= 0.001)
        return tex2DStochastic(tex, UV);
    return tex2DStochastic(tex, DetileUV(UV, dP));
}

uniform sampler2D tex0_detail : register(s0);
uniform sampler2D tex1_detail : register(s1);
uniform sampler2D tex2_detail : register(s2);
uniform float4 colorscale_detail : register(c0);
uniform float detailtile : register(c1);
uniform float4 detileParams : register(c3);

struct PS_INPUT_DETAIL {
    float2 texcoord0 : TEXCOORD0;
    float2 texcoord1 : TEXCOORD1;
    float4 color     : COLOR0;
};

float4 main(PS_INPUT_DETAIL IN) : COLOR
{
    // Base: warp-only detile through the smooth-jitter path (identity when off).
    float4 final = tex2DStochasticDetile(tex0_detail, IN.texcoord0 * 1.2, detileParams) * IN.color * colorscale_detail.x;
    float2 uvD = IN.texcoord0 * detailtile;
    // Detail: warp-only detile (1 tap). DetileUV is identity when off; the
    // fp/detailAA math below keeps lane D's exact unwarped footprint.
    float4 detail = tex2DStochastic(tex2_detail, DetileUV(uvD, detileParams));
    // Center 0.5-gray detail as neutral (legacy *2.0 convention) but tame
    // strength and fade by distance/mip to avoid harsh speckle. c3.z is the
    // detailMapIntensity multiplier (0 = off, NaN/negative -> 1.0 baseline,
    // clamped 0..3).
    float fp = max(length(ddx(uvD)), length(ddy(uvD)));
    float detailAA = 1.0 - saturate((fp - 0.35) / 1.65);
    float detailInt = (detileParams.z >= 0.0) ? min(detileParams.z, 3.0) : 1.0;
    float strength = 0.55 * detailInt * detailAA;
    final.rgb *= lerp(float3(1.0, 1.0, 1.0), detail.rgb * 2.0, strength);
    return final;
}
