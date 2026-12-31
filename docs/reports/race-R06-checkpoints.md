# Race R06 — Checkpoint progression engine (P2)

Status: bounded, compile-clean standalone engine implemented, build-wired, harness-verified.
Lane: `fixer` (R06). Snapshot: 2026-12-25T19:15:50Z (start) → 2026-12-25T19:17:30Z (end). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs: `docs/plans/mcla-sa-definitive-edition-plan.md` §5.3/§5.8/§8.1/§8.2/§9 P2 R06/§11, `docs/reports/race-R04-core-hooks.md`, `docs/reports/race-R01-data-parser.md`, `docs/reports/race-R28-route-packs.md`, `src/race/race_data.h`, `src/race/race_internal.h` (read-only), `src/race/race_state.h`, `src/race/race_core.h`, `src/race/race_hooks.cpp` (read-only).

Write scope honoured: new `src/race/race_checkpoints.h`, `src/race/race_checkpoints.cpp`; `build/skygfx.vcxproj` + `.filters` (only `race_checkpoints.h/.cpp` added); this report. Not edited: `race_data.*`, `race_internal.h` (R01 lock), `race_core.*`/`race_state.*`/`race_hooks.*` (R04 lane files), `main_hooks.cpp`, `skygfx.h`, menu/world files, INI/ASI files, data packs.

## 0. Outcome

- **Standalone engine** (no edit to `race_core.cpp` / `main_hooks.cpp`; R06 state is self-contained and exposes the API R07–R10 call). No game hook / device / memory write in this TU.
- **Route consumption**: `Reset*` resolves a route (`RaceData` store by id or a caller-supplied `const RaceRoute*`), validates + sanitises all checkpoints under an SEH fence, and copies them into a fixed static POD array (`RaceCheckpointState`, `.bss`, no heap). The R01 store can be released afterwards without dangling pointers.
- **Trigger math**: circle + height band for `ring`/`arrow`/`finish`; gate line (plane crossing perpendicular to optional `heading`, lateral half-width = `radius`, height band) for `kind=gate`, with circle fallback when no heading or when inside the gate volume without crossing; swept-segment test from previous-update position to current position (+ up to 2 m along velocity) over the current checkpoint only.
- **Ordering / laps / splits**: only the current checkpoint triggers; entering a future checkpoint out of order is counted (`outOfOrderCount`, latched on entry) and never advances; after the last checkpoint the route wraps to index 0 while `lap + 1 < lapCount`, else finishes. Per-checkpoint split ms (`splitMs[i]`) and elapsed ms (`elapsedAtMs[i]`) plus `lastSplitMs`; lap split baseline resets at each lap wrap.
- **Timing**: `dtMs` accumulated into `totalMs`, single-update clamp 60 000 ms, 24 h cap (`RACE_CP_TOTAL_CAP_MS`), overflow guarded (saturates, never wraps). Non-finite position/Inf/NaN rejected before any time advance.
- **Receipts** (bounded: one per checkpoint advance, one lap line per lap wrap, two lines at finish, one-shot abort/fault/skip):
  - `[Race] checkpoint i=<1-based> total=<ms> split_ms=<ms>` (every advance, lap wrap and final checkpoint)
  - `[Race] checkpoint lap=<1-based lap> i=<1-based> total=<ms> split_ms=<ms>` (lap wrap)
  - `[Race] checkpoint finish cps=<n> laps=<n> total=<ms> split_ms=<ms>` (finish sample)
  - `[Race] checkpoint abort i=<index> total=<ms>`, `[Race] checkpoint fault where=update`, `[Race] checkpoint skip reason=invalid_or_fault` (one-shot)
- **Build**: `python tools/fast_build.py --fastest` exit 0 first attempt (no retries); `race_checkpoints.obj` built (93,864 B); ASI 3,193,344 bytes, mtime 2026-12-25T19:17:03Z; ASI contains `[Race] checkpoint` receipt templates (see §4.3).
- **Harness**: linked `race_checkpoints.obj` + `race_data.obj` in temp dir; 90+ checks, **fail=0, exit 0** against the real repo pack (27 routes) plus synthetic gate/lap/SEH routes.

## 1. API (`src/race/race_checkpoints.h`)

Constants: `RACE_CP_MAX_POINTS = RACE_MAX_CHECKPOINTS (64)`, `RACE_CP_TOTAL_CAP_MS` (24 h), `RACE_CP_UPDATE_DT_MAX_MS = 60000`, `RACE_CP_MAX_LAPS = 64`, `RACE_CP_BAND_RING_M = 10.0f`, `RACE_CP_BAND_GATE_M = 12.0f`, `RACE_CP_SWEEP_EXTRA_M = 2.0f`, radius clamp `0.5..1000 m`.

