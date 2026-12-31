// LuminanceReduce.hlsl - GPU luminance measure (ps_3_0), CE 3.8.6-style
// Renders the full-res scene into a tiny luminance RT (8x8).
// Each output pixel averages a 1/8 x 1/8 tile of the screen using 4x4 = 16 taps.
// No CPU readback: the small RT is consumed by LuminanceAdapt.hlsl (eye adaptation)
// and then by TonemapPass.hlsl for frame-adaptive exposure.
//
// CE reference (HDRPostProcess.cfx HDRSampleLumInitialPS/Iterative, V-CE5):
//   vLumInfo.x += log(fLum + 1e-6)   (geometric mean in log domain)
//   iterative average in log space, exp() on final 1x1 write.
// We do the same in 2 passes: this pass outputs log-avg luminance per tile;
// LuminanceAdapt.hlsl averages the 8x8 log values then exp() to linear and
// adapts temporally.
//
// s0 = scene (pRasterFrontBuffer)
// Output: .r = log(tile luminance) (natural log), .a = log(tile luminance)
//         (range channel mirrors luminance; no g-buffer illuminance in RW/D3D9)

uniform sampler2D tex : register(s0);

struct PS_INPUT
{
	float2 texCoord : TEXCOORD0;
};

float Lum(float3 c)
{
	return dot(c, float3(0.2126, 0.7152, 0.0722));
}

float4 main(PS_INPUT IN) : COLOR
{
	// Luminance RT is 8x8 -> each output texel owns a 1/8 screen tile.
	const float TILE = 0.125;
	const float STEP = TILE / 4.0;   // 4 samples across the tile

	// Tile centre for this output pixel (quantise incoming uv to the 1/8 grid).
	float2 tileCentre = (floor(IN.texCoord * 8.0) + 0.5) * TILE;

	float accLog = 0.0;
	[unroll]
	for (int j = 0; j < 4; j++)
	{
		[unroll]
		for (int i = 0; i < 4; i++)
		{
			float2 off = float2((i - 1.5) * STEP, (j - 1.5) * STEP);
			float l = Lum(tex2D(tex, tileCentre + off).rgb);
			// CE: log(fLum + 1e-6). Guard: max(l,0) keeps NaN/neg out of log;
			// +1e-6 avoids log(0) = -inf (finite in FP16 but bad for averaging).
			accLog += log(max(l, 0.0) + 1e-6);
		}
	}

	float logAvg = accLog * (1.0 / 16.0);
	// Finite guard: a broken sample must not poison the 1x1 adapt target.
	// (SM3.0: NaN comparisons fail, so the explicit check below catches it.)
	if (!(logAvg > -50.0) || !(logAvg < 50.0))
		logAvg = log(1e-4);
	return float4(logAvg, logAvg, logAvg, logAvg);
}
