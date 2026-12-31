# Native menu ADVANCED SETTINGS crash hardening (2026-12-25)

## Lane / scope
- Objective: audit M1/M2/R23 native-menu open path for provable OOB/crash when selecting ADVANCED SETTINGS (screen 27, item 7), add durable step receipts, harden/fix provable faults.
- Scope touched: `src/core/menu_native.cpp`, `docs/reports/native-menu-adv-crash-fix.md` only.

## Evidence (input)
- Crash log `skygfx_dbg_2026-12-25_195022.log` (build 3,203,584, R23/R10): ends `19:50:11.143` after `[TexLookup] miss name=back5..back8,map` (pause-menu background burst) with **no** `[NativeMenu]` line. No `[NativeMenu] page open` receipt.
- Prior `19:48` run on build 3,188,736 navigated native menu fine (DOF rows / page pop DISPLAY / Film grain wave=2).
- Install code: screen 27 item 7 custom row (`action=MENU/5`, target DISPLAY, empty GXT name, align center) handled by `NativeMenu_HandleProcessMenuOptions` -> `OpenNativeRoot(self)`.

## Audit (R23 / M1 / M2)
- MenuNav 7 categories / 30 sections (`MENUNAV_SECTION_COUNT=30`, indices 0..29) self-consistent; SYSTEM = `{1,27,28,29}` bounded by `MenuNav_CategorySectionIndex` (`si < 0 || si >= MENUNAV_SECTION_COUNT => -1`). No hardcoded 29 found.
- `s_menuSections` has 30 entries; `kSectionCount = sizeof(s_menuSections)/sizeof(...)`; bridge bounds-checks every section accessor.
- `g_items[12]` / `g_itemLabels[12][96]`; `AddItem` refuses `>=12`; `BuildRootItems` caps categories to 11 then adds Back (max 8 rows total). `BuildScreenFromItems` clamps `n<=12` and writes a 0xE2-byte `NativeMenuScreen` via `SafeWriteBytes`.
- `SaveSlot4Backup/Slot4ScreenLooksSane/RestoreSlot4Backup` validate FEH_DIS + contiguous non-zero prefix + 12-slot terminator; SEH present on copy.
- `ProcessMenuOptions_Hook` wraps `NativeMenu_HandleProcessMenuOptions` in SEH but on exception falls through to original handler (dangerous if partial state was mutated).

## Provable faults / hardening targets (open path)
1. **`InvalidateMenuOptionCache()`** wrote fixed addresses after only `SafeReadableSpan` (readability probe, not writability) and with **no SEH** around the writes. An AV here is provable-risk on bad/readonly mapping.
2. **`SafeWriteBytes()`** performed `VirtualProtect/memcpy/FlushInstructionCache` with **no SEH** around memcpy; a fault would escape.
3. **`MenuSwitchSideEffects()`** wrote `self->m_ControllerError` (`+0x1AEA`) with **no SEH** and called `g_resetHelperText` without null guard.
4. **`OpenNativeRoot()`** had **no SEH/fail-closed** and **no step receipts**. It also set `g_pageActive=true` before rebuilding/switching screen (stale-reset hazard) and performed raw `self` screen-field writes without SEH. Any AV after partial mutation could be caught by hook SEH and then fall through to orig while page state/slot4 table/screen fields were half-applied (toxic state).
5. **ADVANCED row accept path** read `IsOurAdvRow(scr->m_aItems[7])` without SEH (after span check) and had no accept receipt.

These are provable hardening defects on the exact reported path; the log cannot prove the exact faulting instruction because there was no crash breadcrumb.

## Fixes applied
- Added durable crash breadcrumb `NativeMenu_StepReceipt(step,a,b)`: appends+`FILE_FLAG_WRITE_THROUGH`+`FlushFileBuffers`+close to `skygfx_native_menu_trace.log` next to `asipath`, and also emits `[NativeMenu][STEP] ...` via normal `dbglog`.
- Hardened `InvalidateMenuOptionCache()` with SEH + receipt.
- Hardened `SafeWriteBytes()` with SEH + receipt.
- Hardened `MenuSwitchSideEffects()` with SEH around controller-error write and null-guarded reset-helper call.
- Reworked `OpenNativeRoot()`:
  - step receipts: `enter/backkup.begin/backup.done/fail_closed.no_backup/state_ready/rebuild_done/side_effects_done/screen_switched/ok` (+ `.seh` / `.screen_switch.seh` / `.clock.seh` / `.skin.seh` / `.fail_closed.null_self`).
  - full SEH fail-closed: on fault restores slot4 backup, clears `g_pageActive` and page stack.
  - reorder: rebuild screen table before activation; switch `self` screen fields, then set `g_pageActive=true` (removes stale-reset window where draw hook would see active+wrong screen).
  - guarded `self` screen-field writes and post-open clock/skin/log calls.
- Hardened screen-27 accept handler: SEH around `IsOurAdvRow` read and `AdvRow.accept` receipt before open.

## Build / deploy evidence
- `tasklist | findstr /i gta_sa` => not running.
- `python tools/fast_build.py --fastest` => success.
  - MSBuild Release|Win32 incremental: `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,206,656 bytes)` (8.89s, total 9.52s).
- Deployed ASI string evidence (`E:\games\gtasa_skygfx_plus\skygfx.asi`, 3,206,656 bytes): present = `[NativeMenu][STEP] %s a=%d b=%d`, `OpenNativeRoot.enter/state_ready/rebuild_done/screen_switched/ok/seh/screen_switch.seh/fail_closed.no_backup`, `AdvRow.accept`, `AdvRow.IsOurAdvRow.seh`, `MenuSwitchSideEffects.ctrlErr.seh`, `SafeWriteBytes.seh`, `InvalidateMenuOptionCache.seh`.

## Runtime-unverified / next proof
- No in-game repro run in this lane (cannot launch/drive GTA here). The exact faulting step remains **runtime-unverified** until the user reproduces on the deployed build.
- On repro, collect `skygfx_native_menu_trace.log` (durable step breadcrumbs) and `skygfx_dbg*.log`; last `[NativeMenu][STEP] ...` identifies the failing stage. Expected healthy sequence: `AdvRow.accept` -> `OpenNativeRoot.enter` -> `backup.begin/done` -> `state_ready` -> `rebuild_done` -> `side_effects_done` -> `screen_switched` -> `OpenNativeRoot.ok`.
- If it still crashes before `AdvRow.accept`, fault is in input hook / screen-27 item read path before our accept branch; if after a specific step, that step names the fault domain.
