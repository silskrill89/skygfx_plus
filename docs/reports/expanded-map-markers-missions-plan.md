# Expanded map × SA markers/missions — implementation plan (docs-only)

Status: plan only, no source edits. Write scope: this report.
Snapshot: 2026-12-25 (UTC). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
Inputs (read-only): `docs/plans/mcla-sa-definitive-edition-plan.md` §6/§7/§8/§9/§11/§14, `docs/reports/world-W07-district-extensions.md`, `world-W10-zones.md`, `world-W03-world-spike.md`, `race-R07-markers.md`, `race-R10-modes.md`, `race-R06-checkpoints.md` (header), `race-R18-series-entries.md`, `docs/GTA SA Key Addresses.md`, `docs/reports/mission-marker-yellow-analysis.md`, `src/race/race_gate.h`, `src/race/race_checkpoints.h`, `src/world/world_zones.h`, `src/core/main_hooks.cpp`, `src/core/main_scene.cpp`.

## 0. Decoded question — what "patching missions around expanded map" concretely means

The user asks to make **expanded-map districts** (W07 IDs 19900-19999, 5 zones/10 anchors) and MCLA-derived content work with SA's **mission/marker systems**. In this tree "missions/markers" are NOT editable through a mission API — they are:

1. **SCM bytecode globals** (SA missions are compiled `main.scm`): SCM block base `0xA49960`, mission block `0xA7A6A0` (69000 B), opcode params `0xA43C78`, thread pool `0xA8B430` (`docs/GTA SA Key Addresses.md:146-153`).
2. **`C3dMarkers`** (arrow/cylinder 3D atomics) — zero skygfx hooks, only reference is `docs/reports/mission-marker-yellow-analysis.md:29,45`; plan line 105 keeps native pickup/`CRadar` blip `[OPEN]` and own-draw as fallback.
3. **`CRadar`** blip/sprite draw — gta-reversed addresses documented `docs/plans/ui-look-preset-plan.md:41`, byte-verified draw path `docs/reports/ui-look-u1-radar-byteverify.md:44-50`; **no blip add/move API verified in-tree** (`race-R07-markers.md:91`).
4. **Side-story entry** = plan §6 source gate (R20) + wiring (R21) (`docs/plans/mcla-sa-definitive-edition-plan.md:191-211`).

Therefore "patching missions around the expanded map" in this project = **(P1)** never edit `main.scm`, never write script space/counters; **(P2)** read-only gate detection (script global or mission-pass hook, byte-verified, fail-closed); **(P3)** place side-story entry markers/checkpoints at verified **W07 anchors** using our own-draw path and a bounded reach test, so SA mission markers and mission checkpoints are untouched; **(P4)** make W07 IDE/IPL data actually consumed (stream/registry) only after ID/coordinate/collision audits. Plan D3 already locks "standalone module; SA script only read for the gate" (`docs/plans/mcla-sa-definitive-edition-plan.md:518`).

## 1. Marker placement anchors → zone anchors and how to refresh

**Anchor data (already real, inert).** 5 zones / 10 anchors parsed by W10; each anchor has `kind` (`entry|exit|waypoint`), `x/y/z`, `heading`, `radius`, `connects_to`, all `status=unverified` (`asset_packs/base/world/route_anchors.ini:74+`; `world-W10-zones.md:26-30`). Lookup API is live in source: `WorldZones_FindAnchorAt(x,y,z)` (3D sphere vs anchor radius) and `WorldZones_FindZoneAt(...)` (`src/world/world_zones.h:153,157`), count/index/find at `:141-149`.

