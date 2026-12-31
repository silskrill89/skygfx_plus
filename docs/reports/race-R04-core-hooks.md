# Race R04 — Race core / state machine / hook install entry (P2)

Status: bounded, compile-clean foundation implemented and build-wired.
Lane: `fixer` (R04). Snapshot: 2026-12-25T19:13:40Z (start) → 2026-12-25T19:15:30Z (end). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs: `docs/plans/mcla-sa-definitive-edition-plan.md` §8/§9 P2 R04/§11/§12, `docs/reports/race-R01-data-parser.md`, `docs/reports/world-W10-zones.md`, `docs/reports/world-W04-assets-loader.md`, `docs/reports/world-W09-wave-check.md`, `src/race/race_data.*`, `src/race/race_internal.h` (read-only), `src/world/world_assets.h`, `src/world/world_zones.h`, `src/skygfx.h` (R03 race keys), `src/core/main_hooks.cpp`.

Write scope honoured: new `src/race/race_core.h/.cpp`, `race_state.h/.cpp`, `race_hooks.h/.cpp`; `src/core/main_hooks.cpp` (install calls + includes only); `build/skygfx.vcxproj` + `.filters` (new TU entries only); this report. Not edited: `src/race/race_data.*`, `race_internal.h` (R01 lock), menu files, `skygfx.h`, `main_config.cpp`, other `src/world/*`, ASI/INI files, `race_packs/**`.

## 0. Outcome

- **Build wiring**: `src/world/world_zones.h/.cpp` (W10, previously uncompiled), `src/world/world_assets.h` (already wired), and the three new R04 TUs (`race_core`, `race_state`, `race_hooks`) are in `build/skygfx.vcxproj` + `.filters`; XML valid, no duplicates, all paths exist, filter `src` matches vcxproj.
- **`main_hooks.cpp`**: install order in `InjectDelayedPatches()` after `readIni`/`installDeferredHooks()`:
  1. `WorldZones_LoadFromConfig(config, asipath)` (existing W10 call, untouched)
  2. `if(config != NULL) WorldAssets_LoadFromConfig(config, asipath)` (W04 call site added)
  3. `if(config != NULL) Race_InstallHooks()` (R04 race init + hook install entry)
  The W10 `alternatename` fallback stub remains in `main_hooks.cpp`; the real `WorldZones_LoadFromConfig` now resolves from `world_zones.obj` (stub unused).
- **R04 race foundation**: config gate `raceEnable` (default 0) AND `!legacyFaithful`; disabled path does zero file reads; enabled path loads R01 data via `RaceData_LoadAll` with `raceDataDir` bounded-copied/defaulted (R01 re-validates path safety); static POD session state machine (idle/armed/countdown/running/finished/aborted + load phase none/disabled/ok/failed); no heap; SEH-fenced load; idempotent install/reload/release; no writes to game memory; no drawn strings.
- **Hooks**: `Race_InstallHooks()` installs **no game-address hook** in R04 — the plan specifies the single install entry but locks no byte-verified site for the race frame entry yet (verified sites belong to R06+ markers/checkpoints, R20 unlock gate). It fails closed, logs `[Race] hooks installed ok=0 skipped=1` and one-shot `[Race] hook skip site=frame_tick reason=unverified` (enabled) or `[Race] hooks installed ok=0 skipped=0` + `[Race] hook skip site=all reason=disabled` (disabled/NULL/legacy).
- **Build**: `python tools/fast_build.py --fastest` exit 0 first attempt; ASI 3,188,736 bytes, mtime 2026-12-25T19:14:04Z. `world_zones.obj`, `world_assets.obj`, `race_data.obj`, `race_core.obj`, `race_state.obj`, `race_hooks.obj`, `main_hooks.obj` present.

## 1. API

### `src/race/race_state.h/.cpp`
Types: `RaceSessionPhase` (`IDLE/ARMED/COUNTDOWN/RUNNING/FINISHED/ABORTED`), `RaceLoadPhase` (`NONE/DISABLED/OK/FAILED`), `RaceSessionState` (POD fixed: enabled, loaded, loadPhase, phase, raceIndex, raceId, modeName, mode, lap, lapCount, checkpointIndex, checkpointCount, elapsedMs, lapStartMs, lastSplitMs, place, startCount, finishCount, abortCount). Bound `RACE_SESSION_ELAPSED_CAP_MS` = 24 h.

