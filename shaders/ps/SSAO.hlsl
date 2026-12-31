// SSAO.hlsl - Screen-space ambient occlusion (ps_3_0)
// Compiled via /E main -> SSAO.cso
// Uses depth buffer + normal buffer for hemisphere-oriented ambient occlusion
// Based on Alex Tardif's SSAO (https://alextardif.com/SSAO.html)
//
// Output contract (black-SSAO fixes):
//   Greyscale AO, WHITE = no occlusion. The C++ composite multiplies the
//   scene by this texture (Photoshop multiply: final = scene * ao). Every
//   invalid input fails OPEN to white - SSAO must degrade to "off", never
//   black:
//     - depth >= kSkyDepth (sky) or <= kDepthEps (never-written INTZ) -> white
//     - garbage/missing normal buffer -> depth-derivative fallback
//     - degenerate fallback (zero-length cross) -> white
//     - occlusion saturate()d before pow(): pow(negative) = NaN in SM3.0,
//       NaN renders as black through the multiply composite (was the
//       primary cause of the fully-black SSAO buffer)

// Shared noise base: canonical hash + the film-grain pattern (NoiseGrain).
// (s1 was the private 4x4 random texture - no longer sampled.)
#include "../include/Noise.hlsl"
// Shared view-space maths (GetViewPos / ProjectToUV / BuildTBN / normal window /
// 5-tap face normal) - the ONE copy, also used by SSAO_Temporal and
// SSAO_VertexDepth.
#include "SSAO.hlsli"

uniform sampler2D depthTexture : register(s0);
uniform sampler2D normalTexture : register(s2);

uniform float4 ssaoParams : register(c0); // x=radius, y=power, z=noiseScale (unused), w=grain frame counter
uniform float4 screenSize : register(c1); // x=width, y=height, z=1/width, w=1/height
uniform float4 projInfo : register(c2); // projection matrix info

// ---------------------------------------------------------------------------
// Every epsilon below is a NaN/black-frame guard. SM3.0 has no NaN handling:
// a NaN written to the AO target reads black through the multiply composite.
// ---------------------------------------------------------------------------
static const float kDepthEps    = 1e-6;       // never-written INTZ rows read ~0
static const float kSkyDepth    = 1.0;        // cleared depth (sky)
// view-Z denominator guard lives in SSAO.hlsli (SSAO_DENOM_EPS)
static const float kZeroLenEps  = 1e-7;       // normalize() / divide-by-length guards
static const float kMinPower    = 1e-3;       // pow() exponent floor
static const float kGoldenAngle = 2.39996323; // 137.5 degrees, in radians
static const float kTwoPi       = 6.28318531;
static const int   kKernelTaps  = 16;

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

