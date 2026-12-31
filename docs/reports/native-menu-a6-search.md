# Native Menu — Agent A6: Search / Changed-only page (ch 77)

Fix type: native-menu | lane A6 | single-writer token held for `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h` (only these three sources + this report edited; `menu_internal.h` / `build/skygfx.vcxproj` untouched; no other lane running; `gta_sa.exe` not running at start and at deploy).

## Result

Parity gap 3 closed natively (changed-only listing) and the overlay search gets a one-press Tools entry; no fake native text field is introduced.

- **Tools & Config** now has `Presets`, `Reset defaults`, `Changed only`, `Search (overlay)`, `Save INI`, `Open overlay (full)`, `Back` (8 rows, 12-slot safe). `Changed only` opens the `PT_CHANGED` virtual list; `Search (overlay)` opens the ImGui overlay (`config->debugMenuOpen = 1`, same path as `Open overlay (full)`).
- **Bridge**: `NativeBridge_RowIsChanged(row)` (existing A5 wrapper) reused; new `NativeBridge_ChangedRows(int* outIdx, int cap)` walks `GetCoverageRows()` (the deduped registry identity — the 40 duplicated keys / 85 rows from `feature-parity.md:128-138` collapse to the first occurrence), filters by `RowIsChanged` (rows with no parser default count as changed, `menu_rows.cpp:583-588`), maps each hit back to its `GetSettingRows()` index, and returns the total count. Bounded: coverage walk cap 1024, registry scan cap 4096, output cap 512 seeded `-1`, SEH-fenced, null-config safe, no heap except the existing registry vectors (called only from page build, never from draw).
- **Changed page (virtual list)**: each entry is a normal `IK_SETTING` row (`key` + registry index stale guard) labelled `<Section>: <label>` (section label resolved from `RowTab` against `NativeBridge_SectionId/Label`, fallback tab/"SkyGfx"); L/R edits inline through the existing `ApplySettingEdit` path (persist + `[NativeMenu] set`), Accept opens the A5 Row options page (`OpenRowOptions`). Title `SkyGFX+ - Changed (N)`, breadcrumb/name `Changed`. Paginated with the shared 10 + `More >` / 11 + `Back` rule; offset clamped, wraps to 0 if stale.
- **Empty state**: `Nothing changed from parser defaults` plus the semantics description row `Rows with no default count as changed` + `Back`.
- **Page description (no-default semantics)**: the same description row is appended before `Back` on the last non-full page (and in the empty state), i.e. whenever a 12th slot is free; full `More` pages keep 10 entries + `More` + `Back`.
- **Editing off-default removes the row on the next rebuild** (page pop / row-options reset / re-open), not mid-page — cursor stays stable.
- **Receipts**: `[NativeMenu] changed page rows=<n>` (throttled `NativeMenu.changed_page`, emitted from page build only — page open/More/pop, never per frame), `[NativeMenu] search open overlay` (throttled `NativeMenu.search_open`, action only). Existing receipts/hook byte checks/action-type values/`legacyFaithful` untouched.
- **Search overlay close**: `Search (overlay)` only sets `debugMenuOpen = 1` and consumes Accept; the native page is closed through the normal overlay-open handling (non-Back switch → `SwitchToNewScreen_Hook` restores slot 4; stale screen in draw/process also restores slot 4). No direct slot-4 write in the action.

## Changes by file

- `src/core/menu_native.h` (133 → 143 lines): declared `NativeBridge_ChangedRows(int* outIdx, int cap)` with contract comment (deduped `GetCoverageRows` walk, raw-default rows count, caps, SEH).
- `src/core/menu_native_bridge.cpp` (1,021 → 1,082 lines): implemented `NativeBridge_ChangedRows` after `NativeBridge_RowIsChanged` — pre-seeds `outIdx` to `-1`, walks `GetCoverageRows()` (cap 1024) with `RowIsChanged`, resolves the registry index in `GetSettingRows()` (cap 4096, pointer-or-string key match), fills up to `min(cap,512)`, returns total; `__try/__except` resets total/out on fault.
- `src/core/menu_native.cpp` (2,646 → 2,783 lines):
  - `PageType` + `PT_CHANGED = 8`; `ItemKind` + `IK_OPEN_CHANGED`, `IK_SEARCH_OVERLAY` (appended; existing values untouched); `g_itemLabels[12][64]` → `[12][96]` for `<Section>: <label>` labels (existing 64-bounded writers unchanged and still safe).
  - `BuildCrumbs` segment `Changed`.
  - `BuildChangedItems(ps)` + fixed `static int s_changedIdx[512]`: bounded enumeration, title with count, throttled receipt, section-label composition via `PrepareOwnedLabel` (reserves More/Back slots), `IK_SETTING` items with registry index + key, `More >` (next offset), empty state / description rows, `Back`.
  - `BuildToolsItems`: added `Changed only` (`IK_OPEN_CHANGED`) and `Search (overlay)` (`IK_SEARCH_OVERLAY`); `BuildCurrentPageItems` dispatches `PT_CHANGED`.
  - `HandleAcceptOnItem`: `IK_OPEN_CHANGED` pushes `PT_CHANGED` (stack-full guard, confirm disarms, `RebuildPage`, cursor 0, `page open name=Changed` receipt); `IK_SEARCH_OVERLAY` sets `config->debugMenuOpen = 1` (null-config safe) and logs `[NativeMenu] search open overlay`.
- `docs/reports/native-menu-a6-search.md` (this file).

## Test by inspection (step 6; game not launched)

