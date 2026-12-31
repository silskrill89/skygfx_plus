float4x4	combined	: register(c0);
float3		ambient		: register(c4);
float3		directCol[7]	: register(c5);
float3		directDir[7]	: register(c12);
float4		matCol		: register(c19);
float4		surfProps	: register(c20);

#define surfAmb		(surfProps.x)
#define surfDiff	(surfProps.z)
#define isPrelit	(surfProps.w)

struct VS_INPUT {
	float4 Position	: POSITION;
	float3 Normal	: NORMAL;
	float4 Color	: COLOR;
	float2 Texcoord0: TEXCOORD0;
};

struct VS_OUTPUT {
	float4 Position		: POSITION;
	float2 Texcoord0	: TEXCOORD0;
	float4 Color		: COLOR0;
};

VS_OUTPUT
main(VS_INPUT IN)
{	
	VS_OUTPUT OUT;
	OUT.Position = mul(IN.Position, combined);
	OUT.Texcoord0 = IN.Texcoord0;

	// HEADROOM BLEND (gap G4, yellow-decals-teals-recon.md §3 row 11): the old
	// `OUT.Color = saturate(OUT.Color)*matCol` hard-sum clipped every over-lit
	// face (prelight + ambient + 7 live lights) to a FLAT 1.0 - the same defect
	// shape fix B removed from buildingPBRVS (fixB-yellow-dayclip.md §2.1).
	// Same harmonic bound, applied to the terms this VS actually has:
	//     addUsed = min(add, (1-pre)^2 / max(add, 1e-7))
	// structure note (differs from buildingPBRVS, equivalent bound applied):
	// the vehicle prelight here is `IN.Color.rgb * isPrelit` (NOT surfDiff-
	// scaled, kept exactly as before) and the additive term keeps its own
	// ambient floor `max(surfAmb, 0.4)` + the 7-light sum at surfDiff. Per
	// channel: while ambient+lights FIT the headroom (add <= 1-pre) min() picks
	// add itself -> non-clipped faces are bit-identical to the old saturate()
	// output; once they would overflow, head*head/add < head so pre+addUsed can
	// never reach 1.0 - over-lit sun-facing faces keep their baked shading
	// ratio instead of the flat plate. pre is pre-saturated so head = 1-pre is
	// always in [0,1]; for prelight outside [0,1] the old saturate() clamped
	// the same value. Alpha unchanged: constant 1.0 -> saturate(1.0)*matCol.a,
	// identical to before. SM3.0 ops only, no new registers.
	float3 pre = saturate(IN.Color.rgb * isPrelit);
	// AmbienCe floor: SA car materials often carry a near-zero surfaceProps.ambient,
	// which zeroed the timecycle ambient and left vehicles pure black in daytime
	// shade. Clamp the ambient reflectivity to a small minimum so shadowed paint
	// stays dark-but-tinted (peds receive timecycle ambient unscaled, so this keeps
	// the pipes in step). Materials already at/above the floor are unaffected.
	float3 add = ambient * max(surfAmb, 0.4);
	for(int i = 0; i < 7; i++){
		float l = max(0.0, dot(IN.Normal, -directDir[i]));
		add += l * directCol[i] * surfDiff;
	}
	float3 head = 1.0 - pre;	// per-channel headroom left by the prelight
	float3 addUsed = min(add, head * head / max(add, 1e-7));	// add==0 -> rcp(large) -> min picks add
	OUT.Color = float4(saturate(pre + addUsed), 1.0) * matCol;

	return OUT;
}
