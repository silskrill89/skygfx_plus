# Native menu A12 — Group headers + section desc/ON-OFF hints + disabled styling (ch 83)

**Status:** landed (build green + static inspection; no runtime game test in this lane).
**Token held:** single writer on `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`, `src/core/menu_internal.h`, `build/skygfx.vcxproj`; plus permitted wrapper-only edits in `src/core/menu_sections.cpp` and declaration-only in `menu_internal.h`. `build/skygfx.vcxproj` not edited (no new files).

## Changes by file

### `src/core/menu_sections.cpp` (wrapper only)
- Added `bool MenuSectionEffectSwitchOn(int sw)` directly after `EffectSwitchOn` — non-ImGui wrapper delegating to the same `EffectSwitchOn` switch table (no duplicated switch logic; null config still reads `sw < 0` inside `EffectSwitchOn`).

### `src/core/menu_internal.h` (declaration only)
- Declared `bool MenuSectionEffectSwitchOn(int sw);` next to `ClampMenuRanges`.

### `src/core/menu_native_bridge.cpp`
- `NativeBridge_SectionDesc(int idx)` — NULL-safe, index-clamped `s_menuSections[idx].desc`.
- `NativeBridge_SectionSw(int idx)` — returns `sw` (`-1` for invalid index) for the receipt field.
- `NativeBridge_SectionHasSwitch(int idx)` — `sw >= 0`, invalid → 0.
- `NativeBridge_SectionSwitchOn(int idx)` — invalid → 0; valid delegates to `MenuSectionEffectSwitchOn(sw)` inside `__try/__except`, fault reads as off (0).
- `NativeBridge_RowGroup(void* row)` — NULL-safe `SettingRow::grp`.

### `src/core/menu_native.h`
- Declared the five new A12 bridge accessors above (C linkage, same block as existing section accessors).

### `src/core/menu_native.cpp`
- **Kinds/action values:** appended `IK_GROUP`, `IK_DESC` to the END of `ItemKind` (existing kind values unchanged); added `kActSkip = 20` (MENU_ACTION_SKIP). No existing action/type/receipt/hook values changed.
- **Section page build (`PT_SECTION`, ch 83 steps 2–4, 7):**
  - Reads `SectionDesc`, `SectionHasSwitch`, `SectionSwitchOn`, `RowGroup`.
  - Builds a virtual entry stream: `[IK_DESC on page 1]` + for each registry row in source order `[IK_GROUP when grp changes]` + `IK_SETTING`. Counting pass computes `total` (setting rows, A11 receipt unchanged), `groups`, and `totalEntries`; headers/desc count against the 12-slot budget (10 content + More + Back when paginating, 11 + Back otherwise) and paginate normally. `PageState.rowOffset` now stores the entry offset for section pages (More pushes `offset+added`).
  - Section title: ` (OFF)` appended (`snprintf "%.44s (OFF)"`) when `sw >= 0` and off; section stays selectable.
  - Category page section links: ` (OFF)` appended via owned label slot (`g_itemLabels`, reserve 2/1) when `sw >= 0` and off; off sections remain `IK_OPEN_SECTION`.
  - `IK_DESC` text: single row, bounded `<= 60` chars, trimmed with `...` when cut (ch 83 step 3: "Never wrap into rows"); when off, the exact hint `off: settings remain editable` is appended with a bounded ` (OFF) - ` prefix, all within 60 chars. Decision recorded: trimming chosen over a desc-only page; full text stays in the MenuSection desc / ImGui tooltip+Info.
  - `IK_GROUP` label copied bounded (60 chars, ellipsis) from `SettingRow::grp` into the owned label slot.
  - Receipt at page open (page 1, `dbglog_throttle("NativeMenu.section")`): `[NativeMenu] section name=%s sw=%d on=%d desc=%d groups=%d`.
  - A11 `section check` receipt kept; its `pages=` now uses `totalEntries` so header/desc slots are accounted for.
