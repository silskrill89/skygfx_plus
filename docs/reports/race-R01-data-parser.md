# Race R01 — Data Parser / Validator (P0)

## Scope

Lane R01 (P0) per `docs/plans/mcla-sa-definitive-edition-plan.md` §5, §8.1, §9 P0 R01, §10/R01, §11, §15.

**Write scope honored (new files only; no existing files touched; no vcxproj/filters edits):**
- `src/race/race_internal.h`
- `src/race/race_data.h`
- `src/race/race_data.cpp`
- `race_packs/base/races/*.race` (3 samples)
- `race_packs/base/routes/*.route` (3 matching routes)
- `race_packs/base/classes.ini`
- `race_packs/base/series.ini`
- `race_packs/base/README.md`
- `docs/reports/race-R01-data-parser.md` (this report)

No `race_core`/hooks added (P2/R04). No build files edited (R02 owns vcxproj).

## API summary (stable proposal for R04+ lanes)

Header: `src/race/race_data.h` (types/bounds in `src/race/race_internal.h`).

- `int RaceData_LoadAll(const char* gameDir, const char* raceDataDir);`
  - Resets store, loads+validates base pack from `<gameDir>\<raceDataDir>\...`.
  - Resolves pack root: prefers `<root>\races` (plan §8.2 game-dir layout), falls back to `<root>\race_packs\base` (repo layout), else uses root.
  - Loads routes first, then classes/series, then races (races validate route reference by basename).
  - Returns valid race count (>=0), or -1 on fatal arg/path error.
  - Bounded receipt: `[Race] data load races=<n> routes=<n> ok=<n> bad=<n>`.
  - Bounded per-rejected-file receipt (cap `RACE_ERR_MAX=8` emitted per scan counter): `[Race] data skip file=<name> reason=<reason>`.
- `void RaceData_Release(void);` — clears fixed store/stats (safe repeated).
- Lookups (case-insensitive IDs, NULL if missing): `RaceData_FindRace/Route/Class/Series`.
- Indexed access (NULL if OOB): `RaceData_GetRace/Route/Class/Series`.
- Counts/stats: `RaceData_GetRaceCount/RouteCount/ClassCount/SeriesCount`, `RaceData_GetStats()`, `RaceData_IsLoaded()`.
- Store access (module-internal/future): `RaceData_GetStore()`.

### Data model / bounds (compile-time)

- Races/routes/checkpoints: 64 / 64 / 64 checkpoints per route.
- Grid slots (entry repeats): 16 max.
- Classes: 8; models per class: 32.
- Series: 16; events per series: 16.
- Bounded strings: IDs 48, titles 64, paths 128, names 48, line max 512.
- Max file read: 64KB per file (bounded). Overlong lines rejected.

### Validation / hardening

- Text INI-like only (no JSON). Fixed-size arrays; no heap; no per-frame heap use (load-time only).
- Safe strings: `_snprintf`/bounded copy, NUL-terminated.
- Path traversal guards: `raceDataDir` validated (`RaceData_IsSafeDataDir`); race `route=` ref validated (`RaceData_IsSafeRelPath`); discovered filenames validated (`RaceData_IsSafeFilename`); rejects `..`, absolute/drive/UNC, control chars, unsafe chars.
- Case-insensitive discovery via `FindFirstFileA("*.race"/"*.route")` (bounded scan cap = 2x max).
- SEH-fenced file reads (`__try/__except` around CreateFile/ReadFile/CloseHandle) and SEH-fenced scans/parsing blocks.
- Deterministic validation errors: bad id/name/path, bad mode/mask/coords/radius/kind, missing required fields, missing referenced route, duplicate IDs, declared `n` mismatch, missing finish checkpoint, overlong line, read/size failure, max-cap overflow.
- Unknown keys ignored (forward-compat), deterministic.

### Format notes

- `.race`: key=value; required: `version=1,id,title,mode,territory,class_mask,route,entry`; `laps>0` required for circuit. `entry=x,y,z,r` may repeat.
- `.route`: `version=1`, optional `n=`, rows `i x y z radius kind [heading]` (index optional fallback accepted; if present must match row order). kind 0=ring,1=arrow,2=gate,3=finish. Needs >=2 rows and a finish.
- `classes.ini`: `[class.D]` sections (or `[D]`) with `name=` / `models=`; simple `D=Name` also accepted.
- `series.ini`: `[series.<id>]` with `title/requires/events/boss/points`; `[next] tier=` attaches to preceding series (minimal parse).

## Sample content created

- `race_packs/base/routes/ls_downtown_sprint.route` (6 checkpoints, sprint, has finish)
- `race_packs/base/routes/ls_stadium_circuit.route` (8 checkpoints, circuit/loop, has finish)
- `race_packs/base/routes/ls_airport_tt.route` (5 checkpoints, time trial, has finish)
- `race_packs/base/races/ls_downtown_sprint.race` (sprint, D|C, 1 entry)
- `race_packs/base/races/ls_stadium_circuit.race` (circuit, laps=2, D|C|B, 2 entries)
- `race_packs/base/races/ls_airport_tt.race` (timetrial, C|B|A, 1 entry)
- `race_packs/base/classes.ini` (D/C/B/A/S rows)
- `race_packs/base/series.ini` (2 series: ls_club, sf_club)
- `race_packs/base/README.md` (format doc, cites plan §5/§5.8/§8.1/§8.2/§9 R01)