**What is missing (path of least resistance).**
- R07 markers are drawn only from **race checkpoints** (`race_markers.h` + `race-R07-markers.md:40-44`; checkpoint API `src/race/race_checkpoints.h:123-137`), and R10 already calls them per-frame in `RenderScene_before` (`src/core/main_scene.cpp:665-690`, `RaceMarkers_Prepare` 684) and in `RenderEffects_hook` (`src/core/main_scene.cpp:801-823`, `RaceMarkers_RenderScene` 815).
- Nothing connects W07 anchors to race entries or radar blips today (`race-R07-markers.md:91`, `race-R10-modes.md:37` "no byte-verified BeginRace trigger").
- W10 zone store is **not built into the ASI yet**: `main_hooks.cpp:16-25` links `WzNotLinked_*` and the install call sits after `readIni` (`world-W10-zones.md:71-74`; receipt `[World] zone load pack=base count=15 ok=1` shown `:60-65`).

**Design.**
1. At `InjectDelayedPatches` (config-ready region around `Race_InstallHooks()` at `src/core/main_hooks.cpp:466-471`, next to the existing `WorldZones_LoadFromConfig` install call described in `world-W10-zones.md:71-72`) keep the anchor block resident; no per-frame lookup.
2. Add a new adapter TU (proposal `src/race/race_anchors.{h,cpp}`): on `RaceModes_BeginRace(id)` resolve `<race>.anchor=<anchor_id>` (new `race_data` field) → `WorldZones_FindAnchor(id)`; reject if zone `status!=unverified`, if anchor missing, or if anchor kind != `entry|exit|waypoint`; cache x/y/z/heading/radius as POD. One bounded `[Race] anchor skip reason=<no_zone|no_anchor|unverified|caps>` receipt.
3. Marker rendering stays **R07 own-draw** (already state-checked; `race-R07-markers.md:13-19`). No `C3dMarkers`/`C7` mutation. When `RaceModes_IsActive()` becomes true, `RaceMarkers_Prepare/RenderScene` continue to run at the existing two call sites — zero new hooks.
4. Radar blip: defer. Only adopt SA native `CRadar` if a blip **add** (not draw) function is byte-verified (`ui-look-u1-radar-byteverify.md:44-50` verified draws only); until then draw a 2D marker pulse at the projected anchor in `RaceHud` or accept no blip. Fail-closed: no blip is allowed to make a race un-startable.
5. Reach test: reuse `sceneRaceReadPlayerPos` (`src/core/main_scene.cpp:486-517`, SEH + finite-guarded; call site at `:665-675`), compare against cached anchor radius; only **then** call `RaceModes_BeginRace` (the verified trigger R10 is waiting for, `race-R10-modes.md:37`). This is a pure distance check in our own tick, no engine hook.
6. **Refresh.** After W10 store load the anchor set is immutable for the process. If `worldZoneEnable` toggles, call `WorldZones_Release` then `LoadFromConfig` (`src/world/world_zones.h:125-134`) and invalidate cached anchor pointers; no periodic scan, no heap. Note the W10 `Release` is not wired to `DLL_PROCESS_DETACH` (`world-W10-zones.md:73,110`) — follow-up owner, not this plan.

**Hard rule.** Store coordinates remain `status=unverified` until R27/R28/whoever measures them in-game (`world-W07-district-extensions.md:59-61`; `world-W10-zones.md:32`). Any code that uses them for an entry/exit decision must show a `[Race] anchor ... unverified` gate or require `raceMode=1` dev.

## 2. Mission/story non-interference + side-story entry (R20/R21)

**State today.** `src/race/race_gate.h` exists with plan R20 in comments; **no `race_gate.cpp`** exists in `src/race/` (folder listing). Header states: candidate A (mission-flag/script-global read) **not provable from tree evidence**; candidate B = `CStats::RegisterMissionPassed` gta-reversed address **0x558EA0** (US 1.0) "byte-verified at runtime before any install", LS-final-mission-id mapping unverified → no detour installed, one-shot `[Race] gate skipped reason=unverified` (`src/race/race_gate.h:23-33`). This is already a fail-closed design consistent with D8 (`docs/plans/mcla-sa-definitive-edition-plan.md:523`).

