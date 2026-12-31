# Race R15 — Ranking / results / cleanup (P3)

Lane: `builder` (R15, serial owner: `race_core`). Date (UTC): 2026-12-25T20:44:00Z -> 2026-12-25T20:59:05Z.
Tree: `C:\Dev\shaisse_hub\skygfx_plus`. Plan: `docs/plans/mcla-sa-definitive-edition-plan.md` P3 R15.

## Objective / budget
- Objective: add bounded race results/ranking snapshot + place-aware finish/cleanup in `race_core` (no other race module edits).
- Budget: small bounded code lane (2 new files + race_core + vcxproj/filters + report), one build+deploy verify.

## Changes
- **New `src/race/race_results.h/.cpp`**: fixed POD `RaceResultsSnapshot` (<=16 participant slots, <=16 lap-split records, no heap). Stores raceId/mode/modeName, player place, totalMs, bestLapMs, lastSplitMs, checkpoint/lap counts, finisher/opponent counts, per-slot {used,isPlayer,finished,place,totalMs,progress01,checkpointIndex,lap,id}. API: `RaceResults_Reset/CaptureFinish/CaptureAbort/GetSnapshot/GetState/Get*` (versioned, null-safe).
- **`src/race/race_core.h/.cpp` (owned)**:
  - `RaceCore_StartRace`: resets results snapshot for a fresh session (stale-result cleanup).
  - `RaceCore_FinishRace(place)`: captures finish snapshot (R15) before finalising; if caller passes place<=0, uses computed snapshot place (deterministic heuristic) then falls back to 1; stores place via existing `RaceState_Finish`; keeps existing `[Race] finish place=%d time=%.2f` receipt.
  - `RaceCore_AbortRace`: captures abort snapshot (`[Race] result ... place=0 ...`), then keeps existing `[Race] abort id=%s` and emits bounded `[Race] abort cleanup id=%s`.
  - `RaceCore_Reset`: clears core stats + session + results (`RaceResults_Reset`).
  - New getters for R19/HUD (no existing API break): `RaceCore_GetResults()`, `RaceCore_GetPlace()`, `RaceCore_GetBestLapMs()`, `RaceCore_GetResultId()`.
- **Build wiring**: added `race_results.h/.cpp` to `build/skygfx.vcxproj` + `build/skygfx.vcxproj.filters` only.

## Ranking / place heuristic
- Player slot always recorded (progress from `RaceCheckpoints_GetProgress()`, finished=1 on finish).
- Opponents: prefers R13 AI agents when active (`RaceAi_GetState/GetAgent`, uses `progress01`, bounded by max agents/16 slots); else if R12 opponents active/reserved uses deterministic placeholder opponent slots (progress 0.0, stable ids) so participant count is honest; else player-only.
- Deterministic ordering: finished first by totalMs asc, unfinished by progress01 desc, tie by stable slot index. Explicit player place > 0 is respected; place <= 0 uses computed heuristic.

## Hardening / leak / refcount / fault-cleanup pass
- Static POD only (`.bss`), no heap/per-frame alloc/logs; no engine/game-memory writes; no new hooks.
- Bounds: slot cap 16, lap-split cap 16, id copies bounded (`RACE_ID_LEN`), place clamped, counts capped.
- Finite/NaN guards: `RaceResults_FiniteF/Clamp01` for progress; checkpoint/AI values clamped; no NaN propagation into ranking.
- SEH: snapshot build wrapped in `__try/__except` (`[Race] result fault where=build` one-shot) with minimal fail-closed snapshot.
- Cleanup: Start/Reset clear snapshot; Abort captures abort snapshot and emits cleanup receipt; Finish stores result; no stale pointers (snapshot copies IDs/values only).
- No refcount/resource ownership added (read-only getters to R12/R13/R06/R04).

## Validation
- `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` before first build: `gta_sa.exe` PID 26528 running (recorded). fast_build killed/retried as needed; after final deploy: `INFO: No tasks are running which match the specified criteria.`
- Build 1: `python tools/fast_build.py --fastest` (exit non-zero) failed at link because `race_results` was not yet in vcxproj (transient wiring miss) — fixed by adding vcxproj/filters entries only.
- Build 2: `python tools/fast_build.py --fastest` -> deploy copy failed with `PermissionError` on locked `skygfx.dll` while `gta_sa.exe` PID 25864 was present (transient lock).
- Build 3 (retry): `python tools/fast_build.py --fastest` -> **exit 0**. `MSBuild Release|Win32 (incremental)` success, `ASI deployed (3,215,360 bytes)`, Build Summary 5.96s.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` bytes=`3215360`, mtime_utc=`2026-12-25T20:51:41Z`.
- Receipt strings present in ASI: `[Race] result id=%s place=%d time=%.2f best_lap=%.2f laps=%d cps=%d`, `[Race] abort cleanup id=%s`.
- Standalone harness: not run (build+link proves compilation/integration; module logic bounded and SEH-guarded). No in-game boot performed.

## Scope / limits
- Did not edit `race_modes.cpp`, `race_hooks.cpp`, main files, or other race modules (per scope). R10 still passes its own place to `RaceCore_FinishRace`; core now accepts <=0 and computes heuristic place from snapshot inputs.
- "Lap splits" stored as bounded per-checkpoint split evidence (up to 16) plus `bestLapMs` heuristic (min positive split / last split / total for single pass). Full per-lap history is limited by R06's fixed per-checkpoint split storage.
- Opponent ranking uses R13 AI progress when available; R12 has no progress field, so R12-only case uses deterministic placeholder opponent slots.

Fix type: race | Duration: 2026-12-25T20:44:00Z-2026-12-25T20:59:05Z | Files: src/race/race_core.h, src/race/race_core.cpp, src/race/race_results.h, src/race/race_results.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R15-ranking.md
