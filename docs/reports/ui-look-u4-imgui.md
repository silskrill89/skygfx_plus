# UI Look U4 — ImGui side (Lane P1-boot)

## Scope / files touched
- `src/core/debugmenu_ui.cpp`
- `docs/reports/ui-look-u4-imgui.md` (this report)

Out of scope (not touched): `menu_native.cpp` (V5 lane), `menu_settings.cpp/menu_core.cpp/menu_sections.cpp/menu_native_bridge.cpp` (U3), `skygfx.h/main_config.cpp` (done), `menu_rows.cpp` (see gate note).

## What changed

### 1) `ui_preset` visibility gate (plan §2.2) — partial (scope-limited)
- Added skip in the two ImGui row loops owned by `debugmenu_ui.cpp`:
  - `ImGuiTool_DrawModifiedSettings()` filtered row loop: skips key `"ui_preset"` when `config && config->customSkinning == 0`.
  - Reset-section target collection loop: same guard (prevents reset acting on hidden row).
- Behavior: row remains in registry (not added/removed here); no render, no gap, no crash on missing/filtered row.
- **Scope blocker (honest):** the main per-section settings row draw loop is `DrawRowsForTab/DrawRowsFrom` in `src/core/menu_rows.cpp` (and called from `menu_sections.cpp`), which is outside this lane's write scope. The same one-line guard must be mirrored there by the owning lane so the gate applies to the main settings panes (not only Modified/Reset lists):
  - `if(config && config->customSkinning == 0 && r.key && strcmp(r.key, "ui_preset") == 0) continue;` before `RowMatches`/draw in `menu_rows.cpp`.

### 2) Palette selector `UiTheme_Apply(const Config* cfg)`
- Added file-static `static void UiTheme_Apply(const Config *cfg)` (SEH-safe, no heap).
- `useV = (cfg && cfg->uiPreset[0] == 'V' && cfg->uiPreset[1] == '\0')`.
- `V` preset: existing vi-* Style Spec v1 palette (exact prior constant values preserved: night/duskTop/panel/lav/cream, same alphas/slots).
- `SA` (default/otherwise): San Andreas classic palette using requested SA colors — title/selected cream-blue `(172,203,241)`, normal text muted `(74,90,107)` as disabled/secondary, disabled-dark anchor `(14,30,47)` palette intent, background dark navy `(19,25,32)` / panel near-black; primary text kept readable `(190,210,230)` on dark navy for 1080p/640x448 contrast.
- `DebugMenu_ApplyTheme()` now delegates to `UiTheme_Apply(config)` (keeps existing header declaration/call sites).
- Applied each frame in `DrawUnifiedDebugMenu` (cheap assignments) so preset changes take effect live; init path still applies once via `EnsureImGuiInit`.

### 3) Style receipt extended (grep-stable prefix preserved)
- Existing one-shot receipt (same key `ImGuiMenu_style_once`, no new slot) extended to:
  - `[ImGuiMenu] style spec=style-v1 tabs=%d sections=%d rows=%d debrand=1 ui_preset=%s customSkinning=%d`
- Added change-only throttled line (emits only on preset/skinning change, throttled via `dbglog_throttle("ImGuiMenu_skin")`):
  - `[ImGuiMenu] skin ui_preset=%s customSkinning=%d`

### 4) Hardening / leak pass
- Bounded copies (`strncpy` + NUL) for preset tracking; no heap; no config writes; null-safe config access; static state only.

## Validation
- `tasklist | grep -i gta_sa`: no gta_sa running.
- Build: `python tools/fast_build.py --fastest` (1 attempt) — **succeeded**.
  - Shaders: 0 compiled, 96 up-to-date, 0 failed.
  - MSBuild Release|Win32 incremental: success, no errors reported (this TU compiled clean; no out-of-scope `menu_native.cpp` errors observed in this run).
  - Deploy: `E:\games\gtasa_skygfx_plus\skygfx.asi` (3,073,024 bytes, post-build deployed).
- ASI: `3,073,024 bytes`, mtime `2026-12-25 18:07:20 UTC`.

## Notes / risks
- Main-row visibility gate needs the one-line mirror in `menu_rows.cpp` (out of scope) to be complete for the section panes.
- Palette applies globally to ImGui style colors each frame (intentional, cheap); no layout metric changes beyond existing metrics.

Fix type: native-menu
Duration: 2026-12-25 18:06:00 UTC - 2026-12-25 18:08:10 UTC
Files: src/core/debugmenu_ui.cpp, docs/reports/ui-look-u4-imgui.md