Types: `RaceCheckpointEvent` (`NONE=0, ADVANCE=1, LAP=2, FINISH=3`); `RaceCheckpointState` (POD: active, aborted, finished, routeIndex, routeId, generation, count, index, prevIndex, lap, lapCount, totalMs, lastSplitMs, lapStartMs, prevSplitMs, splitMs[64], elapsedAtMs[64], triggerCount, outOfOrderCount, faultCount, prevX/Y/Z, hasPrev, oooLatch, points[64]).

Lifecycle:
- `int RaceCheckpoints_ResetRoute(const RaceRoute* route, int lapCount)` — SEH-fenced copy + arm; rejects NULL/`valid==0`/count outside 1..64/non-finite coord or radius/bad kind; `lapCount<=0 → 1`, clamped ≤64; state cleared on rejection; returns 1/0.
- `int RaceCheckpoints_Reset(const char* routeId, int lapCount)` — bounded lookup in the R01 store (`RaceData_GetRoute`, case-insensitive) under SEH, then `ResetRoute`; records `routeIndex`.
- `int RaceCheckpoints_ResetById(const char* routeId, int lapCount)` — alias of `Reset`.
- `void RaceCheckpoints_ResetSelf(void)` — clear state, bump generation, safe repeated.
- `int RaceCheckpoints_Abort(void)` — active → aborted (active=0, index frozen, copied route still queryable); returns 1 if active; one-shot receipt.
- `int RaceCheckpoints_SetPosition(float px, float py, float pz)` — resync previous position (spawn/teleport/respawn) without trigger test; rejects NaN/Inf/inactive.

Update:
- `int RaceCheckpoints_Update(float px, float py, float pz, unsigned int dtMs)` — clamps/accumulates dt, runs the swept test for the current checkpoint only, returns `RaceCheckpointEvent`. No-op unless active, not finished, not aborted; non-finite position rejected (no time advance). No heap/engine calls.

Queries (null-safe):
- `IsActive`, `IsFinished`, `IsAborted`, `GetCount`, `GetPoint(index)` (NULL if OOB/inactive), `GetIndex` (current target; `count` when finished; `-1` inactive), `GetPrevIndex` (-1 none), `GetLap` (0-based), `GetLapCount`, `GetProgress` (0..1 whole race), `GetTotalMs`, `GetSplit(index)` (per-checkpoint ms, 0 unreached), `GetElapsedAt(index)`, `GetLastSplitMs`, `GetRouteId`, `GetState`, `GetTriggerCount`, `GetOutOfOrderCount`, `GetKindName` (`ring|arrow|gate|finish|unknown`).

## 2. Trigger math detail

- **Finite guard**: `v == v && v > -1e30f && v < 1e30f` rejects NaN/Inf for positions, route coords, radius, heading, sin/cos output, intermediate values.
- **Circle + height band** (`ring`/`arrow`/`finish`): closest point on segment `prev → (cur + up to 2 m along velocity)` in XY; horizontal `dist² <= radius²`; vertical `|pz - cp.z| <= 10 m` at the closest point. Zero-length segment falls back to a point test.
- **Gate line** (`kind=gate`):
  - With valid `hasHeading`: heading degrees → direction `(sin, cos)`; plane through cp perpendicular to direction. If the swept segment crosses the plane (`sa`/`sb` opposite signs or endpoint on plane), intersection point must satisfy lateral `|dot(p-c, perp)| <= radius` and vertical `|iz-cp.z| <= 12 m`; crossing outside the opening is a miss (no fall-through). Non-crossing segment falls back to circle+band (stopped/standing inside gate volume). Invalid/parallel heading falls back to circle+band.
  - Without heading: circle + band (12 m).
- **Sweep**: previous update position is stored in state; segment extended by `+2 m` along normalised velocity when `|v| > 0.01 m` and displacement ≤ 5 km. Displacement > 5 km (absurd) is treated as a point test only. First update after Reset uses point test (no previous position).
- **Out-of-order / skip detection**: while the current checkpoint is not hit, a point test against every later checkpoint (`cur+1 .. count-1`) counts a future-checkpoint entry once per entry (latch); it never advances progression. Bounded loop ≤ 64.
- **Lap wrap / finish**: after triggering index `count-1`, if `lap + 1 < lapCount` then `lap++`, `index=0`, lap split baseline = `totalMs`, event `LAP`; otherwise `finished=1`, `index=count`, event `FINISH`. Finish detection is structural (last checkpoint) and also occurs on `kind=finish`.

## 3. Integration (R07–R10)

