// ============================================================================
// Tonemap.hlsli - ONE home for the tonemap chain stages shared by the PostFX
// tonemap family:
//   shaders/ps/TonemapPass.hlsl (operator 0, Hable/Uncharted 2 default)
//   shaders/ps/TonemapLUT.hlsl  (operator family 1-5, c9.x)
// ----------------------------------------------------------------------------
// Before this header every stage below was copy-pasted between those two
// files and kept in sync by a comment-only "PARITY CONTRACT" - operator 0
// must reproduce TonemapPass bit-for-bit, so a fix in one copy had to be
// hand-mirrored in the other (and already had drifted once: the 1-LSB output
// dither was missing from TonemapLUT until it was added back).
//
// Design rules (mirror TemporalCommon.hlsli):
//   * NO sampler / uniform declarations here. Both consumers share the
//     c5-c8 register contract, but the contract stays owned by each shader's
//     header; PostGrade / PivotCurve take the c6/c8 float4 as an explicit
//     parameter, everything else is pure maths. FXC inlines these bodies, so
//     passing the register through is bit-identical to reading it directly
//     (proven: fxc /Fc asm diff of both entries is empty).
//   * SM3.0 only (ps_3_0): no dynamic branches in helpers, every divide /
//     pow base / normalisation is guarded exactly as before - the guards
//     below ARE the contract (NaN renders black on ps_3_0).
//   * Pass-specific policy (exposure selection, operator dispatch, grading
//     ORDER) stays in each shader's main(). Only the duplicated function
//     bodies moved.
//
// INCLUDE PATH
//   shaders/ps/Tonemap*.hlsl -> #include "../include/Tonemap.hlsli"
//   FXC resolves quoted includes relative to the including file.
// ============================================================================
#ifndef TONEMAP_HLSLI_INCLUDED
#define TONEMAP_HLSLI_INCLUDED

// The vignette-shaped darkening geometry (inscribed clean circle + smoothstep
// falloff to the corners) is owned by VignetteCommon.hlsli - pure maths, no
// sampler/uniform, so it obeys this header's register-free rule. It is the
// single formula for EVERY deliberate darkening we apply (report:
// docs/reports/vignette-darkening.md).
#include "VignetteCommon.hlsli"

// === Output dither (CE and Atom both dither before the 8-bit write) ===
// CE: triangular noise in sRGB space, NRand3(uv) + NRand3(uv + 0.5789) - 0.5,
// scaled by 1/255 and applied after every grading stage (HDRPostProcess.cfx:
// 340-351, applied :387). Atom: no explicit dither in the HDR chain (the
// display mapper owns it), so CE is the reference here.
//
// We have no spare noise texture and a 512-slot ps_3_0 budget, so this is an
// ORDERED (uniform-RPDF) 1-LSB dither instead of CE's triangular noise: the R2
// low-discrepancy lattice, evaluated directly in quad-UV space.
//   R2 = the 2D golden-ratio sequence, alpha = (1/phi2, 1/phi2^2) with the
//   plastic number phi2 = 1.324717957..., the provably optimal 2D
//   equidistributed generator. Consecutive pixels therefore get thresholds
//   that never clump and never repeat with a short period - exactly what
//   breaks 8-bit banding in sky/gradient regions - for the price of one
//   dot product.
// The constants are R2 x (1920, 1080): the phase step per PIXEL at 1080p is
// 0.755 across and 0.570 down. The tonemap quad is the game's colorfilterVerts
// (UV 0..1 over the padded front buffer, see postfx.cpp), so other resolutions
// only change the phase, never the per-pixel frequency.
//
// Cost (fxc /Fc, ps_3_0, main, Jun 2010 SDK, TonemapPass entry): 127 slots
// before -> 131 after, i.e. +4 slots (dp2add + frc + mad; the final
// `mul oC0.xyz` becomes `mad oC0.xyz, r0, r1, dither` for free). That is
// within the <= 4-slot budget, so it ships ON. The asm diff at the default is
// confined to the dither tail plus constant renumbering; the rest of the
// shader is instruction-identical.
// Toggle: `#define TONEMAP_OUTPUT_DITHER 0` BEFORE including this header to
// get the pre-dither shader back bit-for-bit (the #if removes the tail; the
// off path keeps the original `mul`). Default below keeps both entries at 1,
// which is what ships - one knob, so the two entries cannot drift apart.
#ifndef TONEMAP_OUTPUT_DITHER
#define TONEMAP_OUTPUT_DITHER 1
#endif

float DitherThreshold(float2 uv)
{
	return frac(dot(uv, float2(1449.3651, 615.4275)));  // R2 x (1920, 1080)
}

// Shared pixel-shader input of both fullscreen tonemap quads.
struct PS_INPUT
{
	float2 texcoord0 : TEXCOORD0;   // fullscreen quad: only .xy is ever sampled
};

