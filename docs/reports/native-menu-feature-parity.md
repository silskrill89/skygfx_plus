# Native menu feature parity audit (settings system vs native SA page)

Lane: read-only audit, no code edits, no build.
Scope: `src/core/menu_internal.h`, `menu_sections.cpp`, `menu_settings.cpp`, `menu_rows.cpp`,
`menu_presets.cpp`, `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h`,
`debugmenu_ui.cpp`, `presets.cpp` / `presets_table.cpp` (as used by menus), `main_config.cpp`
(`IniPathForSlot` / `saveConfigTo` / `refreshIni`).

**Headline:** 28 sections, 363 setting rows (318 unique INI keys), 7 native categories.
The native page (menu_native.cpp Stage 2b) exposes **356/363 rows (98.1%)** and makes **329/363
rows (90.6%)** editable; 7 `Shields` rows are unreachable, 27 rows are intentionally grey/read-only.
**22 feature gaps** remain, 10 ranked top-impact below. All edits go through the same
`SettingRow` registry and `FinishRowEdit`, so the gaps are mostly **presentation/shim seams**, not
writable-field gaps.

---

## 1. Full inventory

### 1.1 Sections (28) — ids, labels, category, master switch, row counts, kinds

Registry: `s_menuSections[]` (`menu_sections.cpp:75-171`); `MenuCategory` = `MC_GENERAL` for
Overview+General, `MC_GRAPHICS` for the remaining 26 (`menu_internal.h:149-161`,
`menu_sections.cpp:173-175`). `sw` is an `EffectSwitch` index (`-1` = no switch,
`menu_sections.cpp:59-63`). Row counts parsed from `BuildSettingRows` (`menu_settings.cpp:220-1528`);
kinds per `RowKind` (`menu_internal.h:37-50`).

| # | id | Label | Cat | sw | Rows | Kinds (B/BOOL8/I/F/E/MASK/S/N) | drawFn |
|---|---|---|---|---|---|---|---|
| 0 | Main | Overview | GENERAL | -1 | 49 | 36/0/3/0/8/0/1/1 | DrawMainPane `debugmenu_ui.cpp:924-982` |
| 1 | General | PC Quality-of-Life | GENERAL | -1 | 24 | 11/1/2/5/3/0/0/2 | generic |
| 2 | SMAA | SMAA | GRAPHICS | EF_SMAA | 1 | 1/0/0/0/0/0/0/0 | generic |
| 3 | SSAO | SSAO | GRAPHICS | EF_SSAO | 10 | 2/0/1/5/0/0/1/0 (1 STF) | generic |
| 4 | DOF | Depth of field | GRAPHICS | EF_DOF | 5 | 1/0/0/4/0/0/0/0 | generic |
| 5 | Bloom | Bloom | GRAPHICS | EF_BLOOM | 4 | 1/0/0/2/1/0/0/0 | generic |
| 6 | Motion blur | Motion blur | GRAPHICS | EF_MOTION_BLUR | 6 | 3/0/0/3/0/0/0/0 | generic |
| 7 | God rays | God rays | GRAPHICS | EF_GOD_RAYS | 6 | 1/0/1/4/0/0/0/0 | generic |
| 8 | Sun shafts | Sun shafts | GRAPHICS | EF_SUN_SHAFTS | 3 | 1/0/0/2/0/0/0/0 | generic |
| 9 | Height fog | Height fog | GRAPHICS | EF_HEIGHT_FOG | 8 | 1/0/0/7/0/0/0/0 | generic |
| 10 | Tonemap | Tonemap | GRAPHICS | -1 | 10 | 1/0/0/8/1/0/0/0 | generic |
| 11 | Film grain | Film grain | GRAPHICS | EF_GRAIN | 3 | 1/0/0/1/1/0/0/0 | generic |
| 12 | Colour filter | Colour filter | GRAPHICS | EF_COLOUR_FILTER | 16 | 1/1/4/10/0/0/0/0 | generic |
| 13 | GTA IV | GTA IV | GRAPHICS | EF_IV_GRADE | 24 | 1/0/0/9/1/5/0/2 (+2 STF,4 ST) | generic |
| 14 | SSS | Screen-space SSS | GRAPHICS | EF_SSS | 15 | 3/0/0/12/0/0/0/0 | generic |
| 15 | Radiosity | Radiosity | GRAPHICS | EF_RADIOSITY | 10 | 3/0/3/1/2/0/0/1 | generic |
| 16 | Pipe chain | Pipe chain / SSR | GRAPHICS | EF_PIPE_CHAIN | 3 | 2/0/0/1/0/0/0/0 | generic |
| 17 | VCS trails | VCS trails | GRAPHICS | EF_VCS_TRAILS | 4 | 1/0/3/0/0/0/0/0 | generic |
| 18 | Water | Water | GRAPHICS | -1 | 35 | 11/0/1/20/3/0/0/0 | generic |
| 19 | Clouds | Clouds | GRAPHICS | -1 | 6 | 6/0/0/0/0/0/0/0 | generic |
| 20 | Buildings | Buildings | GRAPHICS | -1 | 3 | 1/0/0/1/1/0/0/0 | generic |
| 21 | Vehicle | Vehicle | GRAPHICS | -1 | 30 | 6/0/3/19/2/0/0/0 | generic |
| 22 | Vegetation | Vegetation | GRAPHICS | -1 | 12 | 9/0/1/0/1/0/0/1 | generic |
| 23 | Lighting | Lighting | GRAPHICS | -1 | 2 | 1/0/1/0/0/0/0/0 | DrawLightingPane `menu_sections.cpp:261-280` |
| 24 | Lighting & Sky | Lighting & Sky | GRAPHICS | -1 | 13 | 3/0/0/8/2/0/0/0 | generic |
| 25 | Peds | Peds | GRAPHICS | -1 | 5 | 4/0/0/0/1/0/0/0 | generic |
| 26 | Shadows | Shadows | GRAPHICS | -1 | 17 | 3/0/4/0/8/0/0/2 | generic |
| 27 | Advanced | Advanced | GRAPHICS | -1 | 32 | 13/2/6/1/0/0/4/1 (+3 STB) | DrawAdvancedPane `menu_sections.cpp:282-305` |

