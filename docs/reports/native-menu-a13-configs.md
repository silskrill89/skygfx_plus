# Native Menu A13 — Named custom configs + hex/hotkey policy (ch 84)

Date: 2026-12-25 (UTC). Lane: A13. Scope: chapter 84 (+ ch 10/13/16/17/93–96/98).

## Result

Landed and built green. Deployed ASI: **3,035,136 bytes**, mtime **2026-12-25 16:44:02 UTC**.

## What was already satisfied (not re-implemented)

- Persistence path: `IniPathForSlot(currentConfig) -> saveConfigTo -> MenuWriteMissingIniKeys`
  (`PersistConfigAndExtras`) already existed and is reused unchanged.
- Overlay named-configs UI (name input, Save/Load, `RefreshCfgList`) already existed in
  `debugmenu_ui.cpp`; text entry policy = overlay fallback, no new native text widget.
- Tools already had `Save INI`; `Presets`, `Reset defaults`, `Changed only`, `Info`,
  `Diagnostics`, `Search (overlay)`, `Open overlay (full)` untouched.
- Existing receipts (`[NativeMenu] page open`, `open ImGui from native page`,
  `skygfx: loadConfig`), hook sites and menu action-type values untouched.
- 10/More + Back pagination and Y<=430 geometry follow the existing page conventions.

## Implemented

### 1. Shared name validator (ch 84 step 1)
- `src/core/menu_core.h/.cpp`: added `MenuCore_IsValidCfgName()` — the exact rules from
  `debugmenu_ui.cpp:773-784` (non-null, length 1..63 matching `s_cfgNameBuf[64]`, rejects
  `.`/`..`, rejects `\/:*?"<>|`). Added `MenuCore_IsValidCfgName` cap constant
  `MENUCORE_CFG_NAME_BUF = 64`.
- `src/core/debugmenu_ui.cpp`: local `IsValidCfgName` is now a thin forwarder to
  `MenuCore_IsValidCfgName` (call sites and behaviour byte-identical; minimal edit only).

### 2. Bounded config enumeration bridge (ch 84 step 2)
- `src/core/menu_native.h` / `src/core/menu_native_bridge.cpp` new extern "C" accessors:
  - `NativeBridge_CfgListRefresh()` — `FindFirstFileA(<asipath>configs\*.ini)`, skips
    directories, requires `.ini` suffix, strips it, validates each name with
    `MenuCore_IsValidCfgName` (invalid names skipped + one bounded log line
    `[NativeMenu] config skip invalid name`), caps 32 entries in fixed static arrays
    (`char [32][64]`), dedupes, insertion-sorts A–Z (same byte order as overlay
    `std::sort`), SEH-fenced, find handle always closed.
  - `NativeBridge_CfgNameCount()`, `NativeBridge_CfgNameAt(idx)` (bounds-checked).
  - `NativeBridge_CfgNameIsValid(name)` (SEH-fenced validator wrapper).
  - `NativeBridge_CfgLoadNamed(name)` — validates name, builds
    `<asipath>configs\<name>.ini` in a bounded `MAX_PATH` buffer, calls the shared
    `loadConfigFile()` path (`readIniFile` + `refreshIni`), SEH-fenced, null-config safe.
  - `NativeBridge_CfgSaveNamed(name)` — validates name, `CreateDirectoryA(configs)`,
    `saveConfigTo(path)`, `MenuWriteMissingIniKeys(path)`; never `saveConfig()` /
    `CMenuManager::SaveSettings()`. SEH-fenced, null-config safe.

### 3. Native pages (ch 84 steps 3, 4, 7, 8)
- New page types `PT_NAMED` (list) and `PT_NAMED_CONFIRM` (confirm), new item kinds
  appended (no existing enum/action values changed): `IK_OPEN_NAMED`, `IK_NAMED_ROW`,
  `IK_NAMED_NEW`, `IK_NAMED_LOAD`, `IK_NAMED_OVERWRITE`, `IK_RELOAD`.
- Tools & Config adds `Named configs` (and `Reload INI`, see below).
- `Named configs` page: row 0 `New named config...` (opens overlay via
  `config->debugMenuOpen = 1`; name typed in the ImGui field), then existing configs
  paginated 10 per page (9 + `More >` + `Back` when more remain); `(no saved configs)`
  empty state. Pagination keeps <=12 rows, last row Y=430.
- Selecting a config opens the confirm page: `Load config` (press-twice) and
  `Overwrite with current settings` (press-twice), `Name` info row, hint row, `Back`.
  Armed state is drawn read-only (`... [press again]`); window 2 s; cleared on Back/ESC,
  row change, page change, timeout and any non-named accept.
- Actions re-validate the name (shared validator) and re-check the refreshed list
  (Load requires the file still listed) before the second press; overwrite creates the
  dir/file; load rebuilds the page; both pop back to the list with cursor on the row.
- Receipts (bounded, throttled, no per-frame logs):
  `[NativeMenu] config list count=<n>` (page build),
  `[NativeMenu] config load name=<name> ok=<0|1>`,
  `[NativeMenu] config save name=<name> ok=<0|1>` (actions). Existing
  `skygfx: loadConfig` from `loadConfigFile` remains.