**Concrete meaning of "patching missions around expanded map"** (all 5 points must be enforced by the R21/R22 audit):
1. **No edits to `main.scm`** and no script downloads — plan D3 (`docs/plans/mcla-sa-definitive-edition-plan.md:518`). No `CLEO`/Sanny dependency.
2. **No writes to script space**: never write `0xA49960`–region or `0xA7A6A0` mission block (`docs/GTA SA Key Addresses.md:149-150`); our modules are read-only. Any future gate read is a guarded `*(int*)` read after byte-verify.
3. **Do not hook `CRunningScript::ProcessCommands*` / `GetPointerToScriptVariable`** — that path is a known crash source (`docs/DEBUG_PROTOCOL.md:79`; `docs/plans/crash-recon-2026-12-20.md:110`). Mission-pass detection is **only** at the mission-complete site (candidate B) or a pure global read (candidate A), both behind `VerifySiteBytes`/SEH gates; the only latch into our own state is the progress setter `RaceProgress_SetLsUnlocked` (`src/race/race_progress.h:126`), never a script write.
4. **Mission bounds / checkpoints**: SA mission checkpoints and mission trigger radii live inside `main.scm`; we cannot enumerate them from data in-tree. Therefore:
   - W07 extension footprints are required to sit outside authored LS-mission trigger coordinates. That audit must be a static check once script coordinate tables are available — **OPEN**, no coordinate is claimed mission-safe (`world-W07-district-extensions.md:59-61`).
   - Our side-story checkpoints use R06/R07 (own state machine + own draw); we never inject a SA checkpoint opcode.
   - Fail-closed rule: if the audit is missing, the extension loads **no collision-carrying geometry** and **no markers** (W07 text stays inert), matching today's state.
5. **Save/progress**: side-story progress is the separate R17 file (`race/progress.dat`), never the user's game save or SCM globals (plan §6 line 200; `world-W10-zones.md:13` states no gameplay/story/save mutation).

**R20 implementation shape.** `race_gate.cpp` becomes the first real consumer: on init call `RaceGate_InitFromConfig` reading `raceUnlockMode` (0 story / 1 always / 2 never) + `raceGateDebug`, emit one `[Race] unlock gate mode= <unlocked> <ls_done> reason=<unverified|...>`; install candidate-B detour only after runtime `VerifySiteBytes(0x558EA0, ...)` match. The LS-final-mission identifier comes from data, not invented (D8, plan line 523). R21 wires `RaceGate_IsUnlocked()` into the series/entry feasibility check (R18 `requires=ls_done` at `race-R18-series-entries.md:16-24`) and the championship "tier 4 + endgame flag" condition (plan D10 line 525), **never** required to complete the main ending (plan §6 line 209-210). `legacyFaithful=1` / `raceEnable=0`/`raceUnlockMode=0` all leave the gate locked and the game untouched (`src/race/race_gate.h:18-20`).

## 3. IDE/IPL/streaming consumer gap for W07 data

**Evidence of inertness today.**
- W04 loader scans only `<pack>/overrides/<type>/`; it does **not** read `<pack>/world/` (`world-W07-district-extensions.md:71`). `pack.ini` `ide=0 ipl=0` unchanged (`:72`).
- W10 parses zones/anchors only; no `CIplStore`/`CStreaming`/`CTheZones` hook, no model IDs added to game tables (`world-W10-zones.md:13,118`); the zone TU is not in the vcxproj yet (`:15,104`).
- No `CFileLoader`/`CIplStore`/`CTheZones`/`gta.dat` parsing exists in `src/` (`world-W03-world-spike.md:17,36-37`); only streaming-adjacent site is the eviction-visibility hook at `0x409870` (`world-W03-world-spike.md:25`, `src/render/envmap.cpp:1316`).
- W07 exports 40 IDE definitions + 40 IPL rows, 4 TXD names with **no TXD payload**, no COL (`world-W07-district-extensions.md:37-38,56,65`).

