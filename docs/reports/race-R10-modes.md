# Race R10 — Mode dispatch wiring (P2)

Status: bounded runtime wiring verified (static/build) for race modes over R04/R06/R07/R08/R09.
Lane: `builder` (R10). Snapshot: 2026-12-25T19:37:20Z-2026-12-25T19:39:10Z. Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs (read): `docs/plans/mcla-sa-definitive-edition-plan.md` R10, `docs/reports/race-R04-core-hooks.md`, `race-R06-checkpoints.md`, `race-R07-markers.md`, `race-R08-route.md`, `race-R09-hud.md`, `src/race/race_*.h/.cpp`, `src/core/main_scene.cpp`, `src/core/main_hooks.cpp`.

Write scope honoured: this report only. No source edits required (`src/race/race_modes.h/.cpp` already present and matched R10 spec; `src/core/main_scene.cpp` already contained the R10 tick/prepare/render wiring; `src/core/main_hooks.cpp`/`src/race/race_hooks.cpp` already wired init/shutdown/reset; `build/skygfx.vcxproj`+`.filters` already contained `race_modes.h/.cpp` with no duplicates). No menu/skygfx.h/main_config.cpp/R06-R09 module edits.

## 1) Integration map

| Piece | Call / owner | Site (existing, verified hook context) |
|---|---|---|
| Race data load + hook entry | `Race_InstallHooks()` -> `RaceState_LoadFromConfig` + `RaceModes_Reset()` | `src/core/main_hooks.cpp:471` inside `InjectDelayedPatches()` after config load + W10/W04; idempotent latch, fail-closed when `config==NULL`/`raceEnable==0`/`legacyFaithful!=0` |
| Mode/session reset on init+shutdown | `RaceModes_Reset()` (clears R06 route state + mode latches) | `src/race/race_hooks.cpp` `Race_InstallHooks()` and `Race_Shutdown()` (before `RaceCore_Reset()`/`RaceState_Release()`) |
| Per-frame mode tick | `RaceModes_Tick(dt, haveRacePos ? &racePos : NULL)` | `src/core/main_scene.cpp:664-675` in `RenderScene_before` (existing frame hook context called from `RenderScene_hook`). `dt = CTimer__ms_fTimeStep * 0.001f` (ms->s, 0 paused). Player pos from `sceneRaceReadPlayerPos()` (`src/core/main_scene.cpp:486-517`) using in-tree `FindPlayerPed(-1)` + SEH + finite guards; NULL pos -> Tick logs one-shot `no_player_pos` and advances no timers. No new game-address hook. |
| Prepare (R07/R08/R09 snapshots) | `RaceMarkers_Prepare(time)`, `RaceRoute_Prepare(time)`, `RaceHud_Prepare(time)` | `src/core/main_scene.cpp:676-687` in `RenderScene_before`, only when `config && raceEnable && !legacyFaithful && RaceModes_IsActive()`; bounded monotonic anim seconds. |
| Render (R07/R08/R09 draw) | `RaceMarkers_RenderScene()`, `RaceRoute_RenderScene()`, `RaceHud_RenderScene()` | `src/core/main_scene.cpp:801-823` in `RenderEffects_hook` (existing begun-main-scene-camera render context, after scene render / before HUD-radar sprites). Gated on `config && raceEnable && !legacyFaithful && RaceModes_IsActive() && !CMenuManager__m_bMenuActive`; frame-exit alpha/state sweep still runs after. |
| Mode dispatch API | `RaceModes_BeginRace/Tick/OnCheckpointFinish/Abort/Reset` + getters | `src/race/race_modes.h/.cpp`. Begin validates gate+data+def+route, resolves mode (`sprint|circuit(laps clamped 1..64)|timetrial|pointtopoint`; unknown/tournament/pinkslip/club -> sprint-like, laps=1), calls `RaceCore_StartRace` then `RaceCheckpoints_ResetById`; checkpoint-reset failure aborts core (balanced). Tick advances `RaceCore_Tick` + whole-ms carry into `RaceCheckpoints_Update`; `FINISH` -> `RaceModes_OnCheckpointFinish` -> `RaceCore_FinishRace(place)`; `LAP` counted, receipts owned by R06. Abort/reset idempotent; SEH-fenced lookup/tick/finish/abort; no heap/per-frame alloc/logs. |