Kind totals (363): `RK_BOOL` 135, `RK_FLOAT` 123, `RK_ENUM` 35, `RK_INT` 33, `RK_MASK` 5,
`RK_BOOL8` 4, `RK_STATIC` 10, `RK_NONE` 10, `RK_STATICB` 3, `RK_STATICF` 3, `RK_NOISEQ` 1,
`RK_INIINT` 1. Grey/read-only kinds total 27 (`RowIsGrey`, `menu_settings.cpp:2242-2247`).
Live pointer-bound rows = 335, plus `RK_NOISEQ` (`NoiseQuality`, `menu_settings.cpp:1339`) = 336.

**Unreachable tab:** `tab="Shields"` has 7 rows (`menu_settings.cpp:436-464`: spriteStateShield,
coronaBlendShield, spriteFlushShield, effectsAlphaBlock, camRasterRepair, moonMaskAlpha,
skidmarkAlphaFix). There is no `MenuSection` with id `"Shields"`; ImGui reaches them only through
`DrawAdvancedPane` (`menu_sections.cpp:286-287`). Native section pages filter rows by
`tab == section.id` (`menu_native.cpp:420-425,433-442`), so these 7 rows are invisible natively.

Native category map (`menu_native.cpp:305-322`): Main{0}, General{1}, PostFX{2..17},
Water & World{18,19,20,22}, Vehicle & Peds{21,25}, Lighting & Shadows{23,24,26}, Advanced{27}.
Section labels/ids come from `NativeBridge_Section{Count,Id,Label}` (`menu_native_bridge.cpp:189-206`).

### 1.2 Row kinds, gating, notes, shims

- **Row rendering/gating pipeline** (ImGui): `DrawSettingRow` (`menu_rows.cpp:396-476`) computes
  `RowIsGrey` (`menu_settings.cpp:2242-2247`), `RowHardOverride` (`menu_settings.cpp:1815-1834`,
  only `colorFilter` under PBR → Modern), `RowInactiveReason` (`menu_settings.cpp:1840-1916`),
  `RowWarnReason` (always NULL, `menu_settings.cpp:1922-1927`), `RowNeedsRestart`
  (`menu_rows.cpp:267-283`), `RowIsNewKey` (`menu_rows.cpp:289-301`), `RowModeOwned`
  (`menu_rows.cpp:306-312`, ModeManager is stubbed to false `debugmenu_ui.cpp:1868-1877`).
  Hard override disables only the control (`menu_rows.cpp:431-435`); inactive rows stay editable
  (`menu_rows.cpp:427-430`).
- **Gate bits** (`RowGate`, `menu_settings.cpp:13-39`; key lists `RowGatesFor`
  `menu_settings.cpp:54-190`): RG_COLORFILTER, RG_WATER_TC, RG_PIPECHAIN, RG_NORMMAP_PLG,
  RG_NORMMAP_ON, RG_SUNGLARE, RG_NEODROPS, RG_FP_DEBUG, RG_TONEMAP, RG_IVGRADE, RG_MOTIONBLUR,
  RG_BLOOM, RG_SUNSHAFTS, RG_DOF, RG_GODRAYS, RG_HEIGHTFOG, RG_SSSPOST, RG_SKIN, RG_TRAILS,
  RG_GRAIN, RG_TEXALPHA, RG_WATER_PLX, RG_EFFECTS_FX, RG_SHADOW_OFF (24 bits).
