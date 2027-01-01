// TonemapPass.hlsl - Adaptive Hable/Uncharted 2 filmic tonemapping + sRGB gamma (ps_3_0)
// Runs as a fullscreen pass AFTER color grading.
//
// Uses CryEngine's FilmMapping() base parameters (HDRPostProcess.cfx lines 282-311).
// Toe strength is now timecycle-driven: night/dawn lifts shadows more aggressively,
// midday keeps tighter contrast. Exposure adapts to scene luminance.
//
// Reads graded linear HDR from pRasterFrontBuffer, outputs gamma-corrected LDR.
//
// c4 = vignetteParams {strength, invU, invV, aspect} - the vignette-shaped
//      darkening (shaders/include/VignetteCommon.hlsli): clean inscribed
//      circle touching the top and bottom edges, smoothstep falloff to the
//      corners. Uploaded by postfx_colourfilter_modern.cpp before this draw;
//      strength 0 = bit-exact identity. (docs/reports/vignette-darkening.md)
//
// c5 = tonemapParams (timecycle COLOUR + exposure bias):
//   x = exposure bias (brightness slider × carcols × sun dampening × garage dampen)
//   y = toeStrength (postfx.cpp clamps to [0.18, 0.55]; higher = tighter toe =
//       deeper blacks, lower = more shadow lift)
//   z = timecycle sceneLuma (fallback when auto-exposure is off, or when the
//       measured frame luminance is invalid: zero/NaN/Inf)
//   w = flags (1.0 = auto-exposure ON -> brightness taken from the rendered frame)
//
// Runtime selection (all four c5 components are live; nothing here is dead):
//   c5.w >= 0.5  -> auto-exposure branch. Selected when config tonemapAutoExposure
//                   is on (default 1 in the new INI, 0 legacy), the luminance
//                   shaders exist, and this is not the identity-grade bypass.
//                   Inside it, a lum measurement in (1e-3, 1e6) drives key/clamp;
//                   anything else (black frame, NaN, Inf) falls back to c5.z.
//   c5.w <  0.5  -> timecycle-only path (exposure = c5.x, grading luma = c5.z).
// The tonemap OPERATOR for the LUT family is not selected here: tonemapOperator
// > 0 swaps this whole shader for TonemapLUT.hlsl (c9.x = operator 1-5) in
// postfx.cpp; this file is operator 0 (Hable/Uncharted 2, the default) and must
// stay that path for c8.w < 0.5.
//   c8.w >= 0.5  -> RAGE-style operator (RageTonemap below) instead of Hable.
//                   c8.w is the operator selector for THIS shader. postfx.cpp
//                   uploads c8.w = 0.0f today, so Hable stays the default
//                   bit-for-bit; flipping it needs a one-line C++ change.
//
// c6 = gradeParams (fully timecycle-driven from CColourSet):
//   x = brightness (0.03-0.07, from timecycle lightsOnGroundBrightness)
//   y = contrast (1.15-1.40, from timecycle shadowStrength × fogStart)
//   z = lift (0.00-0.025, from timecycle cloudAlpha + fogStart)
//   w = curves blend (0.25-0.50, from timecycle sceneLuma)
//
// c7 = blackLiftParams:
//   x = blackLift (0.0-0.05, sRGB black-level lift to preserve shadow detail)
//   y = minExposure (auto-exposure clamp low, [-0.5..0.5]; negative = darkening)
//   z = maxExposure (auto-exposure clamp high, [-0.5..1.0])
//   w = keyStrength (0 = pure timecycle exposure, 1 = full frame-adaptive)
//
// c8 = curveParams (user pivot curve, applied at the OUTPUT):
//   x = Curve Intensity Lows  [-1..1], default 0 (0 = identity)
//   y = Curve Intensity Highs [-1..1], default 0 (0 = identity)
//   z = Curve Mid Point       [0..1],  default 0.5 (pivot)
//   w = tonemap operator selector: 0 = Hable/Uncharted 2 (default, what
//       postfx.cpp uploads), >= 0.5 = RAGE-style operator (RageTonemap below)
//
// === Shared chain stages ===
// DitherThreshold + TONEMAP_OUTPUT_DITHER (the R2 ordered 1-LSB output dither:
// full derivation and slot budget in the header there), the auto-exposure
// stage (Tonemap_UnifiedExposure), FilmicTonemap, RageTonemap, LinearToSRGB,
// PostGrade, SoftKnee, FilmicGrading, PivotCurve and PS_INPUT now live in
// shaders/include/Tonemap.hlsli - ONE source of truth shared with
// TonemapLUT.hlsl, so the parity contract (operator 0 of the LUT family must
// reproduce this shader bit-for-bit) is enforced by construction instead of by
// hand-mirrored copies. This file owns the register contract (s0/s1, c5-c8),
// the black-lift / operator-selector / grading ORDER in main(), and main().

