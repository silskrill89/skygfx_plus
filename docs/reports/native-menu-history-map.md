# Native settings menu — history and module map

Status: docs only (no source touched, no build). Snapshot: 2026-12-25 UTC.
Purpose: reconstruct how the SkyGFX+ settings UI got here (ImGui overlay → split TUs →
native SA front-end pages) and map every module so the next 100-page refactor lane can
move ownership once and keep the user's "feel at home" contract.

Evidence tags: `[V]` = verified in tree/git/report this lane; `[D]` = from the cited doc;
`[?]` = not verifiable from available files.

Key fact up front: **HEAD is `24d911a` (2026-12-17).** The whole menu split
(`menu_internal.h`, `menu_settings.cpp`, `menu_rows.cpp`, `menu_sections.cpp`,
`menu_presets.cpp`), the preset split (`presets_table.cpp`, `presets_vanilla.cpp`,
`presets_internal.h`) and the whole native menu (`menu_native.cpp`, `menu_native.h`,
`menu_native_bridge.cpp`) are **untracked working-tree files** (`[V]` `git status --short`);
`debugmenu_ui.cpp`, `presets.cpp`, `src/rw/gta.cpp` are modified, uncommitted. Git
history below therefore ends at the overwritten `debugmenu_ui.cpp`; split/native dates
come from report timestamps and file mtimes.

---

## 1. Timeline

