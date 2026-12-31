// simpleDetailPS.hlsl - Building with detail map (ps_3_0)
// Compiled via /E main -> simpleDetailPS.cso
// Used by PS2/Xbox building pipes when a detail texture is present.
// c3 = texture de-tile (Detile.hlsli): .x strength (0 = off), .y scale,
// .z = detailMapIntensity multiplier (default 1.15; NaN/negative -> 1.0),
// .w 0. c3 is free here (only c0/c1 were used).
#include "../include/Detile.hlsli"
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
    // Base: 2-tap noise de-tile (identity fetch when detileParams.x <= 0.001).
    float4 final = DetileTex(tex0_detail, IN.texcoord0, detileParams) * IN.color * colorscale_detail.x;
    float2 uvD = IN.texcoord0 * detailtile;
    // Detail: warp-only de-tile (1 tap, no crossfade halo on the 0.5-gray
    // multiply). DetileUV is identity when off; fp/detailAA below stay on
    // the unwarped uvD exactly as before.
    float4 detail = tex2D(tex2_detail, DetileUV(uvD, detileParams));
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
