# Magenta Wall Noise Analysis in IV Preset (06:07:40-06:08:12)

## Issue Summary
Magenta/pink wall noise observed in the 06:07:40-06:08:12 log slice of the IV-preset run (gamePreset=12 with PBR overrides). Primary suspect: deferred-additive sprite leak accumulating on NODEPTH wall geometry.

## Key Evidence (06:07:40-06:08:12 slice)

1. **gen_chrome wall/fence** (High ranked §4.3 candidate A):
   - `WallDepth` 100% NODEPTH, 1,285 draws 06:07:39.948–06:08:06.090 (`L362305–L396877`)
   - Paired with `block2_high`, ps=0CF3B1E8 = `buildingPBRPS`, blend dev=1 src=5 dst=6, hasAlpha=0
   - `BldTACRoll` lists `gen_chrome tac=1 matA=255 alphaCarrying=0 forceALWAYS=1`
   - §5 row 3: proven PASS that R1 splat detail does not reach gen_chrome (no detail pointer → NULL return from `buildingPipe_terrainSplatPS`)
   - NODEPTH + blended state means wall does not Z-write; subsequent additive sprites pass Z-test and accumulate on wall pixels → **halo-over-wall + noisy speckle**

2. **ws_dudelogo TexDbMiss** (Medium-High ranked §4.3 candidate B):
   - `[TexDbMiss] ws_dudelogo pbr:no_texinfo → faketexinfo` at 06:07:41.955 and **06:07:46.959** (at the shot, `L372800`)
   - Fallback = shared `faketexinfo` (substitutes TexInfo metadata, not the texture)
   - Open inconsistency: texdb.txt:9289 has ws_dudelogo entry but runtime reports `no_texinfo` (lowercase key/name or load-order mismatch)
   - TexDbMiss cannot by itself produce magenta — explains only material/splat treatment

3. **Deferred-additive sprite leak** (§5 ranked defect #1, High visual):
   - `[SfConsensus] state=src/dst dev=5/6` at 06:07:45.199, 47.217, 49.272 (1st leak inside slice)
   - `[SfFlushAddSum] cls=deferred forced=179` (06:08:03.653 `L394997`) / 833 peak per 5 s window
   - `[SpriteQuad tag=flush70CF20 col=(0,0,0,255)]` (06:08:11.437 `L403784`) — black-vertex additive sprite batch
   - Only 8 `[SfFlushAddSample]` lines; last 06:08:11.437 `L403787` `site=flush70CF20 caller=00714019 ... rwTex(128x128 d=32 f=6 ras=08249450 tex=other) vcol=[150,150,150,255]`
   - **Mechanism**: deferred-additive-hold skip-repair leaves device in blend dev=0/src/dst=5/6 while caches expect dev=2/src/dst=2; additive sprites with wrong vertex colour (or chroma-tinted) drawn after NODEPTH walls land on wall pixels without Z-write → **2×2 noisy speckle + magenta/pink halo**

4. **@hite material-zero** (Medium ranked §4.3 candidate C):
   - `[BldBlack] pbr @hite material-zero` repeatedly 06:07:45–06:08:11 (`L372762` 06:07:46.835; `[BldTex] @hite matCol=0,0,0` 06:08:07.152)
   - Black/blank surface, not a magenta source

5. **Black rectangle/C-arcs** (§4.2): track sprite flush path, not shadow pass

## Ranked Root Causes

| Rank | Candidate | Why |
|---|---|---|
| 1 | **Deferred-additive sprite leak** (defect #1) | Holds device in α-blend/blend-off while caches stay additive; additive sprites accumulate on NODEPTH walls without Z-test → noisy speckle. SfConsensus leak at 06:07:45.199 (first inside slice). Matches 2×2 speckle and Wasted left-wall noise. |
| 2 | **gen_chrome NODEPTH blended wall state** | Wall drawn NODEPTH + blended (dev=1 src=5 dst=6, hasAlpha=0). No depth write enables later sprite accumulation. TAC_OPAQUE forces ALWAYS, but the blend state persists and invites additive-overdraw. |
| 3 | **ws_dudelogo TexDbMiss / faketexinfo fallback** | Named at shot instant but only substitutes metadata, not texture. Open inconsistency with texdb.txt:9289 entry. Could mis-select material detail but not directly produce magenta. |

## Likely Fix

Three-part fix, ordered by impact:

**1. Fix blend/depth guard for opaque building draws** (`src/render/buildingPipe.cpp`):
- In the WallDepth / PBR building callback entry guard, force `rwALPHATESTFUNCTIONALWAYS` + `D3DCMP_ALWAYS` when `TAC_OPAQUE && hasAlpha=0`, and force blend mode to `dev=2 src=2 dst=2` (opaque, no blend) instead of leaving `dev=1 src=5 dst=6`. This prevents additive sprite batches from accumulating on wall texels. Same pattern as the sprite-flush consensus repair (`src/render/spriteflush_consensus.cpp:30-47,176-180`).

**2. Fix deferred-additive sprite hold** (`src/render/spriteflush_consensus.cpp`):
- When the consensus hold triggers `deferred-additive-hold`, either (a) force the held batch to draw with correct additive state + Z-test on instead of leaving stale blend state, or (b) cancel the deferred batch entirely when hold triggers. The hold currently skips repair every ~2 s (06:07:45.199, `06:07:49.272`), leaving the device in a broken blend state that then overlays on NODEPTH geometry.

**3. Raise [BldPbrTexRoll] ring and add one-shot receipts** (`src/render/bld_receipts.cpp` + `src/render/buildingPipe.cpp`):
- Increase the [BldPbrTexRoll] ring from 8 to ≥32 slots (or add a one-shot [BldPbrTex] receipt keyed on the four suspect names: `gen_chrome`, `block2_high`, `ws_dudelogo`, `sjmlaeloda999` with fmt, D3D pointer, texinfo source, sampler, PS). This names the actual texture/PS binding at the shot, confirming/refuting the gen_chrome/blend hypothesis. Current 8-slot ring exhausted at startup; by 06:07:44 it no longer holds gen_chrome (it lists des_reftower1, black64, des_pylon1, sanpedock7, BLOCK, chromepipe2_64HV, des_refpipes).

**Evidence grounding**: 
- R1 excluded for all wall candidates (no detail pointer, `buildingPBRPS` on every draw, `noSurfaceGate` absent).
- R2 excluded: all four wall candidates have `alphaCarrying=0` proven (DXT1/X8R8G8B8 formats with no alpha channel), so `ALWAYS` cannot expose hidden RGB — residual DXT1-all-transparent black is chroma-not, per `class-g-splat-gate-code-proof.md:233-234`.
- The deferred-additive sprite leak is proven defect #1 (High visual) with SfConsensus + SfFlushAddSum + SpriteQuad col=(0,0,0,255) as receipts.

Fix type: docs | Duration: 11:00-11:14 UTC | Files: docs/reports/free-magenta-wall-iv-analysis.md

FREE_TIER_OK