| Date (UTC) | Commit | Event | Evidence |
|---|---|---|---|
| 2026-07-15 | `89be8b7` | First commit of the menu family: `src/core/debugmenu_ui.cpp` (566 lines) + `src/core/presets.cpp` (147 lines). | `[V]` `git show --stat 89be8b7` |
| 2026-08-01 | `3999f8c` | PostFX controls added to the legacy debug menu (tonemap, sun corona/core). | `[V]` `git log -- src/core/debugmenu_ui.cpp` |
| 2026-08-03 | `7f85408` | Dead-code stub annotations (menu rows for retired pipelines). | `[V]` same log |
| 2026-08-08 | `d1f0761` | SSAO/velocity/HeightFog/GodRays/forward+ scaffolding; menu rows grow. | `[V]` same log |
| 2026-08-27 | `52645ad` | **Debug menu overhaul** ("GTA IV two-tab layout", Graphics tab with preset combo + `ApplyPreset`). **Adds `src/core/menu_inject.cpp` (420 lines) + `menu_inject.h` (21 lines)**: CMenuManager `aScreens[45]` pointer overwrite (corrupt), no hooks wired, install call commented out for MoonLoader D3D9 conflict. | `[V]` `git show --stat 52645ad`; `[D]` `native-settings-menu-plan.md:233-290` |
| 2026-08-27 | `4f34628` | Forward+ CPointLights extraction + debug menu toggle. | `[V]` git log |
| 2026-08-30 | `c270294` | Config reader consolidation, INI read fixes (single `readIniFile` shape the menu rows bind to). | `[V]` git log |
| 2026-09-10/11 | `191dbe7`, `ca922ef` | Tonemap exposure / metallic env / hemisphere ambient; menu rows extended. | `[V]` git log |
| 2026-10-02 | `b7396c4` | Last committed change to any menu-family file before the freeze (`debugmenu_ui.cpp`, `presets.cpp`). | `[V]` git log |
| 2026-12-17 | `24d911a` | HEAD; last commit touching `src/rw/gta.cpp` history before the working-tree fix. | `[V]` git log |
| 2026-12-19/20 | — | **ImGui full recovery Wave 0**: target interface merged; `debugmenu_ui.cpp` = 5,161 lines at report, 5,151 in tree. Source lineage is a separate tree with no shared git history. | `[D]` `docs/plans/imgui-full-recovery.md:5-12` |
| ≤2026-12-23 20:05Z | — | **Menu split lands (uncommitted)**: `debugmenu_ui.cpp` monolith partitioned into role TUs. `code-split-map.md:88` records the partition: `menu_presets` 1,391, `menu_rows` 607, `menu_sections` 885, `menu_settings` 2,359 lines; `menu_internal.h` 381, `debugmenu_theme.h` 132. `menu_inject` (420) still listed then. No `menu_split.cpp` exists at HEAD or in tree — the split *is* the five role TUs. `next-lanes.md:350` already names `menu_sections.cpp` at 20:05Z. | `[V]` `ls src/core/menu*`; `[D]` `code-split-map.md:88`, `next-lanes.md:350` |
| 2026-12-23/24 | — | Menu comment/UI cleanup row 86 (`menu_settings.cpp`, `menu_presets.cpp`): shadow-mode surface unified, `[dead]` grade keys labelled, stale bias text replaced. | `[D]` `next-lanes.md:1219`; mtimes 2026-12-24 05:33–06:20Z `[V]` |
| 2026-12-24 ~05:05–05:40Z | — | **IV rework plan**: GTA IV becomes an ordinary preset; `ivMode` → `ivGradeEnable`; `IVMode_ApplyDefaults`/`IV_Sub` façade/snapshot-sync deleted; preset columns extended; `smaaEnable=-1` sentinel. | `[D]` `iv-mode-rework-plan.md:1-90` |
| 2026-12-24 ~05:30–05:45Z | — | **IV rework Waves 1-6 land**, build green, ASI 2,860,544 bytes, uncommitted. `iv_mode.cpp`, `iv_mode_modular.*` deleted; presets split into `presets.cpp` + `presets_table.cpp` + `presets_vanilla.cpp` + `presets_internal.h`. | `[D]` `next-lanes.md:1605-1632`; mtimes 05:42/06:16Z `[V]` |
| 2026-12-24 ~05:44Z | — | `iv-rework-audit.md` finds `pipeline=GTAIV` filter loss, missing `[Preset] applied=` receipt, preset column gaps; Q02/Q03 audits (24/24 columns, Vanilla 32/32 reset). Fixes Q01–Q10 land. | `[D]` `iv-rework-audit.md:1-30`, `MASTER-TODO.md:358` |
| 2026-12-24 | — | **`menu_inject.cpp/.h` deleted** (Q56, `git status` D), `DrawProfilerTab` orphan removed (Q44). Install call comment remains at `main_hooks.cpp:582-584`. | `[D]` `overnight-run-report.md:141`, `MASTER-TODO.md:362`; `[V]` `grep menu_inject src/` |
| 2026-12-25 | — | **Native menu design**: `native-settings-menu-plan.md` (recovered CMenuManager map; `m_bMenuActive` bug `0xBA67AC`→`0xBA67A4`; deleted-file postmortem; Stage 1/2 design). | `[V]` `native-settings-menu-plan.md:1-30,233-290,690-723` |
| 2026-12-25 14:20–14:27Z | — | **Stage 1**: `menu_native.cpp/.h` new TU; pause screen 41 row 6 `SkyGFX+` opens ImGui overlay; hooks `0x57BA58` draw call-site wrap + `0x576FE0` ProcessMenuOptions detour. `gta.cpp` already `0xBA67A4` by this time. | `[D]` `native-menu-stage1-impl.md:1-45` |
| 2026-12-25 ~14:36Z | — | **`native-menu-page-map.md`**: 28 sections / 354 macro rows / 307 unique keys / 23 duplicate-key instances mapped, native page tree designed. | `[V]` `native-menu-page-map.md:54-57,67-120` |
| 2026-12-25 14:36–14:47Z | — | **Stage 2**: Stage 1 pause row removed; `SkyGFX+` on ADVANCED screen 27 row 7 (action 101); slot-4 page-swap host (backup/restore `0x8CE390`); 2 hand-built pages; `SwitchToNewScreen` (`0x573680`) 9-byte trampoline hook added. | `[D]` `native-menu-stage2-impl.md:1-35` |
| 2026-12-25 14:48–14:55Z | — | **Stage 2b**: registry-driven page tree (ROOT → 7 categories → 28 sections; 10/11-row pagination + `More >` + `Back`); new `menu_native_bridge.cpp`; `menu_native.h` unchanged. | `[D]` `native-menu-stage2b.md:1-50` |
| 2026-12-25 15:07–15:16Z | — | **Polish**: vanilla conventions applied (title/row font setup, selection arrow sprite, right-column edge/colour, `ON/OFF`+enum name values, `DisplayHelperText`, option-count cache invalidation, switch side effects, 200 ms L/R debounce, `parentItem` cursor restore); local registry mirrors deleted. Final sizes: `menu_native.cpp` 1,307 (was 1,096), `menu_native_bridge.cpp` 208 (was 66), `menu_native.h` 47 (was 32). | `[D]` `native-menu-polish.md:10-55,77-90`; `[V]` `wc -l` |
| 2026-12-25 (undated file) | — | **`menu-active-addr-fix.md`**: `src/rw/gta.cpp` `CMenuManager__m_bMenuActive` `0xBA67AC`→`0xBA67A4` (`gta.cpp:34-35` now correct), `crashhandler.cpp:715` comment updated. Working-tree change, uncommitted. | `[V]` `gta.cpp:34-35`; `[D]` `menu-active-addr-fix.md:1-25` |
| 2026-12-25 | — | **Vanilla-conventions contract** (`native-menu-vanilla-conventions.md`): 32-row checklist, T2 evidence, unknowns (`ItemSliderMove`, `PlayMenuSound`, screen-27 `m_nStartEntry=3`). | `[V]` `native-menu-vanilla-conventions.md:1-115` |

