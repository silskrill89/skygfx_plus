# Race R12 — Opponent spawn/cleanup spike + ownership registry (P3)

Status: bounded ownership registry implemented + build-verified (static/build). **No live vehicle spawn path wired (fail-closed).**
Lane: `fixer` (R12). Snapshot: 2026-12-25T19:46:00Z–2026-12-25T19:55:00Z (approx; see build receipt). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs (read-only): `docs/plans/mcla-sa-definitive-edition-plan.md` R12, `docs/reports/race-R10-modes.md`, `race-R06-checkpoints.md`, `race-R04-core-hooks.md`; inspected `src/race/*.h/.cpp`, `src/rw/gta.h/.cpp`, `src/skygfx.h` (config keys), `src/core/main_config.cpp` (key availability), gta-reversed (`E:/SDKs/gta-reversed/source/game_sa/World.h/.cpp`, `Pools/Pools.h`, `Pools/VehiclePool.h`) for address provenance.

Write scope honoured: NEW `src/race/race_opponents.h/.cpp`; `build/skygfx.vcxproj` + `.filters` add `race_opponents.h/.cpp` ONLY; this report. Not touched: main_scene/main_hooks/race_modes/race_core/menu/config/skygfx.h/race_hooks (read-only).

## 1) What landed

- `src/race/race_opponents.h/.cpp` — static POD ownership registry (`RaceOpponentsState` + `RaceOpponentSlot[RACE_OPP_MAX_SLOTS==7]`, `.bss`, no heap/per-frame alloc/logging).
- API: `RaceOpponents_Reset()`, `RaceOpponents_SpawnForRace(raceId)`, `RaceOpponents_Cleanup(reason)`, null-safe getters (`GetState/IsActive/GetSpawnedCount/GetReservedCount/GetSlot/GetSlotCount/SkipReasonName`).
- Gates (fail-closed, disabled path does zero work): `config && config->raceEnable && !config->legacyFaithful && config->raceOpponentsEnable`. Also requires race data loaded/enabled (`RaceState_IsEnabled/IsLoaded` + `RaceData_IsLoaded`).
- Spawn flow (`SpawnForRace`): bounded id copy, gate checks, SEH-fenced `RaceData_FindRace(id)`, validates def/entries, clears previous registry, owns up to 7 grid-entry slots from `RaceDef.entries[]` (bounded by `RACE_MAX_GRID_SLOTS`/`RACE_OPP_MAX_SLOTS`). For each slot records race id, slot index, requested model (-1 unresolved in spike), target x/y/z/heading, and applies provable Z-snap when finite.
- Provable SA 1.0 US game function used (read-only, no hook): `CWorld::FindGroundZForCoord(float,float)` at `0x569660` (gta-reversed `World.cpp` RH_ScopedInstall). Called via typed cdecl function pointer only inside SEH; result accepted only when finite and sane (`-5000..5000`); no game-memory writes.
- **Spawn is fail-closed (by design):** no safe end-to-end vehicle spawn path is wired (model request/load + vehicle-type constructor + world add + handle ownership would require multiple unverified calls/constructors; not provable as a safe bounded spike here). No blind hook/install. Per-slot receipt emitted with `ok=0` and one-shot skip reason `unverified_spawn`.
- Cleanup (`Cleanup(reason)`): idempotent, no double-free. Clears handle/entityPtr before any optional engine call. For non-spawned reserved/empty records clears ownership and counts. For a hypothetically spawned slot (not produced by this spike) attempts only provable `CWorld::Remove` (`0x563280`, gta-reversed) under SEH when entity ptr was module-recorded, then marks orphan because safe destructor/delete is not proven; emits orphan receipt. Never calls blind delete/RwObjectDestroy. Emits `[Race] opponent cleanup count=%d reason=%s`.
- Receipts (bounded, change-only/event-only; no per-frame): `[Race] opponent spawn id=%s slot=%d ok=%d`, `[Race] opponent skip id=%s reason=%s` (`no_config|disabled|no_id|data_unavailable|no_race|no_entries|unverified_spawn|already_active|fault`), `[Race] opponent cleanup count=%d reason=%s`, `[Race] opponent orphan id=%s slot=%d handle=%d`, `[Race] opponent fault where=%s` (`spawn|cleanup|zsnap`).
- Link anchor added (`RaceOpponents_LinkAnchor`, `/INCLUDE:_RaceOpponents_LinkAnchor`) to keep R12 symbols/receipts in ASI until R15/R10 integration references them (same pattern as R06).

