# Native menu de-brand pass (2026-12-25)

Goal: the native front-end pages must never name the mod. All drawn strings are neutral
vanilla-San-Andreas display-settings wording (Definitive-Edition-style remaster feel).
Internal identifiers, action/skip values, INI keys, receipts and log tags are unchanged.

Scope: `src/core/menu_native.cpp`, `src/core/menu_sections.cpp` (native-visible diagnostic text
only). No file outside the write scope was modified. `menu_native_bridge.cpp/.h`,
`menu_internal.h` had no drawn strings -> untouched.

## Strings before -> after (drawn text only)

### Titles / brand / screen 27
| Where | Before | After |
|---|---|---|
| `kBrandTitle` / `kRootTitle` | `SKYGFX PLUS` | `Graphics` |
| `kAdvSkyLabel` (screen 27 row 7) | `kBrandTitle` (`SKYGFX PLUS`) | `GRAPHICS SETTINGS` |
| `SetCrumbTitle` format | `%s - %s` (`SKYGFX PLUS - <name>`) | `%s > %s` (`Graphics > <name>`) |
| Changed page title | `SKYGFX PLUS - Changed (%d)` | `Graphics > Modified (%d)` |
| `BuildScreenFromItems` `m_szTitleName` | `SKYGFX` | `FEH_DIS` (vanilla Display GXT key) |
| Unknown-tab fallback (Changed / Info) | `SkyGfx` | `General` |
| Category `PostFX` | `PostFX` | `Post-processing` |
| Category `Tools & Config` | `Tools & Config` | `System` (internal id `kToolsCat=7` unchanged) |

### System (Tools) category items + crumbs
| Before | After |
|---|---|
| `Named configs` | `Custom configs` |
| `Reset defaults` | `Reset all settings` |
| `Changed only` | `Modified settings` |
| `Info` | `System info` |
| `Diagnostics` | `System status` |
| `Search (overlay)` | `Search settings` |
| `Save INI` | `Save settings` |
| `Reload INI` | `Reload settings` |
| `Open overlay (full)` (2 places) | `Advanced editor` |
| `Open overlay (presets & config)` | `Open advanced editor` |
| `Open precise editor (overlay)` | `Open advanced editor` |
| `Open overlay (noise preview)` | `Open advanced editor` |
| `New named config...` | `New custom config...` |
| crumbs `Named configs` / `Named config` | `Custom configs` / `Custom config` |
| crumb `Row options` | `Setting options` |
| crumb `Changed` | `Modified` |
| crumb `Effective` | `Current summary` |
| crumb `INI Keys` | `Settings keys` |
| crumb `All Settings` | `All settings` |
| crumb `Noise & preview` | `Noise preview` |

### Page body wording (dev-flavoured rows / messages)
| Before | After |
|---|---|
| `Effective summary` (info + status hubs) | `Current summary` |
| `INI Keys (%d)` / `INI Keys` | `Settings keys (%d)` / `Settings keys` |
| `All Settings (%d)` / `All Settings` | `All settings (%d)` / `All settings` |
| `config unavailable` | `Settings unavailable` |
| `Row unavailable (settings changed)` | `Setting unavailable (settings changed)` |
| `No parser default for this key` | `No default value for this setting` |
| Row-options info label `Key` | `Setting` |
| status token `changed` | `modified` |
| `Building pipe` / `Vehicle pipe` (preset details) | `Buildings` / `Vehicles` |
| `Overwrites pipes, filter and effect switches` | `Overwrites graphics mode and effect switches` |
| `Reset %d changed row%s` | `Reset %d modified setting%s` |
| `Reset %d changed rows in %.30s?` | `Reset %d modified settings in %.30s?` |
| `Nothing to reset - all %.30s rows at defaults` | `Nothing to reset - all %.30s settings at defaults` |
| `Nothing to reset - every row is at its default.` | `Nothing to reset - every setting is at its default.` |
| `Nothing changed from parser defaults` | `No settings modified from defaults` |
| `Rows with no default count as changed` | `Settings without a default count as modified` |
| `Subsystem state` | `Component status` |
| `Forward+ stats` | `Lighting stats` |
| `Profiler` (status hub item) | `Performance` |
| `Noise & preview` | `Noise preview` |
| `Noise tile: %dx%d (%s)` | `Noise pattern: %dx%d (%s)` |
| resident `resident` / `MISSING` | `ready` / `not ready` |
| `Quality: q=%d res=%dpx` | `Quality: level %d, %dpx` |
| `Preview: overlay-only (no native image)` | `Preview available in advanced editor` |
| `Forward+ stats unavailable` | `Lighting stats unavailable` |
| `Profiler data unavailable` | `Performance data unavailable` |
| diag crumbs `Diag Effective/Subsystem/Forward+/Profiler` | `Current summary` / `Component status` / `Lighting stats` / `Performance` |
| `Forward+ is OFF (forwardPlusEnable=0)` (native visible) | `Lighting is off` |
| `Enable it in Lighting to collect stats` | `Enable Lighting to collect statistics` |
| `INI: <path>` (native visible, leaked `skygfx.ini`) | `Profile: slot <n>` |

## Receipts / logs
- All `[NativeMenu] ...` receipt tags/format strings are byte-identical, including `BuildCrumbs`
  segments (log-only; not drawn).
- One allowed receipt value changed: `[NativeMenu] art pass ... title_glyph=plus_fallback` ->
  `title_glyph=none` (no brand title / no plus glyph is drawn any more). Tag unchanged.
- `title=FEH_DIS` slot-4 backup/restore receipts unchanged.

## Survivors (not drawn by the native menu)
- `src/core/debugmenu_ui.cpp:1081` `ImGui::Checkbox("Changed only", ...)` — the ImGui overlay
  checkbox, frozen file / different UI, out of write scope. Report only.
- INI section name `"SkyGfx"` (`menu_sections.cpp:832-863` `WritePrivateProfileStringA`) — file
  format, not drawn.
- Comments / identifiers (`kActRow`, `Docs`, `error` logs, `skygfx_dbg.log`) — internal.
- ImGui pane descriptions (`DrawSectionPane` etc.) are not part of the native draw path.

## Hardening
String-literal-only edits; no new buffers, heap, writes-in-draw, hooks or control flow.
Replaced `IniPathForSlot` path format with slot number -> removed a stack variable, no new API.

## Validation
- `tasklist | grep -i gta_sa` -> not running (empty).
- `df -h /e` -> 112G size, 3.4G avail (97% used) > 500 MB.
- `python tools/fast_build.py --fastest` -> exit 0; Shaders `0 compiled, 96 up-to-date, 0 failed`;
  MSBuild 8.74s; deployed `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,045,888 bytes,
  mtime 2026-12-25 17:28:26 UTC.
- Deployed ASI byte search: `SKYGFX PLUS` 0, `SKYGFX+ - ` 0, `Tools & Config` 0,
  `Search (overlay)` 0, `Open overlay (full)` 0, `Open precise editor` 0;
  `GRAPHICS SETTINGS` 1, `Reset all settings` 1, `Modified settings` 1, `System info` 1,
  `System status` 1, `Advanced editor` 1, `title_glyph=none` 1.
  (`Changed only` 1 hit = ImGui overlay checkbox in frozen `debugmenu_ui.cpp`.)

Fix type: native-menu | Duration: 17:26:55-17:28:41 UTC (2026-12-25) | Files: src/core/menu_native.cpp, src/core/menu_sections.cpp, docs/reports/native-menu-debrand.md
