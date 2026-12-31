# Race R17/R19/R20 — Wiring into hooks/lifecycle and finish path

Lane: `fixer` (paid cheap tier). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
Snapshot: `2026-12-25T23:45:10Z`–`2026-12-25T23:57:38Z`.

Write scope honoured: `build/skygfx.vcxproj`, `build/skygfx.vcxproj.filters`,
`src/race/race_progress.*`, `src/race/race_rewards.*`, `src/race/race_gate.*`,
`src/race/race_core.*` (finish callback + gate check), `src/race/race_hooks.*`,
this report. Did NOT touch `race_data.*`, `race_checkpoints.*`, `race_markers.*`,
`race_route.*`, `race_hud.*`, `race_modes.*`, `main_scene.cpp`, `skygfx.h`,
`main.cpp`, `main_config.cpp`, water/shadow/foliage/menu files. `main_hooks.cpp`
needed no edit (existing `Race_InstallHooks()` call at `src/core/main_hooks.cpp:471`
is the single init entry).

## 1) Build wiring

Added the six entries to both `build/skygfx.vcxproj` (ClInclude + ClCompile) and
`build/skygfx.vcxproj.filters` (`<Filter>src</Filter>`), hand-edited, no premake:

- `..\src\race\race_progress.h` / `.cpp`
- `..\src\race\race_rewards.h` / `.cpp`
- `..\src\race\race_gate.h` / `.cpp`

XML/path check (`python`, ElementTree):
- `build/skygfx.vcxproj`: `XML_OK ClInclude 76 ClCompile 176 dups 0`; all six files exist on disk.
- `build/skygfx.vcxproj.filters`: `XML_OK ClInclude 24 ClCompile 21 dups 0`; all six new entries filter `src`.

## 2) Lifecycle wiring (`src/race/race_hooks.cpp/.h`)

`Race_InstallHooks()` (single call from `src/core/main_hooks.cpp:471`):

- Disabled path (`config == NULL || raceEnable == 0 || legacyFaithful != 0`):
  existing `RaceState_LoadFromConfig` + disabled receipts unchanged; extras are
  reset/released with zero file/device I/O: `RaceRewards_Reset()`,
  `RaceGate_Shutdown()`, `RaceProgress_Release()`. No probes, no reads, no writes.
- Enabled path (`config && raceEnable && !legacyFaithful`): after
  `RaceState_LoadFromConfig(config, asipath)`:
  1. `RaceGate_InitFromConfig(config)` (R20) — story-mode 0 stays fail-closed
     locked; probe is byte-verify only, no detour installed, no invented
     addresses; `raceUnlockMode` 1/2 resolve forced on/off. Outer SEH fence ->
     on fault `RaceGate_Shutdown()` (locked) + one-shot `[Race] gate fault where=init reason=seh`.
  2. `RaceRewards_Reset()` (R19) — fresh report-only ledger/skip latches (SEH-wrapped).
  3. `RaceProgress_InitFromConfig(config, asipath)` (R17) — loads
     `<gameDir><raceDataDir>\progress.dat` (missing/corrupt -> clean defaults);
     outer SEH fence -> on fault `RaceProgress_Release()` + one-shot
     `[Race] progress fault where=init reason=seh`.

`Race_Shutdown()`: if `config && raceEnable && !legacyFaithful` and progress is
enabled, calls `RaceProgress_Save()` (SEH-fenced; R17 `Save` already skips
unchanged checksum and only emits bounded write receipts), then existing
`RaceModes_Reset()` / `RaceCore_Reset()`, then `RaceProgress_Release()`,
`RaceRewards_Reset()`, `RaceGate_Shutdown()`, `RaceState_Release()`. Idempotent;
no heap, no handles, no I/O on the disabled path. Early-return guard extended with
`RaceProgress_IsEnabled()`.

## 3) Finish path + gate (`src/race/race_core.cpp`)

`RaceCore_FinishRace(place)` (covers both R10
`RaceModes_OnCheckpointFinish -> RaceCore_FinishRace` and direct core calls):
after the existing R15 snapshot + `RaceState_Finish(p)` succeeds and before the
`[Race] finish` receipt, calls `RaceCore_OnRaceFinished(id, p, elapsed)`:

- Live gate check `config && raceEnable && !legacyFaithful` (disabled => zero I/O).
- R19: `RaceRewards_OnRaceFinished(id, place, elapsedMs)` (report-only cash/car/
  series ledger; no game-money writes; receipt `[Race] reward id=...`). SEH-fenced;
  fault -> one-shot `[Race] reward fault where=finish id=<id> reason=seh`.
- R17: `RaceProgress_RecordRaceResult(id, place, elapsedMs, -1)` (class slot
  unresolved -> `-1` leaves `lastClass` unset), then `RaceProgress_Save()` when
  enabled (no-op if unchanged). Bounded receipts:
  `[Race] progress record id=<id> place=<p> updated=<0|1> best_ms=<u> best_place=<u> points=<u>`;
  skip/save failure paths one-shot `[Race] progress skip ...` /
  `[Race] progress fault where=record|save ...`. SEH-fenced per call; faults
  never abort the R04/R15 finish transition.
