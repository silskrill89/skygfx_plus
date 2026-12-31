# ImGui audit fix — bottom Save bar, missing-feature backfill, INI live reload

**Lane**: `src/core/menu_sections.cpp`, `src/core/menu_core.cpp`, `src/core/main_config.cpp` (+ this report).
**Untouched (parallel tonemap lane / forbidden)**: `menu_settings.cpp`, `menu_internal.h`, `presets*`, render files, INI files, GTA settings.
**No build/deploy** (game may be running): validation = `cl /Zs` only.

## 1. Save-to-INI button at the BOTTOM

| What | Where |
|---|---|
| Footer bar body (`DrawAccentSeparator` + `ImGuiMenu_DrawSaveButton`) | `menu_sections.cpp:1435-1441` (`DrawPaneFooter`) |
| Strip height (`GetFrameHeight() + ItemSpacing`) | `menu_sections.cpp:1429-1432` (`ImGuiMenu_FooterHeight`) |
| Render — tool panes (Presets/Custom configs/System tools/Info/Diagnostics…) | `menu_sections.cpp:1490`, after `EndChild("##toolbody")` (`:1489`) |
| Render — section panes (Main, SSAO, Water, … every section) | `menu_sections.cpp:1504`, after `EndChild("##secwrap")` (`:1503`) |
| Pane bodies reserved above the strip | `menu_sections.cpp:1457` (`BeginChild("##toolbody", ImVec2(0,-footH))`) and `:1498` (`BeginChild("##secwrap", ImVec2(0,-footH))`) — negative child size = avail − strip (verified `CalcItemSize` semantics in imgui-master) |

- **Placement**: pinned to the bottom edge of the right-hand detail pane, on *every* tab/section/tool — always on screen, never scrolls away, no overlap with the row list (real layout space, not an overlay).
- **Once-per-frame / re-entrancy**: `ImGuiMenu_DrawSaveButton()` now has exactly **one** call site (`DrawPaneFooter`, `menu_sections.cpp:1440`). Its only caller chain is `DrawUnifiedDebugMenu` (debugmenu_ui.cpp:1492, read-only) → `ImGuiMenu_DrawActivePane` → footer; the tool branch `return`s before the section branch, so the two footer calls are mutually exclusive.
- **Duplicates relocated to bottom-only** (task-allowed option): removed the section-header copy (was `menu_sections.cpp:484`) and the System-tools copy (was `:1278`). Both rendered the same label in the same ImGui window as the footer → shared ID/hover/active state and double-fire on click. System tools keeps `Reload settings` / `Apply to engine` (now first widgets of the block). The **Main** pane (custom `drawFn`) previously had no save button at all — the footer covers it now.

## 2. Missing-features audit

### (a) Old native debug-menu rows (`debugmenu_ui.cpp installMenu`, :207-355, `DebugMenuAddVar*`)
Cross-checked every `&config->field` in that list against `BuildSettingRows` row pointers — **0 missing**;10 keys are registered under renamed keys:

| Native field | ImGui row key |
|---|---|
| `backfaceCull` | `grassBackfaceCull` |
| `fixGrassPlacement` | `grassFixPlacement` |
| `doglare` | `sunGlare` |
| `dualPassGlobal` | `dualPass` |
| `ps2ModulateGlobal` | `ps2Modulate` |
| `bYCbCrFilter` | `YCbCrCorrection` |
| `cbScale/cbOffset/crScale/crOffset` | `CbScale/CbOffset/CrScale/CrOffset` |
| `ambientNightClamp`, `cloudRenderFix`, `sunCoronaIntensity`, `leedsShininessMult`, dual-pass/SSAO/SMAA/YCbCr families | registered as-is |

Git-history diff of `menu_sections.cpp`/`menu_core.cpp` was **not possible**: both files are untracked in git (no history).

### (b) `skygfx.ini` keys (354) vs menu (row keys + `kKeyDefaults`) → 35 unregistered keys

**ADDED (26 keys)** — live: parsed by `readIniFile` **and** persisted by `saveConfigTo`. New row groups in `menu_sections.cpp` (`BackfillRow`/`ImGuiMenu_BackfillRows`, :486-615) drawn through the standard `DrawRowsFrom` path (same controls, reset, tooltips, save coverage), plus matching `kKeyDefaults` entries in `menu_core.cpp:182-206` (reset + "Changed only" filter):

| Section | Group | Keys (kind, range) |
|---|---|---|
| Water (`:659` draw) | Waves & far clip | `waterWaveHeight` 0..10, `waterWaveScale` 0..10, `waterWaveSpeed` 0..10, `waterWaveLength` 1..256, `waterWaveRate` 0..10, `waterReflectionFarClip` 100..8000 (defaults 0/1/1/34/1/1000) |
| SSS | Hair enhancement | `hairEnhanceEnable` (on), `hairAnisotropicPower` 0..128 (48), `hairAnisotropicStrength` 0..2 (0.4), `hairSSSStrength` 0..1 (0.15) |
| Vegetation | Vegetation enhancement | `vegetationEnhanceEnable` (on), `vegetationAmbientBoost` 0..3 (1.3), `vegetationSSSStrength` 0..1 (0.2), `treeAlphaMipBoost` (on) |
| Shadows | Bias model & sun shadows | `sunShadowEnable` (off), `shadowBiasModel` (off), `shadowBiasLift` 0.5..2.0 (parse clamp), `shadowBiasSlope` 0..4 (parse clamp) |
| Race & World | Rubberband & debug | `raceRubberbandStrength` 0..1 (1.0), `raceGateDebug` (off), `raceProgress` (RK_STATIC read-only) |
| Buildings | Splat & TAC guards | `bldSplatTerrainOnly` (off), `bldTacOpaqueAlphaGuard` (on) |
| Advanced (`:693` draw) | Runtime toggles (backported) | `depthPrepassEnable` (off), `rwFixesEnable` (on), `ededWindEnable` (off) |

