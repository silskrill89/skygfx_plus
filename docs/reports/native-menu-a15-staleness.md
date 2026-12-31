# Native Menu A15 — Page staleness / rebuild + slot-4 integrity guards (ch 86)

Date: 2026-12-25 (UTC). Lane: A15. Scope: chapter 86 (+ ch 13, 16, 17, 69, 93–96, 98).
Single-writer token held for `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`,
`src/core/menu_native.h`, `src/core/menu_internal.h`, `build/skygfx.vcxproj`.
Files actually modified: `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`,
`docs/reports/native-menu-a15-staleness.md`. `menu_native.h`, `menu_internal.h` and
`build/skygfx.vcxproj` untouched (no new bridge ABI, no project entries needed;
`vcxproj` already shows pre-existing earlier-lane modifications in `git diff`).

## Result

Landed and built green. Deployed ASI: **3,041,280 bytes**, mtime **2026-12-25 16:47:37 UTC**
(previous baseline 3,037,696 bytes / 16:46:01 UTC). Build exit 0, 96 shaders up-to-date /
0 failed, 3 hooks installed (`stage2b installed` string present in deployed binary).

## Already satisfied by prior agents (recorded, not re-implemented)

- `ResolvePageRow` key guard (`menu_native.cpp`): mismatched registry key returns NULL;
  draw shows `?` with disabled value; input consumes the event (now also rebuilds after
  the event, see below); never get/set on a mismatched row.
- Slot-4 screen geometry / static asserts (`sizeof(NativeMenuItem)==0x12`,
  `sizeof(NativeMenuScreen)==0xE2`), `SafeWriteBytes`, `InvalidateMenuOptionCache`
  (`0x8CDFF0` / `0xBA8269`) already called from `BuildScreenFromItems`,
  `RestoreSlot4Backup`, `ApplyAdvancedRowEdit`, `RestoreAdvancedTable`.
- Restore on non-GO_BACK `SwitchToNewScreen`, GO_BACK root close (`ClosePageToAdvanced`),
  and stale-screen paths in draw/input/switch hooks; page flag `g_pageActive`; stack clear
  on close/stale; press-twice confirm disarm on pop/close/stale (`ClearPageStack`).
- `SwitchToNewScreen` prologue side effects (`MenuSwitchSideEffects`), hook byte
  verification and fail-closed install, ADV table sanity (`AdvancedScreenLooksSane`).
- Reload INI (`IK_RELOAD`) already calls `reloadAllInis()` then `RebuildPage()`; named
  config load (`NativeBridge_CfgLoadNamed` → `loadConfigFile`) pops and rebuilds.

## Implemented (ch 86)

### 1. Page staleness token + in-place rebuild (step 1)
- New POD statics: `g_pageConfig` (live `config` pointer), `g_pageRowCountAtBuild`,
  `g_pageSectionCountAtBuild`, `g_pageConfigSlotAtBuild` (`currentConfig`).
- `CapturePageToken()` runs at the end of every `RebuildPage()` (both success and SEH
  fallback path); SEH-fenced; on fault records `-1` counts.
- `PageTokenReason()` compares live `config`, `NativeBridge_RowCount()`,
  `NativeBridge_SectionCount()`, `currentConfig`; returns 0/1 config/2 rows/3 sections/4
  slot; a registry fault returns 0 (never loops on a persistent fault).
- `EnsurePageFresh()` is called at the top of `NativeMenu_DrawPage`, at the top of the
  active-screen-4 block in `NativeMenu_HandleProcessMenuOptions` (before reading
  `g_items` / clamping the cursor), and in `SwitchToNewScreen_Hook` before GO_BACK pop.
  On a token change it clears the three press-twice confirm states, resets input state,
  validates the stack against live tables, calls `RebuildPage()` in place (labels/breadcrumbs/
  title re-derived by the builder), emits change-only throttled receipt
  `[NativeMenu] page rebuild reason=config|rows|sections|slot`, and returns true.
  Callers clamp the cursor: input hook re-uses `ClampItemIndex` on the rebuilt
  `g_itemCount`; draw clamps a local copy (no write in draw).
- `ValidatePageStackForLiveTables()`: any PT_SECTION/PT_CATEGORY stack entry whose
  section/category no longer exists collapses the stack to ROOT (safe page).
- `ResolvePageRow` mismatch in the setting-row edit path now consumes the event and calls
  `RebuildPage()` (`?` in draw on the mismatch frame, rebuild after the event).
- Draw-triggered rebuild happens only as state repair after a token mismatch; it never
  writes Config/INI (only the bounded slot-4 page table via `BuildScreenFromItems`).

### 2. Slot-4 integrity (steps 3–4)
- `Slot4ScreenLooksSane(const NativeMenuScreen*)`: SEH-fenced, `SafeReadableSpan`
  checked; requires title `FEH_DIS` (7 bytes) and a contiguous non-zero
  `m_nActionType` item prefix terminated by zero slots (used >= 1). Applied to both the
  live slot-4 table and the backup buffer.
- `SaveSlot4Backup()`: refuses when `g_pageActive`; refuses to overwrite an existing
  valid backup (`s_slot4BackupValid && Slot4ScreenLooksSane(backup)`); only saves when
  the live slot-4 screen is sane (`FEH_DIS` layout); backup copy + re-validation inside
  SEH; emits one-shot `[NativeMenu] slot4 backup valid=1 title=FEH_DIS` or
  `valid=0 reason=layout|copy`.
