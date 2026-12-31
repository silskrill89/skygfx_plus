#include "../include/VegBend.hlsl"

float4x4	combined	: register(c0);
float3		ambient		: register(c4);
float4		matCol		: register(c19);
float3		surfProps	: register(c20);
float2		windPos		: register(c21);
float		windIntensity : register(c22);
// Sway is direction-agnostic: this VS only receives c21 (wind phase) and c22
// (intensity). No wind-direction constant is bound; c21.zw would be the slot.

float4		shaderParams	: register(c29);
float4		dayparam	: register(c30);
float4		nightparam	: register(c31);
float4x4	texmat		: register(c32);
float4		fxParams	: register(c36);
float4		envXform	: register(c37);
float3x3	envmat		: register(c38);

#define surfAmb (surfProps.x)
#define surfDiff (surfProps.z)
#define shininess (fxParams.x)
#define lightmult (fxParams.y)

// ---------------------------------------------------------------------------
// Wind displacement noise - sine-free.
// Same lattice as the historical wind noise (57.0-strided integer grid +
// smoothstep interpolation, corner offsets 0/1/57/58), but the
// frac(sin(n)*43758.5453) white hash is replaced by the CE TriangleWave
// (ModificatorVT.cfi:656-659): abs(frac(x+0.5)*2-1).
//   stage 1: bounded Weyl wrap - windPos is unbounded, this keeps the input
//            to the triangle small and preserves float precision;
//   stage 2: triangle at the old hash frequency -> uniform [0,1], white-ish.
// The four corner hashes are one float4 op sequence (no sincos).
// VS-safe: pure ALU, no sampler, no derivatives. (A vertex shader cannot
// sample the s9 noise tile - never include Noise.hlsl here.)
// ---------------------------------------------------------------------------
float4 WindHash4(float4 n)
{
	n = frac(n * 0.61803399);
	return abs(frac(n * 43758.5453 + 0.5) * 2.0 - 1.0);
}

float WindValueNoise(float2 x, float4 corner)
{
	float2 p = floor(x);
	float2 f = frac(x);

	f = f * f * (3.0 - 2.0 * f);
	float n = p.x + p.y * 57.0;

	float4 h = WindHash4(n + corner);
	return lerp(lerp(h.x, h.y, f.x), lerp(h.z, h.w, f.x), f.y);
}

struct VS_INPUT
{
	float4 Position		: POSITION;
	float3 Normal		: NORMAL;
	float2 TexCoord		: TEXCOORD0;
	float4 NightColor	: COLOR0;
	float4 DayColor		: COLOR1;
};

struct VS_OUTPUT {
	float4 Position		: POSITION;
	float2 Texcoord0	: TEXCOORD0;
	float2 Texcoord1	: TEXCOORD1;
	float4 Color		: COLOR0;
	float4 Envcolor		: COLOR1;
};

VS_OUTPUT main(in VS_INPUT IN)
{
	VS_OUTPUT OUT;

	float4 dayColor = IN.DayColor;
	float intensityMask = (-dayColor.a + 1.0f);
	dayColor.a = IN.NightColor.a; // day vertex alpha is used for wind mask, so consider as night vertex alpha

	float4 PositionEdited = IN.Position;

	// ------------------------------------------------------------------
	// Pivot-correct bend (VegBend.hlsl). Replaces the former uniform
	// translation (x/y += dist, z += 0.3*dist), which slid trunk vertices
	// sideways. The wind noise below is kept sin-free and now drives the
	// wave phase instead of a raw offset.
	//
	// Constants: ONLY the existing c21 (windPos: global phase + object pos)
	// and c22 (windIntensity: 2 + 1.5*Wind). No pivot constant is bound, so
	// the pivot is the object base (z = 0) - SA trees are authored
	// base-at-origin (motion_fx.cpp), which is exactly the CE tree layout
	// (VegMainBendLengthPreserving weights by z^2 and preserves |p|).
	// ------------------------------------------------------------------
	float2 windUV = windPos + PositionEdited.xy;
	float windNoise = WindValueNoise(windUV, float4(0.0, 1.0, 57.0, 58.0)) - 0.5;

	// Painted channels: shipped RAGE ("Erik") packing first; CE convention
	// when every RAGE channel is zero (asset without the packing).
	float4 channels = VegDecodeChannelsRAGE(IN.DayColor);
	float4 ceChannels = VegDecodeChannelsCE(IN.DayColor.rgb);
	channels = (dot(channels, float4(1.0, 1.0, 1.0, 1.0)) < 1e-4) ? ceChannels : channels;

	// Sin-free wave stack: four triangle detail waves + one smoothed
	// triangle gust. windPos is already time-integrated, so it is the time.
	float4 waves = VegDetailWaves(windPos + windNoise, 1.0, 1.0);
	float2 waveSums = VegWaveSums(waves);              // both in [0,2]
	float gust = VegSmoothedTriangleWave((windPos.x + windPos.y) * 0.025);

	// Bend direction in object xy, normalized with a zero-length guard.
	float2 windDir = float2(gust, waveSums.x - 1.0);
	float dirLen = length(windDir);
	windDir = dirLen > 1e-6 ? windDir / dirLen : float2(1.0, 0.0);

	// Detail layer: micro-motion along the model normal xy (guarded
	// normalize - a degenerate normal would NaN the whole vertex).
	float nLen = length(IN.Normal);
	float3 n = nLen > 1e-6 ? IN.Normal / nLen : float3(0.0, 1.0, 0.0);
	float leafAmp   = 0.02 * windIntensity * intensityMask;
	float branchAmp = 0.01 * windIntensity * intensityMask;
	float4 detailParams = VegPackDetailParams(1.0, leafAmp, branchAmp, 1.0);
	PositionEdited.xyz = VegCeDetailBend(PositionEdited.xyz, n,
	                                    channels, detailParams,
	                                    windPos.x + windPos.y,
	                                    float3(0.0, 0.0, 0.0));

	// Main layer: length-preserving bend about the base. z^2 keeps the
	// trunk planted while the canopy curves.
	PositionEdited.xyz = VegMainBendLengthPreserving(PositionEdited.xyz, windDir,
	                                                0.05 * windIntensity * intensityMask);

	OUT.Position = mul(PositionEdited, combined);

	OUT.Texcoord0 = mul(texmat, float4(IN.TexCoord, 0.0, 1.0)).xy;
	OUT.Texcoord1 = mul(envmat, IN.Normal).xy * envXform.zw;

	float4 prelight = dayColor * dayparam + IN.NightColor * nightparam;
	OUT.Color = (prelight * surfDiff + float4(ambient, 0.0) * surfAmb) * matCol;

	OUT.Envcolor = float4(1.0, 1.0, 1.0, 0.0) * shininess * lightmult;

	return OUT;
}
