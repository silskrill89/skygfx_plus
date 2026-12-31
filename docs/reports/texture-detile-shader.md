# Texture De-Tile — Shader Half (Detile.hlsli)

**Lane:** shader math half (CPU Config keys/menu rows are the sibling lane's).
**Scope:** `shaders/include/Detile.hlsli` (new) + 4 PS entries. No C++/INI/CSO touched.

## Result

Noise-based pattern breakup / un-tiling for wrap-sampled (tileable) textures is
implemented and validated: `python tools/fast_build.py --check-shaders` ends
**113 passed, 0 failed**; all 4 entries compile as ps_3_0 (worst case 393/512
instruction slots). Feature is an **exact bit-identical no-op** when strength
<= 0.001 and fades to the exact legacy sample at distance (no far shimmer,
no ghost).

## Design (Detile.hlsli)

Self-contained procedural noise — **no new samplers, no texture binds, no CPU
noise params** (the c49-c52 family in `Noise.hlsl` is deliberately not used;
`g_pUtilityNoise` is still unbound on the CPU side and this feature must not
depend on it). Hash family matches `Noise.hlsl:71 NoiseHash12` (IGN "hash
without sine") so the noise look is the engine's own.

| Mechanism | Where | Why |
|---|---|---|
| C1 value-noise **UV warp** (1 tap, ±0.15 tile, ~1 noise cell/tile) | detail layers (warp-only) | every tile gets its own phase/distortion; single tap = zero double-image by construction; smooth field = no seams/blockiness |
| **2-tap zone blend** (tap1 = 90°-rotated warp + half-tile phase) on low-freq noise zones | base samples only | breaks the residual grid: zones sample decorrelated pattern phases |
| **Height-sharpened blend** k=4 (`b_i = w_i (w_i h_i)^4`, L1-normalized, the terrain height-blend recipe) | 2-tap crossfades | anti-double-image: the brighter texel wins the transition, so high-contrast patterns (lane markings, brick) pick ONE copy; flat content crossfades invisibly; cutout alpha stays crisp (a=0 texels can never win) |
| **Footprint fade** on the UNwarped UV (lane D's detailAA ramp 0.35→2.0 UV/px) | everything | warp and zone weight both → 0 at distance: far pixels are the exact legacy fetch (correct mips, no shimmer/ghost) |

Constants tunable at the top of `Detile.hlsli`: `DETILE_FREQ` (1.0),
`DETILE_WARP_AMP` (0.15 tiles), `DETILE_RAMP` (0.12), `DETILE_FP_LO/SPAN`
(0.35/1.65 — lane D's). Noise is evaluated in **sample-UV space** (texture
wrap period == 1.0 == one tile), so all constants are tile-relative for every
layer regardless of its tile scale.

Anti-ghost/double-image measures (per dispatch): 2 taps max per texture,
smooth C1 noise (no hard seams), narrow crossfade ramp + height-sharpening
(winner-take-most kills double lines), footprint fade kills distance ghosting.
The stochastic files' lane D sub-texel jitter is preserved on both taps
(detile composes with it; it is not undone).

## Register contract (the only new PS constant)

```
float4 detileParams : register(c3)
  .x = strength        0 = off (identity). NaN-safe: (s > 0) ? saturate(s) : 0
                       -> NaN/inf/negative all resolve to OFF (fail dark).
                       OFF threshold: <= 0.001.
  .y = spatial scale   noise-cell multiplier. 1.0 typical (suggested default).
  .z, .w = 0           reserved.
```

**c3 verified free in every edited entry** (nothing else in these files binds
c3; consumers previously used only c0-c2 / c0-c1 / none):

| Entry | File | Prior PS consts | New |
|---|---|---|---|
| `main_terrainSplat` | shaders/buildingPipePS.hlsl | c0-c2 | c3 |
| `main` (simpleDetailPS) | shaders/ps/simpleDetailPS.hlsl | c0-c1 | c3 |
| `main` (simpleDetailStochasticPS) | shaders/ps/simpleDetailStochasticPS.hlsl | c0-c1 | c3 |
| `main` (xboxBuildingStochasticPS) | shaders/ps/xbox/xboxBuildingStochasticPS.hlsl | none | c3 |

## EXACT CPU upload (for the wiring lane / orchestrator)

Value layout — one float4 per upload:

```c
// strength: textureDetile==0 -> 0.0f (OFF); else clamp(textureDetileStrength, 0, 1)
float detileP[4] = { strength, 1.0f, 0.0f, 0.0f };   // .y = spatial scale, 1.0f
bldSetPSConst(3, detileP, 1);                        // PS c3
```

Draw paths + exact call sites (read-only references taken this session):

1. **main_terrainSplat** — `buildingPipe_terrainSplatPS()` in
   `src/render/bld_variants.cpp:163-226`. Add `bldSetPSConst(3, detileP, 1);`
   next to the existing `bldSetPSConst(1, splatParams, 1);`
   `bldSetPSConst(2, slopeParams, 1);` (`bld_variants.cpp:208-209`).
   `bldSetPSConst` is dedupe-cache-managed — no invalidation needed.
2. **simpleDetailPS + simpleDetailStochasticPS** — the detail branch of
   `buildingPipe_selectPS()` (`bld_variants.cpp:126-141`). The c1 tile upload
   there is a RAW `RwD3D9SetPixelShaderConstant(1, &tile, 1)` preceded by
   `bldConstInvalidate(1, 1)` (raw-writer invalidation rule,
   `buildingPipe.cpp:117-119`). For c3 **prefer `bldSetPSConst(3, detileP, 1);`**
   right after `bld_variants.cpp:133` (cache-managed, no invalidate). If a raw
   `RwD3D9SetPixelShaderConstant(3, ...)` is used instead, it MUST call
   `bldConstInvalidate(3, 1);` first or later `bldSetPSConst(3, ...)` can hit a
   stale dedupe entry.
3. **xboxBuildingStochasticPS** — the env branch of `buildingPipe_selectPS()`
   (`bld_variants.cpp:112-125`, return at :122). This path uploads no PS
   constants today; add `bldSetPSConst(3, detileP, 1);` before the return.
   (`xboxBuildingPS`, the non-stochastic sibling at :124, does not read c3 —
   uploading there is harmless but unnecessary.)

Safety note: D3D9 PS constants are not guaranteed zero at device start/Reset —
c3 **must** be uploaded before the first draw of each of these 4 PSes (same
sites as the existing c1/c2 uploads), otherwise a garbage positive strength
could enable the effect unintentionally. Once wired at those three sites the
in-shader threshold (<= 0.001 = off) makes the feature fail-safe.

Config mapping (sibling lane's keys): `int textureDetile` (default 1) /
`float textureDetileStrength` (default 0.65, clamp 0..1). `textureDetile==0`
uploads strength 0.0. Menu rows just write those fields; upload sites above
translate to the float4.

## Per-entry changes

- `main_terrainSplat` (buildingPipePS.hlsl:266,278-279): base tex0 = 2-tap
  `DetileTex`; detail macro/micro (tex1 @ tile / tile*4) = warp-only
  `DetileUV` (1 tap each; a 2-tap crossfade on a 0.5-gray multiply would
  halo). Mask s2 and lane D's `uvMacro/uvMicro` footprint detailAA inputs stay
  **unwarped** (cutout edges stay crisp, fade curve values unchanged). Lane
  D's detail taming (0.55 * detailAA) and the derivative normal math
  (gradAA, maxGrad 0.35, microShade) are untouched — verified intact at
  buildingPipePS.hlsl:324-390.
- `simpleDetailPS` (simpleDetailPS.hlsl:23,28): base = `DetileTex`, detail =
  `DetileUV`. Lane D fp/detailAA math unchanged (still on unwarped uvD).
- `simpleDetailStochasticPS` (simpleDetailStochasticPS.hlsl:54,58): base =
  new local `tex2DStochasticDetile` wrapper (2 jittered taps + `DetileBlend`;
  identity single tap when off), detail = `tex2DStochastic(tex2, DetileUV(uvD))`.
- `xboxBuildingStochasticPS` (xboxBuildingStochasticPS.hlsl:50): base diffuse
  = `tex2DStochasticDetile`; env tap s1 untouched.

`main_simpleDetail` inside buildingPipePS.hlsl (the pass-1 hand-compile copy)
was **not** detiled — it is outside the dispatch's entry list; the standalone
simpleDetailPS.hlsl is the entry the pipes actually load. Reusable in 3 lines
via `DetileTex`/`DetileUV` if wanted later.

## Instruction counts (fxc 2010, /T ps_3_0 /Fc, per entry)

| Entry | Before | After | Texture taps |
|---|---|---|---|
| main_terrainSplat | 141 (4T / 137A) | **393 (6T / 387A)** | 4 → 6 |
| simpleDetailPS [main] | 26 (2T / 24A) | **227 (4T / 223A)** | 2 → 4 |
| simpleDetailStochasticPS [main] | 88 (2T / 86A) | **362 (4T / 358A)** | 2 → 4 |
| xboxBuildingStochasticPS [main] | 43 (2T / 41A) | **236 (4T / 232A)** | 2 → 4 |

All under the ps_3_0 ceiling (512 slots, 32 texture). The static counts
include both arms of the off-path branch; at runtime the off path is a
**dynamic branch** off the c3 threshold (asm evidence below), so a disabled
feature skips the second tap and the noise math.

## Identity proof (strength = 0 / <= 0.001)

1. **Code path:** every entry function early-outs on `s <= 0.001` and returns
   the exact legacy expression: `DetileTex` -> `tex2D(tex, uv)` with the
   caller's unmodified UV (Detile.hlsli:206-208); `DetileUV` -> the input UV
   unchanged (Detile.hlsli:127-128); `tex2DStochasticDetile` ->
   `tex2DStochastic(tex, UV)` on the caller's original UV
   (simpleDetailStochasticPS.hlsl:28-30); `DetileBlend(a, b, w<=0)` -> `a`
   bit-exact (Detile.hlsli:181-183). All lane D math operates on unwarped
   UVs, so every downstream float op is byte-identical in order and operands.
2. **Codegen:** the compiled ps_3_0 keeps it as a real dynamic branch on the
   0.001 constant — `def c2, 0, 0.00100000005, ...` / `if_ge c2.y, r0.x /
   else / endif` in the /Fc listing (after_simpleDetail.txt). The condition
   comes from a constant register, so it is quad-uniform and the implicit
   tex2D gradients in both arms stay well-defined on ps_3_0.
3. **Numeric (CPU simulation of the exact formulas):** NaN strength -> 0;
   negative -> 0; blend(a,b,0), blend(a,b,-0.4), blend(a,b,NaN) all return `a`
   bit-exact; blend(a,b,1) returns `b` bit-exact; height-blend weights sum to
   1.0 exactly across 200 random w (convex mix, no brightness shift); warp at
   fade=0 is exactly 0.0 so `uv + warp == uv`.
4. **Distance identity:** at footprint fade 0 (fp >= 2.0 UV/px) warp == 0 and
   zone weight == 0, so even with the feature ON the far field is the exact
   legacy sample — that is the "natural fade" property, not just an off switch.

No-artifact notes: value noise is C1 (smoothstep lattice, no creases = no
blocky artifacts); zone boundaries are smooth noise iso-contours (no hard
seams); the crossfade is winner-take-most on high-contrast content (no
double-image) and its only soft-mix region is where both taps are low-contrast
(equal heights) where a crossfade is invisible; cutout alpha can never be
doubled because a=0 texels lose the height blend.

## Validation

- `fxc /T ps_3_0 /Fc` compile of all 4 entries: **compilation succeeded**, no
  new warnings (the two X3206 truncation warnings in buildingPipePS are
  pre-existing, on the untouched `main_normMapBuilding`).
- `python tools/fast_build.py --check-shaders`: **113 passed, 0 failed**
  (3.3s) — unchanged entry count (no entries added/renamed).
- No `--fastest`, no taskkill, no writes to `E:\games` or INI.

## Tuning / limits

- Too much visible distortion -> lower `DETILE_WARP_AMP` (0.15) or
  `DETILE_FREQ`. Too little breakup -> raise amp to 0.20-0.25 (keep < 0.5 to
  avoid local UV inversion) or raise freq to 1.5.
- Ghosting on a pathological texture -> narrow `DETILE_RAMP` (0.12 -> 0.08).
- `.y` (spatial scale) multiplies the noise frequency only; 1.0 = one noise
  cell per tile. The 2-tap offset (0.5 tile) and 90° warp rotation are
  constants in `DetilePair` on purpose (no rotation of the pattern itself, so
  directional textures never pick up a wrong-direction grain).
- Known trade-off: the warp perturbs UV derivatives, so mip selection in
  warp-gradient zones can be up to ~1 level sharper; the footprint fade bounds
  this and it is sub-pixel by the fade threshold.

Fix type: feature (shader-side noise de-tiling: 1 new include + 4 PS entries) | Duration: ~35 min | Files: shaders/include/Detile.hlsli (new), shaders/buildingPipePS.hlsl, shaders/ps/simpleDetailPS.hlsl, shaders/ps/simpleDetailStochasticPS.hlsl, shaders/ps/xbox/xboxBuildingStochasticPS.hlsl
