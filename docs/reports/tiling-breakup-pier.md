# Tiling break-up diagonal banding on pier wood panels — root cause + fix

**Lane:** TILING BREAK-UP ARTIFACT (pier wood panels) · **Date:** 2026-12-28
**Evidence:** ShareX `gta_sa_Cy9QPbGCad.png` (2026-12-28 00:40, in-game 04:40, Santa Maria pier),
live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (read-only), deployed `skygfx.asi` (read-only).

## 0. Verdict

The diagonal smeared bands across the pier wood panels are the **Detile 2-tap zone blend**
(`shaders/include/Detile.hlsli`): the secondary tap was fetched at
`uv + rot90(warp) + (0.5, 0.5)` — a **half-tile DIAGONAL** phase jump — and the k=4
height-sharpened `DetileBlend` picked the brighter texel. On high-contrast structured content
(wood grain, plank gaps) the winner flips along the (u,v) diagonal, giving hard diagonal seams
where the grain jumps half a tile → "diagonal smeared banding".

Fixed in `shaders/include/Detile.hlsli` (both taps now share ONE smooth noise-warped UV, zone
weight 0, height-winner blend replaced by soft lerp) and in
`shaders/ps/simpleDetailStochasticPS.hlsl` (sine-free hash + coherent value-noise sub-texel
jitter). `detailMapIntensity = 1.15` did **not** cause this screenshot (it was not even read by the
running build); it only scales the detail-layer multiply.

## 1. Which shader draws the pier wood panels

| Evidence | Result |
|---|---|
| `skygfx.ini:88` `buildingPipe = PBR`; log `:324` `[PipeShaders] variant pipeline=0 bldPipe=3 … pbrBld=1` | PBR building callback active |
| `skygfx.ini:77` `bldSplatTerrainOnly = 0`; log `:1047` etc. `[BldSplat] tex='mp_diner_woodwall' detail='Detail_WoodVert' … reason=noSurfaceGate` | PBR detail-mapped meshes bind `terrainSplatPS` (`main_terrainSplat`) |
| texdb `models/texdb.txt:3355` `"pierdoor02_law" … hasdetail=11`; log `:24068` `[BldSplatRoll] … tex='pierdoor02_law' detail='Detail_WoodVert' tile=80` (00:40:36, 4 s before the shot) | the pier wood-panel wall is a detail-mapped PBR mesh → `main_terrainSplat` |
| log `:754` `[Detile] cfg on=1 strength=0.65 eff=0.65`; ini `textureDetile=1`, `textureDetileStrength=0.65` | detile enabled at 0.65 |
| deployed `skygfx.asi` (2,805,760 B, md5 `91b3d8b33e34…`) contains `resources/cso/terrainSplatPS.cso` byte-for-byte (6700 B, md5 `1c6bc37f…`); build banner `skygfx build DrawSMAA-hoist d0886dd+1` | the running PS is the Dec-26 21:45 CSO, **older** than current source (current `main_terrainSplat` compiles to 6760 B, md5 `9515f0c8…`) |

So the visible artifact was produced by the detile code of that older `terrainSplatPS`, whose
source predates the current tree's added `N.z` detile gate / ground-only detailMix gate.

## 2. Root cause (file:line, mechanism)

`shaders/include/Detile.hlsli` (pre-fix):

- `:159-161` `DetilePair`:
  `uv1 = uv + warp1 + float2(0.5, 0.5);` — tap 1 is the texture half a tile away **along the u+v
  diagonal**. `warp1 = (warp0.y, -warp0.x)`.
- `:164-165` `w = smoothstep(0.5 ± 0.12, n2.x) * fade;`
- `:183-201` `DetileBlend`: `b_i = w_i·(w_i·h_i)^4`, L1-normalised — winner-take-most between tap 0
  and tap 1 by texel height (luminance).
- `:210-219` `DetileTex` = blend of tap 0 and tap 1; `main_terrainSplat` uses `DetileTex` on the
  base (`buildingPipePS.hlsl:279`); `DetileUV` (warp-only, `:129-139`) is used on the detail layers.