- **Restart-required keys** (`menu_rows.cpp:272-278`): disableClouds, disableGamma, fixPcCarLight,
  privateHooks, forceWindShader, transparentLockon, fixShadows, fixShadowDecalBias,
  fixShadowNearPlane, explicitBuildingPipe, forwardPlusFallback, qualityPreset, treeWind.
  `RK_STATIC*`/`RK_NONE`/`RK_INIINT` rows are read-only without claiming restart.
- **Lock markers:** water `[lock]` clears `WaterProfileField` override (`menu_rows.cpp:332-357`);
  reflection `[lock]` resets to style constant (`menu_rows.cpp:364-392`); mode badge
  (`menu_rows.cpp:462-471`).
- **Tooltip/notes:** `RowKeyTooltip` (`menu_rows.cpp:193-260`) shows `[SkyGfx] <key>`, live value,
  lo..hi range, effective value, override reason, inactive reason, warning, `r.note`, parser
  default from `kKeyDefaults`, and reset hint. Notes are the 4th/10th macro args across
  `menu_settings.cpp:271-1505` (e.g. 345-358, 371-393, 401-464, 903-963, 1165-1190, 1339-1366).
- **RowSelector/Defaults:** `kKeyDefaults` (`menu_settings.cpp:1620-1760`), `RowDefaultValue`
  (`1762-1774`), `RowDefaultStr` (`1793-1809`), `ResetRowToDefault` (`1977-1990`),
  `RowStoreNumeric` (`1938-1959`), `RowResetPopup` (`1994-2070`, includes mode default and
  water/reflection override resets).
- **Per-row onEdit shims** (all run via `FinishRowEdit`, `menu_rows.cpp:170-188`):
  - `pipeline` → `ApplyPipelineFromMenu` (`menu_settings.cpp:272` → `menu_presets.cpp:8-50`)
  - `pipelineOverride` → `ApplyPipelineOverrideFromMenu` (`274` → `menu_presets.cpp:52-66`)
  - `gta5Mode` → `Gta5ModeRowEdit` (`288` → `menu_presets.cpp:122-134`)
  - `vanillaMode` → `vanillaModeRowEdit` (`1396` → `menu_presets.cpp:92-115`, static snapshot
    `s_vanillaMode` / `s_preVanillaConfig` at `74-76`)
  - `treeFx` → `treeFxRowEdit` (`1171`, `1446` → `menu_presets.cpp:143-151`)
  - `envMapSize` → `EnvMapSizeRowEdit` (`1292` → `menu_presets.cpp:163-184`)
  - `reflectionMsaaLevel` → `MsaaLevelRowEdit` (`1063`, `1299`, `1459` → `menu_presets.cpp:192-210`)
  - `reflectionStyle` → `ReflectionStyleRowEdit` (`1245`, `1465` → `menu_presets.cpp:456-481`)
  - `radiosityType` → `RadiosityTypeRowEdit` (`799` → `menu_presets.cpp:670-693`);
    `doRadiosity`/`radiosityEnable`/`radiosity`/passes/intensity/`radiosityAO`/`radiosityAOStrength`
    → `RadiosityFieldRowEdited` (`807-819` → `menu_presets.cpp:697-701`)
  - `waterPreset` → `WaterPresetRowEdit` (`1020` → `menu_presets.cpp:892-915`);
    `rFw` water rows and `waterNormalStrength`/`waterReflectionStrength`/`waterReflectionMix`
    → `WaterPresetSyncChoice` (`238-239`, `1038`, `1110`, `1114` → `menu_presets.cpp:850-887`)
  - `ivGradePreset` → `IvGradePresetRowEdit` (`928` → `menu_presets.cpp:1194-1221`);
    `rFg` grade floats → `IvGradePresetSyncChoice` (`942-965` → `menu_presets.cpp:1116-1168`);
    `rM` stage bits → `IvGradeMaskRowEdit` (`262`, rows `901-916` → `menu_presets.cpp:1173-1189`)
  - `colorFilterEnable` → `cfEnableRowIntent` (`308` → `debugmenu_ui.cpp:65-66`; mirror row `827`)
  - `diagLevel` → `diagLevelRowEdit` (`688` → `debugmenu_ui.cpp:71-72`)
  - `profilerEnable` / `profilerGpuTimers` (`1326-1335` → `debugmenu_ui.cpp:464-477`)
