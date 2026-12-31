// Improved SSAO with Vertex AO + Depth Buffer (ps_3_0)
// Combines screen-space AO with San Andreas vertex-baked AO
// Uses the depth buffer from SMAA edge detection
//
// Constants:
//   c0 = (radius, power, noiseScale, vertexAOStrength)
//   c1 = (screenW, screenH, 1/screenW, 1/screenH)
//   c2 = (projInfo.x, projInfo.y, projInfo.z, projInfo.w)
//
// Textures:
//   s0 = depth buffer (from SMAA edge detection, A channel)
//   s1 = noise texture (random rotation)
//   s2 = vertex color texture (AO baked in alpha)

// Shared view-space maths (GetViewPos) - the ONE copy, also used by SSAO and
// SSAO_Temporal.
#include "SSAO.hlsli"

sampler2D depthTex    : register(s0);
sampler2D noiseTex    : register(s1);
sampler2D vertexAOTex : register(s2);

uniform float4 ssaoParams  : register(c0); // x=radius, y=power, z=noiseScale, w=vertexAOStrength
uniform float4 screenSize  : register(c1); // xy=resolution, zw=1/resolution
uniform float4 projInfo    : register(c2); // projection matrix info

// Per-tap rotation step (golden angle, 137.5 degrees) - same canonical
// pattern as SSAO.hlsl. Rotating the per-pixel base noise by this each tap
// gives `numSamples` distinct directions without re-seeding from the tap
// index.
static const float kGoldenAngle = 2.39996323;
static const float kTwoPi       = 6.28318531;

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

float4 main(PS_INPUT IN) : COLOR
{
    float2 tex = IN.texCoord;
    
    // Sample depth buffer
    float centerDepth = tex2D(depthTex, tex).r;
    
    // Early out for sky/background
    if(centerDepth >= 0.999)
        return float4(1, 1, 1, 1);
    
    // Reconstruct view-space position
    float3 centerPos = GetViewPos(tex, centerDepth, projInfo);
    
    // Sample vertex AO (San Andreas bakes AO into vertex alpha)
    float vertexAO = tex2D(vertexAOTex, tex).a;
    vertexAO = lerp(1.0, vertexAO, ssaoParams.w); // Blend with vertex AO strength
    
    // Generate per-pixel random rotation from the noise texture.
    // The noise sample MUST depend on the pixel (tex is the pixel UV). The
    // old loop re-seeded from float2(k * 0.1, 0.0) - a UV that depends only
    // on the tap index - so after tap 0 every pixel drew the SAME sequence
    // (banding). It also remapped the already-remapped [-1,1] sample a
    // second time (x/y -> [-3,1], z -> [-0.5,1.5], outside the unit sphere).
    // One remap only, exactly as in SSAO.hlsl.
    float2 noiseScale = ssaoParams.z * screenSize.xy;
    float3 noiseVector = tex2D(noiseTex, tex * noiseScale).rgb * 2.0 - 1.0;
    // Per-pixel phase so neighbouring pixels do not share the same kernel.
    float rotationPhase = noiseVector.x * kTwoPi;
    
    float occlusion = 0.0;
    float radius = ssaoParams.x;
    float power = ssaoParams.y;
    
    // 8-sample kernel (balanced quality/performance).
    // The kernel sample is regenerated inline instead of being stored in a
    // local `float3 kernel[8]`: a local-array l-value is not natively
    // addressable in SM3.0, so `kernel[i] = ...` forced a full unroll
    // (X3550) and 8 live float3s against the temp budget. `k` is the only
    // loop variable (the old inner loop re-declared `i` - X3078).
    const int numSamples = 8;

    for(int k = 0; k < numSamples; k++)
    {
        // Rotate the per-pixel base by the golden angle per tap: 8 distinct
        // directions that stay decorrelated across pixels AND taps.
        // `noiseVector` is already in [-1,1] (hash * 2 - 1) - no second remap.
        float tapAngle = rotationPhase + (float)k * kGoldenAngle;
        float cosAngle = cos(tapAngle);
        float sinAngle = sin(tapAngle);
        float3 tapNoise = float3(
            noiseVector.x * cosAngle - noiseVector.y * sinAngle,
            noiseVector.x * sinAngle + noiseVector.y * cosAngle,
            noiseVector.z
        );
        float3 sample = tapNoise;
        float slenK = length(sample);
        sample = slenK > 1e-7 ? sample / slenK : float3(0.0, 0.0, 1.0);
        sample *= abs(tapNoise.x) * radius;

        float3 samplePos = centerPos + sample;
        
        // Project sample position to screen space
        float2 sampleCoord = samplePos.xy / max(samplePos.z, 1e-7);
        sampleCoord = (sampleCoord + 1.0) * 0.5;
        sampleCoord.y = 1.0 - sampleCoord.y; // Flip Y
        
        // Check bounds
        if(sampleCoord.x >= 0.0 && sampleCoord.x <= 1.0 &&
           sampleCoord.y >= 0.0 && sampleCoord.y <= 1.0)
        {
            float sampleDepth = tex2D(depthTex, sampleCoord).r;
            float3 sampleViewPos = GetViewPos(sampleCoord, sampleDepth, projInfo);
            
            // Range check and occlusion test (depth order: the neighbor
            // must be in front of the center to occlude it).
            // Range falloff: 1 inside the radius, fading to 0 at the radius
            // edge. The old smoothstep(0, radius, diff) was INVERTED - near
            // occluders got weight 0 and distant samples got 1, dimming
            // exactly the contacts it should count.
            float diff = length(sampleViewPos - centerPos);
            float rangeCheck = smoothstep(radius, 0.0, diff);
            occlusion += rangeCheck * step(sampleViewPos.z, centerPos.z);
        }
    }
    
    // Normalize and apply power
    occlusion = 1.0 - (occlusion / float(numSamples));
    occlusion = pow(saturate(occlusion), max(power, 1e-3));
    
    // Combine with vertex AO
    occlusion *= vertexAO;
    
    return float4(occlusion, occlusion, occlusion, 1.0);
}
