// TonemapLUT.hlsl - LUT operator tonemap family (ps_3_0), IDR_TONEMAPLUT (269)
// Consumer: ColourFilter_Modern (postfx.cpp) via FxTonemapLutShader(); loaded
// by FxLoadShaders() as makePS(IDR_TONEMAPLUT, &s_fx.tonemapLUT).
//
// Register contract (postfx.cpp CONTRACT ASSUMPTIONS - TonemapLUT row):
//   s0 : scene (front buffer, graded linear HDR carried as 8-bit)
//   s1 : lumTex (auto-exposure frame luminance; read only when c5.w >= 0.5)
//   c4 : vignetteParams  {strength, invU, invV, aspect} - vignette-shaped
//        darkening (shaders/include/VignetteCommon.hlsli), uploaded by
//        postfx_colourfilter_modern.cpp before this draw (docs/reports/
//        vignette-darkening.md). Same c4 contract as TonemapPass.hlsl.
//   c5 : tonemapParams   {exposure, toeStrength, sceneLuma, autoExposureFlag}
//   c6 : gradeParams     {brightness, contrast, lift, curveBlend}
//   c7 : blackLiftParams {blackLift, minExposure, maxExposure, keyStrength}
//   c8 : curveParams     {curveLows, curveHighs, curveMid, rageSelector}
//   c9 : opParams        {operator, lutEnable, 0, 0}
//        operator 0 = filmic fallback (bit-exact TonemapPass), 1 = ACES 1.3,
//        2 = ACES 2.0, 3 = AgX, 4 = Frostbite, 5 = GT7, 6 = ACEScc
//        (labels: menu_settings.cpp s_tonemapOps; the old comment naming
//        debugmenu_ui.cpp was stale - that file has no operator table).
//        postfx.cpp uploads c9 = {operator,0,0,0} at the draw and never sets
//        c9.y today. NOTE: main_config.cpp clampInt(tonemapOperator, 0, 5)
//        must become 0..6 for operator 6 to SURVIVE a restart (report:
//        docs/reports/aces20-official-alignment.md - one-line follow-up
//        outside this lane's write scope; in-session selection works today).
//
// LUT layout / upload / disable:
//   The intended colour table is a 32x32x32 RGBA8 LUT flattened to 1024x32
//   (index = r + g*32 + b*1024) on sampler s2, or a 256x16 strip for a 1D
//   per-channel table. NOTHING uploads it: ColourFilter_Modern binds s0/s1
//   only and an unbound s2 samples black, so this shader evaluates the
//   operators analytically and c9.y (lutEnable) stays 0 = disabled. An
//   identity LUT is equivalent to operator 0, which is the exact
//   TonemapPass chain - so with the LUT absent/identity the output is
//   numerically the old fallback. A future bind site that uploads the LUT
//   must set c9.y >= 0.5 and bind s2; the analytic path stays the fallback.
//
// PARITY CONTRACT: every shared stage (the Filmic/Rage operators, output
// dither, DitherThreshold, PS_INPUT, unified exposure/auto-exposure, SoftKnee,
// sRGB encode, PostGrade, FilmicGrading, PivotCurve) lives in
// shaders/include/Tonemap.hlsli and is #included by BOTH this file and
// shaders/ps/TonemapPass.hlsl - operator 0 reproduces TonemapPass bit-for-bit
// BY CONSTRUCTION now, instead of via the hand-mirrored copies this header
// used to describe (those copies drifted once already: the 1-LSB output dither
// was missing here). What stays in each main() is only the black lift, the
// operator dispatch and the stage ORDER, kept verbatim and in the same order
// as TonemapPass main. The register contract itself (c5-c8 identical to
// TonemapPass, plus c9 here) stays owned by this file.
//
// SM3.0: ps_3_0, no dynamic indexing, no texture-array ops. All operators are
// analytic (no LUT texture read) - see above.

sampler2D tex : register(s0);
sampler2D lumTex : register(s1);

