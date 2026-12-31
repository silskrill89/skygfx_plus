# Native menu U6/U8 — ImGui tab cycling, token polish, preset/skin parity

Lane: Fixer (bounded U6/U8 polish). Date (UTC): 2026-12-26.
Plan inputs: `docs/plans/ui-look-preset-plan.md` (U6 P4, U8 P2), `docs/plans/gta6-look-menu-rearrangement-plan.md`
(Style Spec v1), `docs/reports/menu-parity-audit.md`, `docs/reports/native-menu-execution-report.md`.

## Verdict

**PASS (static/build).** Build green, ASI deployed. All runtime visual / navigation / preset-apply observations remain
**UNVERIFIED** (no game launch or screenshot in this lane).

Write scope obeyed: `src/core/menu_native.cpp`, `src/core/menu_native.h`, `src/core/menu_native_bridge.cpp`,
`src/core/menu_core.h/.cpp`, `src/core/menu_sections.cpp`, `src/core/menu_settings.cpp`, `src/core/menu_rows.cpp`,
`src/core/menu_internal.h`, `src/core/debugmenu_ui.cpp`, `docs/reports/native-menu-u6-u8.md`.
Files actually changed: `debugmenu_ui.cpp`, `menu_internal.h`, `menu_native.cpp`, `menu_sections.cpp`,
`menu_settings.cpp`, this report. No render/vehicle/water/shadow/race files touched.

## U6 — GTA V-style tab cycling (ImGui active strip + input)

- **Active top strip confirmed**: `ImGuiMenu_DrawTabs` (`menu_sections.cpp`) already uses clickable
  `ImGui::Selectable` tabs with active cream text + 3-stop sunset underline; tabs are not read-only. Added hover
  tooltip "Switch tab: Q / E or L1 / R1".
- **`ImGuiMenu_TabCycle(int delta)`** (`menu_sections.cpp`, declared in `menu_internal.h`): bounded wrap-around
  cycling (at most `kImGuiTabCount=7` probes), skips tabs with zero members, restores each tab's last selected
  member (clamped), applies through `ImGuiTab_ApplyMember` so `s_activeSection` / `s_imGuiToolId` / nav / pane stay
  coherent. No change to `s_menuSections[]`, `s_activeSection` semantics or MenuNav.
- **Input wiring** (`debugmenu_ui.cpp`, `ImGuiMenu_PollTabInput`, called once per open menu frame before window
  begin): `Q` = previous tab, `E` = next tab via `ImGui::IsKeyPressed(..., repeat=false)`; L1/R1
  (`XINPUT_GAMEPAD_LEFT_SHOULDER 0x0100` / `RIGHT_SHOULDER 0x0200`) edge-triggered. Blocked while
  `WantTextInput` or any ImGui popup is open; keyboard cycling skips Ctrl/Alt/Super chords.
- **Controller safety**: no link dependency added. XInput resolved dynamically once (`xinput1_4.dll` →
  `xinput1_3.dll` → `xinput9_1_0.dll`, `GetProcAddress("XInputGetState")`); one cached module handle per process;
  `FreeLibrary` when a loaded DLL lacks the symbol; absent XInput degrades to keyboard-only. No per-frame
  heap/log. One-shot receipt `[ImGuiMenu] tabnav qe=1 l1r1=<0|1> wrap=1`.
- **Native unchanged**: native root still renders the 7 `MenuNav` categories (`BuildRootItems`), 8 rows with Back,
  page stack/pagination/action contract untouched. No L1/R1 binding in native input hook.

## U8 — token-completeness / markers / truncation polish (native, both skins)

- **Palette completeness**: added `night`, `duskTop`, `duskBottom` to `UiPalette` (`kPalV` = existing V tokens;
  `kPalSA` populated too). V-only chrome now resolves through the active palette instead of raw `kVi*`:
  backdrop fill/bands/wash (`pal.night/duskTop/duskBottom`, wash `pal.underline[1]` + `pal.rail[2]`),
  eyebrow/bundle (`pal.pink/textSecondary`), crumb text (`pal.textTitle/textSecondary/textDisabled`),
  crumb underline (`pal.underline[0..2]`, previously unreferenced palette field), page title V (`pal.textTitle`)
  and SA (`pal.textTitle/dropColor` = prior classic values). V output remains byte-identical in colour values.
