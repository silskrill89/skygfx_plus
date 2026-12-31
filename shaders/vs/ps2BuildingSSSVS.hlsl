// ps2BuildingSSSVS.hlsl - Building VS with SSS output
// Extends ps2BuildingVS with world position for SSS normal reconstruction
// materialType and sssIntensity passed via shaderParams.yzw (c29.yzw)
//
// QUALITY TIERS (quality.hlsli, SKYGFX_QUALITY):
//   SFX_SSS (MEDIUM+)  the SSS vertex outputs (TEXCOORD1 world position +
//                      TEXCOORD2 view direction) and their work.
//   LOW                plain ps2BuildingVS interface: position, UV and colour
//                      only. The paired PS must be compiled at the same tier
//                      because the vertex output signature changes.
// The register layout (c0/c4/c19/c20/c29-c32) is declared once and never
// renumbered: a tier only stops writing the outputs its work would feed.

#include "../include/quality.hlsli"	// SFX_SSS (SKYGFX_QUALITY tier)

float4x4	combined	: register(c0);
float3		ambient		: register(c4);
float4		matCol		: register(c19);
float3		surfProps	: register(c20);

float4		shaderParams	: register(c29);
#define colorScale (shaderParams.x)
#define surfAmb (surfProps.x)
#define sssMatType (shaderParams.y)		// 0=none, 1=skin, 2=cloth, 3=vegetation
#define sssIntensity (shaderParams.z)	// 0..1 global SSS intensity
#define sssVertMask (shaderParams.w)	// vertex alpha override for SSS

float4		dayparam	: register(c30);
float4		nightparam	: register(c31);
float4x4	texmat		: register(c32);

struct VS_INPUT
{
	float4 Position		: POSITION;
	float2 TexCoord		: TEXCOORD0;
	float4 NightColor	: COLOR0;
	float4 DayColor		: COLOR1;
};

struct VS_OUTPUT {
	float4 Position		: POSITION;
	float2 Texcoord0	: TEXCOORD0;
	float4 Color		: COLOR0;
#if SFX_SSS
	float3 WorldPos		: TEXCOORD1;	// world position for normal reconstruction
	float3 ViewDir		: TEXCOORD2;	// view direction for E·L SSS
#endif
};

VS_OUTPUT main(in VS_INPUT IN)
{
	VS_OUTPUT OUT;

	OUT.Position = mul(IN.Position, combined);
	OUT.Texcoord0 = mul(texmat, float4(IN.TexCoord, 0.0, 1.0)).xy;

	OUT.Color = IN.DayColor*dayparam + IN.NightColor*nightparam;
	// c29.x is 1.0 or 255/128 today (ps2ModulateBuilding), never 0 - but a
	// stale/zero register would make rcp(0) = inf and inf*0 = NaN (black in
	// SM3.0). max() keeps the exact division for every real value.
	OUT.Color *= matCol / max(colorScale, 1e-7);
	OUT.Color.rgb += ambient*surfAmb;

#if SFX_SSS
	// World position from the combined matrix (inverse viewproj not available,
	// so we approximate from the input position and the combined matrix)
	OUT.WorldPos = IN.Position.xyz;

	// View direction placeholder (will be interpolated; PS corrects it)
	OUT.ViewDir = float3(0, 0, 1);
#else
	// SFX_SSS == 0 (SKYGFX_QUALITY < MEDIUM): no SSS outputs, so the struct has
	// no TEXCOORD1/2 and there is no vertex work to do for them. This is the
	// plain ps2BuildingVS interface at zero extra cost.
#endif

	return OUT;
}