- R20 gate gating: `RaceCore_StartRace` now enforces the live config gate
  (`[Race] start skip id=<id> reason=gate_closed`, one-shot) and
  `RaceGate_IsUnlocked()` (`[Race] gate blocked id=<id> reason=gate_locked`,
  one-shot). With `raceUnlockMode=0` (story default, fail-closed locked) a race
  cannot start, so R07/R08/R09 markers (driven by active R10 session) do not
  become available; `raceUnlockMode=1` arms races for dev. R10 APIs unchanged;
  `RaceModes_...` untouched. Marker/R21 direct callers can consume
  `RaceGate_IsUnlocked()` from `race_gate.h`.

Receipt bounds: init/shutdown/finish transitions only; one-shot fault/skip keys
via `dbglog_first`; no per-frame work added; no heap allocations; no engine
pointers/refcounts/render state touched.

## 4) Hardening / leak / refcount / fault-cleanup pass

- Disabled path (`raceEnable=0` default or `legacyFaithful=1`): zero file I/O,
  zero gate probe byte reads, zero device work; state released/locked.
- All new paths live-gated on `config && raceEnable && !legacyFaithful`; mid-run
  rollback closes start/finish extras (finish still completes R04/R15).
- SEH: gate init, rewards reset/finish, progress init/record/save/shutdown all
  fenced; faults fail closed (gate shutdown, progress release, ledger untouched,
  finish still returns 1); one-shot fault receipts only.
- Static POD only, fixed buffers, bounded copies; no heap, no handles opened in
  touched files, no refcounts, no D3D/RW state, no game-memory reads beyond the
  existing byte-verified probe in `race_gate.cpp`; no forced LS mapping/unlock,
  no new addresses invented.
- R19 remains report-only: no SA cash/stat/garage memory writes.
- Idempotent install latch/shutdown/reset retained; no per-frame logging.

## 5) Validation

Game process before build:
`MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH`
-> `INFO: No tasks are running which match the specified criteria.` (exit 0).

Standalone compile of touched TUs (vcvars32, project include set, `/EHsc /MT /O2 /W3 /Zc:threadSafeInit-`):
`race_progress.cpp race_rewards.cpp race_gate.cpp race_core.cpp race_hooks.cpp`
-> `CL_EXIT=0` (only pre-existing `skygfx.h(2)` `_CRT_SECURE_NO_WARNINGS` redefinition warning).

Build attempts (`python tools/fast_build.py --fastest`, cwd repo root):

- Attempt 1: `2026-12-25T23:55:06Z`–`23:55:10Z`, **exit 1**. Not a transient
  lock; failure was in an out-of-scope file concurrently edited by another lane:
  `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main.cpp(552,12): error C2440: 'initializing': cannot convert from 'const char *' to 'char *' [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]` / `Conversion loses qualifiers` / `BUILD FAILED`. Shaders `0 compiled, 96 up-to-date, 0 failed`. Our new .objs compiled in that pass.
- Attempt 2: `2026-12-25T23:57:07Z`–`23:57:13Z`, **exit 0** (after the other
  lane fixed `main.cpp`). Shaders `0 compiled, 96 up-to-date, 0 failed`;
  `MSBuild Release|Win32 (incremental)` `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,760,192 bytes)`; deploy `ASI already deployed (2,760,192 bytes - post-build)`; `Build Summary (5.35s total)`.
- Object evidence: `build/obj/Release/race_progress.obj` (102,367 B), `race_rewards.obj` (74,954 B), `race_gate.obj` (65,836 B), `race_core.obj` (70,300 B), `race_hooks.obj` (59,569 B), all mtime 2026-12-25 23:55.
- Deployed ASI (immediately post-build): `E:\games\gtasa_skygfx_plus\skygfx.asi` **2,760,192 bytes**, mtime **2026-12-25 23:57:16 UTC**. (Concurrent lanes rebuilt the tree again at 23:57:30 -> 2,760,704 bytes; this lane's build result is the 2,760,192-byte artifact above.)
- Binary receipt templates present in deployed ASI: `[Race] progress load`, `[Race] progress save`, `[Race] progress record`, `[Race] progress skip`, `[Race] progress fault`, `[Race] reward id=`, `[Race] reward skip`, `[Race] reward fault`, `[Race] unlock gate`, `[Race] gate skipped`, `[Race] gate blocked`, `[Race] gate fault`, `[Race] start skip id=` (all True).
- tasklist after build: `INFO: No tasks are running which match the specified criteria.` (exit 0).

## 6) Skips / limits

- No in-game boot / `skygfx_dbg.log` runtime capture: no boot requested
  (`raceEnable=0` default keeps the feature off; no game process was running).
- R17 `raceProgress` config key was not bound into the R17 API (no such
  parameter in `race_progress.h`; defaults/version live in the file header).
- R19 reward ledger is intentionally not persisted (report-only R19 scope).
- R20 story detection remains fail-closed (`ls_mapping_unverified`); no unlock
  path exists until a provable LS-done signal is added. Marker/R21 direct UI
  gate check was not edited (out-of-scope `race_markers.*`/`main_scene.cpp`);
  availability is enforced by rejecting race start when the gate is locked.

Fix type: race-wiring | Duration: 2026-12-25T23:45:10Z-2026-12-25T23:57:38Z | Files: build/skygfx.vcxproj, build/skygfx.vcxproj.filters, src/race/race_hooks.h, src/race/race_hooks.cpp, src/race/race_core.cpp, docs/reports/race-R17-R20-wiring.md