Functions:
- `int RaceState_LoadFromConfig(const struct Config* cfg, const char* gameDir)` — config gate; NULL/`raceEnable=0`/`legacyFaithful!=0` → store released, state zeroed, `loadPhase=DISABLED`, zero file reads, one-shot `[Race] data skip file=<root> reason=disabled`, returns 0. Else grows `raceDataDir` (bounded copy 64 B, default `"race"`) and calls `RaceState_LoadData`.
- `int RaceState_Reload(const struct Config* cfg, const char* gameDir)` — deterministic reload (delegates to `LoadFromConfig`).
- `int RaceState_LoadData(const char* gameDir, const char* raceDataDir)` — forced-enabled loader (test/tooling); resets, SEH-fences `RaceData_LoadAll(gameDir, dir)`, returns valid race count (≥0) or -1 (fatal arg/path/SEH; fail-closed).
- `void RaceState_Release(void)` — releases R01 store + zeroes state; one-shot `[Race] state unload` when live state existed; idempotent.
- `void RaceState_ResetSession(void)` — zeroes phase/timers/counters, keeps loaded data.
- Getters: `IsEnabled`, `IsLoaded`, `GetLoadPhase`, `GetState`, `GetPhase`, `GetRaceIndex`, `GetMode`, `GetElapsedMs`, `GetCheckpointCount`, `GetLap`, `GetLapCount`, `GetRaceId`, `CurrentRaceTitle`; names `PhaseName`, `LoadPhaseName`.
- Transitions (fail-closed, return 1/0): `Arm(id)`, `BeginCountdown()`, `BeginRunning()`, `Finish(place)`, `Abort()`, `AddElapsedMs(ms)`.

### `src/race/race_core.h/.cpp`
- `int RaceCore_StartRace(const char* raceId)` — dev entry: Arm → Countdown → Running; receipt `[Race] start id=%s mode=%s cls=0` (`cls` unresolved until class dispatch R10/R12); rejects missing/busy/invalid.
- `int RaceCore_FinishRace(int place)` — Running → Finished; receipt `[Race] finish place=%d time=%.2f` (whole-ms elapsed / 1000).
- `int RaceCore_AbortRace(void)` — active → Aborted; receipt `[Race] abort id=%s`.
- `void RaceCore_Tick(float dtSeconds)` — per-frame entry for R06+ hook callers: no-op unless enabled/loaded/RUNNING; rejects NaN/≤0; clamps dt to 0.25 s; carries fractional ms across frames (no per-frame truncation loss); no heap, no logging, no engine calls.
- `void RaceCore_Reset(void)`, `const RaceCoreStats* RaceCore_GetStats(void)`.

### `src/race/race_hooks.h/.cpp`
- `int Race_InstallHooks(void)` — single install entry called once from `main_hooks.cpp`. Idempotent latch; disabled/NULL/legacy → fail-closed receipts, no reads/installs; enabled → `RaceState_LoadFromConfig(config, asipath)` (data load receipt from `RaceData_LoadAll`), then bounded `[Race] hooks installed ok=0 skipped=1` + one-shot skip reason. Returns installed count (0 in R04).
- `int Race_HooksInstalled(void)` — cached ok count.
- `void Race_Shutdown(void)` — resets latch, `RaceCore_Reset()`, `RaceState_Release()` (future detach wiring; not wired in `main.cpp`, out of scope).

## 2. Install order (`src/core/main_hooks.cpp`)

