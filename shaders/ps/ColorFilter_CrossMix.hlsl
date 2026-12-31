// Cross-Mixable Color Filter (ps_3_0)
// Blends between two different color grading styles
// Supports: PS2, PC, Mobile, III, VC, VCS, GTAIV tonemapping
//
// Constants:
//   c0 = (primaryFilter, secondaryFilter, mixFactor, 0)
//   c1 = (rgb1.r, rgb1.g, rgb1.b, rgb1.a)
//   c2 = (rgb2.r, rgb2.g, rgb2.b, rgb2.a)
//   c3 = (desaturation, gamma, vignetteIntensity, vignetteRadius)
//   c4 = (vignetteContrast, bloomIntensity, exposure, 0)
//
// Textures:
//   s0 = current frame (front buffer)

sampler2D colorTex : register(s0);

uniform float4 filterParams : register(c0); // x=primary, y=secondary, z=mixFactor
uniform float4 color1       : register(c1); // rgb1 from timecycle
uniform float4 color2       : register(c2); // rgb2 from timecycle
uniform float4 ivParams1    : register(c3); // IV desaturation, gamma, vignette
uniform float4 ivParams2    : register(c4); // IV bloom, exposure

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

float Luma(float3 c)
{
    return dot(c, float3(0.2126, 0.7152, 0.0722));
}

// PS2 color filter: additive with alpha modulation
float3 FilterPS2(float3 color, float4 rgb1, float4 rgb2)
{
    // PS2 uses 2x modulation and additive blending
    float3 tint1 = rgb1.rgb * (rgb1.a / 128.0);
    float3 tint2 = rgb2.rgb * (rgb2.a / 128.0);
    return color * (1.0 + tint1) + tint2;
}

// PC color filter: multiplicative with alpha blend
float3 FilterPC(float3 color, float4 rgb1, float4 rgb2)
{
    float a1 = rgb1.a / 128.0;
    float a2 = rgb2.a / 128.0;
    float3 mult = float3(1.0, 1.0, 1.0) + rgb1.rgb * a1 + rgb2.rgb * a2;
    return color * mult;
}

// Mobile color filter: color grading with normalization
float3 FilterMobile(float3 color, float4 rgb1, float4 rgb2)
{
    float3 tint = rgb1.rgb + rgb2.rgb;
    float len = length(tint);
    if(len > 0.001)
        tint /= len;
    
    // Create grading matrix
    float3 red = float3(1.5 + tint.r * 1.732, 0, 0) * 0.4;
    float3 green = float3(0, 1.5 + tint.g * 1.732, 0) * 0.4;
    float3 blue = float3(0, 0, 1.5 + tint.b * 1.732) * 0.4;
    
    return float3(dot(red, color), dot(green, color), dot(blue, color));
}

// GTA III trails: warm sepia tone
float3 FilterIII(float3 color, float4 rgb1, float4 rgb2)
{
    // III uses a warm color shift
    float luma = Luma(color);
    float3 warm = float3(1.1, 0.95, 0.8);
    float3 cool = float3(0.9, 0.95, 1.1);
    float3 tint = lerp(cool, warm, luma);
    return color * tint * (1.0 + rgb1.rgb * 0.3);
}

// GTA VC trails: cool blue/purple tint
float3 FilterVC(float3 color, float4 rgb1, float4 rgb2)
{
    // VC uses a cool color shift with saturation boost
    float luma = Luma(color);
    float3 cool = float3(0.85, 0.9, 1.15);
    float3 warm = float3(1.1, 1.0, 0.9);
    float3 tint = lerp(warm, cool, luma);
    return color * tint * (1.0 + rgb1.rgb * 0.2);
}

// GTA VCS trails: enhanced VC with more saturation
float3 FilterVCS(float3 color, float4 rgb1, float4 rgb2)
{
    // VCS is similar to VC but with more color pop
    float luma = Luma(color);
    float3 cool = float3(0.8, 0.85, 1.2);
    float3 warm = float3(1.15, 1.05, 0.85);
    float3 tint = lerp(warm, cool, luma);
    
    // Saturation boost
    float3 saturated = lerp(float3(luma, luma, luma), color, 1.3);
    return saturated * tint * (1.0 + rgb1.rgb * 0.25);
}