- **Reflection/style fields:** `rFr`/`rWr` rows carry `reflField` (`menu_settings.cpp:243-246`,
  rows `1254-1275`); `FinishRowEdit` dispatches `ReflectionFieldRowEdited` on `r.reflField >= 0`.
- **Duplicate keys across sections (40 keys, 85 rows):** buildingPipe, vehiclePipe, waterStyle,
  ssaoEnable, smaaEnable, godRaysEnable, heightFogEnable, motionBlurEnable, doRadiosity,
  radiosityEnable, colorFilterEnable, ivGradeEnable, grainEnable, sssEnable,
  sssPostProcessEnable, vcsTrails, pipeChainEnable, waterParallaxEnable(x3), sunGlare,
  pbrAmbientFloor, pbrIblAmbientWeight, grassAddAmbient(x3), grassBackfaceCull(x3),
  grassFixPlacement(x3), sunCoronaIntensity, sunCoreIntensity, sunStreakIntensity,
  sunStreakSize, coronaZtest, dualPassGrass, zwriteThresholdGrass, ps2ModulateGrass,
  waterUnderwaterFog, mirrorDistortionFix, reflectionMsaaLevel(x3), treeWind, treeFx,
  reflectionStyle, fixPcCarLight, transparentLockon. Dedup happens in `GetCoverageRows`
  (`menu_settings.cpp:2208-2240`) and `DrawReferenceTab` (`menu_sections.cpp:26-41`), not in the
  per-section panes or native pages.
- **Preset rows using menu-local state:** `radiosityType` (`s_radChoice.active`, `menu_settings.cpp:799`),
  `waterPreset` (`1020`), `ivGradePreset` (`928`), `reflectionStyle` x2 (`1245`, `1465`).
  These are not Config fields and are never saved (`saveConfigTo`, `main_config.cpp:2974+`;
  `MenuWriteMissingIniKeys`, `menu_sections.cpp:611-659`).
- **Preset buttons / ApplyPreset:** `presets.cpp:20-...` `ApplyPreset`, preset table
  `presets_table.cpp:1-162`; consumed only by `DrawMainPane` (`debugmenu_ui.cpp:932-978`).
- **INI save coverage:** `saveConfigTo` (`main_config.cpp:2974+`) writes Config keys; menu-only
  keys (`waterFresnelSplit`, cloud sub-fixes, hotkeys, startup globals, diagLevel, debugOverlay)
  are written by `MenuWriteMissingIniKeys` (`menu_sections.cpp:611-659`). `refreshIni`
  (`main_config.cpp:440-...`) re-clamps, regenerates noise tile, `derivePipelineFromPipes`,
  `resetValues`.
- **Menu-side clamps:** `ClampMenuRanges` (`menu_sections.cpp:404-526`), run every open frame
  (`debugmenu_ui.cpp:1069-1071`) — native pages skip this.

---

## 2. Native menu capability matrix