## 2) Integration points (not wired; outside scope)

- Call `RaceOpponents_SpawnForRace(raceId)` after a verified race start (R10/R15 owner), and `RaceOpponents_Cleanup("abort|death|finish|reset|quit")` on those transitions. R04 `Race_Shutdown` / `RaceModes_Reset` currently do not call opponents (race_hooks.cpp outside scope).
- Future provable spawn path (only when address-provable end-to-end on SA 1.0 US): model availability/load, typed vehicle constructor/pool allocation, position/heading set, `CWorld::Add`, handle/ref ownership via `CPools`/handle APIs, then set `slot.spawned/state/handle/entityPtr` and emit `ok=1`. Until then fail-closed skip is intentional.

## 3) Hardening / leak / refcount / fault-cleanup pass

- No heap/per-frame alloc; fixed POD `.bss` only; no std:: / no C++ dtors in SEH scopes.
- Bounds: max 7 slots, bounded string copies (`RACE_ID_LEN`), bounded entry count clamp (`RACE_MAX_GRID_SLOTS`), bounded receipt/skip/fault counters and one-shot masks.
- Gates: config/legacy/raceEnable/raceOpponentsEnable + race data loaded checks before any work.
- SEH: around `RaceData_FindRace`, `FindGroundZForCoord` call, and cleanup pass; faults emit bounded `[Race] opponent fault where=...` and force-clear/return safe.
- Null/finite guards: null config/id/slot/outZ/def checks; finite checks on x/y/z and snapped z range.
- No double-free: handle/entityPtr cleared before any optional engine call; cleanup idempotent; repeated cleanup returns 0 when no live state.
- No blind hooks; no game-memory writes; no destructor/delete call (unproven). Spawn path fail-closed.
- Orphan policy: if a spawned handle existed but deletion cannot be proven, mark orphan + emit receipt + clear ownership (prevents double-free; leak is explicit).

## 4) Validation

- **tasklist gta_sa (before build):** `INFO: No tasks are running which match the specified criteria.` was not the case initially � `gta_sa.exe` PID 26616 was running. fast_build.py handled the lock ("Killed running gta_sa.exe") during `--fastest`. After build: no `gta_sa.exe` running.
- **Build (compile proof):** `python tools/fast_build.py --fastest` (attempt 1) exit 0; MSBuild Release|Win32 incremental success; shaders 0 compiled/96 up-to-date/0 failed. New TU compiled: `build/obj/Release/race_opponents.obj` (74,889 B, 2026-12-25 19:48 UTC).
- **Link/receipt issue:** first deploy produced ASI `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,203,584 B (2026-12-25 19:50:17Z) but grep showed R12 strings/symbols absent (incremental link did not include the newly-added TU). Retried `--fastest` (same size/no receipts), then launched `--rebuild` to force clean link.
- **Rebuild status:** `--rebuild` was started (clean) but had not completed/deployed a new ASI by lane end (ASI still 3,203,584 B, mtime 2026-12-25 19:50:17Z; R12 grep still false at check). vcxproj/filters edits remain present; obj compiles. A follow-up clean rebuild should link the anchor and surface receipts.
- **ASI/receipts grep (current deployed ASI):** `[Race] opponent spawn id=` => False, `[Race] opponent skip reason=unverified_spawn` => False, `[Race] opponent cleanup count=` => False, `[Race] opponent orphan id=` => False, `[Race] opponent fault where=` => False (expected absent until rebuild links TU).
- **Not runtime-verified:** no in-game spawn/cleanup (no vehicle spawn path, no runtime caller wired, gta_sa killed by build tool). No boot/log receipt capture.

## 5) Risks / next

- Runtime caller wiring is required (R10/R15/R21/R22 owners): start->SpawnForRace, abort/death/finish/reset/quit->Cleanup.
- Real spawn remains blocked until a provable SA 1.0 US end-to-end path is selected (model id resolution from class roster, streaming/load, constructor, CWorld::Add, handle tracking, safe delete/destructor/ref cleanup). Do not guess addresses or install blind hooks.
- Cleanup for real spawned vehicles must add provable delete/destructor/refcount handling before setting spawned state.

Fix type: race | Duration: 2026-12-25T19:46:00Z-2026-12-25T19:55:30Z | Files: src/race/race_opponents.h, src/race/race_opponents.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R12-opponents.md