**DEFERRED (9 keys — need `menu_settings.cpp`, owned by the parallel lane; next pass)**:

| Key | Reason |
|---|---|
| `legacyFaithful` | load-time mode (`applyLegacyFaithfulOverrides`); lane rule "legacyFaithful untouched" |
| `tagsBuildingPipe` | documented intentionally-hidden mirror of `buildingPipe` |
| `ivMode`, `ivGradeMask` | composite keys owned by the IV-grade PresetChoice rows |
| `reflectionMode`, `reflectionOverrides` | documented hidden, vehicle-pipe-only override pair |
| `waterOverrides` | string water-profile blob, no scalar row shape |
| `raceDataDir` | string directory (needs a text-input row type) |
| `ragdollEnable` | **dead key** — present in the INI, read by nothing |

**Also deferred (surface gap)**: backfill rows do not appear in *All settings* / *Modified settings* / *INI keys* inventory tools — those build from `GetSettingRows`/`GetCoverageRows` in `menu_settings.cpp`.

## 3. INI live-AF hot reload (`[IniWatch]`)

**Implementation**: `main_config.cpp:3322-3424` — `ConfigIniWatch_Tick()` (declared extern at `menu_sections.cpp:10`, invoked once per menu frame from `ImGuiMenu_DrawActivePane`, `menu_sections.cpp:1451`).

- **Path**: `IniPathForSlot(currentConfig, …)` (debugmenu_ui.cpp:2159, same mapping as `readIni`/save) — no INI parsing on the hot path; one `GetFileAttributesExA` per probe.
- **Throttle**: ≥ 2 s between probes (`GetTickCount` wrap-safe subtraction).
- **Reload entry point**: the *existing* `reloadAllInis()` (`main_config.cpp:3311`, `readIni*` → `readIniFile` + `refreshIni`) — the same path as the menu's `Reload settings` button and F11, so `skipPresetOwned`/`[PresetOverride]`, all load-time clamps, shadow facade and preset-override receipts apply **unchanged**. Never writes the INI, never touches `gta_sa.set`.
- **Stability (two-phase)**: first sighting of a new mtime only records it; the reload fires on the next probe only if the mtime is unchanged (≥ 2 s stable) → a half-written file from Save/external flush is never parsed. Empty files (transient truncate) are skipped.
- **Failure handling**: stat failure / empty file / SEH exception → keep current values + throttled warn (`dbglog_throttle("iniwatch_stat"/"iniwatch_empty"/"iniwatch_fail"/"iniwatch_path")`) — no crash, no retry storm, no per-frame spam.
- **Receipt** (once per applied change, bounded by mtime changes): `[IniWatch] reloaded path=<slot ini> mtime=<FILETIME u64>` (`main_config.cpp:3418`).

**Known behaviours / gaps**
- The tick runs **while the GRAPHICS menu is open** (the allowed per-frame call site in this lane). Menu-closed watching needs one call from `main.cpp`'s per-frame path — deferred (main.cpp not in this lane).
- Pressing *Save* changes the INI mtime → one benign reload+receipt follows (values identical, idempotent).
- Reload discards unsaved in-memory menu edits — identical semantics to the existing `Reload settings` button; intended for the live-tweak workflow.
- Reload runs mid-ImGui-frame — same proven call site as `Reload settings` (device up, render thread).

## Risks
1. Footer reserves ~23 px of pane height (window min size 1120×680 keeps panes usable).
2. Backfill rows bypass the `menu_settings.cpp` coverage audit/`All settings` surfaces until that file's lane picks them up.
3. Slider ranges for the unclamped hair/vegetation/water-wave keys are my sane bounds (parse applies no clamp); values loaded from INI outside the range display correctly but snap on next slider edit — matches existing row behaviour.
4. Duplicate-save removal changes only placement, not save semantics (`MenuSaveActiveConfig` untouched).

## Validation
- `cl /Zs` (VS2022 x86, Release|Win32 include/define set extracted from `build/skygfx.vcxproj:58-72`) on `menu_sections.cpp`, `menu_core.cpp`, `main_config.cpp` → **CL_EXIT=0**. Warnings only: C4005 `_CRT_SECURE_NO_WARNINGS` redefinition (pre-existing; the real build defines it on the CLI too) and C4530 at `main_config.cpp:825` (pre-existing `readint` try/catch, untouched).
- **Skipped**: full build/deploy (game may be running; `fast_build.py` forbidden), runtime/UI verification of the footer and `[IniWatch]` receipt, git-history diff (files untracked), edits to `menu_settings.cpp`/`menu_internal.h`.

Fix type: feature (ImGui bottom Save + missing rows + INI live reload) | Duration: ~50 min | Files: src/core/menu_sections.cpp, src/core/menu_core.cpp, src/core/main_config.cpp, docs/reports/imgui-audit-fix.md
