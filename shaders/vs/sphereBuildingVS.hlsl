float4x4	combined	: register(c0);
float3		ambient		: register(c4);
float4		matCol		: register(c19);
float3		surfProps	: register(c20);

float4		shaderParams	: register(c29);
float4		dayparam	: register(c30);
float4		nightparam	: register(c31);
float4x4	texmat		: register(c32);
float3x3	envmat		: register(c38);

float3		campos		: register(c44);
//float2		fogdist		: register(c45);

#define colorScale (shaderParams.x)
#define surfAmb (surfProps.x)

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
	float3 WorldPos		: TEXCOORD1;
	float4 Color		: COLOR0;
//	float Fog		: COLOR1;
};

VS_OUTPUT main(in VS_INPUT IN)
{
	VS_OUTPUT OUT;

	// Sphere map
	// 'combined' is world matrix
	float4 WorldPos = mul(IN.Position, combined);
	OUT.WorldPos = WorldPos;
	float3 ReflVector = WorldPos.xyz - campos;
	float3 ReflPos = ReflVector * rsqrt(max(dot(ReflVector, ReflVector), 1e-7));
	float2 reflXY = ReflPos.xy;
	ReflPos.xy = reflXY * rsqrt(max(dot(reflXY, reflXY), 1e-7)) * (ReflPos.z * 0.5 + 0.5);
	OUT.Position = float4(ReflPos.xy, length(ReflVector)*0.002, 1.0);
	// Done in Pixel shader now
//	OUT.Fog = clamp((fogdist.x - length(ReflVector)) / fogdist.y, 0.0, 1.0);

	OUT.Texcoord0 = mul(texmat, float4(IN.TexCoord, 0.0, 1.0)).xy;

	// HEADROOM BLEND (gap G2, yellow-decals-teals-recon.md §3 row 9): the old
	// body `OUT.Color = Day*dayparam + Night*nightparam; += ambient*surfAmb;
	// *= matCol` had NO saturate and NO headroom treatment - the additive
	// ambient stacked on a full baked prelight and the over-1 result clipped
	// flat in the 8-bit reflection RT (20 vsLum=1.0000 sphere lines, incl.
	// night dn=(0,1)), the same defect shape fix B removed from buildingPBRVS.
	// This is the SAME harmonic bound (fixB-yellow-dayclip.md §2.1):
	//     addUsed = min(add, (1-pre)^2 / max(add, 1e-7))
	// structure note (differs from buildingPBRVS, equivalent bound applied to
	// the terms this VS actually has): the sphere/RT pipe has no live 7-light
	// sum and no surfDiff scale - its ONLY additive term is ambient*surfAmb -
	// and its prelight is not surfDiff-scaled either (the raw day/night blend,
	// exactly as before). Per channel: while ambient FITS the headroom
	// (add <= 1-pre) min() picks add itself -> non-clipped faces are
	// bit-identical to the old unclamped sum; once it would overflow, the
	// headroom compresses the excess (head*head/add < head) so pre+addUsed
	// can never reach 1.0 - over-lit reflection content keeps its ratio
	// instead of clamping to the white/yellow plate. The pre-saturate only
	// matters for prelight outside [0,1], where the old path was clamped to
	// the same 1.0 by the COLOR interpolator anyway. SM3.0 ops only
	// (min/max/mul/saturate), no new registers. Alpha path unchanged:
	// saturate(Day.a*dayparam + Night.a*nightparam) * matCol.a - the same
	// value the old unclamped write carried for any prelight.a in [0,1].
	float4 prelight = IN.DayColor*dayparam + IN.NightColor*nightparam;
	// F-Y1 PRELIGHT CEILING 0.90 - env-capture parity with buildingPBRVS:131
	// (final-fixes-approval.md 5c row Y-C): same degenerate class, same fix -
	// a full-1.0 prelight left head == 0, so the law below returned addUsed
	// == 0 and the sphere RT clipped the vertex to a flat white reflection
	// plate. head >= 0.10 keeps the gradient alive; min(s, 0.90) returns s
	// itself for every s <= 0.90, so sub-ceiling prelight is bit-identical
	// (all normal assets). SM3.0 ops only, no new registers.
	float3 pre = min(saturate(prelight.xyz), 0.90);
	float3 add = ambient * surfAmb;
	float3 head = 1.0 - pre;	// per-channel headroom left by the prelight
	float3 addUsed = min(add, head * head / max(add, 1e-7));	// add==0 -> rcp(large) -> min picks add
	OUT.Color = float4(saturate(pre + addUsed), saturate(prelight.w)) * matCol;

	return OUT;
}
