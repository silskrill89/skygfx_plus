# Magenta Wall Noise Analysis in IV Preset (v2) — receipt-driven

## Scope

Docs-only follow-up to `free-magenta-wall-iv-analysis.md`. Focuses the
06:07:40–06:08:12 IV-preset slice (`gamePreset=12` with PBR overrides) on
the five receipts named in the lane: `[BldPbrTexRoll]`, `[BldSplatRoll]`,
`[BldTACRoll]`, `[TreeRoll]`, and `[TexDbMiss]`. No source/INI edits and
no builds were made by this lane.

## Receipt semantics used

| Receipt | Ring/window | Fields used in this analysis |
|---|---|---|
| `[BldPbrTexRoll]` | 8 slots / 5 s (`bld_receipts.cpp:1490-1492,1538-1562`) | `tex`, `fmt`, `matA`, `tac`, `ha` (hasAlpha), `detail`, `ps` |
| `[BldSplatRoll]` | 8 slots / 5 s (`:1564-1597`) | `tex`, `detail`, `tile` |
| `[BldTACRoll]` | 8 slots / 5 s (`:1599-1632`) | `tex`, `tac`, `matA`, `alphaCarrying`, `forceALWAYS` |
| `[TreeRoll]` | 8 slots / 5 s (`treeWind.cpp:385-445`) | `tex`, `matA`, `psBind`, `fmt`, `lv`, `at`, `bl`, `zw`, `smp` |
| `[TexDbMiss]` | 32 distinct keys + 1/5 s overflow (`buildingPipe.cpp:382-460`) | `site`, `tex`, `ctx`, `fallback` |

## Evidence summary (06:07:40–06:08:12)

### 1. `gen_chrome` wall/fence — NODEPTH, blended, OPAQUE

- `[WallDepth]` shows `gen_chrome` ×1285, 06:07:39.948–06:08:06.090,
  `NODEPTH`, `blend(dev=1 src=5 dst=6 | rw vtx=0)`, `hasAlpha=0`,
  `ps=buildingPBRPS` (`class-g-splat-gate-code-proof.md` §2, `run-0608-triage.md`).
- `[BldTACRoll]` pairs `gen_chrome tac=1 matA=255 alphaCarrying=0 forceALWAYS=1`.
- `[BldPbrTexRoll]` does not retain `gen_chrome` in the 8-slot ring by the
  shot window (ring exhausted at startup; `class-g-splat-gate-code-proof.md` §7).

Interpretation: the wall is an opaque, alpha-less mesh drawn with a blended
device state and no depth write. That is the exact precondition for later
additive sprite batches to accumulate on wall pixels.

### 2. Terrain-splat R1 is excluded for the named wall materials

- `block2_high`, `gen_chrome`, `sjmlaeloda999`, `ws_dudelogo`,
  `macbrij2_LAe`, and `board64_law` have no `hasdetail=` entry in `texdb.txt`
  and every logged draw runs `ps=0CF3B1E8` (`buildingPBRPS`), never
  `1B19BD88` (`terrainSplatPS`) (`class-g-splat-gate-code-proof.md`).
- `[BldSplatRoll]` only names materials that actually carry `hasdetail=` and
  bind `terrainSplatPS` (e.g. `wallbluetinge256`, `sjmlawarwall5`, `BLOCK2`,
  `comptwall32`, `newall7`, `brickred2`).
- CPU gate `bldSplatTerrainOnly` is still absent (`noSurfaceGate` in the
  receipt string), so the slope gate in `buildingPipePS.hlsl`
  (`detailMix = saturate(mask*slope*lerp(1,slope,elev))`) remains the only
  runtime protection for walls that do carry detail.

Conclusion: magenta wall noise in this slice is not explained by the terrain
splat multiply on the named wall materials.

### 3. `ws_dudelogo` TexDbMiss at the shot

- `[TexDbMiss] site=bld tex='ws_dudelogo' ctx=pbr:no_texinfo -> fallback=faketexinfo`
  at 06:07:41.955 and 06:07:46.959 (`L372800`, shot instant).
- Open inconsistency: `texdb.txt:9289` contains a `ws_dudelogo` entry, but the
  runtime reports `no_texinfo` (possible lowercase key/name or load-order
  mismatch; not resolved by this lane).
- A TexDbMiss only substitutes TexInfo metadata (`faketexinfo`), not the
  texture, so it cannot by itself produce magenta; it can only mis-select
  material/detail treatment.

### 4. Deferred-additive sprite leak (ranked defect #1)

- `[SfConsensus] state=src/dst dev=5/6` at 06:07:45.199, 47.217, 49.272.
- `[SfFlushAddSum] cls=deferred forced=179` (06:08:03.653, `L394997`);
  peak 833 per 5 s window.
- `[SpriteQuad tag=flush70CF20 col=(0,0,0,255)]` (06:08:11.437, `L403784`);
  last `[SfFlushAddSample]` at 06:08:11.437 (`L403787`) binds
  `rwTex(128x128 d=32 f=6 ras=08249450 tex=other) vcol=[150,150,150,255]`.

Mechanism: the deferred-additive hold skips repair and leaves the device in
`dev=5/6` while caches expect `dev=2/2`. Additive sprites with stale vertex
colour then land on the NODEPTH `gen_chrome` wall without Z-write, producing
the 2×2 noisy speckle and magenta/pink halo.

### 5. `@hite` material-zero (black, not magenta)

