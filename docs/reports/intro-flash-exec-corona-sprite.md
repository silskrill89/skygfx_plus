# Intro cutscene flashing-lights — P4 corona/sprite render-state hardening (implementation)

Lane: implementation (executor). Write scope honored: the 8 listed `src/render/*corona*/*sprite*`
TUs + this report only. No shader edits, no `tools/fast_build.py`, no `taskkill`, no writes to
`E:\games\gtasa_skygfx_plus\`; `gta_sa.exe` untouched. Validation limited to `cl /Zs`
(syntax-only) as assigned; the orchestrator owns the single build.

## Objective / budget
- Permanent P4 (docs/reports/intro-flash-render-state-plan.md §P4): no through-wall / dirty-state
  flashes from 2D light/corona/sprite draws. Make corona + sprite depth-test / depth-write / blend
  state **deterministic per pass** without relying on the broken software cache layer, close the
  structural "close restores 0/8" loop, and contain fault paths so state save/restore + the frame
  net always run.
- Evidence targeted (live log `skygfx_dbg.log`, intro window 03:59:34–04:00:20):
  `[CloudShield] captured dev zfunc=8 zen=0 -> canonical` ×5, quiet `[SfFlushCorona]`
  `pre(b=0 src=5 dst=6 … zen=0 zf=8)`, `[FlushDraw] s0(cop=3 ca2=0) blend=0` (Class-E solid
  square, black/orange band in shots), `[FlushDraw3L] dev≠rw=drv` drift, `[CMP2-POST] zen=0 zf=8`,
  `[FxAlphaGate] DEFER tag=PostFx.exit corona=1` ×5, `CoronaDepthExit`/`SfFlushCorona`/`SfFlushAddSum`
  receipts.
- Preserve: all existing receipt formats, SEH `__try/__finally` bracketing (Close on every exit
  path), `legacyFaithful` (`lf_win()`) gates, gameplay HUD/sprites/corona/cloud visuals, and the
  per-flush budget (hotpath ≈82 COM reads + TSS writes — no unconditional reads added).

## Findings (current-tree lines, pre-fix)

1. **Structural leak loop (primary, in-lane).** `spriteFlushShieldReplay` only rewrote a captured
   dead-depth pair (`zen=0` / `zf=ALWAYS|NEVER`) when the flush-boundary force had already run
   (`s_spriteFlushDepthHealed`, pre-fix `spriteflush_state.cpp:505`). Every other capture path —
   empty-hand-off flushes, a failed pre-read, a force that faulted — replayed `zen=0 zf=8` verbatim
   at Close, re-poisoning the next consumer: the exact "close restores 0/8 so the next flush sees it
   again" loop (`docs/reports/2d-light-plane-inventory.md:153`) that feeds `[CloudShield] captured
   dev zfunc=8 zen=0` and the dirty quiet-flush pre-state.
2. **Quiet-window flushes skipped the entry depth contract.** `spriteFlushEntryDepthContract`
   (pre-fix `spriteflush_camera.cpp:122-130`) gated on `g_inCoronasRender || g_inPointLightsRender ||
   SPRITE_WIN_FLUSH` only — but the contract runs *before* `Capture()` in the same hook invocation,
   so `SPRITE_WIN_FLUSH` was never open at that point. A quiet-window world batch (deferred corona
   atlas / SALodLights) therefore arrived at Capture with the leaked pair and (per 1) replayed it.
3. **Corona-atlas batch inside a cloud window was misclassified.** `coronaSlot` detection
   (pre-fix `spriteFlushShield.cpp:1151`) required `!anyWin`, so under `SPRITE_WIN_CLOUDS` a
   deferred corona-atlas batch took the cloud class, got **no** `[SfFlushCorona]` receipt, and —
   because `NoteDepthHealed` was gated `!cloudWin` — its forced depth repair was **not** persisted
   across Close (Close replayed the captured leak mid-cloud-body).
4. **Silent force failure.** When the forced block did not read back as the target,
   `spriteFlushAddTally(cls, 2, …)` only bumped the 5 s `[SfFlushAddSum] fail=` counter and the
   draw continued with unknown state (plan §P4.1 escalation was unimplemented).
5. **Class-E stage-0 witness only checked L1.** The replay guard's "a texture is bound" test was
   `s.rwStage0Raster != NULL` only; a device bind with an empty L1 raster (the documented lag in
   both directions, `spriteflush_consensus.cpp:356-371`) let a captured `cop=3 ca2=0`
   SELECTARG2(DIFFUSE) combine replay verbatim over a bound texture.
6. **Fault-path gaps.** (a) Both flush hooks were `__try/__finally` only — a device fault in `orig`
   propagated into the game's flush caller and skipped `spriteWindowCloseResync` by unwinding past
   it. (b) `CPointLights` body capture reads were unfenced with `bodyOwned` armed *after* the reads
   (a faulting read escaped with windows open and the additive block about to apply, nothing armed
   to undo it), and `pre.depth` was never seeded before `ZState_Save`. (c) `CoronaWindow_Close`
   ran its restore loop unfenced — a fault there would skip `SpriteWindow_FrameClose()`, the one
   leak policy, leaving producer windows open across frames (HUD/next-frame shielding).

### Out-of-scope producers (flagged, NOT edited — other lanes own these files)
- `[CloudShield] ZFUNC guard` → `src/core/main_scene.cpp:1409` (CClouds hygiene; plan §P4.3b).
- `[FxAlphaGate] DEFER tag=PostFx.exit` → `src/core/main_scene.cpp:709` (effectsForceAlphaBlock
  deferred path; plan §P4.3a).
- `[CMP2-POST] zen=0 zf=8` → `src/render/shadowContract.cpp:2041` (read-only composite probe;
  post-call canonical restore belongs there, plan §P4.3c).
- Radar mask `ZTEST=FALSE/ZWRITE=TRUE` span → `src/core/radar_hooks.cpp:381-391`.
  This lane's changes make the corona/sprite path repair deterministically **regardless** of what
  those writers leave behind; their own receipt counts can only fall to 0 when their lanes land.

## Fix (by file)

### `src/render/spriteflush_camera.cpp`
1. New `bool s_flushEntryWorldBatch` witness (`:39`) with doc block — set per 0x70CF20 hook entry.
2. `spriteFlushEntryDepthContract` gate now also opens on that witness (`:150-155`), keeping the
   original three legs (`g_inCoronasRender`, `g_inPointLightsRender`, `SPRITE_WIN_FLUSH`) untouched.
   The contract still runs **before** `Capture()`, so the canonical pair it pins is what the snapshot
   records — Close then persists canonical instead of the incoming leak. `legacyFaithful` early-out
   and the read-back-before-write / `ZState_ForceDepthTest` discipline unchanged.

### `src/render/spriteflush_state.cpp`
3. **World-close depth heal** (`:40-69`, `:134`, `:541-575`): new
   `SpriteFlushShield_SetWorldFlush(bool)` arms a per-bracket witness copied into
   `s_spriteFlushWorldHeal` at the outermost `Capture`. The replay's dead-depth rewrite now runs for
   `s_spriteFlushDepthHealed || s_spriteFlushWorldHeal` (`:550`): a captured `zen=0`/`zf=ALWAYS|NEVER`
   pair on a **world** 0x70CF20 bracket is rewritten to canonical `TRUE/LESSEQUAL` before the
   ZENABLE/ZFUNC replay — no extra reads (captured fields only), zero hot-path cost. Cloud
   sky-authored and 0x701FE9 screen-space brackets never arm it, so their verbatim replay (authored
   ZTEST=off / intentional depth-off) is byte-identical to before. Cleared on every Close/leak/no-
   device/fault path (`:108`, `:514`, `:697`, `:716`). New bounded receipt `[SfDepthHeal]`
   (first 8/run, `:560-571`).
4. **Stage-0 bound witness** (`:634-647`): the replay guard's texture-bound test is now
   `s.rwStage0Raster != NULL || device GetTexture(0) != NULL`; the device `GetTexture` (+Release)
   runs **only** on the non-canonical snapshot branch, so the canonical hot path pays nothing.
   Closes the "device has a texture, L1 empty" half of the Class-E replay gap.

### `src/render/spriteFlushShield.cpp`
5. **Corona-atlas under a cloud window** (`:1226-1249`): `coronaSlot` scan now runs for
   `hasBatch && !plWin && !corWin` (i.e. also while `cloudWin` is open); such a batch is classified
   `SF_FLUSH_ADD_CLASS_CORONA` and keeps the additive + canonical-depth policy. `NoteDepthHealed`
   condition widened to `(!cloudWin || coronaAtlas)` (`:1387`) so a forced depth repair on that
   batch persists across Close. Cloud sky batches bind cloud1/cloudmasked — never a `0xC3E000`
   corona texture — so they keep the cloud class and their authored depth replay (plan §P4 risk).
6. **Fail escalation** (§P4.1) — new `spriteFlushAddFailFallback` (`:1128-1180`, called `:1425`):
   on `ok==0` the target block is re-pinned through `pipeL3Set` (verified raw layer: live readback,
   write-on-mismatch, epoch bump — bypasses a lying redundant-state shadow without breaking the
   raw-write doctrine) plus `ZState_ForceZWrite` for the zstate-owned ZWRITE, then ONE
   `[SfFlushFail]` line carrying class/site/caller/cutscene + full pre/post/want tuples. Capped at
   8/run, **not** time-throttled (first-N only, so `dbglog_throttle`'s 64-slot hash contention can
   never starve it). Never fires on the live baseline (`fail=0` everywhere) — arms only on regression.
7. **Entry-contract witness** (`:1593-1594`): `s_flushEntryWorldBatch = shield && !cloudWin` set
   fresh on every 0x70CF20 entry (shield already gates batch>0 + device + `spriteFlushShield` INI),
   consumed by the contract at `:1603`. Cleared by construction for cloud batches; the 0x701FE9 site
   never sets it.
8. **World-close heal arming** (`:1624-1629`): `SpriteFlushShield_SetWorldFlush(spriteBatch>0 &&
   !cloudWin)` immediately before `Capture()`; the 0x701FE9 hook passes `false` explicitly
   (`:1884`) so a stale true can never leak into its screen-space bracket.
9. **Fault containment, both hooks** (`:1608-1670`, `:1875-1903`): inner `__try/__finally` (Close
   pairing, contract 2 — unchanged) nested inside an outer `__try/__except`. A device/com fault is
   now contained with a bounded `[FlushShield] flush FAULT code=… site=…` line (2 s throttle) instead
   of unwinding into the game; on a fault the window hand-off is deliberately skipped
   (`g_coronaBodyDone` stays armed — a faulted draw may never have rasterised the batch).

### `src/render/coronaShield.cpp`
10. **`pre.depth` canonical seed** (`:388-395`): `ZState_Save` overwrites with live values, but a
    fault before it ran (or its failed-readback default path) must never hand the exit replay an
    uninitialised `ZState`.
11. **Capture split + fence** (helper `coronaCapturePointLightSnapshot` `:218-286`, call site
    `:439-452`): the reads-only capture moved into a helper called inside its own `__try/__except`,
    and `bodyOwned` is armed **before** the capture — a fault mid-capture now leaves canonical seeds
    for the unread legs, still applies the body block, and the `__finally` exit replay hands the
    snapshot back. Previously the fault escaped the hook with windows open and nothing armed.

### `src/render/corona_window.cpp`
12. **Frame-boundary close fence** (`:470-519`): the whole state section (ZTimeline reads, the
    per-family `restoreClose` loop, snapshot/camera disarms, camera net) sits in one
    `__try/__except`; the handler re-runs every disarm the fault may have skipped and logs a bounded
    `[CoronaExit] frame-boundary close FAULT` line. `SpriteWindow_FrameClose()` + mirror re-derivation
    (`:525-529`) now run unconditionally — the one leak policy can no longer be skipped by a fault.

### Audited, no change needed
- `corona_state.cpp` — `coronaGetRS` canonical fallbacks, `coronaForceDepthTest` 3-layer read-back +
  `ZState` retry + `STILL DRIFT` receipt, `spriteRestoreZWrite` cross-layer guard: already
  deterministic; no defect found.
- `corona_draw.cpp` — per-draw shield gates (`lf_win`, window, INI levers), stage-0/TFACTOR repair,
  per-site depth policy + bounded receipts (`[CoronaDraw]`/`[ConeReceipt]`/`[PoolDepth]`): already
  per-draw deterministic; no defect found.
- `spriteflush_consensus.cpp` — device-authority 3-layer consensus, failed-read validity masks,
  deferred-additive-hold one-shot ledger, bounded `[SfConsensus]`/`[SfConsensusSum]` window: sound.
  **ZFUNC deliberately NOT added** to the consensus: `zstate.h` is the single sanctioned owner of
  ZENABLE/ZFUNC/ZWRITEENABLE writes, and the depth pair is covered by the entry contract + reassert
  + `ZState` (adding a second writer would break the epoch/ownership doctrine).
- Phase 2 (perf consolidation, optional): **skipped** — the only safe candidates would skip the
  pre-force device reads that produce the `[SfFlushAdd]`/`[SfFlushCorona]` `pre(...)` fields tools
  consume; not low-risk. Net cost of this pass: +2 `GetRenderState` per quiet flush (contract
  early-out when held), one corona-atlas scan per non-empty cloud-window flush, one `GetTexture`
  only on the non-canonical replay branch, and reads/writes only on the fail path. No unconditional
  per-flush reads added.

## Expected receipts (next run; all existing formats unchanged)
- **New, bounded:** `[SfDepthHeal] n=N/8 where=close world=1 captured(dev zen=… zf=…) ->
  canonical TRUE/LESSEQUAL` (first 8/run; fires only when a world bracket actually rewrites);
  `[SfFlushFail] n=N/8 cls=… site=… caller=… cutscene=… pre(…) post(…) want(…) refit=1`
  (first 8/run, never on a healthy run); `[FlushShield] flush FAULT code=… site=flush70CF20|flush701FE9`
  (2 s throttle, fault only); `[CoronaExit] frame-boundary close FAULT code=…` (2 s throttle, fault only).
- **Changed values, same format:** `[SfFlushCorona]` quiet/cloud-window `pre` should now show
  `zen=1 zf=4` (entry contract runs before the pre-read) or at minimum keep `post … zen=1 zf=4 ok=1`;
  `[FlushZ] enforced was zen=… zf=…` may now fire for quiet-window world batches (previously only
  corona/point-light windows); `[SfFlushAddSum]` may bucket a cloud-window corona-atlas batch under
  `cls=corona` instead of `cls=cloud` (policy label only — `win(clouds=1)` column unchanged).
- **Unchanged:** `[FlushDraw]`/`[FlushDraw3L]` (probe still records the *incoming* state — that is
  diagnostic truth; the repairs run after it), `[CoronaDepthExit]`/`[CoronaBlend]`/`[CoronaExit]`/
  `[PtLightBody]`/`[HaloDraw]`/`[SpriteQuad]`/`[SfStage0]`/`[SfConsensus]` formats and cadence,
  all `lf_win()`/`legacyFaithful` bypasses.

### Acceptance criteria (intro run, vs live baseline)
1. `grep -c "SfDepthHeal"` ≥ 0 (evidence the close no longer re-installs `0/8`; ideally >0 once,
   then the captured pair stops arriving) and quiet `[SfFlushCorona]` `pre zen=0 zf=8` rows → 0
   (post `zen=1 zf=4 ok=1` must remain 100 %).
2. `grep -c "SfFlushCorona"` may only grow (cloud-window receipts added); `SfFlushAddSum fail=0`;
   zero `[SfFlushFail]` on a healthy run (its presence = a real regression with full tuples).
3. `[FlushDraw3L]` `dev≠rw=drv` rows still repaired by consensus before the draw (`[FlushShieldReapply]`
   unchanged format); no new unbounded receipt — every new tag is first-N/throttled.
4. No `CoronaDepthExit DRIFT`, no `[CoronaDepth] STILL DRIFT`, no `[FlushShield] close FAULT`,
   zero `CRASHED`/`FAULT`; cloud cards, HeatHaze (0x701FE9), radar/HUD sprites and gameplay coronas
   visually unchanged; `legacyFaithful=1` smoke: no new gate fires (all new writes behind `lf_win()`
   / before-Capture paths that `lf` skips).
5. `grep -c "CloudShield.*captured dev zfunc=8 zen=0"` falls when the main_scene/radar/shadowContract
   producer lanes land; this lane alone cannot drive it to 0 (those files are out of write scope).

## Validation
- `cl /Zs` (syntax-only, VS2022 Enterprise x86 `vcvars32.bat`, include dirs + defines from
  `build/skygfx.vcxproj` Release|Win32 ClCompile block: `NDEBUG;_CRT_NONSTDC_NO_WARNINGS;
  _CRT_SECURE_NO_WARNINGS`, `/FS /Zc:threadSafeInit-`, `/W3`) on **all 8 scope files**:
  **exit 0, `OVERALL_FAIL=0`, zero errors** (run twice — once after the spriteflush edits, once
  after the final `corona_window.cpp` edit). Output: session temp `clzs_out.txt` / `clzs_out2.txt`.
- Warnings observed (all pre-existing, none from this lane's code):
  `C4005 _CRT_SECURE_NO_WARNINGS redefinition` (skygfx.h:2 vs command line — known harmless, same
  as intro-flash-exec-veh-contract.md) and 3× `C4805 DWORD/bool mix` at
  `spriteFlushShield.cpp:1350,1799,1800` — pre-existing expressions `preB != TRUE` / `preB == TRUE`
  in the quiet-window force block and `postFx701FE9FadedRepair` (RW's `rwplcore.h:1099` defines
  `TRUE !FALSE`, i.e. a C++ bool); this lane's added comparisons are bool/bool or explicitly cast.
- NOT run (orchestrator owns): `tools/fast_build.py` / `--check-shaders`, deploy, game launch,
  `taskkill`, any write under `E:\games\`.

## Risks / rollback
- Entry contract on quiet-window world batches adds depth enforcement where the reassert already
  forced the same pair; gated behind `spriteFlushShield` (INI) + `!legacyFaithful` + `!cloudWin`, so
  bisect levers and lf parity hold. Rollback: the `s_flushEntryWorldBatch` assignment
  (`spriteFlushShield.cpp:1593`).
- World-close heal changes Close's replayed depth only for world brackets that captured a
  *degenerate* pair; rollback: the `|| s_spriteFlushWorldHeal` term
  (`spriteflush_state.cpp:550`) / `SetWorldFlush` calls.
- Fault containment swallows faults the game might otherwise have handled; consistent with the
  existing CCoronas/CPointLights/flush-path containment doctrine (`never propagate a device fault`).

Fix type: bugfix+hardening (P4 corona/sprite state determinism: world-close depth heal + quiet-window entry depth contract + cloud-window corona-atlas classification + fail escalation + SEH fault containment) | Duration: 2026-12-26 05:10–05:47 UTC | Files: src/render/spriteflush_camera.cpp, src/render/spriteflush_state.cpp, src/render/spriteFlushShield.cpp, src/render/coronaShield.cpp, src/render/corona_window.cpp, docs/reports/intro-flash-exec-corona-sprite.md
