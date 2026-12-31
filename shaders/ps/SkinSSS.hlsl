// SkinSSS.hlsl - PBR Skin Shader with Subsurface Scattering (ps_3_0)
// Full GGX/Smith/Schlick PBR with SSS wrap lighting and translucency.
// Expects TEXCOORD1=worldNormal, TEXCOORD2=worldPos (custom pipeline output).
//
// STATUS: PARKED, NOT DEAD-BUT-SUPERSEDED. No IDR row (the IDR_SKINPBR line in
// Resource.rc is commented out) and no makePS() (pipelinecommon.cpp), so no
// render callback can bind it. It is not replaced by SSS_Blur.hlsl: that is a
// screen-space separable blur of scene colour + depth, whereas this is a
// forward per-object BRDF. It is kept as the reference for a future ped/skin
// pass and is fixed here so it is correct if it is ever wired up.
//
// Register contract:
// c0 = (roughness, reflectance, subsurface, specIntensity)
// c1 = (skinR, skinG, skinB, metalness)
// c2 = (bloodR, bloodG, bloodB, diffuseWrap)   diffuseWrap >= 0
// c3 = (camPosX, camPosY, camPosZ, 0)
// c4 = (lightDirX, lightDirY, lightDirZ, lightIntensity)
// c5 = (lightColR, lightColG, lightColB, ambientMul)
// c6 = (ambientR, ambientG, ambientB, 0)
// s0 = diffuse texture
// s1 = normal map (tangent space, RGB)
//
// QUALITY TIERS (quality.hlsli, SKYGFX_QUALITY):
//   SFX_SSS (MEDIUM+)  the SSS-specific terms: wrap diffuse, subsurface tint
//                      and back translucency (see the gate below).
//   LOW                the same GGX/Smith/Schlick lobe, plain Lambert diffuse
//                      and no subsurface/translucency terms. The register
//                      layout (c0-c6, s0/s1) is declared once and never
//                      renumbered: a tier only stops referencing registers.

#include "../include/quality.hlsli"	// SFX_SSS (SKYGFX_QUALITY tier)
#include "../include/PBR_Common.hlsl"

sampler2D diffuseTex : register(s0);
sampler2D normalTex  : register(s1);

float4 skinProps    : register(c0);
float4 skinColor    : register(c1);
float4 bloodColor   : register(c2);
float4 camPos       : register(c3);
float4 lightDir     : register(c4);
float4 lightCol     : register(c5);
float4 ambientCol   : register(c6);

struct PS_INPUT {
    float2 texCoord    : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float3 worldPos    : TEXCOORD2;
};

float4 main(PS_INPUT IN) : COLOR {
    float roughness     = saturate(skinProps.x);
    float reflectance   = saturate(skinProps.y);
    float subsurface    = saturate(skinProps.z);
    float specIntensity = max(skinProps.w, 0.0);

    float4 diffuseSample = tex2D(diffuseTex, IN.texCoord);
    float3 albedo = diffuseSample.rgb * skinColor.rgb;
    float alpha = diffuseSample.a;

    // Geometric normal. normalize(0) is NaN and NaN renders black on SM3.0.
    float3 N = length(IN.worldNormal) > 1e-7 ? normalize(IN.worldNormal) : float3(0.0, 1.0, 0.0);

    // Tangent frame from the UV Jacobian (shared helper). The old derivation
    // (dpdx*uv.y - dpdy*uv.x) used the raw texCoord instead of its screen-space
    // derivatives and solved for the bitangent while labelling it the tangent.
    float3 T, B;
    float handedness;
    PBR_ComputeTangentFrame(N, IN.worldPos, IN.texCoord, T, B, handedness);

    // Standard TBN transform: keep z so the frame stays an orthonormal rotation
    // (the whiteout blend N + x*T + y*B drops it and over-brightens at tilt).
    float3 normalTS = tex2D(normalTex, IN.texCoord).rgb * 2.0 - 1.0;
    float3 nRaw = normalTS.x * T + normalTS.y * B + normalTS.z * N;
    N = length(nRaw) > 1e-7 ? normalize(nRaw) : N;

    float3 vRaw = camPos.xyz - IN.worldPos;
    float3 V = length(vRaw) > 1e-7 ? normalize(vRaw) : float3(0.0, 0.0, 1.0);
    float3 L = length(lightDir.xyz) > 1e-7 ? normalize(lightDir.xyz) : float3(0.0, 0.0, 1.0);
    float3 hRaw = V + L;
    float3 H = length(hRaw) > 1e-7 ? normalize(hRaw) : float3(0.0, 1.0, 0.0);

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);

    float metalness = saturate(skinColor.a);
    // Metals tint F0 with the albedo; dielectrics use the reflectance as F0.
    // The old code read metalness only for kD and left F0 purely dielectric.
    float3 F0 = lerp(float3(reflectance, reflectance, reflectance), albedo, metalness);

    float D = D_GGX(NdotH, roughness);
    float Vis = V_SmithCorrelated(NdotV, NdotL, roughness);
    float3 F = F_Schlick(HdotV, F0);

    float3 kD = (1.0 - F) * (1.0 - metalness);
    // Cosine-weighted specular radiance. V already folds in 1/(4*NdotV*NdotL),
    // but the NdotL of the rendering equation was missing, so the lobe survived
    // where the light was behind the surface.
    float3 specular = D * Vis * F * NdotL;

    // ---- Subsurface terms (SFX_SSS; MEDIUM+ per quality.hlsli) ----
    // The #if body is the original SSS math verbatim; the #else documents the
    // cheapest correct non-SSS path (see below).
#if SFX_SSS
    // Wrap diffuse (translucent epidermis). Clamped: 1+wrap divides by zero at -1.
    float wrapFactor = max(bloodColor.w, 0.0);
    float wrappedNdotL = saturate((NdotL + wrapFactor) / (1.0 + wrapFactor));

    // Subsurface tint is strongest where the surface is not directly lit.
    float3 sssLight = albedo * subsurface * saturate(1.0 - NdotL) * float3(bloodColor.rgb);

    // Back translucency: light transmitted through thin skin. The old code
    // multiplied this by NdotL, which is zero exactly when the light is behind
    // the surface - the only configuration this term models - so it never fired.
    float3 hbRaw = -L + N * 0.3;
    float hbLen = length(hbRaw);
    float3 H_back = hbLen > 1e-7 ? hbRaw / hbLen : N;
    float translucency = pow(saturate(dot(V, H_back)), 3.0) * subsurface;
    float3 transColor = float3(bloodColor.rgb) * translucency;
#else
    // SFX_SSS == 0 (SKYGFX_QUALITY < MEDIUM): no SSS-specific math. Cheapest
    // correct path = plain Lambert (no wrap), no subsurface tint and no back
    // translucency, so Lo below is exactly diffuse*NdotL + specular + ambient.
    // bloodColor (c2) and skinProps.z are simply never referenced.
    float wrappedNdotL = NdotL;
    float3 sssLight  = float3(0.0, 0.0, 0.0);
    float3 transColor = float3(0.0, 0.0, 0.0);
#endif

    float3 diffuse = kD * albedo / 3.14159265;
    // ambientMul (c5.w) was documented but never applied.
    float3 ambient = ambientCol.rgb * albedo * 0.3 * max(lightCol.w, 0.0);

    float3 Lo = (diffuse * wrappedNdotL + specular * specIntensity + sssLight + transColor)
              * lightCol.rgb * lightDir.w;
    Lo += ambient;

    Lo = Lo / (Lo + float3(1.0, 1.0, 1.0));

    return float4(saturate(Lo), alpha);
}
