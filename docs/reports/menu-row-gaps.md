# Menu-row gaps — parsed keys with no menu row, and menu rows with no parsed key

Date: 2026-12-31 · Lane: documentation sweep (source-coverage-map §8.7) · **Report only — no menu
code was touched** (menu code is owned by other lanes).
Method: string-literal intersection of `src/core/menu_*.cpp` + `debugmenu_ui.cpp` against parsed
keys (source-coverage-map §4), re-verified 2026-12-31 by direct grep of each key.

## A. Parsed keys with NO menu row (14)

Rows are built in `menu_settings.cpp` `BuildSettingRows()` + `menu_sections.cpp` `BackfillRow()`
+ `menu_native.cpp` / `menu_native_bridge.cpp` (native-menu section lists in `menu_core.cpp`).

| # | Key | Parse site (main_config.cpp) | Class | Re-verified 2026-12-31 |
|---|---|---|---|---|
| 1 | `grassInstancing` | read site in `readIniFile` | **user-facing lever** | CONFIRMED no row — row was **removed 2026-12-20** (comment `menu_settings.cpp:1124`: "inert — Config field has no …"); stale entry remains in the native-menu defaults table `menu_core.cpp:125` |
| 2 | `legacyFaithful` | `:2322` | **user-facing lever** (master vanilla-parity mode) | CONFIRMED no row (0 quoted hits in menu files) — INI-only master switch |
| 3 | `reflectionMode` | read in `readIniFile` | **user-facing lever** | CONFIRMED no row (0 hits) |
| 4 | `tagsBuildingPipe` | `:1696` (save `:2982`) | **user-facing lever** (deprecated; follows `buildingPipe`) | CONFIRMED no row (0 hits) — still parsed + saved + preset-tracked |
| 5 | `normalMapPlayerOnly` | `:1490` region | config | **CORRECTION:** HAS native-menu rows — `menu_core.cpp:250,253` (`kNormMapPlugin` / `kNormMapDetail` section lists). Not a gap. |
| 6 | `ivGradeMask` | read in `readIniFile` | internal | CONFIRMED no row (0 hits) |
| 7 | `ivMode` | `:1821` | read-only migration alias | CONFIRMED no row (by design — alias, not saved) |
| 8 | `normalBufferOffset` | none (read commented `:1769`) | retired | CONFIRMED no row (by design — dead key) |
| 9 | `normalBufferScale` | none (read commented `:1770`) | retired | CONFIRMED no row (by design — dead key) |
| 10 | `raceDataDir` | `:3131` (`[Race]`) | path string | CONFIRMED no row (path keys are INI-only) |
| 11 | `reflectionOverrides` | read in `readIniFile` | config blob | CONFIRMED no row (0 hits) |
| 12 | `stochastic` | external whitelist alias of `stochasticTexturing` | alias | CONFIRMED no row (by design — alias) |
| 13 | `uiPreset` | internal UI-state key | internal | CONFIRMED no row (written by the menu itself) |
| 14 | `waterOverrides` | read in `readIniFile` | CSV blob | CONFIRMED no row (0 hits) |

**Verdict:** 13/14 stand (5 intentional: alias/retired/path/internal; 4 flagged as user-facing
levers with no UI affordance: `grassInstancing`, `legacyFaithful`, `reflectionMode`,
`tagsBuildingPipe`; 4 internal/blob). 1 correction: `normalMapPlayerOnly` has native rows.
→ Backlog item for the menu lane: decide UI affordance for the 4 user-facing levers, or document
them as INI-only (now documented in `docs/INI Configuration.md` § "INI-only keys (no menu row)").

## B. Menu rows with NO parsed key (source-coverage-map said ~9 — re-verified: 5 true orphans)

| Row | Status | Evidence |
|---|---|---|
| `ivGradePreset` | **TRUE orphan** — row-only enum state, never parsed | 0 hits in `main_config.cpp`; row built `menu_settings.cpp:891` (`rEo`), read back `menu_rows.cpp:99` |
| `radiosityType` | **TRUE orphan** — row-only enum state | 0 parse hits; row `menu_settings.cpp:690`, read back `menu_rows.cpp:97` |
| `vanillaMode` | **TRUE orphan** — derived master toggle (row edits many keys) | 0 parse hits; `menu_settings.cpp:1359` + `vanillaModeRowEdit` handler |
| `waterPreset` | **TRUE orphan** — row-only preset chooser | 0 parse hits; `[WaterPreset]` receipt emitter `menu_presets.cpp:837` |
| `reflectionStyle` | **TRUE orphan** — menu-local fallback, explicitly "no INI key" | 0 parse hits; comment `menu_core.cpp:96-98` (R6 ReflectionProfile selector) |
| `ambientClampEnable` | **NOT an orphan — map error** | parsed under **`[Ped]`** section: `main_config.cpp:2520` (save `:3916`). The §4 intersection only covered `[SkyGfx]`/`[Race]`/`[World]`/`[General]` keys. |
| `transparencyEnable` | **NOT an orphan — map error** | parsed under **`[Ped]`**: `main_config.cpp:2550` (save `:3918`) |
| `debugOverlay` | external reader (documented) | read by `debugmenu_ui.cpp` via `kExternalKeys` whitelist — not in `readIniFile` |
| `forwardPlusFallback` | external reader (documented) | read by `forwardplus.cpp:182` via `kExternalKeys` |

**Verdict:** 5 genuine row-without-key rows (all derived/enum UI state — expected, low risk),
4 reclassified (2 are `[Ped]`-section keys the map's section-scoped intersection missed, 2 are
whitelisted external readers).

## Notes for the menu lane (no code changed here)

- True orphans are harmless *unless* a user expects INI persistence for them — they are
  menu-session state only. If persistence is wanted, they need real parse/save sites.
- `grassInstancing` has a stale defaults-table entry (`menu_core.cpp:125`) after its row removal
  — harmless but worth cleanup when the menu lane next touches that file.
- Section-scoped key audits should include `[Ped]`/`[GTAIV]`/`[Shadows]` sections, not just
  `[SkyGfx]`, or they will false-positive on rows like `ambientClampEnable`.

Footer: `Fix type: documentation sweep (source-coverage §8.7) | Files: docs/reports/menu-row-gaps.md`
