// xboxBuildingStochasticPS.hlsl - Stochastic Xbox building (env map + diffuse) (ps_3_0)
// Compiled via /E main -> xboxBuildingStochasticPS.cso
// Used by the Xbox building pipe for env-mapped materials with stochastic sampling.
// c3 = texture de-tile (Detile.hlsli): .x strength (0 = off), .y scale,
// .z/.w 0. Applied to the base diffuse only; the env tap is untouched.
#include "../../include/Detile.hlsli"
float2 hash2D2D_stoch(float2 s)
{
    return frac(sin(fmod(float2(dot(s, float2(127.1, 311.7)), dot(s, float2(269.5, 183.3))), 3.14159)) * 43758.5453);
}

float4 tex2DStochastic(sampler2D tex, float2 UV)
{
    // Distance/mip-aware jitter: keep sub-texel and fade when far/aliased.
    float2 fp = float2(length(ddx(UV)), length(ddy(UV)));
    float maxFp = max(fp.x, fp.y);
    float fade = 1.0 - saturate((maxFp - 0.25) / 1.25);
    float2 jitter = (hash2D2D_stoch(UV * 100.0) - 0.5) * (maxFp * 0.35 * fade);
    return tex2D(tex, UV + jitter);
}

// 2-tap noise de-tile around the stochastic tap (base sample). Identity when
// off: single tap on the exact legacy UV. When on, both taps keep lane D's
// footprint jitter; DetileBlend picks the winner by texel height.
float4 tex2DStochasticDetile(sampler2D tex, float2 UV, float4 dP)
{
    float s = DetileStrength(dP);
    if (s <= 0.001)
        return tex2DStochastic(tex, UV);
    float2 uv0, uv1;
    float w;
    DetilePair(UV, dP, uv0, uv1, w);
    return DetileBlend(tex2DStochastic(tex, uv0), tex2DStochastic(tex, uv1), w);
}

uniform sampler2D tex0_xbox : register(s0);
uniform sampler2D tex1_xbox : register(s1);
uniform float4 detileParams : register(c3);

struct PS_INPUT_XBOX {
    float2 texcoord0 : TEXCOORD0;
    float2 texcoord1 : TEXCOORD1;
    float4 color     : COLOR0;
    float4 envcolor  : COLOR1;
};

float4 main(PS_INPUT_XBOX IN) : COLOR
{
    // Base diffuse: 2-tap noise de-tile (identity when detileParams.x off).
    return tex2DStochasticDetile(tex0_xbox, IN.texcoord0 * 1.2, detileParams) * IN.color +
           tex2D(tex1_xbox, IN.texcoord1) * IN.envcolor;
}