// ===========================================================================
// Unified exposure stage (auto-exposure + guard) - was copy-pasted in both
// mains under the parity contract. This is the ONE sampler-taking helper in
// this header (precedent: PBR_ApplyNormalMapEdge); no uniform is declared
// here, tonemapParams/blackLiftParams are passed in.
// Returns float2(exposure, sceneLuma) with the exposure guard already
// applied; sceneLuma is either the timecycle fallback (c5.z) or the
// measured frame luminance.
// ===========================================================================
// === Unified exposure: timecycle supplies COLOUR, the frame supplies BRIGHTNESS ===
// Base bias always applies (menu brightness, carcols adapt, sun/garage dampening).
//
// CE 3.8.6 reference (HDRPostProcess.cfx, V-CE5 / PRIOR-DOC anchors):
//   EV100 = log2(fIlluminance * LIGHT_UNIT_SCALE * 100 / 330)
//   EV100 -= ((clamp(log10(fIlluminance*LIGHT_UNIT_SCALE + 1), 0.1, 5.2) - 3.0) / 2.0) * HDREyeAdaptation.z
//   EV100 = clamp(EV100, HDREyeAdaptation.x, HDREyeAdaptation.y)  // defaults 0.05..0.8
//   maxLum = 1.2 * exp2(EV100) / LIGHT_UNIT_SCALE;  return 1/maxLum
// Legacy mode 2 (r_HDREyeAdaptationMode==2): Krawczyk scene-key
//   fSceneKey = 1.03 - 2.0/(2.0 + log2(vAdaptedLum.x + 1.0))
//   fExposure = clamp(fSceneKey / vAdaptedLum.x, HDREyeAdaptation.y, HDREyeAdaptation.z)
//
// Our pipeline is LDR (A8R8G8B8 scene; no FP16 HDR target, no g-buffer
// illuminance). CE_EV100_EXPOSURE=1 enables a CE EV100-shaped formula
// calibrated for 0..1 LDR luminance (LIGHT_UNIT_SCALE_LDR). Default 0 keeps
// the CE legacy (Krawczyk) mode 2 which is unit-agnostic and matches the
// previously tuned auto-exposure behavior.
#ifndef CE_EV100_EXPOSURE
#define CE_EV100_EXPOSURE 0
#endif

float2 Tonemap_UnifiedExposure(float4 tonemapParams, float4 blackLiftParams, sampler2D lumTex)
{
	float exposure = tonemapParams.x;
	float sceneLuma = tonemapParams.z;
	if (tonemapParams.w >= 0.5)
	{
		// CryEngine-style auto-exposure. lumTex.r is the CE-style
		// temporally-adapted geometric-mean luminance (linear).
		// A zero/NaN/inf measurement (black frame, first frame after a reset,
		// broken reduce chain) must NOT drive exposure or grading: fall back to
		// the timecycle sceneLuma (c5.z) and the unmodified exposure instead.
		float lum = tex2D(lumTex, float2(0.5, 0.5)).r;
		// Validity floor widened 1e-4 -> 1e-3 (P-1.3): below 1e-3 the measured
		// key/lum pins autoExp to the window max anyway, so a single stale /
		// zero-ish sample can no longer flip the branch and step exposure by
		// base <-> base*maxE across the old 1e-4 edge. Every REAL frame
		// measurement is either ~0 (broken chain -> skip) or far above 1e-3
		// (drive the key -> unchanged); NaN/negative fail the compare, Inf
		// fails lum < 1e6, so all bad readings take the same fallback path.
		if (lum > 1e-3 && lum < 1e6)  // finite, positive measurement
		{
			// P-1.2: floor BOTH clamp bounds at the CPU minExpFloor (0.15,
			// postfx_colourfilter_modern.cpp:380). Bit-exact for every legal
			// upload (the CPU already floors minExpCfg at 0.15, so
			// max(y, 0.15) == y / max(z, 0.15) == z); a zero/stale/NaN c7.y/z
			// now lands on 0.15 instead of collapsing autoExp to 0 (black).
			float minE = max(blackLiftParams.y, 0.15);
			float maxE = max(blackLiftParams.z, 0.15);
			float autoExp;
#if CE_EV100_EXPOSURE
			// CE EV100 (LDR-calibrated): use luminance as illuminance proxy.
			// LIGHT_UNIT_SCALE_LDR chosen so lum~0.18 maps near neutral EV
			// (scene key comp then fine-tunes). HDR/LDR limit: no real
			// illuminance/g-buffer, so this is a shaped approximation.
			const float LIGHT_UNIT_SCALE_LDR = 12.0;
			float illum = lum * LIGHT_UNIT_SCALE_LDR;
			float EV100 = log2(max(illum * 100.0 / 330.0, 1e-6));
			// Scene-key compensation (CE): dark scenes lift, bright compress.
			// HDREyeAdaptation.z equivalent comes from keyStrength.
			float sceneKeyComp = ((clamp(log10(illum + 1.0), 0.1, 5.2) - 3.0) / 2.0);
			EV100 -= sceneKeyComp * saturate(blackLiftParams.w);
			// Map EV100 adaptation range to our min/max exposure window.
			// CE defaults HDREyeAdaptation.xy = (0.05, 0.8) in EV space;
			// we clamp the resulting exposure to the configured min/max instead.
			float maxLum = 1.2 * exp2(EV100) / LIGHT_UNIT_SCALE_LDR;
			autoExp = clamp(1.0 / max(maxLum, 1e-6), minE, maxE);
#else
			// CE legacy mode 2 (Krawczyk scene key), default:
			//   fSceneKey = 1.03 - 2.0/(2.0 + log2(vAdaptedLum.x + 1.0))
			//   fExposure = clamp(fSceneKey / vAdaptedLum.x, min, max)
			float key = 1.03 - 2.0 / (2.0 + log2(lum + 1.0));
			autoExp = clamp(key / lum, minE, maxE);
#endif
			exposure *= lerp(1.0, autoExp, saturate(blackLiftParams.w));
			// Grading intensity follows the measured frame, keeping day/night consistent.
			sceneLuma = saturate(lum * 2.0);
		}
	}

	// Exposure guard (P-1.1): floor matches the CPU minExpFloor exactly.
	//   - 0 / negative / stale: abs() keeps the magnitude, then the 0.15
	//     floor == the CPU's minExpFloor (postfx_colourfilter_modern.cpp:380:
	//     minExpFloor = clamp(tonemapMinExposure, 0.15, 1.0), live confirmed
	//     as [Tonemap-L1] minE=0.150). The old 1e-4 epsilon turned one bad
	//     c5.x into a near-BLACK frame; 0.15 renders a clamped frame instead.
	//     Bit-exact for every legal upload: the CPU floors exposure at 0.15
	//     (:381, :401) and the night floor tops out at 1/0.15 = 6.67, so any
	//     sent value is >= 0.15 and max(abs(e), 0.15) == e in IEEE fp.
	//   - NaN: D3D9 SM3.0 max dst, src0, src1 = (src0 >= src1) ? src0 : src1;
	//     abs(NaN)=NaN fails the compare, so max returns src1 = 0.15 (NaN is
	//     neutralised, never propagated to c*exposure).
	//   - Inf / absurd magnitude: the trailing min() caps at 64.0 (sane upper
	//     bound: every legal exposure is <= ~6.7; live gameplay sits 0.3-0.9),
	//     keeping SoftKnee's log2 and the operator pow() paths finite.
	exposure = max(abs(exposure), 0.15);
	exposure = min(exposure, 64.0);
	return float2(exposure, sceneLuma);
}

