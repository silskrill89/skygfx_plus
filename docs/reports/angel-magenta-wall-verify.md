# Angel — Magenta Wall Noise Fix Verification

- Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (145,576 lines, 16.78 MB; capped at 16 MiB — `[LogVol] capped bytes=16777277 cap=16777216`)
- Session window: `13:09:52` → `13:16:08` (game run, `[PROBE] TERM` at tail)
- Pipeline: `pipeline=4` (PIPELINE_GTAIV), `buildingPipe=2` (BUILDING_GTAIV), `vehiclePipe=9`, `colorFilter=7` (log:52)
- Verdict: **RESOLVED (indirect)** — no `blend(dev=1)` anywhere; every receipt shows device == rw.

## 1. [WallDepth] receipts

68 receipts total, all `ps2` path (0 xbox, 0 pbr). 0 `NODEPTH`. 0 with `blend(dev=1)`.

Every one of the 68:
```
blend(dev=0 src=5 dst=6 | rw vtx=0 src=5 dst=6)
```
Device `D3DRS_ALPHABLENDENABLE=0` now matches the rw tuple `vtx=0` on all
sampled opaque walls (hasAlpha=0, matA=255). Pre-fix the receipt showed
`blend(dev=1 ... | rw vtx=0 ...)` — that desync is gone.

Sample: log:94663 `tex='dt_road' hasAlpha=0 ... blend(dev=0 src=5 dst=6 | rw vtx=0 src=5 dst=6)`.

## 2. Named target textures

None of the five targets produced a `[WallDepth]` receipt in this run:

| texture | [WallDepth] | note |
|---|---|---|
| gen_chrome | absent | not drawn in window |
| block2_high | absent | only `texdb sibling 'LODblock2_high_LODcranes_DYN2_CJ' missed` (log:782) |
| ws_dudelogo | absent | not drawn in window |
| sandnew_law | absent | only `texdb sibling 'sandnew_law_seabed' missed` (log:783) |
| ws_carparknew2a | absent | not drawn in window |

These were the shot-frame offenders named in the code comment
(`buildingPipe.cpp:1000-1008`). They were not visited in this 6-min session, so
the fix is verified on the *class* (all 68 opaque walls, 0 desync), not on the
five specific textures. The invariant that produced the magenta speckle
(opaque wall drawn with device blend ON) no longer occurs in any receipt.

## 3. [BldTACRoll] and [BldPbrTexRoll]

- `[BldTACRoll]` occurrences: **0**
- `[BldPbrTexRoll]` occurrences: **0**
- Also `[BldPbrTex]`: 0, `[BldTAC]`: 0.

Expected, not a failure. These roll-ups are **PBR-building-path only**
(`bld_receipts.cpp:1538` / `:1608`, flushed by `bldRollPbrFlush`:1530 and
`bldRollTacFlush`:1600 via `bldRollWindow` at :1851 / :1917). This run is
`buildingPipe=2` (BUILDING_GTAIV), so the PBR building path never executed and
never populated the roll slots (`s_rollPbrSt.count == 0` short-circuits the
flush). To exercise them, run under `PIPELINE_PBR` (buildingPipe=3).

## 4. Residual observation (not magenta)

Two receipts show `atest(dev=0 fn=5 ref=2 | rw fn=5 ref=2)`:
`craproad6_LAe` (log:105176) and `dt_road` (log:105295). Device alpha-test OFF
while rw says `fn=5 ref=2`. Unrelated to the blend desync; alpha-test side, low
frequency (2/68), tracked separately. Blend state on those two is still
`dev=0 | rw vtx=0` (correct).

## 5. Owner map (file:line)

| item | location |
|---|---|
| **L3 pin fix** (raw device blend pin) | `src/render/buildingPipe.cpp:1010` inside `buildingPipe_setVertexAlpha` (fn @ :991; comment @ :995-1008) |
| L1/L2 sets (rw + driver cache) | `src/render/buildingPipe.cpp:992-993` |
| pin call sites | `:1999`, `:2442`, `:2917`, `:4064` |
| `[WallDepth]` receipt emitter | `src/render/buildingPipe.cpp:1226` (fn `bldWallDepthReceipt` @ :1039) |
| ps2 emit call | `src/render/buildingPipe.cpp:2149` |
| xbox / pbr emit calls | `:2528`, `:4616` |
| `[BldPbrTexRoll]` emitter | `src/render/bld_receipts.cpp:1538` (`bldRollPbrFlush` @ :1530) |
| `[BldTACRoll]` emitter | `src/render/bld_receipts.cpp:1608` (`bldRollTacFlush` @ :1600) |

## 6. Method

Read-only. `grep` over the live log for `[WallDepth]`, `[BldTACRoll]`,
`[BldPbrTexRoll]`, `[WallDepthSum]`; counted `blend(dev=0/1)`, `NODEPTH`,
`atest(dev=0)`; matched the five target texture names; mapped the pin and
receipt code in `src/render/buildingPipe.cpp` and `src/render/bld_receipts.cpp`.
No source edits.
