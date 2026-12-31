# SpriteFlush Subsystem Analysis (docs-only)

Lane: `docs/reports/free-spriteflush-analysis.md` (new file only; no code edits, no builds).

Date (UTC): 2026-12-24 06:40 → 11:12 (docs lane).

Latest IV preset run evidence (09:55-10:01): `[SpriteQuad]` 94 lines,
`[FlushDraw]` 95 lines, `[FlushShieldReapply]` 80 lines.

## Objective

Analyze the sprite-flush subsystem (receipts / owners / likely fixes) and
fold in the leak / refcount / fault-cleanup hardening pass as docs-only.

## Subsystem map (owners)

| Module | Role | Key entries |
|---|---|---|
| `src/render/spriteFlushShield.cpp` | Core flush-boundary shield: capture/replay bracket, `[SpriteQuad]` receipt, `[FlushDraw]` probe, additive re-assert, window-close resync, hook install | `SpriteFlushShield_Close` `:72-82`, `spriteWindowCloseResync` `:135-243`, `spriteQuadFlushReceipt` `:515-708`, `spriteFlushAdditiveReassert` `:985-1121`, `SpriteFlushIndexedDraw_hook` `:1126-1319`, `PostFxFlush_701FE9_hook` `:1324-1349`, `SpriteFlushShield_InstallHooks` `:1359-1424` |
| `src/render/spriteflush_state.cpp` | 3-layer snapshot capture, POD-only replay, geometry AddRef release, blend/alpha contract, stage-0 replay | `SpriteFlushShield_ReleaseLeakedCapture` `:49-62`, `SpriteFlushShield_Capture` `:68-219`, `SpriteBlendContract` `:301-390`, `spriteFlushShieldReplay` `:446-605` |
| `src/render/spriteflush_consensus.cpp` | Per-flush 3-layer divergence re-apply (device authority), read-validity mask, deferred additive hold, stage-0 consensus, bounded `[SfConsensus]` receipt window | `spriteConsensusHoldAdditive` `:30-48`, `spriteReapplyConsensus` `:151-239`, `spriteFlushConsensusStage0` `:314-389`, `spriteFlushReapplyConsensus` `:564-644` |
| `src/render/spriteflush_camera.cpp` | Flush-boundary camera restore + depth contract enforcement | `SpriteEnforceDepthContract` `:30-48`, `spriteFlushCameraRestore` `:71-105`, `spriteFlushEntryDepthContract` `:121-144` |
| `src/render/spriteWindow.cpp` | Unified window depth accounting (`SPRITE_WIN_*`) | `SpriteWindow_Open` `:35-48`, `SpriteWindow_Close` `:50-68`, `SpriteWindow_FrameClose` `:86-106` |
| `src/render/spriteflush_internal.h` | Cross-TU split interface (camera globals + internal entries) | `:14-23` |

## Receipts

| Receipt tag | Owner / line | Content |
|---|---|---|
| `[SpriteQuad] tag=flush70CF20` / `flush701FE9` | `spriteFlushShield.cpp:663-686` | count quads, `maxSize` px half-extent, `s0Bound`/`texSize`/`col`, `flushes`, `batchMax`, `win(...)` producer split (cloud/corona/pl/quiet), `maxWin`, `fvf`, `s0fmt`, `g39c`, `callers(...)` per-caller table |
| `[SpriteQuad] s0=NULL` | `spriteFlushShield.cpp:535-540` | bounded ~5 s warning when s0 is unbound |
| `[FlushDraw]` | `spriteFlushShield.cpp:1229-1246` | prim/nv/ni/batch/shield/caller, window flags, blend/src/dst/op/zw/zen/zf/atest/aref/tf, stage-0 cop/args, fvf/stride/diffA range |
| `[FlushDraw3L]` | `spriteFlushShield.cpp:1247-1254` | rw/drv/dev agreement for blend/src/dst/zw/zen |
| `[FlushShield] window closed ...` | `spriteFlushShield.cpp:238-242` | canonical world signature pushed L1+L2+L3 |

Other bounded diagnostics in this family:
`[SfFlushAdd]` (`spriteFlushShield.cpp:836-849`, 8/class per run, 5 classes),
`[SfFlushAddSum]` (`:801-807`, per 5 s), `[SfFlushAddSample]` (`:968-982`,
8 lines/run), `[SfConsensus]`/`[SfConsensusSum]`
(`spriteflush_consensus.cpp:500-557`, 8 samples/5 s window + window total),
`[SfStage0]` (`spriteflush_consensus.cpp:342-388`, 8/run),
`[FlushShieldReapply]` (`spriteflush_consensus.cpp:633-635`),
`[SfCamera]`/`[FlushCam]` (`spriteflush_camera.cpp:94-102`),
`[SpriteDepthFix]` (`spriteflush_camera.cpp:42-45`),
`[FlushZ]` (`spriteflush_camera.cpp:141-142`).

## Analyst note: ownership & the leak/refcount/fault-cleanup hardening pass

**Status: complete (docs-only, no re-validation run).** Hardening owner:
`docs/reports/leak-audit-sprite-corona.md` (06:45-06:54Z). Findings L1-L5 are
FIXED, O1/O2 noted as out of scope.