// ===========================================================================
// Shared stages - single source of truth (was: verbatim copies in
// TonemapPass.hlsl and TonemapLUT.hlsl).
// ===========================================================================

// Hable/Uncharted 2 filmic tonemapping — CryEngine base + adaptive toe
// Reference: CryEngine HDRPostProcess.cfx FilmMapping() with default HDRFilmCurve=(1,1,1,1)
// ShoStren=0.22, LinStren=0.30, LinAngle=0.10, ToeNum=0.01, ToeDenom=0.30
// ToeStren is now a uniform (c5.y) driven by timecycle scene luminance.
//
// Raw output range: [0, ~0.8] for inputs [0, 5]. The caller normalizes it to
// RAGE's white point (x = 4.0 -> ~1.0) before the sRGB encode; see main().
float3 FilmicTonemap(float3 x, float toeStrength)
{
	const float A = 0.22;          // Shoulder Strength
	const float B = 0.30;          // Linear Strength
	const float CB = 0.03;         // Linear Angle × Linear Strength (0.10 × 0.30)
	// D = toeStrength (adaptive): higher tightens the toe (solid blacks), lower
	// lifts shadows. postfx.cpp clamps it to [0.18, 0.55] before upload.
	// D appears in BOTH numerator (D*E) and denominator (D*F), so toeStrength
	// == 0 gives 0/0 == NaN at x == 0 (NaN renders black in SM3.0). More
	// important, D -> 0 is the Hable "permanent gray veil" limit: as x -> 0,
	// (A*x+CB)/(A*x+B) - E/F -> CB/B - E/F = 0.0667 (0.0915 linear after the
	// 1.372511 gain = 0.33 sRGB), lifting every dark pixel to flat gray.
	// Clamp to the SAME legal range postfx.cpp uploads ([0.18, 0.55]) instead
	// of max(..., 1e-4): bit-exact for every legal upload (the CPU clamp pins
	// the range), and a zero/stale/NaN toeStrength lands on the legal floor
	// 0.18 (SM3.0 max returns src1 for NaN) instead of the gray veil.
	const float D = clamp(toeStrength, 0.18, 0.55);
	const float E = 0.01;          // Toe Numerator
	const float F = 0.30;          // Toe Denominator
	return ((x * (A * x + CB) + D * E) / (x * (A * x + B) + D * F)) - E / F;
}

