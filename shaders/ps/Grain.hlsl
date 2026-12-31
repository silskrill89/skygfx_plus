// Grain.hlsl - procedural film grain (ps_3_0), IDR_GRAIN (261)
// Consumer: DrawFilmGrain (postfx.cpp) via FxFramePass - full-frame REPLACE.
//
// Register map (postfx.cpp CONTRACT ASSUMPTIONS):
//   s0 : scene (front buffer)
//   c0 : { intensity, frameIndex, luminanceScale, coloredGrain }
//     x = grain strength 0..1 (config grainIntensity; 0 = pass is gated off
//         in C++ before the draw, the early-out here keeps it bit-exact)
//     y = frame index (mod 1024 in C++) - animates the noise field
//     z = luminance coupling 0..1: 0 = uniform grain, 1 = shadow-weighted
//         (grain fades out in highlights, the classic film response)
//     w = 0 monochrome, >= 0.5 per-channel (coloured) grain
//
// The noise field is hashed on the FRONT-BUFFER PIXEL grid, recovered from
// the UV derivatives (ddx(u) = 1/width): no extra size uniform is needed and
// the grain stays one texel big whatever the padded front-buffer size is.

sampler2D sceneTex : register(s0);

uniform float4 grainParams : register(c0);

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

// Hash without sine (Dave Hoskins, "hash12"): frac-multiply mixing, stable
// across ps_3_0's reduced-precision path and far cheaper than sin().
inline float Hash12(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}

float4 main(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float4 src = tex2D(sceneTex, uv);

    // Pixel coordinates of the padded front buffer from the UV derivatives.
    // Computed before any branch: derivatives are only well defined in
    // uniform control flow on ps_3_0.
    float2 pixel = float2(uv.x / max(ddx(uv.x), 1e-7), uv.y / max(ddy(uv.y), 1e-7));

    float intensity = grainParams.x;
    if (intensity <= 0.0)
        return src;

    // Per-frame animation offset (irrational-ish strides so successive frames
    // do not resample the same hash cells).
    pixel += grainParams.y * float2(5.588238, 3.137112);

    // Noise in [-1, 1]. Coloured mode decorrelates the three channels with
    // distinct offsets; mono reuses the same scalar for rgb.
    float n0 = Hash12(pixel) * 2.0 - 1.0;
    float3 noise = n0.xxx;
    if (grainParams.w >= 0.5)
    {
        float n1 = Hash12(pixel + float2(13.7, 7.3)) * 2.0 - 1.0;
        float n2 = Hash12(pixel + float2(3.1, 19.9)) * 2.0 - 1.0;
        noise = float3(n0, n1, n2);
    }

    // Luminance coupling: grain lives in the mids/shadows and fades in the
    // highlights. z = 0 -> flat, z = 1 -> full shadow weighting.
    float lum = dot(saturate(src.rgb), float3(0.2126, 0.7152, 0.0722));
    float lumWeight = lerp(1.0, 1.0 - 0.75 * lum, saturate(grainParams.z));

    // 0.12 amplitude: intensity 1.0 is a strong but non-destructive grain
    // (about +-15 LSB on 8-bit output).
    float amp = intensity * 0.12 * lumWeight;
    float3 outCol = max(src.rgb + noise * amp, 0.0);
    return float4(outCol, src.a);
}
