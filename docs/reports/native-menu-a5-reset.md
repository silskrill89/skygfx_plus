# Native Menu — Agent A5: Per-row & section reset (ch 76)

Fix type: native-menu | lane A5 | single-writer token held for `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h` (only these three edited; `menu_internal.h` / `build/skygfx.vcxproj` untouched; no other lane running; `gta_sa.exe` not running at start).

## Result

Parity gaps 2 and 12 closed natively. Every setting row's Accept now opens a **Row options page** instead of the Stage 2b accept-edit / read-only-overlay shortcut (L/R remains inline edit on editable, non-hard-overridden rows). The page shows the row's key, current value, parser default, lock/override/gate state, restart flag, range/reason/note, and offers press-twice resets:

- `Reset to default (<value>)` (when a parser default exists, row is not grey and not hard-overridden)
- `Reset mode default (<value>)` (when `ModeManager_GetMode()!=MODE_NONE && ModeManager_IsOwnedKey(key)` and the row is `RowModeValueWritable`-equivalent)
- `Reset water override` (row has `waterField` and its override bit is set)
- `Reset reflection override` (row has `reflField` and its value differs from the style constant)
- `Open precise editor (overlay)` for numeric (`INT`/`FLOAT`) and read-only rows

Tools & Config gained `Reset defaults`: a paginated list of all 29 sections; selecting a section opens a confirm page that recomputes the changed-row count with the same walk as the ImGui modal (`debugmenu_ui.cpp:1196-1225`: tab match, skip grey / no-live-ptr (NOISEQ excepted) / no parser default, count only `RowIsChanged`) and resets exactly those rows on press-twice confirm.

**UX decision recorded:** ch 76 step 2 supersedes Stage 2b's Accept-edit shortcut on setting rows (Accept = Row options on every setting row, including hard-overridden and read-only rows). Ch 92 tests should be updated by the owning lane accordingly. No stacked modals: arming is one POD static record, cleared on Back/ESC/pop/close/screen change/page or row change/any non-reset Accept.

## Changes by file

- `src/core/menu_native.h` (**100 → 133 lines**): 12 new C-ABI accessors declared:
  `NativeBridge_RowDefaultValue`, `RowDefaultStr`, `RowIsChanged`, `RowResettable`, `RowResetDefault`, `RowModeDefaultStr`, `RowResetMode`, `RowWaterReset`, `RowReflectionReset`, `SectionResetCount`, `SectionReset` (plus the existing A9 `RowNeedsRestart`/`RowHardOverride`/`RowInactiveReason`/`RowWarnReason`/`RowNote`/`RowModeOwned`/`RowWaterOverride`/`RowReflectionOverride` reused).
- `src/core/menu_native_bridge.cpp` (**741 → 1,021 lines**):
  - Default probes: `RowDefaultValue` → `RowDefaultValue`; `RowDefaultStr` → `RowDefaultStr` (pre-seeded empty, bounded, NUL-terminated); `RowIsChanged` → `RowIsChanged`; `RowResettable` = non-grey + live ptr (NOISEQ excepted) + default exists.
  - `RowResetDefault`: re-checks grey/ptr/default, calls `ResetRowToDefault` (which runs `RowStoreNumeric` → `FinishRowEdit` for numeric kinds), runs `FinishRowEdit` for `RK_NOISEQ`, then `BridgeSyncAll` for the PresetChoice combos. SEH-fenced, null-config safe.
  - Mode helpers: `BridgeRowModeWritable` mirrors `RowModeValueWritable` (`:1612-1623`), `RowModeDefaultStr` mirrors the ImGui item condition (`ModeManager_GetMode()!=MODE_NONE`, owned, writable, owned value) and formats via `RowDefaultStr`; `RowResetMode` replicates the `RowStoreNumeric` write path (`:1586-1610`) and calls `FinishRowEdit` + `BridgeSyncAll`.
  - Override resets: `RowWaterReset` clears `config->waterOverrides` bit (bounds-checked `waterField`); `RowReflectionReset` calls `ReflectionFieldReset` when overridden + `BridgeSyncAll` (bounds-checked `reflField`).
  - Section walk `BridgeSectionWalk`: identical skip/count rules to the ImGui modal, bounded to 4096 rows, `__try/__except`, no heap; `SectionResetCount` (count only) and `SectionReset(tabId, &touched)` (reset changed rows, `BridgeSyncAll` when any reset). Returns `ok` walk status.