// === RAGE filmic tonemap (GTA V), selected by c8.w >= 0.5 ===
// VERIFIED against RAGE source (docs/reports/rage-source-tonemap.md):
//   f(x) = (x*(A*x + C*B) + D*E) / (x*(A*x + B) + D*F) - E/F
//   postfx.fx:2881-2891 (fullFilmicTonemap),
//   common.fxh:2194-2214 (filmicTweakedTonemap / filmicToneMap)
// Defaults (PostProcessFX.cpp:11094-11110):
//   A=0.22 B=0.30 C=0.10 D=0.20 E=0.01 F=0.30 W=4.00 (white point)
// RAGE normalizes by 1/f(W) (postfx.fx:2902, applied in common.fxh:2208-2214)
// and saturates the result. RAGE has NO highlight desaturation inside the
// tonemap - that lives in ApplyColorCorrection (postfx.fx:1651-1667) after the
// curve - so there is none here.
// UNVERIFIED (engine data, not in the source): timecycle can override A..W per
// frame (TCVAR_POSTFX_TONEMAP_FILMIC_*, PostProcessFX.cpp:7585-7634). We use
// the in-game defaults above.
// SM3.0-safe: no pow, and the caller passes max(c, 0.0) (same guard as the
// Hable path). The denominator's real roots for D=0.20 are x = -0.2434 and
// x = -1.1202, both negative and so excluded by that guard; the max() below
// is a second line of defence. An Inf pixel gives Inf/Inf = NaN, which renders
// black in SM3.0; the saturate() at the end clamps everything finite to [0,1].
float3 RageTonemap(float3 x)
{
	const float A = 0.22;
	const float B = 0.30;
	const float C = 0.10;
	const float D = 0.20;
	const float E = 0.01;
	const float F = 0.30;
	const float W = 4.00;

	const float CmulB = C * B;    // 0.03
	const float DmulE = D * E;    // 0.002
	const float DmulF = D * F;    // 0.06
	const float EdivF = E / F;    // 0.0333333

	// 1/f(W): the white-point normalization RAGE bakes into filmicParams0.z.
	// f(4.0) = 0.72859135, so ooFW = 1.372511 for the default params.
	const float fW = ((W * (A * W + CmulB) + DmulE) / (W * (A * W + B) + DmulF)) - EdivF;
	const float ooFW = 1.0 / fW;

	float3 den = max(x * (A * x + B) + DmulF, 1e-5);
	float3 num = x * (A * x + CmulB) + DmulE;
	return saturate((num / den - EdivF) * ooFW);
}

// sRGB OETF (IEC 61966-2-1), exact form (CryEngine HDRPostProcess.cfx:308):
//   c < 0.0031308 ? 12.92*c : 1.055*pow(c, 1/2.4) - 0.055
// The previous implementation was a 2-term polynomial in s = sqrt(c),
//   s * (1.063 - 0.063*s)   (A+B = 1 pins 0->0 and 1->1, monotonic on [0,1])
// which was cheap but visibly wrong: max abs error 0.021759 (5.548/255)
// against the exact curve. Measured error table (ours vs exact):
//   c      exact    approx   err (/255)
//   0.0031 0.04045  0.05928   4.80
//   0.05   0.24780  0.23454   3.38
//   0.10   0.34919  0.32985   4.93
//   0.20   0.48453  0.46279   5.54   <- max abs err 0.021759
//   0.30   0.58383  0.56333   5.23
//   0.50   0.73536  0.72015   3.88
//   0.70   0.85431  0.84527   2.30
//   0.90   0.95469  0.95175   0.75
//   1.00   1.00000  1.00000   0.00
// Slot cost (fxc, ps_3_0, Jun 2010, main entry, whole shader /Fc):
//   polynomial 124 slots (2 tex, 122 arith) -> exact 127 slots (2 tex, 125)
//   delta +3 (lg2+mul+ex2 for pow, +mad for 1.055*p-0.055, cmp-select vs the
//   sqrt's rsq+rcp+mad). <= 8-slot budget, and the error improvement
//   5.548/255 > 2/255, so the exact form is adopted.
// saturate() keeps pow's base non-negative (and is the NaN guard); the
// ternary never evaluates -0.055 at c = 0 because the linear toe is selected
// below 0.0031308.
float3 LinearToSRGB(float3 c)
{
	c = saturate(c);
	float3 lin = 12.92 * c;
	float3 pw = 1.055 * pow(c, 1.0 / 2.4) - 0.055;
	return (c < 0.0031308) ? lin : pw;
}

// Post-gamma color grading: Curves + Brightness/Contrast
// Matched from Photoshop adjustments on sunset screenshot:
//   Curves: S-curve with shadow lift (0→15/255), midtone boost, highlight compression
//   Brightness/Contrast: B=52, C=72 at 61% opacity → effective B≈0.124, C≈1.44
//
// ADAPTIVE: grading intensity scales with sceneLuma.
//   sceneLuma is the measured frame luminance (auto-exposure on, valid
//   measurement) or the timecycle value from c5.z as fallback.
//   Dark scenes (dawn/dusk, sceneLuma < 0.15) → minimal grading to avoid crushing shadows
//   Bright scenes (midday, sceneLuma > 0.35) → full Photoshop-matched grading
// gradeParams = c6 {brightness, contrast, lift, curveBlend}, passed in so this
// header stays register-free (TemporalCommon rule); FXC inlines the read.
//
// Also runs the bounded range/contrast control (grading-contrast-fix): a
// black-anchored levels stretch gated to daylight exteriors. Constants below.