## 2) Runtime-verified vs static

- **Runtime-verified (this lane):** none (no game boot requested; gta_sa.exe not running before/after build). 
- **Static/build-verified:** source wiring present at the sites above; XML vcxproj/filters have `race_modes.h/.cpp` with no duplicate entries (python XML dup check: vcxproj entries 360 dups 0, filters 37 dups 0); `python tools/fast_build.py --fastest` exit 0 (attempt 1, no transient lock); shaders 0 compiled/96 up-to-date/0 failed; MSBuild Release|Win32 incremental success; deployed ASI `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,200,000 bytes, mtime 2026-12-25 19:38:47 UTC. ASI string grep confirms new R10 receipts present: `[Race] mode dispatch`, `[Race] mode skip`, `[Race] mode fault`; existing race templates also present: `[Race] data load races=`, `[Race] hooks installed`, `[Race] hook skip site=frame_tick`, `[Race] checkpoint`, `[Race] markers`, `[Race] route`, `[Race] hud`, `[Race] start id=`, `[Race] finish place=`, `[Race] abort id=`.
- **Not runtime-verified / limits:** no in-game BeginRace trigger (no byte-verified race-start/game-event hook; R07/R20/R10-next owns trigger surface), no in-game tick/finish/abort receipt capture, no drive/position proof beyond SEH+finite-guarded `FindPlayerPed(-1)` code path, no menu/pause visual confirmation. Player position is provable by in-tree game wrapper + guards (no `RaceModes_SetPlayerPositionFromGame()` fallback needed); Tick fails closed (one-shot `no_player_pos`) when pos unavailable.

## 3) Hardening / leak / refcount / fault-cleanup pass

- Config/legacy gates: `config && raceEnable && !legacyFaithful` enforced in `Race_InstallHooks`/`RaceModes` gate checks and in both main_scene call sites; disabled path does zero file reads / zero tick work.
- State/bounds: static POD `.bss` only; no heap/per-frame alloc; bounded copies (`RACE_ID_LEN`), lap clamp 1..64, place clamp 1..999, dt clamp 0.25s, ms carry bounded <1000, 24h checkpoint cap in R06; idempotent abort/reset/release.
- Faults: SEH around RaceData lookup, Tick core, Finish, Abort; non-finite dt/pos rejected; checkpoint-reset failure after start aborts core (no orphan running session); gate rollback mid-run aborts fail-closed.
- Render/resource safety: no new D3D/RW objects, no refcount changes, no game-memory writes; render path reuses R07/R08/R09 modules which restore state in `__finally` and are guarded by `guardedIm2DRender` begun-camera gate; menu-active gate prevents pause-map draw.
- Anchors: R07/R08/R09 link anchors remain in their modules (out of scope to edit); harmless now that real Prepare/RenderScene callers exist.

## 4) Next step (R11 / owner)

- Add a byte-verified, fail-closed in-game BeginRace trigger (marker/contact key or verified mission/script event) that calls `RaceModes_BeginRace(id)`; do not install blind hooks.
- Boot smoke with `raceEnable=1` + deployed `race_packs/base` to capture `[Race] hooks installed/data load/mode dispatch/start/checkpoint/finish` receipts in `skygfx_dbg.log` and confirm no pause-menu draw.
- Consider removing R07/R08/R09 link anchors in their owning lanes once callers are stable (not removed here; outside scope).

Fix type: race | Duration: 2026-12-25T19:37:20Z-2026-12-25T19:39:10Z | Files: docs/reports/race-R10-modes.md
