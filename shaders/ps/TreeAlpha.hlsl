// =============================================================================
// TreeAlpha.hlsl - console tree lighting + alpha-test override (W7-5a)
//
// Profile: ps_3_0 (fast_build compiles every shaders/ps/*.hlsl at ps_3_0 with
// entry `main` - no build-script change needed for this file).
//
// WHAT THIS IS
//   Port of FusionFix's OverrideTreeAlpha / PREF_TREEALPHA + PREF_TREE_LIGHTING
//   into skygfx's forward building pipe. FF's shader side is, in
//   gta_treesPS1.asm:
//       mul_sat r0.w, r0.w, c221_abs.w      // saturate(alpha * alphamul)
//       add  r20.x, r0.w, -c2.y             // ... vs threshold
//       cmp  ...                            // cutout gate
//   with c221.w = the profile's alphamul (PC 0.625 / PC+ 1.0 / Console 4.0)
//   and c223.x = the tree-lighting profile (PC 0 / PC+ 1 / Console 2).
//
// HOW THE GATE IS SPLIT (see treeWind.cpp TreeAlpha_ApplyAlphaRef / _Upload)
//   * The CPU moved the fixed-function ALPHAREF by 1/alphamul
//     (ref' = round(baseRef/mul)). Because the FFP alpha test runs on THIS
//     shader's output alpha, `a_out >= ref'/255` is the same inequality as
//     FF's `saturate(a_out * mul) >= baseRef/255` - the cutout moves exactly
//     like FF's, in EVERY building pipe. (The PS itself binds for Console in
//     every pipe; for profile Off/PC/PC+ it auto-binds only for TAC_FADED
//     foliage in the PBR pipe - see BIND CONTRACT.)
//   * The clip below re-evaluates FF's own expression - scaled alpha
//     a = mul * a_out vs the ORIGINAL (unscaled) ref - so a pass that resets
//     ALPHAREF mid-cb still gets FF's threshold. It is the same inequality as
//     the FFP half: a_out >= ref'/255 with ref' = round(ref*255/mul) differs
//     from a >= ref only by that rounding (<= 1 LSB). Equality passes, which
//     matches a GREATEREQUAL FFP test.
//   * Output alpha stays UNSCALED (unlike FF, which blends with the scaled
//     alpha): tree translucency in the blend path keeps today's look -
//     deliberate deviation, documented in treeWind.h. The soft bands are the
//     exceptions: Console remaps alpha inside [kCutoutBandLo, kCutoutBandHi];
//     auto mode lifts sub-ref dither survivors just above the FFP ref so the
//     fixed-function test does not re-cut them.
//
// PER-MATERIAL REF (T0): the clip below already uses the MATERIAL's own
//   reference - treeAlpha.y is the FFP ALPHAREF captured per atomic
//   (s_alphaBaseRef -> TreeAlpha_Upload), never a fixed 0x60. The fixed
//   GREATER @ 0x60 lives in the C++ TAC alpha policy (vehiclePipe.cpp), which
//   decides WHICH ref reaches the FFP state; this PS hardcodes no ref. c0 is
//   {colorScale, -, -, -} and c1 is {alphamul, alphaRef, profile, mipTexel},
//   so there is no other ref register to read. ref == 0: the PS clip (a < 0) is
//   the looser half and would keep a == 0 texels, but the FFP test is final
//   and treeAlpha_clampRef floors its ref at 1/255 - invisible texels are
//   still cut there.
//
// SOFT CUTOUT BAND (V4-05 / V7 T2 / VEG-09 auto mode)
//   TWO modes, selected by c1.z (see BIND CONTRACT):
//   CONSOLE (c1.z > 1.5): the original band below - doubled coverage band
//     0.1..0.75, 2x2 stipple, alpha remap. Kept bit-identical to before.
//   AUTO (c1.z <= 1.5, TAC_FADED foliage in PBR, profile Off/PC/PC+): the
//     fixed FFP ref (e.g. 100/255 = 0.392) sits above the old band's upper
//     bound (0.375), so that band is empty for foliage and mip-averaged alpha
//     erodes. The auto branch therefore dithers a REF-RELATIVE coverage:
//       cov = saturate(a / ref)          1.0 at the threshold
//       keep pixel iff cov >= bayer4x4(vpos)   (ordered, deterministic)
//     Sub-threshold texels survive with probability alpha/ref, so the average
//     coverage follows the mip alpha instead of flipping per texel. Survivors
//     below ref are lifted to just above the FFP ref (ref/alphamul + 2/255)
//     so the fixed-function test (GREATEREQUAL at round(ref*255/alphamul))
//     does not re-cut the stipple. ref==0 is guarded (max(ref,1e-4)).
//
// MIP BOOST (Q28, config key treeAlphaMipBoost, default 0 = off)
//   H1 (tree-edge-speckle-analysis §3): the fixed FFP ref 100/255 = 0.392
//   sits above the leaf textures' mean alpha (planta256 0.278, kb_ivy2_256
//   0.490), so as the camera minifies a leaf card the mip-averaged alpha
//   falls under the ref and whole clusters erode/speckle. When c1.w carries
//   the texture's texel size, the AUTO branch estimates the mip level from
//   the screen-space UV footprint (ddx/ddy of TEXCOORD0, the same implicit
//   derivatives tex2D above used to pick its mip) and lowers the effective
//   threshold for the coverage dither:
//       lod   = max(0, 0.5 * log2(max(|ddx(uv)|^2, |ddy(uv)|^2) * ts^2))
//       boost = min(1 + kMipBoost * lod, kMipBoostMax)
//       cov   = saturate(a / max(ref / boost, 1e-4))
//   At lod 0 boost is exactly 1.0 -> ref/boost == ref (bit-identical to the
//   pre-Q28 auto branch). Higher mips keep more sub-ref texels (the existing
//   lift below still clears the FFP test), so distant foliage stays dense
//   instead of vanishing. c1.w == 0 makes lod 0 / boost 1.0 mathematically,
//   so the off state is value-identical. The lift test and the FFP threshold
//   still use the ORIGINAL ref (c1.y). Only the AUTO branch (profile < 2,
//   PBR TAC_FADED foliage) reads boost; Console lighting and OPAQUE/CUTOUT
//   paths are untouched.
#define kMipBoost	0.5	// effective-ref reduction per mip level (0 = off)
#define kMipBoostMax	4.0	// cap: effRef floor = ref/4 (never cuts holes open)

