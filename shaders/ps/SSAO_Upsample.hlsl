// SSAO_Upsample.hlsl - Depth-aware upsample quarter-res SSAO to full-res (ps_3_0)
// Compiled via /E main -> SSAO_Upsample.cso
//
// The 4 quarter-res taps are read with ONE bilinear fetch: hardware
// interpolation already produces the bilinear-weighted sum the old 4-tap loop
// accumulated by hand, so per-tap AO reads are redundant. The containing
// quarter texel is read with one more fetch as the edge fallback, and the
// depth-aware rejection compares this full-res pixel's depth against that
// texel's depth. 4 reads total instead of 8.
//
// Why bilinear is acceptable here: the only thing the old per-tap loop added on
// top of the bilinear sum was a per-tap depth weight. That is now an explicit
// discontinuity test (window on relative view depth) that selects between the
// bilinear blend and the containing texel, so the edge behaviour is preserved
// while the fractional per-tap weighting at edges (visually irrelevant on an
// already blurred quarter-res AO signal) is dropped.
//
// Registers:
//   s0: blurred SSAO (quarter-res RGBA8, R=occlusion, G=confidence)
//   s1: depth texture (full-res INTZ/D24S8)
//
// Constants:
//   c0: upsampleParams = {depthThreshold (relative view-depth window), 0, 0, 0}
//   c1: screenSize = {fullW, fullH, 1/fullW, 1/fullH}
//   c2: quarterSize = {quarterW, quarterH, 1/quarterW, 1/quarterH}

uniform sampler2D ssaoTexture   : register(s0);
uniform sampler2D depthTexture   : register(s1);

uniform float4 upsampleParams : register(c0);  // x=depthThreshold
uniform float4 screenSize     : register(c1);  // x=fullW, y=fullH, z=1/fullW, w=1/fullH
uniform float4 quarterSize    : register(c2);  // x=quarterW, y=quarterH, z=1/quarterW, w=1/quarterH

#define DEPTH_EPS 1e-7

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
};

// Stored depth is non-linear (z_ndc). For a perspective projection
// 1/z_ndc = 1/n - z_ndc * (f-n)/(f*n) is affine in 1/viewDepth, so differences
// of 1/z_ndc are differences of 1/viewDepth. A RELATIVE comparison of them is a
// near/far-independent view-depth edge test that needs no projection constants
// (this pass only uploads c0-c2).
float InvViewDepth(float z)
{
    return 1.0 / max(z, DEPTH_EPS);
}

// ---------------------------------------------------------------------------
// Main entry point
// ---------------------------------------------------------------------------
float4 main(PS_INPUT IN) : COLOR
{
    // Quarter-res UV space IS normalized UV space: the quarter-res AO texture
    // is addressed with the same 0..1 UV as the full-res screen. (The old
    // quarterUV = texCoord * (quarterSize/screenSize) sampled only the top-left
    // (quarter/full)^2 of the AO texture magnified 4x -> AO/depth misaligned
    // over the whole screen.) The matching full-res UV is just
    // quarterUV * screenSize.xy, so the quarterSize/screenSize ratio and its
    // unguarded division are gone entirely.

    // Containing quarter-res texel: grid position, then its center UV.
    float2 texelPos = IN.texCoord * quarterSize.xy;
    float2 floorPos = floor(texelPos);
    // Bilinear sampling exactly at a texel center returns that texel, so this
    // UV doubles as the point-sample / depth-probe UV.
    float2 quarterCenterUV = (floorPos + 0.5) * quarterSize.zw;

    // ONE bilinear fetch = the old loop's 4-tap bilinear weighted sum.
    float4 aoBlend = tex2D(ssaoTexture, IN.texCoord);
    // Containing texel, used when the depth test rejects the blend.
    float4 aoTexel = tex2D(ssaoTexture, quarterCenterUV);

    // Depth-aware rejection: this full-res pixel vs the containing quarter texel.
    float centerDepth = tex2D(depthTexture, IN.texCoord).r;
    // Snap the quarter texel center to a full-res pixel center: for an exact 4x
    // resolution ratio it lands on a full-res texel BOUNDARY, where point or
    // linear depth filtering is undefined.
    float2 fullPos = quarterCenterUV * screenSize.xy;
    float2 quarterCenterFullUV = (floor(fullPos) + 0.5) * screenSize.zw;
    float quarterDepth = tex2D(depthTexture, quarterCenterFullUV).r;

    float invCenter = InvViewDepth(centerDepth);
    float invQuarter = InvViewDepth(quarterDepth);
    float relDepthDiff = abs(invCenter - invQuarter) /
                         max(max(invCenter, invQuarter), DEPTH_EPS);

    // Epsilon window: below it both surfaces are the same depth (keep the
    // bilinear blend), well above it they are separate (snap to the texel).
    float window = max(upsampleParams.x, 1e-6);
    float edge = smoothstep(window, 4.0 * window, relDepthDiff);

    float4 result = lerp(aoBlend, aoTexel, edge);

    // GRAYSCALE RGB — the C++ composite multiplies scene RGB by this texture
    // (Photoshop multiply). The old (occ, conf, 0.0, 1.0) output zeroed the
    // blue channel of the whole frame on every composite and dimmed green by
    // confidence — that was the "full black screen with SSAO on" on the
    // Overhaul path (ValidateSSAOOutput only checks R, so the fail-open gate
    // passed). Confidence goes to alpha (unread downstream); any consumer of
    // G before this stage (the blur) is already done.
    return float4(result.rrr, result.g);
}
