// microfacet.hlsli - Microfacet BRDF terms, Fresnel and roughness helpers.
// Split out of PBR_Common.hlsl (umbrella includes this first: F_Schlick is a
// dependency of ComputeSunContribution in env.hlsli).

#ifndef MICROFACET_HLSLI_INCLUDED
#define MICROFACET_HLSLI_INCLUDED

// ---- Fresnel (Schlick) ----
float3 F_Schlick(float cosTheta, float3 F0)
{
    // saturate: cosTheta can exceed 1 by FP error, and pow() of a negative
    // base is undefined -> NaN -> black in SM3.0.
    float fresnel = pow(saturate(1.0 - cosTheta), 5.0);
    return F0 + (1.0 - F0) * fresnel;
}

float SchlickFresnelScalar(float cosTheta, float f0)
{
    return f0 + (1.0 - f0) * pow(saturate(1.0 - cosTheta), 5.0);
}

// ---- GGX Normal Distribution ----
float D_GGX(float NdotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    d = max(d, 1e-7);
    return a2 / (3.14159265 * d * d);
}

// ---- Smith Correlated Visibility ----
float V_SmithCorrelated(float NdotV, float NdotL, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float GGXL = NdotL * NdotL * (1.0 - a2) + a2;
    float GGXV = NdotV * NdotV * (1.0 - a2) + a2;
    // Filament visibility: V = G2 / (4 * NdotV * NdotL). The NdotL/NdotV
    // weights below are what reduce the 4 in the denominator to 2, so
    // dropping them makes every GGX lobe 2x hot face-on.
    return 0.5 / (NdotL * sqrt(GGXV) + NdotV * sqrt(GGXL) + 1e-5);
}

// ---- CryEngine-Quality PBR Utilities ----

// Schlick Fresnel using LdotH (energy-conserving for specular BRDF).
// F90 micro-occlusion: reduces grazing boost for dark dielectrics.
float3 F_SchlickLH(float LdotH, float3 F0)
{
    float f90 = saturate(dot(F0, float3(0.333, 0.333, 0.333)) / 0.02);
    return lerp(F0, f90, pow(1.0 - saturate(LdotH), 5.0));
}

// Perceptual roughness to linear roughness (CryEngine: alpha = (1-smoothness)^2)
float SmoothnessToRoughness(float smoothness)
{
    float s = 1.0 - smoothness;
    return s * s;
}

// Energy conservation: reduce diffuse by specular reflectance luminance
// From CryEngine fragLib.cfi: diffuse *= saturate(1 - GetLuminance(F0))
float EnergyConservation(float3 F0)
{
    return saturate(1.0 - dot(F0, float3(0.299, 0.587, 0.114)));
}

#endif // MICROFACET_HLSLI_INCLUDED
