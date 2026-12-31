/*===================================================================================
SkyGFX Plus - IBL Sky + Cloud Buffer (ps_3_0)
Based on noise functions from CloudWorks by Brian Tu (keroroxzz)
https://github.com/keroroxzz
License: Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported

Renders quarter-res sky gradient + procedural clouds into IBL texture.
Uses actual timecycle sky/cloud colors and weather cloud coverage.
===================================================================================*/

float4 skyColors    : register(c1); // skyTopR, skyTopG, skyTopB, fogPresent
float4 cloudParams  : register(c2); // time, cloudCoverage, cloudAlpha, unused
float4 sunData      : register(c3); // sunDirX, sunDirY, sunDirZ, sunBrightness

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
    float4 color    : COLOR0;
};

// Cloud noise/FBM: the canonical (exact) implementation lives in PBR_Common.hlsl
// (NoiseCloudWorks3D / NoiseCloudWorksFBM, CloudWorks by Brian Tu / keroroxzz).
// This file stays on that shared hash family (NoiseHashSin2) and uses the fast
// variant below, which reproduces it with one sincos per lattice corner pair.
#include "../include/PBR_Common.hlsl"

// -----------------------------------------------------------------------------------
// Fast cloud noise: same CloudWorks lattice and same hash family as
// NoiseCloudWorks3D, but each lattice corner pair (k, k+1) costs ONE sincos()
// instead of two sin() calls. sincos already produces sin and cos of k, and
//     sin(k + d) = sin(k)cos(d) + cos(k)sin(d)      (exact identity, d = 1/1873.1873)
// so the +1 corner is two multiply-adds on the same pair.
//
// This is a rounding-level approximation, not a different noise:
//   |delta hash|      <= 0.012  (mean 4e-4)   measured over the lattice range
//   |delta final RGBA| <= 0.0021 (mean 3e-5)  i.e. <= 1 level of 8-bit output
// The exact form is 862 ps_3_0 slots (64 sincos = 512 slots); this is 535.
// -----------------------------------------------------------------------------------
static const float CLOUD_HASH_SCALE = 1873.1873;      // NoiseHashSin2 divisor
static const float CLOUD_HASH_AMPL  = 1618.03398875;  // NoiseHashSin2 amplitude
static const float CLOUD_STEP_COS  = 0.999999858;     // cos(1 / 1873.1873)
static const float CLOUD_STEP_SIN  = 0.000533849419;  // sin(1 / 1873.1873)

float NoiseCloudWorks3D_Fast(float3 p)
{
    float3 fr = floor(p); float3 ft = frac(p);
    float n = 1153.0 * fr.x + 2381.0 * fr.y + fr.z;
    float invScale = 1.0 / CLOUD_HASH_SCALE;

    // One sincos per lattice base; the +1 corner is derived by angle addition.
    float4 s, c;
    sincos((n          ) * invScale, s.x, c.x);
    sincos((n + 1153.0 ) * invScale, s.y, c.y);
    sincos((n + 2381.0 ) * invScale, s.z, c.z);
    sincos((n + 3534.0 ) * invScale, s.w, c.w);

    float4 h0 = frac(s * CLOUD_HASH_AMPL);
    float4 h1 = frac((s * CLOUD_STEP_COS + c * CLOUD_STEP_SIN) * CLOUD_HASH_AMPL);

    float4 h = lerp(h0, h1, ft.z);   // z-corner pair, one lerp per component
    return lerp(lerp(h.x, h.y, ft.x), lerp(h.z, h.w, ft.x), ft.y);
}

float NoiseCloudWorksFBM_Fast(float3 p)
{
    float f = 0.0;
    f += 0.5000 * NoiseCloudWorks3D_Fast(p); p *= 2.01;
    f += 0.2500 * NoiseCloudWorks3D_Fast(p); p *= 2.02;
    f += 0.1250 * NoiseCloudWorks3D_Fast(p); p *= 2.03;
    f += 0.0625 * NoiseCloudWorks3D_Fast(p);
    return f;
}

float4 main(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float time = cloudParams.x;
    float coverage = cloudParams.y;  // from CWeather::CloudCoverage (0-1)
    float cloudAlpha = cloudParams.z; // from timecycle m_fCloudAlpha

    // ---- Sky gradient from timecycle ----
    float height = uv.y;
    float3 zenithColor = skyColors.rgb;  // sky top from timecycle
    float3 horizonColor = zenithColor * 0.7 + float3(0.15, 0.12, 0.08); // warm shift at horizon
    float3 skyColor = lerp(horizonColor, zenithColor, saturate(height * height * 1.5));

    // Sun glow (the 0.3 amplitude is folded into the warm tint below)
    float2 sunUV = sunData.xy * 0.5 + 0.5;
    float sunDist = length(uv - sunUV);
    float sunGlow = exp(-sunDist * 6.0) * sunData.w;

    // ---- Procedural clouds (weather-driven density) ----
    // Coverage scales the cloud density threshold:
    //   lerp(0.55, 0.25, coverage) == 0.55 - 0.30 * coverage
    float densityThreshold = 0.55 - 0.30 * coverage; // high coverage = lower threshold = more clouds

    float3 cloudPos = float3(uv * 6.0, time * 0.3);
    float clouds = NoiseCloudWorksFBM_Fast(cloudPos);
    clouds = smoothstep(densityThreshold - 0.1, densityThreshold + 0.2, clouds);

    // Second cloud layer (offset, larger scale)
    //   lerp(0.6, 0.35, coverage) == 0.6 - 0.25 * coverage
    float3 cloudPos2 = float3(uv * 3.0 + float2(time * 0.05, 0.3), time * 0.2);
    float clouds2 = NoiseCloudWorksFBM_Fast(cloudPos2);
    float density2 = 0.6 - 0.25 * coverage;
    clouds2 = smoothstep(density2 - 0.1, density2 + 0.15, clouds2);

    float combinedClouds = saturate(clouds + clouds2 * 0.4);

    // Scale by cloud alpha from timecycle
    combinedClouds *= saturate(cloudAlpha);

    // ---- Cloud lighting + combine ----
    // Tint = cool base + warm shift toward the sun, both pre-scaled by 0.3.
    float sunFacing = saturate(sunData.z); // sun height factor
    float3 cloudTint = float3(0.285, 0.291, 0.3)         // 0.3 * (0.95, 0.97, 1.0)
                     + float3(0.060, 0.051, 0.036) * sunFacing; // 0.3 * 0.2 * (1.0, 0.85, 0.6)
    float3 result = skyColor + combinedClouds * cloudTint
                  + sunGlow * float3(0.3, 0.27, 0.21);

    // Alpha = cloud shadow factor (1.0 = lit, lower = shadowed): full overcast
    // only pulls this layer down to 0.75.
    float cloudShadow = 1.0 - 0.25 * combinedClouds;

    return float4(result, cloudShadow);
}