- `OpenNativeRoot()` fails closed: if no valid backup exists after `SaveSlot4Backup()`,
  it returns without switching the screen (slot 4 is never rewritten without a backup).
- `RestoreSlot4Backup()`: validates backup title/terminators before any write
  (`SafeReadableSpan`/`Slot4ScreenLooksSane`), writes via `SafeWriteBytes`, verifies
  byte equality (SEH-fenced `memcmp`), invalidates the menu option cache on every path
  (no backup, bad backup, write ok, write fail), clears `g_pageActive` and the page stack
  (and confirm/input state via `ClearPageStack`), logs `slot4 restore ok=1 diff=0`
  (throttled) or `slot4 restore ok=0` (via `dbglog_first`, never throttled away; once
  per reason).
- Display prefs→display AA/video copy: `ApplyDisplayPrefsCopyOnce(self)` guarded by the
  `s_displayCopyDone` page-session flag (reset in `OpenNativeRoot`), SEH-fenced, only
  called while leaving DISPLAY in `ClosePageToAdvanced` and in the stale-reset path;
  the non-GO_BACK switch path leaves the copy to the original `SwitchToNewScreen`
  (vanilla does it once there).
- `StaleResetPage(self, screen)`: unified stale-screen cleanup in input stale branch,
  draw-hook safety branch and switch-hook stale branch — restore slot 4, prefs copy
  once, drop page state, throttled state-change receipt
  `[NativeMenu] stale reset screen=<n>`. Never rewrites the current screen field back
  to 4 (restore touches only the slot-4 table bytes).

### 3. Bridge hardening (step 3/hardening)
- `NativeBridge_RowCount()` now SEH-fenced (returns -1 on fault; token compare treats
  negative as no signal).
- `NativeBridge_RowAt()` SEH-fenced, index validated before dereference.

## Receipts (ch 93, bounded, change/action only)

- `[NativeMenu] page rebuild reason=config|rows|sections|slot` — change only,
  `dbglog_throttle("NativeMenu.page_rebuild")`.
- `[NativeMenu] slot4 backup valid=1 title=FEH_DIS` / `valid=0 reason=...` — one-shot
  (`dbglog_first`).
- `[NativeMenu] slot4 restore ok=0` (+reason) — one-shot, not throttled; `ok=1 diff=0` —
  throttled (`NativeMenu.slot4_restore_ok`).
- `[NativeMenu] stale reset screen=<n>` — state change, throttled.
- Existing receipts/hooks/action-type values untouched; no new per-frame/per-row logs.

## Hardening pass

- SEH fences added on: `Slot4ScreenLooksSane`, `SaveSlot4Backup` copy/re-validate,
  `RestoreSlot4Backup` read-back verify, `ApplyDisplayPrefsCopyOnce`, `CapturePageToken`,
  `PageTokenReason`, `EnsurePageFresh` stack validation, bridge `RowCount`/`RowAt`.
- Index clamps: stack iteration clamped to 16, section/category checked against live
  counts / `kCatCount`, draw cursor clamped, input cursor clamped after rebuild.
- Null guards: `self`, `config` pointer compare only, `scr` checked before span read,
  backup pointer non-null before sanity check.
- No heap, no STL, no static growth: only POD statics + bounded stack buffers;
  `snprintf`/bounded copies unchanged.
- Safe restore on every exit path: close (`ClosePageToAdvanced`), GO_BACK pop-to-root,
  non-GO_BACK switch, input stale branch, draw safety branch, switch stale branch.
- No writes outside slot-4 rows / backup; `0xE2` layout and trailing zero slots
  preserved; legacyFaithful untouched; vanilla navigation unchanged (except fail-closed
  open when slot-4 backup is not valid/sane).

## Validation (ch 98)

- `tasklist | grep -i gta_sa` → `no gta_sa` (before build and after deploy).
- `df -h /e` → `E: 112G size, 3.4G avail (98%)` — >500 MB floor OK.
- `python tools/fast_build.py --fastest` → exit 0; shaders `0 compiled, 96 up-to-date,
  0 failed`; MSBuild Release|Win32 incremental OK; deploy `ASI already deployed
  (3,041,280 bytes - post-build)`.
- `stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi` →
  `3041280 2026-12-25 16:47:37.678895400 +0000`.
- Deployed-binary string greps: `stage2b installed`, `[NativeMenu] page rebuild
  reason=%s`, `slot4 backup valid=1 title=FEH_DIS`, `slot4 restore ok=1`,
  `stale reset screen=%d` all present.
- No build retries needed; no errors.

## Runtime test status (static evidence only)

The chapter's runtime tests (config slot switch while page open, F11/Reload INI with page
open, open/close root 10×, ESC at root/section, no `?`, no leftover SkyGFX screen) were
**not executed** — the game was not launched in this lane. Static evidence: token compare
and rebuild hooks are in draw/input/switch paths; restore+invalidate runs on every exit
path; receipts exist in the deployed binary. Orchestrator/in-game verification still
needed per ch 92.

Fix type: native-menu | Duration: 2026-12-25 16:46:25 – 2026-12-25 16:47:47 (UTC) | Files: src/core/menu_native.cpp, src/core/menu_native_bridge.cpp, docs/reports/native-menu-a15-staleness.md
