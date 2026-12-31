// LuminanceAdapt.hlsl - temporal eye adaptation (ps_3_0), CE 3.8.6-style
// Reduces the 8x8 measured luminance to a 1x1 adapted value and smooths it
// across frames (CryEngine HDRPostProcess.cfx HDRCalculateAdaptedLumPS).
//
// CE reference (V-CE5):
//   vCurrentLum = exp(sampled log-avg)  (final iterative reduce step)
//   vNewAdaptation = max(0, vAdaptedLum + (vCurrentLum - vAdaptedLum) * ElapsedTime.yyzz)
//   ElapsedTime.y = 1-exp(-eyeSpeed*dt), .z = 1-exp(-rangeSpeed*dt)
//   RGB channels adapt at eye speed, A/range channel at range speed.
//   Bad-fp (NaN/Inf) current/adapted -> 1.0 fallback.
//
// Our mapping (RW/D3D9, no g-buffer illuminance):
//   - measTex.r = log-avg luminance (geometric mean, from LuminanceReduce)
//   - measTex.a = log-avg range proxy (mirrors luminance; no illuminance source)
//   - prevTex stores LINEAR adapted luminance in .r and range in .a
//   - c0.x = eye adaptation factor  (1-exp(-eyeSpeed*dt)), dt-normalized
//   - c0.y = range adaptation factor (1-exp(-rangeSpeed*dt)), dt-normalized
//   Output: 1x1 RGBA, .r = adapted luminance (linear, used by Tonemap*.hlsl),
//                    .a = adapted range (linear, reserved for range-adapt/scotopic)
//
// R1-A DIRECTION CONTRACT (docs/reports/re5-r1-decision.md): the light/dark
// asymmetry is selected on the CPU BEFORE upload (AdaptDirection +
// kAdaptDarkScale in postfx_luminance.cpp: DARK = estimate rising = image
// brightening = half rate, LIGHT = image dimming = full rate, RE5-style).
// This shader never branches on direction: c0.x/y already carry the
// per-frame SELECTED speed, so the c0 layout stays {eyeS, rangeS, 0, 0} and
// no per-direction coefficients are needed here. The direction + rate pair
// are proven by the CPU receipt: [Tonemap] dt-adapt CE ... lightRate=...
// darkRate=... dir=...
//
// s0 = measured luminance (8x8, log-avg in .r/.a)
// s1 = previous adapted luminance (1x1, linear in .r/.a)
// c0 = { eyeAdaptSpeed (0-1), rangeAdaptSpeed (0-1), 0, 0 }

uniform sampler2D measTex : register(s0);
uniform sampler2D prevTex : register(s1);
uniform float4 adaptParams : register(c0);

struct PS_INPUT
{
	float2 texCoord : TEXCOORD0;
};

float4 main(PS_INPUT IN) : COLOR
{
	// Average the 8x8 measured LOG-luminance texture with a 4x4 tap grid.
	// Averaging in log space = geometric mean (CE iterative reduce).
	float accLogLum = 0.0;
	float accLogRange = 0.0;
	[unroll]
	for (int j = 0; j < 4; j++)
	{
		[unroll]
		for (int i = 0; i < 4; i++)
		{
			float2 uv = float2((i + 0.5) / 4.0, (j + 0.5) / 4.0);
			float4 s = tex2D(measTex, uv);
			accLogLum += s.r;
			accLogRange += s.a;
		}
	}

	float logLum = accLogLum * (1.0 / 16.0);
	float logRange = accLogRange * (1.0 / 16.0);

	// CE final step: exponentiate the log-averaged value to linear.
	float measuredLum = exp(logLum);
	float measuredRange = exp(logRange);

	// Finite/positive guards (CE: "Check for bad fp conditions" -> 1.0f).
	// SM3.0: NaN comparisons fail, so !(x > lo && x < hi) catches NaN/Inf/neg.
	if (!(measuredLum > 1e-7) || !(measuredLum < 1e6))
		measuredLum = 1.0;
	if (!(measuredRange > 1e-7) || !(measuredRange < 1e6))
		measuredRange = measuredLum;

	float4 prev = tex2D(prevTex, float2(0.5, 0.5)).rgaa; // .r = lum, .a = range (replicated)
	float prevLum = prev.r;
	float prevRange = prev.a;

	if (!(prevLum > 1e-7) || !(prevLum < 1e6))
		prevLum = 1.0;
	if (!(prevRange > 1e-7) || !(prevRange < 1e6))
		prevRange = prevLum;

	// First frame (or reset): adopt the measurement immediately.
	// prev targets are cleared to ~0.18 at creation (postfx_luminance.cpp),
	// but keep this guard for safety after device reset / broken chain.
	// (We can't detect "first frame" from value alone reliably; the clear-to-0.18
	// means this branch won't trigger normally, which is correct - we want the
	// 0.18 seed to smooth in, not snap.)

	// R1-A: no direction select here (see header contract) - the CPU has
	// already picked the light/dark rate for THIS frame and uploads the
	// resulting single speed; the EMA below is intentionally symmetric.
	float eyeS = saturate(adaptParams.x);
	float rangeS = saturate(adaptParams.y);
	// Back-compat: if range speed not provided, follow eye speed.
	if (!(rangeS > 0.0))
		rangeS = eyeS;

	// CE: max(0, vAdaptedLum + (vCurrentLum - vAdaptedLum) * ElapsedTime.yyzz)
	float adaptedLum = max(0.0, prevLum + (measuredLum - prevLum) * eyeS);
	float adaptedRange = max(0.0, prevRange + (measuredRange - prevRange) * rangeS);

	// Final finite guard (never store NaN/Inf in the 1x1 history).
	if (!(adaptedLum > 0.0) || !(adaptedLum < 1e6))
		adaptedLum = max(measuredLum, 1e-4);
	if (!(adaptedRange > 0.0) || !(adaptedRange < 1e6))
		adaptedRange = adaptedLum;

	return float4(adaptedLum, adaptedLum, adaptedLum, adaptedRange);
}