| Capability | ImGui overlay | Native page (menu_native.cpp) today |
|---|---|---|
| Section navigation | 28 sections, 2 categories, ON/OFF pills, desc + tooltip (`menu_sections.cpp:311-365`) | Root → 7 categories → sections; no desc/pill (`menu_native.cpp:305-321,363-448`) |
| Rows per page | Scrollable, grouped in collapsible headers (`menu_rows.cpp:672-685`) | Hard cap 12 items / 10-11 rows + "More >" pagination (`menu_native.cpp:326,397-408,430-447,889-890`) |
| Row address | Direct registry row refs | Index + key stale guard (`menu_native.cpp:350-361`) |
| BOOL/BOOL8 | Checkbox (`menu_rows.cpp:43-58`) | Left/Right/Accept toggles (`menu_native.cpp:563-572,1038-1041`) |
| MASK bits | Checkbox via `IvGradeMaskSet` (`menu_rows.cpp:59-68`) | Toggles via `IvGradeMaskSet` (`menu_native.cpp:566-571`, bridge `125-138`) |
| INT/FLOAT | Slider lo..hi (`menu_rows.cpp:69-84`) | Per-press step with 200 ms debounce + auto steps (`menu_native.cpp:85,496-545,586-618,1031-1036`); Accept opens overlay for precise edit (`1042-1044`) |
| ENUM | Combo, draws all names incl. virtual Custom; syncs presets before draw (`menu_rows.cpp:85-116`) | Wraps through names incl. Custom (`menu_native.cpp:573-585`); no preset sync; Accept advances +1 (`1038-1041`) |
| NOISEQ | Combo 32..1024 (`menu_rows.cpp:117-140`) | Cycles 0..3 (`menu_native.cpp:619-627`) |
| Read-only/static rows | Greyed text + reason tooltip (`menu_rows.cpp:141-164`) | Value + ` [RO]` + disabled colour (`menu_native.cpp:451-493,793-796`); Accept opens overlay (`1026-1029`) |
| Row tooltip (key/value/range/note/default/gates) | `RowKeyTooltip` (`menu_rows.cpp:193-260`) | **None** (label+value only, `menu_native.cpp:715-750`) |
| Grouping / section desc | `grp` collapsing headers + desc (`menu_rows.cpp:672-685`, `menu_sections.cpp:251-252`) | **None** (flat list) |
| Master switch / pill / off hint | `menu_sections.cpp:239-250,333-351` | **None** |
| Presets pane (Style combo + PS2/Xbox/PC/IV/Modern + Reload) | `debugmenu_ui.cpp:932-980` | **None** (root: Save INI / Open overlay (full) / Back, `menu_native.cpp:363-370`) |
| PresetChoice combos (radiosity/water/IV grade/reflection style) | Rows + sync helpers on draw (`menu_rows.cpp:88-95`) | Fields writable via ENUM step, but **no sync/init**; Custom snapshot semantics rely on onEdit only |
| Search / Clear / Changed-only | `debugmenu_ui.cpp:1073-1090`; `RowMatches`/`RowIsChanged` (`menu_rows.cpp:582-634`) | **None** |
| Per-row reset to default / mode default / lock resets | `RowResetPopup` (`menu_settings.cpp:1994-2070`) | **None** |
| Reset section + confirmation modal | `debugmenu_ui.cpp:1185-1254` | **None** |
| Save / Reload / Apply to engine | Save INI / Reload INI / Apply to engine (`debugmenu_ui.cpp:1146-1180`) | Save INI root item + **auto-save after every edit** (`menu_native.cpp:547-555,640,989-993`); no Reload/Apply |
| Named configs save/load + text input | `debugmenu_ui.cpp:1258-1313` | **None** (no text input) |
| INI Keys reference / All Settings coverage | `menu_sections.cpp:16-55,732-760,773-779` | **None** |
| Live diagnostics / effective summary / Forward+ stats / noise tile | `menu_sections.cpp:261-305,571-598,661-730` | **None** |
| Profiler/diag live panes | Profiler switches rows + `DrawLiveDiagnostics` frame/notes (`menu_sections.cpp:717-726`) | Switches rows reachable in Advanced (tab "Advanced"), no live readout |
| Hex hotkey input | SliderInt 0..512 decimal (`menu_rows.cpp:69-76`, rows `1342-1346`) | INT step 5 over 0..512 (`NativeBridge` int step `538-545`) — coarser |
| Tooltip/help text hook | ImGui tooltips + `ImGui::TextDisabled` | Helper text called with NULL (`menu_native.cpp:810-811`); `DisplayHelperText` available |
| Overlay fallback | n/a | "Open overlay (full)" root item + empty section fallback (`menu_native.cpp:368,445-446,984-988`); Accept on numeric/read-only opens overlay (`1027-1029,1042-1044`) |
| Deployment | ImGui window | `NativeMenu_Install` hooks Draw/Process/Switch + ADVANCED row 7 (`menu_native.cpp:1279-1307`) |

---

## 3. Gap list ranked by UX impact (22 gaps)

1. **Presets pane missing** (Style combo + 5 Apply buttons + Reload INI + Modern). ImGui:
   `debugmenu_ui.cpp:932-980` (`ApplyPreset` `presets.cpp:20+`, table `presets_table.cpp:1-162`);
   native root has no preset entries (`menu_native.cpp:363-370`).
2. **Per-row reset-to-default missing** (`RowDefaultValue` `menu_settings.cpp:1762-1774`,
   `RowDefaultStr` `1793-1809`, `ResetRowToDefault` `1977-1990`, `RowResetPopup` `1994-2070`
   incl. mode/water/reflection override resets). Native never draws a popup or exposes defaults
   (`menu_native.cpp:1002-1070`).
3. **Search / filter / changed-only missing.** ImGui `debugmenu_ui.cpp:1073-1090`, `RowMatches`
   `menu_rows.cpp:618-634`, `RowIsChanged` `582-616`; native builds pages from full row list with
   no filter (`menu_native.cpp:420-448`).
4. **INI Keys reference and All Settings coverage panes missing.** ImGui `menu_sections.cpp:16-55,
   732-760,773-779`; native has no reference/coverage page (`menu_native.cpp:372-448`).