R06 is standalone; no edit to `race_core.cpp`/`main_hooks.cpp` was needed or made. Recommended wiring for R10:
1. On race start (after `RaceCore_StartRace(id)` resolves the race/route): call `RaceCheckpoints_Reset(routeId, laps)` (use the `RaceDef->routeId` and `RaceDef->laps` clamps; lapCount ≤ 64); optionally `RaceCheckpoints_SetPosition(px,py,pz)` at grid spawn.
2. In the verified frame tick: call `RaceCore_Tick(dt)` as today, then locally accumulate the same `dt` to whole ms (same carry rule) and call `RaceCheckpoints_Update(px,py,pz, dtMs)`; on `FINISH`, call `RaceCore_FinishRace(place)`. On abort/death, call `RaceCheckpoints_Abort()` (or `ResetSelf`).
3. R07 markers: `GetCount()` + `GetPoint(i)` for the copied route checkpoints (valid until next Reset); `GetIndex()` = current target; `GetKindName(point->kind)` for marker shape; `GetPrevIndex()` for close animation.
4. R08 route line: `GetPoint(i)` array (same copied data).
5. R09 HUD: `GetIndex()/GetCount()` checkpoint counter, `GetTotalMs()` timer, `GetLap()/GetLapCount()`, `GetProgress()`.
6. R10 modes: laps via `Reset(id, lapCount)`; time trial/sprint/point-to-point are single-pass (`lapCount=1`); `IsFinished()/IsAborted()` drive mode transitions.

Linker note: `race_checkpoints.cpp` carries a never-called `extern "C"` link anchor (`/INCLUDE:_RaceCheckpoints_LinkAnchor` pragma) that references `RaceCheckpoints_Update`, so the engine and its receipt strings stay in the ASI until R07–R10 reference the API from the frame hook (otherwise `/OPT:REF` dead-strips an unreferenced TU, as R04 observed). Remove the anchor once a real caller exists.

## 4. Validation

### 4.1 Game process
- Before build: `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` → `INFO: No tasks are running which match the specified criteria.` (exit 0).
- After build: same result (exit 0). No wait needed.

### 4.2 Build wiring check (temp Python, XML/path)
- `build/skygfx.vcxproj`: XML OK; 67 ClInclude, 283 ClCompile, 0 duplicates, 0 missing paths; `race_checkpoints.h/.cpp` present.
- `build/skygfx.vcxproj.filters`: XML OK; 0 duplicates; new entries present under `src` filter.

### 4.3 Build — `python tools/fast_build.py --fastest`
- Exit code: **0** (first attempt, no transient locks, no retries).
- Shaders: `0 compiled, 96 up-to-date, 0 failed`.
- MSBuild Release|Win32 (incremental): success; `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,193,344 bytes)`; deploy already deployed; `Build Summary (6.26s total)`.
- Object: `build/obj/Release/race_checkpoints.obj` — 93,864 bytes, mtime 2026-12-25T19:17:01Z.
- ASI stat: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **3,193,344 bytes**, mtime **2026-12-25T19:17:03Z** (previous 3,188,736 B; delta +4,608 B).
- ASI binary grep `[Race] checkpoint`: present templates:
  - `[Race] checkpoint i=%d total=%u split_ms=%u`
  - `[Race] checkpoint lap=%d i=%d total=%u split_ms=%u`
  - `[Race] checkpoint finish cps=%d laps=%d total=%u split_ms=%u`
  - `[Race] checkpoint fault where=update`

### 4.4 Standalone harness (temp dir only: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode`)
Linked `r06_harness.cpp` + `race_checkpoints.obj` + `race_data.obj` with a `dbglog` stub; real repo pack `race_packs\base` loaded (`races=27 routes=27 ok=56 bad=0`). Result: **fail=0, exit 0**.

Covered: zero-state queries (inactive/count 0/index -1/NULL point/total 0/progress 0/empty id); `Reset` invalid id rejected; real route `ls_stadium_circuit` (8 cps, 2 laps): cp0→cp1 progression, split/total ms (100/600/500/100), out-of-order skip detection latched (count stays 1, no advance), swept segment 2640→2600 through cp2; dt clamp (100000 → 60000) and 24 h saturation after 1500×60000 ms; NaN/Inf position rejected with no time advance, NaN `SetPosition` rejected; synthetic gate route: crossing outside lateral half-width rejected, outside height band rejected, valid crossing triggers, finish event + progress 1.0 + post-finish update ignored; synthetic 2-cp 2-lap route: `LAP` wrap (lap=1, index=0, progress 0.5), per-lap split baseline reset (50/150), final `FINISH`, total=500, triggerCount=4; `Abort` (returns 1/0, active=0, aborted=1, frozen queries), `ResetSelf`; rejection of NULL/`valid=0`/count 0/count 65/radius 0/NaN coord/bad kind; SEH fault on pointer `0x1` → returns 0, state cleared, `skip` receipt once.