// ALPHA OPACITY FLOOR (T1, teal distant trees - yellow-decals-teals-recon.md
// §5.2 T1): on TAC_FADED *blend* foliage the AUTO branch fixes the CUT
// (coverage dither) and lifts survivors over the FFP ref (~0.40), but that
// lift is also the BLEND opacity - a distant canopy pixel renders ~40% leaf +
// ~60% blue sky / cyan HeightFog background = turquoise, while near cards
// (mip 0, tex.a ~ 1) are opaque green. Q28's mipBoost raises coverage only,
// never output opacity. The fix floors the OUTPUT alpha on the AUTO branch
// with the same minification signal the coverage dither already computes:
//     aOut = max(aOut, kAlphaOpacityFloor * saturate(mipLod))    // 0.70
//   * mipLod == 0 (near cards, and ALWAYS when treeAlphaMipBoost is off /
//     c1.w == 0, which forces mipFoot 0 -> lod 0) -> weight 0 -> the floor
//     term is gated off (`if(aFloorW > 0.0)`), so aOut is untouched by any FP
//     op: byte-identical to the pre-fix path on near trees and on every
//     boost-off run.
//   * minified cards ramp the floor linearly over the first mip level and
//     hold 0.70 beyond -> distant blend foliage trends opaque (leaf coverage
//     dominant) instead of 40% leaf + 60% sky.
// Raising alpha only makes MORE pixels clear the FFP GREATEREQUAL test, never
// fewer, so no previously-kept pixel can be re-cut and the blend gets denser,
// not sparser. AUTO branch only (TAC_FADED PBR foliage): Console (c1.z > 1.5),
// OPAQUE/CUTOUT textures and the SFX_SOFT_CUTOUT==0 binary-cut path are
// untouched. SM3.0 ops only (max/saturate/mul), no new registers.
#define kAlphaOpacityFloor	0.70	// T1: min blend opacity on minified AUTO foliage