---

## 2. Module map

### 2.1 Shared contract

**`src/core/menu_internal.h`** (361 lines) — the single contract for the ImGui menu family.
Header comment (:5-12) names the five TUs. Defines:
- `RowKind` (:37-50) — 12 kinds: `RK_BOOL, BOOL8, INT, FLOAT, ENUM, STATIC, STATICB, STATICF,
  NONE, NOISEQ, MASK, INIINT`.
- `SettingRow` (:51-66) — `tab, grp, key, label, kind, ptr, lo, hi, names, base, onEdit, note,
  gate, waterField, reflField`. `ptr == NULL` means no live variable; `gate` precomputed.
- `PresetChoice` (:81-88) + `ReflectionField` (:90-98) — virtual "Custom" combo contract
  (names/count/customIndex/active/custom[12]/haveCustom).
- `IvGradeMaskBit` (:121-130) — postfx stage bits (`IVGMB_ALL=0x7F`).
- `MenuCategory` (`MC_GENERAL/MC_GRAPHICS`, :149-153) and `MenuSection`
  (`id/label/cat/desc/sw/drawFn`, :154-161) — master-detail registry.
- Extern block (:178-360) declaring every cross-TU helper and static. It is a flat,
  alphabetical list of ~55 declarations; ownership is only implied by the comment above each.

**`src/core/menu_native.h`** (47 lines) — public native entry `NativeMenu_Install()` (:4),
`NativeRowEditKind` (`NREK_READ_ONLY/BOOL/BOOL8/INT/FLOAT/ENUM/MASK/NOISEQ`, :9-18), and
the C bridge prototypes (:23-47). No struct layouts leak to `menu_native.cpp`.

**`src/core/main_internal.h`** (175 lines) — main-split contract: `extern Config
configs[10]`, `config`, `currentConfig`, `numConfigs` (:61-64); `installMenu()` (:165);
`readIni(int)`/`afterStreamIni()` (:161-164); `InjectDelayedPatches()` (:175).

### 2.2 ImGui overlay path

