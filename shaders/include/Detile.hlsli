// Detile.hlsli - procedural pattern breakup / un-tiling for tileable textures
// SM3.0 (ps_3_0). Self-contained: value noise only, NO samplers, NO textures,
// NO CPU-bound registers beyond the one contract register below. Nothing here
// needs a noise texture bind (src/render/utilitynoise.cpp's g_pUtilityNoise is
// still unbound, so touching it would be a CPU-side dependency).
//
// ============================ CPU CONTRACT ============================
//   float4 detileParams : register(c3)     <- PS c3, uploaded per draw
//     .x = strength      0 = OFF (identity). Sibling Config key
//                        textureDetileStrength (clamp 0..1). textureDetile=0
//                        MUST upload 0.0 here (see report for the exact
//                        float4 layout and draw paths).
//     .y = spatial scale noise-cell multiplier, 1.0 typical.
//     .z = detailMapIntensity multiplier (default 1.15; 0 = off; NaN/negative
//          -> 1.0 baseline). Read by simpleDetailPS / simpleDetailStochasticPS
//          for their detail blend strength; main_terrainSplat carries the
//          multiplier in c1.w instead. Unused by Detile.hlsli itself.
//     .w = 0             reserved.
//   Register c3 is free in every consumer: main_terrainSplat (c0-c2),
//   simpleDetailPS / simpleDetailStochasticPS (c0-c1),
//   xboxBuildingStochasticPS (no prior PS constants).
// ======================================================================
//
// ============================== DESIGN ===============================
// Goal: kill the visible grid repetition of wrap-sampled (tileable) textures
// WITHOUT double images, hard seams or blocky artifacts.
//
//   * UV warp (1 tap): a C1-smooth value-noise field displaces the sample UV
//     by up to DETILE_WARP_AMP tiles. The warp varies at ~1 cell per tile, so
//     every tile is sampled at its own phase/distortion: the eye's pattern
//     match across tiles is broken. Single tap = zero ghosting by
//     construction. ONE smooth warp path is used by EVERY layer (base and
//     detail alike), so no consumer can ever produce a blend seam.
//
//   * [REMOVED - pier wood banding, docs/reports/tiling-breakup-pier.md]
//     The old "dual-tap zone blend" fetched a second tap at
//     uv + rot90(warp) + (0.5, 0.5) - a HALF-TILE DIAGONAL phase jump - and
//     selected the winner with a k=4 height-sharpened blend. On structured,
//     high-contrast textures (wood grain, plank gaps) the winner flips along
//     the (u,v) diagonal, producing hard diagonal seams where the grain
//     abruptly jumps half a tile: the "diagonal smeared banding" seen on the
//     Santa Maria pier wood panels. DetilePair now returns ONE warped UV for
//     both taps (uv1 == uv0) and zone weight w == 0, and DetileTex is a
//     single fetcher - bit-identical to the old path with the second tap
//     disabled (DetileBlend early-outs to tap 0 at w <= 0). The pair/blend
//     signatures stay for the xboxBuildingStochasticPS caller.
//   * Distance fade: the footprint of the UNwarped UV (UV per screen pixel,
//     same ramp family as lane D's detailAA in buildingPipePS.hlsl) fades
//     the warp to 0. At distance the output is the exact legacy sample: no
//     far shimmer, no ghost, correct mips. At fade 0 the warp term is
//     exactly 0.0 so uv0 == uv bit-exact.
//   * The noise is evaluated in the SAMPLE UV space passed in (texture wrap
//     period == 1.0 == one tile), so the constants are tile-relative for
//     every consumer regardless of the layer's tile scale.
//
// Identity guarantee (strength off): every entry function below early-outs on
//   s <= 0.001 and returns the unmodified UV or the plain tex2D/tap result -
//   bit-exact with the pre-detile shader. NaN strength compares false ->
//   0.0 -> off (fail dark, never fail loud).
// =====================================================================

#ifndef DETILE_HLSLI
#define DETILE_HLSLI

// Luminance weights (same as the terrain detail shade, buildingPipePS.hlsl).
#define DETILE_LUMA        float3(0.299, 0.587, 0.114)
// Warp-field noise cells per tile. ~1 cell/tile gives each tile its own
// phase; lower = more coherent (less breakup), higher = more distortion.
#define DETILE_FREQ        1.0
// Max UV warp at strength 1, in TILE units. Keep well under 0.5 so the warp
// never inverts locally (no "melted" texels) and mip gradients stay sane.
#define DETILE_WARP_AMP    0.07
// Footprint fade ramp (UV/pixel): full effect below DETILE_FP_LO, gone at
// DETILE_FP_LO + DETILE_FP_SPAN (lane D's detailAA constants, 0.35 -> 2.0).
#define DETILE_FP_LO       0.35
#define DETILE_FP_SPAN     1.65

// --- strength extraction (NaN-safe) --------------------------------------
// The comparison is FALSE for NaN, so a garbage upload disables the effect
// cleanly instead of poisoning the image (NaN renders black in SM3.0).
float DetileStrength(float4 p)
{
    float s = p.x;
    s = (s > 0.0) ? saturate(s) : 0.0;
    return s;
}

// --- canonical hash family ----------------------------------------------
// IGN "hash without sine" (Jorge Jimenez), the SAME family as
// Noise.hlsl:71 NoiseHash12 so detile noise matches the engine's noise look,
// kept local so this include needs nothing but ALU. frac/dot only: no trig,
// no bitwise (SM3.0 has none), bounded to [0,1), NaN-free for finite input.
float DetileHash12(float2 p)
{
    float3 magic = float3(0.06711056, 0.00583715, 52.9829189);
    return frac(magic.z * frac(dot(p, magic.xy)));
}

