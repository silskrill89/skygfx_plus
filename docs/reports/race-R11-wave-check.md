# Race R11 — P2 wave check (folded with W11 scope: race half)

Lane: docs-only (R11 / P2 wave check). Snapshot: 2026-12-25T19:46Z. Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
No source edits, no build. Read scope: `src/race/{race_state,race_core,race_hooks,race_checkpoints,race_markers,race_route,race_hud,race_modes}.{h,cpp}`, `src/core/main_scene.cpp`, `src/core/main_hooks.cpp`, `build/skygfx.vcxproj(.filters)`, `race_packs/base/*`, `docs/reports/race-R10-modes.md`, plan R11 (line 424).

## 1) PASS / CONDITION / FAIL table

| # | Check | Verdict | Evidence |
|---|---|---|---|
| 1 | State restore (cull) | PASS | `pipeEnterCullMode`/`pipeForceCullMode(CULLNONE)`/`pipeExitCullMode` bracketed in `__finally`: `src/race/race_markers.cpp:742-744,778-783`, `race_route.cpp:617-656`, `race_hud.cpp:757-795` |
| 2 | State restore (depth/Z, blend, alpha test) | PASS | ZTEST/ZWRITE FALSE + blend set inside try, restored by `RestoreRawGeomStates(rawGeom)` in `__finally` (`race_markers.cpp:741,754-756,784-788`; same shape `race_route.cpp:632-656`, `race_hud.cpp:765-795`) |
| 3 | State restore (Im2D / PostEffects / PS) | PASS | `CPostEffects::ImmediateModeRenderStatesStore/Set/ReStore` in try/`__finally`; draw via `guardedIm2DRender` (clears `overrideIm2dPixelShader`, begun-camera gate) `race_markers.cpp:746-748,767-779` |
| 4 | State restore (CFont block) | PASS | HUD snapshots CFont style and restores in `__finally` (`race_hud.cpp:16-18,795`, CFont entry points `race_hud.cpp:48-74`) |
| 5 | No heap / no per-frame allocation | PASS | No `malloc/calloc/realloc/new/std::string/std::vector` in `src/race/*.cpp`; static POD `.bss` + bounded static vertex/index arrays (`race_hud.cpp:38`, `race_markers.cpp:39`, `race_modes.cpp:29`, `race_state.cpp:22`) |
| 6 | Receipt volume — mode dispatch (change-only + cap) | PASS | Signature compare + `RACE_MODES_DISPATCH_RECEIPTS_MAX=128` (`race_modes.cpp:118-132`, `race_modes.h:41`) |
| 7 | Receipt volume — skip/fault (one-shot bitmask) | PASS | `skipMask`/`faultMask` bit per reason/site (`race_modes.cpp:84-110`), `dbglog_first` one-shots in state/hooks/checkpoints |
| 8 | Receipt volume — markers/route/hud ready+render caps | PASS | `RACE_MARKER_*_RECEIPTS_MAX 256/128` (`race_markers.h:54-55`, gated `race_markers.cpp:202,808`); identical for route (`race_route.h:54-55`, `race_route.cpp:169,683`) and hud (`race_hud.h:68-69`, `race_hud.cpp:383,969`) |
| 9 | Receipt volume — checkpoint advance | CONDITION | One receipt per ADVANCE/LAP/FINISH (`race_checkpoints.cpp:456-472`) with no receipt counter of its own; volume bounded only by route geometry (≤64 cps × ≤64 laps = ≤4096 lines/race, `race_checkpoints.h:39-42`) and by the 2 s throttle in `dbglog` (not verified here). Add a per-session receipt cap or accept as-is (follow-up F1) |
| 10 | Bounds / clamps | PASS | Route cps 1..64, laps 1..64, radius ≤ max, dt ≤250 ms, elapsed cap, carry bounded <1000 ms, place clamp 1..999 (`race_modes.cpp:153-155,362-365,466-467`; `race_core.cpp:121-129`; `race_checkpoints.cpp:436-440`) |
| 11 | SEH / fault guards | PASS | `__try/__except` at every state/core/mode entry and all render/draw paths (`race_state.cpp:100`, `race_modes.cpp:265,420,469,508`, `race_checkpoints.cpp:189,264,444`, `race_markers.cpp:325,400,595,739,845`, `race_route.cpp:274,350,508,617,719`, `race_hud.cpp:222,588,632,714,756,824,835,869,875,1015`); faults fail closed with one-shot `[Race] mode fault where=` / `[Race] checkpoint fault` |
| 12 | Gate `raceEnable && !legacyFaithful` | PASS | `Race_InstallHooks` fail-closed `race_hooks.cpp:36-44`; `RaceState_LoadFromConfig` same `race_state.cpp:147-155`; `RaceModes_GateOpen` `race_modes.cpp:69-72` checked at Begin/Tick/Finish; both `main_scene.cpp` call sites gated (`main_scene.cpp:676-677,813-814`) plus `!CMenuManager__m_bMenuActive` on draw |
| 13 | Call sites wired | PASS | `main_hooks.cpp:471` install; `main_scene.cpp:675` tick, `684-686` prepare, `815-817` render; `race_hooks.cpp:34,78-80` reset ordering (modes → core → state) |
| 14 | Link anchors | PASS | `/INCLUDE:_RaceModes_LinkAnchor` (`race_modes.cpp:637-644`) — correct, `BeginRace` still has no runtime caller; `/INCLUDE:_RaceCheckpoints_LinkAnchor` (`race_checkpoints.cpp:595-597`) — harmless, `ResetById` is now called from `RaceModes_BeginRace` (`race_modes.cpp:305`) so redundant; markers/route/hud anchors already retired, real callers exist (`main_scene.cpp:684-686,815-817`) |
| 15 | Mode coverage (sprint/circuit/timetrial/pointtopoint) | PASS | Dispatch `race_modes.cpp:142-189` (circuit laps clamp 1..64; others laps=1; unknown/tournament/pinkslip/club → sprint-like, documented). Data packs present: sprint 11, circuit 9, timetrial 4, pointtopoint 3 race files in `race_packs/base/races/` |
| 16 | Class roster report | CONDITION | `race_packs/base/classes.ini` has D/C/B/A/S names but all `models=` are empty; `race_core.cpp:59-63` still emits `cls=0` and the ASI carries `cls=0` once. Roster ids parse (`race_data.cpp:344-345,680-689`); no runtime class selection yet (owned by R12+) — follow-up F2 |
| 17 | vcxproj / filters entries | PASS | 9 race .cpp + 10 race .h in `build/skygfx.vcxproj` (lines 186-195, 319-327) and matching `.filters` (33-60, 80-104); XML parse: 358 items, 0 dups; filters 31 items, 0 dups |
| 18 | ASI receipt greps | PASS | `E:\games\gtasa_skygfx_plus\skygfx.asi` = 3,200,000 bytes, mtime 2026-12-25 19:38:47 UTC. Strings counted: `[Race] mode dispatch` 1, `mode skip` 1, `mode fault` 1, `data load races=` 2, `hooks installed` 2, `hook skip site=frame_tick` 1, `checkpoint` 6, `markers` 3, `route` 4, `hud` 4, `start id=` 1, `finish place=` 1, `abort id=` 1, `cls=0` 1 |
| 19 | No mod branding in race sources | PASS | Only `MCLA anatomy` in a comment (`race_checkpoints.h:45`); no user-facing SkyGFX/MCLA/LARecomp strings |
| 20 | R10 report accuracy | CONDITION | R10 (§3 line 33) states R07/R08/R09 anchors "remain in their modules"; anchors are now absent (callers exist, so harmless). Minor doc drift — follow-up F3 |