// NIGHT DISTANCE DIM (docs/reports/tree-night-brightness.md - distant trees
// too bright at night, "distance ones should be darkest"):
//   At night the building-pipe ambient is NOT dimmed (the all-mesh day-cap,
//   buildingPipe.cpp bldDnBalanceClamped, is skipped at full night and the
//   VanillaGuard raises buildingAmbient to the timecycle ambientObj column,
//   live log 00:41: raw=(0.014,0.048,0.048) final=(0.796,0.748,0.722) while
//   the night sky luminance is 0.059). buildingPBRVS then blends the low
//   night prelight (<=0.275) with that ambient through the headroom compress,
//   giving vcol ~0.75..0.95 - nearly day-lit. Near cards (mip 0, texel alpha
//   ~1) are saved by their dark leaf albedo, but a MINIFIED card is a
//   bilinear average of leaf texels and their alpha=0 padding, so it carries
//   a pale albedo AND full vcol -> the far band reads pale/self-lit against a
//   near-black sky. Same minification signal the opacity floor already uses
//   (mipLod), multiplied by the day/night weight from c0.y:
//       dimW = saturate(mipLod) * saturate(c0.y)     // c0.y = DN balance
//       vcol.rgb *= lerp(1.0, kNightFarDim, dimW)    // AUTO branch only
//   * c0.y == 0 (day, and every caller that does not upload it - today's
//     c0 = {colorScale,0,0,0}) -> dimW 0 -> gated off, vcol untouched,
//     byte-identical to the pre-fix path (and the whole day look is
//     unchanged: the upload is only non-zero while the DN balance > 0).
//   * mipLod == 0 (near cards, and every treeAlphaMipBoost-off run where
//     c1.w == 0 forces mipLod 0) -> dimW 0 -> gated off, byte-identical:
//     near trees keep the accepted night look.
//   * multiplicative only: the leaf hue is preserved (darker green, never
//     black / desaturated); alpha (aOut) is untouched - density does not
//     change.
//   * AUTO branch only (TAC_FADED PBR foliage, profile < 2): Console
//     (c1.z > 1.5) and the SFX_SOFT_CUTOUT==0 path (no minification signal)
//     keep aFloorW 0 -> no-op. SM3.0 ops only (saturate/mul/lerp), no new
//     registers (c0.y was documented unused).
#define kNightFarDim	0.35	// night output-light scale at full minification

