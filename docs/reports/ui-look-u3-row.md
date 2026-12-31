# UI Look U3 Row (Lane U3 / P1-boot)

## Summary
- Added `ui_preset` enum row in Main > Effects (near top) bound to a file-static-style proxy `s_uiPresetIndex` (external linkage for bridge sync).
- Added `UiPresetSyncFromConfig()` helper to sync proxy from `config->uiPreset` (`"V"`/`"v"` => 1, else 0 = SA).
- Added `UiPresetRowEdit()` onEdit: clamps index 0..1, writes canonical bounded `config->uiPreset` (`"V"`/`"SA"`), emits bounded receipt `[UISkin] applied customSkinning=%d ui_preset="%s"` via `dbglog_throttle("UISkin.apply")`. No `saveConfigTo` in onEdit (matches sibling pattern). No `UiSkin_ApplyFromConfig()` call (symbol not present in tree; U2/U5 may add later).
- Added sync in `GetSettingRows()` (refreshes proxy from config on row access; helps ImGui path without touching out-of-scope `menu_rows.cpp`).
- Added `ui_preset` handling in `NativeBridge_RowSyncChoice()`: calls `UiPresetSyncFromConfig()` and returns `(s_uiPresetIndex != 0) ? 1 : 0` as requested. `NativeBridge_RowFormatNative()` unchanged (generic enum formatting already shows name).
- Added `{"ui_preset", 0.0f}` to `menu_core.cpp` `kKeyDefaults` (reset default = 0/SA). No duplicate found.
- Added UI look line to `MenuBuildEffectiveSummary()` in `menu_sections.cpp` (null-config safe): `UI look: GTA V (V) (customSkinning=1, ui_preset="V")` / SA equivalent.
- Did NOT implement visibility hiding (U4/U5). Did NOT change existing row order. Did NOT touch `menu_native.cpp`, `debugmenu_ui.cpp`, `skygfx.h`, `main_config.cpp`.

## Files changed
- `src/core/menu_settings.cpp` — proxy + sync helper + onEdit + row + GetSettingRows sync
- `src/core/menu_core.cpp` — key default `ui_preset -> 0.0f`
- `src/core/menu_sections.cpp` — effective summary line
- `src/core/menu_native_bridge.cpp` — externs + RowSyncChoice `ui_preset` dispatch
- `docs/reports/ui-look-u3-row.md` — this report

## Validation
- `tasklist | grep -i gta_sa`: no gta_sa running.
- Build: `python tools/fast_build.py --fastest` (1 run, succeeded). MSBuild Release|Win32 incremental completed; no `menu_native.cpp` V5 errors encountered. All 4 touched TUs compiled as part of build.
- Deploy: `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,072,512 bytes, LastWriteTime 2026-12-25 18:07:00 (local).
- Source grep confirms `ui_preset` / `UiPresetSyncFromConfig` / `s_uiPresetIndex` present in all 4 touched source files.

## Notes / risks
- `menu_rows.cpp` ImGui SyncChoice block is out of scope (owned elsewhere); `GetSettingRows()` sync mitigates stale proxy on ImGui draw. Native side covered by bridge RowSyncChoice.
- `NativeBridge_RowSyncChoice` returns custom flag (0/1) for `ui_preset` per spec; existing callers expect 1=handled for other keys — V5 owner should confirm contract in `menu_native.cpp`.
- No heap, bounded NUL-terminated copies, SEH-guarded bridge path.