- **Screen table (`BuildScreenFromItems`, step 6):** `IK_GROUP`/`IK_DESC` emit `m_nActionType = kActSkip(20)`, `m_nType = kTypeEnter(11)`, `m_nTargetMenu = 0`, explicit `m_X = kRowX`, `m_nAlign = kAlignLeft`, `m_Y = RowY(i)` (vanilla Up/Down skip action 20; max Y stays 430, zero terminators preserved, 12-item clamp unchanged).
- **Drawing (`NativeMenu_DrawPage`, step 5):** `IK_GROUP`/`IK_DESC` never receive selection colour/arrow (`selected=false`, `rowDisabled=true` → `kColTextDisabled` (14,30,47) via existing `DrawMenuRow` path); no value/right column, left aligned. Resolves ch 14 item 9 wording (`kColTextNormal`) in favour of ch 83 step 2 "Draw dim" + step 5 disabled colour, matching the task's "vanilla disabled/heading style".
- **Input (`NativeMenu_HandleProcessMenuOptions`, step 6):**
  - Cursor normalization: if the cursor rests on a non-selectable kind, moves it to `FirstSelectableItemIndex()` (covers page open, stale rebuild, mouse hover landing on a header).
  - `IK_GROUP`/`IK_DESC` swallow accept and L/R (`ResetRepeatState(); return true;`); `HandleAcceptOnItem` also lists them in the informational consume case as defence in depth.
  - `IK_OPEN_SECTION` and `IK_MORE` set the cursor to `FirstSelectableItemIndex()` instead of 0 so a desc/group at slot 0 is skipped.
- No draw writes (cursor normalization is in the input handler only); receipts are bounded/throttled/one-shot; no heap.

### Untouched
`src/core/menu_core.*`, `src/core/menu_settings.cpp`, `src/core/menu_rows.cpp`, `src/core/menu_presets.cpp`, `src/core/debugmenu_ui.cpp`, `build/skygfx.vcxproj`, legacyFaithful, hooks/site addresses, shader/resource files.

## Hardening
- All bridge accessors index-clamped / NULL-safe; `SectionSwitchOn` SEH-fenced; `RowGroupOf` SEH-fenced.
- Fixed `g_items[12]`, `g_itemLabels[12][96]`, bounded `snprintf`/copy helpers (`CopyTrimmedEllipsis`, `StrLenBounded`, `BuildSectionDescText` all NUL-terminate); no new statics beyond `static const` constants; no static leaks.
- `RebuildPage` SEH fence still wraps page build + table write; `InvalidateMenuOptionCache` unchanged; zero terminators + 12-slot clamp in `BuildScreenFromItems` unchanged.

## Validation

Commands (from `C:\Dev\shaisse_hub\skygfx_plus`, `date -u` 2026-12-25):

1. `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH`
   → `INFO: No tasks are running which match the specified criteria.` (exit 0)
2. `df -h /e` → `3.4G` available (>500 MB).
3. `python tools/fast_build.py --fastest` → exit 0:
   - `Compiling 96 shaders with 16 workers... 0 compiled, 96 up-to-date, 0 failed`
   - `MSBuild Release|Win32 (incremental) ... Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,043,328 bytes)`
   - `ASI already deployed (3,043,328 bytes - post-build)`
4. `stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi`
   → `3043328 2026-12-25 16:49:50.370776100 +0000`
5. Binary string checks in deployed ASI:
   - `grep -a -o '\[NativeMenu\] section name=%s sw=%d on=%d desc=%d groups=%d'` → hit
   - `grep -a -o 'off: settings remain editable'` → hit

Skips: no runtime game launch/screenshots (validation scope build + static inspection); no `--check-shaders` run.

## Rollback
Revert `IK_GROUP`/`IK_DESC`, `kActSkip`, the section entry-stream build (restore flat row loop using `offset` over rows), the category `(OFF)` label suffix, the draw `nonSelectable` flags, the input swallow/normalization, the section receipt, and the five bridge accessors + `MenuSectionEffectSwitchOn` wrapper; rebuild `--fastest`.

Fix type: native-menu | Duration: 16:48-16:51 UTC (2026-12-25) | Files: src/core/menu_native.cpp, src/core/menu_native_bridge.cpp, src/core/menu_native.h, src/core/menu_internal.h, src/core/menu_sections.cpp, docs/reports/native-menu-a12-groups.md
