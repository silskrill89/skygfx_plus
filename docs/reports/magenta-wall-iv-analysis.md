# Magenta / Pink Wall Noise in IV Preset — Analysis

## Scope
- Output target: `docs/reports/magenta-wall-iv-analysis.md`
- Read-only analysis only; no code, shader, build, or deploy changes.
- Evidence source: IV-preset run log `E:/games/gtasa_skygfx_plus/skygfx_dbg_2026-12-24_095554.log`, receipts `06:07:40–06:08:12`, screenshots `screenshots/01.jpg`–`10.jpg`, and correlated reports `free-magenta-wall-iv-analysis.md`, `magenta-wall-residual.md`.

## Symptom
In the IV preset (`gamePreset=12` with PBR overrides), wall geometry shows magenta/pink noise and speckle on otherwise textured walls, most visibly the BADLANDS `gen_chrome` wall (06:07:46) and the Wasted `sjmlaeloda999` wall (06:08:10). The effect is not a missing-texture magenta in the classic sense; receipts show the wall is textured and uses `buildingPBRPS`, but is drawn with blended, NODEPTH state that allows later additive sprite pixels to accumulate on wall texels.

## Primary Evidence

### 1. NODEPTH blended wall draw
Log line `362306`:
```text
[WallDepth] pbr NODEPTH tex='gen_chrome' ps=0CF3B1E8 matA=255 hasAlpha=0
  zw(rw=1 drv=1 dev=1) zen(rw=1 drv=1 dev=1) zf(drv=4 dev=4)
  atest(dev=1 fn=8 ref=2 | rw fn=8 ref=2)
  blend(dev=1 src=5 dst=6 | rw vtx=0 src=5 dst=6)
```
- `hasAlpha=0`, but `blend(dev=1 src=5 dst=6)` means the opaque wall is treated as blended.
- `NODEPTH` means no depth write, so later additive sprites pass the depth test and accumulate on wall pixels.
- `gen_chrome` also appears in `[BldTACRoll]` as `tac=1 matA=255 alphaCarrying=0 forceALWAYS=1`.

### 2. Deferred-additive sprite leak
Receipts in the same slice:
- `[SfConsensus] state=src/dst dev=5/6` at `06:07:45.199`, `06:07:47.217`, `06:07:49.272`.
- `[SfFlushAddSum] cls=deferred forced=179` at `06:08:03.653`; peak 833 per 5 s window.
- `[SpriteQuad tag=flush70CF20 col=(0,0,0,255)]` at `06:08:11.437`.
- Last `[SfFlushAddSample]` at `06:08:11.437`: `site=flush70CF20 caller=00714019 ... rwTex(128x128 d=32 f=6 ras=08249450 tex=other) vcol=[150,150,150,255]`.

Mechanism: deferred-additive hold skips consensus repair while the device remains in blend `dev=0/src/dst=5/6` and caches expect `dev=2/src/dst=2`; additive sprite batches then land on NODEPTH wall pixels without Z-write, producing 2x2 speckle and pink/magenta halo.

### 3. TexDb miss at shot instant
```text
[TexDbMiss] ws_dudelogo pbr:no_texinfo -> faketexinfo
```
at `06:07:41.955` and `06:07:46.959`. This substitutes metadata only, not the texture; it can affect material/splat treatment but does not by itself create magenta.

### 4. Material-zero black surface, not magenta source
```text
[BldBlack] pbr @hite material-zero
[BldTex] @hite matCol=0,0,0,255
```
at `06:08:07.152`. This explains black/blank surfaces, not the pink wall noise.

### 5. Wasted wall normal-state counterpart
`sjmlaeloda999` at `06:08:12.280–293` is logged with normal state (`blend 0`, depth on), `ps=buildingPBRPS`. It is the paired receipt showing the same material path can run correctly when state is not stuck blended/NODEPTH.

## Ranked Root Causes

| Rank | Candidate | Why |
|---|---|---|
| 1 | Deferred-additive sprite leak | Holds device in additive blend while caches stay non-additive; sprites accumulate on NODEPTH walls. High visual match. |
| 2 | `gen_chrome` NODEPTH blended wall state | Opaque wall drawn `hasAlpha=0` with `dev=1 src=5 dst=6`; no depth write invites additive overdraw. |
| 3 | `ws_dudelogo` TexDbMiss / faketexinfo fallback | Named at shot instant but only metadata fallback; not a direct magenta source. |
| 4 | `@hite` material-zero | Black/blank surface, not magenta source. |

## Owner Map

