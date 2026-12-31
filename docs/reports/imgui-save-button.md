# ImGui Save button + INI mirror (controlled persistence)

## Root design
- Add one clearly labelled **"Save settings"** ImGui button (renders as `Save settings` / `Saved!` / `FAILED` for 4s feedback). No new windows.
- Click path is a controlled save: backup existing active INI -> `saveConfigTo(activeIni)` (preserves existing CUSTOM-on-divergence semantics via `PresetDivergentField`) -> `MenuWriteMissingIniKeys(activeIni)` -> best-effort mirror to `configs\LA 1992.ini` when that repo copy exists -> bounded `dbglog` receipt.
- Never touches GTA `gta_sa.set`. No game save path. No preset-16 surprise: `saveConfigTo()` already clamps and forces `gamePreset=CUSTOM` only when live config diverges from a named preset; if it still matches, preset id is preserved (unchanged behavior).

## Exact file:line edits
- `src/core/menu_internal.h:213-219` — declared `ImGuiMenu_DrawSaveButton()` and externs used by save path (`asipath`, `currentConfig`, `numConfigs`, `IniPathForSlot`).
- `src/core/menu_settings.cpp:1991-2255` — added controlled save implementation:
  - `MenuCfgSaveState` + `g_menuCfgSave` (UI feedback state)
  - `MenuCfgSave_CountKeys()` (counts `key=value` lines for receipt)
  - `MenuCfgSave_RotateBackups()` / `MenuCfgSave_Backup()` (backup rotation)
  - `MenuCfgSave_Mirror()` (best-effort mirror)
  - `MenuCfgSave_PresetName()` (preset label for receipt)
  - `MenuSaveActiveConfig()` (save+mirror+receipt)
  - `ImGuiMenu_DrawSaveButton()` (ImGui button + tooltip + inline status)
- `src/core/menu_sections.cpp:471-505` (`DrawSectionPane`) — renders `ImGuiMenu_DrawSaveButton()` at top of every settings section pane (always visible in active settings pane; one instance per frame).
- `src/core/menu_sections.cpp:1260-1310` (`ImGuiMenu_DrawActivePane`) — special-cases `System tools` pane to render the controlled Save button + Reload/Apply (replaces old plain save draw), keeping one consistent save path.

Not touched (per scope): `debugmenu_ui.cpp` (read only; was temporarily inspected, net no change), `presets*.cpp`, render files, shaders, INI files, GTA settings.

## Button placement
- Primary: top of the active settings section pane header area (`DrawSectionPane`, `menu_sections.cpp:484`) — visible whenever browsing settings tabs/sections.
- Also: SYSTEM -> System tools pane (`ImGuiMenu_DrawActivePane`, `menu_sections.cpp:1278`) — replaces old plain save control path in the pane view.
- One button rendered at a time (only the active pane draws). Label: **Save settings** (changes to `Save settings  Saved!` / `FAILED` briefly).

## Save / mirror / backup flow
1. Resolve active INI path via `IniPathForSlot(currentConfig, savePath, MAX_PATH)` (`asipath` + `skygfx.ini` or numbered slot).
2. Backup existing INI before overwrite: copy to `<ini>.bak_save_YYYYMMDD_HHMMSS` (local time). Rotate `*.bak_save_*` siblings by lexical timestamp order; keep last ~5 (delete oldest when >4 before adding new).
3. `PfNote("save INI ...")`, then `__try { saved = saveConfigTo(savePath); MenuWriteMissingIniKeys(savePath); } __except { ... }`.
4. `saveConfigTo()` (main_config.cpp:3323) clamps ranges, heals CF gate, preserves CUSTOM-on-divergence (`PresetDivergentField`), and writes INI atomically/merged. It does **not** touch GTA settings.
5. Mirror (best-effort, only if target file already exists; never creates dirs/files): try `configs\LA 1992.ini` (CWD), then `<asipath>configs\LA 1992.ini`, then `C:\Dev\shaisse_hub\skygfx_plus\configs\LA 1992.ini`.
6. Receipt + UI state update.

## Receipt format
- Success: `dbglog("[CfgSave] path=\"%s\" mirror=\"%s\" preset=%s keys=%d", path, mirrorOr"skipped", presetName(id), keyCount)`
- Failure: `dbglog("[CfgSave] save FAILED path=\"%s\" err=\"%s\"", path, err)` and `PfNote("save INI FAILED: ...")`
- `keys` = count of non-comment/non-section lines containing `=` in the saved INI (bounded file scan, once per click).
- Inline UI feedback: button turns green/red and shows `Saved!` / `FAILED` for 4s; status text shows mirror/skipped or error.

## Safety / risks
- **Preset-16 / wrong-preset risk:** avoided by delegating to existing `saveConfigTo()` which already sets `PRESET_CUSTOM` on divergence and keeps preset id when matching. No manual preset write.
- **Game save overwrite risk (noted):** GTA/native game-save paths still exist and are untouched by this feature; this button is additive and only writes the SkyGFX INI (+ optional repo mirror copy). It does not hook or block the game's own save.
- **File locked / write failure:** handled (saveConfigTo bool + SEH guard + error receipt + red FAILED feedback), no crash.
- **Mirror safety:** only copies to an existing target file; no directory creation, no broad delete, no GTA settings. If no mirror target exists (normal in-game install), mirror is reported as `skipped`.
- **Backup rotation:** bounded (max 16 names collected, delete oldest beyond 4, lexical YYYYMMDD_HHMMSS order). Best-effort.
- **Scope note:** `menu_sections.cpp` was edited minimally for button placement because `debugmenu_ui.cpp` is explicitly read-only by task scope and owns the window/footer; change is UI-only and uses the allowed menu_settings/menu_internal save API.

## Validation
- Game process check (before work): `tasklist | findstr /i gta_sa` -> no match (exit 1). Game closed.
- Syntax check (`/Zs`, VS2022 x86, vcxproj-style includes, no shaders):
  - `cmd //c "...\zs_one.bat src\core\menu_settings.cpp"` -> `EXITCODE=0`
  - `cmd //c "...\zs_one.bat src\core\menu_sections.cpp"` -> `EXITCODE=0`
  - Only warning: pre-existing `src\skygfx.h(2)` `_CRT_SECURE_NO_WARNINGS` macro redefinition.
- No `--check-shaders`, no build, no deploy, no INI edits.

Fix type: feature (ImGui Save button + INI mirror) | Duration: ~1 session | Files: src/core/menu_settings.cpp, src/core/menu_sections.cpp, src/core/menu_internal.h, docs/reports/imgui-save-button.md