uniform float4 tonemapParams : register(c5);
uniform float4 gradeParams : register(c6);
uniform float4 blackLiftParams : register(c7);
uniform float4 curveParams : register(c8);
uniform float4 opParams : register(c9);
// c4 = vignetteParams {strength, invU, invV, aspect} - the vignette-shaped
// darkening (shaders/include/VignetteCommon.hlsli): clean inscribed circle
// touching top+bottom, smoothstep falloff to the corners. Uploaded by
// postfx_colourfilter_modern.cpp right before this draw; strength 0 =
// bit-exact identity (off), and the mask is 0 inside the clean circle.
// (c4 was unbound for this draw before; c5-c9 are untouched.)
uniform float4 vignetteParams : register(c4);

#include "../include/Tonemap.hlsli"

// ===========================================================================
// Operator 1 - ACES 1.3.
// Atom (O3DE) ACES RRT+ODT fit by Stephen Hill, Tonemap.azsli:48-57
// ("Input and output color are in AcesCG space" - this shader feeds linear
// Rec.709, so the fit is applied per channel without the AP1 matrix; the
// full AP1/AP0 path is Aces.azsli:637-686 + 716-802).
// ===========================================================================
float3 OpAces13(float3 x)
{
	const float a = 0.0245786;
	const float b = 0.000090537;
	const float c = 0.983729;
	const float d = 0.4329510;
	const float e = 0.238081;
	x = max(x, 0.0);
	// Denominator >= e = 0.238 for x >= 0; max() is a no-op NaN guard.
	return saturate((x * (x + a) - b) / max(x * (c * x + d) + e, 1e-5));
}