- `src/core/menu_native.cpp` (**1,910 → 2,646 lines**):
  - New page types `PT_ROW_OPTIONS(5)`, `PT_RESET_SECTIONS(6)`, `PT_RESET_CONFIRM(7)`; `PageState` gained `short rowIdx` + `char rowKey[40]` (stale-index guard; all pushes memset).
  - New item kinds appended (`IK_ROWOPT_RESET_DEFAULT/MODE/WATER/REFL`, `IK_OPEN_RESET_SECTIONS`, `IK_RESET_SECTION_ROW`, `IK_RESET_SECTION_APPLY`, `IK_RESET_WARN`); existing kinds/action values/hook bytes untouched.
  - Reset confirm state `s_resetConfirm` + `ArmResetConfirm` / `ResetConfirmArmed` / `ResetConfirmSectionActive` / `ResetConfirmCheckRow` / `ClearResetConfirm`; cleared in `ClearPageStack`, `PopPageState`, `OpenRowOptions`, non-reset accepts, page/row change and 2 s expiry. Draw only reads the state (no write in draw).
  - `BuildRowOptionsItems`: bounded 12-slot layout, actions first (max 6 incl. message), then info rows capped at 11 so Back always fits: Key, Current (effective value when hard-overridden), Default, Status (editable/read-only + hard/water/reflection override + mode-owned + gated/warning/changed tokens), Restart, Range, Reason/Locked, Note. All values bounded via `snprintf`/48-byte slots; no heap.
  - `BuildResetSectionsItems` (29 sections paginated 10/11 + More + Back) and `BuildResetConfirmItems` (`Reset N changed rows` action + `Reset N changed rows in <section>?` hint, or `Nothing to reset ...` message with no action row).
  - `OpenRowOptions`, `HandleRowResetAccept` (re-validates page row index+key, item key, live action eligibility, armed token, hard-override guard before write; `PersistConfigAndExtras` only on success), `HandleSectionResetAccept` (recomputes changed count each press, token check, `NativeBridge_SectionReset`, persist even on partial walk, receipt, pop back to list with cursor on section).
  - `NativeMenu_HandleProcessMenuOptions`: IK_SETTING Accept → `OpenRowOptions` (all classes); L/R inline edit unchanged for editable non-hard rows; RO/hard still consume L/R; added `ResetConfirmCheckRow`.
  - Receipts: `[NativeMenu] reset row key=<key> mode=default|mode|water|refl ok=<0|1>` (throttled `NativeMenu.reset_row`, bounded key 44); `[NativeMenu] reset section name=<label> changed=<n> ok=<0|1>` (confirm only, unthrottled); `[NativeMenu] page open name=Row options|Reset defaults|Reset section crumbs=...` (throttled `NativeMenu.page`).
- `docs/reports/native-menu-a5-reset.md` (this file).

## Test by inspection (step 8; game not launched)

| Case | Result |
|---|---|
| Row default reset | Options row 0 `Reset to default (<val>)` when non-grey + default + !hard; first Accept arms only; second Accept ≤2 s re-validates key/resettable/!hard, calls `NativeBridge_RowResetDefault` (ResetRowToDefault → RowStoreNumeric → FinishRowEdit), persists via `IniPathForSlot+saveConfigTo+MenuWriteMissingIniKeys`, logs `reset row key=... mode=default ok=1`, rebuilds page showing updated Current Default/Status (`changed` token gone) |
| Mode reset | Only listed when active mode owns the key, `BridgeRowModeWritable` and `ModeManager_GetOwnedValue` succeeds (all false on this tree: ModeManager stubs return MODE_NONE); execute mirrors `RowStoreNumeric` + `FinishRowEdit`, persists, receipt `mode=mode` |
| Water override reset | Only listed when `waterField` valid and `config->waterOverrides.IsOverridden`; clears bit via `ClearOverride`, persists, receipt `mode=water`; row re-renders without `[lock]` |
| Reflection override reset | Only listed when `reflField` valid and `ReflectionFieldOverridden`; calls `ReflectionFieldReset` (style constant + `resetValues`), syncs combos, persists, receipt `mode=refl` |
| Grey / no-default rows | `RowResettable` false → no reset action; editable no-default shows disabled `No parser default for this key`; grey/RO never reset (bridge also re-checks `RowIsGrey`/ptr/default) |
| Hard-overridden row (colorFilter under PBR) | Options page shows hard override in Status/Locked (eff + why); default/mode resets omitted; no write path; `Open precise editor` only if RO/numeric |
| Press-twice / expiry / cancel | First Accept never writes; second within 2 s required; window expiry clears on next input (`ResetConfirmCheckRow`); Back/ESC pop clears via `PopPageState`; cursor move clears via item mismatch; non-reset Accept clears at top of `HandleAcceptOnItem`; no INI write on cancel |
| Section reset list | Tools row `Reset defaults` opens 29 sections paginated (10 + More > / 11 + Back) with section index bounds-checked |
| Section confirm | Page shows `Reset N changed rows` + `Reset N changed rows in <section>?`, N from `BridgeSectionWalk` (same skips as ImGui, only `RowIsChanged`); 0 changed → message, no action, no write; confirm resets only the counted rows, persists, logs `[NativeMenu] reset section name=... changed=... ok=...`, pops to list with cursor on section |
| Persistence / reopen | Every successful row/section reset calls `PersistConfigAndExtras` (SEH-fenced); page rebuilds from live Config; re-opened options page resolves row by index + stored key and refuses (`Row unavailable (settings changed)`) on drift |
| Cleared on exits | `ClearPageStack` (open root / close / stale screen / unexpected draw exit) and `PopPageState` (Back/ESC) clear reset confirm; `ClearPageStack` also clears preset confirm |