| Case | Result |
|---|---|
| Modified key appears | `RowIsChanged` true for the edited value → `NativeBridge_ChangedRows` returns its coverage-first registry index; `BuildChangedItems` emits `IK_SETTING` labelled `<Section>: <label>` with live value (drawn via `ResolvePageRow` + `FormatRowValue`), L/R edits inline through `ApplySettingEdit` (persist + `[NativeMenu] set`) |
| Reset removes | Row options (Accept on changed row) `Reset to default` → `PopPageState` back to `PT_CHANGED` → `RebuildPage` → `RowIsChanged` false → row gone; section reset / preset apply likewise reflected on next build |
| Reload | Enumeration reads live `GetCoverageRows()`/`RowIsChanged` at every page build (config pointer / source count change rebuilds coverage rows); slot switch / INI reload shows current values; no cached changed list |
| Duplicate keys | Walk is over `GetCoverageRows()` (dedupe by key, first occurrence) — the 40 duplicated keys / 85 rows appear once; each hit mapped to its first registry row (kernel of `GetCoverageRows`), matching the All Settings tab |
| Empty state | total 0 → `Nothing changed from parser defaults` + `Rows with no default count as changed` + `Back`; title `SkyGFX+ - Changed (0)`; receipt `changed page rows=0` |
| Rows with no default | `RowIsChanged` returns true (`RowDefaultValue` false, `menu_rows.cpp:583-588`) → counted/listed; page description states `Rows with no default count as changed` |
| >10 hits pagination | remaining > 11 → 10 entries + `More >` (rowIndex = next offset) + `Back`; `IK_MORE` pushes same `PT_CHANGED` with `rowOffset = next`, `parentItem = 10`; last page shows remaining + description (if slot free) + `Back`; stale offset ≥ total wraps to 0 |
| Accept → row options | `IK_SETTING` Accept → `OpenRowOptions` (A5) with `pi.section` (resolved section idx), `pi.rowIndex` (registry idx), `pi.key`; returns to changed page with cursor on parent item |
| Search action | `Search (overlay)` sets `config->debugMenuOpen = 1`, logs `[NativeMenu] search open overlay` once (throttled); L/R swallowed; page closes via normal non-Back switch / stale-screen slot-4 restore; null config → no write |
| Item slot bounds | Tools 7 + Back = 8 ≤ 12; changed page max 10 + More + Back = 12 or 11 + Back; `PrepareOwnedLabel` reserves More+Back/Back slots; `g_items` fixed 12, cursor `ClampItemIndex` |

## Hardening checklist

Bounded loops/buffers: coverage walk 1024, registry scan 4096, output cap 512 (`-1` seeded), section scan 64, page array fixed 12, `g_itemLabels`/`g_pageTitle` bounded `snprintf` with explicit NUL; no heap in native page build or bridge enumeration beyond existing registry vectors (enumeration only from `RebuildPage`, never from the draw hook); null guards on row/config/out/labels/keys and `AsRow`; SEH fence around coverage walk (bridge) and around enumeration/row/label resolution (native); index clamps on offset, page cursor, registry index and section idx; draw remains read-only and emits no logs (receipt only on page build, throttled); existing `[NativeMenu]` receipts, hook byte checks, action-type values, `menu_core.*`, `menu_rows.cpp`, `menu_settings.cpp`, `debugmenu_ui.cpp`, `menu_internal.h`, `build/skygfx.vcxproj`, `legacyFaithful` untouched.

## Validation commands

```
$ tasklist /FI "IMAGENAME eq gta_sa.exe"
INFO: No tasks are running which match the specified criteria.
$ df -h /e
E: 112G 108G 3.4G 98% /e
$ python tools/fast_build.py --fastest
exit 0 (PIPE_EXIT=0, 5.47s)
  Shader Compilation: 0 compiled, 96 up-to-date, 0 failed
  MSBuild Release|Win32 (incremental): Output E:\games\gtasa_skygfx_plus\skygfx.asi (3,005,952 bytes)
  Deploy: ASI already deployed (3,005,952 bytes - post-build)
$ stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
3005952 2026-12-25 16:37:00.981258400 +0000
$ sha256sum /e/games/gtasa_skygfx_plus/skygfx.asi
d61c2fcb4fccbf68fdb128048afcf9f16b98ebdc1dd02a374c66f84ea697e705
$ grep -a -o -F '[NativeMenu] changed page rows=%d' .../skygfx.asi   → present
$ grep -a -o -F '[NativeMenu] search open overlay' .../skygfx.asi    → present
$ grep -a -o -F 'Changed only' .../skygfx.asi                          → present
$ grep -a -o -F 'Search (overlay)' .../skygfx.asi                      → present
$ grep -a -o -F 'Nothing changed from parser defaults' .../skygfx.asi → present
$ grep -a -o -F 'Rows with no default count as changed' .../skygfx.asi → present
$ grep -a -o -F 'stage2b installed' .../skygfx.asi                    → present
```

### Receipts (static verified in deployed ASI; runtime grep pending in-game)

- `[NativeMenu] changed page rows=<n>` — changed page open/More/pop (throttled, no per-frame)
- `[NativeMenu] search open overlay` — Search (overlay) action
- `[NativeMenu] page open name=Changed crumbs=...` — page open (throttled, existing tag)

### Rollback

Remove Tools entries (`IK_OPEN_CHANGED`, `IK_SEARCH_OVERLAY`), `PT_CHANGED`/`BuildChangedItems`, and `NativeBridge_ChangedRows`; no persisted state or config key changed.

Fix type: native-menu | Duration: 2026-12-25 16:36:13–16:37:04 UTC | Files: src/core/menu_native.cpp, src/core/menu_native_bridge.cpp, src/core/menu_native.h, docs/reports/native-menu-a6-search.md