Observed receipts (excerpt):
```
[Race] checkpoint i=1 total=100 split_ms=100
[Race] checkpoint i=2 total=600 split_ms=500
[Race] checkpoint i=3 total=700 split_ms=100
[Race] checkpoint i=3 total=80 split_ms=30
[Race] checkpoint finish cps=3 laps=1 total=80 split_ms=30
[Race] checkpoint i=2 total=300 split_ms=200
[Race] checkpoint lap=2 i=2 total=300 split_ms=200
[Race] checkpoint i=2 total=500 split_ms=150
[Race] checkpoint finish cps=2 laps=2 total=500 split_ms=150
[Race] checkpoint abort i=0 total=0
[Race] checkpoint skip reason=invalid_or_fault
```

### 4.5 Skips / unverified
- No game boot / no `skygfx_dbg.log` runtime receipt: not requested, defaults off (`raceEnable=0`), no frame hook yet; in-game `[Race] checkpoint` lines appear once R07–R10 calls `RaceCheckpoints_Update` from a verified tick.
- No in-game player-coordinate / gate-line drive test; coordinates in packs remain UNVERIFIED until drive-tested.
- `RaceCheckpoints_Abort`/`Reset`/`SetPosition` are in the compiled obj/harness but not retained in the ASI until a caller references them (only `Update` is anchored; strings for abort/skip are therefore not in the current ASI).

## 5. Hardening / leak / refcount / fault-cleanup pass

- **No heap / no per-frame allocation**: all state in one static POD struct `.bss` (≈2.5 KB); no `new`/`malloc`; no C++ objects with destructors in SEH functions; `/Zc:threadSafeInit-` safe.
- **Bounded loops**: route copy ≤ `RACE_CP_MAX_POINTS` (64); out-of-order scan ≤ 63; store lookup ≤ `RACE_MAX_ROUTES` (64); lap count ≤ 64; trigger/split arrays fixed 64.
- **No COM / no handles / no refcounts**: zero COM calls, zero file handles, zero RW/D3D/game pointers read or written; no render state; no engine calls; legacyFaithful untouched (gating remains with caller).
- **SEH**: outer `__try/__except` around route copy and store lookup; `__try/__except` around update core (fault sets `hasPrev=0`, increments `faultCount`, returns NONE, one-shot `fault where=update`); `Reset` faults clear state and one-shot `skip reason=invalid_or_fault`. No C++ unwinding objects inside SEH blocks.
- **Zeroed statics safe**: `.bss` defaults (`active=0`, `count=0`) make all getters return inactive/0/-1/NULL/""; `oooLatch`/`prevIndex` normalised to -1 on every reset/clear; generation bumped (wrap-safe, skips 0).
- **Integer overflow guards**: `totalMs` saturates at 24 h (`>= cap - dt` check), per-update dt clamp 60 000 ms, `split = totalMs - prevSplitMs` non-negative by monotonic totals, counters clamped (`triggerCount`, `faultCount`, `outOfOrderCount`), bitmask `generation` wrap to 1.
- **NaN-safe distance math**: finite checks on inputs/coords/radius/heading and every intermediate (segment closest point, d², r², |dz|, gate side dot/denominator/lateral/z); zero-length segment and parallel gate direction guarded; radius clamped `[0.5, 1000]`; pathologically large displacement (>5 km) degrades to point test.
- **State leaks / idempotency**: `ResetSelf` idempotent; failed `Reset*` leaves clean inactive state; `Abort` idempotent (second returns 0, one-shot receipt); post-finish `Update` no-op; `ResetRoute` copies data so R01 store release cannot dangle.
- **Fault cleanup**: route copy fault / invalid route leaves cleared state and no active progression; update fault only clears previous position and counts, state remains safe to query/reset.

## 6. Hand-off

1. **R10** wires `RaceCheckpoints_Update(px,py,pz,dtMs)` + `RaceCheckpoints_Reset(routeId,laps)` into the verified frame tick / start path, and `FINISH` → `RaceCore_FinishRace`; remove the link anchor once a real caller exists.
2. **R07/R08/R09** consume `GetCount/GetPoint/GetIndex/GetProgress/GetTotalMs/GetLap` for markers, route line and HUD.
3. **R20 / main_hooks.cpp** untouched (R04 slot remains the last holder; next holder R20).

Fix type: race | Duration: 2026-12-25T19:15:50Z-2026-12-25T19:17:30Z | Files: src/race/race_checkpoints.h, src/race/race_checkpoints.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R06-checkpoints.md
