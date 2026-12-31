// ChromaticAberration.hlsl - radial per-channel UV offset (ps_3_0), IDR_CA (262)
// Consumer: DrawChromaticAberration (postfx.cpp) via FxFramePass - full-frame
// REPLACE.
//
// Register map (postfx.cpp CONTRACT ASSUMPTIONS):
//   s0 : scene (front buffer)
//   c0 : { intensity, radialFalloff, maxOffsetUV, aspect }
//     x = strength 0..1 (config caIntensity; 0 = bit-exact passthrough)
//     y = radial falloff exponent (1.0 neutral: offset grows linearly with r)
//     z = per-channel offset cap in UV units (C++ derives 2.5 px / max(w,h))
//     w = aspect = width / height
//
// R is sampled outward, B inward, G stays on the base UV. The radial
// direction is computed in aspect-corrected space (x * aspect) so the
// aberration is isotropic in PIXELS, then converted back to UV; the offset
// magnitude is capped at maxOffsetUV * max(w, h) = the configured pixel cap.

sampler2D sceneTex : register(s0);

uniform float4 caParams : register(c0);

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

float4 main(PS_INPUT IN) : COLOR
{
    float2 uv = IN.texCoord;
    float4 src = tex2D(sceneTex, uv);

    float intensity = caParams.x;
    if (intensity <= 0.0)
        return src;

    float aspect = max(caParams.w, 1e-3);

    // Radial vector in "height units" (x scaled by the aspect ratio).
    float2 fromCenter = uv - 0.5;
    float2 radial = fromCenter * float2(aspect, 1.0);
    float rLen = length(radial);
    float rMax = max(length(float2(aspect * 0.5, 0.5)), 1e-5);
    float rNorm = saturate(rLen / rMax);

    // Falloff: exponent 1 is linear, 2 concentrates the offset at the edges.
    float falloff = max(caParams.y, 1e-3);
    float scale = intensity * caParams.z * pow(max(rNorm, 0.0), falloff);

    // Unit radial direction, back in UV space (divide x by the aspect so a
    // step of `scale` along it is `scale * height` pixels in every axis).
    float2 dirH = (rLen > 1e-6) ? radial / rLen : float2(0.0, 0.0);
    float2 deltaUV = float2(dirH.x / aspect, dirH.y) * scale;

    float3 col;
    col.r = tex2D(sceneTex, clamp(uv + deltaUV, 0.0, 1.0)).r;
    col.g = src.g;
    col.b = tex2D(sceneTex, clamp(uv - deltaUV, 0.0, 1.0)).b;
    return float4(col, src.a);
}