## 2) Hardening / leak pass (noted, no edits)

- Static POD only across all 8 TUs; no constructors, no `/Zc:threadSafeInit` risk, no heap, no refcount changes, no game-memory writes (`race_modes.cpp:4-17`, `race_state.cpp:4-11`, `race_core.cpp:4-6`).
- Balanced failure paths: checkpoint reset failure aborts the running core (`race_modes.cpp:305-310`); gate rollback mid-run aborts fail-closed (`race_modes.cpp:353-358`); external abort/finish synced from R04 phase and R06 flags (`race_modes.cpp:368-394`); abort fault clears checkpoints and closes session (`race_modes.cpp:514-523`).
- Non-finite dt/position rejected before any timer advance; carry clamped (`race_core.cpp:121-129`, `race_modes.cpp:361-365,405-418`).
- Rendering stays inside begun-camera context and pause-menu gate; per-frame render state fully restored in `__finally` (table rows 1-4).

## 3) Follow-ups

- **F1 (R06 owner):** add a per-session receipt counter cap to `RaceCheckpoints_Update` advance/lap/finish logs, or record that the 64×64 geometry bound is the accepted ceiling.
- **F2 (R12 owner):** wire class roster selection (`classes.ini` models are currently empty) and replace the hard-coded `cls=0` in `RaceCore_StartRace` (`race_core.cpp:61`).
- **F3 (docs):** correct `race-R10-modes.md:33` anchor statement (markers/route/hud anchors removed; only checkpoints + modes anchors remain, the latter being the live one).
- **F4 (R11/W11):** drop the now-redundant `RaceCheckpoints_LinkAnchor` once `RaceModes_BeginRace` is reachable from a verified trigger; keep `RaceModes_LinkAnchor` until then.
- **F5 (runtime):** still no in-game BeginRace trigger; boot smoke with `raceEnable=1` to capture the receipts remains the open runtime check (unchanged from R10 §2).

Fix type: docs | Duration: 2026-12-25T19:44Z-2026-12-25T19:47Z | Files: docs/reports/race-R11-wave-check.md