float4 main(PS_INPUT IN) : COLOR
{
    float centerDepth = tex2D(depthTexture, IN.texCoord).r;

    // Fail-open: sky (>= kSkyDepth) and never-written depth (<= kDepthEps,
    // garbage INTZ rows below/around the real Z) both return white instead of
    // feeding GetViewPos bad values that produced wild occlusion.
    if (centerDepth >= kSkyDepth || centerDepth <= kDepthEps)
        return float4(1, 1, 1, 1);

    float3 centerPos = GetViewPos(IN.texCoord, centerDepth, projInfo);

    // Normal from buffer, decoded from [0,1] to [-1,1]. Valid data is
    // unit-length (NormalBuffer.hlsl writes n*0.5+0.5 of a normalized
    // view-space normal; sky = (0,0,1)). A NULL/unbound texture samples as
    // black -> decodes to (-1,-1,-1), length 1.73 - the old `len < 0.5`
    // check PASSED that garbage, and the un-normalized dot product let
    // occlusion go negative -> pow(negative) = NaN -> black frame. Accept
    // only a sane unit-length window (normalize), else reconstruct from
    // depth derivatives.
    float3 surfaceNormal = tex2D(normalTexture, IN.texCoord).rgb * 2.0 - 1.0;
    float normalLen = length(surfaceNormal);
    if (NormalLengthInWindow(normalLen))
    {
        surfaceNormal /= normalLen;
    }
    else
    {
        // Normal buffer not available - reconstruct from depth (5-tap cross,
        // same bilateral pair selection as NormalBuffer.hlsl).
        float faceNormalLen;
        surfaceNormal = ReconstructFaceNormal(IN.texCoord, centerPos,
                                              depthTexture, projInfo,
                                              screenSize.zw, faceNormalLen);
        // Degenerate (flat surface / equal taps) - fail open white
        if (faceNormalLen < kZeroLenEps)
            return float4(1, 1, 1, 1);
        surfaceNormal /= faceNormalLen;
    }

    // Rotation/kernel noise is the film-grain pattern itself (Noise.hlsl
    // NoiseGrain: IGN hash, 5.588238 px/frame scroll, base + 2 octaves) - the
    // SAME sequence the film-grain pass draws, so AO dither and grain cannot
    // beat against each other. The pattern crawls with the frame counter
    // (c0.w, uploaded from RWSRCGLOBAL(renderFrame)). This pass is full-res,
    // so the pattern is at the grain's native screen-space spacing.
    float grainFrame = fmod(ssaoParams.w, 64.0); // mod for fp32 precision
    float2 pixelCoord = IN.texCoord * screenSize.xy;
    float2 grainSeed = float2(NoiseGrain(pixelCoord, grainFrame),
                             NoiseGrain(pixelCoord + 0.5, grainFrame));
    // Single hash, shared by the tangent frame and the kernel rotation.
    float3 noiseVector = NoiseHash3(grainSeed) * 2.0 - 1.0;
    float3x3 tangentFrame = BuildTBN(surfaceNormal, noiseVector);
    // Per-pixel phase so neighbouring pixels do not share the same kernel.
    float rotationPhase = noiseVector.x * kTwoPi;

    float occlusionSum = 0.0;
    float radius = ssaoParams.x;
    float power = ssaoParams.y;

    // Calculate occlusion using hemisphere-oriented kernel samples.
    // The oriented sample is regenerated per iteration instead of being
    // stored in a local `float3 kernel[16]` array: a local-array l-value is
    // not natively addressable in SM3.0, so it forced a full unroll and put
    // 48 floats of live state against 32 temp registers. Each tap rotates the
    // base noise by the golden angle, so the 16 taps get 16 distinct
    // directions. `tap` is the only loop variable (the old inner loop
    // shadowed `i`).
    for (int tap = 0; tap < kKernelTaps; ++tap)
    {
        // Rotate the base noise per tap. The old code re-seeded from a UV that
        // depended only on tap, so after tap=0 every pixel drew the same
        // direction (banding); rotating the per-pixel base keeps the sequence
        // decorrelated across pixels AND taps.
        float tapAngle = rotationPhase + (float)tap * kGoldenAngle;
        float cosAngle = cos(tapAngle);
        float sinAngle = sin(tapAngle);
        float3 tapNoise = float3(noiseVector.x * cosAngle - noiseVector.y * sinAngle,
                                 noiseVector.x * sinAngle + noiseVector.y * cosAngle,
                                 noiseVector.z);
        // tapNoise is already in [-1,1] (hash * 2 - 1), so use it directly.
        // The old code remapped it a second time, pushing x/y to [-3,1] and z
        // to [-0.5,1.5] - outside the hemisphere.
        float3 hemisphereSample = float3(tapNoise.x, tapNoise.y, abs(tapNoise.z));
        float hemisphereLen = length(hemisphereSample);
        hemisphereSample = hemisphereLen > kZeroLenEps
                         ? hemisphereSample / hemisphereLen
                         : float3(0.0, 0.0, 1.0);
        hemisphereSample *= abs(tapNoise.x) * radius;
        float3 kernelOffset = mul(hemisphereSample, tangentFrame); // orient by surface normal

        float3 kernelPos = centerPos + kernelOffset;
        if (kernelPos.z <= kZeroLenEps)
            continue;

        // Project the kernel-lifted sample to screen space (exact GetViewPos
        // inverse - see ProjectToUV)
        float2 kernelUV = ProjectToUV(kernelPos, projInfo);

        if (kernelUV.x >= 0.0 && kernelUV.x <= 1.0 &&
            kernelUV.y >= 0.0 && kernelUV.y <= 1.0)
        {
            float occluderDepth = tex2D(depthTexture, kernelUV).r;
            // Invalid/sky depth is not an occluder - skip it (old code let
            // depth=0 garbage occlude whole screen regions)
            if (occluderDepth <= kDepthEps || occluderDepth >= kSkyDepth)
                continue;
            float3 occluderPos = GetViewPos(kernelUV, occluderDepth, projInfo);

            // Range check and angle-aware occlusion
            float sampleDist = length(occluderPos - centerPos);
            float rangeFalloff = smoothstep(radius, 0.0, sampleDist);
            float3 kernelDir = kernelPos - centerPos;
            float kernelLen = length(kernelDir);
            // Guard normalize(): a zero-length kernel direction is NaN in SM3.0
            float normalDotKernel = kernelLen > kZeroLenEps
                                  ? max(dot(surfaceNormal, kernelDir / kernelLen), 0.0)
                                  : 0.0;
            // Compare against the kernel-LIFTED point (hemisphere test), not the
            // surface point: the oriented sample lifts along the normal, so
            // using centerPos.z over-occluded on tilted surfaces.
            occlusionSum += rangeFalloff * step(occluderPos.z, kernelPos.z) * normalDotKernel;
        }
    }

    // Each term is in [0,1] (rangeFalloff, step, normalDotKernel), but saturate
    // anyway - a negative base makes pow() NaN in SM3.0 and NaN reads black
    // through the multiply composite.
    float occlusion = saturate(1.0 - occlusionSum / (float)kKernelTaps);
    occlusion = pow(occlusion, max(power, kMinPower));

    return float4(occlusion, occlusion, occlusion, 1.0);
}