| File | Role | Public surface / anchors | Data flow |
|---|---|---|---|
| `src/core/debugmenu_ui.cpp` (1,935) | Host: ImGui init, WndProc guard, overlay, theme, Config slot selector, `DrawUnifiedDebugMenu` + `DrawMainPane`, INI slot paths | `installMenu()` :208; `UI_InstallWndProcGuardEarly` :532; `UI_InstallWndProcGuard` :559; `EnsureImGuiInit` :574; `CurrentIniPathString` :882; `DrawMainPane` :925; `DrawUnifiedDebugMenu` :1006 (menuOpen gate :1024-1025, Save INI :1147-1157, ResetSection popup :1186-1192, slot load :1293-1312); `DebugMenu_ApplyTheme` :1701; `IniPathForSlot` :1896; `ForwardPlus_StatsText` :1917 | Reads `config->debugMenuOpen`; slot row writes `currentConfig` via `setConfig` (:220); Save INI = `IniPathForSlot(currentConfig)` + `saveConfigTo`; section panes call `DrawSectionNav`/`DrawSectionPane` (`menu_sections.cpp`) |
| `src/core/menu_sections.cpp` (780) | Section registry + navigation + custom panes + helpers | `s_menuSections[]` :75-177 (28 entries, =:177 `kSectionCount`); `DrawSectionPane` :234; `DrawLightingPane` :262; `DrawAdvancedPane` :283 (also draws `Shields` rows from the same registry :287); `DrawSectionNav` :312; `EffectSwitchOn` :373; `ClampMenuRanges` :405; `DrawEffectiveSummary` :572; `MenuWriteMissingIniKeys` :612; `DrawAllSettingsTab` :733 (uses `GetCoverageRows`); `DrawReferencePane` :774 | Nav iterates `s_menuSections`; left click / Enter sets `s_activeSection`; `DrawSectionPane` draws `drawFn` or `DrawRowsForTab(s.id, filter)` :257 |
| `src/core/menu_settings.cpp` (2,322) | Row tables (the source of truth), defaults audit, value formatting, grey/inactive/warn logic, reset | `RowGatesFor` :55; `s_pipeNames/s_buildNames/s_vehNames` :193-195; `BuildSettingRows` :221; `GetSettingRows` (cache; rebuilds when config moved) :1536; `GetCoverageRows` (dedupe by key) :2209; `RowDefaultValue` :1763; `EnumNameAt` :1783; `RowDefaultStr` :1794; `RowHardOverride` :1816; `RowInactiveReason` :1841; `RowWarnReason` :1923; `ResetRowToDefault` :1978; `RowResetPopup` :1995; `RowIsGrey` :2243; `RowSection` :2250; `RowValueStr` :2256 | Built once per `config` pointer; `ptr` binds directly into live `Config`; `onEdit` hooks call `menu_presets.cpp`; row macro also sets `RowGatesFor(key)` |
| `src/core/menu_rows.cpp` (696) | Row rendering/widgets, edit commit, restart flags, filtering | `DrawRowControl` :23; `FinishRowEdit` :171 (`onEdit()` then `resetValues()`); `RowNeedsRestart` :268; `DrawSettingRow` :397; `DrawSettingRowCompact` :484; `RowIsChanged` :583; `RowMatches` :619; `DrawRowsFrom` :640; `DrawRowsForTab` :692 | `DrawSettingRow` reads `RowIsGrey`/`RowHardOverride`/`RowInactiveReason`/`RowWarnReason` (:405-413), draws control, then `FinishRowEdit` (:475) |
| `src/core/menu_presets.cpp` (1,222) | Preset/choice adapters and special shims (`onEdit` targets) | `ApplyPipelineFromMenu` :9; `ApplyPipelineOverrideFromMenu` :53; `vanillaModeRowEdit` :93; `Gta5ModeRowEdit` :123; `treeFxRowEdit` :144; `EnvMapSizeRowEdit` :164; `MsaaLevelRowEdit` :193; `PresetChoiceSlots/Name/Capture/Restore/NoteEdit/Sync` :214-294; `ReflectionStyleRowEdit` :457; `RadiosityTypeRowEdit` :671; `WaterPresetRowEdit` :893; `IvGradeMaskSet` :921; `s_ivGradePresetNames` :984 (`IV Full`, `IV Grade-only`, `IV Off`, `Custom`); `s_ivGradeChoice` :1015; `IvGradePresetSyncChoice` :1117; `IvGradeMaskRowEdit` :1174; `IvGradePresetRowEdit` :1195 | PresetChoice stages values into `Config`; any bound-row edit flips selection to `Custom`; IV grade mask staged per preset (`0x7F / 0x07 / 0`) |
| `src/core/presets.cpp` (151) | `ApplyPreset` (24 `PresetConfig` columns) | `ApplyPreset(Config*, int)` :19; vanilla family calls `ApplyVanillaBaseline` first | Reads `presetConfigs[]` (`presets_table.cpp`), writes `Config`, logs `[Preset] applied=` |
| `src/core/presets_table.cpp` (162) | Preset names + `PresetConfig presetConfigs[]` | `presetNames[]` :4-21 (17 names incl. `IV Xbox 360`, `IV PC`, `Best PC (Default)`, `skygfxplusultramaxdeluxe`, `Vanilla`, `Vanilla+QoL`); sentinel `-1` = leave unchanged | Data only; enum `GamePreset` in `skygfx.h:245-288` |
| `src/core/presets_vanilla.cpp` (237) | Vanilla baseline (32/32 reset) | `ApplyVanillaBaseline(Config*, bool qol)` :31 | Used only by `PRESET_VANILLA` / `PRESET_VANILLA_QOL` |
| `src/core/main_config.cpp` (3,579) | INI parse/apply/save/clamps | `readIniFile` :975; `refreshIni` :440 (clamps + `derivePipelineFromPipes(config)`); `saveConfigTo` :2974; `saveConfig` :3535; reload :3545 | Write-through target for row `ptr`s; `IniPathForSlot` declared here as external (`debugmenu_ui.cpp:60` says `main.cpp`, stale post-split) |

