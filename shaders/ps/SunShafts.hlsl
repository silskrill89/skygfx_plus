// SunShafts.hlsl - screen-space crepuscular rays (ps_3_0), IDR_SUNSHAFTS (274)
// Consumer: DrawSunShafts (postfx.cpp) via FxFramePass with ADDITIVE blending
// (ONE/ONE): this shader emits the RAY CONTRIBUTION ONLY. The scene colour is
// already in the destination; returning scene + rays would double the frame.
//
// Register map (postfx.cpp CONTRACT ASSUMPTIONS - c1 order differs from
// GodRays.hlsl on purpose, c2.x is TINT not a sample count):
//   s0 : scene (front buffer)
//   c0 : { sunScreenX, sunScreenY, 0, 0 }
//   c1 : { density, decay, exposure, weight }
//   c2 : { tintR, tintG, tintB, intensity }
//
// The shader self-blacks when exposure <= 0 or intensity <= 0 (the C++ gate
// skips the draw in that case anyway; keeping the branch makes the shader
// safe to call standalone).

sampler2D sceneTex : register(s0);

uniform float4 sunPos     : register(c0);
uniform float4 shaftParams: register(c1);
uniform float4 shaftTint  : register(c2);

#define SHAFT_SAMPLES 16

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

float4 main(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;

    float exposure  = shaftParams.z;
    float intensity = shaftTint.w;
    if (exposure <= 0.0 || intensity <= 0.0)
        return float4(0.0, 0.0, 0.0, 0.0);

    float density = max(shaftParams.x, 0.0);
    float decay   = saturate(shaftParams.y);
    float weight  = shaftParams.w;
    float2 sunScreenPos = sunPos.xy;

    // Fade the effect out as the sun leaves the viewport instead of cutting
    // hard at the border (same idiom as GodRays).
    float sunVis = 1.0 - saturate(max(
        abs(sunScreenPos.x - 0.5) - 0.5,
        abs(sunScreenPos.y - 0.5) - 0.5) * 2.0);
    if (sunVis <= 0.0)
        return float4(0.0, 0.0, 0.0, 0.0);

    float2 delta = (uv - sunScreenPos) * density / (float)SHAFT_SAMPLES;

    float3 result = float3(0.0, 0.0, 0.0);
    float2 sampleCoord = uv;
    float tapWeight = 1.0;

    // Fixed-trip radial accumulation. [loop] keeps it a rep loop (SM3.0
    // forbids dynamic loop bounds; the bound is a compile-time constant).
    [loop]
    for (int i = 0; i < SHAFT_SAMPLES; i++)
    {
        sampleCoord -= delta;
        // Soft edge fade: clamped coordinates would smear the border texel
        // into long streaks.
        float2 edge = saturate(min(sampleCoord, 1.0 - sampleCoord) * 12.0);
        result += tex2D(sceneTex, clamp(sampleCoord, 0.0, 1.0)).rgb
                * (tapWeight * edge.x * edge.y);
        tapWeight *= decay;
    }

    result *= exposure * weight * intensity * sunVis;
    return float4(result * shaftTint.rgb, 1.0);
}