## Hardening checklist

Null guards (`self`, row, page, key, buffers, out ptrs) before every use; row key re-validated on open and before every reset (page `rowKey` + item `key` + armed `token` + bridge re-check); enumeration bounded (registry walk capped 4096, section/preset lists capped 64, pages 12 items, info rows capped so Back always fits); no heap/STL/objects added in native or bridge (fixed static POD + stack buffers); bounded `snprintf`/copies with explicit NUL; SEH fences around all bridge accessors and every reset/persist call in native; draw read-only (armed state derived; `ResetConfirmArmed` no longer mutates on expiry); existing receipts/hook byte checks/action-type values/`legacyFaithful` untouched; `menu_core.*`, `menu_settings.cpp`, `menu_rows.cpp`, `menu_presets.cpp`, `debugmenu_ui.cpp` untouched.

## Validation commands

```
$ tasklist | grep -i gta_sa
gta_sa.exe NOT running                                   (before build)
$ df -h /e
E: 112G 108G 3.4G 98% /e                                 (>500 MB floor)
$ python tools/fast_build.py --fastest
exit 0 (PIPE_EXIT=0, 4.50s)
  Shader Compilation: 0 compiled, 96 up-to-date, 0 failed
  MSBuild Release|Win32 (incremental): Output E:\games\gtasa_skygfx_plus\skygfx.asi (3,002,880 bytes)
  Deploy: ASI already deployed (3,002,880 bytes - post-build)
$ stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
3002880 2026-12-25 16:35:50.262287200 +0000
$ sha256sum /e/games/gtasa_skygfx_plus/skygfx.asi
991986e7f1b8e4d744b3820b316bd0b7f987537c22d68f1d8c9fbc9dd6a9c517
$ grep -a -o '\[NativeMenu\] reset row key=%s mode=%s ok=%d' .../skygfx.asi   → present
$ grep -a -o '\[NativeMenu\] reset section name=%s changed=%d ok=%d' .../skygfx.asi → present
$ grep -a -o 'open name=Row options' .../skygfx.asi                           → present
$ grep -a -o 'Reset defaults' .../skygfx.asi | head -1                        → Reset defaults
$ grep -a -o 'stage2b installed' .../skygfx.asi | head -1                     → stage2b installed
gta_sa.exe NOT running                                   (after deploy)
```

First build attempt failed with `error C3861: 'FormatRowValue': identifier not found` (forward declaration added); subsequent builds green, no retries needed, shaders untouched (`--fastest` only). Pre-A5 ASI was 2,988,032 bytes (16:32:10 UTC). No new warnings in touched TUs (only pre-existing `_CRT_SECURE_NO_WARNINGS` C4005 from `skygfx.h:2`).

## Rollback

Restore the three source files to A9/A4 handoff state (drop the 12 new bridge accessors + `BridgeSectionWalk`/`BridgeRowModeWritable` from bridge/header; drop the A5 page types, item kinds, reset-confirm helpers, three page builders, `OpenRowOptions`/`HandleRowResetAccept`/`HandleSectionResetAccept`, the Tools `Reset defaults` row, the receipts and the IK_SETTING Accept change). Rebuild `--fastest`. Stage 2b accept-edit/RO-overlay shortcut returns.

Fix type: native-menu | Duration: 2026-12-25T16:32:48Z–2026-12-25T16:35:51Z | Files: src/core/menu_native.h, src/core/menu_native_bridge.cpp, src/core/menu_native.cpp, docs/reports/native-menu-a5-reset.md