### 2.3 Native menu path

| File | Role | Public surface / anchors | Data flow |
|---|---|---|---|
| `src/core/menu_native_bridge.cpp` (208) | Only TU that touches `menu_internal.h` on behalf of the native menu; typed accessors over `GetSettingRows()`/`s_menuSections` | `NativeBridge_RowCount/RowAt` :17-28; `RowEditKind` :30-47; label/key/lo/hi/base :49-83; enum count/name :85-108; `RowGetInt/RowSetInt` :110-138 (mask → `IvGradeMaskSet`); float :140-155; `RowValueStr` :157-163; `FinishRowEdit` :165-171; `MenuWriteMissingIniKeys` :173; noise :179-187; section count/id/label :189-206 | Read-only registry access + edit through `FinishRowEdit`; no `SettingRow` mirrors |
| `src/core/menu_native.cpp` (1,307) | Native SA front-end integration: ADV row insert, slot-4 page swap, page tree, input, vanilla drawing | constants :18-66 (`kAScreensBase=0x8CE008`, `kScreenStride=0xE2`, `kScreenDisplay=4`, `kScreenAdvanced=27`, `kRowFirstY=100`, `kRowStepY=30`); `NativeMenuItem` :97; `NativeMenuScreen` :108; page model :175-207 (`PageState`, `PageItem`, `IK_*` kinds); `kCat_*`/`kCats` :304-322; `ResolvePageRow` :350; `BuildCurrentPageItems` :372; `FormatRowValue` :451; `PersistConfigAndExtras` :547; `ApplySettingEdit` :557; `MenuBaseFontSetup` :652; `DrawMenuTitle` :666; `DrawSelectionArrow` :677; `DrawMenuRow` :715; `NativeMenu_DrawPage` :761; `OpenNativeRoot` :835; `ClosePageToAdvanced` :860; `BuildScreenFromItems` :880; `RebuildPage` :924; `HandleAcceptOnItem` :938; `NativeMenu_HandleProcessMenuOptions` :1002; hooks :1073/:1094/:1108; install :1279 | Pages rebuilt from `GetSettingRows()` + `s_menuSections`; edits mutate live field then bridge `FinishRowEdit`; persist `IniPathForSlot(currentConfig)` + `saveConfigTo` + `MenuWriteMissingIniKeys`; `RebuildPage` writes 12 item slots of screen 4 after backing up `0x8CE390` |
| `src/core/main_hooks.cpp` | Wiring | `NativeMenu_Install()` :617-618 then `installMenu()` :619 inside `InjectDelayedPatches`; legacy `// menu_inject_init();` :582-584 | One-shot install after `readIni` |

**Who reads/writes what**
- `GetSettingRows()` is the single row store; ImGui reads via `DrawRowsForTab`, native via
  bridge index. `s_menuSections` is the single section store; ImGui nav reads it directly,
  native via `SectionCount/Id/Label`.
- Live `Config` fields are written by row widgets (ImGui) or `NativeBridge_RowSetInt/Float`
  (native); both call the same `onEdit` + `resetValues` through `FinishRowEdit`.
- INI files: only `main_config.cpp` reads/writes values; `IniPathForSlot`
  (`debugmenu_ui.cpp:1896`) maps slot→path; `debugmenu_ui.cpp:1153-1154` and
  `menu_native.cpp:547-555` both call `saveConfigTo`; `MenuWriteMissingIniKeys`
  (`menu_sections.cpp:612`) fills missing keys after save.

---

## 3. UX "feel at home" requirements voiced in the docs