// ===========================================================================
// Operator 2 - ACES 2.0 tonescale (Michaelis-Menten + flare term).
//   f = m2 * (x/(x+s2))^g ; h = max(0, f^2/(f+t1)) ; T = n_r * h (nits)
// from aces-core lib/Lib.Academy.Tonescale.ctl (n_r=100). Constants are the
// "ACES 2 Bright" SDR fit published in OpenOSV docs/COLOR.md ("The tone
// scale"): m2=24.9763073 s2=9.93461981 g=1.09839444 t1=0.0448692404.
// The full ACES 2.0 Output Transform additionally runs Hellwig 2022 JMh
// chroma compression + gamut mapping (zentone issue #14); those are out of
// ps_3_0 budget and are NOT applied here.
// Renormalised so scene white x=1 maps to display white: h(1)=1.7616
// (T(1)=176.16 nits), instead of clipping at the 100-nit SDR reference.
// OFFICIAL-DOC VERIFICATION (docs.acescentral.com/system-components/
// output-transforms/technical-details/tone-mapping/, read this lane; full
// numbers in docs/reports/aces20-official-alignment.md):
//   * Design requirements met: S-shaped + monotonic + non-asymptotic +
//     defined on all float values (guards below), and the spec's mid-grey
//     contrast bound (log-log slope through 18% mid-grey < 1.55, the ACES 1
//     value) evaluates to 1.220 for these constants.
//   * DELTA vs the spec's preset table (intentional, NOT a defect): the
//     official 100-nit row maps 0.18 -> 10.000 nits (0.10 display-linear)
//     and 1.0 -> 45.757 nits (0.4576, i.e. scene white does NOT reach
//     display white). This "ACES 2 Bright" fit plus invWhite maps 0.18 ->
//     0.1476 and 1.0 -> 1.0 instead, because our input is an LDR buffer
//     where scene white IS display white. Fix available NOW without a
//     runtime key: `#define ACES20_OFFICIAL_SDR 1` compiles the official
//     aces-core preset (switch below, ships 0); a runtime `aces20Preset`
//     / `aces20WhiteScale` key is a report-only proposal.
//
// P-4.6 - optional toe floor (ships OFF so operator 2 stays bit-identical):
// for f << t1 the raw toe h ~= f^2/t1 is QUADRATIC, so a dark frame sits on
// the steepest part of the curve and every CPU-side exposure wobble is
// amplified (intro-flash-shader-pixel-plan.md S-4). When ACES20_TOE_FLOOR is
// 1, h is floored at 0.02*f so the dark end tracks exposure linearly instead.
// The floor is provably inactive at scene white (f(1) = 1.806 ->
// 0.02*f = 0.036 < h = 1.762), so invWhite = 1/1.7616 still maps x = 1 ->
// display white and needs no recompute. Default 0: the #if removes the line
// and the compiled operator is exactly the pre-change one. Enable only if
// P-1/P-2 leave residual dark-frame pumping (plan P-4.6 risk row: never in
// the same change as P-1/P-2).
// NaN/negative/Inf pow paths are guarded unconditionally below: max() maps
// NaN -> 0 (documented SM3.0 compare pattern) and drops negatives, min()
// bounds Inf, so pow's base stays in [0, 1) and f + t1 >= t1 > 0 always.
#ifndef ACES20_TOE_FLOOR
#define ACES20_TOE_FLOOR 0
#endif
// OFFICIAL PRESET SWITCH (docs/reports/aces20-official-alignment.md):
// the DEFAULT below (0) keeps the shipped "ACES 2 Bright" SDR fit + invWhite
// renormalisation bit-for-bit. Set to 1 to compile the OFFICIAL Academy
// aces-core 100-nit SDR preset instead - parameters derived from
// lib/Lib.Academy.Tonescale.ctl init_TSParams(n=100) (n_r=100, g=1.15
// surround, c=0.18, c_d=10.013, w_g=0.14, t_1=0.04, r_hit=128):
//   m_2 = 1.047104, s_2 = 0.919858, g = 1.15, t_1 = 0.04
// and display-linear = h (T = h*n_r nits, n_r = n = 100 -> T/n = h, so NO
// invWhite). Verified to reproduce the official docs values table EXACTLY:
//   0.18 -> 10.000 nits, 1.0 -> 45.757, 2.0 -> 63.988 (row 100);
//   0.18 -> 13.193, 1.0 -> 89.098, 2.0 -> 158.949 (row 500, n=500 params).
// Ships OFF on purpose: the tuned game pipeline (baseExposure 0.30, SoftKnee,
// PostGrade) is calibrated to the Bright fit, and the official preset maps
// scene white to 0.4577 - flipping it re-looks the whole game (report §2).
#ifndef ACES20_OFFICIAL_SDR
#define ACES20_OFFICIAL_SDR 0
#endif
float3 OpAces20(float3 x)
{
#if ACES20_OFFICIAL_SDR
	const float m2 = 1.047104;			// official aces-core, n = 100 nits
	const float s2 = 0.919858;
	const float g  = 1.15;				// surround / contrast
	const float t1 = 0.04;				// shadow toe / flare
#else
	const float m2 = 24.9763073;
	const float s2 = 9.93461981;
	const float g  = 1.09839444;
	const float t1 = 0.0448692404;
	const float invWhite = 1.0 / 1.7616;   // 1/h(1), see header
#endif

	x = max(x, 0.0);
	x = min(x, 1e6);                       // Inf/huge bounded; legal x <= ~64
	float3 f = m2 * pow(x / (x + s2), g);
	float3 h = max(f * f / (f + t1), 0.0);
#if ACES20_TOE_FLOOR
	h = max(h, 0.02 * f);                 // linear dark-end floor (see header)
#endif
#if ACES20_OFFICIAL_SDR
	return saturate(h);                    // display-linear == T/100 nits
#else
	return saturate(h * invWhite);
#endif
}

// ===========================================================================
// Operator 3 - AgX.
// Atom (O3DE) Tonemap.azsli:81-146, credited there to sobotka/AgX and
// filament: inset matrix -> log2 -> EV normalize [-12.47393, 4.026069] ->
// 7th-order sigmoid -> ASC-CDL look -> outset matrix -> pow(2.2).
// The look is specialised to its identity values (slope=1, offset=0,
// power=1, saturation=1), so the CDL block (:129-135) folds away.
// ===========================================================================
float3 OpAgx(float3 inputColor)
{
	const float3x3 agxInsetMatrix = float3x3(
		0.856627153315983, 0.0951212405381588, 0.0482516061458583,
		0.137318972929847, 0.761241990602591, 0.101439036467562,
		0.11189821299995, 0.0767994186031903, 0.811302368396859);
	const float3x3 agxOutsetMatrix = float3x3(
		1.1271005818144368, -0.11060664309660323, -0.016493938717834573,
		-0.1413297634984383, 1.157823702216272, -0.016493938717834257,
		-0.14132976349843826, -0.11060664309660294, 1.2519364065950405);

	const float agxMinEv = -12.47393;
	const float agxMaxEv = 4.026069;

	float3 color = max(inputColor, 0.0);
	color = mul(agxInsetMatrix, color);
	color = max(color, 1e-10);
	color = log2(color);
	color = (color - agxMinEv) / (agxMaxEv - agxMinEv);
	color = clamp(color, 0.0, 1.0);

	float3 x2 = color * color;
	float3 x4 = x2 * x2;
	float3 x6 = x4 * x2;
	color = -17.86  * x6 * color
	      + 78.01   * x6
	      - 126.7  * x4 * color
	      + 92.06   * x4
	      - 28.72   * x2 * color
	      + 4.361   * x2
	      - 0.1718  * color
	      + 0.002857;

	color = mul(agxOutsetMatrix, color);
	color = pow(max(color, 0.0), 2.2);
	return color;
}