- **`+` hook-glyph safety for rows**: new `Style_SafeDrawnCopy` replaces `+` with ` PLUS` with single-space
  spacing (e.g. `Forward+ cluster lighting` → `Forward PLUS cluster lighting`, `Vanilla+QoL` → `Vanilla PLUS QoL`)
  and is applied to every row label, description, group header and value in `DrawMenuRow` before measurement and
  truncation. Shell title/crumbs already passed through `Style_ShellCopy`. Existing shared strings in
  `menu_settings.cpp`/`menu_sections.cpp` are therefore safe in native without ImGui drift.
- **Marker / truncation fixes**:
  - `Style_TruncateToWidthKeepMarker`: marker-only fallback no longer emits a leading space when the base cannot
    fit; marker stays whole, base shortens with `...`.
  - `[RESTART]` label suffix cap widened from 28 to 52 base chars (buffer-safe `lblBuf[64]`) so measured
    truncation (not a hard chop) controls width before the marker is kept whole.
  - Marker split still uses palette accent colours (`[LOCKED]` pink, `[RESTART]`/`[OFF]` peach, `[GATED]` aqua,
    `[MODIFIED]` lime, `[RO]` secondary, `[ERROR]` coral); armed rows stay on-solid. Desc `[OFF]` marker is
    preserved by label sanitizer and split colouring.
- **Shared wording cleanup** (`menu_sections.cpp`): Vegetation desc drops stale "instancing"; Lighting desc uses
  "Forward Plus" instead of `Forward+`; summary line says "Presets list" instead of removed "Style combo".
- **Stale mod-name copy fixed**: removed drawn `[SkyGfx]` / `SkyGFX INI` wording from `ui_preset`,
  `debugOverlay` and `legacyFaithful` notes (`menu_settings.cpp`); "Style combo/Presets tab" notes now say
  "Presets list". ImGui Presets pane no longer renders "Custom Maxed", the old 7-entry hardcoded style list, or
  the fake "Modern" button (see preset section).
- **New one-shot receipt** (local guard `SR_POLISH`, no shared `dbglog_first` slot):
  `[NativeMenu] style polish palette=1 safe_copy=1 marker_split=1 trunc=1`. Existing receipts/formats unchanged.
  Marker/truncation/selection/title behaviour on SA-classic vs V skin gated by `UiSkin_Pal()` / `UiSkin_IsV()`.

## Preset / skin parity verification (static)

