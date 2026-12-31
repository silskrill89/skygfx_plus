// Legacy Env vehicle vertex shader (vs_3_0).
// Constants are uploaded by CCustomCarEnvMapPipeline__CustomPipeRenderCB_Env
// (src/render/vehiclePipe.cpp):
//   c0 combined, c4 ambient, c5.. directCol, c12.. directDir, c19 matCol,
//   c20 surfProps, c21 fxParams, c30 world, c34 eye

float4x4	combined	: register(c0);
float3		ambient		: register(c4);
float3		directCol[7]	: register(c5);
float3		directDir[7]	: register(c12);
float4		matCol		: register(c19);
float4		surfProps	: register(c20);
float4		fxParams	: register(c21);

// Only the first three columns of `world` are read (the w row is discarded
// with WorldPos.xyz), so c33 is uploaded but unused.
float4x4	world		: register(c30);
float3		eye		: register(c34);

#define fresnel		(fxParams.x)
#define shininess	(fxParams.w)

#define surfAmb		(surfProps.x)
#define surfDiff	(surfProps.y)
#define surfPrelight	(surfProps.w)

struct VS_INPUT {
	float4 Position	: POSITION;
	float3 Normal	: NORMAL;
	float4 Color	: COLOR;
	float2 Texcoord0: TEXCOORD0;
};

// Outputs are exactly what envCarPS reads: TEXCOORD0-2, COLOR0, COLOR1.
struct VS_OUTPUT {
	float4 Position		: POSITION;
	float2 Texcoord0	: TEXCOORD0;
	float3 WorldNormal	: TEXCOORD1;
	float3 WorldPos		: TEXCOORD2;
	float4 Color		: COLOR0;
	float4 EnvColor		: COLOR1;
};

VS_OUTPUT
main(VS_INPUT IN)
{
	VS_OUTPUT OUT;
	OUT.Position = mul(IN.Position, combined);
	OUT.Texcoord0 = IN.Texcoord0;

	OUT.Color = float4(IN.Color.rgb * surfPrelight, 1.0);
	OUT.Color.xyz += ambient * surfAmb;
	for (int i = 0; i < 7; i++) {
		float l = max(0.0, dot(IN.Normal, -directDir[i]));
		OUT.Color.xyz += l * directCol[i] * surfDiff;
	}
	OUT.Color = saturate(OUT.Color) * matCol;

	float4 worldPos = mul(IN.Position, world);
	// Zero-length guards: SM3.0 propagates NaN as black.
	float3 worldNormal = mul(IN.Normal, (float3x3)world);
	worldNormal /= max(length(worldNormal), 1e-7);
	float3 viewDelta = worldPos.xyz - eye;
	float3 ViewVector = viewDelta / max(length(viewDelta), 1e-7);
	OUT.WorldPos = worldPos.xyz;
	OUT.WorldNormal = worldNormal;

	// Reflection intensity (grazing rim): b = 1 - NdotV, b^5 keeps the
	// multiply chain (pow() is not bit-identical across drivers).
	float b = 1.0 - saturate(dot(-ViewVector, worldNormal));
	OUT.EnvColor = lerp(1.0f, b * b * b * b * b, fresnel) * shininess;

	return OUT;
}
