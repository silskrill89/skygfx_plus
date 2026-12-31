# ImGui overlay — GTA VI 7-tab alignment report

Status: implemented + built/deployed. Lane: fixer. Snapshot: 2026-12-25 UTC.
Scope: `src/core/debugmenu_ui.cpp`, `src/core/menu_sections.cpp` (view-level helpers),
`src/core/menu_internal.h` (declarations only), this report.
Frozen items untouched: `src/core/menu_native.cpp/.h`, `menu_native_bridge.cpp`, `menu_core.*`,
`menu_settings.cpp`, `menu_rows.cpp`, `menu_presets.cpp`, `presets*`, `s_menuSections[]` order/contents,
registry rows/keys/defaults/presets, native hooks/action ids/slot-4/page model, persistence semantics.
No new images, fonts, textures or heap in the new view-map/tool-pane code.

## Final ImGui tab map vs native plan map

The native plan (`docs/plans/gta6-look-menu-rearrangement-plan.md:57-81`) keeps 8 categories live in v1
and lists the 7-tab map as the deferred target. Per the Orchestrator follow-up, the **ImGui overlay now
uses that 7-tab IA directly** while the native side stays on its frozen v1 page model. Section
membership and order are identical to the plan's 7-tab list; tool panes are appended under SYSTEM.

| Tab | ImGui members (in order) | Native plan 7-tab list | Match |
|---|---|---|---|
| DISPLAY | Main, SMAA, SSAO, DOF, Bloom, Motion blur, Tonemap, Film grain, Colour filter | Main, SMAA, SSAO, DOF, Bloom, Motion blur, Tonemap, Film grain, Colour filter | exact |
| GRAPHICS | God rays, Sun shafts, Height fog, Radiosity, Pipe chain, VCS trails, GTA IV | God rays, Sun shafts, Height fog, Radiosity, Pipe chain, VCS trails, GTA IV | exact |
| LIGHTING | Lighting, Lighting & Sky, Shadows | Lighting, Lighting & Sky, Shadows | exact |
| WORLD | Water, Clouds, Buildings, Vegetation | Water, Clouds, Buildings, Vegetation | exact |
| VEHICLES | Vehicle | Vehicle | exact |
| CHARACTERS | Peds, SSS | Peds, SSS | exact |
| SYSTEM | General, Advanced, Shields, Presets, Custom configs, Reset defaults, Modified settings, Info, Diagnostics, System tools | General, Advanced, Shields, System tools | sections exact; ImGui-only tool panes appended logically |

Native live v1 (unchanged): root `Graphics` + 8 categories (`Main`, `General`, `Post-processing`,
`Water & World`, `Vehicle & Peds`, `Lighting & Shadows`, `Advanced`, `System`) on `kCats` /
`s_menuSections[]`. ImGui no longer groups by `MenuCategory`; the view-level map lives in
`menu_sections.cpp:191-261` (`kTabMembers*`, `kImGuiTabMap`, `kImGuiTools`). Selection state
(`s_imGuiTab`, per-tab member memory, active tool id) keeps `s_activeSection` as a valid
`s_menuSections` index at all times. `ImGuiMenu_DrawTabs()` (`menu_sections.cpp:1244`) draws the
interactive 7-tab strip; `DrawSectionNav()` (`menu_sections.cpp:524`) lists the active tab's members;
`ImGuiMenu_DrawActivePane()` (`menu_sections.cpp:1292`) dispatches section panes or tool panes.

## Tool panes (mapped under SYSTEM)

| Tool pane | Source (moved from) | Body location | Controls preserved |
|---|---|---|---|
| Presets | Main pane collapsing header "Presets (backported)" | `debugmenu_ui.cpp:937` | Preset combo (same `ApplyPreset` path, `PRESET_*` values), PS2/Xbox/PC/IV/Modern buttons, Custom Maxed (newest `configs\*.ini`), `resetValues()` |
| Custom configs | root bottom named-config row | `debugmenu_ui.cpp:995` | Active profile readout, `configs\*.ini` list, `<new config...>`, name input, Save (`saveConfigTo` + `MenuWriteMissingIniKeys`), Load (`loadConfigFile`) |
| Reset defaults | root "Reset section..." + modal | `debugmenu_ui.cpp:1064` | Section selector (all 29 sections), confirm modal, `ResetRowToDefault` per changed row |
| Modified settings | root search box + Clear filter + Changed only checkbox | `debugmenu_ui.cpp:1144` | Search input, Clear filter, Changed only checkbox (filters every tab), grouped list of changed rows deduped by key |
| Info | Advanced pane collapsing headers | `menu_sections.cpp:1229` | All settings (`GetCoverageRows`) + INI keys (`GetReferenceTab`) |
| Diagnostics | All Settings live diagnostics | `menu_sections.cpp:1238` | Live diagnostics + Effective summary (`DrawLiveDiagnostics` → `DrawEffectiveSummary`) |
| System tools | root Save INI / Reload INI / Apply to engine row | `debugmenu_ui.cpp:1209` | Save settings (`IniPathForSlot` → `saveConfigTo` → `MenuWriteMissingIniKeys`), Reload settings (`reloadAllInis`), Apply to engine (`resetValues`) |