// SOFT CUTOUT BAND (console path - original)
//   The old gate was binary: one texel either survived at full alpha or died.
//   On mips the leaf-card alpha averages toward the ref, so whole clusters of
//   texels flip between frames as the camera moves - the classic cutout edge
//   shimmer on distant canopies. This version keeps the threshold and spends
//   the transition on a band instead of a step:
//     a    = c1.x * aOut   FF's scaled cutout alpha (mul_sat omitted - it can
//                              only matter at a >= 1, where every ref <= 1
//                              passes). c1.x is the alphamul; aOut folds
//                              c0.x/COLOR0.a in.
//     a < c1.y                hard clip - c1.y is the ORIGINAL ref and
//                              equality PASSES, exactly like GREATEREQUAL on
//                              ref/mul (gate-split note above).
//     aCov = 2 * a            RAGE's SM4+ coverage convention (V4), which
//                              doubles before testing. BAND ONLY: the FFP test
//                              this models has no doubling, so the hard clip
//                              must not use it (using it made the clip 2x
//                              looser than the FFP gate - the old 1-LSB claim
//                              was false).
//     band = saturate((aCov - kCutoutBandLo) / (kCutoutBandHi - kCutoutBandLo))
//                             in-band pixels are 2x2-stippled
//                             (SSAIsOpaquePixelFrac, RAGE V8-V9) and the
//                             survivors return the remapped alpha instead of
//                             the full one - dithered coverage, no MSAA.
//   The band 0.1..0.75 is the vegetation alpha survey's range (veg-V7-alpha.md
//   V8, RAGE treeAlphaRange) and is defined in that DOUBLED space; CE only
//   does a plain clip, so this follows RAGE. Because the clip now ends at the
//   FFP ref, the band is empty when ref >= kCutoutBandHi/2 (0.375) - the same
//   property RAGE has for an AlphaTest above the band's midpoint, since its
//   clip and band compare the same doubled value.
//   The FFP alpha test still runs afterwards on the returned alpha at
//   ref/alphamul (treeWind.cpp), so it remains the final gate - the band can
//   only soften pixels, never admit ones the FFP test would cut.
//
// BIND CONTRACT (two bind reasons, one PS)
//   TreeAlpha_Active (treeWind.cpp) admits this PS only for a real tree atomic
//   with the feature enabled, plus either:
//     * profile >= 2 (Console): every building pipe, console lighting branch
//       (c1.z >= 1.5 below) - the pre-existing bind;
//     * profile < 2 (Off/PC/PC+): AUTO soft-cutout, PBR building pipe ONLY,
//       TAC_FADED (alpha-soft) foliage textures. OPAQUE/CUTOUT textures and
//       non-foliage atomics are not bound (classic FFP cutout stays) and
//       legacyFaithful keeps its bypass. PC/PC+ still scale the CPU ref by
//       alphamul; the PS only adds the soft band.
//   c1.z carries TreeAlpha_profile (0/1/2). The shader reads it:
//     c1.z > 1.5  -> Console lighting + V4-01 back-light + ambient floor
//     c1.z <= 1.5 -> auto soft-cutout only, lighting is the simple contract
//                    (vcol = COLOR0, no flatten/lift/back-light/floor)
//   c1.w is the MIP-BOOST TEXEL SCALE (treeAlphaMipBoost, Q28):
//     0.0    = off (default; treeWind.cpp uploads exactly 0 -> today's path)
//     > 0.5  = the material texture's texel size in pixels (e.g. 128), which
//              turns on the mip-level cutout-ref compensation in the AUTO
//              branch only (see MIP BOOST below). Console (c1.z > 1.5) and the
//              SFX_SOFT_CUTOUT==0 hard-clip variant never read it.
//   The bind decision still lives in TreeAlpha_Active, not in a register test.
//
// LIGHTING (Console only)
//   FF's "Console Tree Lighting" block (half-lambert wrap + tree ambient
//   desaturation) lives in IV's deferred_lightingPS1 - there is no deferred
//   renderer in this forward pipe, so the visible outcome is approximated:
//   flatten the vertex lighting toward its luminance, lift it a little toward
//   unlit, then clamp the result UP to the scene ambient (c24) so a canopy can
//   never shade darker than the world around it. V4-01 back-lighting is
//   inserted between the lift and the floor (see LEAF BACK-LIGHTING).
//   Constants are named tunables
//   below (first launch tunes them by eye; nothing here runs unless the user
//   picks the Console profile).
//
//   AMBIENT FLOOR INVARIANT: after lighting, rgb >= floor(c24). c24 carries
//   GetTimecycleAmbientPBR() - the same value the PBR building path uploads -
//   and TreeAlpha_Upload (treeWind.cpp) applies the SAME 0.02-luminance guard
//   that path applies, so the tree and the world can never disagree about the
//   ambient. The floor is a per-channel max, not an add: the VS prelight
//   already folds the ambient in on most meshes, so adding would double-count
//   it on lit faces while max is a no-op there and only rescues the shadow
//   side (the black-canopy defect).
//   The floor is ALSO rebuilt inside this PS (same additive 0.02 Rec.709 law),
//   so the invariant holds even when c24 is stale/zero at the draw - e.g. a
//   register another pass owned, or the first frame before
//   CustomBuildingPipeline__Update sets buildingAmbient. On a healthy upload
//   the rebuild is a no-op (the uploaded value is already above the floor).
//
// LEAF BACK-LIGHTING (V4-01) - two-sided normal flip, RAGE formula
//   RAGE flips the shading normal toward the light for two-sided leaves
//   (dir.fxh:96-103) and tints the light on the back face by
//   lerp(albedo, 1, 0.5) (dir.fxh:158-172). This PS does the same after cutout:
//     N    = world normal        TEXCOORD1 (buildingPBRVS already writes
//                                WorldNormal there; no PS2/Xbox VS does)
//     L    = toward the sun      -c12 = -REG_directDir (directDir is the
//                                direction the light TRAVELS, so L = -it)
//     b    = NdotL < 0 ? -1 : +1  RAGE's flip sign
//     NdL  = saturate(NdotL * b)  light on the flipped normal = |NdotL|
//     back = (b < 0) ? 1 : 0      only faces turned away from the light
//     tint = lerp(tex.rgb, 1, 0.5) leaf albedo, NOT white (:172)
//     vcol.rgb += back * NdL * c5.rgb * tint
//   c5 (REG_directCol) is the sun colour the building paths upload together
//   with c12, so the back side receives the SAME light as the front side.
//   buildingPBRVS's live-sun term is max(0, NdotL) (:112) - exactly 0 on this
//   side - so the addition is the missing half, not double lighting. Front
//   faces (b > 0) add exactly 0: bit-identical to before this change.
//
//   PATH GATE: a wrong normal must never tint a tree, and only the PBR VS has
//   one at all (PS2's VSs have no NORMAL stream; Xbox's TEXCOORD1 is an env
//   UV). That same VS exports SunDir = -normalize(c12) in TEXCOORD4, so the
//   term only runs when dot(TEXCOORD4.xyz, L) > 0.9 - true exactly on the
//   buildingPBRVS path, false for the PS2/Xbox binds (their TEXCOORD4 is not
//   written). Degenerate/NaN N or L also disables it (length guards).
//   RESIDUAL: on a non-PBR bind an unwritten TEXCOORD4 can still hold a stale
//   value from an earlier PBR/vehicle draw. Closing that fully needs the VS
//   plumbing lane (O3-VEG-08) to make every bound VS write a defined normal.
//   Baked prelight can also already contain sun on a back face - the tinted
//   addition may over-brighten there; the final saturate() clips and
//   kBackLight tunes it.
//
//   V4-02 (leaf SSS transport) stays NOT IMPLEMENTABLE here: it needs a
//   shadow-map thickness estimate and the forward tree path has no shadow
//   map. VFACE is not a substitute for the flip - it faces the camera, not
//   the light.
//
// ALPHA SOURCE (aOut) - COLOR0.a is meaningful, no vertex-alpha fallback
//   aOut = tex.a * COLOR0.a * colorScale.x is the cutout alpha (vcol.a is
//   never modified below). The FFP alpha test consumes the RETURNED alpha:
//   aOut outside the soft band, aOut * band inside it. Every VS that can be
//   bound with this PS writes COLOR0.a from the vertex prelight alpha:
//     ps2BuildingVS      (Day.a*dayparam.a + Night.a*nightparam.a) * matCol.a
//                        / colorScale
//     ps2BuildingWindVS  same, but the day alpha is first folded into the night
//                        alpha (day alpha is the wind mask): Night.a *
//                        (dayparam.a + nightparam.a) * matCol.a / colorScale
//     xboxBuildingVS     prelight.a * surfDiff * matCol.a
//     xboxBuildingWindVS same, with the day alpha first folded into the night
//                        alpha (day alpha is the wind mask)
//     buildingPBRVS      saturate(prelight.a * surfDiff) * matCol.a
//   So aOut carries the mesh's baked cutout alpha times the material alpha.
//   The D3DRS_VERTEXALPHAENABLE state does not affect it: the PS reads the
//   COLOR0 interpolator directly, and the FFP test runs on the PS output, so
//   the PS is authoritative either way. The ps2 VS divides by colorScale and
//   the PS re-multiplies it, while the xbox/PBR VSs do not - so when
//   colorScale != 1 the alpha differs between pipes. Pre-existing, unchanged
//   here (colorScale is 1.0 except ps2ModulateBuilding).
//
// REGISTERS (contract in treeWind.cpp; this PS reads ONLY these fields)
//   s0          diffuse (same stage as simplePS; s1/s2 untouched)
//   c0.x        colorScale   (PS2/Xbox convention - applied to rgb AND alpha,
//                             exactly like buildingPipePS main_simple)
//   c0.y        night weight (DN balance 0 day .. 1 night; TreeAlpha_Upload;
//                             0 = off -> NIGHT DISTANCE DIM is gated off). The
//                             .y slot was unused before this key; .zw stay 0.
//                             Declared as `colorScale.y` in the code below.
//   c1.x        alphamul     (FF OverrideTreeAlpha / TreeFxText multiplier)
//   c1.y        alphaRef     (ORIGINAL FFP ref as 0..1 - per material, T0)
//   c1.z        profile      TreeAlpha_profile (0/1 auto soft-cutout, 2
//                            Console): selects the lighting branch and the
//                            soft-cutout mode (see BIND CONTRACT).
//   c1.w        mipBoost texel scale (Q28): 0 = off (default upload),
//               > 0.5 = material texture texel size in pixels; read ONLY by
//               the AUTO branch's mip-level cutout-ref compensation above.
//   c5.rgb      sun colour   (REG_directCol - uploaded with c12 by the
//                             building paths before the tree bind; V4-01 only)
//   c12.xyz     sun direction (REG_directDir - the direction the light travels;
//                             L = -c12.xyz). V4-01 only.
//   c24.rgb     ambient      = floored buildingAmbient: TreeAlpha_Upload applies
//                             bldSanitizeAmbient (>=0, NaN->0) then the additive
//                             0.02 Rec.709-luma floor (treeAlpha_ambient, mirror
//                             of bldFloorAmbient); this PS rebuilds the same
//                             floor below. .w unused.
//   TEXCOORD1   world normal (buildingPBRVS; V4-01 only, gated - see above)
//   TEXCOORD4   VS sun dir = -normalize(c12) (buildingPBRVS; V4-01 path gate)
//   COLOR0      VS-lit vertex colour (day/night blend * matCol + ambient)
//
// Interface is byte-compatible with buildingPipePS main_simple (same input
// semantics, same `float4 ... : COLOR` output), so it is a drop-in swap. The
// V4-01 inputs are EXTRA declared registers: D3D9 does not link PS inputs to
// VS outputs, so a VS that does not write them simply leaves them undefined -
// which is exactly why the back-light term is gated off in that case.
// =============================================================================

