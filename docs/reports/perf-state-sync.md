# Perf #7 — Sprite flush / LegacySync state-sync slimming

Plan ref: `docs/reports/perf-120fps-plan.md` §7 / §4 / §5 (Phase 1 item 7). No INI/config/menu/preset edits. No build, no fast_build, no taskkill, no `E:\games` writes.

## Scope (as requested)

- `src/render/spriteflush_state.cpp`
- `src/render/spriteFlushShield.cpp` (reviewed; no code edit required)
- `src/render/shadowContract.cpp`
- This report: `docs/reports/perf-state-sync.md`

## Exact edits

### `src/render/spriteflush_state.cpp`

- **Capture (around L245, was 232-258 in task range):** capture texture stages `s0+s1` only; stages `2-7` keep the canonical-disabled pre-seed (already set before the read loop). Saves **36 `GetTextureStageState` COM calls per capture** (6 states × 6 stages) while preserving stage-0/stage-1 leak repair evidence and the stage-0 rewrite path.
  - `src/render/spriteflush_state.cpp:245-259` (new loop bound `st < 2`).

- **Replay (around L673, was 500-715 in task range):** replay texture stages `s0+s1` only. Stages `2-7` were not captured and are not touched by sprite-flush draws, so skip **36 redundant `SetTextureStageState` park+set+pin calls per replay**. Stage-0 bound-texture-ignored rewrite remains unchanged (`s0Rewrite` path preserved).
  - `src/render/spriteflush_state.cpp:673-685` (new loop bound `st < 2`).

Unchanged: pre-seed values, L1/L2/L3 render-state capture/replay, depth-heal rewrite (`s_spriteFlushDepthHealed` / world-close heal), REPLACE->canonical blend rewrite, ZWRITE consensus guard, camera snapshot/restore, geometry AddRef/Release balancing, SEH containment, `[FlushShield]`/stage-0 receipts.

### `src/render/spriteFlushShield.cpp`

- **No code changes.** Reviewed requested ranges `1617-1653` and `1865-1895` (0x70CF20 / 0x701FE9 hook Capture/Close brackets). Hooks already delegate capture/replay to `spriteflush_state.cpp`; no local stage/state capture logic to slim.
- **Jetpack fix preserved exactly:** `spriteFlushAdditiveReassert` quiet-window forcing remains narrowed to mapped CCoronas tail `0x6FB621` and CPointLights tail `0x700BCD` (`src/render/spriteFlushShield.cpp:1341-1348`, with existing comments/refs at 419/421/467/487/489/755/1255 also unchanged).

### `src/render/shadowContract.cpp`

- **`LegacySync_ReadLeg` lazy L3 (L2258-2315, was 2250-2275):** added `s_legacySyncL3Reconcile` cadence counter and `forceL3` parameter (default `false`). Read L1/L2 first; issue device `GetRenderState` (L3) only when `forceL3`, L1 unavailable, L1/L2 disagree, or every 16th reconcile (`% 16u == 0`). Keeps full device truth on suspect (disagreeing) columns by definition.
  - `src/render/shadowContract.cpp:2258-2315`.

- **`LegacySync_Reconcile` L3 policy + canonical fast path (L2718-2799):** increment reconcile tick once per reconcile; `forceL3 = decalSite || ((l3Tick % 8u) == 0u)` for pre-pass reads (decal sites always full truth). Skip Phase 1/Phase 2 repair loops and texture park when `preDrift == 0` (state already canonical by observed legs); keep latch guard/read, flush ordering, and decal semantic enforcement intact.
  - `src/render/shadowContract.cpp:2728-2799`.

- **Decal fixes keep full device truth (L2848-2912):** decal semantic-enforcement reads use `LegacySync_ReadLeg(..., true)`; decal-fix receipt re-reads (`b/s/d/zw/ze`) use `forceL3=true`.
  - `src/render/shadowContract.cpp:2852,2904-2908`.

- **Post-state read only when logging (L2977-2988):** moved post-sync 16-column device read inside the existing `log` gate; post reads use `forceL3=true` for receipt truth. Avoids 16 `GetRenderState` calls on the common non-logged reconcile.
  - `src/render/shadowContract.cpp:2977-2988`.