// ===========================================================================
// Operator 4 - Frostbite.
// The Hable 6.2 filmic curve, Atom Tonemap.azsli:72-77
// (c = max(0, x-0.004); y = c*(6.2c+0.5)/(c*(6.2c+1.7)+0.06)).
// ===========================================================================
float3 OpFrostbite(float3 x)
{
	float3 color = max(0.0, x - 0.004);
	return (color * (6.2 * color + 0.5)) / (color * (6.2 * color + 1.7) + 0.06);
}

// ===========================================================================
// Operator 5 - GT7.
// Per-channel GT7 tone curve from Polyphony Digital's gt7_tone_mapping.cpp
// (MIT), SIGGRAPH 2025 "Driving Toward Reality"; constants as ported in
// praxis src/render/shaders/gt7.wgsl:
//   peak=2.5 (paper white 250 cd/m2 in 100 cd/m2 units), alpha=0.25,
//   mid=0.538, linearSection=0.444, toeStrength=1.28.
// Below 0.444*peak: toe (mid*(x/mid)^1.28) blended into the identity by
// smoothstep(0, mid, x). Above: exponential shoulder meeting the identity
// with slope 1. The ICtCp 40/60 chroma-preserving blend of the full
// gt7_tonemap (and the Rec.2020 wrapper) is out of ps_3_0 budget and is not
// applied; the result is clamped to the paper white and normalised.
// ===========================================================================
float Gt7Curve(float x)
{
	const float peak = 2.5;
	const float alpha = 0.25;
	const float midPoint = 0.538;
	const float linearSection = 0.444;
	const float toeStrength = 1.28;

	const float shoulderRise = (linearSection - 1.0) / (alpha - 1.0);        // 0.74133
	const float shoulderLimit = peak * linearSection + peak * shoulderRise;  // 2.96333
	const float shoulderScale = -peak * shoulderRise * exp(linearSection / shoulderRise);
	const float shoulderRate = -1.0 / (shoulderRise * peak);

	x = max(x, 0.0);
	float w = smoothstep(0.0, midPoint, x);
	float toe = midPoint * pow(x / midPoint, toeStrength);
	float low = lerp(toe, x, w);
	// exp() can overflow for huge x; min() pins the shoulder to paper white.
	float high = min(shoulderLimit + shoulderScale * exp(x * shoulderRate), peak);
	return (x < linearSection * peak) ? low : high;
}

float3 OpGt7(float3 x)
{
	return saturate(float3(Gt7Curve(x.r), Gt7Curve(x.g), Gt7Curve(x.b)) / 2.5);
}

