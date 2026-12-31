// SSS_Blur.hlsl - Separable Subsurface Scattering Blur (ps_3_0)
// Two-pass separable blur based on Jorge Jimenez SeparableSSS.
// Quality level 1: 9-weight symmetric kernel (17 samples, offsets 0..2.0 texels).
// Direction set via c17.xy on CPU (horizontal or vertical).
//
// c17 = (pixelSizeX * dirX, pixelSizeY * dirY, sssWidth, strength)
// c18 = (nearClip, farClip, 0, 0)
// c19 = (skinStrength, warmTint, rimStrength, texelSizeX)
// c20 = (texelSizeY, unused, unused, unused)
// s0 = scene color
// s1 = depth buffer
//
// Kernel (PA1 #1): truncated from 17 weights (33 samples) to 9 weights (17 samples).
//   before: 17 weights, max offset 7.3333 texels, sum(w) = 1.052610
//   after :  9 weights, max offset 2.0000 texels, sum(w) = 0.888834
//   Removed tail (weights 9..16) = 0.163776 = 15.6% of the old weight sum.
//   The shader divides by totalWeight, so the result is a normalised weighted
//   average in both cases: DC response / brightness is unchanged (unit energy),
//   only the blur radius narrows (per-pass sigma 1.67 -> 0.69 texels). The
//   "~2%" figure in the audit matches only the outermost 4 weights (2.13%).
//
// Depth sharing (PA1 #1): the 5-tap depth cross used by DepthEdge and
// ScreenSpaceNormal is fetched once in main() and also supplies centerDepth
// for the kernel's EdgeWeight. No depth texel is fetched twice.
//
// QUALITY TIERS (quality.hlsli, SKYGFX_QUALITY):
//   SFX_SSS (MEDIUM+)  the 9-weight separable blur kernel + the skin profile
//                      blend + the warm subsurface tint, as described above.
//   LOW                no blur pass: the composite starts from the unblurred
//                      centre tap (exactly the colour the HIGH path lerps
//                      toward at modStrength = 0), so the 17 colour/depth
//                      taps and the kernel weights never exist. The non-SSS
//                      terms (Fresnel highlight, depth-edge rim, timecycle
//                      ambient) are the same source lines at every tier.
// The register layout (s0/s1, c17-c21) is declared once and never renumbered:
// a tier only stops referencing the registers its work would have read.

#include "../include/quality.hlsli"	// SFX_SSS (SKYGFX_QUALITY tier)

sampler2D colorTex : register(s0);
sampler2D depthTex : register(s1);

float4 SSSParams   : register(c17);
float4 DepthParams : register(c18);
float4 SkinParams  : register(c19);
float4 TexelParams : register(c20);
float4 TCAmbient   : register(c21);  // timecycle ambientObj RGB + luminance

struct PS_INPUT {
    float2 texCoord : TEXCOORD0;
};

float LinearDepth(float2 uv) {
    float d = tex2D(depthTex, uv).r;
    float n = DepthParams.x;
    float f = DepthParams.y;
    return n * f / (f - d * (f - n) + 1e-7);
}

// One depth fetch per unique texel: center + 4-neighbour cross.
// Shared by DepthEdge, ScreenSpaceNormal and the kernel's center depth.
void DepthCross(float2 uv, float2 ts,
                out float dc, out float dl, out float dr,
                out float du, out float dd) {
    dc = LinearDepth(uv);
    dl = LinearDepth(uv - float2(ts.x, 0.0));
    dr = LinearDepth(uv + float2(ts.x, 0.0));
    du = LinearDepth(uv - float2(0.0, ts.y));
    dd = LinearDepth(uv + float2(0.0, ts.y));
}

float EdgeWeight(float sampleDepth, float centerDepth) {
    float diff = abs(sampleDepth - centerDepth);
    return exp(-diff * 100.0) * saturate(1.0 - diff * 20.0);
}

// Character depth mask: 1.0 if pixel is at typical character depth, 0.0 for sky/far background
float CharacterMask(float linearDepth) {
    float nearClip = DepthParams.x;
    float farClip  = DepthParams.y;
    // Characters typically occupy near*2 to far*0.75 in linear depth
    float charNear = nearClip * 2.0;
    float charFar  = farClip * 0.75;
    float rampNear = saturate((linearDepth - charNear) / max(charNear, 1e-7));
    float rampFar  = saturate((charFar - linearDepth) / max(farClip - charFar, 1e-7));
    return saturate(rampNear * rampFar);
}

// Depth-based edge detection for rim lighting (uses the shared depth cross)
float DepthEdge(float dc, float dl, float dr, float du, float dd) {
    float gradX = abs(dr - dl);
    float gradY = abs(dd - du);
    // Normalize gradient by depth for consistent edge detection at all distances
    float normGrad = (gradX + gradY) / max(dc, 1e-7);
    return saturate(normGrad * 20.0);
}

// Screen-space normal estimation from depth buffer (cross product of depth gradients)
float3 ScreenSpaceNormal(float2 ts, float dl, float dr, float du, float dd) {
    // In screen space, view is along +Z
    float3 dx = float3(ts.x * 2.0, 0, dr - dl);
    float3 dy = float3(0, ts.y * 2.0, dd - du);
    float3 n = cross(dx, dy);
    float len = length(n);
    return len > 1e-7 ? n / len : float3(0.0, 0.0, 1.0);
}