#include "../include/quality.hlsli"	// SFX_SOFT_CUTOUT (SKYGFX_QUALITY tier)

sampler2D        tex0       : register(s0);
float4           colorScale : register(c0);	// .x only (simplePS convention)
float4           treeAlpha  : register(c1);	// {alphamul, alphaRef, profile, mipTexelScale};
											// .w = 0 off (default), >0 = texel size (Q28)
float4           sunCol     : register(c5);	// rgb = REG_directCol (V4-01)
float4           sunDir     : register(c12);	// xyz = REG_directDir (V4-01;
											// L = -sunDir.xyz)
float4           ambient    : register(c24);	// rgb = floored buildingAmbient
											// (TreeAlpha_Upload: sanitise +
											// additive 0.02 Rec.709 luma floor)

// Console-profile tunables (opt-in only - see header).
#define kConsoleFlat	0.50	// lerp of the vertex lighting toward its luminance
							// (0 = keep PC shading, 1 = fully flat)
#define kConsoleLift	0.15	// lerp toward fullbright (1,1,1) - console trees
							// read brighter than the PC prelight
							// (the ambient floor is applied after this, from
							// c24 directly - no separate weight to tune)

// V4-01 back-light scale, applied to sunCol * tint on back faces only. 1.0
// matches the front-face sun term's own scale (directCol is the same colour
// the VS multiplies by NdotL); lower it if the tune-by-eye pass finds the
// flipped side brighter than the front.
#define kBackLight	1.0