- **Preset table**: `presetNames[14] == "Maximum (Default)"` and `presetConfigs[14].name == "Maximum (Default)"`
  (`presets_table.cpp`); `NUM_PRESETS == 17`; default-on-absent `gamePreset` resolves to the index-14 enum
  identifier in `main_config.cpp` (out of this lane's write scope; identifier not drawn).
- **Native Presets browser**: `BuildPresetListItems` (`menu_native.cpp`) enumerates
  `NativeBridge_PresetCount()`/`NativeBridge_PresetName()` (17 entries, bridge validates `presetNames` and
  index). All 17 names — including `Maximum (Default)` at idx 14 — fit the two-page browser (10 + More + Back;
  7 + Back); current preset gets ` (current)`. Press-twice Accept calls `NativeBridge_PresetApply(idx)` →
  `ApplyPreset` + `resetValues` + `derivePipelineFromPipes`; receipts `[Preset] applied=Maximum (Default)(14) ...`,
  `[NativeMenu] set key=preset value=Maximum (Default)(14)`, then persist (existing contract untouched).
- **ImGui Presets pane**: rewritten in `ImGuiTool_DrawPresets` (`debugmenu_ui.cpp`) to drive a combo from the same
  shared `presetNames[0..NUM_PRESETS-1]` table (all 17, incl. `Maximum (Default)`), shows `Current preset: <name>`
  or `Custom`, applies with `ApplyPreset` + `resetValues` + `derivePipelineFromPipes` (same `[Preset] applied=`
  receipt). Removed stale hardcoded `PS2/Xbox/PC/Custom Maxed/IV/Modern` strings; "Load newest custom config"
  button keeps the previous newest-`configs\*.ini` behaviour with neutral wording.
- **`ui_preset` / `customSkinning` row**: registry row key `ui_preset`, label `UI look`, enum proxy
  `San Andreas (SA)` / `GTA V (V)`; synced from `config->uiPreset` on each `GetSettingRows()` and native
  `NativeBridge_RowSyncChoice`; edit writes canonical `"V"`/`"SA"` via `UiPresetRowEdit` and persists. Hidden when
  `customSkinning == 0` in native page build (`NativeMenu_RowHiddenBySkinKey`) and ImGui main/Modified/Reset/
  INI-keys paths (`RowHiddenByUiSkinGate` + explicit skips); registry/counts unchanged.
- **Drawn-copy audit**: deployed ASI binary grep (case-sensitive literals): `Custom Maxed` 0, `RENDER CONTROL` 0,
  `SkyGFX+` 0, `SKYGFX PLUS` 0, `skygfxplusultramaxdeluxe` 0; `Maximum (Default)` 1. Remaining source mentions of
  `SkyGFX+`/`skygfxplusultramaxdeluxe` are comments or the frozen enum identifier in `skygfx.h`/`main_config.cpp`
  (not drawn, outside write scope). `forwardPlus` labels still contain `+` in the shared registry for ImGui, but
  native draw-path sanitizes every row string.

## Frozen contracts / hardening / leak pass

- Hook sites `0x57BA58` / `0x576FE0` / `0x573680`, slot-4 backup/restore, 12-slot table, action ids
  102/12/5/11/2/20, screen-27 row 7 injection, page stack depth 16, `IniPathForSlot` + `saveConfigTo` +
  `MenuWriteMissingIniKeys`, `legacyFaithful`, receipts: untouched.
- No new heap/allocation in new code; bounded stack buffers, bounded loops, NUL-terminated copies. XInput module
  handle cached once (no per-frame load, freed if symbol missing). SEH fences and CFont snapshot/restore unchanged.
  New receipts are one-shot local guards; no per-frame logging.
- `menu_core.*`, `menu_rows.cpp`, `menu_native_bridge.cpp`, `menu_native.h`: no edits needed.

## Validation

- Game process before build: `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` →
  `INFO: No tasks are running which match the specified criteria.`
- Build command: `python tools/fast_build.py --fastest`
  - Attempt 1: exit 0 (12.34 s) — 96 shaders up-to-date / 0 failed; MSBuild Release|Win32 incremental OK;
    output `E:\games\gtasa_skygfx_plus\skygfx.asi` 2,756,608 bytes; deploy "ASI already deployed".
  - Attempt 2 (after final menu_native edits): exit 0 (4.67 s) — 96/0; MSBuild OK; 2,756,608 bytes; 0 retries,
    0 errors.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,756,608 bytes**, mtime
  **2026-12-26 00:04:02 UTC**, sha256
  `5cf02d9f94bb88d1c278306a0b416b4487934368e72a402227817b5159455584`.
- ASI literal grep (`grep -aoF -c`): `style polish palette=1 safe_copy=1 marker_split=1 trunc=1` = 1;
  `tabnav qe=1 l1r1=%d wrap=1` = 1; `style chrome eyebrow=1 bundle=1 crumbs=3 markers=locked,restart,gated,modified armed=1` = 1;
  `style markers locked=1 restart=1 gated=1 modified=1 ro=1 off=1 error=1 armed=1` = 1;
  `Maximum (Default)` = 1.
- Skipped (not assigned / runtime-owned): in-game boot, screenshots, manual Q/E and L1/R1 navigation, native and
  ImGui preset apply/persist run, ui_preset hide/show toggle run, live log grep.

Fix type: native-menu | Duration: 2026-12-25T23:48:00Z-2026-12-26T00:05:00Z | Files: src/core/debugmenu_ui.cpp, src/core/menu_internal.h, src/core/menu_native.cpp, src/core/menu_sections.cpp, src/core/menu_settings.cpp, docs/reports/native-menu-u6-u8.md
