// DepthPrepass.hlsl - quarter-res depth-only geometry prepass (ps_3_0)
// Compiled via /E main -> DepthPrepass.cso (embedded as IDR_DEPTHPREPASSPS).
//
// The INTZ depth hook was removed (2026-12-20, user decision): this is the
// SSAO depth source that replaces it. The PBR building callback draws each
// mesh once more with buildingPBRVS and its already-uploaded WVP (VS c0-c3)
// still bound plus this PS, into depthPrepass.cpp's own quarter-res R32F
// colour RT (A8R8G8B8 fallback) guarded by a non-MSAA D24S8 depth-stencil.
// No game depth-stencil is read or substituted.
//
// Depth source: vPos IS a ps_3_0 input, but ONLY .xy (pixel coordinates).
// Its .z/.w (window depth / 1/w) are rejected by fxc for ps_3_0:
//   error X5631: z or w components of vPos register are not available in
//   this shader version, and cannot be dcl'd.
// (Verified 2026-12-23 with fxc 9.29.952.3111; matches the project reference
// docs/SM3.0 D3D9 Limits and Restrictions.md: "vPos (ps_3_0): pixel
// coordinates in x,y; z,w undefined".) So window depth cannot come from VPOS
// and is reconstructed from buildingPBRVS's TEXCOORD2 = world position:
//   d       = dot(worldPos - eyePos, camAt)      (view-space distance)
//   z_ndc   = A + B / d                          (D3D projection)
//   A = far/(far-near), B = -near*far/(far-near)  (== SSAO's projInfo.w/.z)
// The viewport is [0,1] (MinZ 0, MaxZ 1), so window z == z_ndc exactly - the
// value vPos.z would carry. depthPrepass.cpp uploads {A,B}, eyePos and camAt
// to c220-c222 (registers no shader in the project reads) and restores them
// after the prepass draw. The result is the same window z SSAO's GetViewPos
// reconstructs view space from - identical to what it read from INTZ before.

// Window depth straight from the rasteriser needs vPos.z, which ps_3_0 cannot
// compile (X5631 above). This switch keeps that dead end explicit instead of
// folklore: 0 = worldPos + projAB reconstruction (ps_3_0-safe, default);
// 1 = vPos.z (ps_4_0+ only - does NOT compile as ps_3_0, by design).
#define DEPTHPREPASS_DEPTH_FROM_VPOS 0

uniform float4 projAB  : register(c220);	// x = A, y = B
uniform float4 eyePos  : register(c221);	// xyz = camera position
uniform float4 camAt   : register(c222);	// xyz = camera forward (unit)
// Alpha-cutout support (power lines/fences/foliage cards). When x > 0.5 the
// prepass discards transparent texels so they do NOT become solid occluders in
// the quarter-res SSAO depth (which produced blocky grey halos/thickened wires).
// y = alpha ref (GTA-style cutout, ~0.5). Default (0,0,0,0) = disabled, so solid
// meshes remain bit-identical to the original depth-only path.
uniform float4 alphaParams : register(c223);	// x = enable, y = ref

sampler2D tex0 : register(s0);

struct PS_INPUT
{
#if DEPTHPREPASS_DEPTH_FROM_VPOS
    float4 vPos : VPOS;	// ps_4_0+ only; .z/.w are X5631 under ps_3_0
#else
    float3 worldPos : TEXCOORD2;	// buildingPBRVS output
#endif
    float2 uv : TEXCOORD0;		// buildingPBRVS output (for alpha cutout)
};

float4 main(PS_INPUT IN) : COLOR
{
#if DEPTHPREPASS_DEPTH_FROM_VPOS
    // Exact rasteriser window depth, projection-independent. Not compilable
    // under ps_3_0 (vPos.z is X5631); kept for a future ps_4_0+ path.
    float z = saturate(IN.vPos.z);
    if(alphaParams.x > 0.5)
        clip(tex2D(tex0, IN.uv).a - alphaParams.y);
    return float4(z, z, z, 1.0);
#else
    // Alpha cutout first: discard transparent texels before depth math so
    // cutout quads (telewires/fences/foliage) do not write solid depth.
    // Guarded by alphaParams.x so the solid path never samples s0 and stays
    // bit-identical (no texture bind / sampler dependency).
    if(alphaParams.x > 0.5)
        clip(tex2D(tex0, IN.uv).a - alphaParams.y);

    float3 v = IN.worldPos - eyePos.xyz;
    float d = dot(v, camAt.xyz);
    // Behind the eye / degenerate: far plane. SSAO treats >= 1.0 as sky and
    // fails open to white (no occlusion).
    float z = (d > 1e-4) ? (projAB.x + projAB.y / d) : 1.0;
    z = saturate(z);
    // .r carries the depth on both RT formats (R32F: full float precision;
    // A8R8G8B8: the 8-bit red channel).
    return float4(z, z, z, 1.0);
#endif
}
