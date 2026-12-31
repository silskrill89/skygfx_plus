# R02 — Build integration: race/world include dirs + R01 TUs

**Lane:** R02 (P0, MCLA-SA Definitive Edition plan §9 / §11, single-writer lock on `build/skygfx.vcxproj` + `build/skygfx.vcxproj.filters`)
**Date (UTC):** 2026-12-25T19:00:02Z → 2026-12-25T19:03:49Z
**Write scope:** `build/skygfx.vcxproj`, `build/skygfx.vcxproj.filters`, this report. No source file touched.

## Result

- **Build config: DONE and valid.** Project/filters parse, MSBuild loads and compiles the project; `race_data.cpp` is scheduled and compiled with `/W3` flags.
- **`--fastest` build: FAILED (exit 1)** — **not a build-config error**. The R01 TU `src\race\race_data.cpp` fails to compile with 27 errors, all in the source file: single-backslash char literals (`'\'` instead of `'\\'`), producing `C2001: newline in constant` / `C2015: too many characters in constant` cascades. File is owned by R01; quiet-window rule and write scope forbid touching it. **Blocker for R01 owner:** escape the backslash literals in `src/race/race_data.cpp` (first hits: lines 95, 96, 112, 113, 134, 135, 157, 166, 858, 1098).
- **Obj proof:** `build\obj\Release\race_data.obj` **not produced** (compile failed). Other TUs compiled; no warnings logged (0).
- **ASI:** unchanged — `E:\games\gtasa_skygfx_plus\skygfx.asi`, 3,128,320 bytes, mtime 2026-12-25 18:50 (pre-existing build; deploy did not happen).

## Changes

### `build/skygfx.vcxproj` (hand-edited, premake not run)
- `AdditionalIncludeDirectories`: added `..\src\race;..\src\world` after `..\src\extras` in all 4 occurrences — Release ClCompile, Debug ClCompile, Release ResourceCompile, Debug ResourceCompile.
- `ClInclude`: added `..\src\race\race_data.h`, `..\src\race\race_internal.h` (after `..\src\extras\texdb_internal.h`).
- `ClCompile`: added `..\src\race\race_data.cpp` (before `..\src\render\particles_gpu.cpp`).
- No future/nonexistent TUs added; `src\world` has no .cpp yet and no directory exists yet — include dir only.

### `build/skygfx.vcxproj.filters`
- `ClInclude`: `..\src\race\race_data.h`, `..\src\race\race_internal.h` → `Filter src`.
- `ClCompile`: `..\src\race\race_data.cpp` → `Filter src`.
- Same `src` filter as neighboring files; existing filter tree untouched.

## Validation

| Check | Command | Result |
|---|---|---|
| Game not running | `tasklist //FI "IMAGENAME eq gta_sa.exe" //FO CSV //NH` | `INFO: No tasks are running which match the specified criteria.` |
| Free disk E: | `df -h /e` | 3.4G avail (97% used) — > 500 MB OK |
| XML well-formed | `xml.etree.ElementTree.parse` on both files | OK |
| Duplicate entries | Python parse of all ItemGroups (`ClCompile`, `ClInclude`, `ResourceCompile`, `None`) | none in either file (vcxproj ClCompile 277, ClInclude 61; filters ClCompile 4, ClInclude 7) |
| Build | `python tools/fast_build.py --fastest` | exit 1, BUILD FAILED; 27 errors, all `src\race\race_data.cpp`; 0 warnings; `race_data.obj` absent |

### Errors (verbatim, first 5 of 27; all in `src\race\race_data.cpp`)
```
error C2001: newline in constant [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]        (95,41)
error C2015: too many characters in constant [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj] (95,41)
error C2062: type 'int' unexpected [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]       (96,4)
error C2001: newline in constant [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]        (96,57)
error C2143: syntax error: missing ')' before ';' [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj] (97,33)
```
Root cause verified at `src/race/race_data.cpp:95`: `int prevOk = (prev == '/' || prev == '\' || s == p);` — `'\'` is an unterminated char literal.

## Hardening pass
- No code edits made by R02.
- Include dirs present in all configurations; filters XML valid; no duplicates.
- MSBuild loads the project and compiles the bulk of the solution (203.57s) — project syntax/toolset intact.
- Clean-compile-with-no-new-warnings of `race_data.cpp` **cannot be confirmed** until R01 fixes the char-literal escaping; rerun `--fastest` after fix.
- Pre-existing working-tree modifications to both files (from earlier lanes) preserved; R02 diff is additive only.

Fix type: build-config | Duration: 2026-12-25T19:00:02Z-2026-12-25T19:03:49Z | Files: build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R02-include-tus.md