Coordinates are placeholder Los Santos examples (plan §5.8: "Coordinates in the examples are illustrative placeholders — R01/R28 author and drive-test real SA road coordinates; no coordinate is claimed road-accurate until the pack is reviewed in-game").

## Validation

### 1) gta_sa.exe not running (required first)

Command:
```bat
MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH
```

Output (verbatim):
```text
INFO: No tasks are running which match the specified criteria.
```

Exit code: 0

### 2) Standalone syntax check (trivial attempt)

Not performed as a full MSVC compile: R01 TU is not in `build/skygfx.vcxproj` (R02 owns) and this shell has no VS-includes/MSVC env wired for a standalone `cl /c` with project flags; `__try/__except` is MSVC-specific. A `clang++` is present but Windows SDK/MSVC include setup is not trivially available here. Static sanity check performed instead (balanced braces): `braces 216 216 balanced`. Real compile/link verification is delegated to R02 vcxproj integration; required green-build gate below passed.

### 3) Required repo-green build (`--fastest`)

Command:
```bat
cd C:/Dev/shaisse_hub/skygfx_plus && python tools/fast_build.py --fastest
```

Output tail (verbatim, from command output):
```text
--- MSBuild ---
  MSBuild Release|Win32 (incremental)
  Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,128,320 bytes)
    (21.53s)
  Build fingerprint saved

--- Deploy ---
  ASI already deployed (3,128,320 bytes - post-build)
    (0.13s)

==================================================
Build Summary (22.16s total):
  Shader Compilation     0.46s
  MSBuild               21.53s
  Deploy                 0.13s
==================================================
```

Exit code: 0

### 4) Deployed ASI stat

Command:
```bat
ls -la "E:/games/gtasa_skygfx_plus/skygfx.asi"
```

Output (verbatim):
```text
-rwxr-xr-x 1 aaaaaaaaa 197121 3128320 Dec 25 18:50 E:/games/gtasa_skygfx_plus/skygfx.asi
```

## Notes / risks for next lanes

- R02 must add `src\race\race_data.cpp` (+ headers in filters) and `..\src\race` include dir to `build/skygfx.vcxproj`/filters; no build-file edits made here.
- R03 owns config keys (`raceDataDir` etc.); loader API already accepts `(gameDir, raceDataDir)`.
- R04+ can call `RaceData_LoadAll(gameDir, raceDataDir)` at init and use lookups; store is fixed/static (no heap ownership to transfer).
- Route/race cross-reference is validated by basename (`routeId`); loader expects routes loaded before races (it does).
- `__try/__except` used for SEH fencing (MSVC/Win32 target; matches codebase pattern). No C++ objects with destructors inside SEH blocks.
- No runtime/game launch performed (not requested; would require gta_sa.exe). Data load receipts will appear when R04 wires the loader into init.

Fix type: race-data | Duration: 2026-12-25T18:45:30Z-2026-12-25T18:50:30Z | Files: src/race/race_internal.h, src/race/race_data.h, src/race/race_data.cpp, race_packs/base/races/ls_downtown_sprint.race, race_packs/base/races/ls_stadium_circuit.race, race_packs/base/races/ls_airport_tt.race, race_packs/base/routes/ls_downtown_sprint.route, race_packs/base/routes/ls_stadium_circuit.route, race_packs/base/routes/ls_airport_tt.route, race_packs/base/classes.ini, race_packs/base/series.ini, race_packs/base/README.md, docs/reports/race-R01-data-parser.md

## Addendum — compile-fix follow-up (2026-12-25)

**Context:** R02 wired `..\src\race\race_data.cpp` into `build/skygfx.vcxproj` (and include dirs). First compile exposed 27 errors, all from malformed single-backslash char literals in `src/race/race_data.cpp` (`'\'` instead of `'\'`), reported at lines 95,96,112,113,134,135,157,166,858,1098 (C2001/C2015/C2062/C2143 cascade).

**Fix (R01-scope only):** audited `src/race/race_data.cpp` for malformed char/string escape literals. Replaced 8 broken char literals with `'\'` at lines 95, 96, 112, 134, 157, 166, 858, 1098 (path separator checks in traversal guard / basename / join / filename safety / dataDir safety). Re-scanned all R01-scope files (`src/race/race_data.*`, `src/race/race_internal.h`, `race_packs/base/*`, this report) for broken `'\'`/`"\"` escape patterns — no other malformed escapes found. No path/name-handling UB observed in the audited code (bounded copies, NUL termination, explicit separator checks).

**Verification:**
- `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` → `INFO: No tasks are running which match the specified criteria.` (exit 0)
- `python tools/fast_build.py --fastest` (exit 0, no retries needed; no C1083/LNK1104/CL tlog lock):
  ```text
  --- MSBuild ---
    MSBuild Release|Win32 (incremental)
    Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,128,320 bytes)
      (7.33s)
    Build fingerprint saved

  --- Deploy ---
    ASI already deployed (3,128,320 bytes - post-build)
      (0.18s)
  ...
  ===EXIT:0===
  ```
- Artifact confirmed: `build/obj/Release/race_data.obj` (`166480` bytes, `Dec 25 19:06`).
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` (`3,128,320` bytes, `Dec 25 19:06`).

**Diff summary (this follow-up):** `src/race/race_data.cpp` only — 8 char-literal escape fixes (`'\'` -> `'\'`); no logic/format/API changes.