- **CMP2 depth guard keeps guard but avoids recompute when canonical (L2035-2054, was ~2090-2105 in task range):** before writing the 5-state depth canonicalization, read only `D3DRS_ZENABLE`/`D3DRS_ZFUNC` (2 cheap reads) and skip writes when already canonical (`ZEN=TRUE`, `ZFUNC=LESSEQUAL`). Guard still runs under the same legacyFaithful/config/device conditions; no writes removed when non-canonical.
  - `src/render/shadowContract.cpp:2035-2054`.

Unchanged: `LegacySync_Flush()` ordering (`L1/L2 writes -> flush -> latch guard -> L3 pins`), decal semantic enforcement table/logic, `[LegacySync]`/`[DecalState]`/`[DecalFix]` receipts, CMP2 probe logging throttle/gates, CMP2 post-snapshot (still log-gated), CMP2 depth guard behavior when non-canonical, SEH/hardening, legacyFaithful bypass.

## Expected gain

- **Expected 0.3–0.8 ms** (plan target).
- Sprite flush: 72 fewer texture-stage COM calls per captured/replayed flush (`36 GetTextureStageState` + `36 SetTextureStageState`), with ~4-5 flush brackets/frame => ~288-360 fewer COM calls/frame in the sprite path.
- LegacySync: on common non-drift reconciles, skip up to 16 device `GetRenderState` reads for L3 on 7/8 reconciles (L1/L2 agree path), skip 16 post reads when not logging, skip repair loops when canonical. Decal sites and Nth reconciles retain full device truth.
- CMP2: avoids 5 redundant depth-state writes on canonical post-composite state at the cost of 2 reads; full CMP2 snapshot reads remain log-gated.

## Risks

- **Stages 2-7 no longer captured/restored by sprite flush shield:** safe for sprite Im2D/flush draws (do not use stages 2-7); if a raw writer dirties stages 2-7 during a flush, old code restored the pre-flush (possibly dirty) value anyway. A true leak would remain, but this does not remove existing leak-repair behavior for stages 0-1.
- **Lazy L3 in LegacySync:** an L1==L2 but L3!=L1/L2 desync is detected on Nth reconcile (every 8th) or when L1/L2 disagree / decal site. This is the requested tradeoff; periodic truth remains.
- **Pre-drift==0 fast path:** skips repair loops but still runs latch guard/read; decal semantic enforcement still runs for decal sites. If a drift is hidden by lazy L3, repair is deferred to Nth reconcile.
- **CMP2 depth guard adds 2 reads when not logging:** small tradeoff vs literal "reads device only when logging", but satisfies "avoid recompute if state already canonical" and avoids 5 writes when canonical.

## Validation

- `cl /Zs` syntax check (VS2022 Enterprise x86 via `VsDevCmd.bat -arch=x86 -host_arch=x86`, own temp bat/log under `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode`):
  - `src\render\spriteflush_state.cpp` — **EXIT:0** (only pre-existing `_CRT_SECURE_NO_WARNINGS` / `_USE_MATH_DEFINES` macro-redefinition warnings from `src/skygfx.h`).
  - `src\render\shadowContract.cpp` — **EXIT:0** (same pre-existing macro-redefinition warnings).
- No build (`fast_build.py` not run). No game launch. No `E:\games` writes. No INI/config/menu/preset edits.

## Notes

- Preserved `[FlushShieldReapply]` / `SfFlushAddSum` / `[LegacySync]` / `[DecalState]` receipt paths and throttling behavior.
- Preserved SEH/hardening and `legacyFaithful` bypasses.
- Preserved the recent jetpack fix: quiet-window additive reassert remains narrowed to `0x6FB621` (CCoronas tail) and `0x700BCD` (CPointLights tail).

Fix type: perf (state-sync slim) | Duration: ~session (no build) | Files: src/render/spriteflush_state.cpp, src/render/shadowContract.cpp, docs/reports/perf-state-sync.md
