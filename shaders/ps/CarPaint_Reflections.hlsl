// Car Paint Shader - GTA V Style + Enhancements (ps_3_0)
// Based on RAGE engine vehicle_common.fxh two-layer specular system
// Enhanced with: Perlin flake noise, screen-space reflections, paint ramp
//
// Layers (from GTA V):
//   1. Base color with material color
//   2. First specular (tight, exponent ~180)
//   3. Second specular (wide, exponent ~15-40, no fresnel)
//   4. Environment reflection (perspective view-space projection)
//   5. Dirt overlay (optional)
//
// Constants:
//   c0 = (specularFalloff, specularIntensity, specular2Falloff, specular2Intensity)
//   c1 = (baseColor.r, baseColor.g, baseColor.b, metallic)
//   c2 = (flakeScale, flakeIntensity, envIntensity, paintType)
//   c3 = (envColor.r, envColor.g, envColor.b, dirtAmount)
//   c25..c27 = camera view basis rows (world -> view rotation)
//
// Textures:
//   s0 = scene color (for SSR)
//   s1 = environment map (perspective render from the camera)
//   s3 = dirt texture
//
// No bind site: this PS is parked (Resource.rc entry commented out, no consumer
// in src/). The layout above is what a revived consumer must upload.

#include "../include/PBR_Common.hlsl"
#include "../include/quality.hlsli"	// SKYGFX_QUALITY tier -> SFX_ENV_REFLECTION

sampler2D sceneTex  : register(s0);
sampler2D envMapTex : register(s1);
sampler2D dirtTex   : register(s3);

uniform float4 specParams  : register(c0);
uniform float4 baseColor   : register(c1);
uniform float4 paintParams : register(c2);
uniform float4 envParams   : register(c3);
float3 viewRight    : register(c25); // view matrix row 0 (world->view rotation)
float3 viewUp       : register(c26); // view matrix row 1
float3 viewFwd      : register(c27); // view matrix row 2

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float3 viewDir  : TEXCOORD2;
    float3 lightDir : TEXCOORD3;
};

// ---- Guarded math helpers ----

// normalize() of a zero/degenerate vector is NaN, and NaN renders black in
// SM3.0. Return the caller's finite fallback instead of relying on a ternary
// whose unselected branch still evaluates normalize(0).
float3 SafeNormalize(float3 v, float3 fallback)
{
    float len2 = dot(v, v);
    return len2 > 1e-12 ? v * rsqrt(len2) : fallback;
}

// Blinn-Phong specular power -> GGX perceptual roughness.
// D_GGX derives alpha = roughness^2, so a Phong exponent n (alpha =
// sqrt(2/(n+2)), Walter et al. 2007) needs one extra square root here. The old
// 1/power fed alpha = 1/power^2: n=180 gave alpha ~ 3e-5, a sub-pixel specular
// spike that aliases (deep-audit-shaders.md, CarPaint_Reflections :121/:129).
float PowerToRoughness(float power)
{
    float n = max(abs(power), 1.0);
    return sqrt(sqrt(2.0 / (n + 2.0)));
}

// Perlin noise for metallic flake sparkle
// NOTE: single canonical implementation - the former include/CarPaintNoise.hlsl
// duplicate was removed. Do not re-add a second copy of these functions.
// (PBR_Common.hlsl has no 2D gradient noise, so there is nothing to dedupe into.)
float2 hash22(float2 p)
{
    p = float2(dot(p, float2(127.1, 311.7)), dot(p, float2(269.5, 183.3)));
    return -1.0 + 2.0 * frac(sin(p) * 43758.5453123);
}

float perlinNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0 - 2.0 * f);

    float a = dot(hash22(i + float2(0.0, 0.0)), f - float2(0.0, 0.0));
    float b = dot(hash22(i + float2(1.0, 0.0)), f - float2(1.0, 0.0));
    float c = dot(hash22(i + float2(0.0, 1.0)), f - float2(0.0, 1.0));
    float d = dot(hash22(i + float2(1.0, 1.0)), f - float2(1.0, 1.0));

    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float metallicFlake(float2 p, float scale)
{
    float n1 = perlinNoise(p * scale);
    float n2 = perlinNoise(p * scale * 2.3 + 17.5);
    float n3 = perlinNoise(p * scale * 4.7 + 33.2);
    float sparkle = n1 * 0.5 + n2 * 0.3 + n3 * 0.2;
    return smoothstep(0.3, 0.7, sparkle);
}

// ---- Reflection projection (body-path convention) ----
// Perspective env-map projection of a VIEW-space reflection vector, matching
// VehiclePBR_Modern's EnvReflUV: the env texture is a D3D9 perspective render
// from the camera (u right, v DOWN), so project instead of sphere-mapping.
// BACK-FACE FOLD: keep xy and take |z|. A ray behind the camera has no texel;
// as z crosses 0 the lookup reaches the SAME clamp edge from either side, so it
// is continuous. Negating xy instead jumps to the opposite edge at z = 0 (a
// visible pop) and flips the hemisphere - the bug the body path fixed. rz is
// floored so the divide can never blow up.
// EXTENTS: this shader has no projection-extent constant (the removed c4 was
// pixel size, not tanHalfFov), so the NDC divisor is 1.0 per axis (90 deg, the
// documented PBR_ReflectionUV fallback). A revived consumer should upload
// tanHalfFovX/Y like iblParams.zw does for the body path.
float2 EnvReflUV(float3 R_view)
{
    float rz = max(abs(R_view.z), 1e-3);
    return saturate(float2(
        0.5 + 0.5 * clamp(R_view.x / rz, -1.0, 1.0),
        0.5 - 0.5 * clamp(R_view.y / rz, -1.0, 1.0)));
}