5. **Live diagnostics / effective summary / Forward+ stats missing.** ImGui `DrawLiveDiagnostics`
   `menu_sections.cpp:661-730`, `DrawEffectiveSummary` `571-598`, `ForwardPlus_StatsText` in
   Lighting pane `261-280`; native Advanced page only shows rows on tab `"Advanced"`
   (`menu_native.cpp:420-425`), not the custom pane body.
6. **Tooltip/help/notes and gate reasons missing.** `RowKeyTooltip` `menu_rows.cpp:193-260`,
   `RowInactiveReason` `menu_settings.cpp:1840-1916`, `RowHardOverride` `1815-1834`,
   `RowWarnReason` `1922-1927`, defaults `127-250`; native draws only label/value/`[RO]`
   (`menu_native.cpp:715-750,782-807`) and calls `g_displayHelperText(self, NULL)` (`811`).
7. **Inactive/hard-override gating not mirrored natively.** `NativeBridge_RowEditKind`
   (`menu_native_bridge.cpp:30-47`) checks only `RowIsGrey` and `ptr`; native can edit
   hard-overridden `colorFilter` under PBR (`menu_settings.cpp:1815-1834`) and shows no dim/inactive
   text for 24 gate classes (`menu_native.cpp:724-745`).
8. **PresetChoice combos un-synced in native.** ImGui calls `ReflectionStyleSyncChoice` /
   `RadiositySyncChoice` / `IvGradePresetSyncChoice` / `WaterPresetSyncChoice` before drawing
   (`menu_rows.cpp:88-95`); native's ENUM stepper writes `s_*Choice.active` directly
   (`menu_native.cpp:573-585`, bridge `125-138`) without sync-init, so display can start stale and
   Custom snapshots (`menu_presets.cpp:229-300,353,577-581,769-773,1015-1020`) may be empty.
9. **`Shields` tab (7 rows) unreachable natively.** ImGui reachable via `DrawAdvancedPane`
   (`menu_sections.cpp:286-287`); native section row scan matches `tab == section.id`
   (`menu_native.cpp:420-425`) and no `"Shields"` section exists (`menu_sections.cpp:168-170`).
10. **Group headers, section descriptions, master-switch pills and off-hints missing.** ImGui
    `menu_rows.cpp:672-685` + `menu_sections.cpp:238-258,333-351`; native page is flat
    (`menu_native.cpp:433-442`) and title-only (`766-768`).
11. **NOISEQ preview/regenerate missing.** ImGui Advanced pane readout + Regenerate button
    (`menu_sections.cpp:290-300`, `GenerateUtilityTexture` `main_config.cpp:3576-3579`); native
    only cycles `NoiseQuality` (`menu_native.cpp:619-627`).
12. **Confirmation modal for section reset missing.** ImGui `debugmenu_ui.cpp:1185-1254`; no native
    batch reset/reset-confirm path.
13. **Apply-to-engine / Reload INI actions missing natively.** ImGui buttons `debugmenu_ui.cpp:1160-1180`
    (`reloadAllInis`, `resetValues`); native only Save INI + auto-persist (`menu_native.cpp:547-555,
    640,989-993`).
14. **Named configs (save/load/text name) missing.** ImGui combo/input/buttons
    `debugmenu_ui.cpp:1258-1313`, `RefreshCfgList` `749-771`, `IsValidCfgName` `773-784`; native has
    no text input UI at all (`menu_native.cpp` page model has no IK_INPUT kind `186-194`).
15. **Continuous numeric adjustment missing.** ImGui sliders (`menu_rows.cpp:69-84`); native uses
    discrete steps, 200 ms debounce (`menu_native.cpp:85,1031-1036`) and auto step tables
    (`496-545`) that are coarse for wide ints (e.g. `vehPBRLayers` 0..255, `keySwitch` 0..512 get
    step 5, `menu_native.cpp:538-545`).
16. **Hotkey hex input/display missing on both sides; native decimal step-5 worse.**
    `keySwitch`/`keyReload` are INT sliders 0..512 (`menu_settings.cpp:1342-1346`); INI is hex
    (`menu_sections.cpp:639-643`); native uses generic int stepper (`menu_native.cpp:502-513,586-600`).
17. **Config slot switch stale guard only returns "?"** (`ResolvePageRow` `menu_native.cpp:350-361`);
    native does not rebuild pages when `GetSettingRows` rebuilds on `config` change
    (`menu_settings.cpp:1543-1545`), unlike ImGui's per-frame row registry read.
