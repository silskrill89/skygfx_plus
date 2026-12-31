// GTA IV/V Style Vehicle Paint Shader (ps_3_0)
// Inspired by RAGE engine vehicle_common.fxh and CryEngine shadeLib.cfi
// Features: dual specular, Fresnel reflection, paint ramp, clear coat
//
// Constants:
//   c0 = (specularPower, specularIntensity, fresnel, reflectivity)
//   c1 = (specular2Power, specular2Intensity, clearCoatStrength, dirtLevel)
//   c2 = (paintColor.r, paintColor.g, paintColor.b, paintColor.a)
//   c3 = (envColor.r, envColor.g, envColor.b, 0)
//   c4 = (dirtColor.r, dirtColor.g, dirtColor.b, dirtTiling)
//
// Textures:
//   s0 = diffuse texture (car body)
//   s1 = environment map (cubemap or spherical)
//   s2 = specular ramp texture (optional)
//   s3 = dirt texture (optional)

#include "../include/quality.hlsli"	// SKYGFX_QUALITY tier -> SFX_ENV_REFLECTION / SFX_CLEARCOAT

sampler2D diffuseTex    : register(s0);
sampler2D envMapTex     : register(s1); // Using 2D for spherical env map
sampler2D specRampTex   : register(s2);
sampler2D dirtTex       : register(s3);

uniform float4 specParams   : register(c0); // x=power, y=intensity, z=fresnel, w=reflectivity
uniform float4 spec2Params  : register(c1); // x=power2, y=inten2, z=clearCoat, w=dirtLevel
uniform float4 paintColor   : register(c2); // xyz=body color, w=alpha
uniform float4 envColor     : register(c3); // xyz=environment reflection color
uniform float4 dirtParams   : register(c4); // xyz=dirt color, w=tiling

struct PS_INPUT
{
    float2 texCoord : TEXCOORD0;
    float3 normal   : TEXCOORD1;
    float3 viewDir  : TEXCOORD2;
    float3 lightDir : TEXCOORD3;
};

float3 CalculateSpecular(float3 N, float3 V, float3 L, float power, float intensity)
{
    float3 hv = V + L;
    float3 H = hv * rsqrt(max(dot(hv, hv), 1e-7));
    float NdotH = saturate(dot(N, H));
    float spec = pow(NdotH, power) * intensity;
    return float3(spec, spec, spec);
}

float3 CalculateFresnel(float3 F0, float VdotH)
{
    // Schlick Fresnel approximation
    float fresnel = pow(1.0 - saturate(VdotH), 5.0);
    return lerp(F0, float3(1.0, 1.0, 1.0), fresnel);
}