// Soft-cutout band (see header). Coverage alpha (aCov = 2*scaled alpha, RAGE's
// doubled SM4+ space) at/below kCutoutBandLo is always cut, at/above
// kCutoutBandHi always kept, in between it is 50% stippled and the survivor
// alpha is remapped low->high. 0.1 / 0.75 = RAGE treeAlphaRange
// (veg-V7-alpha.md V8).
#define kCutoutBandLo	0.1
#define kCutoutBandHi	0.75

// Rec.601 luma - single source of truth in this file. The SAME vector is
// hardcoded in PBR_Common.hlsl (EnergyConservation) and VehiclePBR_Modern.hlsl,
// and CommonMath.hlsl already exports LumaSMPTE(float3) as the canonical home.
// Sharing it is out of this file's scope (a building-path PS should not pull in
// the vehicle/PBR header) - reported for a CommonMath migration instead.
static const float3 kLuma = float3(0.299, 0.587, 0.114);

// Ambient-floor law mirrored from the CPU (buildingPipe.cpp bldFloorAmbient /
// treeWind.cpp treeAlpha_ambient - KEEP IN SYNC): additive lift to a 0.02
// Rec.709 luminance. kLuma above is Rec.601 and only flattens shading; the
// floor must use the CPU's coefficients or PS and world disagree about the
// ambient. Applied to c24 in main() so a zeroed/stale c24 cannot defeat it.
static const float3 kAmbientLuma = float3(0.2126, 0.7152, 0.0722);
#define kAmbientFloor 0.02

struct PS_INPUT {
	float3 texcoord0 : TEXCOORD0;	// .z unused (every bound VS writes float2)
	float3 normal    : TEXCOORD1;	// V4-01: world normal (buildingPBRVS only)
	float3 sunDirVS  : TEXCOORD4;	// V4-01: -normalize(c12) (buildingPBRVS only)
	float4 color     : COLOR0;
};

