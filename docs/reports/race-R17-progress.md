# R17 — Race progress persistence (versioned, checksummed, atomic)

- Lane: R17 (P3) — race progress save/load
- Plan: `docs/plans/mcla-sa-definitive-edition-plan.md` §6 (progress/gate), §8.1 (`race_progress.*`), §9 P3 R17, §11 lock (no other race TU edited)
- Write scope: `src/race/race_progress.h`, `src/race/race_progress.cpp`, this report only
- Not edited (per scope): `build/skygfx.vcxproj`/`.filters`, `src/skygfx.h`, `src/core/main_config.cpp`, `src/core/main_hooks.cpp`/`main_scene*`, other `src/race/*` TUs

## API

`src/race/race_progress.h`

- Lifecycle/config gate (idempotent): `RaceProgress_InitFromConfig(const Config* cfg, const char* gameDir)`, `RaceProgress_Load()`, `RaceProgress_Save()`, `RaceProgress_Reset()`, `RaceProgress_Release()`
- State: `RaceProgress_IsLoaded()`, `RaceProgress_IsEnabled()`, `RaceProgress_GetFile()`, `RaceProgress_GetPath()`
- Race result/lookup: `RaceProgress_RecordRaceResult(raceId, place, timeMs, classId)` -> `RaceProgressResult` (found/slot/updated + bestTimeMs/bestPlace/points/totalPoints/completions); `RaceProgress_Get(raceId)`; `RaceProgress_Set(rec)` (upsert by id)
- Ownership/progression helpers (§6): total points (`Get/AddTotalPoints`), series points/done (`Get/Set/AddSeriesPoints`, `GetSeriesDoneMask`, `Is/SetSeriesDone`), tier done (`GetTierDoneMask`, `Is/SetTierDone`), car ownership 64-bit bitmask (`Is/SetCarOwned`, `GetCarOwnershipLo/Hi`), global flags (`Is/SetLsUnlocked`, `Is/SetChampionshipDone`)

## On-disk format / checksum / atomic write

- Path: `<gameDir>\<raceDataDir>\progress.dat` (default `raceDataDir="race"` => `<gameDir>\race\progress.dat`), matching plan §8.2 + `RaceData` base-dir convention (`RaceData_JoinPath(gameDir,raceDataDir)` then `progress.dat`). `raceDataDir` is bounded-copied and validated with the same traversal/char rules as `RaceData_IsSafeDataDir` (no absolute/drive/UNC, no `..`, no control/wildcard chars). Bad path => clean defaults + `reason=bad_path`, no I/O.
- Fixed POD `RaceProgressFile` (`#pragma once` header, no heap): magic `0x47505252` (`'RPRG'`), version `1`, fixed `size=sizeof(RaceProgressFile)`, checksum, global flags/points/counters, 64-slot car ownership bitmask (`carOwnershipLo/Hi`), series-done mask + 16 series point slots, tier-done mask, 8 reserved u32s, and `RaceProgressRaceRec races[64]` (id[48], flags, bestTimeMs, bestPlace, points, completions, lastClass, lastPlace, lastTimeMs, reserved). Sized for 27 races now + future 64 (`RACE_PROGRESS_MAX_RACES==RACE_MAX_RACES==64`).
- Checksum: FNV-1a32 over payload bytes from `flags` onward (`offsetof(RaceProgressFile,flags)` to end of struct); header `checksum` field is zeroed during computation. Load validates magic/version/size/raceCount bound + checksum before accepting.
- Atomic write: serialize normalized copy to `progress.dat.tmp` (`CreateFileA` with `FILE_FLAG_WRITE_THROUGH`), `WriteFile` full struct, `FlushFileBuffers`, close, then `MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)`. Temp removed on any failure. No partial-file promotion.
- Read: bounded `ReadFile` of exact `sizeof(RaceProgressFile)`; wrong size / missing / dir / bad header / checksum mismatch / SEH fault => clean defaults + bounded receipt, no crash.

## Gating / hardening

- Config gate: `raceEnable != 0 && legacyFaithful == 0` required; otherwise disabled with zero file I/O (clean defaults, one-shot disabled receipt). `InitFromConfig(NULL,...)` / bad args also fail closed.
- Idempotent: `InitFromConfig/Load/Save/Reset/Release` safe to repeat; `Release` clears runtime state (no implicit save).
- No heap, no per-frame work, bounded fixed buffers (`RACE_PATH_LEN`/64-byte dir copy). All file I/O SEH-fenced (`__try/__except`); faults fail closed to clean defaults.
- Mutation guards: setters/record no-op when disabled; invalid ids/ranges rejected; race ids validated (`[A-Za-z0-9_.-]`, no `..`, bounded). `RecordRaceResult` updates best place/time/completions/points and total points; awards deterministic place points (1st=10,2nd=6,3rd=4,4th=2,5th=1, else 0) and marks dirty.
- Dirty tracking: `Save()` skips write+receipt when unchanged since last successful load/save (`checksum` unchanged and not dirty) => write receipt bounded once/change only. Failed writes emit a failure receipt.

## Receipts

- Load: `[Race] progress load ok=<0|1> version=<n> races=<n> points=<n> reason=<...>` (`reason=ok|missing|bad_header|checksum_mismatch|read_failed|write_failed? no, load uses read_failed/path_is_dir/bad_path/no_path/disabled/ok/missing/bad_header/checksum_mismatch/seh_validate`)
- Save: `[Race] progress save ok=<0|1> version=<n> races=<n> points=<n> reason=<ok|write_failed>`
- Disabled path uses one-shot `dbglog_first("RaceProgressDisabled")` receipt (same load format, reason=disabled).

## Compile status

- Standalone compile-check (project include flags, isolated /c): **PASS** (`EXIT=0`).
- Command (vcvars32 + cl /c): included `.;src;src/race;src/core;src/rw;src/render;src/extras;src/features;external;external/d3d9;external/imgui;external/minhook/include;external/MemoryModule;resources;build/src`, defines `WIN32;_WINDOWS`; output `%LOCALAPPDATA%\Temp\opencode\race_progress.obj`.
- **vcxproj/filters addition is pending follow-up** (R02 owns build files per plan lock; this lane did not edit `build/skygfx.vcxproj` / `.filters`). New TUs must be added there before full `--fastest` build includes them.

## Evidence

- New files: `src/race/race_progress.h` (API + fixed POD format/constants), `src/race/race_progress.cpp` (FNV-1a checksum, safe-path resolve, SEH-fenced atomic read/write, config gate/load/save/reset/release, record/ownership helpers).
- Path convention reference: `src/race/race_data.cpp` (`RaceData_LoadAll` joins `gameDir + raceDataDir`; `raceDataDir` validated by `RaceData_IsSafeDataDir`); plan §8.2 lists `race\progress.dat`.
- No other files modified by this lane.