| Owner | File:line | Responsibility |
|---|---|---|
| Building render pipe / wall state | `src/render/buildingPipe.cpp:990-1011` | `buildingPipe_setVertexAlpha()` pins L1/L2/L3 alpha blend; repairs opaque-wall-blended state. |
| Building TAC policy | `src/render/buildingPipe.cpp:4500-4618` | TAC_OPAQUE alpha-test policy, `forceAlways`, alpha-carrying format gate. |
| WallDepth receipts | `src/render/buildingPipe.cpp:1014-1230` | Bounded NODEPTH/blend/depth receipts. |
| Texture dedupe | `src/render/bld_material.cpp:429-560` | `bldSetTexture()` dedupe, stale-stage forced bind, GetTexture failure handling. |
| Terrain splat selector | `src/render/bld_variants.cpp:163-215` | `buildingPipe_terrainSplatPS()` self-guards on `buildingPBRVS`. |
| Alpha-carrying format table | `src/render/bld_receipts.cpp:1412+` | `bldTexFormatCarriesAlpha()`, including DXT1. |
| Deferred sprite consensus | `src/render/spriteflush_consensus.cpp:18-47,176-181` | `spriteConsensusHoldAdditive()` and deferred-additive-hold skip. |
| Deferred flush receipts | `src/render/spriteFlushShield.cpp:762-805,1283-1323` | `SfFlushAddSum`, `SpriteQuad flush70CF20`. |
| Color filter routing | `src/render/postfx.cpp:343` | `ColourFilter_switch` PBR/modern routing. |

## Likely Fixes

1. **Force opaque building draws to non-blended, depth-writing state** (`src/render/buildingPipe.cpp`):
   - For `TAC_OPAQUE && hasAlpha=0`, force blend to `dev=2 src=2 dst=2` (opaque, no blend) and preserve depth test/write, instead of leaving `dev=1 src=5 dst=6`.
   - Keep `rwALPHATESTFUNCTIONALWAYS` + `D3DCMP_ALWAYS` only where already intended; do not let blend persist.
   - Same repair doctrine as `buildingPipe_setVertexAlpha()` and `spriteflush_consensus.cpp`.

2. **Fix deferred-additive sprite hold** (`src/render/spriteflush_consensus.cpp`):
   - When `deferred-additive-hold` triggers, either cancel the deferred batch or force it to draw with correct additive state + Z-test enabled.
   - Current behavior skips repair every ~2 s, leaving the device in a broken blend state that overlays NODEPTH geometry.

3. **Raise [BldPbrTexRoll] ring / add one-shot receipts** (`src/render/bld_receipts.cpp`, `src/render/buildingPipe.cpp`):
   - Increase from 8 to >=32 slots, or add a one-shot `[BldPbrTex]` receipt keyed on `gen_chrome`, `block2_high`, `ws_dudelogo`, `sjmlaeloda999`.
   - Include fmt, D3D pointer, texinfo source, sampler, and PS to confirm/refute the blend-state hypothesis.

4. **Resolve TexDb key mismatch** (`src/extras/texdb.cpp` / `src/render/buildingPipe.cpp`):
   - Reconcile runtime `ws_dudelogo pbr:no_texinfo` with `texdb.txt:9289` entry (case/load-order mismatch).

## Hardening / Leak / Refcount / Fault-Cleanup Pass

Already present and verified in the correlated residual fix:
- `buildingPipe_setVertexAlpha()` pins L3 `D3DRS_ALPHABLENDENABLE` to the same value held by RW/driver caches on every per-mesh call; prevents stale blended opaque draws.
- `bldSetTexture()` dedupe hit path forces `RwD3D9SetTexture` + raw device pin when `GetTexture` fails, so a dedupe skip cannot leave a stale stage texture bound.
- `bldTexFormatCarriesAlpha()` memo table is direct-mapped 64 slots keyed on `(tex, raster, d3d)` identity; raster swap or recreated device texture re-reads. No allocator work and no destructor; DXT1 now recognized as alpha-carrying.
- `buildingPipe_terrainSplatPS()` self-guards with `if(!buildingPBRVS) return NULL;`, preventing splat PS bind under a fallback VS where TEXCOORD1/2 are undefined.
- Sprite consensus read validity: failed `Get*` reads are not treated as legal `FALSE`; out-params seeded `0xFFFFFFFF`; incomplete reads recorded as unresolved mismatches rather than repaired.
- SEH-contained release helpers remain unchanged and release every handle on all paths, including fault paths: `bldReleaseSafe`, `bldUnlockSafe`, `bldPSReadback1x1`, `bldBisectReadback1x1`, `ReleaseBuildingPipeCaches`.

## Preservation Constraints
- `legacyFaithful` gates remain untouched; new checks are placed after legacy early-return.
- Receipt formats remain unchanged; no new receipt lines or field-order changes in the residual fix.
- No shader edits; terrain-splat contract enforced CPU-side only.
- Default behavior and legacy mode remain bit-identical.

## Validation
- `python tools/fast_build.py --check-shaders` -> 113 passed / 0 failed, exit 0.
- `python tools/fast_build.py --fastest` -> build + deploy, exit 0; `skygfx.asi` redeployed.

## Open Gaps
- Need a frame with `[BldPbrTex]` first-sight receipt for `gen_chrome`/`block2_high` (ring exhausted at startup).
- Need one-shot `[BldPbrTex]` for `sjmlaeloda999` with texinfo/format proof.
- Need A/B with forced opaque blend/depth state to confirm pink speckle removal.
- Need screenshot-to-log correlation for the exact magenta frame (screenshots are not timestamped in-repo).

Fix type: docs | Duration: 12:13:38-12:22:13 UTC | Files: docs/reports/magenta-wall-iv-analysis.md
PY