| # | Severity | Finding | Fix | Owner / line |
|---|---|---|---|---|
| L1 | HIGH (provable leak) | A `SPRITE_WIN_FLUSH` level still open at frame boundary was treated as "live capture"; frame net skipped. Both hook pairs close synchronously in `__finally`, no capture can span RenderEffects exit. Left the snapshot's `GetStreamSource`/`GetIndices` AddRef pair unreachable and latch stuck forever. | `SpriteFlushShield_ReleaseLeakedCapture()` (SEH-guarded) releases geometry refs + drops camera snapshots; `CoronaWindow_Close` now always runs `SpriteWindow_FrameClose()` | `spriteflush_state.cpp:49-62`, `corona_window.cpp` frame net |
| L2 | MEDIUM (SEH ref leak) | `IDirect3DBaseTexture9 *base` declared/released inside `__try` in `spriteFlushAddSampleReceipt`; a `GetLevelDesc` fault leaked the `GetTexture` AddRef | Hoisted `base` outside `__try`; `Release()` after handler | `spriteFlushShield.cpp:915-967` |
| L3 | LOW (SEH ref leak) | `IDirect3DSurface9 *ds` released inside `__try` in `haloDepthBound` / `coronaSourceReceipt` | Hoisted `ds`, `Release()` after handler | `coronaShield.cpp`, `corona_draw.cpp` |
| L4 | LOW (fault hygiene) | Faulted replay (`__except`) released geometry but left `s_flushCapCurCam`/`s_flushCapSceneCam` armed | Cleared identically to the no-device path | `spriteflush_state.cpp:595-604` |
| L5 | LOW (defensive) | Outermost capture overwrote `geom.stream0`/`geom.indices` without releasing stale refs from an aborted prior capture | Calls `spriteFlushReleaseGeometry(&s)` before re-seeding | `spriteflush_state.cpp:135-143` |

Additional hardening already in place (pre-existing, not from this audit):
- Capture arm before reads; pre-seed every field with world-canonical values so
  a partially-read snapshot replays canonical, never garbage
  (`spriteflush_state.cpp:69-134`).
- Outer close replays only at depth 1 (`spriteFlushShield.cpp:77-81`).
- Hook bracket uses `__try`/`__finally` so every exit path closes
  (`spriteFlushShield.cpp:1284-1313`, `:1340-1348`).
- Replay body is its own SEH fence (C2702) with no-device and fault cleanup
  paths both balancing geometry refs (`spriteflush_state.cpp:446-605`).
- Device is the authority in consensus; failed reads seed `0xFFFFFFFF` and never
  repair (`spriteflush_consensus.cpp:151-239,564-644`).
- `spriteWindowCloseResync` only consumes the CORONA hand-off on a non-empty
  batch (`spriteFlushShield.cpp:140-151`).

Known residual (out of scope, unfixed): `src/render/particles_gpu.cpp:835`
calls `SpriteFlushShield_Capture()` outside its `__try`; a Capture fault there
would leak that caller's own shader refs (frame net recovers the snapshot
geometry since L1).

## Likely fixes (owner targets, no code edits in this lane)

1. **Producer attribution** (`[SpriteQuad]` `maxSize=2338px`, 265k quads/5 s
   windows): highest-value open probe. The receipt now buckets by producer
   window via `spriteQuadFlushWinClass` (`spriteFlushShield.cpp:437-447`) and
   `callers(...)` via `spriteFlushScanCaller` (`:482-513`), but the exact
   oversized-quad producer still needs a run receipt to name it.
2. **`[FlushShieldReapply]` persistent repairs** (`src dev 5->2 / 7->2`,
   `dst 6->2`, `blend 0->1`, `zen 0->1`, `zw 1->0`): the three-layer divergence
   is repaired every flush; a persistent split indicates a raw L3 writer after
   the flush or an unhealed three-way split (skip receipt `why=split`
   `spriteflush_consensus.cpp:206`). Owner: `spriteflush_consensus.cpp` +
   `pipeline_state.cpp` (epoch/flush ordering).
3. **`spriteWindowCloseResync` canonical push** ordering contract (non-empty
   batch only) and CLOUDS-open skip (`spriteFlushShield.cpp:140-194`) must not
   be changed without re-reading `baseline-parity-windows.md` row 8.
4. **Stage-0 `SELECTARG2(DIFFUSE)` ignoring bound texture**: repair already
   landed in `spriteFlushConsensusStage0` (`spriteflush_consensus.cpp:314-389`)
   and the snapshot rewrite (`spriteflush_state.cpp:528-567`). Remaining:
   producer-side attribution.

## Hardening pass summary (docs-only)

- The spriteflush/ corona leak hardening pass is **documented complete** in
  `docs/reports/leak-audit-sprite-corona.md` (L1-L5 FIXED; O1/O2 noted).
- Coverage map confirms the Sprite/Corona backend is covered:
  `docs/reports/free-leak-audit-coverage-map.md:33` ("covered by
  `leak-audit-sprite-corona.md`", "Uncovered: none").
- The leak hardening pass is called out as highest-risk item #1 in the coverage
  priority list (`free-leak-audit-coverage-map.md:41`).

## Validation

None run in this lane (docs-only per dispatch; no builds). Evidence is
existing reports and source reads only. No code was edited.

## Files touched

- `docs/reports/free-spriteflush-analysis.md` (new)

Fix type: docs | Duration: 2026-12-24 06:40 UTC → 2026-12-24 11:12 UTC | Files: docs/reports/free-spriteflush-analysis.md
