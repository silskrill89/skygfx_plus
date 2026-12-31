// SSAO_BilateralBlur.hlsl - Quarter-res depth-aware bilateral blur (ps_3_0)
// Compiled via /E main -> SSAO_BilateralBlur.cso
// Single-pass 9-tap bilateral blur to smooth SSAO noise while preserving
// depth edges.
//
// Perf notes (PA1 #15):
//  * Fetches: 18 (was 20). The center tap is read once and accumulated with
//    weight 1 (spatial = 1, depth exponent = 0) instead of being re-read as the
//    i = 0 iteration of the loop. The +/-i taps never share a UV (they only
//    collide after clamping, which is not knowable at compile time), so no
//    further fetch pairs can be merged.
//  * exp(): 1 (was 18). The spatial Gaussian only ever sees |i| in
//    {0,1,2,3,4} -> i^2 in {0,1,4,9,16}, so with w1 = exp(-0.5*k) computed once,
//    w(i) = w1^(i^2) follows from 5 multiplies. Exact, no approximation.
//  * The depth exp() is replaced by a clamped quartic falloff (see below).
//  * The tap loop is fully unrolled so FXC constant-folds i, i^2 and the texel
//    offsets; the per-tap spatial weight is a literal register.
//
// Registers:
//   s0: SSAO temporal output (quarter-res RGBA8, R=occlusion, G=confidence)
//   s1: depth texture (full-res INTZ/D24S8, for edge-aware weighting)
//
// Constants:
//   c0: blurParams = {blurRadius, depthThreshold, 0, 0}
//   c1: screenSize = {quarterW, quarterH, 1/quarterW, 1/quarterH}
//   c2: projInfo (same as SSAO_Temporal - unused here but kept for consistency)

uniform sampler2D ssaoTexture   : register(s0);
uniform sampler2D depthTexture   : register(s1);

uniform float4 blurParams  : register(c0);  // x=blurRadius, y=depthThreshold
uniform float4 screenSize  : register(c1);  // x=quarterW, y=quarterH, z=1/quarterW, w=1/quarterH
uniform float4 projInfo    : register(c2);  // unused, kept for register layout consistency

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

// ---------------------------------------------------------------------------
// Depth falloff: polynomial stand-in for exp(-x), x = (depthDiff/threshold)^2
//
//     p(x) = saturate(1 - x/4)^4
//
// Shape: p(0) = 1 and p'(0) = -1 match exp exactly, p is monotone decreasing and
// hits 0 at x = 4 (depthDiff = 2*threshold), where exp(-4) = 0.018 is already
// negligible - so the rejection shape is preserved and the tail is cut harder.
// Error vs exp(-x): p under-estimates everywhere in (0,4), so the bilateral
// kernel is never wider than the reference one. Relative error is < 1.5% for
// x <= 0.3 (the smooth-surface regime that dominates), max absolute error is
// 0.074 near x = 1.82 (p = 0.05 vs exp = 0.16), and 0.018 at the x = 4 cutoff.
// Cost: mad + max + 2 mul (4 ALU). The asm slot count of exp is 2 (mul + exp),
// but exp runs on the transcendental unit at a fraction of the ALU rate and
// expands further on ps_3_0 hardware, so the polynomial is the cheaper path
// when it is evaluated 8 times per pixel.
// ---------------------------------------------------------------------------
float DepthFalloff(float x)
{
    float t = saturate(1.0 - x * 0.25);
    float t2 = t * t;
    return t2 * t2;
}

// ---------------------------------------------------------------------------
// One bilateral tap: fetch, weight, accumulate.
// ---------------------------------------------------------------------------
void AccumulateTap(float2 uv, float spatialWeight,
                   float centerDepth, float invThresholdSq,
                   inout float sumOcclusion, inout float sumWeight)
{
    float2 clampedUV = clamp(uv, float2(0.0, 0.0), float2(1.0, 1.0));

    float sampleOcclusion = tex2D(ssaoTexture, clampedUV).r;
    float sampleDepth     = tex2D(depthTexture, clampedUV).r;

    // Depth (bilateral) weight - preserves edges
    float depthDiff = abs(centerDepth - sampleDepth);
    float x = depthDiff * depthDiff * invThresholdSq;

    float weight = spatialWeight * DepthFalloff(x);
    sumOcclusion += sampleOcclusion * weight;
    sumWeight    += weight;
}