// === Range/contrast control constants (docs/reports/grading-contrast-fix) ===
// Scene-luma INPUT CONTRACT (eye-adaptation lane): the c5.z sceneLuma that
// feeds rangeAmt (and PostGrade's adaptive scale) is SLEW-LIMITED on the CPU
// before upload (postfx_colourfilter_modern.cpp, ASYMMETRIC: 8.0/s up /
// 0.5/s down), so per-frame timecycle jitter can no longer snap amt between
// 0.00 and 1.00 buckets - the window crossing takes >= 0.36 s of real travel,
// and camera-turn content changes can only brighten fast, never darken fast.
// Constants and receipt ([Contrast] mirror) unchanged.
// DARKENING-DISABLE 2027-01-01: both the slew and rangeAmt are now killed
// (kSceneAdaptKillSwitch / kTonemapRangeKill = 1) - the paragraph above is the
// retained design, see docs/reports/darkening-disable.md.
// Scene-luma window: full strength only on daylight EXTERIOR frames.
//   <= kTonemapRangeLo : exact identity - night (sceneLuma ~0.02-0.15),
//                       dawn (~0.10), interiors/tunnels and cutscenes (the
//                       game zeroes timecyc ambient+directional there), and
//                       the identity-grade bypass (CPU forces sceneLuma=0).
//                       The accepted night baseline and the cutscene pin are
//                       therefore untouched bit-for-bit by this stage.
//   >= kTonemapRangeHi : full strength - day exterior sceneLuma ~0.50+ (read
//                       off the logged gradeCurve 0.35-0.37 == 0.20 +
//                       sceneLuma*0.30 in [Tonemap] VAL).
// C++ mirrors these for the [Contrast] receipt in
// postfx_colourfilter_modern.cpp (the two sets MUST stay in sync - the
// receipt is the operator's half of the contract).
const float kTonemapRangeLo    = 0.28; // at/below: identity
const float kTonemapRangeHi    = 0.46; // at/above: full strength
const float kTonemapRangeBlack = 0.05; // black point at full strength
const float kTonemapRangeGain  = 0.45; // extra gain at full strength (1.45x)

// === DARKENING-DISABLE (docs/reports/darkening-disable.md) ==================
// The scene-luma-driven levels stretch snapped amt 0.00 <-> 1.00 while driving
// (live log 14:09:32.339..703: amt 0.15 -> 0.98 in 364 ms = a global
// brightness/contrast step at a garage exit). Hard OFF: rangeAmt is the
// constant 0.0 so the stage is the exact IEEE identity (c - 0) * 1 == c -
// night/cutscene/identity-grade were already amt=0 and stay bit-exact.
// C++ mirror: kSceneAdaptKillSwitch (postfx_luminance.cpp, false-mirror of
// this define: the [Contrast]/[Sat] receipts print amt=0.00 killed=1).
// Re-enable: set to 0 AND flip kSceneAdaptKillSwitch to false together.
#define kTonemapRangeKill 1