- `shaders/ps/simpleDetailStochasticPS.hlsl:27-36` `tex2DStochasticDetile` also used
  `DetilePair`+`DetileBlend` (same diagonal pair, on the PS2/Xbox stochastic detail path), and
  `:8-21` `hash2D2D_stoch`/`tex2DStochastic` used a per-pixel `frac(sin(fmod(dot,3.14159))*43758.5)`
  jitter scaled by `maxFp*0.35` (band-prone sin hash + white-noise smear at glancing angles).

Why it reads as diagonal bands on the pier wood:

1. The offset is `(0.5, 0.5)` in **texture UV**, so the phase jump is always along the UV diagonal.
   In the screenshot the wall's grain runs horizontally and the fence planks vertically; the
   streaks flip diagonal direction between the two surfaces — per-texture-space, not screen-space
   (rules out a post/overlay). Wall crop: diagonal smear descending left→right; fence crop: ascending
   left→right.
2. `DetileBlend`'s k=4 winner flip: for wood grain / plank-gap lines the equality contour
   `h(uv) == h(uv+(0.5,0.5))` follows the texture's own grain ridges shifted half a tile → a hard
   seam where the grain abruptly jumps. Inside the winning tap's region the displayed grain comes
   from a different part of the tile → "smeared".
3. `DETILE_WARP_AMP 0.07` on top of that bends straight plank/grain lines (melted look).

CPU simulation (numpy re-implementation of the exact pre-fix formulas, synthetic tileable
wood-grain + knot texture, wall UV 0..3 tiles, strength 0.65, calculated in this lane):
`C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\lane_pier\sim_detile.png` shows step seams /
winner-flip bands crossing the grain; `sim_warp.png` (same warp, single tap only) is clean.

Not the post chain: contrast-enhanced crops show continuous grain across the band edges and the
band edges sit in texture space, not screen space; SSAO/SMAA are low-frequency / edge-only.

### Does only wood show it?

No — the mechanism is texture-contrast dependent (any high-contrast structured texture: plank gaps,
brick lines, lane markings). Wood triggers it worst because grain + plank gaps give the height blend
a dense set of flip contours. The current tree already excludes wood/wall/etc. **by name** in
`bldDetileSurfaceAllowed` (`src/render/bld_variants.cpp:76-81` deny list `wood/fence/wall/plank/…`)
and gates detile off on vertical walls in `main_terrainSplat` (`buildingPipePS.hlsl:272`
`detile.x *= saturate((N.z - 0.25)/0.5)`), but the deployed CSO predates those gates, and the
PS2/Xbox detail shaders (`simpleDetailPS.hlsl:24`, `simpleDetailStochasticPS.hlsl`) have **no**
such gate at all — any detail-mapped wood there still got the diagonal 2-tap at strength 0.65.
Fixing the algorithm makes it safe for every consumer regardless of gate.

### Did detailMapIntensity 1.15 contribute?

**No** (not in the evidence run). Log `:40` / `:748`
`[Config] unknown INI key [SkyGfx] detailMapIntensity = 1.15` → the running build does not have
the key. Its `c3.z` was 0 (upload contract: 0 → shader baseline 1.0). It also does not enter the
detile blend at all — it only multiplies the detail-layer strength (`0.55*1.15 = 0.6325` in
`simpleDetail*`, `0.45*1.15 = 0.5175` in `main_terrainSplat`). It is a secondary amplifier of the
detail texture grain, never the cause of the diagonal bands; after this fix it stays a harmless
mild detail-strength increase.

## 3. Fix

### `shaders/include/Detile.hlsli`
- **Warp-only single tap for everything.** `DetileTex` (`:203-208`) is now
  `tex2D(tex, DetileUV(uv, p))` (identity `tex2D(tex, uv)` when `s <= 0.001`). One smooth C1
  value-noise warp (existing `DetileField`, UNwarped-UV footprint fade 0.35→2.0 unchanged) breaks
  the grid repetition with **no second tap** → zero double image, zero diagonal phase jump.
- `DetilePair` (`:153-168`): `uv1 = uv0`, `w = 0.0` (same single warped UV; kept for signature
  compatibility of `xboxBuildingStochasticPS` / `DetileBlend` callers).