The root bottom action rows and top search row were removed; every control remains reachable from
SYSTEM. `DrawMainPane` (`debugmenu_ui.cpp:922`) is now only the Main switchboard rows.

## Naming / copy consistency (debrand)

- Window title: `SkyGFX` → `Graphics` (`debugmenu_ui.cpp:1333`, was line 1323).
- Root banner: `SKYGFX  //  RENDER CONTROL` → `GRAPHICS` (`debugmenu_ui.cpp:1338`-area; `DrawGlassHeader("GRAPHICS", ...)`).
- Pane headings neutralised: `Switchboard` → `Main`; `Lighting  //  Forward+ clusters` → `Lighting`;
  `All Settings  //  coverage inventory` → `All settings`; `INI Keys  //  full inventory` → `INI keys`.
- Legacy external debug-menu category labels in `installMenu` (`DebugMenuAddVar("SkyGFX"...`)
  neutralised to `Graphics` / `Graphics|Misc` / `Graphics|Advanced` / `Graphics|ScreenFX` /
  `Graphics|SSAO` / `Graphics|SMAA` (`debugmenu_ui.cpp:220-326`). INI section names (`"SkyGfx"`),
  filenames (`skygfx.ini`, `skygfx_imgui.ini`) and log tags were left unchanged (not drawn copy).
- Tool pane titles/descriptions use the native vocabulary (`Presets`, `Custom configs`,
  `Reset defaults`, `Modified settings`, `Info`, `Diagnostics`, `System tools`) and `s_menuSections[].desc`
  is reused for nav tooltips and generic pane descriptions.

Out-of-scope survivors (reported, not edited):
- `src/core/menu_settings.cpp:1898` `RowSection()` returns `"SkyGfx"`, shown in the row tooltip as `INI key: [SkyGfx] ...` (`menu_rows.cpp:208`).
- `src/core/menu_settings.cpp:531,1207` notes mention SkyGFX / `[SkyGfx]` (tooltips/notes).
- `src/core/menu_rows.cpp:347,379` still draw lowercase `[lock]` markers (not `[LOCKED]`) and `DrawSettingRow` does not draw a `[MODIFIED]` badge.
- `src/core/debugmenu_ui.cpp:334-344` still contain `"SkyGFX"` inside a commented-out `/* ... */` block (not compiled/drawn).
- Diagnostics shows the runtime INI path (filename `skygfx*.ini`) via `CurrentIniPathString()` — runtime filename, not copy.

## Visual theme (Style Spec v1 `vi-*`)

Applied in `debugmenu_ui.cpp` (`g_dmPalette`, `g_dmMetrics`, `DebugMenu_ApplyTheme`, `DrawGlassHeader`,
`DrawAccentSeparator`, `DrawStatusBadge`/`BadgeText`/`BadgeColor`). No images or fonts added.

| Element | Applied token/value |
|---|---|
| Window bg / panels / popup | `vi-panel` `#141326` 0.97 / 0.88 / 0.98 over `vi-night` `#0D0C1A` |
| Raised/buttons/frame | `vi-dusk-top` `#1F1F38`; hover/active cream 8–24% |
| Borders / separators | lavender `#CCC2F5` 0.22 / 0.14 |
| Text | body lavender `#CCC2F5`; titles/headers/selected cream `#FFF9CB`; secondary lavender 0.72; disabled `#55516E` |
| Selected row / header / active tab | cream `rgba(255,249,203,0.16)` |
| Active tab underline | 2 px, 3 sunset segments (`#FFB2C6`, `#FF8C70`, `#FF914D`) at `menu_sections.cpp:1244` |
| Header left rail | 3 px 1-px bands (`#FFB2C6`, `#FF8C70`, `#FF914D`) |
| Accent / slider / check | tangerine `#FF885F`, amber `#FFA948`; check mark cream |
| State markers | `[LOCKED]` pink `#FFB2C6`, `[GATED]` aqua `#B8F0EA`, `[RESTART]` peach `#FFD4A8`, `[NEW]` lavender, `[OK]` lime `#E6FFA3`, `[WARN]` peach, `[ERROR]` coral `#FF8C70` |
| Rounding / spacing | 4 px window/child, 3 px frame/grab/tab/header; 6 px item spacing, 12×10 window padding, 8×4 frame padding; 1 px borders; 12 px scrollbar |

