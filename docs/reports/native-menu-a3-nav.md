# Native Menu — Agent A3: Navigation polish (ch 74)

Fix type: native-menu | lane A3 | single-writer token held for `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`, `src/core/menu_internal.h`, `build/skygfx.vcxproj` (only `menu_native.cpp` edited; no other lane running; quiet window verified: `menu_native.cpp` mtime 16:24:20Z at start, unchanged until edit at 16:25:51Z).

## Result

Root is now 8 categories + Back; root `Save INI` / `Open overlay (full)` moved into the new 8th **Tools & Config** category. Titles are bounded breadcrumbs (`SkyGFX+`, `SkyGFX+ - <Category>`, `SkyGFX+ - <Label>`), cursor memory verified, 12-slot geometry enforced, empty states added, page-open receipts carry `crumbs=` only. No change to row kinds/format/step, hook bytes or action/type values.

## Changes by file

- `src/core/menu_native.cpp` (**+130 lines, 1,238 → 1,368**; only file edited):
  1. **Tools & Config category.** `kCats[]` gains `{ "Tools & Config", NULL, 0 }` at index 7 (`kToolsCat=7`). `BuildRootItems` = 8 `IK_OPEN_CATEGORY` rows + `IK_BACK` (9 rows, 12-slot safe); `Save INI`/`Open overlay (full)` removed from root. New `BuildToolsItems()` lists `Save INI` (`IK_SAVE`), `Open overlay (full)` (`IK_OPEN_OVERLAY`), `Back`; no fake setting rows; `IK_MESSAGE "No entries yet"` only if the list would otherwise be empty. Generic category also gets the disabled message row when it has zero entries.
  2. **Breadcrumb titles.** `g_pageTitle` changed from `const char*` to `static char[64]` + `g_pageName[48]` raw-name buffer. `SetRootTitle()` → `SkyGFX+`; `SetCrumbTitle(name)` → `snprintf("%s - %s", "SkyGFX+", name)` bounded + explicit NUL. `DrawMenuTitle` style untouched; no pointer to transient labels.
  3. **Cursor memory.** Entry paths still set item 0. `PopPageState` parentItem restore now uses new `ClampItemIndex()` (clamps to `[0, g_itemCount-1]` instead of out-of-range→0); More still pushes `parentItem = itemIndex` (10) so Back returns to `More >`. Input handler clamps a stale `m_nCurrentScreenItem` in place before dispatch.
  4. **12-slot geometry.** `RowY(idx)` clamps `idx` to `0..11` (`Y=100+30*i`, max 430). Existing layout preserved: ≤11 rows → content 0..n-1 then Back at `RowY(n)` (n=11 → slot10 Y=400 + Back Y=430); >11 rows → 10 content (0..9) + `More >` slot10 Y=400 + Back slot11 Y=430. `AddItem`/`BuildScreenFromItems`/draw clamp count 12.
  5. **Empty states.** Zero-row section still adds `Open overlay (full)` action + `Back` (not a dead page). Empty category adds `IK_MESSAGE` disabled row (`type 12 / action 102 / left / X=57`, drawn `kColTextDisabled`, no arrow, no edit/action; accept consumed) + `Back`. No fake `IK_SETTING` rows.
  6. **More/Back stable.** Back `action 2 / type 11 / centre / X=320`; More and all other nav rows `action 5 / type 11 / centre / X=320`; `DrawMenuRow` now hard-guards right-column text with `it.m_X < 320` (centred rows never draw a value) and skips the arrow on disabled message rows.
  7. **Receipts.** All four page-open lines append one bounded ` crumbs=<...>` field (stack `char crumbs[96]`, `BuildCrumbs` joins page names with `>`, collapses More duplicate page states, bounded by `outSize-1`):
     - `[NativeMenu] page open name=ROOT sections=%d rows=registry crumbs=%s`
     - `[NativeMenu] page open name=%s (more) crumbs=%s`
     - `[NativeMenu] page open category=%s crumbs=%s`
     - `[NativeMenu] page open section=%s crumbs=%s`
     `name=`/`category=`/`section=` values still use the raw page name (`g_pageName`), unchanged from before. `page pop name=` also uses `g_pageName` (same value as before). `page close`, `set`, `save`, `open ImGui` lines and install receipts unchanged. No per-frame logs added.
  8. **Hardening.** Titles/crumbs bounded stack/static buffers; `snprintf`/`strncpy` with explicit NUL; no heap; no retained transient pointers; cat/section/offset/item indices clamped; `RebuildPage` SEH fallback preserved (now calls `SetRootTitle()`); draw path remains read-only.
- `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`: **unchanged** (no new bridge accessors needed; SHA-256 unchanged from A2 handoff).

## Page map update