- `[BldBlack] pbr @hite material-zero` repeatedly 06:07:45–06:08:11
  (`L372762` at 06:07:46.835; `[BldTex] @hite matCol=0,0,0` at 06:08:07.152).
- This is a black/blank surface and is not a magenta source.

### 6. `[TreeRoll]` shows no magenta foliage path in this slice

- Tree/foliage draws in the log are dominated by `TAC_OPAQUE`/`TAC_FADED`
  alpha-test paths with `psBind` and sampler tuples recorded by `[TreeRoll]`.
- The magenta wall in this slice is on building geometry (`gen_chrome`,
  `block2_high`, `ws_dudelogo`), not foliage; `[TreeRoll]` is included here
  to exclude foliage as the primary source and to name the alpha-test/sampler
  state if the magenta view is later re-captured on vegetation.

## Ranked root causes

| Rank | Candidate | Evidence | Status |
|---|---|---|---|
| 1 | Deferred-additive sprite leak | `[SfConsensus] dev=5/6`, `[SfFlushAddSum] cls=deferred forced=179`, `[SpriteQuad] col=(0,0,0,255)` | Proven defect #1, high visual |
| 2 | `gen_chrome` NODEPTH blended wall state | `[WallDepth] NODEPTH blend(dev=1) hasAlpha=0`; `[BldTACRoll] alphaCarrying=0 forceALWAYS=1` | L3 blend pin landed (`buildingPipe.cpp:948-963`) |
| 3 | `ws_dudelogo` TexDbMiss / faketexinfo | `[TexDbMiss] ... -> faketexinfo` at shot; `texdb.txt:9289` inconsistency open | Medium; not a direct magenta source |
| 4 | `@hite` material-zero | `[BldBlack] material-zero`, `[BldTex] matCol=0,0,0` | Black surface, low relevance |
| 5 | Terrain-splat detail multiply | Excluded for named materials (no `hasdetail=`, `buildingPBRPS` only) | R1 PASS |

## Receipt-driven conclusions

- The magenta wall noise is best explained by an opaque, NODEPTH, blended
  building draw (`gen_chrome`) followed by a deferred-additive sprite flush
  that leaves the device in the wrong blend state.
- R1 terrain splat and R2 TAC alpha exposure are excluded for the named wall
  materials; R3 stale stage-0 and R4 texture data remain low-probability.
- `[TreeRoll]` does not name a foliage source for this slice; it remains the
  right receipt to use if the magenta view is later re-captured on vegetation.

## Landed mitigations to verify (no further edits in this lane)

- L3 blend pin: `buildingPipe_setVertexAlpha()` pins `D3DRS_ALPHABLENDENABLE`
  to the cache value (`buildingPipe.cpp:948-963`).
- DXT1 alpha-carrying recognition in `bldTexFormatCarriesAlpha()`
  (`bld_receipts.cpp`, residual report §1).
- `bldSetTexture` dedupe no longer skips on `GetTexture` failure
  (`bld_material.cpp`, residual report §2).
- Terrain-splat self-guard: `buildingPipe_terrainSplatPS()` returns NULL when
  `buildingPBRVS` is absent (`bld_variants.cpp`, residual report §3).

## Open probes for the next run

1. Re-run the 06:07:46 repro with the L3 pin and DXT1 fix in place; expect
   `[WallDepth]` to show `blend(dev=0 ...)` for `gen_chrome` and no speckle.
2. Raise `[BldPbrTexRoll]`/`[BldSplatRoll]`/`[BldTACRoll]` from 8 to ≥32
   slots, or add a one-shot `[BldPbrTex]` receipt keyed on
   `gen_chrome`, `block2_high`, `ws_dudelogo`, `sjmlaeloda999` with
   fmt/D3D pointer/texinfo source/sampler/PS.
3. Resolve the `ws_dudelogo` TexDbMiss inconsistency against `texdb.txt:9289`.
4. Add a CPU `bldSplatTerrainOnly` gate (currently absent) so detail-carrying
   walls are explicitly gated by surface type instead of relying on the shader
   slope test alone.
5. Confirm `[BldTexKey]=0` in the rerun log for the magenta view.

## File:line evidence

- `src/render/bld_receipts.cpp:1490-1492` — 8-slot / 5 s roll constants.
- `src/render/bld_receipts.cpp:1538-1632` — `[BldPbrTexRoll]`/`[BldSplatRoll]`/`[BldTACRoll]` flush format.
- `src/render/treeWind.cpp:385-445` — `[TreeRoll]` flush format and fields.
- `src/render/buildingPipe.cpp:382-460` — `[TexDbMiss]` receipt.
- `src/render/buildingPipe.cpp:948-963` — L3 ALPHABLENDENABLE pin.
- `src/render/bld_variants.cpp:72-110` — terrain-splat self-guard and VS contract.
- `src/render/bld_material.cpp:291-365` — bldSetTexture dedupe readback.
- `docs/reports/class-g-splat-gate-code-proof.md` — R1/R2/R3/R8 verdicts.
- `docs/reports/free-magenta-wall-iv-analysis.md` — v1 slice evidence.
- `docs/reports/magenta-wall-residual.md` — landed fixes and correlated receipts.
- `skygfx_dbg.log` 06:07:40–06:08:12 — `[WallDepth]`, `[SfConsensus]`,
  `[SfFlushAddSum]`, `[SpriteQuad]`, `[TexDbMiss]`, `[BldBlack]`.

## Status

Docs-only. No source edits, no builds, no game runs. Report written to
`docs/reports/free-magenta-wall-iv-analysis-v2.md`.

FREE_TIER_OK