// GTA IV filmic tonemapping
float3 FilterGTAIV(float3 color, float4 rgb1, float4 rgb2, float2 uv)
{
    float desat = ivParams1.x;
    float gamma = ivParams1.y;
    float vignetteInten = ivParams1.z;
    float vignetteRadius = ivParams1.w;
    float vignetteContrast = ivParams2.x;
    float bloomInten = ivParams2.y;
    float exposure = ivParams2.z;
    
    // Apply exposure (P-4.1: bound it - the old `max(exposure, 0.0)` mapped
    // 0 to a full-frame blackout and left Inf unbounded). NaN fails the
    // compares -> 0.05 floor, Inf -> 8.0 ceiling; the default 1.0 is
    // unchanged (identity at defaults). NOTE: the CPU's own IVClampF range
    // is [0.01, 10] (postfx_ivgrade_draw.cpp:387), so this shader-side bound
    // is intentionally tighter at both tails - this PS is unbound today
    // (dead handle), so no live value is affected.
    color *= clamp(exposure, 0.05, 8.0);

    // Filmic tonemapping (Uncharted 2 style)
    float A = 0.15; // Shoulder Strength
    float B = 0.50; // Linear Strength
    float C = 0.10; // Linear Angle
    float D = 0.20; // Toe Strength
    float E = 0.02; // Toe Numerator
    float F = 0.30; // Toe Denominator
    
    float3 x = color;
    // Guard the rcp denominator (zero denominator -> Inf -> whiteout).
    // Identity for legal non-negative inputs (denominator >= D*F = 0.06).
    float3 denom = max(x*(A*x+B)+D*F, 1e-7);
    color = ((x*(A*x+C*B)+D*E)/denom)-E/F;
    
    // Desaturation in darks
    float luma = Luma(color);
    desat = saturate(desat);
    color = lerp(color, float3(luma, luma, luma), desat * (1.0 - luma));
    
    // Gamma correction (P-4.1): the old `gamma = max(gamma, 1e-3)` allowed
    // 1/gamma up to 1000 - a frame-wide blackout/whiteout pow if this shader
    // were ever bound. clamp() bounds the EXPONENT to [0.25, 5.0] (gamma
    // [0.2, 4.0], matching the plan's IV policy shape); NaN lands on the
    // 0.2 bound, Inf on 4.0, and the default/legal gamma 1.0 is unchanged
    // (identity at defaults; CPU-side IVClampF allows [0.1, 4.0] - this
    // shader is unbound today, so the tighter 0.2 floor affects nothing live).
    gamma = clamp(gamma, 0.2, 4.0);
    color = pow(max(color, 0.0), 1.0 / gamma);
    
    // Vignette (BP-style gradient transplant: Burnout Paradise rwgpfxvignette /
    // BrnPostFxShader.cpp). Mapped to existing ivParams (no new config keys):
    //   centre=(0.5,0.5) angle=0 (fixed), radius from vignetteRadius,
    //   contrast sharpness from vignetteContrast, intensity from vignetteInten.
    // BP gradient: sharpParam=sharpness*0.5+0.5;
    //   g=pow(sharpParam, KF_VIGNETTE_GRADIENT_POWER); mul=g*500+1; add=-(g*500).
    // Inner/outer RGB are contrast-scaled (BP contrastScale) with neutral defaults.
    float2 vigCenter = float2(0.5, 0.5);
    float2 vigDelta = uv - vigCenter;
    float vigDist = length(vigDelta);
    float vigRadius = max(vignetteRadius, 0.05);
    float bpSharpness = saturate(max(vignetteContrast, 0.0) / 2.5);
    float bpSharpParam = bpSharpness * 0.5 + 0.5;
    static const float kKfVignetteGradientPower = 2.0;
    float bpG = pow(saturate(bpSharpParam), kKfVignetteGradientPower);
    // UV-space gradient (BP mul/add concept, scaled from projected-space 500).
    // edgeStart matches legacy smoothstep(radius-0.3, radius, dist).
    float edgeStart = saturate(1.0 - 0.3 / vigRadius);
    float bpEdgeWidth = max(1.0 - edgeStart, 1e-4);
    float bpGradientMul = (1.0 / bpEdgeWidth) * lerp(0.85, 1.25, bpG);
    float bpGradientAdd = -(edgeStart * bpGradientMul);
    // Normalized radial distance (0 centre .. 1 at radius).
    float vigNormDist = vigDist / vigRadius;
    // BP gradient weight from mul/add (sharpness-shaped radial profile).
    float bpGradWeight = saturate(vigNormDist * bpGradientMul + bpGradientAdd);
    // Legacy smoothstep mask preserved as base for default-look stability.
    float vigMaskLegacy = 1.0 - smoothstep(vigRadius - 0.3, vigRadius, vigDist);
    // BP gradient edge profile (mul/add). BP sharpness shapes the edge.
    float vigMaskBP = 1.0 - bpGradWeight;
    // Blend: keep legacy-dominant at defaults for no-regression (bpSharpness=0.5 -> 15% BP).
    float vigMask = lerp(vigMaskLegacy, vigMaskBP, saturate(bpSharpness) * 0.30);
    vigMask = pow(max(vigMask, 1e-6), max(vignetteContrast, 0.0));
    // BP inner/outer RGB gradient (contrastScale=contrast, neutral colours).
    // innerRGBPlusMul.w = gradientMul, outerRGBPlusAdd.w = gradientAdd (BP packing).
    float3 bpContrastScale = float3(1.0, 1.0, 1.0);
    float3 bpInnerRGB = float3(1.0, 1.0, 1.0) * bpContrastScale;
    float3 bpOuterRGB = float3(0.0, 0.0, 0.0) * bpContrastScale;
    float3 vigGrad = lerp(bpOuterRGB, bpInnerRGB, saturate(vigMask));
    vignetteInten = saturate(vignetteInten);
    color *= lerp(float3(1.0, 1.0, 1.0), vigGrad, vignetteInten);
    
    return color;
}