18. **Menu-side clamps not run by native pages.** `ClampMenuRanges` (`menu_sections.cpp:404-526`)
    only invoked from `DrawUnifiedDebugMenu` (`debugmenu_ui.cpp:1069-1071`); native edits bypass
    menu-side range guards (load/save clamps in `main_config.cpp:440+` still apply on persist).
19. **Section-switch ON/OFF state invisible natively.** `EffectSwitchOn` (`menu_sections.cpp:372-395`)
    drives pills/dim; native has no equivalent (`menu_native.cpp:437-439` labels only).
20. **Preset rows' "Custom" semantics explained nowhere natively.** `PresetChoiceName`
    (`menu_presets.cpp:219-227`) and `s_*Names` already include `"Custom"` (`333,549-551,737-739,
    984-986`), so native ENUM shows the word but no note/tooltip (`menu_rows.cpp:193-260` unavailable).
21. **Read-only diagnostics rows lack live counters natively.** ImGui draws `RK_NONE` rows read-only
    with notes (e.g. `shadowStateProbe` `menu_settings.cpp:591-600`, `hudSpriteFix` `1498-1504`);
    native shows value `[RO]` and opens overlay (`menu_native.cpp:1026-1029,793-796`) — same edit
    block, but notes/description invisible.
22. **Auto-save after every edit vs explicit Save INI** (behaviour parity, not missing edit):
    native `ApplySettingEdit` calls `PersistConfigAndExtras()` (`menu_native.cpp:640,547-555`),
    ImGui only persists on Save INI (`debugmenu_ui.cpp:1146-1155`).

Top 10 by UX impact: 1, 2, 3, 4, 5, 6, 7, 8, 9, 10.

---

## 4. Seam contract notes

- **`FinishRowEdit(row, true)`** (`menu_rows.cpp:170-188`): call **after** the raw field write;
  if `changed`: (a) if `r.reflField >= 0` calls `ReflectionFieldRowEdited((ReflectionField)r.reflField)`
  (`176-182`); (b) calls `r.onEdit()` if set (`183-184`); (c) `resetValues()` pushes config into
  CPostEffects mirrors (`185`). Returns `changed`. Bridge passes `changed != 0`
  (`menu_native_bridge.cpp:165-171`); native calls `NativeBridge_FinishRowEdit(row,1)` then
  catches SEH with `resetValues()` fallback (`menu_native.cpp:634-638`). Native ignores the bool
  return (fine because `changed` is always 1 there).
- **Ordering rule**: write the Config/menu-local field first (via `NativeBridge_RowSetInt/Float`,
  `menu_native_bridge.cpp:125-155`), then call `FinishRowEdit(row,1)`. `RK_MASK` writes go through
  `IvGradeMaskSet(r->base, v != 0)` in the bridge (`menu_native_bridge.cpp:118,133`), matching
  ImGui (`menu_rows.cpp:59-68`).
