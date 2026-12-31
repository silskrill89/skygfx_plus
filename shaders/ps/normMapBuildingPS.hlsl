// normMapBuildingPS.hlsl - Normal-mapped building lighting (ps_3_0)
// Compiled via /E main -> normMapBuildingPS.cso
// NOT loaded at runtime: IDR_NORMMAPBUILDINGPS is commented out in
// resources/Resource.rc (line 115) and no C++ code calls makePS on it. Kept as
// the reference twin of main_normMapBuilding in buildingPipePS.hlsl.
uniform sampler2D tex0_normmap : register(s0);
uniform sampler2D tex1_normmap : register(s1);

uniform float4 colorscale_nm : register(c0);
uniform float4 nmParams      : register(c1);
uniform float3 ambient_nm    : register(c4);
// 7-light contract (src/render/buildingPipe.cpp): REG_directCol = 5 ->
// PS c5-c11, REG_directDir = 12 -> PS c12-c18. Slot 0 is the sun; slots 1..6
// are the extra directionals and the uploader zeroes them when unused. The
// bound is shared by the declarations and the loop so they cannot drift.
#define NM_DIRECT_LIGHTS 7
uniform float3 directCol_nm[NM_DIRECT_LIGHTS] : register(c5);
uniform float3 directDir_nm[NM_DIRECT_LIGHTS] : register(c12);
uniform float4 matCol_nm     : register(c19);
uniform float4 surfProps_nm  : register(c20);

#define surfAmb_nm   (surfProps_nm.x)
#define surfDiff_nm  (surfProps_nm.z)
#define intensity    (nmParams.x)
#define debugMode    (nmParams.y)

// One slot of the 7-light contract. lightDir is the light frame's "at" axis
// (world space; unit length because the frame LTM is orthonormal), so
// -lightDir points at the light.
float3 DoDirLightNm(float3 lightCol, float3 lightDir, float3 N)
{
    // Guard every slot: the unused extras are zeroed by the uploader, so a
    // zero-length direction must contribute nothing, and a NaN direction
    // must not poison the sum (NaN renders black in SM3.0). NaN > 1e-7 is
    // false, so the ternary rejects it too.
    float llen = length(lightDir);
    float3 L = llen > 1e-7 ? -lightDir / llen : float3(0.0, 0.0, 0.0);
    float l = max(0.0, dot(N, L));
    return l * lightCol;
}

struct PS_INPUT_SIMPLE {
    float3 texcoord0 : TEXCOORD0;
    float4 color     : COLOR0;
};

float4 main(PS_INPUT_SIMPLE IN) : COLOR
{
    float4 baseColor = tex2D(tex0_normmap, IN.texcoord0) * IN.color * colorscale_nm.x;

    if(intensity <= 0.0)
        return baseColor;

    // TANGENT-SPACE CAVEAT: tex1_normmap is a tangent-space normal map, but
    // this pass has no TBN - PS_INPUT_SIMPLE carries only uv and vertex
    // colour, so there is no interpolated tangent/bitangent to rotate the
    // sample into world space. The sampled (x, y, z) is used AS IF it were
    // already a world-space normal (implicit identity TBN: tangent = world X,
    // bitangent = world Y, normal = world Z). That is exact only when the
    // mesh's tangent frame matches the world axes; on rotated geometry the
    // light dots below are off by the rotation between the two frames.
    // x is the map's alpha (w) and y its green channel; z is reconstructed
    // from x/y under a unit-length assumption (the blue channel is unused).
    float3 normal;
    normal.xy = tex2D(tex1_normmap, IN.texcoord0).wy * 2.0 - 1.0;
    normal.z = sqrt(saturate(1.0 - normal.x * normal.x - normal.y * normal.y));

    // Guard normalize(): a zero-length normal = NaN in SM3.0. The
    // sqrt(saturate) z makes the vector non-zero today, but the guard keeps the
    // shader safe if the sampling above is ever changed.
    float nlen = length(normal);
    float3 N = nlen > 1e-7 ? normal / nlen : float3(0.0, 0.0, 1.0);

    float3 lighting = ambient_nm * surfAmb_nm;
    // Direct lights dot against the sampled normal, not the texture coordinate.
    // The old loop fed N = normalize(IN.texcoord0) - a UV, not a normal - so
    // the 7-light sum was unrelated to the surface orientation.
    for(int i = 0; i < NM_DIRECT_LIGHTS; i++)
        lighting += DoDirLightNm(directCol_nm[i], directDir_nm[i], N);

    float nmDiffuse = saturate(dot(N, normalize(float3(0.3, -0.5, 0.8))));
    lighting += nmDiffuse * surfDiff_nm * 0.3;

    baseColor.rgb *= lerp(1.0, lighting, intensity);

    // Debug view shows the SAME guarded vector the lighting used (N), not
    // the pre-guard sample, so the visualisation matches the shading.
    if(debugMode >= 1.0 && debugMode < 2.0)
        return float4(N * 0.5 + 0.5, 1.0);
    if(debugMode >= 2.0)
        return float4(lighting.x, lighting.y, lighting.z, 1.0);

    return baseColor;
}