Readability trade-off (see Acceptance): secondary/description `TextDisabled` uses lavender 0.72 (spec
`vi-text-secondary`) instead of the 0.34 disabled value, so descriptions/tooltips stay readable; disabled
rows remain clearly dimmer than body text. No sunset ramp is used in body text/values/markers. Window
size now fits the active display: 1480×880 on 1080p, clamped to display−16 on 640×448 with a 1120×680
minimum only when the display allows; nav width adapts (`min(256, 30% avail)` at narrow widths) so the
detail pane stays usable at 640×448.

## Edit + save round-trip verification (read-only audit, no break found)

| Flow | Implementation lines | Status |
|---|---|---|
| Save settings (active slot) | `debugmenu_ui.cpp:1215-1226` → `IniPathForSlot(currentConfig, ...)` → `saveConfigTo(savePath)` → `MenuWriteMissingIniKeys(savePath)`; `saved` failure noted via `PfNote` | intact |
| Slot → INI filename | `debugmenu_ui.cpp:2001-2008` `IniPathForSlot`: `numConfigs==0` → `skygfx.ini`, else `skygfx{slot+1}.ini` | intact |
| SaveConfigTo | `src/core/main_config.cpp:2974` (unchanged) | intact |
| Menu-only INI keys | `menu_sections.cpp:1058` `MenuWriteMissingIniKeys` (unchanged; writes waterFresnelSplit, cloud fixes, keys, startup flags, diagLevel, debugOverlay) | intact |
| Custom config Save | `debugmenu_ui.cpp:1018-1047`: validates name, creates `configs`, `saveConfigTo(configs\<name>.ini)`, `MenuWriteMissingIniKeys(cfgPath)`, refreshes list | intact |
| Custom config Load | `debugmenu_ui.cpp:1051-1058`: `loadConfigFile(configs\<name>.ini)` | intact |
| Preset apply / save | `debugmenu_ui.cpp:937-992`: same `ApplyPreset` + `resetValues()` path; Custom Maxed loads newest `configs\*.ini` (`LoadNewestCustomConfig`, `debugmenu_ui.cpp:789`); persisted via Save settings | intact |
| Reset defaults | `debugmenu_ui.cpp:1064-1142`: section selector + confirm modal + `ResetRowToDefault`; user saves with Save settings (same as previous ImGui behaviour; per-row right-click reset unchanged) | intact |
| Modified / search | `debugmenu_ui.cpp:1144-1207`: reuses `s_settingFilter`/`s_filterChanged`/`RowMatches`/`RowIsChanged`; edits go through `DrawSettingRow` → `FinishRowEdit` → `resetValues()` | intact |

No persistence semantics were changed; the only moved code is the UI placement of the existing
controls. `configs\*.ini` Save/Load and Save settings use the unchanged `saveConfigTo`/`loadConfigFile`/
`MenuWriteMissingIniKeys`/`IniPathForSlot` contract, so in-game edits + saved custom settings run on
vanilla.

## Coverage audit (static)

| Tab | Sections | Tool panes | Total nav entries |
|---|---:|---:|---:|
| DISPLAY | 9 | 0 | 9 |
| GRAPHICS | 7 | 0 | 7 |
| LIGHTING | 3 | 0 | 3 |
| WORLD | 4 | 0 | 4 |
| VEHICLES | 1 | 0 | 1 |
| CHARACTERS | 2 | 0 | 2 |
| SYSTEM | 3 | 7 | 10 |
| **Total** | **29/29** | **7/7** | **36** |

- Parsed `s_menuSections[]` ids (29) against the tab map: missing = 0, duplicated = 0, unknown = 0.
- All 7 tool pane ids resolve to a body in `kImGuiTools[]`; both the tab map and tool table are bounded
  (`kImGuiTabMaxMembers = 16`, loops check `NULL`/count, `ImGuiMenu_FindSection` checks `kSectionCount`,
  `ImGuiTool_Find` checks `kImGuiToolCount`).