uniform sampler2D tex : register(s0);
uniform sampler2D lumTex : register(s1);
// c4 = vignetteParams {strength, invU, invV, aspect} - the vignette-shaped
// darkening (shaders/include/VignetteCommon.hlsli): clean inscribed circle
// touching top+bottom, smoothstep falloff to the corners. Uploaded by
// postfx_colourfilter_modern.cpp right before this draw; strength 0 =
// bit-exact identity (off), and the mask is 0 inside the clean circle.
uniform float4 vignetteParams : register(c4);
uniform float4 tonemapParams : register(c5);
uniform float4 gradeParams : register(c6);
uniform float4 blackLiftParams : register(c7);
uniform float4 curveParams : register(c8);

#include "../include/Tonemap.hlsli"

float4 main(PS_INPUT IN) : COLOR
{
	float3 c = tex2D(tex, IN.texcoord0).rgb;   // .rgb: tex2D is float4 (X3206)

	// === Unified exposure: timecycle supplies COLOUR, the frame supplies BRIGHTNESS ===
	// Base bias always applies (menu brightness, carcols adapt, sun/garage
	// dampening). The auto-exposure branch and the exposure guard (floor
	// 0.15 == CPU minExpFloor, cap 64.0) are the shared
	// Tonemap_UnifiedExposure (Tonemap.hlsli) - one body for both tonemap
	// entries, full rationale there.
	float2 expo = Tonemap_UnifiedExposure(tonemapParams, blackLiftParams, lumTex);
	float exposure = expo.x;
	float sceneLuma = expo.y;

	c *= exposure;

	// Pre-compress extreme highlights so filmic tonemap can spread them
	c = SoftKnee(c);

	// Division-safety guard for non-positive exposure: the exposure guard
	// above already takes abs() and floors at 0.15 (== CPU minExpFloor), so
	// c*exposure stays >= 0 and the Hable/RAGE denominator's real roots
	// (negative x) cannot be hit.
	// max(x,0) remains as the second line of defence and is bit-exact for all
	// x >= 0, so the normal (non-negative) path is provably unchanged.
	// The same guard feeds the RAGE branch (its rational denominator has
	// real roots only at negative x).
	// Selector: c8.w (curveParams.w), uniform per draw. postfx.cpp uploads
	// 0.0f today, so this is the Hable path bit-for-bit by default.
	// Measured with fxc /Fc (ps_3_0, main, Jun 2010 SDK): 124 slots predicated;
	// forcing [branch] measures 131. fxc PREDICATES this uniform test (it
	// evaluates both curves and cmp-selects), so no path is skipped at runtime
	// either way; the predicated form is kept for the lower static slot count,
	// and the test is uniform so there is no divergence.
	float3 cpos = max(c, 0.0);
	if (curveParams.w >= 0.5)
		c = RageTonemap(cpos);                    // c8.w selector, see header
	else
		// Default: Hable/Uncharted 2, normalized to RAGE's white point.
		// 1/FilmicTonemap(4.0, 0.20) = 1/0.72859135 = 1.372511 (constant: the
		// RAGE defaults fix D=0.20 and W=4.0 regardless of the adaptive toe).
		c = FilmicTonemap(cpos, tonemapParams.y) * 1.372511;

	// Exact sRGB gamma encode
	c = saturate(LinearToSRGB(c));

	// Post-gamma grading: adaptive curves + brightness/contrast
	// Intensity scales with scene luminance — dark scenes get gentler grading.
	// sceneLuma is the MEASURED frame luminance when auto-exposure is on and
	// the measurement is valid, otherwise the timecycle value (c5.z).
	// hueOp 0.0 + chromaSat 1.0: this entry IS operator 0 (Hable), so it must
	// stay on the original per-channel path byte-for-byte - the hue-preserving
	// levels branch is operator-2-only (TonemapLUT passes opParams.x == 2.0).
	c = PostGrade(c, sceneLuma, gradeParams, 0.0f, 1.0f);

	// Filmic color grading: warm shadows, warm highlights, mid-tone saturation,
	// highlight desaturation — matches Xbox SA press kit rendering intent
	c = FilmicGrading(c);

	// Black-level lift: preserve deep shadow detail without a gray veil.
	// Small constant (0.015-0.02) only affects near-black; midtones untouched.
	c = c * (1.0f - blackLiftParams.x) + blackLiftParams.x;

	// Vignette-shaped darkening (the ONE darkening shaper): clean inscribed
	// circle = zero darkening, smoothstep falloff to the corners. Shared stage
	// in Tonemap.hlsli -> VignetteCommon.hlsli; placed before the pivot curve
	// so the output dither keeps its exact amplitude.
	c = Tonemap_VignetteDarkening(c, IN.texcoord0, vignetteParams);

	// User pivot curve — final OUTPUT stage (after black lift). Identity
	// (bit-exact passthrough) when both intensities are 0 (the default).
	// The 1-LSB output dither rides the same final multiply (PivotCurve's
	// `c * gain + dither` mad): centred on zero, +/-0.5 of an 8-bit step.
#if TONEMAP_OUTPUT_DITHER
	float dither = DitherThreshold(IN.texcoord0) * (1.0 / 255.0) - (0.5 / 255.0);
#else
	float dither = 0.0;
#endif
	c = PivotCurve(c, dither, curveParams);

	return float4(c, 1.0f);
}