float4 main(PS_INPUT IN) : COLOR
{
    float2 tex = IN.texCoord;

    float3 N = SafeNormalize(IN.normal, float3(0, 1, 0));
    float3 V = SafeNormalize(IN.viewDir, float3(0, 0, 1));
    float3 L = SafeNormalize(IN.lightDir, float3(0, 0, -1));
    float3 H = SafeNormalize(V + L, float3(0, 1, 0));

    float NdotL = saturate(dot(N, L));
    float NdotV = saturate(dot(N, V));
    float NdotH = saturate(dot(N, H));
    float VdotH = saturate(dot(V, H));

    float flakeScale = paintParams.x;
    float flakeIntensity = paintParams.y;
    float envIntensity = max(paintParams.z, 0.0);
    float paintType = paintParams.w;
    float dirtAmount = envParams.w;

    // c1.w (metallic) is intentionally not read: the paint type / brightness
    // heuristic below fully overrides it (same result as the old dead assign).
    float colorBrightness = dot(baseColor.rgb, float3(0.299, 0.587, 0.114));
    float metallic = smoothstep(0.2, 0.6, colorBrightness);
    if(paintType > 0.5)
        metallic = 1.0;
    else if(paintType < 0.5)
        metallic *= 0.3;

    // ===== Layer 1: Base Color =====
    float3 colorLayer = baseColor.rgb;

    // ===== Layer 2: Metallic Flake Layer =====
    float flake = metallicFlake(tex, max(flakeScale, 1e-4)) * flakeIntensity * metallic;
    colorLayer *= (0.8 + flake * 0.2);

    // ===== First Specular (Tight, from GTA V) =====
    float rough1 = PowerToRoughness(specParams.x);
    float spec1D = D_GGX(NdotH, rough1);
    float spec1V = V_SmithCorrelated(NdotV, NdotL, rough1);
    float3 spec1F = F_Schlick(VdotH, baseColor.rgb) * metallic;
    float3 specular1 = spec1D * spec1V * spec1F * specParams.y * NdotL;

    // ===== Second Specular (Wide, Clear Coat-like, from GTA V) =====
    float rough2 = PowerToRoughness(specParams.z);
    float spec2D = D_GGX(NdotH, rough2);
    float spec2V = V_SmithCorrelated(NdotV, NdotL, rough2);
    float3 specular2 = spec2D * spec2V * specParams.w * NdotL;

    // ===== Environment Reflection =====
    // QUALITY GATE (quality.hlsli SFX_ENV_REFLECTION, ON at MEDIUM+):
    // SFX_ENV_REFLECTION == 0 (LOW) skips the env-map sample, the screen-space
    // approximation and the Fresnel weighting. The composite below then falls
    // back to the body colour (see the #else at the final composition).
#if SFX_ENV_REFLECTION
    float3 R_world = reflect(-V, N);
    float3 R_view = float3(dot(R_world, viewRight), dot(R_world, viewUp), dot(R_world, viewFwd));
    float2 envUV = EnvReflUV(R_view);
    float3 envReflection = tex2D(envMapTex, envUV).rgb;

    // Screen-space approximation: offset inside the frame along the VIEW-space
    // reflection (R_world.xy was world space - the ground plane, not the screen
    // axes). saturate: an out-of-range UV would wrap the whole frame into the
    // sample. The 0.03 strength keeps the parallax fake subtle.
    float2 ssrUV = saturate(tex + R_view.xy * 0.03);
    float3 ssrColor = tex2D(sceneTex, ssrUV).rgb;
    float ssrBlend = saturate(metallic * 0.3);
    envReflection = lerp(envReflection, ssrColor, ssrBlend);

    float3 envFresnel = F_Schlick(NdotV, baseColor.rgb);
    envReflection *= envFresnel * envIntensity;
#endif

    // ===== Sunspot + Fresnel hotspot (shared) =====
    float3 sunContrib = ComputeSunContribution(N, V, L, baseColor.rgb, NdotL);

    // ===== Dirt Layer =====
    float3 dirtColor = float3(0.2, 0.18, 0.15);
    if(dirtAmount > 0.001)
    {
        float3 dirt = tex2D(dirtTex, tex * 2.0).rgb;
        colorLayer = lerp(colorLayer, dirtColor * dirt, dirtAmount * 0.5);
    }

    // ===== Final Composition =====
    float3 finalColor = float3(0, 0, 0);
    finalColor += colorLayer * 0.15;
    finalColor += colorLayer * NdotL * (1.0 - metallic * 0.5);
    finalColor += specular1;
    finalColor += specular2;
#if SFX_ENV_REFLECTION
    finalColor += envReflection * envParams.xyz;
#else
    // SFX_ENV_REFLECTION == 0 (SKYGFX_QUALITY < MEDIUM): body colour only.
    // No envMapTex/sceneTex sample and no envColor tint - the reflection term
    // is the paint body colour itself (same fallback as VehiclePBR_Modern's
    // layer2 = layer1). envParams.w (dirtAmount) is still read above.
    finalColor += colorLayer;
#endif
    finalColor += sunContrib;

    // No hard ceiling. The old min(color, 0.94) was NOT correct for this pass
    // (deep-audit-shaders.md :168): the vehicle pass writes the game camera
    // raster (8-bit LDR, so >1 clips at write anyway) and TonemapPass does the
    // HDR roll-off downstream (postfx.cpp: "the pipes emit linear HDR and
    // TonemapPass is the ONLY LinearToSRGB"). A clamp here just flattens every
    // highlight above 0.94 to one value - a second, lossy tonemap applied
    // before the real one. Only negative values are removed (they would be a
    // black artifact in a float target and are meaningless in 8-bit UNORM).
    finalColor = max(finalColor, 0.0);

    return float4(finalColor, 1.0);
}