float4 main(PS_INPUT IN, float4 vpos : VPOS) : COLOR
{
	float4 tex = tex2D(tex0, IN.texcoord0.xy);

#if SFX_SOFT_CUTOUT
	// Mip-level cutout-ref compensation (Q28, header MIP BOOST). Computed at
	// top level (uniform flow) from the UV footprint of the texture sample
	// above. c1.w==0 -> mipFoot 0 -> lod 0 -> boost exactly 1.0 (off = today).
	float2 duvdx = ddx(IN.texcoord0.xy);
	float2 duvdy = ddy(IN.texcoord0.xy);
	float mipTs   = treeAlpha.w;	// texel size px; 0 = boost off
	float mipFoot = max(dot(duvdx, duvdx), dot(duvdy, duvdy)) * mipTs * mipTs;
	float mipLod  = max(0.5 * log2(max(mipFoot, 1e-8)), 0.0);
	float mipBoost = min(1.0 + kMipBoost * mipLod, kMipBoostMax);
#endif

	// ---- alpha-test override: FF inequality + soft SSA band ----
	// (FF: mul_sat r0.w, r0.w, c221_abs.w  ->  cmp vs c2.y)
	// Compared BEFORE lighting so discarded pixels skip the rest. aOut is the
	// unscaled blend alpha (simplePS convention - COLOR0.a is meaningful, see
	// header); `a` is exactly FF's scaled cutout alpha. alphaRef (treeAlpha.y)
	// is the ORIGINAL FFP threshold as 0..1; the CPU already scaled the device
	// ref by 1/alphamul to the same inequality.
	float aOut = tex.a * IN.color.a * colorScale.x;	// = simplePS output alpha
	float a    = treeAlpha.x * aOut;	// FF: mul_sat(aOut * alphamul). saturate()
					// is omitted because it can only matter at
					// a >= 1, where every ref (<= 1) passes anyway.
	float ref  = treeAlpha.y;		// ORIGINAL FFP ref, 0..1 (T0)
	bool  console = treeAlpha.z > 1.5;	// c1.z profile branch (BIND CONTRACT)
	// Minification weight shared by the T1 opacity floor and the NIGHT
	// DISTANCE DIM (set in the AUTO branch below = saturate(mipLod); stays 0
	// for Console / the binary-cutout LOW variant, where both are no-ops).
	float aFloorW = 0.0;

#if SFX_SOFT_CUTOUT
	if(console){
		// ---- Console profile: original hard clip + doubled band ----
		// Hard clip at the ref - the FFP inequality, not a 2x-loose version of
		// it. FFP compares this shader's 8-bit output alpha against
		// ref' = clamp(round(baseRef/alphamul), 1, 255), so aOut >= ref'/255
		// is a >= baseRef/255 = treeAlpha.y within the ref rounding (<= 1 LSB).
		// `<` keeps equality, like GREATEREQUAL.
		if(a < ref)
			discard;
		// Soft band (header SOFT CUTOUT BAND): in [kCutoutBandLo,
		// kCutoutBandHi] of RAGE's DOUBLED coverage space drop half the pixels
		// on a 2x2 checkerboard (RAGE SSAIsOpaquePixelFrac, V9) and fade the
		// survivors instead of stepping from 0 to 1. Dithering is what removes
		// the mip shimmer: the average coverage follows the alpha even though
		// every pixel is still binary. The band can only soften what the clip
		// kept.
		float aCov = 2.0 * a;	// x2: RAGE SM4+ coverage (V4) - band only
		float band = saturate((aCov - kCutoutBandLo) / (kCutoutBandHi - kCutoutBandLo));
		if(aCov < kCutoutBandHi && (frac(dot(vpos.xy, 0.5)) < 0.5 || aCov <= kCutoutBandLo))
			discard;
		aOut *= saturate(band + (1.0/255.0));	// remap; +1/255: never fully invisible
	}else{
		// ---- AUTO soft-cutout (profile < 2, TAC_FADED foliage in PBR) ----
		// Ref-relative coverage dither (header SOFT CUTOUT BAND auto mode, VEG-09).
		// cov = 1 at the threshold; sub-ref texels are kept with probability
		// alpha/ref on a 4x4 Bayer grid so mip-averaged alpha gives smooth
		// coverage instead of per-texel pass/fail dropout. ref==0 guarded.
		// Q28 MIP BOOST: effective ref = ref / mipBoost (1.0 when off ->
		// ref/1.0 == ref exactly, value-identical to the pre-Q28 branch).
		float effRef = ref / mipBoost;
		float cov = saturate(a / max(effRef, 1e-4));
		// 4x4 Bayer threshold in (0,1): B4 = (4*B2(hi) + B2(lo))/16, small
		// bias +0.5 keeps it strictly inside (0,1) so cov==0 always discards
		// and cov==1 always keeps. B2(x,y) = 2x + 3y - 4xy on {0,1}^2.
		float2 q4 = frac(floor(vpos.xy) * 0.25) * 4.0;
		float2 ql = floor(q4 * 0.5);
		float2 qs = q4 - 2.0 * ql;
		float b2a = 2.0*ql.x + 3.0*ql.y - 4.0*ql.x*ql.y;
		float b2b = 2.0*qs.x + 3.0*qs.y - 4.0*qs.x*qs.y;
		float d   = (4.0*b2a + b2b + 0.5) * (1.0/16.0);
		if(a < ref){
			// Survivors below the ref must clear the FFP test at
			// round(ref*255/alphamul): lift to ref/alphamul + 2/255 (2 LSB
			// margin covers the CPU round). Above-ref texels are untouched.
			aOut = max(aOut, ref / max(treeAlpha.x, 1e-4) + (2.0/255.0));
		}
		if(cov < d)
			discard;
		// OPACITY FLOOR (T1, header ALPHA OPACITY FLOOR): distant blend cards
		// otherwise return the ~0.40 lift above as their BLEND opacity and take
		// 60% of the blue sky/fog behind them (the teal canopy). Floor the
		// output alpha with the mip signal the coverage dither already has;
		// gated on mipLod > 0 so near cards (and every boost-off run, c1.w==0
		// -> lod 0) keep aOut byte-identical - the floor only binds where
		// minification would otherwise drop the leaf below visibility.
		aFloorW = saturate(mipLod);	// also the NIGHT DISTANCE DIM weight
		if(aFloorW > 0.0 && aOut < kAlphaOpacityFloor * aFloorW)
			aOut = kAlphaOpacityFloor * aFloorW;
	}
#else
	// SFX_SOFT_CUTOUT == 0 (SKYGFX_QUALITY < MEDIUM): the original binary
	// cutout. The hard clip is the COMPLETE gate - no stipple, no alpha remap
	// - so aOut is returned unscaled, exactly as before the band existed.
	// aCov/band/cov are not even computed here, so the LOW variant carries no
	// dead registers for them.
	if(a < ref)
		discard;
#endif

	// ---- lighting: Console profile only; auto soft-cutout keeps the simple
	//      contract (vcol = COLOR0, no flatten/lift/back-light/floor) ----
	float4 vcol = IN.color;
	if(!console){
		// NIGHT DISTANCE DIM (header): minified cards at night take the night
		// weight c0.y (TreeAlpha_Upload = DN balance) x the minification
		// signal, and the vertex lighting is scaled down by kNightFarDim.
		// Gated on dimW > 0 so day (c0.y == 0), near cards and every
		// boost-off run (mipLod == 0) leave vcol untouched by any FP op.
		float dimW = aFloorW * saturate(colorScale.y);
		if(dimW > 0.0)
			vcol.rgb *= lerp(1.0, kNightFarDim, dimW);
	}
	if(console){
		float  lum  = dot(vcol.rgb, kLuma);
		// 1. flatten the shading contrast (FF's ambient-desat effect, applied
		//    to the whole lit colour since this pipe has no separate ambient
		//    term left by the time the PS runs)
		vcol.rgb = lerp(vcol.rgb, lum.xxx, kConsoleFlat);
		// 2. lift toward unlit (console trees read brighter than the PC prelight)
		vcol.rgb = lerp(vcol.rgb, float3(1.0, 1.0, 1.0), kConsoleLift);
		// 3. V4-01 two-sided back-lighting (header LEAF BACK-LIGHTING): flip N
		//    toward the light, light the flipped side, tint by 0.5 albedo. Added
		//    only on back faces, so a front face keeps vcol bit-identical.
		{
			float3 N = IN.normal;
			float3 L = -sunDir.xyz;	// toward the sun
			float  n2 = dot(N, N);
			float  l2 = dot(L, L);
			// Epsilon guards (project rule: max(x, eps) before rsqrt). The final
			// select is the NaN-safe gate - ordered compares are false for NaN,
			// so a garbage interpolator can only turn the term OFF.
			N *= rsqrt(max(n2, 1e-6));
			L *= rsqrt(max(l2, 1e-6));
			float ndl = dot(N, L);
			// Path gate (only the PBR VS wrote TEXCOORD4 = -normalize(c12)) plus
			// the RAGE flip condition dot(N,L) < 0 (dir.fxh:96-103, b = -1).
			bool back = n2 > 1e-6 && l2 > 1e-6
				&& dot(IN.sunDirVS, L) > 0.9 && ndl < 0.0;
			// Flip: saturate(NdotL * b) = saturate(-ndotL). Tint: dir.fxh:158-172
			// (leaf albedo, not white). Select, not 0*NaN: on a rejected path c5
			// may be stale/NaN and the false arm must contribute exactly zero.
			float3 backLight = back
				? saturate(-ndl) * sunCol.rgb * lerp(tex.rgb, 1.0, 0.5) * kBackLight
				: float3(0.0, 0.0, 0.0);
			vcol.rgb += backLight;
		}
		// 4. ambient floor: never darker than the scene ambient the rest of the
		//    world receives (see the AMBIENT FLOOR INVARIANT note in the header).
		//    Per-channel max, so a lit canopy keeps its colour while a black
		//    shadow side is lifted to ambient; saturate() because ambient can sit
		//    at 1.0 (lightning flash override in buildingPipe.cpp).
		//    Rebuild the CPU floor here (same shape, same constant): saturate()
		//    is the bldSanitizeAmbient NaN/negative guard, then the additive
		//    0.02-luminance lift. A correctly uploaded c24 is already above the
		//    floor, so this changes nothing on a healthy frame - it only keeps
		//    the invariant when c24 is 0 or another pass's register.
		float3 amb = saturate(ambient.rgb);
		amb = saturate(amb + max(kAmbientFloor - dot(amb, kAmbientLuma), 0.0).xxx);
		vcol.rgb = saturate(max(vcol.rgb, amb));
	}

	// main_simple's body: tex * color * colorScale.x, with the alpha already
	// computed (and used for the clip) above.
	return float4(tex.rgb * vcol.rgb * colorScale.x, aOut);
}