float4 main(PS_INPUT IN) : COLOR {
    float2 dir = SSSParams.xy;
    float sssWidth = SSSParams.z;
    float strength = SSSParams.w;

    // Skin material params from CPU
    float skinStrength = SkinParams.x;  // 0..1 overall skin SSS multiplier
    float warmTint     = SkinParams.y;  // 0..1 warm subsurface tint amount
    float rimStrength  = SkinParams.z;  // 0..1 rim lighting intensity
    float2 texelSize   = float2(SkinParams.w, TexelParams.x);

    float3 centerColor = tex2D(colorTex, IN.texCoord).rgb;

    // Single depth cross: center depth feeds the kernel, all five feed
    // the edge/normal reconstruction below.
    float dc, dl, dr, du, dd;
    DepthCross(IN.texCoord, texelSize, dc, dl, dr, du, dd);
    float centerDepth = dc;

    // Character mask: modulate SSS by depth (no SSS on sky/background)
    float charMask = CharacterMask(centerDepth);

#if SFX_SSS
    // Modulate strength: characters get full SSS scaled by skinStrength,
    // non-character pixels get minimal SSS
    float modStrength = lerp(strength * 0.15, strength, charMask * skinStrength);

    // Kernel weights (symmetric, 9 weights / 17 samples, truncated from
    // SeparableSSS quality 1). Offsets: [0, 0.0208 ... 2.0] texels.
    static const float kernW[9] = { 0.18, 0.052963, 0.052397, 0.050680, 0.047966, 0.044220, 0.040208, 0.035505, 0.030478 };
    static const float kernO[9] = { 0.0, 0.0208, 0.0417, 0.0833, 0.1667, 0.3333, 0.6667, 1.3333, 2.0 };

    float3 totalColor = centerColor * kernW[0];
    float totalWeight = kernW[0];

    // 9-weight kernel, both directions. Each tap = 1 colour fetch + 1 depth
    // fetch (EdgeWeight); the depth fetch is unavoidable without packing
    // depth into colorTex.a on the CPU-side render target.
    [unroll]
    for (int i = 1; i < 9; ++i) {
        float2 offset = dir * kernO[i] * sssWidth;
        float w = kernW[i];

        float2 uvP = IN.texCoord + offset;
        float eP = EdgeWeight(LinearDepth(uvP), centerDepth);
        totalColor += tex2D(colorTex, uvP).rgb * (w * eP);
        totalWeight += w * eP;

        float2 uvN = IN.texCoord - offset;
        float eN = EdgeWeight(LinearDepth(uvN), centerDepth);
        totalColor += tex2D(colorTex, uvN).rgb * (w * eN);
        totalWeight += w * eN;
    }

    float3 blurred = totalColor / max(totalWeight, 0.001);

    // Skin profile: red scatters more, green medium, blue least
    float3 skinProfile = float3(1.0, 0.7, 0.5);
    float3 result = lerp(centerColor, blurred, modStrength * skinProfile);

    // Warm subsurface tint: multiplicative warm shift for skin areas
    // Brighter in lit areas, preserves dark areas — more natural than additive
    float3 warmMul = lerp(float3(1,1,1), float3(1.04, 1.015, 1.0), warmTint * charMask * modStrength);
    result *= warmMul;
#else
    // SFX_SSS == 0 (SKYGFX_QUALITY < MEDIUM): no separable blur pass and no
    // skin/warm-subsurface terms. Cheapest correct path = the unblurred centre
    // tap: it is exactly what the HIGH path composites at modStrength = 0
    // (lerp(centerColor, blurred, 0) == centerColor, warmMul == 1), so the
    // non-SSS terms below are untouched and no tap, kernel weight or
    // SSS-only register (c17-c20 x/y) is referenced.
    float3 result = centerColor;
#endif

    // === Fresnel-driven specular highlight (Glass shader approach) ===
    // Screen-space normal from the shared depth cross — no normal buffer needed
    float3 ssNormal = ScreenSpaceNormal(texelSize, dl, dr, du, dd);
    float NdotV_ss = saturate(ssNormal.z);  // view is +Z in screen space
    float skinFresnel = 0.04 + 0.96 * pow(1.0 - saturate(NdotV_ss), 5.0);  // Schlick Fresnel (inline, no PBR_Common)
    // F0=0.04 (skin/glass dielectric), lerp from subtle at face-on to bright at grazing
    float fresnelStrength = lerp(0.03, 0.15, skinFresnel);
    // Fresnel highlight: warm white (subsurface glow at grazing angles)
    float3 fresnelHighlight = fresnelStrength * rimStrength * charMask * float3(1.0, 0.95, 0.9);
    result += fresnelHighlight;

    // Rim lighting: depth-edge-based warm rim (supplements Fresnel)
    float depthEdge = DepthEdge(dc, dl, dr, du, dd);
    float rimMask = depthEdge * charMask;
    result += rimStrength * rimMask * float3(0.04, 0.02, 0.005);

    // === Ambient brightness matching ===
    // Buildings use timecycle ambientObj (c24) in their PBR shaders.
    // Peds use vanilla RW ambient which is typically much dimmer.
    // We add timecycle ambient to bring peds to the same brightness level.
    float3 tcAmb = TCAmbient.rgb;
    float ambLuma = TCAmbient.w;  // pre-computed luminance on CPU

    // Always add a base fraction of timecycle ambient to peds (not conditional)
    // This matches the ambient contribution that buildings get from their PBR shader
    float baseBoost = ambLuma * 0.45 * charMask;
    result += tcAmb * baseBoost;

    // Additional boost if character is darker than ambient (prevents over-brightening lit peds)
    float charLuma = dot(result, float3(0.2126, 0.7152, 0.0722));
    float extraBoost = max(ambLuma * 1.0 - charLuma, 0.0) * 0.6 * charMask;
    result += tcAmb * extraBoost;

    return float4(saturate(result), 1.0);
}
