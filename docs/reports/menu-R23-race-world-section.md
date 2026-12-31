# menu-R23-race-world-section

## Scope
- Plan: `docs/plans/mcla-sa-definitive-edition-plan.md` R23 / §8.3 (also M1 nav context: `docs/reports/menu-simplify-M1-nav.md`).
- Touched ONLY: `src/core/menu_settings.cpp`, `src/core/menu_sections.cpp`, `src/core/menu_core.h`, `src/core/menu_core.cpp`, this report.
- NOT touched: `menu_native.cpp` / bridge, `skygfx.h`, `main_config.cpp`, `vcxproj`, race files.

## Changes
1. **Section (index 29, appended after Shields)**: added `"RaceWorld"` / `"Race & World"` (`MC_GENERAL`, no custom draw, no master switch) with neutral player-facing description. Section indices 0..28 unchanged; `kSectionCount` now 30.
2. **MenuNav (single source of truth, no duplicate tab map)**: `MENUNAV_SECTION_COUNT` 29->30 (`menu_core.h`); SYSTEM category updated to 4 members `{1,27,28,29}` (`menu_core.cpp`); index comment updated. ImGui tabs still derive from MenuNav (7 categories, no 8th tab). `MenuNav_SelfCheck()` covers the new index.
3. **12 new rows** in `BuildSettingRows()` under section `RaceWorld` (2 groups). All keys bind existing Config fields parsed/clamped in `main_config.cpp` (R03). No onEdit shims; no config behavior change.
4. **Defaults**: 11 numeric defaults added to `kKeyDefaults` (`menu_core.cpp`) matching parser defaults. `worldDataDir` is a string (`char[64]`, default `"asset_packs"`) with no float default slot — row is `RK_NONE` (grey, keyed, INI-only note) per task guidance; reset-to-default audit skips grey rows.
5. **Gates/restart**: no new RowGate bits (all RG_NONE). `raceEnable` noted as taking effect immediately (live). World add-on rows noted as save+restart (startup load). No provably-live restart forced.

## Row table (12)
| # | Key | Label | Kind | Default | Group | Notes |
|---|-----|-------|------|---------|-------|-------|
| 1 | raceEnable | Enable race mode | BOOL (`rWn`) | 0 | Race mode | Live; binds `config->raceEnable` |
| 2 | raceUnlockMode | Race unlock mode | ENUM 0..2 (`rEn`) | 0 (Story) | Race mode | Story / Always / Never |
| 3 | raceHudEnable | Show race HUD | BOOL (`rWn`) | 1 | Race mode | binds `config->raceHudEnable` |
| 4 | raceRouteLineEnable | Show route line | BOOL (`rWn`) | 1 | Race mode | binds `config->raceRouteLineEnable` |
| 5 | raceUnits | Speed units | ENUM 0..1 (`rEn`) | 0 (km/h) | Race mode | km/h / mph |
| 6 | raceDifficulty | Race difficulty | ENUM 0..2 (`rEn`) | 1 (Normal) | Race mode | Easy / Normal / Hard |
| 7 | raceOpponentsEnable | Enable opponents | BOOL (`rWn`) | 1 | Race mode | binds `config->raceOpponentsEnable` |
| 8 | raceRubberbandEnable | Enable catch-up assist | BOOL (`rWn`) | 1 | Race mode | binds `config->raceRubberbandEnable` |
| 9 | worldAssetPackEnable | Enable asset packs | BOOL (`rWn`) | 0 | World add-ons | startup-load; save+restart note |
| 10 | worldZoneEnable | Enable zone add-ons | BOOL (`rWn`) | 0 | World add-ons | startup-load; save+restart note |
| 11 | betaRestoreEnable | Enable beta restores | BOOL (`rWn`) | 0 | World add-ons | startup-load; save+restart note |
| 12 | worldDataDir | World data folder | NONE/grey (`rN`, keyed) | "asset_packs" (string, INI) | World add-ons | no string row kind; startup-only INI note; no float default |

INI-only (not added as rows, by design): `raceRubberbandStrength`, `raceDataDir`, `raceProgress`, `raceGateDebug`.

## Counts / receipts
- Sections (`s_menuSections[]`): **30** (was 29; +1 = RaceWorld index 29).
- MenuNav: 7 categories, SYSTEM members 3->4; `MENUNAV_SECTION_COUNT` 29->30; self-check covers 0..29.
- Setting rows with keys (macro scan, current): **294** keyed row calls / **271** unique keys (pre-existing duplicates unchanged; 12 new keys each appear exactly once).
- `kKeyDefaults` numeric entries (current): **325** (+11 numeric; `worldDataDir` string has no float default entry).
- New-key duplicate check: all 12 = count 1 in `menu_settings.cpp`; 11/11 numeric present in `kKeyDefaults`; `worldDataDir` intentionally absent from float defaults.
- Pre-existing duplicate keys (unchanged): buildingPipe, vehiclePipe, waterStyle, pipeChainEnable, waterParallaxEnable, sunGlare, pbrAmbientFloor, pbrIblAmbientWeight, sunCoronaIntensity, sunCoreIntensity, sunStreakIntensity, sunStreakSize, coronaZtest, zwriteThresholdGrass, waterUnderwaterFog, mirrorDistortionFix, reflectionMsaaLevel, treeWind, treeFx, reflectionStyle, fixPcCarLight, transparentLockon.

## Build / validate
- `tasklist gta_sa.exe`: running (PID 24528) before build.
- `python tools/fast_build.py --fastest`: **exit 0** (20.86s). Shaders 0 compiled/96 up-to-date/0 failed; MSBuild Release|Win32 OK; Deploy OK.
- ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,203,584 bytes, mtime UTC 2026-12-25 19:45:50.
- Grep receipt: `RaceWorld` section present in `menu_sections.cpp:185`; SYSTEM nav includes 29 in `menu_core.cpp`; 12 row keys present in `menu_settings.cpp`.

## Hardening / safety pass
- No heap allocs, no refcount/ownership changes, no new globals with runtime lifecycle.
- New rows use existing Config pointers/field types; enum name tables are static null-terminated const.
- `worldDataDir` row is `RK_NONE` with NULL ptr (no deref); grey-row reset/audit paths skip it.
- No out-of-scope files touched; no native bridge changes.

Fix type: menu | Duration: 2026-12-25 19:44:00Z - 2026-12-25 19:46:20Z | Files: src/core/menu_core.h, src/core/menu_core.cpp, src/core/menu_sections.cpp, src/core/menu_settings.cpp, docs/reports/menu-R23-race-world-section.md
