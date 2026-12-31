# menu-simplify M2 — native menu simplification (7 MenuNav categories, 3 levels, no row-options submenu)

Date: 2026-12-25 (UTC) | Lane: fixer | Scope: `src/core/menu_native.cpp`, `src/core/menu_native.h`, `src/core/menu_native_bridge.cpp`, `docs/reports/menu-simplify-M2-native.md`

## Quiet-window check

- mtimes before edit: `menu_native.cpp` 19:17:28Z, `menu_native.h` 16:53:37Z, `menu_native_bridge.cpp` 18:06:15Z; protected files `menu_core.h/.cpp` 19:21:35Z, `menu_sections.cpp` 19:21:43Z, `debugmenu_ui.cpp` 18:07:07Z, `menu_internal.h` 17:40:29Z; lane start 19:22:34Z. No concurrent edits to protected files.
- No changes to `menu_core.*`, `menu_sections.cpp`, `debugmenu_ui.cpp`, `menu_internal.h`, or `vcxproj`.
- Note: a concurrent race lane edited `src/race/race_hud.cpp` at 19:25:23Z (outside this write scope); it is included in the final ASI bytes below. First M2 build (before that edit) was 3,175,424 B at 19:25:01Z; final build after it is 3,188,736 B.

## Before → after navigation map

### Before (old 8-category `kCats` + modal-style pages)

```
ROOT (Graphics)
├─ Main (sections)
├─ General (sections)
├─ Post-processing (16 sections, paginated, More)
├─ Water & World (4 sections)
├─ Vehicle & Peds (2 sections)
├─ Lighting & Shadows (3 sections)
├─ Advanced (2 sections)
└─ System / Tools
   ├─ Presets ──> PT_PRESETS ──> PT_PRESET_DETAILS ──> Apply (press twice)
   ├─ Custom configs ──> PT_NAMED ──> PT_NAMED_CONFIRM (Load / Overwrite)
   ├─ Reset all settings ──> PT_RESET_SECTIONS (29 sections, paginated) ──> PT_RESET_CONFIRM
   ├─ Modified settings ──> PT_CHANGED
   ├─ System info ──> PT_INFO (hub + Effective / INI keys / All settings)
   ├─ System status ──> PT_DIAG (hub + Effective / Subsystem / Forward+ / Profiler / Noise)
   ├─ Search settings (overlay)
   ├─ Save settings
   ├─ Reload settings
   └─ Advanced editor

Accept on any IK_SETTING row ──> PT_ROW_OPTIONS (default/mode/water/refl resets + info rows)
```

### After (shared `MenuNav` model: 7 categories, root → category → section/rows)

```
ROOT (Graphics)
├─ DISPLAY     (9 sections, one page, no More)
├─ GRAPHICS    (7 sections, one page, no More)
├─ LIGHTING    (3 sections, one page, no More)
├─ WORLD       (4 sections, one page, no More)
├─ VEHICLES    (1 section,  one page, no More)
├─ CHARACTERS  (2 sections, one page, no More)
└─ SYSTEM      (3 sections: General, Advanced, Shields)
   ├─ General / Advanced / Shields (section pages unchanged)
   ├─ Presets             ──> PT_PRESETS (17 presets paginated 10/More; summary + "(current)" in row text)
   ├─ Custom configs      ──> PT_NAMED (New config (overlay) + configs paginated; press-twice load)
   ├─ Modified settings   ──> PT_CHANGED (flat changed list)
   ├─ Reset all settings  (press-twice confirm, resets all changed rows)
   ├─ Save settings       (immediate)
   ├─ Reload settings     (immediate)
   └─ Advanced editor     (opens ImGui overlay)
└─ Back

SYSTEM = 3 sections + 7 tools = 10 rows; + Back = 11 <= 12.
Root  = 7 categories + Back = 8 rows.
Section pages unchanged: 12-slot table, Y<=430, D1 clamp, group/desc rows, pagination 10/More + 11/Back.
```

### Accept / edit contract after M2

- `IK_SETTING` Accept = one **+1** inline edit: BOOL/BOOL8/MASK toggle, ENUM/NOISEQ cycle, INT/FLOAT one step; hard-override and read-only rows consume with no write; hex hotkey rows (`keySwitch`/`keyReload`) still open the ImGui overlay. Gated rows remain editable per the existing A12 contract (dim value + `[GATED]`), same as L/R inline edit.
- L/R inline edit, debounce/repeat acceleration, receipts and `[MODIFIED]` markers unchanged.
- Read-only rows consume Accept and L/R and do nothing.
- Reset-to-default is reachable through System → `Reset all settings` (all changed rows) and the ImGui Advanced editor; per-row reset options are gone.

### System page behaviors