// ===========================================================================
// Operator 6 - ACEScc (docs.acescentral.com/encodings/acescc/, "Color space"
// + Encoding/Decoding Functions).
// ACEScc is NOT an output transform: it is the Academy's quasi-logarithmic
// GRADING encoding of ACES data (for colorists, per the spec intro). Exposed
// as a display operator it therefore means: encode the scene-linear input
// into ACEScc (the space grades are meant to live in - Appendix B), do the
// tone work THERE, decode back to linear, and let main()'s shared sRGB encode
// finish. Every ACEScc NUMBER below is the published spec:
//   Eq.1 encode, piecewise (constants 2^-16, 2^-15, 9.72, 17.52):
//     lin <= 0      -> (log2(2^-16) + 9.72) / 17.52          = -0.358447
//     lin <  2^-15  -> (log2(2^-16 + lin*0.5) + 9.72) / 17.52
//     lin >= 2^-15  -> (log2(lin) + 9.72) / 17.52
//   Eq.3 decode:
//     cc <= (9.72-15)/17.52 = -0.301370 -> (2^(cc*17.52-9.72) - 2^-16) * 2
//     otherwise                          -> 2^(cc*17.52-9.72)
//   Derived anchors (exact): ACEScc(0.18 mid-grey) = 0.413588,
//     ACEScc(0.5) = 0.497717, ACEScc(1.0 display white) = 9.72/17.52 =
//     0.554795, and the decode span ACEScc(1.0) - ACEScc(0.5) = 1/17.52.
// The two TONE steps are ours (ACEScc defines no curve - Appendix B only
// sanctions linear slope/offset ops in this space, which step 1 is exactly):
//   1) CDL-linear contrast with power 1 (Appendix B linear form), pivoted so
//      ACEScc mid-grey is a fixed point: cc' = s*cc + (1-s)*midGrey,
//      s = 1.15 -> 0.18 in == 0.18 out (verified below), shadows below 0.18
//      darken, mids above brighten: a log-space S with no mid-grey drift.
//   2) exponential shoulder above ACEScc(0.5), asymptotic to ACEScc(1.0), so
//      decoded output approaches display white only for inputs > 1.0 - a
//      filmic rolloff joined with slope 1 at the shoulder start.
// Primaries: the spec's Eq.2 TRA1 matrix (ACES2065-1 -> AP1) is deliberately
// NOT applied. Our input is linear Rec.709-ish scene data, not ACES2065-1;
// matrixing it with TRA1 would invent a hue shift. Same per-channel
// approximation OpAces13 documents (header, operator 1). The report covers
// the full-spec (matrixed) variant as a proposal.
// Guards (SM3.0): input arrives as max(c,0) from main and is re-floored and
// capped at 1e6 here; both ternary arms EVALUATE, so the encode's high arm is
// floored at 2^-16 (log2 guard) and its low arm is exact at lin=0 (log2 of
// 2^-16, continuous with the high arm at 2^-15); the decode arms are
// continuous at -0.301370 (both give 2^-15 there); exp()'s worst operand is
// exp(+17.03) = 2.5e7 (finite, discarded arm); dec <= ~1.0 because cc' is
// bounded by the shoulder, so the spec's 65504 top clamp is unreachable and
// omitted. Negative decode results (deep toe) are saturate()d to 0 by
// LinearToSRGB in main().
// ===========================================================================
float3 OpAcescc(float3 x)
{
	const float kLinMin = 1.52587890625e-5;	// 2^-16 (Eq.1 tail constant)
	const float kLinLo  = 3.0517578125e-5;		// 2^-15 (Eq.1 branch point)
	const float kCCLo   = -0.3013699;			// (9.72-15)/17.52 (Eq.3 point)
	const float k972    = 9.72;
	const float k1752   = 17.52;
	const float kMid    = 0.4135884;			// ACEScc(0.18)
	const float kShould = 0.4977169;			// ACEScc(0.5) = shoulder start
	const float kWhite  = 0.5547945;			// ACEScc(1.0) = display white
	const float kSlope  = 1.15;					// log-space contrast (acesccSlope)
	const float kCDLOff = (1.0 - kSlope) * kMid;	// = -0.0620383, pivot term

	x = max(x, 0.0);
	x = min(x, 1e6);

	// Eq.1 encode (shared +9.72 / /17.52 tail; both arms guarded above).
	float3 loC = log2(kLinMin + 0.5 * x);
	float3 hiC = log2(max(x, kLinMin));
	float3 cc = ((x < kLinLo) ? loC : hiC);
	cc = (cc + k972) * (1.0 / k1752);

	// Step 1: CDL-linear contrast in ACEScc, mid-grey fixed point.
	float3 cc2 = kSlope * cc + kCDLOff;

	// Step 2: exponential shoulder above kShould -> asymptote kWhite. Both
	// arms evaluate: the discarded arm stays finite (worst exp(+17.03)).
	float3 expT = exp(-(cc2 - kShould) * k1752);
	float3 sh = kWhite - (kWhite - kShould) * expT;
	float3 cc3 = (cc2 <= kShould) ? cc2 : sh;

	// Eq.3 decode.
	float3 dec = exp2(cc3 * k1752 - k972);
	dec = (cc3 <= kCCLo) ? (dec - kLinMin) * 2.0 : dec;
	return dec;
}

