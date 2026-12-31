# UI Look U5 — native skin selector (P1-boot)

Status: code landed in `src/core/menu_native.cpp` (single-writer lane). Build green, ASI deployed. No runtime screenshot (visual acceptance is a boot test / V6/V11). Snapshot: 2026-12-25 UTC.

## Scope (obeyed)
- Edited: `src/core/menu_native.cpp` only (+ this report).
- Did not touch `menu_settings.cpp`, `menu_core.*`, `menu_sections.cpp`, `menu_rows.cpp`, `menu_native_bridge.*`, `debugmenu_ui.cpp`, `main_config.cpp`, `skygfx.h`, resources/build scripts, or registry rows.

## What landed

1. **Skin selector (runtime palette, no heap/static POD)**
   - `UiSkin_IsV()` = `config && (uiPreset[0]=='V' || 'v') && uiPreset[1]=='\0'`; default false (SA). Honours `config->uiPreset` at boot regardless of `customSkinning` (row-visibility gate is separate).
   - `UiPalette` token table + two const instances: `kPalV` (byte-identical to current Style Spec v1 vi-* values) and `kPalSA` (classic San Andreas pre-V1 baseline palette).
   - `UiSkin_Pal()` selects at draw time (null-safe default => SA).

2. **SA-classic palette (derived from pre-V1 baseline `menu-family-pre-v1-2026-12-25.tar.gz` + existing vanilla colours)**
   - title/selected text: `172,203,241` (`kColTitle` / SA light blue)
   - body/normal text: `74,90,107` (`kColTextNormal`)
   - disabled text: `14,30,47` (`kColTextDisabled`)
   - drop: black (`0,0,0`)
   - selection bar: subtle navy `rgba(10,14,22,0.55)` (`10,14,22,140`) to keep 12-slot selection visible without the VI cream bar
   - rail: SA light blue `172,203,241` (3 px, geometry unchanged)
   - armed/confirm solid: SA light blue `172,203,241` with black on-solid text
   - divider: subtle SA grey (SA mode skips footer-divider draw; geometry unchanged)
   - markers keep existing accent colours (readable on SA background).

3. **SA-classic look (pre-V1 behaviour) vs V look (unchanged)**
   - SA: plain pre-V1 title only (`FONT_GOTHIC`, `kTitleScaleX/Y`, `kColTitle`, black drop) — no VI eyebrow/bundle/crumb strip/underline/footer divider (gate in `Style_DrawShellChrome` / `Style_DrawDivider`). Geometry/12-slot row grid unchanged.
   - SA: selected page rows also show the vanilla sprite-0 arrow (pre-V1 feel) in addition to the subtle bar; V keeps V5/V2 behaviour (bar only on page rows, arrow only on screen-27 ADV row).
   - V: all Style Spec v1 vi-* draws/colours remain byte-identical (kPalV mirrors existing kVi* constants); `Style_DrawSelectionBar`/`Style_DrawDivider`/`Style_MarkerColor`/`DrawMenuRow`/`Style_ApplyType` read palette but resolve to identical values on V.

4. **Row visibility gate (native page build, section PT_SECTION)**
   - `NativeMenu_RowHiddenBySkinKey("ui_preset")` hides row only when `!(config && config->customSkinning != 0)` (default hidden). Applied in both section-build passes (group/entry counting + item emission), same layer as tab/group/desc/skip logic.
   - Hidden row is not synced/counted/emitted; pagination (`CountSectionPages(totalEntries)`) recomputes over visible entries. Cursor cannot land on it (not in `g_items`). A section whose only visible setting row is hidden falls back to the existing "Advanced editor" + Back empty-state path (`total==0`) — no crash/empty-page.
   - Registry rows untouched (no menu_sections/menu_settings changes).

5. **Receipts (change-only / throttled; no per-frame spam)**
   - `[NativeMenu] skin ui_preset=%s customSkinning=%d` emitted change-only via `dbglog_throttle("NativeMenu.skin")` (safe key) from draw/page-open path; `NativeMenu_SkinReceiptMaybe()` static state only (no heap).
   - Root page-open receipt (`NativeMenu.page`) appended `ui_preset=%s`.
   - Existing `style chrome ...` / `style markers ...` one-shot receipts unchanged.

## Hardening / invariants
- No heap, no new allocs; bounded stack/static buffers only.
- No clock/state writes in draw; no Config/INI writes; no sprite/background writes.
- SEH fences / CFont snapshot-restore unchanged (hook-level).
- D1 bar-bottom clamp and 12-slot geometry/pagination/slot-4 swap/action ids unchanged.
- V path byte-identical in palette values (kPalV == prior kVi* literals).

## Validation
- `tasklist | grep -i gta_sa` -> no process.
- `df -h /e` -> `E: 112G 108G 3.4G 97% /e` (>500 MB free).
- Build 1: `python tools/fast_build.py --fastest` (START 2026-12-25T18:14:59Z) -> **FAILED** (my error): `NativeMenu_RowHiddenBySkinKey` / `NativeMenu_SkinReceiptMaybe` declared after use (section build + DrawPage). Fixed by moving both definitions to file-top (after `UiSkin_Pal()`); removed late duplicates.
- Build 2: `python tools/fast_build.py --fastest` -> **EXIT 0** (5.38s). 96 shaders up-to-date / 0 failed. MSBuild Release|Win32 incremental OK. 0 errors.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,076,608 bytes, mtime `2026-12-25 18:16:04.076665600 +0000`, sha256 `9e9f85224a15aa7015d2bbdd8c3108041c85ba899dacba6d2ec9810c7af2bd36`.
- ASI strings present: `[NativeMenu] skin ui_preset=%s customSkinning=%d`, `NativeMenu.skin`, `stage2b installed`, `style markers`.

## Notes / limits
- `customSkinning` visibility gate is implemented in native page build only (this file). The parallel ImGui/menu_settings/registry lane owns the ImGui-side hide and the `ui_preset` row registration; this lane did not touch them.
- No in-game boot screenshot captured here (no gta_sa running). Runtime acceptance: preseeded INI (`customSkinning=1`,`ui_preset="V"`) should boot to V skin; `customSkinning=0` hides the row but still applies `ui_preset`; `ui_preset="SA"` shows classic SA title/colours/arrow.
- `dbglog_first` collision not applicable (skin receipt uses `dbglog_throttle` only).