**What W13 / R26 / R27 must wire (before any loader code).**
| Gap | Owner | Deliverable | Function chain to study (gta-reversed, **all `[OPEN]`, no addresses asserted here**) |
|---|---|---|---|
| Converted texture/model/collision payloads | W13 (`tools/asset/*`, report-first) | TXD/DDS first; DFF/COL only if one-prop spike proves feasible; `ipl_ide_gen.py` emits validated rows | — (tooling; plan line 442, 528-529) |
| MCLA source data import | R26 (`tools/race/import_xarchive.py`) | clean-room stdlib parse of user's own copy → our text format | — |
| Coordinate remap | R27 | re-emit `route_anchors.ini` + `.ipl` x/y/z/yaw from drive-tested SA road nodes; set `status=verified` only then | W07 `status` token; W10 parser `world-W10-zones.md:27-28` accepts only `unverified` today → R27 must agree schema |
| Register IDE models | W13/W10 follow-up | bounded reader calls SA model add (candidate `CModelInfo` / `CFileLoader::LoadObjectTypes`) | `CFileLoader::LoadObjectTypes`, `LoadLevel`, `CModelInfo::AddModel` (`world-W03-world-spike.md:48`) |
| Stream IPL instances | W10 follow-up (`world_stream.*`) | on-demand load at zone enter, unload at finish, VA guard | `CIplStore::LoadIpl`/slot API, `CStreaming::RequestModel` / `LoadAllRequestedModels` / `RemoveModel`, `CColStore` (`world-W03-world-spike.md:48`) |
| ID collision check | W09/W13 | live exe model-info bounds check (`0..19999`, `world-W07-district-extensions.md:45`) | model-info table bound |
| Streaming eviction safety | existing hook | do not stack new logic on `0x409870` (`world-W03-world-spike.md:25`) | keep existing |

**Wiring rules (must be in the implementing lanes):**
- The only path from text to game is a **byte-verified** hook chain; any hook that fails `VerifySiteBytes` → no registration, `[World] stream skip reason=verify` one-shot, W07 stays inert (fail-closed).
- All model IDs must be in 19900-19999 and free in the live game; collision or bounded-model-table bound fails closed (no partial commit; same transactional rule as W10 `world-W10-zones.md:31`).
- Collision gap is blocking: no COL → no drivable surface → do **not** register the row into world collision (W07 report `:65` defers to W09/W13).
- Unload must be complete (remove model/col/ipl slot, release refs) and VA delta logged, per W10 hand-off items 1-5 (`world-W10-zones.md:114-118`) and M3 gate (`world-W03-world-spike.md:48`).

## 4. Prioritized lanes (R = race side, L = world/loader side)

| # | P | Lane | Files (new unless noted) | Depends | Acceptance receipt (grep-able) | Provable now? |
|---|---|---|---|---|---|---|
| L1 | P0 | Wire W10 zone TU into build; add W04 asset-load call decision | `build/skygfx.vcxproj` (+`.filters`), `src/core/main_hooks.cpp` (serial lock) | W10 | ASI links `world_zones.cpp`; boot `worldZoneEnable=1` → `[World] zone load pack=base count=15 ok=1` (`world-W10-zones.md:61-62,114`) | **static now** (vcxproj entries, symbol link), **runtime needs boot** |
| L2 | P1 | Expanded-map anchor adapter for race entry markers | `src/race/race_anchors.{h,cpp}`; `race_data.*` anchor field; `race_modes` begin path | L1, R07, R10 | `[Race] anchor resolved zone=<id> anchor=<id>` / `[Race] anchor skip reason=<no_zone|no_anchor|unverified>`; manual: entry marker at anchor, reach begins race | **static/design now**; runtime needs drive-test + verified coords (R27) |
| L3 | P1 | R20 gate module implementation (candidate B hook, fail-closed) | `src/race/race_gate.cpp`; `main_hooks.cpp` (serial) | R17, L1 | `[Race] gate skipped reason=unverified` default; `[Race] unlock gate mode=story unlocked=0 ls_done=0` | **static now**: header/spec exists (`race_gate.h:1-37`); byte-verify of `0x558EA0` **needs runtime/exe** |
| L4 | P2 | R21 side-story entry wiring (LS starter, tier chaining, championship endgame condition) | `src/race/race_gate.cpp`/`race_series.cpp` | L3, R18 | `ls_done` gating via `requires=`; final `[Race] series complete final=1`; manual side-story walk (plan line 434) | **needs runtime** for the walk |
| L5 | P2 | Mission non-interference + bounds audit (static contract) | new report only; script coord tables needed | L3, R22 | docs checklist: no writes to `0xA49960..`/`0xA7A6A0`, no `main.scm` edit, no `ProcessCommands` hook (`DEBUG_PROTOCOL.md:79`), anchors outside mission triggers | **partly static**, coord audit **needs data** (OPEN) |
| L6 | P2 | W07 world streaming consumer (M3 gate) — only if W08=go | `src/world/world_stream.*`, `world_hooks.*`, `main_hooks.cpp` (serial) | W08/W11/W13, L1 | `[World] stream load zone=<id>` / `[World] stream skip reason=verify`; VA delta log; `--fastest` | **NO-GO now** (plan line 416, W03 line 48); needs RE+runtime |
| L7 | P1 (data) | R27 coordinate remap + `status` schema alignment | `asset_packs/base/world/route_anchors.ini` regenerated by tool; W10 parser change | R27, L1 | anchors `status=verified` accepted by W10; drive-test receipt | **needs runtime** (drive-test) |
| L8 | P3 | R26 import + W13 conversion tools (report-first) | `tools/race/import_xarchive.py`, `tools/asset/*` | R27, W13 | tool output validated against W07/W10 schema; no asset bytes in repo | **tool run now**; game effect gated by L6 |