// ===========================================================================
// Operator dispatch. Operator 0 reproduces TonemapPass.hlsl main exactly
// (c8.w RAGE selector included); anything not in 1-5 also falls back there.
// [branch] keeps the big operator blocks as ps_3_0 flow control instead of
// letting fxc predicate (evaluate) every operator for every pixel; c9 is a
// uniform per draw, so there is no divergence.
// ===========================================================================
float3 ApplyOperator(float3 c, float op)
{
	if (op < 0.5)
	{
		if (curveParams.w >= 0.5)
			return RageTonemap(c);
		return FilmicTonemap(c, tonemapParams.y) * 1.372511;
	}
	[branch] if (op < 1.5)
		return OpAces13(c);
	[branch] if (op < 2.5)
		return OpAces20(c);
	[branch] if (op < 3.5)
		return OpAgx(c);
	[branch] if (op < 4.5)
		return OpFrostbite(c);
	// GT7 keeps its old fall-through index (5); 6+ falls to ACEScc. Ops 0-5
	// resolve to exactly the same functions as before this branch existed.
	[branch] if (op < 5.5)
		return OpGt7(c);
	return OpAcescc(c);
}

// ===========================================================================
// Entry point - same chain as TonemapPass.hlsl main with the tonemap curve
// selected by c9.x. Kept in the same order so operator 0 is bit-exact.
// ===========================================================================
float4 main(PS_INPUT IN) : COLOR
{
	float3 c = tex2D(tex, IN.texcoord0).rgb;

	// Unified exposure: timecycle supplies COLOUR, the frame supplies
	// BRIGHTNESS (TonemapPass.hlsl main, same shared Tonemap_UnifiedExposure
	// in Tonemap.hlsli - one body for both tonemap entries).
	float2 expo = Tonemap_UnifiedExposure(tonemapParams, blackLiftParams, lumTex);
	float exposure = expo.x;
	float sceneLuma = expo.y;

	c *= exposure;

	c = SoftKnee(c);

	float3 cpos = max(c, 0.0);
	c = ApplyOperator(cpos, opParams.x);

	c = saturate(LinearToSRGB(c));

	// Hue-preserving levels + saturation trim are OPERATOR-2-ONLY (ACES 2.0,
	// the shipped default): hueOp is derived from c9.x so operators
	// 0/1/3/4/5/6 keep the original per-channel PostGrade byte-for-byte.
	// chromaSat rides c9.z (default 1.0 = neutral, uploaded by
	// postfx_colourfilter_modern.cpp kChromaSaturation).
	c = PostGrade(c, sceneLuma, gradeParams,
	              (opParams.x == 2.0f) ? 1.0f : 0.0f, opParams.z);

	c = FilmicGrading(c);

	c = c * (1.0 - blackLiftParams.x) + blackLiftParams.x;

	// Vignette-shaped darkening (the ONE darkening shaper): clean inscribed
	// circle = zero darkening, smoothstep falloff to the corners. Shared stage
	// in Tonemap.hlsli -> VignetteCommon.hlsli; placed before the pivot curve
	// so the output dither keeps its exact amplitude.
	c = Tonemap_VignetteDarkening(c, IN.texcoord0, vignetteParams);

	// 1-LSB output dither, same stage/amplitude as TonemapPass.hlsl (added
	// after the pivot gain; folded into its mad).
#if TONEMAP_OUTPUT_DITHER
	float dither = DitherThreshold(IN.texcoord0) * (1.0 / 255.0) - (0.5 / 255.0);
#else
	float dither = 0.0;
#endif
	c = PivotCurve(c, dither, curveParams);

	return float4(c, 1.0);
}
