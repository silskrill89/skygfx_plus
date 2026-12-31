// ============================================================================
// grassSwayVS.hlsl - dedicated per-vertex grass sway (VEG-II2)
// ----------------------------------------------------------------------------
// vs_3_0 only. Replaces the rigid per-plant matrix shear of the live grass
// path (PC_GrassRenderer.cpp:498-513 / main.cpp grassRenderCallback) with the
// CE detail-wave model + the CE grass main bend, both from VegBend.hlsl:
//
//   VegCeDetailBend  - four triangle waves, edge motion along normal.xy,
//                      branch motion along z (ModificatorVT.cfi:754-793).
//   VegMainBendGrass - quadratic height weight, free xy translate, no length
//                      preservation (ModificatorVT.cfi:730-731).
//
// The root stays pinned because VegMainBendGrass weights by (z*strength)^2,
// and the strength is further scaled by the painted edge channel R
// (VegDecodeChannelsCE .x) so a root vertex with R = 0 never translates.
//
// INPUT VERTEX (mirrors the wind VS declarations in this directory:
// ps2BuildingWindVS.hlsl / xboxBuildingWindVS.hlsl, minus the day/night pair
// because the grass path binds no day/night constants):
//   POSITION   position      float4
//   NORMAL     normal        float3   (guarded normalize)
//   TEXCOORD0  texcoord      float2   (passed through, no texture transform)
//   COLOR0     color         float4   CE painted channels (VegDecodeChannelsCE)
//                                       .r = edge attenuation / height weight
//                                       .g = per-vertex phase
//                                       .b = authored stiffness (decoded 1-b)
//
// REGISTER CONTRACT - every constant this shader reads:
//   c0-c3    float4x4 combined   WVP. RW always uploads it at
//                                RWD3D9VSCONST_TRANSFORM_OFFSET = 0
//                                (external/d3d9/rpworld.h:128-130).
//   c24-c27  float4x4 worldMat   world matrix. ONLY row 3 is read
//                                (worldMat[3].xyz = per-object origin for
//                                the CE object-phase hash). NOT uploaded by
//                                the grass path today - see wiring below.
//   c28      float4 vegDetail   {freq, leafAmp, branchAmp, speed}
//                                = VegPackDetailParams order
//                                (VegBend.hlsl:97). NOT uploaded today.
//   c41      float4 vegBend     {time, windDir.x, windDir.y, bendStrength}
//                                time is added after the phase chain
//                                (VegBend.hlsl:153-158). NOT uploaded today.
//
// NOT read (deliberately):
//   c4 ambient, c5-c18 lights, c19 matCol, c20 surfProps, c21 windPos,
//   c22 windIntensity, c23 (unused/reserved - the tree-wind extension
//   contract is retired, no VS c23 writer or reader; see
//   pipelinecommon.cpp:1212-1245, c23 note at :1224-1234),
//   c29-c35, c36 eyePos, c37 envXform,
//   c38-c40 envmat. The building wind VS owns c21/c22; reading them here
//   would make the grass path depend on uploads that only the building
//   callback performs today.
//   NO sampler register: a vs_3_0 shader cannot sample.
//
// C++ WIRING NEEDED (reported only - no C++ is edited by this lane):
//   resources/resource.h :
//     #define IDR_GRASSSWAYVS <next free id>       // 100-109 is Grass+Utility
//   resources/Resource.rc :
//     IDR_GRASSSWAYVS RCDATA "cso/grassSwayVS.cso"
//   main.cpp CPlantMgr_Initialise (next to the IDR_GRASSPS block at :1444):
//     HRSRC res = FindResource(dllModule, MAKEINTRESOURCE(IDR_GRASSSWAYVS), RT_RCDATA);
//     RwUInt32 *code = (RwUInt32*)LoadResource(dllModule, res);
//     RwD3D9CreateVertexShader(code, &grassSwayVS);
//     FreeResource(code);
//   main.cpp grassRenderCallback, before RxPipelineExecute:
//     gpCurrentVertexShaderForDefaultCallbacks = grassSwayVS;  // asm hook reads it
//     float worldMat[16]; pipeGetWorldMatrix(worldMat);
//     RwD3D9SetVertexShaderConstant(24, worldMat, 4);           // c24-c27
//     float detail[4] = {freq, leafAmp, branchAmp, speed};
//     RwD3D9SetVertexShaderConstant(28, detail, 1);             // c28
//     float bend[4] = {time, windDirX, windDirY, bendStrength};
//     RwD3D9SetVertexShaderConstant(41, bend, 1);               // c41
//     ... draw ... gpCurrentVertexShaderForDefaultCallbacks = NULL;
//   c0-c3 come from RW's transform setup. If the callback ever runs outside
//   that path, upload the composed WVP explicitly (buildingPipe.cpp:2434).
//
// ASSET CAVEAT: the sway weights are only meaningful if the plant geometry
// carries authored CE-style vertex colours (R edge/height, G phase, B
// stiffness). If the 8 plant atomics only carry baked lighting in COLOR0 the
// bend still runs but is phase-driven by lighting; keep it behind an INI gate
// until the vertex data is verified.
// ============================================================================

#include "../include/VegBend.hlsl"

// ---- constants (see register contract above) ------------------------------
float4x4	combined	: register(c0);     // c0-c3 WVP
float4x4	worldMat	: register(c24);    // c24-c27, row 3 = object origin
float4		vegDetail	: register(c28);    // {freq, leafAmp, branchAmp, speed}
float4		vegBend		: register(c41);    // {time, windDir.x, windDir.y, strength}

struct VS_INPUT
{
	float4 Position		: POSITION;
	float3 Normal		: NORMAL;
	float2 TexCoord		: TEXCOORD0;
	float4 Color		: COLOR0;		// CE painted channels
};

struct VS_OUTPUT
{
	float4 Position		: POSITION;
	float2 Texcoord0	: TEXCOORD0;
	float4 Color		: COLOR0;
};

VS_OUTPUT main(in VS_INPUT IN)
{
	VS_OUTPUT OUT;

	// Zero-length guard: a degenerate normal would make normalize() NaN and
	// NaN propagates as black in SM3.0.
	float nLen = length(IN.Normal);
	float3 n = (nLen > 1e-6) ? (IN.Normal / nLen) : float3(0.0, 0.0, 1.0);

	// CE painted-channel decode: (edgeAtten, phase, branchAtten, 0).
	float4 channels = VegDecodeChannelsCE(IN.Color.rgb);

	// Per-object phase: the instance origin is the world matrix translation.
	// VegCePhases hashes it as 2*dot(origin, 1) (VegBend.hlsl:153-158).
	float3 objPos = worldMat[3].xyz;

	// Detail layer: phase from COLOR0.g, waves are sin-free triangles.
	float3 p = VegCeDetailBend(IN.Position.xyz, n, channels, vegDetail,
	                          vegBend.x, objPos);

	// Main layer: tip translate, root pinned by z^2. R (channels.x) is both
	// the edge attenuation and the height-ish weight, so the root cannot move.
	p = VegMainBendGrass(p, vegBend.yz, vegBend.w * channels.x);

	OUT.Position = mul(float4(p, 1.0), combined);
	OUT.Texcoord0 = IN.TexCoord;
	OUT.Color = IN.Color;

	return OUT;
}