- **Presets:** list shows all 17 presets (10/More + Back). Accept once arms, second Accept within 2 s applies the same composed sequence (`ApplyPreset` + `resetValues` + `derivePipelineFromPipes` + persist); armed row shows `[press again]` and the solid bar. Row text includes summary `building/vehicle/colour filter` and ` (current)` on the active preset.
- **Custom configs:** row 0 `New config (overlay)` opens the ImGui overlay for creating/overwriting; config rows use the same validator + refreshed-list re-validation, press-twice Accept loads through `NativeBridge_CfgLoadNamed`, persists the active profile on success, emits the existing `[NativeMenu] config load name=... ok=...` receipt and refreshes the list.
- **Modified settings:** flat changed-row list; L/R and Accept inline edit; no row-options page.
- **Reset all settings:** single System row; press-twice confirm calls new bounded `NativeBridge_ResetAll` (same walk/skip rules and `ResetRowToDefault` helper as section reset, all sections), persists, emits one action receipt `[NativeMenu] reset all changed=<n> ok=1`.
- **Save settings / Reload settings:** unchanged immediate actions.
- **Advanced editor:** opens ImGui (`config->debugMenuOpen=1`).

## Removed page list (pruned)

- Page types removed: `PT_PRESET_DETAILS`, `PT_ROW_OPTIONS`, `PT_RESET_SECTIONS`, `PT_RESET_CONFIRM`, `PT_INFO`, `PT_DIAG`, `PT_NAMED_CONFIRM`.
- Remaining page types: `PT_ROOT`, `PT_CATEGORY`, `PT_SECTION`, `PT_PRESETS`, `PT_CHANGED`, `PT_NAMED`.
- Removed helpers/builders/branches: `InfoPageId`, `DiagPageId`, `BuildPresetDetailItems`, `OpenRowOptions`, `HandleRowResetAccept`, `HandleSectionResetAccept`, `HandleNamedConfigAccept`, `LogRowResetReceipt`, `BuildResetSectionsItems`, `BuildResetConfirmItems`, `BuildRowOptionsItems`, `BuildNamedConfirmItems`, `BuildInfo*` (+ key index / effective / INI keys / all settings), `WrapDiagText` / `BuildDiag*`, `AddInfoItem`, `AppendToken`, `ResetConfirmSectionActive`, `PresetConfirmSection` details branches.
- Removed item kinds / entries: `IK_PAGE_INFO`, `IK_PRESET_APPLY`, `IK_PRESET_WARN`, `IK_ROWOPT_RESET_*`, `IK_OPEN_RESET_SECTIONS`, `IK_RESET_SECTION_ROW`, `IK_RESET_SECTION_APPLY`, `IK_RESET_WARN`, `IK_SEARCH_OVERLAY`, `IK_OPEN_INFO`, `IK_INFO_OPEN`, `IK_INFO_ROW`, `IK_OPEN_DIAG`, `IK_DIAG_OPEN`, `IK_DIAG_NOISE_REGEN`, `IK_NAMED_LOAD`, `IK_NAMED_OVERWRITE`.
- `kCats` / `kCatCount` / `kToolsCat` and the 8-category static tables removed; root/category/crumb/title navigation now derives from `MenuNav_CategoryCount/CategoryName/CategorySectionCount/CategorySectionIndex`.
- Native Info / Diagnostics / Search entries and pages removed from native navigation; they remain in the ImGui System tab (`menu_sections.cpp` untouched).
- `PageState.rowIdx` / `rowKey` removed (only used by `PT_ROW_OPTIONS`).

## Changes by file

### `src/core/menu_native.cpp` (6,446 → 4,808 lines)

- Root uses the 7 `MenuNav` categories; category pages list only that category's `MenuNav` section indices (max 9, no More), with SYSTEM sections + 7 tools in the required order (11 rows incl. Back).
- Press-twice flow moved into the list rows for `IK_PRESET_ROW` and `IK_NAMED_ROW`; `IK_PRESET_ROW` row text shows summary + current marker; `IK_NAMED_NEW` label is `New config (overlay)`.
- New `IK_RESET_ALL` System tool with press-twice `ResetConfirmState` (`RCK_ALL` only), `NativeBridge_ResetAll` call, persist and `[NativeMenu] reset all changed=<n> ok=1` receipt.
- `IK_SETTING` Accept now performs one `ApplySettingEdit(row, +1, 1)` call with hex-overlay / read-only / hard-override guards; inline edit path unchanged.
- Pruned removed page builders, item kinds, state branches, draw label branches, title/crumb branches and input cases.
- Added one-shot install receipt `[NativeMenu] simplified categories=7 sections=29 tools=7` via file-local `StyleReceiptFirst` (`SR_SIMPLIFIED`, collision-free one-shot table).
- Preserved: 7 hook sites + byte verification, slot-4 backup/restore/staleness, 12-slot geometry/Y<=430/D1 clamp, section pagination/group/desc, V/SA skins (`ui_preset`/`customSkinning`), style chrome/backdrop/motion/markers, breadcrumb/title, press-twice engine, SEH fences, legacyFaithful, UI look row behavior, existing receipt formats, 29 sections/361 rows/316 keys.