- Registry untouched: `menu_settings.cpp`/`menu_rows.cpp` not edited; row registry remains 361 rows /
  316 unique keys. Every section pane renders its rows via `DrawRowsForTab(s.id)` (or custom body:
  Main/Lighting/Advanced), and the Info pane exposes the full `GetCoverageRows()` + deduped INI Keys
  inventory. No row/key removed or duplicated.
- All tool panes reachable from SYSTEM; no dead-end pane; every tab is a top-level button and the nav
  list is always visible next to the detail pane (way back via any tab / nav entry).

## Hardening pass

- Static table loops bounds-checked; state clamped every draw (`s_imGuiTab`, `s_imGuiTabSel`,
  `s_activeSection`, member count/index); `NULL` guards on tab names/members/section ids/tool ids.
- New tool panes guard `!config` (`Settings unavailable`) before touching config.
- No heap added in view map/tool pane code: fixed `seen[512]` / `targets[512]` arrays, fixed char
  buffers (`snprintf`/`strncpy` bounded); existing `GetSettingRows()` vector reused.
- SEH fence around `LoadNewestCustomConfig()` in Presets (`__try/__except`, throttled failure log).
- `DrawGlassHeader` null label guard; no engine state touched outside existing `ApplyPreset`/`resetValues`/
  `reloadAllInis`/`saveConfigTo`/`loadConfigFile` paths.
- One-shot receipt uses `dbglog_first("ImGuiMenu_style_once")`; verified hash slot **24** is free
  (64-slot table, existing literals occupy 58 slots: free = 0,13,24,27,55,59). Bounded throttled failure
  receipts: `imgui_tab_unknown`, `imgui_nav_missing`, `preset_custom_load` (no new one-shot slots).
- Expected receipt line: `[ImGuiMenu] style spec=style-v1 tabs=7 sections=29 rows=361 debrand=1`
  (tabs/sections/rows computed at runtime; `rows=361` from `GetSettingRows().size()`).

## Acceptance (user friendliness first)

Per the follow-up, clarity and ease-of-use were the top criterion; where visual flair competed with
readability, readability won. Plain-language labels and tooltips (Preset, Section, Save settings, Reload
settings, Reset defaults, Modified settings, System tools; "turn it on in Main", "right-click its
control" hints), obvious hierarchy (7 tabs → section/tool list → rows, with ON/OFF pills and uppercase
bracketed state markers matching native), same persistence contract as native, and no hidden/dead-end
panes. The active tab uses an underline (not a flashing or decorative animation), panels use flat
translucent surfaces, and no decorative imagery/icons were added.

## Validation

- `tasklist | grep -i gta_sa` → no output, exit 1 (game not running; no wait needed).
- `df -h /e` → 112G size, 3.4G available (>500 MB requirement met).
- `python tools/fast_build.py --fastest` → exit 0. Shaders: `0 compiled, 96 up-to-date, 0 failed`
  (~0.29s). MSBuild: `Release|Win32 (incremental)` → `Output: E:\games\gtasa_skygfx_plus\skygfx.asi
  (3,056,128 bytes)`; Deploy: `ASI already deployed (3,056,128 bytes - post-build)`. Build Summary 4.79s.
  (Earlier build in the same session at 17:41:37Z also exited 0 with 96 up-to-date; a second build at
  17:42:24Z picked up the final wording edit. No transient lock/retry was needed.)
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi`, bytes **3,056,128**, mtime
  **2026-12-25 17:42:24.497971300 +0000**, sha256
  **928a30a8c24b069743aca976399cc848169af00948148585c8d2152e9cfcac7d**.
- Grep deployed ASI: `[ImGuiMenu] style spec=style-v1 tabs=%d sections=%d rows=%d debrand=1` found
  (1 match); `stage2b installed` found (1 match).
- Skipped: in-game runtime run / screenshot / live receipt emission (game not running; static +
  build/deploy validation only, per bounded validation scope). No runtime claim is made.

Fix type: native-menu | Duration: 2026-12-25T17:38:52Z-2026-12-25T17:43:12Z | Files: src/core/debugmenu_ui.cpp, src/core/menu_sections.cpp, src/core/menu_internal.h, docs/reports/imgui-menu-gta6-align.md