| # | Requirement | Source |
|---|---|---|
| R1 | **The game's own settings menu is home.** With `skygfx.asi` loaded, SkyGFX+ options live inside SA's native menu (re3/revc style); the ImGui overlay is a dev/diagnostic layer, not the only door. | `remaster-movement-mantra.md:30-32,70 (A7),204-207` |
| R2 | **Editable like a remaster**: every native option writes the same INI keys via the same `readIni`/`refreshIni` path and persists; no second settings store, no shadow config. | `remaster-movement-mantra.md:209` |
| R3 | **Same access, not a curated subset**: pipeline selector, quality presets, per-feature toggles, per-pipe quality, style dropdowns — the same surface the overlay exposes; the 186 parsed-but-undocumented keys are completion debt. | `remaster-movement-mantra.md:210` |
| R4 | **Quality presets first**: GTA V/IV-style flow — Graphics → Quality Preset (Low/Medium/High/Very High/Ultra), then Advanced → individual toggles/per-pipe controls. | `remaster-movement-mantra.md:212` |
| R5 | **Every effect toggleable**: new effect ⇒ INI key, default and menu row; no always-on effects. | `remaster-movement-mantra.md:213` |
| R6 | **Vanilla-plus feel**: one master `legacyFaithful` (default OFF) makes "all levers off" equal vanilla SA; overrides memory only, never rewrites the user's INI. | `remaster-movement-mantra.md:214`; `legacy-faithful-plan.md:3-6` |
| R7 | **GTA IV is a preset, not a hard-wired mode** (user quote verbatim): "its suppose to be a preset to chose made up out of all the parts of the mod we got and gta iv preset got waht the iv mode got goin nowe". | `iv-mode-rework-plan.md:8-16`; `docs/GTA IV Mode.md:5` |
| R8 | The IV preset must carry **"what the iv mode got going"** — ordinary preset columns for the old side-effects (`detailMaps/stochastic/doglare/neoWaterDrops/envMapSize/envMapFarClipMult`), not mode state. | `iv-mode-rework-plan.md:44` |
| R9 | **Preset names and order are the shipped set**: `III PS2, III Xbox, III PC, VC PS2, VC Xbox, VC PC, SA PS2, SA Xbox, SA PC, LCS PS2, VCS PS2, IV Xbox 360, IV PC, Best PC (Default), skygfxplusultramaxdeluxe, Vanilla, Vanilla+QoL`; Vanilla must be reachable. | `presets_table.cpp:4-21`; `MASTER-TODO.md:299` |
| R10 | **Section names/labels users recognise**: user listed 27 names — Screen-space SSS (`SSS`), Pipe chain/SSR (`Pipe chain`), GTA IV, Water, Vehicle, Lighting & Sky, etc.; all 28 sections (incl. Main switchboard) are present. | `native-menu-page-map.md:54`; `menu_sections.cpp:75-177` |
| R11 | **IV grade presets keep the familiar buckets**: `IV Full` (all stages, 0x7F — the IV-mode default look), `IV Grade-only` (0x07), `IV Off` (mask 0 = neutral), `Custom` (divergent edits kept). | `menu_internal.h:100-115`; `menu_presets.cpp:984-1014`; `docs/GTA IV Mode.md:36-50` |
| R12 | **Native pages must feel vanilla**: same fonts/scales/colours/arrow/helper text as `DrawStandardMenus`, centres `Back`, paginates 10/11 rows with `More >`, restores the Display screen exactly. | `native-menu-polish.md:10-30`; `native-menu-stage2b.md:18-30` |
| R13 | **No `menu_inject`-style table corruption**: never rewrite `aScreens` base; mutate rows in place with explicit coordinates; leave trailing zero terminators. | `native-settings-menu-plan.md:20,280-281` |
| R14 | "Like the rest of the program" as an exact user phrase: **not found** in any doc in this repo `[?]`; closest recorded expressions are R1/R2 (same INI path/store) and R6 (vanilla-plus). | grep over `docs/` `[V]` |

---

## 4. Refactor opportunities (for the 100-page plan)

### 4.1 Duplication between ImGui and native paths

1. **Row-kind enum duplicated** — `RowKind` (`menu_internal.h:37-50`) vs `NativeRowEditKind`
   (`menu_native.h:9-18`) plus the switch mapping (`menu_native_bridge.cpp:37-46`). One
   semantic kind table could live in `menu_internal.h` (native includes no ImGui headers, so
   a small shared header or bridge enum derived by macro would remove drift).