### `src/core/menu_native_bridge.cpp`

- `BridgeSectionWalk` now accepts NULL/empty `tabId` as "all sections" using the exact existing skip rules.
- Added `NativeBridge_ResetAll(int* outChanged)`: bounded (4096 rows), SEH-fenced, no heap, uses `ResetRowToDefault` + `BridgeSyncAll`, returns walk status and touched count.

### `src/core/menu_native.h`

- Declared `NativeBridge_ResetAll(int* outChanged)` with contract comments. No ABI changes to existing functions.

## Hardening / leak / refcount / fault-cleanup pass

- No new heap, handle, DLL/resource or refcount ownership in native or bridge; all new buffers are bounded stack/static POD.
- New list/row handlers re-validate indices, names and keys before use and before any write; `PresetConfirmCheckRow` / `NamedConfirmCheckRow` / `ResetConfirmCheckRow` bounds-check page item indices, kinds and names; `EnsurePageFresh`, Back/ESC, pending cancel and row/page changes still clear all confirm states.
- `BuildCurrentPageItems` category path bounds `MenuNav` category/member indices and caps rows at 11 so Back always fits; `AddSystemToolRows` stops at 11.
- `BuildPresetListItems` SEH-fences summary reads and bounded-copies all row text into 96-byte static slots.
- `NativeBridge_ResetAll` / `BridgeSectionWalk` preserve the 4096-row cap, SEH fence, `BridgeSyncAll` on touched rows and bounded output; handler persists even on a partial walk (same as old section reset).
- No per-frame logging added; new receipt is install-time one-shot; reset-all receipt is action-only.

## Validation

| Check | Command | Result |
|---|---|---|
| Game not running | `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` | `INFO: No tasks are running which match the specified criteria.` |
| Build | `python tools/fast_build.py --fastest` | exit **0** (final run 1.73s; 96 shaders up-to-date; 0 failed; deployed) |
| ASI bytes / mtime | `stat -c '%s %y' E:/games/gtasa_skygfx_plus/skygfx.asi` | **3,188,736** bytes, **2026-12-25 19:25:43.084815100 +0000** |
| ASI sha256 | `sha256sum E:/games/gtasa_skygfx_plus/skygfx.asi` | `5f6ddc777a88abd50ea5f23c6cc75ed57b13d2a5aef5e8df6ba256b05efae2ed` |
| Source freshness | `stat` | `menu_native.cpp` 19:25:23.506Z < ASI mtime |
| New receipt in ASI | `grep -aoF -c 'simplified categories=7 sections=29 tools=7' ...` | **1** |
| Existing receipt in ASI | `grep -aoF -c 'stage2b installed' ...` | **1** |
| New action receipt format | `grep -aoF -c '[NativeMenu] reset all changed=%d ok=%d' ...` | **1** |
| Existing load receipt | `grep -aoF -c '[NativeMenu] config load name=%s ok=%d' ...` | **1** |
| Dead identifiers grep | `grep -n 'PT_PRESET_DETAILS\|PT_ROW_OPTIONS\|PT_RESET\|PT_INFO\|PT_DIAG\|PT_NAMED_CONFIRM\|kCats\|openRowOptions\|IK_ROWOPT\|IK_PAGE_INFO' src/core/menu_native.cpp` | no matches |

Skips:
- No in-game runtime/screenshot verification (not assigned; game was closed; user owns runtime verdict).
- Build lock retries not needed (first attempt succeeded; final build succeeded).

## Notes / residuals

- `NativeBridge_CfgSaveNamed`, `NativeBridge_SectionReset*`, and Info/Diag bridge wrappers remain compiled in `menu_native_bridge.cpp` for ABI/header compatibility with `menu_sections.cpp` diagnostics declarations, but the native menu no longer calls them (native Info/Diag/Search navigation removed; create/overwrite config lives in the ImGui overlay).
- Preset list remains paginated (10 + More + Back) because 17 presets exceed the frozen 12-slot screen table; "list 17 presets" is satisfied across the existing pages.
- Concurrent `src/race/race_hud.cpp` edit (outside M2 scope) was linked into the final ASI; M2 receipt grep confirms M2 code is deployed.

Fix type: menu-refactor | Duration: 2026-12-25 19:22–19:25 UTC | Files: src/core/menu_native.cpp, src/core/menu_native.h, src/core/menu_native_bridge.cpp, docs/reports/menu-simplify-M2-native.md
