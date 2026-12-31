# UI look ImGui row gate (U4b follow-up)

## Scope
- Edited: `src/core/menu_rows.cpp` only.
- Not touched: `menu_native.cpp`, `debugmenu_ui.cpp`, `menu_settings.cpp`, `menu_core.cpp`, `menu_sections.cpp`, `menu_native_bridge.cpp`, vcxproj, `main_hooks.cpp`.

## Change
- Added file-static helper `RowHiddenByUiSkinGate(const SettingRow&)` (menu_rows.cpp:23-26):
  - Predicate (exact): `config && config->customSkinning == 0 && r.key && strcmp(r.key, "ui_preset") == 0`
  - Null-safe (`config`/`r.key` guarded), no heap, no config writes.
- Gated the main per-section ImGui draw loop `DrawRowsFrom` (used by `DrawRowsForTab`):
  - `anyVisible` scan excludes gated rows (menu_rows.cpp:678) so a group containing only a gated row does not emit a blank header/gap.
  - Draw loop skips gated rows before drawing (menu_rows.cpp:688), so no row/control/spacing is emitted.
- Row remains in registry/counts untouched (no registry/settings changes).

## Row-enumerating loops checked (menu_rows.cpp)
- `DrawRowsFrom` (menu_rows.cpp:640-700): **patched** (only row-enumerating loop in file; scans group for visibility + iterates rows for draw).
- `DrawRowsForTab` (menu_rows.cpp:692-696): thin wrapper over `DrawRowsFrom` (no own enumeration) — covered.
- `grep` confirms no other `rows` iteration / `GetSettingRows` / `ui_preset` / `customSkinning` sites in `menu_rows.cpp` besides the helper and the two checks above.

Noted (out of scope, not edited): `debugmenu_ui.cpp` already had U4 skips for `ui_preset` in `ImGuiTool_DrawModifiedSettings` changed-only list (line ~1179) and reset-section collection (line ~1103) per task context.

## Validation
- `tasklist | grep -i gta_sa` (2026-12-25T18:09:41Z): no `gta_sa` running.
- Build: `python tools/fast_build.py --fastest` (run once; succeeded, exit 0). No out-of-scope errors.
  - MSBuild: `Release|Win32 (incremental)` OK (5.50s).
  - Deploy: `E:\games\gtasa_skygfx_plus\skygfx.asi` (3,073,024 bytes).
- Deployed ASI evidence:
  - bytes: 3073024
  - mtime UTC: 2026-12-25T18:09:50Z
  - sha256: 5f04120bc95bb1303222d9a60691059cfd229f59edd2708d5b79e792792b4ad0
- Source grep (post-edit):
  - `src/core/menu_rows.cpp:23` `RowHiddenByUiSkinGate` definition
  - `src/core/menu_rows.cpp:25` predicate
  - `src/core/menu_rows.cpp:678` anyVisible gate
  - `src/core/menu_rows.cpp:688` draw-loop gate

## Errors
- None (build succeeded; no out-of-scope compile errors observed).