### 4. Hex/hotkey policy (ch 84 step 5)
- `MenuCore_RowIsHexKey(key)` = `keySwitch` / `keyReload`.
- `MenuCore_FormatNative`: those rows now display `0x%X` (e.g. `0x1FF`) in every native
  surface (section page, row options `Current`, All Settings). `MenuCore_FormatImGui`
  unchanged (overlay golden strings untouched).
- Native stepping for hex keys = 1 (`ApplySettingEdit` MERK_INT), not step-5; no native
  key capture and no native text field.
- Accept on a hex row opens the overlay precise editor directly
  (`debugMenuOpen = 1`, existing `[NativeMenu] open ImGui from native page` receipt).
- Persistence stays hex via the existing `MenuWriteMissingIniKeys` writer
  (`menu_sections.cpp:841-844`, untouched).

### 5. Save / Reload in Tools (ch 84 step 6)
- `Save INI` unchanged (active slot). Added `Reload INI` (`IK_RELOAD`): SEH-fenced
  `reloadAllInis()` then `RebuildPage()` (page stays open and shows the reloaded values),
  receipt `[NativeMenu] reload ok` (throttled).

## Files changed

- `src/core/menu_core.h` — validator + hex-key declarations, `MENUCORE_CFG_NAME_BUF`.
- `src/core/menu_core.cpp` — `MenuCore_IsValidCfgName`, `MenuCore_RowIsHexKey`,
  hex branch in `MenuCore_FormatNative`.
- `src/core/debugmenu_ui.cpp` — only the `IsValidCfgName` body replaced by a forwarder.
- `src/core/menu_native.h` — A13 bridge declarations.
- `src/core/menu_native_bridge.cpp` — config list/load/save/validate bridge.
- `src/core/menu_native.cpp` — named configs pages/actions/state, hex accept + step 1,
  `Reload INI`.
- `docs/reports/native-menu-a13-configs.md` — this report.
- `build/skygfx.vcxproj` — untouched (no new source files).

## Hardening

- No heap: fixed static/stack buffers only (`char [32][64]`, `g_itemLabels`,
  `s_namedItemNames[12][64]`, `MAX_PATH` paths); bounded `snprintf` + explicit NUL.
- Traversal rejected by the shared validator before any path is built; illegal/overlong
  names never listed.
- SEH fences around filesystem scan, path build, load, save, validator calls, reload.
- Find handle always closed after the SEH block.
- Null config guards on load/save; failure returns 0 and still pops safely.
- No writes in draw (draw only reads confirm state + tick); no D3D/COM/RW resources
  created or referenced; refcounts untouched.
- Existing receipts/hooks/action-type values and `legacyFaithful` untouched; no changes to
  `menu_settings.cpp`, `menu_rows.cpp`, `menu_presets.cpp`, `utilitynoise.cpp`,
  `main_config.cpp`.

## Validation

```
$ date -u
Fri Dec 25 16:41:50 UTC 2026
$ tasklist | grep -i gta_sa || echo "NO_GTA"
NO_GTA
$ MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH
INFO: No tasks are running which match the specified criteria.
$ df -h /e | tail -1
E:              112G  108G  3.4G  98% /e
$ python tools/fast_build.py --fastest   # exit 0
  Compiling 96 shaders with 16 workers...
  0 compiled, 96 up-to-date, 0 failed
  Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,035,136 bytes)
  ASI already deployed (3,035,136 bytes - post-build)
$ stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
3035136 2026-12-25 16:44:02.510464700 +0000
$ grep -a key strings in deployed ASI
[NativeMenu] config list count=
[NativeMenu] config load name=
[NativeMenu] config save name=
Named configs / New named config / Overwrite with current settings /
Press twice within 2 s to confirm / Reload INI / config skip invalid name /
[NativeMenu] reload ok / stage2b installed
```

- Build exit code: **0**; shaders 96 up-to-date / 0 failed; deployed.
- Runtime/in-game tests not run (game was not running; no game launch in this lane).
  Suggested manual check: ADVANCED 27 -> SkyGFX+ -> Tools & Config -> Named configs:
  list matches `configs\*.ini`; Select -> confirm page -> Load (twice) updates values and
  persists the active slot; Overwrite (twice) writes `configs\<name>.ini` with hex
  `keySwitch`/`keyReload`; `New named config...` opens the overlay; traversal names are
  never listed; Advanced -> Hotkeys shows `0x..`; Accept on a hotkey row opens the
  overlay.

## Rollback

Revert the A13 hunks in the six source files (remove Tools `Named configs`/`Reload INI`
items, `PT_NAMED*` pages, A13 bridge functions, hex format branch, and the validator
forwarder move if desired). Named config files and user INIs are untouched by the build;
no INI migration. Validator in core is harmless.

Fix type: native-menu | Duration: 16:41:50–16:44:30 UTC (2026-12-25) | Files: src/core/menu_core.h, src/core/menu_core.cpp, src/core/debugmenu_ui.cpp, src/core/menu_native.h, src/core/menu_native_bridge.cpp, src/core/menu_native.cpp, docs/reports/native-menu-a13-configs.md