- **ROOT** title `SkyGFX+`; items (9): 0 Main, 1 General, 2 PostFX, 3 Water & World, 4 Vehicle & Peds, 5 Lighting & Shadows, 6 Advanced, 7 Tools & Config, 8 Back (Y=340). No More (9 ≤ 11).
- **Main / General / PostFX / Water & World / Vehicle & Peds / Lighting & Shadows / Advanced**: unchanged section lists/pagination; title `SkyGFX+ - <Category>`.
- **Tools & Config** (new, cat 7) title `SkyGFX+ - Tools & Config`; items: 0 `Save INI` (`IK_SAVE`, action 5/type 11/centre), 1 `Open overlay (full)` (`IK_OPEN_OVERLAY`, action 5/type 11/centre), 2 Back (Y=160). Placeholder-free; A4/A5/A6/A7/A8/A13 append entries before Back.
- **SECTION** pages: unchanged row selection/pagination; title `SkyGFX+ - <Section label>`; zero-row section = `Open overlay (full)` + Back.
- **Empty category** (defensive, generic): disabled `No entries yet` row (`action 102 / type 12 / left / Y=100`) + Back.

## Cursor / geometry tests (code inspection only — game not launched)

| Path | Result |
|---|---|
| Open root from ADVANCED row 7 | `m_nCurrentScreenItem=0`; root item 0 (Main) |
| Root → category (e.g. PostFX, item 2) | push `parentItem=2`; category page item 0 |
| Category → category More (item 10) | push copy, `rowOffset=end`, `parentItem=10`; new page item 0 |
| Category More → Back | pop restores `target=ClampItemIndex(10)` with rebuilt 12-item page → More row selected |
| Category → section (item k) | push `parentItem=k`; section page item 0 |
| Section → section More (item 10) | push copy section, `parentItem=10`; next page item 0 |
| Section More → Back | pop restores item 10 (More) |
| Section → Back / ESC (vanilla GO_BACK → SwitchToNewScreen -2) | pop to category, item k restored & clamped |
| Category → Back | pop to root, category row restored |
| Root → Back / ESC | `PopPageState` false (stack depth 1) → `ClosePageToAdvanced` screen 27 item 7 |
| Stale item (e.g. item 99) | clamped to `g_itemCount-1` and written back before dispatch |
| Geometry max | `RowY(11)=430`; Back always centred X=320, no value; 12-item cap in `AddItem`, `BuildScreenFromItems`, draw loop |
| Tools page | Save / Overlay actions unchanged; Back at Y=160; empty-list guard present |
| Empty section | overlay action consumes accept (`config->debugMenuOpen=1`), Back at Y=130, never hangs |
| Disabled message row | accept/L/R consumed in `HandleAcceptOnItem`/input path; drawn disabled, no arrow |

## Hardening checklist

Bounded title 64 / raw name 48 / crumbs 96; stack depth 16 unchanged (`PushPageState` refuses overflow, `CurPage` bounds-checked); no `new`/`malloc`/STL; no pointer retained to transient label; count/section/cat/offset/item clamped; SEH around rebuild + draw + persist preserved; no writes to Config/INI/rows in draw; `BuildCrumbs` bounded by `outSize-1` with explicit NUL; git/hook bytes and install receipts untouched.

## Validation commands

```
$ tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH
INFO: No tasks are running which match the specified criteria.   (exit 0, before build)
$ df -h /e
E: 112G 108G 3.4G 98% /e   (>500 MB floor)
$ python tools/fast_build.py --fastest
exit 0 (PIPE_EXIT=0, 4.47s)
  Shader Compilation: 0 compiled, 96 up-to-date, 0 failed
  MSBuild Release|Win32 (incremental): Output E:\games\gtasa_skygfx_plus\skygfx.asi (2,973,696 bytes)
  Deploy: ASI already deployed (2,973,696 bytes - post-build)
$ stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
2973696 2026-12-25 16:26:03.230451700 +0000
$ sha256sum /e/games/gtasa_skygfx_plus/skygfx.asi
14567a3ba6b418a415d2e4b7f624eaa50b9f788afb8bb251df8861f7e9fb98f6
$ grep -a -o 'stage2b installed' .../skygfx.asi | head -1   → stage2b installed
$ grep -a -o '\[NativeMenu\]' .../skygfx.asi | head -1      → [NativeMenu]
$ grep -a -o 'name=ROOT sections=%d rows=registry crumbs=%s' ... → present
$ grep -a -o 'crumbs=%s' ... | wc -l                        → 4 (root/more/category/section)
$ grep -a -o 'Tools & Config' ... | head -1                 → Tools & Config
$ grep -a -o 'No entries yet' ... | head -1                 → No entries yet
$ tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH
INFO: No tasks are running which match the specified criteria.   (exit 0, after deploy)
```

Skipped: in-game/runtime verification (no game launch in this lane; static + build checks only, per T2 labelling). `--check-shaders` not invoked (no shader/resource changes; 96 CSO up-to-date).

## Rollback

Restore `src/core/menu_native.cpp` to A2 handoff state (`39ce6fa1…018d`, 1,238 lines); `menu_native.h` (`5c6963d5…c6c`) and `menu_native_bridge.cpp` (`f3979613…2a1`) are already at A2 state. Rebuild `--fastest`. Current `menu_native.cpp` SHA-256: `fe276ade3b7f42eef67a516e77c1203197dfd7d52a5289a41c2df38186b1309f`.

Fix type: native-menu | Duration: 2026-12-25T16:25:02Z–2026-12-25T16:26:15Z | Files: src/core/menu_native.cpp, docs/reports/native-menu-a3-nav.md
