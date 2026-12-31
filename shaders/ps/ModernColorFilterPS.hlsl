// Modern Color Filter - Clean color grading without motion trails
// Based on timecyc values, no frame blending

float4 main(uniform sampler2D Diffuse : register(s0),
            uniform float4 RGB1 : register(c0),
            uniform float4 RGB2 : register(c1),
            in float2 Tex0 : TEXCOORD0) : COLOR0
{
    float4 color = tex2D(Diffuse, Tex0);
    
    // Apply RGB1 as color multiplier (timecyc-driven)
    // Use lerp to blend between original and graded to avoid over-darkening
    float3 graded = color.rgb * RGB1.rgb;
    color.rgb = lerp(color.rgb, graded, 0.7);
    
    // Apply RGB2 as subtle additive tint
    color.rgb += RGB2.rgb * 0.05;
    
    // Darken midtones by applying gamma correction (lower grey middle point)
    // Negative base (negative texel / stale RGB1/RGB2) would make pow() NaN
    // (X3571); clamp base to 0 -- identity for legal non-negative inputs.
    // POW-EXPONENT AUDIT (intro-flash-exec-shaders.md): unlike
    // ColorFilter_CrossMix's pow(x, 1/gamma) (exponent once unbounded up to
    // 1000), this shader's exponent is the compile-time literal 1.2 - bounded
    // by construction - and the base is already max()-guarded, so there is no
    // 1/gamma hazard here and no math change is needed.
    color.rgb = pow(max(color.rgb, 0.0), 1.2);
    
    // Contrast boost
    color.rgb = saturate((color.rgb - 0.5) * 1.1 + 0.5);
    
    return color;
}