`InjectDelayedPatches()`:
1. `findInis` / `readIni` (config loaded; `asipath` = game dir with trailing `\`)
2. existing `installDeferredHooks()`
3. `WorldZones_LoadFromConfig(config, asipath)` — existing W10
4. `if(config != NULL) WorldAssets_LoadFromConfig(config, asipath)` — new W04 call
5. `if(config != NULL) Race_InstallHooks()` — new R04 entry (data load + hook table)
6. existing `installLCMV2Hooks()` and rest unchanged.

Includes added: `../world/world_assets.h`, `../race/race_hooks.h`.

## 3. Receipts (`[Race]` only, bounded)

Emitted by code:
```
[Race] data load races=<n> routes=<n> ok=<n> bad=<n>      (RaceData_LoadAll; enabled path)
[Race] data skip file=<root> reason=disabled                (disabled / legacy / NULL cfg; one-shot)
[Race] data skip file=<root> reason=seh_fault               (outer SEH fault; one-shot)
[Race] data skip file=<raceDataDir> reason=unsafe_datadir   (R01 validation)
[Race] data skip file=<root> reason=bad_gamedir             (R01 validation)
[Race] hooks installed ok=<ok> skipped=<skipped>            (one-shot)
[Race] hook skip site=frame_tick reason=unverified          (enabled, R04; one-shot)
[Race] hook skip site=all reason=disabled                   (disabled/NULL/legacy; one-shot)
[Race] start id=<id> mode=<mode> cls=0                      (RaceCore_StartRace; event)
[Race] start skip id=<id> reason=<data_unavailable|no_id|invalid_or_busy> (one-shot per tag)
[Race] finish place=<p> time=<s>                            (RaceCore_FinishRace; event)
[Race] finish skip reason=not_running                       (one-shot)
[Race] abort id=<id>                                        (RaceCore_AbortRace; event)
[Race] state unload                                         (RaceState_Release; one-shot)
```
Expected runtime (game dir has no `race/` data, `raceEnable=0` default): `[Race] data skip file=<root> reason=disabled` + `[Race] hooks installed ok=0 skipped=0` + `[Race] hook skip site=all reason=disabled`. With `raceEnable=1` and `race\races` present: `[Race] data load races=<n> routes=<n> ok=<n> bad=<n>` + `[Race] hooks installed ok=0 skipped=1` + `[Race] hook skip site=frame_tick reason=unverified`.

Observed in standalone harness against repo pack (`raceDataDir="race_packs\base"`): `[Race] data load races=27 routes=27 ok=56 bad=0`; disabled calls emitted one `reason=disabled` line total (one-shot).

## 4. Hardening / leak / refcount / fault-cleanup pass

- **No heap / no per-frame allocation**: all state static/POD `.bss` (`RaceSessionState`, `RaceCoreStats`, `double` carry, hook latch/counters); no `new`/`malloc`; no C++ objects with destructors in SEH scopes; `/Zc:threadSafeInit-` safe.
- **Bounds**: bounded string copies (`RaceState_CopyStr`, `RaceCore_CopyId`) with explicit capacity and NUL; `raceDataDir` copied ≤63 B and defaulted; R01 loader enforces file/line/table caps; `FindRaceIndex` loops `min(RaceData_GetRaceCount(), RACE_MAX_RACES)`; `place` clamped 0..999; elapsed ms capped 24 h; single-step tick ms capped 250 ms; dt clamped 0.25 s and NaN rejected; carry bounded <1000 ms.
- **NULL guards**: NULL config/gameDir/raceId handled; queries return 0/NULL/empty/`-1` safely while zero-initialised/disabled; `RaceState_CurrentRaceTitle` checks enabled+loaded+index+valid; `RaceCore_*` state pointer checked.
- **SEH fences**: outer `__try/__except` around `RaceData_LoadAll` in `RaceState_LoadData`; on fault store released, state cleared, `loadPhase=FAILED`, one-shot `seh_fault`, returns -1. R01's own file I/O/scan SEH fences remain the inner layer.
- **Handles**: none opened by R04 TUs; all file handles belong to R01 loader (unchanged).
- **State leaks / idempotency**: `RaceState_Release` idempotent (second call silent, latch/counters cleared); reload resets store/session deterministically; `Race_InstallHooks` latch returns cached result without duplicate receipts; on failed load `enabled=1/loaded=0/FAILED`, no gameplay transitions possible (`Arm` requires loaded).
- **Gates / rollback**: `raceEnable=0` (default) or `legacyFaithful=1` → zero file reads, zero hooks, state disabled; `raceEnable=0` is the config rollback; `legacyFaithful` forced off in both `Race_InstallHooks` and `RaceState_LoadFromConfig`.
- **Refcounts / engine state**: zero RW/D3D/game pointers read or written; no hooks installed; no render state touched; no file writes; no game memory writes.
- **No mod branding**: R04 draws nothing; receipts are internal log lines with neutral `[Race]` tag only.

## 5. Validation

### 5.1 Game process
- Before build: `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` → `INFO: No tasks are running which match the specified criteria.` (exit 0). No wait needed.
- After build/deploy: same command → same result (exit 0).

### 5.2 Build wiring check (python XML/path check, temp script only)
- `build/skygfx.vcxproj`: XML OK; 66 ClInclude entries, 282 ClCompile entries, 0 duplicates, 0 missing paths.
- `build/skygfx.vcxproj.filters`: XML OK; 0 duplicates; new entries all `src` filter (`world_zones.h/.cpp`, `race_state.h/.cpp`, `race_core.h/.cpp`, `race_hooks.h/.cpp`); vcxproj subset check shows no entries in filters missing from vcxproj (pre-existing vcxproj entries not listed in filters are unchanged/out of scope).

### 5.3 Build — `python tools/fast_build.py --fastest`
- Exit code: **0** (first attempt, no transient locks; no retries needed).
- Shaders: `0 compiled, 96 up-to-date, 0 failed`.
- MSBuild Release|Win32 (incremental): success; `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,188,736 bytes)`; deploy `ASI already deployed (3,188,736 bytes - post-build)`; `Build Summary (9.49s total)`.
- Objects present: `build/obj/Release/world_zones.obj` (143,866 B, 19:14), `world_assets.obj` (164,131 B, 19:08), `race_data.obj` (166,480 B, 19:06), `race_core.obj` (57,386 B, 19:14), `race_state.obj` (76,760 B, 19:14), `race_hooks.obj` (50,926 B, 19:14), `main_hooks.obj` (221,614 B, 19:14).
- ASI stat: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **3,188,736 bytes**, mtime **2026-12-25 19:14:04 UTC** (previous 3,132,416 B; delta +56,320 B = world_zones + race core/state/hooks).

### 5.4 Receipt grep in deployed ASI (binary ASCII scan, temp script)
Present: `[Race] data load races=%d routes=%d ok=%d bad=%d`, `[Race] data skip file=<root> reason=disabled`, `[Race] data skip file=<root> reason=seh_fault`, `[Race] hook skip site=all reason=disabled`, `[Race] hook skip site=frame_tick reason=unverified`, `[Race] hooks installed ok=%d skipped=%d`, `[Race] hooks installed ok=0 skipped=0`, plus W10 `[World] zone load/skip` and W04 `[World] pack load/skip` templates (real `world_zones.cpp`/`world_assets.cpp` now linked).
Not present in current ASI: `[Race] start`, `[Race] finish`, `[Race] abort`, `[Race] state unload` — the linker dead-strips `RaceCore_StartRace/FinishRace/AbortRace/Tick` and `Race_Shutdown` because no current caller references them (no game hook installed in R04). They exist in the compiled objs and were exercised in the harness; they re-enter the ASI when R06+ hook callers reference `RaceCore_*`.

### 5.5 Standalone harness (temp dir only: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode`)
Linked `race_state.obj` + `race_core.obj` + `race_data.obj` + `dbglog` stub; exercised real repo `race_packs\base`: **all checks pass, fail=0, exit 0**.
Covered: initial idle/disabled/null getters; `LoadFromConfig(NULL)`/`raceEnable=0`/`legacyFaithful=1` all disabled with zero reads; enabled load 27 races/27 routes/ok=56/bad=0; start invalid id rejected; start valid race → `[Race] start id=... mode=circuit cls=0`, busy re-start rejected; 10×`Tick(0.016f)` → elapsedMs=160 (carry verified); `FinishRace(1)` → `[Race] finish place=1 time=0.16`, post-finish tick ignored, double finish rejected; start+abort path; reload idempotent returns same count; `raceDataDir="..\evil"` → -1 `unsafe_datadir`, loaded=0/FAILED; `Release` twice → one `[Race] state unload`, state zeroed; `RaceCore_Reset` zeroes stats.

