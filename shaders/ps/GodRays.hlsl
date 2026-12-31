// GodRays.hlsl - Screen-space god rays / crepuscular rays (ps_3_0)
// Radial blur toward sun position for volumetric light ray effect.
//
// IMPORTANT: this pass is drawn with ADDITIVE blending (src=ONE, dst=ONE).
// It must therefore output ONLY the ray contribution. The scene colour is
// already preserved by the blend (dst += src); returning scene + rays here
// would add the whole frame onto itself and blow out every scene.

sampler2D sceneTex : register(s0);

uniform float4 sunPos      : register(c0); // (sunScreenX, sunScreenY, 0, 0)
uniform float4 rayParams   : register(c1); // (exposure, decay, density, weight)
uniform float4 numSamplesP : register(c2); // (numSamples, 0, 0, 0)

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

float4 main(PS_INPUT IN) : COLOR
{
    float2 texCoord = IN.texCoord;
    float2 sunScreenPos = sunPos.xy;

    // Parameters
    float exposure = rayParams.x;     // brightness per sample (e.g. 0.0034)
    float decay = rayParams.y;        // falloff per sample (default 1.0)
    float density = rayParams.z;      // ray density (default 0.84)
    float weight = rayParams.w;       // ray weight (default 1.0)

    // Guard against degenerate cases. Written so NaN takes the guarded path
    // (comparisons with NaN are false, hence the negated positive tests).
    // No exposure => no contribution (do not emit scene colour: additive pass).
    if(!(exposure > 0.0))
        return float4(0, 0, 0, 0);
    if(!(decay >= 0.0))               // NaN decay would poison every weight
        decay = 1.0;
    if(decay > 1.0)                   // contract is decay in [0,1]: decay>1 makes
        decay = 1.0;                  // weights grow as decay^19 (unbounded)
    if(!(density >= 0.0))
        density = 0.0;
    if(!(weight >= 0.0))
        weight = 0.0;

    // The loop is fixed at 5 groups x 4 taps = 20 taps. The caller can send
    // more (tapCap = max(8, h/30) exceeds 20 at >= 720p, menu allows 64).
    // Dividing the step by a count larger than the tap count only shortened
    // the march (20/numSamples of the density distance). Clamp BEFORE deriving
    // the step, and cap the float before the int cast so NaN / huge values
    // cannot reach an undefined float->int conversion.
    float rawSamples = numSamplesP.x;
    if(!(rawSamples >= 1.0))
        rawSamples = 1.0;
    rawSamples = min(rawSamples, 20.0);
    float numSamplesF = rawSamples;

    // Direction from current pixel to sun
    float2 deltaTexCoord = (texCoord - sunScreenPos) * density / numSamplesF;

    // Reduce effect when sun is far outside the viewport
    float sunVis = 1.0 - saturate(max(
        abs(sunScreenPos.x - 0.5) - 0.5,
        abs(sunScreenPos.y - 0.5) - 0.5) * 2.0);
    if(!(sunVis > 0.0))               // NaN sunPos or fully outside
        return float4(0, 0, 0, 0);

    // Radial blur accumulation (rays only)
    float3 result = float3(0, 0, 0);
    float2 sampleCoord = texCoord;

    // Decay weights without a serial multiply chain.
    // decay^i used to come from a 20-link chain (illuminationDecay *= decay),
    // so every tap waited on the previous one. Instead the loop is unrolled x4:
    // the small powers are built once, each group keeps one base
    // (groupBase = decay^(4g)), and the four weights of a group are derived
    // from that base in parallel. Remaining chain: 1 multiply per group
    // (5 links) instead of 1 per tap (20 links).
    // NUMERICS: this grouping is not the old left-fold, so weights are not
    // bit-identical in general. Measured against the serial chain (float32
    // simulation, all 20 taps, decay in (0,1]): exactly equal at decay == 1.0
    // (the default), max relative weight error 6.3e-7 for decay in [0.8,1.0]
    // and 1.9e-5 worst case (decay 0.025, last tap) - i.e. < 0.005 LSB of the
    // 8-bit output. Tap order and accumulation order are unchanged.
    float d1 = decay;
    float d2 = d1 * d1;
    float d3 = d2 * d1;
    float d4 = d2 * d2;          // decay^4: step between groups
    float groupBase = 1.0;       // decay^(4*g)
    float budget = numSamplesF;  // numSamples - 4*g

    // SM3.0 requires compile-time loop bound. The runtime sample count is
    // applied as a branchless mask instead of a break: a break in a loop that
    // samples implicitly (gradient op) forces FXC to fully unroll (X3553).
    // [loop] keeps it a rep loop; each mask is 1 while tap index < numSamples.
    [loop]
    for(int g = 0; g < 5; g++)
    {
        // Branchless tap masks (monotone: once 0, every later tap is 0 too, so
        // the old "freeze the chain" lerp is no longer needed).
        float m0 = saturate(budget);
        float m1 = saturate(budget - 1.0);
        float m2 = saturate(budget - 2.0);
        float m3 = saturate(budget - 3.0);

        // Independent weights: one multiply from the group base each.
        float w0 = groupBase;
        float w1 = groupBase * d1;
        float w2 = groupBase * d2;
        float w3 = groupBase * d3;

        // Fade toward screen edges instead of clamping. Hard-clamping the
        // sample coord smeared the border texel into long bright streaks.
        sampleCoord -= deltaTexCoord;
        float2 edge0 = saturate(min(sampleCoord, 1.0 - sampleCoord) * 12.0);
        result += tex2D(sceneTex, clamp(sampleCoord, 0.0, 1.0)).rgb
                * (w0 * weight * (edge0.x * edge0.y) * m0);

        sampleCoord -= deltaTexCoord;
        float2 edge1 = saturate(min(sampleCoord, 1.0 - sampleCoord) * 12.0);
        result += tex2D(sceneTex, clamp(sampleCoord, 0.0, 1.0)).rgb
                * (w1 * weight * (edge1.x * edge1.y) * m1);

        sampleCoord -= deltaTexCoord;
        float2 edge2 = saturate(min(sampleCoord, 1.0 - sampleCoord) * 12.0);
        result += tex2D(sceneTex, clamp(sampleCoord, 0.0, 1.0)).rgb
                * (w2 * weight * (edge2.x * edge2.y) * m2);

        sampleCoord -= deltaTexCoord;
        float2 edge3 = saturate(min(sampleCoord, 1.0 - sampleCoord) * 12.0);
        result += tex2D(sceneTex, clamp(sampleCoord, 0.0, 1.0)).rgb
                * (w3 * weight * (edge3.x * edge3.y) * m3);

        groupBase *= d4;
        budget -= 4.0;
    }

    result *= exposure * sunVis;

    // Output bound + NaN/Inf guard. This is an ADDITIVE pass on an 8-bit UNORM
    // camera raster, where the blend clamp already clips every channel to 1.0,
    // so saturate() is pixel-identical for finite input while making the
    // contribution provably bounded (<=1) for extreme exposure/weight values.
    // D3D9 _sat also maps NaN to 0, so a NaN weight / sun position / sample
    // coordinate cannot emit NaN into the frame.
    result = saturate(result);

    // Additive blend: emit the ray contribution only (no scene colour).
    return float4(result, 1.0);
}
