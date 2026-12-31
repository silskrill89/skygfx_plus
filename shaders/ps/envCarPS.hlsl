// Legacy Env vehicle pixel shader (ps_3_0).
// Constants are uploaded by CCustomCarEnvMapPipeline__CustomPipeRenderCB_Env
// (src/render/vehiclePipe.cpp):
//   c0 surfProps {ambient, diffuse, specular, prelight}
//   c1 fxParams  {fresnel, power, lightmult, shininess}
//   c2 eye
//   c5 directCol, c6.. lightCol, c12 directDir, c13.. lightDir

uniform sampler2D tex0 : register(s0);	// diffuse
uniform sampler2D tex1 : register(s1);	// reflection
uniform sampler2D tex2 : register(s2);	// reflection mask

float4		surfProps	: register(c0);
float4		fxParams	: register(c1);
float3		eye		: register(c2);

float4		directCol	: register(c5);
// Legacy 5-light cap (PS2-era loop bound). The callback uploads a 6th slot
// (c11/c18); this shader never reads it, so the array is sized to the loop.
float4		lightCol[5]	: register(c6);
float3		directDir	: register(c12);
float3		lightDir[5]	: register(c13);

#define power		(fxParams.y)
#define lightmult	(fxParams.z)
#define surfSpec	(surfProps.z)

struct PS_INPUT
{
	float2 texcoord0	: TEXCOORD0;
	float3 WorldNormal	: TEXCOORD1;
	float3 WorldPos		: TEXCOORD2;
	float4 color		: COLOR0;
	float4 envColor		: COLOR1;
};

// Base is clamped to >= 0: pow() of a negative base is undefined in SM3.0
// (NaN -> black).
float
specTerm(float3 reflVec, float3 light, float pwr)
{
	return pow(max(dot(reflVec, light), 0.0), pwr);
}

float4
main(PS_INPUT IN) : COLOR
{
	// Zero-length guards: SM3.0 propagates NaN as black.
	float3 viewDelta = IN.WorldPos - eye;
	float3 ViewVector = viewDelta / max(length(viewDelta), 1e-7);
	float3 worldNormal = IN.WorldNormal / max(length(IN.WorldNormal), 1e-7);
	// Reflect the view ray about the normal, renormalised for FP drift.
	float3 reflDelta = ViewVector - 2.0*dot(ViewVector, worldNormal)*worldNormal;
	float3 ReflVector = reflDelta / max(length(reflDelta), 1e-7);

	float4 spec = directCol*specTerm(ReflVector, -directDir, power);
	for(int i = 0; i < 5; i++)
		spec += lightCol[i]*specTerm(ReflVector, -lightDir[i], power*2) * 0.8;
	spec *= surfSpec;

	float4 diff = tex2D(tex0, IN.texcoord0);
	float4 mask = tex2D(tex2, ReflVector.xy*0.5 + 0.5);
	float2 envXY = ReflVector.xy;
	float2 ReflPos = (envXY / max(length(envXY), 1e-7)) * (ReflVector.z*0.5 + 0.5);
	ReflPos = ReflPos*float2(0.5, -0.5) + float2(0.5, 0.5);
	float4 env = tex2D(tex1, ReflPos)*lightmult*2;

	float4 diffpass = diff*IN.color;
	float4 envpass = env*mask;
	float4 outColor = lerp(diffpass, envpass, IN.envColor) + spec;
	outColor.a = diffpass.a;
	return outColor;
}