// hueOp    : 0.5+ runs the HUE-PRESERVING levels path, 0.0 the original
//            per-channel path (see the branch below). Uploaded per draw so
//            operator 2 (ACES 2.0, the shipped default) can carry the chroma
//            compensation intrinsically while operators 0/1/3/4/5/6 stay
//            BYTE-IDENTICAL to the pre-change shader (TonemapPass passes a
//            literal 0.0f; TonemapLUT passes opParams.x == 2.0).
// chromaSat: luma-preserving saturation trim, c9.z, default 1.0 = neutral.
//            0 / negative reads back as neutral so an uninitialised c9 can
//            never grey the frame; only the hueOp path consults it.
float3 PostGrade(float3 c, float sceneLuma, float4 gradeParams, float hueOp, float chromaSat)
{
	float brightness = gradeParams.x;
	float contrast   = gradeParams.y;
	float lift       = gradeParams.z;
	float curveBlend = gradeParams.w;

	// Finite clamps on the grade inputs (NaN fails the compare and lands on
	// the bound; Inf is capped) so a stale/poisoned c6 or c5.z cannot drive
	// the four grade terms with non-finite values. Every bound brackets the
	// CPU's computed range, so legal uploads are bit-exact:
	//   brightness [0.02, 0.07], contrast [1.10, 1.40], lift [0, 0.035],
	//   curveBlend [0.20, 0.50] (postfx_colourfilter_modern.cpp:463-492,
	//   cutscene pins :504-510), sceneLuma [0, 1] ("normalized 0-1", :452).
	brightness = clamp(brightness, 0.0, 1.0);
	contrast   = clamp(contrast,   0.0, 4.0);
	lift       = clamp(lift,       0.0, 1.0);
	curveBlend = clamp(curveBlend, 0.0, 1.0);
	// sceneLuma only feeds `adaptive` below, which saturates anyway, so this
	// clamp is provably identity there for any value in (-inf, +inf); it also
	// makes the NaN fallback explicit (0 = no adaptive grading).
	sceneLuma  = clamp(sceneLuma,  0.0, 1.0);

	// Adaptive scale: ramps 0→1 as sceneLuma goes 0.04→0.30
	// Below 0.04 → no grading (identity). Above 0.30 → full grading.
	// Dawn (~0.10) gets ~25% grading — enough for color pop without crushing shadows
	float adaptive = saturate((sceneLuma - 0.04) / 0.26);

	// Lerp each param toward identity (no-op) for dark scenes
	float b = brightness * adaptive;           // identity: 0.0
	float ct = lerp(1.0, contrast, adaptive);  // identity: 1.0
	float lf = lift * adaptive;                // identity: 0.0
	float cb = curveBlend * adaptive;          // identity: 0.0

	// === Range amount: computed ONCE, shared by both paths (same value, same
	// IEEE expression as before, so the per-channel path is bit-identical). ===
#if kTonemapRangeKill
	// DARKENING-DISABLE: scene-luma-driven stretch killed -> constant 0
	// (identity: (c - 0) * 1 == c in IEEE fp).
	float rangeAmt = 0.0;
#else
	float rangeAmt = saturate((sceneLuma - kTonemapRangeLo) * (1.0 / (kTonemapRangeHi - kTonemapRangeLo)));
#endif

	// === HUE-PRESERVING LEVELS (hueOp > 0.5) =================================
	// docs/reports/yellow-foliage-drab.md - the per-channel chain below
	// ROTATES hue: lift, S-curve, pivot contrast and the black-point stretch
	// each act on R/G/B independently, so the weakest channel of a low-blue
	// albedo (olive/dry: R~=G, B < R/4) is crushed first. Olive
	// (0.60,0.57,0.12)x0.78 enters this stage at B/R 0.26 and leaves the
	// per-channel path at 0.04 - saturated yellow, B one code off zero.
	// Fix: run the SAME scalar tone curve on LUMA and rescale RGB by the
	// luma ratio, so hue and chroma RATIOS survive exactly while the luma
	// transfer (lift / S-curve / pivot contrast / black point / gain) - i.e.
	// the contrast and level range - is the very same curve.
	//   lin -> lift -> S-curve -> pivot contrast -> range stretch -> rescale
	// Contracts preserved:
	//   * neutral pixels: lin == l to ~1e-8 (weights sum to 1.0), `l != lin`
	//     fails, the rescale is skipped -> greys stay bit-identical;
	//   * amt == 0 (night / interior / cutscene, sceneLuma <= kTonemapRangeLo)
	//     the range term is exactly `l * 1.0` -> the stage is an exact
	//     identity there, same as the per-channel path (night baseline);
	//   * operators 0/1/3/4/5/6 never enter this branch (hueOp == 0).
	if(hueOp > 0.5f)
	{
		const float3 kLumaW = float3(0.299, 0.587, 0.114);
		float lin = dot(c, kLumaW);
		float l = lin;
		l = l + lf * (1.0 - l);                                  // shadow lift
		l = l + cb * (l * l * (3.0 - 2.0 * l) - l);              // S-curve
		l = (l - 0.5) * ct + 0.5 + b;                            // pivot contrast
		l = (l - kTonemapRangeBlack * rangeAmt) * (1.0 + kTonemapRangeGain * rangeAmt);
		l = saturate(l);
		// Rescale RGB by the luma ratio. Divide guard: every legal near-black
		// pixel reaches l == 0 here (lift ~0.012 -> pivot contrast < 0 ->
		// negative), so the ratio is 0 and the pixel stays black instead of
		// dividing a tiny lin; max(lin,1e-4) only covers non-finite garbage.
		if(l != lin)
			c = c * (l / max(lin, 1e-4));
		// Luma-preserving saturation trim (c9.z). Neutral (1.0) is skipped
		// outright so the default is a bit-exact no-op.
		if(chromaSat > 0.0f && chromaSat != 1.0f)
		{
			float ls = dot(c, kLumaW);
			c = ls + (c - ls) * chromaSat;
		}
		return saturate(c);
	}

	// ---- original per-channel path (operators 0/1/3/4/5/6: byte-identical) ----
	// Shadow lift: raise blacks from 0 to ~lift value
	c = c + lf * (1.0 - c);

	// S-curve: smoothstep-based contrast enhancement
	float3 s = c * c * (3.0 - 2.0 * c);
	c = lerp(c, s, cb);

	// Brightness/Contrast (Photoshop non-legacy mode)
	c = (c - 0.5) * ct + 0.5;
	c += b;

	// === Bounded range/contrast control (docs/reports/grading-contrast-fix) ===
	// The graded image sat entirely BELOW mid-grey (day mean 65.6, p95 90.9
	// of 255 vs film refs 81.8/129.5), so a pivot-0.5 contrast step (the ct
	// above) can only DARKEN it: every level the refs gain lives between the
	// black point and ~0.7, none of it above 0.5. This stage is a linear
	// LEVELS stretch instead - pivot at the black point, constant gain above:
	//     out = (c - black*amt) * (1 + gain*amt)
	// A linear map PRESERVES contrast (std scales with the gain, no knee, no
	// crush), re-grounds the floor the lift just raised (p5 stays ~14-33),
	// and lifts mids/p95 by the same factor (target mean 75-82, p95
	// 110-129). Bounded: amt in [0,1] -> black <= 0.05, gain <= 1.45, final
	// saturate clamps the top. Identity when amt == 0: (c - 0) * 1 == c in
	// IEEE fp, so night / dawn / interior / cutscene / identity-grade render
	// bit-exact (night A/B: control is identity at night BY CONSTRUCTION,
	// see kTonemapRangeLo above). Mirrored receipt: [Contrast] ...
	// (rangeAmt itself is computed above, before the hueOp branch.)
	c = (c - kTonemapRangeBlack * rangeAmt) * (1.0 + kTonemapRangeGain * rangeAmt);

	return saturate(c);
}