### 5.6 Skips / unverified
- No game boot / no `skygfx_dbg.log` runtime receipt: not requested and defaults are off (`raceEnable=0`), game dir has no `race/` data. First in-game `[Race]` lines will appear on a boot with the built ASI.
- No frame hook: by design (see §6). `RaceCore_Tick` has no caller in the ASI yet; `[Race] start`/`[Race] finish` runtime path is unreachable until R06+ wires a byte-verified hook or a dev trigger.
- `Race_Shutdown` is not wired to `DLL_PROCESS_DETACH` (`main.cpp` outside scope).
- No in-game coordinate/checkpoint/marker validation (R06–R10).
- `cls=%d` in start receipt is `0` (class selection deferred to R10/R12).
- `race_packs` is not copied to the game dir by this lane (deploy/data-copy decision remains with its owner).

## 6. Hand-off for R06+ / R20

1. **Frame tick site**: `RaceCore_Tick(dt)` is ready; R06+ must byte-verify a game loop/render frame site (`VerifySiteBytes` pattern in `main_hooks.cpp`) and add it in `race_hooks.cpp` (increment `g_raceHooksOk`, clear the skipped count/receipt accordingly). No address is invented here.
2. **`main_hooks.cpp` lock**: R04 consumed its serial slot (after W10); next holder is R20 (unlock gate) per §11.
3. **`RaceCore_StartRace` / class dispatch**: R10/R12 can call `RaceCore_StartRace(id)` from marker/entry logic; class slot `cls` needs resolving for the receipt format.
4. **`RaceState_Release` / `Race_Shutdown`**: optional detach wiring in `main.cpp` (outside this lane).
5. **Data deploy**: to observe `[Race] data load` in game, the owner must place `race\races\*.race`, `race\routes\*.route`, `race\classes.ini`, `race\series.ini` under the game dir and set `raceEnable=1` (or `raceDataDir=race_packs\base` pointed at a copied pack).

Fix type: race | Duration: 2026-12-25T19:13:40Z-2026-12-25T19:15:30Z | Files: src/race/race_core.h, src/race/race_core.cpp, src/race/race_state.h, src/race/race_state.cpp, src/race/race_hooks.h, src/race/race_hooks.cpp, src/core/main_hooks.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R04-core-hooks.md
