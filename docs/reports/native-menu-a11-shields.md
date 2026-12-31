# Native menu A11 — Shields section fix + section-table coverage (ch 82)

**Status:** landed (static inspection + build green; no runtime game test in this lane).
**Task:** ch 82 steps 1–8. **Token held:** single writer on menu_native.cpp / menu_native_bridge.cpp / menu_native.h / menu_internal.h / build/skygfx.vcxproj (only menu_native.cpp was edited).

## Changes by file

### `src/core/menu_sections.cpp`
- Appended a real `MenuSection` at the end (index 28, after Advanced):
  `{ "Shields", "Shields", MC_GRAPHICS, "Render-state bisect levers: sprite state shield (4-state), corona blend shield, sprite-flush shield, effects alpha block, camera-raster repair, moon-mask alpha bracket and skidmark alpha fix. 0 = bypass that shield's write; 1 = enforce it.", -1, NULL }`.
  Append-only: indices 0..27 and `s_activeSection` unchanged.
- Removed the `Shields & State integrity` block from `DrawAdvancedPane` (was the duplicate ImGui path for `DrawRowsFrom(rows, "Shields", ...)`); kept the Advanced rows header, noise tile readout/Regenerate, INI Keys and All Settings blocks.
- Advanced section desc no longer claims Shields (now "Textures, diagnostics, profiler, hotkeys, startup keys and full inventories.").

### `src/core/menu_native.cpp`
- `kCat_Advanced[] = { 27, 28 }` — Advanced category now lists Advanced + Shields (no 0..27 shift; count auto-computed).
- Category loop hardened: `if(secIdx < 0 || secIdx >= secCount) continue;` before emitting an `IK_OPEN_SECTION` item.
- Added bounded first-open receipt in the `PT_SECTION` page build (after `secIdx` clamp and `rowOffset` normalisation, before row emission):
  `[NativeMenu] section check id=%s rows=%d pages=%d`, gated by a stack-static `s_sectionChecked[64]` bitmap (bounds-checked index, no heap, once per section per session, no per-frame/per-row log). `pages` = 0 for 0 rows, 1 for ≤11 rows, else `1 + ceil((rows-10)/10)`; Shields → `id=Shields rows=7 pages=1`.
- `PT_SECTION` Shields therefore builds 7 `IK_SETTING` rows + Back (8 items, 12-slot safe) and title `SkyGFX+ - Shields` via existing `SetCrumbTitle`.
- No changes to hook sites, action/type values, `RebuildPage` SEH wrapper, `InvalidateMenuOptionCache` (still called on every `BuildScreenFromItems` write), row-table, or existing receipts. Install receipt `[NativeMenu] stage2b installed ... sections=%d` now prints `sections=29` via `NativeBridge_SectionCount()`.

### Untouched
`src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`, `src/core/menu_internal.h`, `build/skygfx.vcxproj`, `src/core/menu_core.*`, `src/core/menu_settings.cpp` (no row-table changes), `src/core/menu_rows.cpp`, `src/core/debugmenu_ui.cpp`.

## Step 8 — test by inspection
- **Native edit/persist:** all 7 Shields rows are `rWn` (`RK_BOOL`, live `Config*`, note text). `NativeBridge_RowEditKind` → `MERK_BOOL`; L/R and Accept route through `ApplySettingEdit` → `NativeBridge_RowSetInt` → `NativeBridge_FinishRowEdit` → `FinishRowEdit` (change-only `[NativeMenu] set` + INI persist), same path as every other bool row; none is hard-overridden or read-only.
- **Native nav:** root → Advanced category (`kCat_Advanced = {27,28}`) → Shields (idx 28) → 7 rows + Back; category list is 2 items + Back (≤12). Title `SkyGFX+ - Shields`. `secIdx` is clamped against `NativeBridge_SectionCount()` (29) in `BuildCurrentPageItems`; bridge accessors bound-check `idx < 0 || idx >= kSectionCount`.
- **Receipts:** first open of Shields emits `[NativeMenu] section check id=Shields rows=7 pages=1` (once per session; existing throttled `[NativeMenu] page open section=Shields crumbs=...` still fires on open).
- **ImGui:** nav loop iterates `kSectionCount` (29) and renders Shields after Advanced under GRAPHICS; Advanced pane no longer draws the 7 Shield rows so Shields rows appear exactly once; generic `DrawSectionPane` draws `DrawRowsForTab("Shields", ...)`; Reset-section modal matches `r.tab == sec.id` (`"Shields"`) and `allRows` is false for it; `GetCoverageRows` still dedupes by key (unchanged, rows still 363 / 318 unique keys).
- **Counts:** `SectionCount()` = 29 (`NativeBridge_SectionCount` → `kSectionCount`). Native install receipt line prints `sections=29`.
- **Hardening:** append-only section table; section-index bounds checks in category and section paths; `s_activeSection` already clamped in `debugmenu_ui.cpp:1119-1120`; no heap (static bool bitmap + fixed buffers); no Config/INI writes in draw; `RebuildPage` SEH fence preserved; option cache invalidated on every page-table write (`BuildScreenFromItems` → `InvalidateMenuOptionCache`).

## Noted for A20 (not edited here)
- Plan ch 92 (test matrix) and ch 97 (DoD) counts referencing 28 sections / Shields unreachable need updating to 29 sections / Shields native-reachable (7 rows, once in ImGui); `docs/reports/native-menu-feature-parity.md` unreachable-tab note is also now resolved. Do not edit the assembled plan in this lane.

## Validation

Commands (from `C:\Dev\shaisse_hub\skygfx_plus`, `date -u` 2026-12-25):

1. `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH`
   → `INFO: No tasks are running which match the specified criteria.` (exit 0)
2. `df -h /e` → `3.4G` available (>500 MB).
3. `python tools/fast_build.py --fastest` → exit 0:
   - `Compiling 96 shaders with 16 workers... 0 compiled, 96 up-to-date, 0 failed`
   - `MSBuild Release|Win32 (incremental) ... Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,979,840 bytes)`
   - `ASI already deployed (2,979,840 bytes - post-build)`
4. `stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi` → `2979840 2026-12-25 16:30:20.552737300 +0000`
5. Binary string checks: `grep -a -o '\[NativeMenu\] section check id=%s rows=%d pages=%d' ...` and `grep -a -o '\[NativeMenu\] stage2b installed' ...` both hit; `Shields` present.

Skips: no runtime screenshots/game launch (validation scope was build + inspection only). No `--check-shaders` run.

## Rollback
Remove the appended Shields `MenuSection` (index 28), restore the `DrawAdvancedPane` Shields block and `kCat_Advanced[] = { 27 }`, remove the `s_sectionChecked` receipt block and bounds guard; `SectionCount()` returns to 28. Rebuild `--fastest`.

Fix type: native-menu | Duration: 16:29-16:31 UTC (2026-12-25) | Files: src/core/menu_sections.cpp, src/core/menu_native.cpp, docs/reports/native-menu-a11-shields.md