// C1-smooth value noise in [0,1): bilinear lattice of DetileHash12 with a
// smoothstep blend (u = f*f*(3-2f)), so the warp field has no lattice
// creases -> no blocky artifacts. One octave (a 2nd octave per axis would
// double cost).
float DetileNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = p - i;
    float2 u = f * f * (3.0 - 2.0 * f);
    float g00 = DetileHash12(i);
    float g10 = DetileHash12(i + float2(1.0, 0.0));
    float g01 = DetileHash12(i + float2(0.0, 1.0));
    float g11 = DetileHash12(i + float2(1.0, 1.0));
    return lerp(lerp(g00, g10, u.x), lerp(g01, g11, u.x), u.y);
}

// --- shared field: 2 noise evals + footprint fade -------------------------
// n2.x/.y are decorrelated scalars; fade is 1 near the camera and 0 where
// the tile approaches a pixel. Footprint is taken on the UNwarped UV, so the
// fade curve (and the legacy detailAA values computed by the callers) are
// untouched by the warp.
void DetileField(float2 uv, float scale, out float2 n2, out float fade)
{
    // NaN/Inf scale falls back to 1.0 (both comparisons false for NaN).
    float sc = (scale > 0.0 && scale < 1e4) ? scale : 1.0;
    float fp = max(length(ddx(uv)), length(ddy(uv)));
    fade = 1.0 - saturate((fp - DETILE_FP_LO) / DETILE_FP_SPAN);
    float2 p = uv * (DETILE_FREQ * sc);
    n2 = float2(DetileNoise(p), DetileNoise(p + float2(37.0, 17.0)));
}

// --- warp-only (1 tap): detail layers ------------------------------------
// Identity when off: returns uv unchanged (uv + 0.0 is uv for finite uv).
float2 DetileUV(float2 uv, float4 p)
{
    float s = DetileStrength(p);
    if (s <= 0.001)
        return uv;
    float2 n2;
    float fade;
    DetileField(uv, p.y, n2, fade);
    float2 warp0 = (n2 * 2.0 - 1.0) * (s * DETILE_WARP_AMP * fade);
    return uv + warp0;
}

// --- 2-tap zone pair (base samples) --------------------------------------
// WARP-ONLY (tiling-breakup pier fix): both taps share the SAME single-tap
// warped UV and the zone weight is 0, so the second tap can never show a
// different pattern phase. The old uv1 = uv + rot90(warp) + (0.5, 0.5) put a
// HALF-TILE DIAGONAL offset between the taps; the height-sharpened winner
// flip along that diagonal is the diagonal smeared banding on wood panels.
// Identity when off: uv0 == uv1 == uv, w == 0.
void DetilePair(float2 uv, float4 p, out float2 uv0, out float2 uv1, out float w)
{
    // One warp path for every consumer: reuse DetileUV instead of duplicating
    // the noise/warp math here (the old second-tap warp is gone).
    float2 wuv = DetileUV(uv, p);
    uv0 = wuv;
    uv1 = wuv;	// same phase: no half-tile jump, no double image
    w = 0.0;	// zone weight off: DetileBlend returns tap 0 bit-exact
}

// --- tap height (legacy selector, kept for API compatibility) ------------
// No caller in the tree after the winner blend was removed (the k=4 height
// blend is gone); kept so an out-of-tree consumer keeps compiling. Packed
// alpha when the texture carries one (cutout mask), else albedo luminance -
// the terrain height proxy recipe (buildingPipePS.hlsl TerrainLayerHeight).
float DetileHeight(float4 t)
{
    return t.a < 0.999 ? saturate(t.a) : saturate(dot(t.rgb, DETILE_LUMA));
}

// --- soft crossfade (was height-sharpened k=4) --------------------------
// WARP-ONLY (tiling-breakup pier fix): keep the signature for API
// compatibility, but the winner-take-most h^4 height blend is GONE - it put a
// hard seam wherever the brighter-texel winner flipped between two
// out-of-phase taps. The weight is now a plain smooth crossfade, so no hard
// edges can appear. Identity: w <= 0 (or NaN) returns a BIT-EXACT; w >= 1
// returns b bit-exact (DetilePair returns w == 0 -> tap a).
float4 DetileBlend(float4 a, float4 b, float w)
{
    if (!(w > 0.0))
        return a;
    if (w >= 1.0)
        return b;
    return lerp(a, b, w);
}

// --- single-tap warped fetch (base samples on plain tex2D paths) ----------
// WARP-ONLY (tiling-breakup pier fix): ONE fetch on the smooth noise-warped
// UV. No second tap, no half-tile offset, no height-winner blend -> no
// double image and no diagonal seam (docs/reports/tiling-breakup-pier.md).
// The warp is C1-smooth and footprint-faded, so the breakup is invisible on
// wood grain/planks and the far field is the exact legacy sample.
// Identity when off: the single plain fetch is the exact legacy sample.
float4 DetileTex(sampler2D tex, float2 uv, float4 p)
{
    float s = DetileStrength(p);
    if (s <= 0.001)
        return tex2D(tex, uv);
    return tex2D(tex, DetileUV(uv, p));
}

#endif // DETILE_HLSLI