// ---------------------------------------------------------------------------
// Main entry point
// ---------------------------------------------------------------------------
float4 main(PS_INPUT IN) : COLOR
{
    float2 texel = screenSize.zw;  // 1/quarterW, 1/quarterH

    // Center tap (also the source of the confidence output)
    float4 centerSSAO = tex2D(ssaoTexture, IN.texCoord);
    float centerOcclusion = centerSSAO.r;
    float centerConfidence = centerSSAO.g;

    // Read center depth (quarter-res - same resolution as SSAO texture)
    float centerDepth = tex2D(depthTexture, IN.texCoord).r;

    float blurRadius = blurParams.x;
    // Non-linear depth + a tiny threshold can underflow the falloff to 0 for
    // every tap -> totalWeight 0 -> black AO. Guard the threshold; the
    // min-weight fallback below keeps the center tap as the last resort.
    float depthThreshold = max(blurParams.y, 1e-6);
    float invThresholdSq = 1.0 / max(depthThreshold * depthThreshold, 1e-12);

    // Spatial Gaussian, hoisted: w(|i|) = exp(-0.5 * i^2 * k) with k = 1/s^2,
    // s = max(blurRadius, 1e-6)/3 (same sigma as before, ~95% within radius).
    float s  = max(blurRadius, 1e-6) / 3.0;
    float k  = 1.0 / max(s * s, 1e-12);
    float w1  = exp(-0.5 * k);   // |i| = 1
    float w1sq = w1 * w1;        // w1^2
    float w4  = w1sq * w1sq;     // |i| = 2  (w1^4)
    float w8  = w4 * w4;         // w1^8
    float w9  = w8 * w1;         // |i| = 3  (w1^9)
    float w16 = w8 * w8;         // |i| = 4  (w1^16)

    // Center contributes with weight 1 (spatial = 1, depth exponent = 0).
    float totalOcclusion = centerOcclusion;
    float totalWeight    = 1.0;

    // 9-tap bilateral blur, unrolled; +/-i share the same spatial weight.
    AccumulateTap(IN.texCoord - texel,       w1,  centerDepth, invThresholdSq, totalOcclusion, totalWeight);
    AccumulateTap(IN.texCoord + texel,       w1,  centerDepth, invThresholdSq, totalOcclusion, totalWeight);
    AccumulateTap(IN.texCoord - 2.0 * texel, w4,  centerDepth, invThresholdSq, totalOcclusion, totalWeight);
    AccumulateTap(IN.texCoord + 2.0 * texel, w4,  centerDepth, invThresholdSq, totalOcclusion, totalWeight);
    AccumulateTap(IN.texCoord - 3.0 * texel, w9,  centerDepth, invThresholdSq, totalOcclusion, totalWeight);
    AccumulateTap(IN.texCoord + 3.0 * texel, w9,  centerDepth, invThresholdSq, totalOcclusion, totalWeight);
    AccumulateTap(IN.texCoord - 4.0 * texel, w16, centerDepth, invThresholdSq, totalOcclusion, totalWeight);
    AccumulateTap(IN.texCoord + 4.0 * texel, w16, centerDepth, invThresholdSq, totalOcclusion, totalWeight);

    // Normalize with a min-weight fallback (never divide into black)
    if (totalWeight <= 1e-6)
        return float4(centerOcclusion, centerConfidence, 0.0, 1.0);
    float blurredOcclusion = totalOcclusion / totalWeight;

    return float4(blurredOcclusion, centerConfidence, 0.0, 1.0);
}