2. **Grey logic evaluated twice** — ImGui `DrawSettingRow` (`menu_rows.cpp:405,487`) vs
   bridge `NativeBridge_RowEditKind` (`menu_native_bridge.cpp:33-34`); null-ptr gate
   repeated at `menu_native_bridge.cpp:35-36` against `menu_settings.cpp:1980` and
   `menu_settings.cpp:1557`.
3. **Value formatting duplicated** — `RowValueStr` (`menu_settings.cpp:2256`) is shared, but
   native post-processes BOOL/BOOL8/MASK to `ON/OFF` and ENUM to name-only in
   `FormatRowValue` (`menu_native.cpp:451-486`); polish report records this split
   (`native-menu-polish.md:23`). Make `RowValueStr` produce the canonical display string and
   have both paths use it verbatim.
4. **Read-only presentation diverges** — ImGui greys the row; native appends `" [RO]"`
   (`menu_native.cpp:487-493`) and routes Accept to the ImGui overlay. Pick one contract.
5. **Step logic duplicated** — native `KeyStep` tables + `FloatStepForRow`/`IntStepForRow`
   (`menu_native.cpp:495-545`); ImGui uses widget speeds inside `DrawRowControl`
   (`menu_rows.cpp:23`). Steps should live per-row (e.g. next to `lo/hi` in `SettingRow`).
6. **Restart marker parity missing** — `RowNeedsRestart` (`menu_rows.cpp:268`) is only
   consumed by ImGui (`menu_rows.cpp:454,514`); native has no `(*)`/restart marker even
   though rows such as `legacyFaithful` are restart-only (`native-settings-menu-plan.md:671`).
7. **Section taxonomy duplicated** — `MenuCategory`/`MenuSection.cat` (`menu_internal.h:149-161`,
   `menu_sections.cpp:75-177`) vs native hard-coded index arrays `kCat_Main…kCat_Advanced`
   and `kCats` (`menu_native.cpp:304-322`). Reordering or inserting a section breaks the
   native category map silently: the bridge exposes `SectionCount/Id/Label` only
   (`menu_native_bridge.cpp:189-206`), not `cat`, `sw` or `drawFn`.
8. **Special shim hard-coded in the bridge** — `NativeBridge_RowSetInt` sends every
   `RK_MASK` row to `IvGradeMaskSet(r->base, ...)` (`menu_native_bridge.cpp:133,118`) instead
   of calling the row's own `onEdit`. Works only because IV grade currently owns all mask
   rows; any future mask row would route through the wrong helper.
9. **Item actions / labels**: both paths independently inject "Save INI" / "Open overlay"
   (`debugmenu_ui.cpp:1147-1157`, `menu_native.cpp:367-368,446`).

### 4.2 Tangled ownership → single-source-of-truth helpers

10. **`IniPathForSlot` lives in `debugmenu_ui.cpp:1896`** while `main_config.cpp` owns INI
    I/O; the extern comments say `main.cpp` (`debugmenu_ui.cpp:60`, `menu_native.cpp`-side
    calls). Move to `main_config.cpp` (declared in `main_internal.h`) and have
    `CurrentIniPathString` (`debugmenu_ui.cpp:882`) wrap it.
11. **`menu_internal.h` decl block** (:178-360) is a flat extern list; several helpers are
    in `debugmenu_ui.cpp` only because they were moved from the monolith. Split declarations
    by owning header (`menu_sections.h`, `menu_settings.h`, etc.) or document owner groups.
12. **Default/grey/value helpers** (`RowDefaultValue`, `RowDefaultStr`, `RowValueStr`,
    `RowIsGrey`, `RowInactiveReason`) are ImGui-facing in name but conceptually neutral;
    native needs `RowDefaultStr` for parity (default display/reset) but has no bridge for it.
    Promote to explicit neutral "row model" API.
13. **Persistence call sites**: `debugmenu_ui.cpp:1153-1154` and `menu_native.cpp:547-555`
    each compose `IniPathForSlot` + `saveConfigTo` + `MenuWriteMissingIniKeys`; wrap once
    (e.g. `MenuPersistCurrentSlot()`), including the `currentConfig` slot.
14. **`RowNeedsRestart`** is defined in `menu_rows.cpp:268` with no header declaration;
    declare with row-model helpers once shared.

### 4.3 Stale bits