**Order:** L1 → L2 → L3 → L4/L5 → L7 → L6 (L8 parallel, report-first). `main_hooks.cpp` / `race_gate.cpp` / `world_stream.*` are single-owner serial locks per plan §11 (`docs/plans/mcla-sa-definitive-edition-plan.md:458-466`).

## 5. Risks and fail-closed rules

| Risk | Rule |
|---|---|
| Marker/entry at an unverified W07 coordinate | Anchor uses only `status=unverified` accepted by W10 today → any consumer must require a dev flag or refuse on non-dev; never auto-start a race from an unverified anchor without receipt. |
| `C3dMarkers`/`CRadar` native path unknown | No hook on `C3dMarkers` (none in tree, `mission-marker-yellow-analysis.md:45`); no `CRadar` blip-add call until byte-verified; own-draw only (`race-R07-markers.md:91`). |
| Mission global guess | No invented address; gate stays locked with `reason=unverified` (`race_gate.h:23-29`). |
| Script-space corruption | Zero writes to `0xA49960+` / `0xA7A6A0`; no `ProcessCommands` detour (`DEBUG_PROTOCOL.md:79`). |
| IDE/IPL live collision | Model IDs must be free (`0..19999` bound, W07 `:45,57`); COL absent → do not register collision; unload on fail. |
| VA/streaming | Static POD caps (W10 `world-W10-zones.md:36,79`); on-demand load/unload; no heap; `legacyFaithful=1` forces everything off. |

## 6. What is provable now vs needs runtime

- **Provable now (static/grep):** anchor/zone schema + parse API (`world_zones.h:141-160`, `route_anchors.ini:74+`); own-draw marker pipeline wired at `main_scene.cpp:665-690,801-823`; gate header contract (`race_gate.h:1-37`); streaming gap evidence (`world-W03-world-spike.md:17,36-37`, `world-W07-district-extensions.md:71`); model-info bound (W07 `:45`).
- **Needs runtime/boot:** `[World] zone load` receipt after vcxproj wiring; byte-verify `0x558EA0` and any script-global address; drive-test of anchors; VA delta for streaming; manual side-story walk; radar blip add.
- **Needs external data (OPEN):** LS-final-mission ID list; SA script mission coordinate table for the non-interference audit; MCLA import location (R26); collision payloads.

Fix type: docs | Duration: 2026-12-25T19:40:42Z-2026-12-25T19:52:00Z | Files: docs/reports/expanded-map-markers-missions-plan.md