- `DetileBlend` (`:187-194`): height-sharpened k=4 winner blend removed → plain `lerp(a, b, w)`;
  `w <= 0` still returns `a` bit-exact (the only path now, since `DetilePair` returns `w == 0`).
  `DetileHeight` kept (unused, API compat). No divisors left in the file (zero division-guard risk).
- SM3.0 only, no new registers/samplers/trig, NaN-safe (same `s > 0` / `saturate` guards).
- Day/night colour, alpha, `c0..c3` contract, receipts untouched.

### `shaders/ps/simpleDetailStochasticPS.hlsl`
- `tex2DStochasticDetile` (`:53-59`): warp-only — `tex2DStochastic(tex, DetileUV(UV, dP))`
  (identity single tap when off). No `DetilePair`/`DetileBlend` diagonal pair.
- `hash2D2D_stoch` (`:22-28`): now `DetileHash12` (IGN sine-free hash) on two decorrelated
  offsets — removes ps_3_0 `sin/fmod` precision banding.
- `tex2DStochastic` (`:30-45`): per-pixel white-noise jitter replaced by **coherent C1 value-noise**
  (`DetileNoise` lattice) sub-texel jitter, amplitude `min(maxFp, guard) * 0.25 * fade`
  (`maxFp` guarded `> 0 && < 1e4`, else 0) — no speckle, invisible at glancing angles.
- Detail strength math (`0.55 * detailInt * detailAA`, `c3.z` clamp 0..3) unchanged.

### Out-of-scope files (no edits made; proposals only)
- `shaders/buildingPipePS.hlsl:272` — keep the `N.z` detile gate (it now only removes the harmless
  warp on walls; harmless either way).
- `shaders/ps/simpleDetailPS.hlsl:24,29` — already calls `DetileTex`/`DetileUV`; it inherits the
  warp-only fix automatically, no edit needed.
- `shaders/ps/xbox/xboxBuildingStochasticPS.hlsl:11-34` — inherits the `DetilePair`/`DetileBlend`
  fix for its base tap; its local `tex2DStochastic` still uses the old sin-hash jitter (proposal:
  copy the two functions from `simpleDetailStochasticPS.hlsl:22-45`). Not edited (out of lane scope).
- `src/render/bld_variants.cpp:76-81` deny list already covers wood/wall/plank/fence; no change.
- INI (report-only): no change required. `textureDetileStrength = 0.65` can stay; `detailMapIntensity = 1.15`
  is unrelated to this artifact. If a rebuild still shows faint bending of straight plank lines,
  the only remaining lever is lowering `textureDetileStrength` (0.4) or setting `textureDetile = 0`.

## 4. Expected visual result + receipts

- Wood panels (pierdoor02_law / CJ_SLATEDWOOD / wood detail textures): no diagonal streaks, no
  hard seams, no half-tile grain jumps; smooth grain (warp-only is a gentle phase bend).
- Ground/terrain (`main_terrainSplat`): tiling grid still broken by the smooth noise warp; second
  tap removed (−1 texture fetch on the base → slightly cheaper).
- Receipts unchanged: `[Detile] cfg on=1 strength=0.65 eff=0.65`, `[BldSplat] … terrainSplatPS`,
  `[BldPbrTex] …`, all `c3` uploads identical layout.
- Shader sizes: `main_terrainSplat` 380 slots (5 tex), `simpleDetailStochasticPS` 426 slots (3 tex),
  `simpleDetailPS` 197, `xboxBuildingStochasticPS` 159 — all ≤ 512.

## 5. Validation

- `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed** ("All shaders valid",
  4.03 s). Entry count unchanged (113).
- No `.cpp` edited → `cl /Zs` not applicable (skipped).
- Skipped: build/deploy/taskkill/INI or `E:\games` writes (game may be running); CSOs under
  `resources/cso/` deliberately NOT regenerated (that happens on the orchestrator's next build —
  the deployed CSOs still contain the pre-fix `terrainSplatPS.cso` / `simpleDetailStochasticPS.cso`
  until then).

Fix type: tiling break-up pier wood | Duration: ~35m | Files: shaders/include/Detile.hlsli, shaders/ps/simpleDetailStochasticPS.hlsl, docs/reports/tiling-breakup-pier.md