15. **`menu_inject` remnants** survive only as comments: `main_hooks.cpp:582-584`
    (`// menu_inject_init();`), `main_config.cpp:311,470`, `modeManager.h:119`,
    `postfx_colourfilter_switch.cpp:44-45,58`, `postfx_ivgrade_draw.cpp:216`, and
    `code-split-map.md:88` still lists `menu_inject` 420 as a role TU. Delete or reword when
    touching those files.
16. **`menu_native` mirrors already removed by polish** (`native-menu-polish.md:34-39`):
    local `RowKind/SettingRow/MenuCategory/MenuSection`, `IK_SAVE` action 103 reuse,
    `reflectionMsaaLevel` branch, `derivePipelineFromPipes` extern, dead helpers — do not
    reintroduce; the bridge is now the only layout owner (`menu_native_bridge.cpp:5-8`).
17. **`menu_native` custom action 102** (`kActRow`, `menu_native.cpp:49`) remains the only
    non-vanilla action; nav/Back/ADV row now use vanilla action 5/2 (`native-menu-polish.md:21,24`).
    Check whether stage 2b docs claiming actions 101/103/104 (`native-menu-stage2b.md`)
    are superseded — current code uses `IK_*` kinds + vanilla actions only.
18. **`ivGradeEnable` appears in two rows** (`menu_settings.cpp:314`, `:891`; `overnight-queue.md:124`),
    one being the coverage/mirror row; keep intentional, but the comment at `:884-885`
    must match `GetCoverageRows` dedupe (`menu_settings.cpp:2209-2225`).
19. **`main_internal.h` `installMenu()`** declared :165; `NativeMenu_Install()` is declared
    locally in `main_hooks.cpp:617` instead of a header — tidy when wiring headers.

---

## 5. Open questions / risks

- **Uncommitted whole menu family**: no git history, no diff baseline for `menu_*.cpp`,
  `presets_*.cpp`, `menu_native*`, and modified `debugmenu_ui.cpp`/`presets.cpp`/`gta.cpp`.
  A refactor lane must snapshot or commit before moving code, or rollback is impossible.
- **Runtime unverified**: no in-game test of Stage 2b/polish was recorded
  (`native-menu-polish.md:102-105`); arrow sprite, `DisplayHelperText`, option-count cache
  invalidation, `m_bMapLoaded` gating, sounds, screen-27 `m_nStartEntry=3` quirk all remain
  T2/static.
- **`NREK_*` vs `RowKind` drift** is silent: new `RowKind` values added for ImGui will map to
  `NREK_READ_ONLY` in the bridge (`default:` at `menu_native_bridge.cpp:45`) — harmless but
  hides new features from native pages.
- **Native category index map** (`menu_native.cpp:304-322`) is positional against
  `s_menuSections`; a section reorder changes which pane opens with no compile error.
- **`RK_MASK` → `IvGradeMaskSet`** coupling (`menu_native_bridge.cpp:133`): check before
  adding any second bitmask row.
- **Screen-4 borrowed slot**: page swap backs up/restores `0x8CE390` (`menu_native.cpp:258-279`);
  crashes between save and restore would leave the Display screen as a SkyGFX page. Runtime
  restore on every `SwitchToNewScreen` is coded but untested (`native-menu-polish.md:27`).
- **Vanilla payoff/limits**: English ASCII labels through `CFont` (GXT miss renders
  `GxtErrorString`), localization deferred (`native-settings-menu-plan.md:670`).
- **HudColour addresses** from the old `menu_inject` blob (`0xBAB22C/0xBAB230`) remain
  unvalidated (`native-settings-menu-plan.md:221`); current native code uses literal RGBA
  table, fine until localization/custom HUD colours matter.
- **"Like the rest of the program"** user quote not found in docs; if a verbatim quote is
  needed for R14, get it from the user before locking the 100-page plan.
- **Overlay vs native parity gap**: `menu_native` covers categories/sections but not
  `DrawAdvancedPane`'s nested groups (Shields / reference / All Settings coverage) or
  custom panes (`DrawLightingPane`, `DrawMainPane` switchboards); those remain
  overlay-only (`native-menu-stage2b.md` page tree; `menu_sections.cpp:262,283,925`).

---

Fix type: docs | Duration: 2026-12-25T16:06:34Z-2026-12-25T16:07:48Z | Files: docs/reports/native-menu-history-map.md