// Apply a specific filter by index
float3 ApplyFilter(float3 color, int filterIndex, float4 rgb1, float4 rgb2, float2 uv)
{
    if(filterIndex == 0) return FilterPS2(color, rgb1, rgb2);
    if(filterIndex == 1) return FilterPC(color, rgb1, rgb2);
    if(filterIndex == 2) return FilterMobile(color, rgb1, rgb2);
    if(filterIndex == 3) return FilterIII(color, rgb1, rgb2);
    if(filterIndex == 4) return FilterVC(color, rgb1, rgb2);
    if(filterIndex == 5) return FilterVCS(color, rgb1, rgb2);
    if(filterIndex == 6) return FilterGTAIV(color, rgb1, rgb2, uv);
    return color; // NONE
}

float4 main(PS_INPUT IN) : COLOR
{
    float2 tex = IN.texCoord;
    float3 color = tex2D(colorTex, tex).rgb;
    
    int primaryFilter = (int)filterParams.x;
    int secondaryFilter = (int)filterParams.y;
    // saturate: a stale/out-of-range blend factor would extrapolate the lerp
    // (identity for legal [0,1] mix values).
    float mixFactor = saturate(filterParams.z);
    
    // Apply primary filter
    float3 result1 = ApplyFilter(color, primaryFilter, color1, color2, tex);
    
    // If mixing with a different filter
    if(mixFactor > 0.001 && primaryFilter != secondaryFilter)
    {
        // Apply secondary filter
        float3 result2 = ApplyFilter(color, secondaryFilter, color1, color2, tex);
        
        // Blend between the two results
        float3 result = lerp(result1, result2, mixFactor);
        return float4(result, 1.0);
    }
    
    return float4(result1, 1.0);
}
