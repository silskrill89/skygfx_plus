# Race R13 — Spline path-follow AI spike (P3)

Status: bounded AI module implemented + build-verified (static/build). **No game hook / no engine write / no other race TU edited.**
Lane: `fixer` (R13). Snapshot: 2026-12-25 (UTC). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs (read-only): `docs/plans/mcla-sa-definitive-edition-plan.md` §3.2/§5.5/§8.1/§9 R13, `docs/reports/larecomp-scaffold-analysis.md` §3.2, `docs/reports/race-R01-data-parser.md`..`race-R12-opponents.md`, `src/race/race_route.h`, `race_checkpoints.h`, `race_opponents.h`, `race_internal.h`, `race_state.h`, `race_data.h`.

Write scope honoured: NEW `src/race/race_ai.h`, `src/race/race_ai.cpp`; `build/skygfx.vcxproj` + `.filters` entries for `race_ai` only; this report. Not touched: other race TUs, `main_hooks`, menus, config keys.

## 1) API summary

- `void RaceAi_Reset(void);` — clears fixed POD state, bumps generation.
- `int RaceAi_InitForRace(const char* raceId);` — gate + resolve `RaceDef`/`RaceRoute` via R01 store (SEH-fenced), copy control-point ring (`<=RACE_AI_MAX_POINTS==64`) from route checkpoints, seed 7 agents at start staggered behind first segment. Returns 1 armed, 0 fail-closed.
- `int RaceAi_Tick(float dtSeconds);` — advances active agents (dt clamped 0..0.2s, NaN/Inf rejected), emits change-only receipts. No game memory read/write.
- `const RaceAiState* RaceAi_GetState(void);` / `const RaceAiAgent* RaceAi_GetAgent(int index);` / `int RaceAi_GetAgentCount(void);` / `int RaceAi_GetVersion(void);` / `const char* RaceAi_SkipReasonName(int reason);`
- Pure testable step: `int RaceAi_StepAgent(const RaceAiStepInput* in, RaceAiStepOutput* out);` — no globals, no heap, no logs; computes projection/lookahead/steer/speed/brake outputs for one agent from supplied points.

State/output fields (per agent): `segment`, `targetIndex`, `posX/Y/Z`, `headingRad`, `speedMps`, `targetSpeedMps`, `curvature`, `steerAngleRad`, `steer` (-1..1), `throttle`, `brake`, `lookaheadM`, `progress01`, `ticks`.

## 2) Formula notes (MCLA analysis §3.2, clean-room)

MCLA reference (concept only, no code copied): AI driving line is a 64-control-point ring / ~66 samples; per-sample speed from curvature/grip/braking limits with backward braking pass then forward speed pass; planner queued per frame (capped 30 Hz in LARecomp because expensive). Our bounded spike mirrors the *concept*:
- **Control-point ring**: copied route checkpoints (`RaceCheckpoint.x/y/z`) into fixed `RaceAiPoint[64]`; loop mode when circuit/laps>1.
- **Nearest-segment projection**: project XY position onto each segment, pick min distance^2.
- **Lookahead target**: `lookahead = clamp(base + k*speed, 8..45 m)` (difficulty-scaled k/base); advance along polyline by lookahead distance.
- **Curvature estimate**: Menger curvature at target index `k = 2*|cross2d|/(|ab||bc||ca|)` with epsilon guard (degenerate/straight => 0).
- **Target speed table**: `v_desired = clamp(vmax/(1 + 28*k) * diffScale, min, max)`; difficulty scale easy 0.82 / normal 0.92 / hard 1.00.
- **Braking distance lookahead**: scan forward segments (bounded 12 steps, <=3x lookahead distance) and cap current speed by `sqrt(v_future^2 + 2*brakeMax*dist)` (backward braking-limit idea, local forward scan).
- **Speed integration**: accel/brake limits per difficulty (easy 6.5/11, normal 8/13, hard 9.5/15 m/s^2), dt-clamped; cornering grip penalty reduces max speed by up to 45% at full steer.
- **Steering**: heading error to lookahead target, wrapped to [-pi,pi], clamped to +/-1.2 rad, normalized to [-1,1].

## 3) Gates / hardening / leak-refcount-fault pass

- Gate (fail-closed): `config && config->raceEnable && !config->legacyFaithful && config->raceOpponentsEnable`; Init also requires race data loaded and valid race/route. Disabled path does zero work.
- No blind game-address hooks. No engine writes. No per-frame logs (receipts are one-shot skip/fault and change-only agent receipts capped at 128).
- Static POD `.bss` state only; no heap; no STL/dtors in SEH paths.
- NaN/Inf rejection (`RaceAi_Finite`), dt clamp (0..0.2s), bounds checks (point/agent counts), degenerate-segment guards, angle wrap, speed/steer clamps.
- SEH around route/data reads in `InitForRace` and tick body; fault receipt `[Race] ai fault where=init|tick|step` (bounded mask).
- Change-only receipts: `[Race] ai agent=%d seg=%d tgt=%d spd=%.1f steer=%.2f` only when segment/target/speed-bucket changes.
- Skip receipts (one-shot per reason): `no_config|disabled|no_id|data_unavailable|no_race|no_route|bad_route|already_active|fault`.
- Cleanup/refcount/leak: no owned resources, no handles, no allocations; `Reset()`/gate-close clears agent state idempotently.

## 4) Harness / validation evidence

- **Standalone harness source (temp)**: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\race_ai_harness.cpp` — synthetic 3-corner square loop (4 points, (0,0)-(100,0)-(100,100)-(0,100), z=10), 7 agents, 200 steps @0.1s, plus Init/Tick module test and gate-fail-closed case. (Harness stubs config/RaceData/dbglog to isolate the pure/module logic; not built in-repo.)
- **Real-code compile proof**: `race_ai.cpp` compiled by MSBuild into `build/obj/Release/race_ai.obj` (103,374 B, 2026-12-25 20:19:07 UTC). A standalone `cl /c` attempt via VS2022 toolset was started but blocked in bare shell by RW SDK include resolution (`rwcore.h` via `skygfx.h`); authoritative compile is the project MSBuild build below.
- **Build**: `python tools/fast_build.py --fastest` (retry path used: first attempt failed only due my transient vcxproj line-break edit, fixed to race_ai-only entries; second attempt green). Result: `MSBuild Release|Win32 (incremental) ... Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,207,168 bytes) ... Build Summary (8.36s total)`.
- **tasklist (before build):** `gta_sa.exe` PID 22412 was running (fast_build killed it during build; recorded). **After deploy:** no `gta_sa.exe` process.
- **ASI evidence:** `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,207,168 bytes, LastWriteTimeUtc 2026-12-25 20:19:12.
- **Runtime/in-game:** not executed (no safe wired caller in scope; no engine writes/hooks). Harness proves pure step/math path; module init/tick are compile-proven.

## 5) Risks / next

- Not wired into `race_hooks`/`race_core`/`race_opponents` (out of scope). R14/R15 can consume `RaceAi_StepAgent` + `RaceAi_GetAgent()` outputs; integration should call `InitForRace` on race start and `Tick` from the verified race tick, then map outputs to opponent control in a separate, byte-verified lane.
- Position integration in `Tick` is simple kinematic (heading+speed) for spike validation; real vehicle control mapping belongs to the integration lane.
- Route source is R01 checkpoints (control-point ring) — sufficient for bounded AI spike; richer spline/resample can be added later without API break.