// Soft-knee highlight compression: gracefully compress values above 1.0
// Prevents hard clamping of extreme highlights (sun disc, specular hot-spots).
// At x=1: y=1 (continuous). At x=5: y≈2.05. At x=50: y≈3.54.
// This spreads out extreme values so the filmic curve can distinguish them.
// Exact algebraic reduction (no approximation):
//   r = max(x-1,0) => 1+0.65*ln(1+r) == 0.65*ln(max(x,1)) == 0.4505612*log2(max(x,1))
//   and for x >= 1, 0.65*ln(x) <= x-1, so min(x, ...) only bites below 1 where the
//   log term is exactly 0 (min picks x). Hence the min stays but drops the r/sub/add.
// 4 slots/channel (max, lg2, mad, min) vs 6 for the log(1+r) form. A rational
// approximation of the log is NOT cheaper on ps_3_0: rcp and lg2 are both 1 slot,
// so a [1/1] or [2/2] rational costs 5-6 slots/channel and loses the exact tail.
float3 SoftKnee(float3 x)
{
	// P-4.5 finite bound before the log: legal inputs are <= 64 (8-bit front
	// buffer * the 64.0 exposure cap), so max/min below are bit-exact there.
	// They only catch garbage: Inf used to make log2 = Inf -> 1+0.45*Inf =
	// Inf -> FilmicTonemap(Inf) = Inf/Inf = NaN -> black pixel. max(x, 0)
	// first neutralises NaN (fails the compare -> 0) and negatives, so the
	// subsequent min sees only finite/Inf values regardless of operand order.
	x = max(x, 0.0);
	x = min(x, 1e6);
	return min(x, 1.0 + 0.4505612 * log2(max(x, 1.0)));
}

// Filmic color grading based on Xbox press kit analysis
// Matches the original SA rendering intent: warm shadows, warm highlights,
// mid-tone saturation peak, highlight desaturation.
// Everything here is driven by the pixel's own luma, not the scene luma, so
// there is no sceneLuma parameter (the old one was unused).
float3 FilmicGrading(float3 c)
{
	float luma = dot(c, float3(0.299, 0.587, 0.114));

	// 1. Warm shadow tinting (Xbox: +3.9% warmth in shadows)
	// Shadows are warm brown/orange, NOT blue
	float3 warmShadow = float3(1.15, 0.95, 0.85);
	float shadowFactor = 1.0 - smoothstep(0.0, 0.3, luma);
	c *= lerp(float3(1.0, 1.0, 1.0), warmShadow, shadowFactor * 0.3);

	// 2. Warm highlight tinting (Xbox: +11.8% warmth in highlights)
	// Highlights are warm golden, NOT cool blue
	float3 warmHighlight = float3(1.1, 1.02, 0.9);
	float highlightFactor = smoothstep(0.5, 1.0, luma);
	c *= lerp(float3(1.0, 1.0, 1.0), warmHighlight, highlightFactor * 0.2);

	// 3. Mid-tone saturation boost (Xbox: peaks at 0.484 in mids)
	// Saturation follows classic film curve: low in shadows, peak in mids, low in highlights
	float midToneFactor = smoothstep(0.1, 0.4, luma) * (1.0 - smoothstep(0.6, 0.9, luma));
	float3 desaturated = float3(luma, luma, luma);
	c = lerp(c, lerp(desaturated, c, 1.3), midToneFactor * 0.15);

	// 4. Highlight desaturation (Xbox: 0.244 in highlights vs 0.484 in mids)
	// Bright areas desaturate, simulating overexposure/haze
	float highlightDesat = smoothstep(0.7, 1.0, luma);
	c = lerp(c, float3(luma, luma, luma), highlightDesat * 0.2);

	return saturate(c);
}