- **ImGui-only state dependencies of onEdit shims:**
  - `ReflectionStyleRowEdit` (`menu_presets.cpp:456-481`, row `menu_settings.cpp:1245/1465`) reads
    `s_reflChoice.active` (the row's own ptr), restores `s_reflChoice.custom[]` via
    `PresetChoiceRestore` (`229-245`); depends on prior `ReflectionStyleSyncChoice`
    (`503-519`) to make `haveCustom`/active honest. That sync is called only from
    `menu_rows.cpp:88-89`.
  - `RadiosityTypeRowEdit` (`menu_presets.cpp:670-693`) depends on `s_radChoiceInit`
    (`581`) set by `RadiositySyncChoice` (`628-666`), called only from `menu_rows.cpp:90-91`.
  - `WaterPresetRowEdit` (`menu_presets.cpp:892-915`) depends on `s_waterChoiceInit` (`773`) set
    by `WaterPresetSyncChoice` (`850-887`), called from `menu_rows.cpp:94-95` and row onEdits
    (`menu_settings.cpp:238-239,1038,1110,1114`).
  - `IvGradePresetRowEdit` (`menu_presets.cpp:1194-1221`) depends on `s_ivGradeChoiceInit`
    (`1020`) and `s_ivGradeCustomMask` (`1019`), set by `IvGradePresetSyncChoice`
    (`1116-1168`, called `menu_rows.cpp:92-93` and `rFg` onEdit `menu_settings.cpp:942-965`).
    Bit edits rely on `IvGradeMaskRowEdit` (`1173-1189`), clearing via `IvGradeMaskClearAll`
    (`944-949`) / `IvGradeMaskWrite` (`951-961`).
  - `vanillaModeRowEdit` (`menu_presets.cpp:92-115`) depends on menu-local `s_vanillaMode` (`74`)
    and `s_preVanillaConfig` (`75-76`); not in Config, not saved.
  - `EnvMapSizeRowEdit` (`menu_presets.cpp:163-184`), `MsaaLevelRowEdit` (`192-210`) snap the
    Config field in place — safe for native after raw write.
  - `cfEnableRowIntent` (`debugmenu_ui.cpp:65-66`), `diagLevelRowEdit` (`71-72`),
    `profilerEnableRowEdit` / `profilerGpuRowEdit` (`464-477`), `Gta5ModeRowEdit`
    (`menu_presets.cpp:122-134`), `ApplyPipelineFromMenu` (`8-50`),
    `ApplyPipelineOverrideFromMenu` (`52-66`), `treeFxRowEdit` (`143-151`) only read Config /
    globals and are native-safe via FinishRowEdit.
- **Reuse helpers for a native page:**
  - Display names: `PresetChoiceName` (`menu_presets.cpp:219-227`); enum names via
    `NativeBridge_RowEnumName` (`menu_native_bridge.cpp:96-108`), already includes `Custom`.
  - Sync before page build / per frame: `ReflectionStyleSyncChoice` (`menu_presets.cpp:503-519`),
    `RadiositySyncChoice` (`628-666`), `WaterPresetSyncChoice` (`850-887`),
    `IvGradePresetSyncChoice` (`1116-1168`). These are in `menu_internal.h:222-246` externs and
    can be wrapped by the bridge (not exported today, `menu_native.h:23-47`).
  - Choice contract: either (a) call the sync helper, then let the native ENUM write
    `active = base + idx` (including `customIndex`) and let `FinishRowEdit` invoke the row onEdit
    (current model), **or** (b) pass the snapshot helpers directly and set the Config field raw at
    the `Custom` index only after `PresetChoiceCapture`. Current native code only does (a)
    without the sync — that is the defect (gap 8).
  - For reset/locks/gating, export bridge wrappers over `RowDefaultValue`, `RowDefaultStr`,
    `ResetRowToDefault`, `RowIsChanged`, `RowMatches` (`menu_settings.cpp:1762-1774,1793-1809,
    1977-1990`, `menu_rows.cpp:582-634`), `RowHardOverride`, `RowInactiveReason`,
    `RowWarnReason` (`menu_settings.cpp:1815-1927`), `RowNeedsRestart` (`menu_rows.cpp:267-283`),
    `ReflectionFieldOverridden` / `ReflectionFieldReset` (`menu_presets.cpp:412-436`), and
    `WaterOverrides` probe (`menu_rows.cpp:344-345`). None are bridged yet
    (`menu_native_bridge.cpp:10-208`).
  - Persistence seam is already correct: `PersistConfigAndExtras` (`menu_native.cpp:547-555`)
    calls `IniPathForSlot` (`debugmenu_ui.cpp:1896-1903`) + `saveConfigTo`
    (`main_config.cpp:2974+`) + `NativeBridge_MenuWriteMissingIniKeys` (`menu_sections.cpp:611-659`).
- **`refreshIni` / `reloadAllInis` / `loadConfigFile`** (`main_config.cpp:440+`, `2949-2970`)
  rebuild config and call `refreshMenu()`; native pages hold row indices, not pointers, and guard
  by key string (`menu_native.cpp:350-361`), but do not rebuild on registry size change.

---

## 5. Counts

- Sections: **28** (2 GENERAL + 26 GRAPHICS); native categories: **7**.
- Rows: **363** total; **318** unique keys; 40 duplicated keys (85 rows, 45 duplicate rows).
- Kinds: BOOL 135, FLOAT 123, ENUM 35, INT 33, MASK 5, BOOL8 4, NOISEQ 1 (live = **336**);
  STATIC 10, NONE 10, STATICB 3, STATICF 3, INIINT 1 (grey/read-only = **27**).
- Native reachable: **356/363 = 98.1%** (7 `Shields` rows unreachable).
- Natively editable: **329/363 = 90.6%** overall (**329/356 = 92.4%** of reachable); read-only
  among reachable = 27; non-editable total = 34 (27 grey + 7 unreachable).
- Menu-local preset rows: 5 rows across 4 `PresetChoice` sets (`radiosityType`, `waterPreset`,
  `ivGradePreset`, `reflectionStyle` x2).
- Missing-feature gaps: **22** listed; top 10: presets pane, per-row reset, search/changed-only,
  INI Keys/All Settings, live diagnostics/Forward+ stats, tooltips/notes/gates, hard-override/
  inactive dimming, preset-choice sync, `Shields` reachability, group/section descriptions/pills.

Fix type: docs | Duration: 16:06-16:07 UTC (2026-12-25) | Files: docs/reports/native-menu-feature-parity.md