float4 main(PS_INPUT IN) : COLOR
{
    float2 tex = IN.texCoord;
    float3 N = IN.normal * rsqrt(max(dot(IN.normal, IN.normal), 1e-7));
    float3 V = IN.viewDir * rsqrt(max(dot(IN.viewDir, IN.viewDir), 1e-7));
    float3 L = IN.lightDir * rsqrt(max(dot(IN.lightDir, IN.lightDir), 1e-7));
    
    // Sample diffuse texture
    float4 diffuse = tex2D(diffuseTex, tex);
    
    // Apply paint color (body color from vehicle data)
    float3 baseColor = diffuse.rgb * paintColor.rgb;
    
    // Calculate lighting
    float NdotL = saturate(dot(N, L));
    float NdotV = dot(N, V); // unsaturate on purpose: reused by reflect() below
    float3 hv = V + L;
    float3 H = hv * rsqrt(max(dot(hv, hv), 1e-7));
    float VdotH = saturate(dot(V, H));
    
    // === Specular Layer 1: Tight specular (metallic paint) ===
    float specPower = specParams.x;
    float specIntensity = specParams.y;
    float3 specular1 = CalculateSpecular(N, V, L, specPower, specIntensity);
    
    // Fresnel effect (more reflection at grazing angles)
    float fresnel = specParams.z;
    float3 F0 = float3(fresnel, fresnel, fresnel);
    float3 fresnelColor = CalculateFresnel(F0, VdotH);
    specular1 *= fresnelColor;
    
    // === Specular Layer 2: Wide specular (clear coat) ===
    // QUALITY GATE (quality.hlsli SFX_CLEARCOAT, ON only at ULTRA):
    // SFX_CLEARCOAT == 0 skips the second lobe; specular2 stays 0 so the dirt
    // attenuation and the final clearcoat add below are no-ops (the #else).
#if SFX_CLEARCOAT
    float spec2Power = spec2Params.x;
    float spec2Intensity = spec2Params.y;
    float3 specular2 = CalculateSpecular(N, V, L, spec2Power, spec2Intensity);
#else
    // No second lobe below ULTRA: specular2 = 0 is the documented no-op.
    // spec2Params.x/y are not referenced, and specular2 * clearCoatStrength
    // at the final combine compiles away.
    float3 specular2 = float3(0.0, 0.0, 0.0);
#endif
    
    // Clear coat doesn't have Fresnel (it's on top)
    float clearCoatStrength = spec2Params.z;
    // NOTE: clearCoatStrength is applied once, at the final combine below -
    // it used to be multiplied here AND there (i.e. squared).

    // === Environment Reflection ===
    // QUALITY GATE (quality.hlsli SFX_ENV_REFLECTION, ON at MEDIUM+):
    // SFX_ENV_REFLECTION == 0 (LOW) skips the reflVec/spherical-UV lookup, the
    // env sample and the Fresnel*reflectivity scale; envReflection stays 0 so
    // the final composite add is a no-op (the #else).
#if SFX_ENV_REFLECTION
    // reflVec = reflect(-V, N). N and V are already unit length, so this is
    // exactly N * 2*dot(N,V) - V, reusing the dot computed above.
    float3 reflVec = N * (NdotV + NdotV) - V;
    // Convert to spherical (lat-long) UV. Both angle inputs are guarded:
    //  - asin() is only defined on [-1,1]. reflVec is unit length, but float
    //    error can overshoot by ~1e-7 and asin() then returns NaN (black).
    //  - atan2() compiles to atan(x * rcp(z)): at z == 0 the rcp is +inf and
    //    0 * inf is NaN, so keep z off zero while preserving its sign.
    float reflZ = reflVec.z + (reflVec.z < 0.0 ? -1e-6 : 1e-6);
    float2 envUV = float2(atan2(reflVec.x, reflZ),
                         asin(clamp(reflVec.y, -1.0, 1.0)))
                 * float2(0.15915494, 0.31830989) // 1/(2*PI), 1/PI
                 + 0.5;
    float3 envReflection = tex2D(envMapTex, envUV).rgb;

    // Scale reflection by Fresnel and reflectivity
    float reflectivity = specParams.w;
    envReflection *= fresnelColor * reflectivity;
#else
    // No env sample at LOW: envMapTex is not referenced, and the composite
    // below adds nothing (envReflection = 0 is the documented no-op).
    float3 envReflection = float3(0.0, 0.0, 0.0);
#endif
    
    // === Dirt Layer ===
    float dirtLevel = spec2Params.w;
    float3 dirtColor = dirtParams.rgb;
    float dirtTiling = dirtParams.w;
    
    if(dirtLevel > 0.001)
    {
        float2 dirtUV = tex * dirtTiling;
        float3 dirtSample = tex2D(dirtTex, dirtUV).rgb;
        float dirtBlend = dirtSample.r * dirtLevel;
        baseColor = lerp(baseColor, dirtColor * dirtSample, dirtBlend);
        // Dirt reduces specular
        specular1 *= (1.0 - dirtBlend * 0.5);
        specular2 *= (1.0 - dirtBlend * 0.5);
    }
    
    // === Combine all layers ===
    // Ambient term (approximate)
    float3 ambient = baseColor * 0.3;
    
    // Diffuse lighting
    float3 diffuseLight = baseColor * NdotL;
    
    // Final composition
    float3 finalColor = ambient + diffuseLight;
    // Intensities are already baked into specular1/specular2 by
    // CalculateSpecular() - multiplying by specIntensity again squared it.
    finalColor += specular1;
    finalColor += specular2 * clearCoatStrength;
    finalColor += envReflection * envColor.rgb;
    
    // Add specular ramp if available (artistic specular color control)
    // This would be sampled from specRampTex based on NdotL
    
    return float4(finalColor, paintColor.a);
}