// === User pivot curve (c8) — applied at the output, Photoshop-style ===
// Region below the mid pivot is driven by Curve Intensity Lows (negative
// darkens shadows, positive lifts them); region above mid by Curve Intensity
// Highs (negative pulls highlights down, positive boosts). The pivot itself
// anchors at gain 1.0 from BOTH sides (continuity: x/m == 1 and
// (x-m)/(1-m) == 0 evaluate exactly at the pivot).
// Implemented as a per-channel gain ramp:  out = x * gain(x).
//
// Branchless: the two region gains are masked by saturate() ramps instead of
// if/else chains (no per-channel dynamic branches, no divergence):
//   x <= m:  saturate(x/m) == x/m   -> low term active,  (x-m)/(1-m) <= 0 -> 0
//   x >  m:  saturate(x/m) == 1     -> low term 0,       high ramp active
//   gain = 1 + lows*(1 - saturate(x/m)) + highs*saturate((x-m)/(1-m))
// The denominators are epsilon-guarded (m clamped into [1e-5, 1-1e-5]), which
// reproduces the old m~0 / m~1 special cases (gain ramps 1 -> 1+highs, resp.
// 1+lows -> 1) to within 1e-5 at the guarded extreme.
// With lows == highs == 0 (the default) the gain is exactly 1.0, so the curve
// stays a bit-exact passthrough (x * 1.0 == x in IEEE fp) with no branch.
// An `if (lows == 0 && highs == 0) return c;` early-out was measured and is a
// pessimisation on ps_3_0: fxc flattens the uniform test, so the shader grows to
// 118 slots and the identity path skips nothing. Do not re-add it.
//
// curveParams = c8 {curveLows, curveHighs, curveMid, selector}, passed in so
// this header stays register-free (TemporalCommon rule); FXC inlines the read.
//
// dither is the 1-LSB output dither (see DitherThreshold above), added AFTER the
// gain so its amplitude is exactly one 8-bit step whatever the pivot does. It
// is folded into the final multiply (`mad oC0.xyz, r0, r1, dither`), so it
// costs no extra slot here; with TONEMAP_OUTPUT_DITHER 0 the expression is the
// original `c * gain` and the asm is unchanged.
float3 PivotCurve(float3 c, float dither, float4 curveParams)
{
	// Finite clamps (P-1 hygiene): the legal c8 contract is lows/highs in
	// [-1, 1] (TonemapPass.hlsl c8 docs) so these are bit-exact for every
	// legal upload; a NaN/Inf stale c8.x/y lands on the bound instead of
	// poisoning the gain (NaN gain would render black on ps_3_0).
	float lows  = clamp(curveParams.x, -1.0, 1.0);
	float highs = clamp(curveParams.y, -1.0, 1.0);
	float m     = saturate(curveParams.z);

	float invM  = 1.0 / max(m, 1e-5);
	float inv1M = 1.0 / max(1.0 - m, 1e-5);
	// NOTE (T6 lane): uploading invM/inv1M from postfx (e.g. in c8.z/w) was
	// measured at a 7-slot win, but it is C++ work and NOT implemented here.
	// c8.w now selects the RAGE tonemap operator (see TonemapPass main), so if
	// that upload ever lands, move the operator selector first (c9.x is the
	// natural home: TonemapLUT already uses it for its operator index).

	float3 t = saturate(c * invM);             // 0..1 below the pivot, 1 above
	float3 u = saturate((c - m) * inv1M);      // 0 below the pivot, 0..1 above
	float3 gain = (1.0 + lows) - lows * t;     // low side: (1+lows)@0 -> 1@m
	gain += highs * u;                        // high side: 1@m -> (1+highs)@1
#if TONEMAP_OUTPUT_DITHER
	return c * gain + dither;                  // mad: the dither is free here
#else
	return c * gain;
#endif
}

// ===========================================================================
// Vignette-shaped darkening stage - THE darkening shaper (report:
// docs/reports/vignette-darkening.md).
// ---------------------------------------------------------------------------
// Shared by TonemapPass.hlsl (operator 0) and TonemapLUT.hlsl (operators
// 1-6, including the shipped ACES 2.0 default) at the SAME chain position:
// after the black-lift, BEFORE the pivot curve + output dither (so the dither
// keeps its exact +/-0.5 LSB amplitude and the pivot curve stays the final
// output stage).
//   * Geometry + formula: VignetteCommon.hlsli (VignetteMaskInscribed) - ONE
//     owner, no duplicate vignette math in either entry.
//   * vigParams (c4) = {strength, invU, invV, aspect}; strength 0 -> the
//     multiply is `color * 1.0` == colour (bit-exact identity), and inside
//     the inscribed clean circle the mask is exactly 0 -> the centre of the
//     screen is never darkened.
//   * Do NOT move this before the sRGB encode: the mask shapes the
//     display-referred darkening we apply (the same domain the IV grade
//     vignette multiplied in), so the perceptual falloff is even.
// ===========================================================================
float3 Tonemap_VignetteDarkening(float3 c, float2 uv, float4 vignetteParams)
{
	return VignetteDarken(c, uv, vignetteParams);
}

#endif // TONEMAP_HLSLI_INCLUDED
