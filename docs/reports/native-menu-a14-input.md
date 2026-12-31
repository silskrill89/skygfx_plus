# Native Menu A14 — Input polish (ch 85)

Date: 2026-12-25 (UTC). Lane: A14. Scope: chapter 85 (+ ch 13, 15, 68, 93–96, 98).
Single-writer token held for `src/core/menu_native.cpp` (only source file touched;
`menu_native.h`, `menu_native_bridge.cpp`, `menu_internal.h`, `build/skygfx.vcxproj`
untouched — no new bridge ABI or project entries needed).

## Result

Landed and built green. Deployed ASI: **3,037,696 bytes**, mtime **2026-12-25 16:46:01 UTC**
(previous baseline 3,035,136 bytes / 16:44:02 UTC).

## Already satisfied by prior agents (recorded, not re-implemented)

- **200 ms L/R debounce** (`kEditDebounceMs = 200`, `g_lastEditTick`) and **Accept never
  debounced** — existing stage-2b hook path, kept unchanged.
- **Sounds**: zero direct SFX calls (`grep -c "ReportFrontendAudioEvent\|0x506EA0"` = 0 in
  both `menu_native.cpp` and `menu_native_bridge.cpp`). Rows keep the vanilla action/type
  contract in `BuildScreenFromItems` / `AddItem`: setting/message/info/warn rows = action
  102, type 12 (TI_OPTION); More/category/section/action rows = action 5, type 11; Back =
  action 2, type 11. Vanilla `UserInput` supplies move/accept/back sounds. (Group/desc
  SKIP-20 rows belong to A12, not landed yet — N/A.)
- **Engine input only**: no raw input reads (`grep -c
  "GetAsyncKeyState\|IsKeyDown\|IsLeftPressed\|IsRightPressed\|CPad"` = 0); hook consumes
  only `ProcessMenuOptions(self, pressedLR, cancelPressed, acceptPressed)`. Up/Down/Home/
  End/PgUp/PgDn/wheel remain vanilla; L/R on nav rows swallowed; `g_itemCount <= 0`
  delegates to vanilla.
- **ESC/Back routing**: IK_BACK returns false -> vanilla Back action sets `cancelPressed`
  -> `SwitchToNewScreen(-2)` hook pops the stack or calls `ClosePageToAdvanced` (slot-4
  restore + screen 27 item 7). ESC outside the main-menu screen set uses the same GO_BACK
  route. Every page builder adds `IK_BACK` (verified by grep over all builders).
  `PopPageState` / `ClosePageToAdvanced` / `ClearPageStack` already disarm the A4 preset,
  A5 reset and A13 named-config press-twice states on pop/close/stale reset.
- **Row-change confirm reset**: `PresetConfirmCheckRow` / `ResetConfirmCheckRow` /
  `NamedConfirmCheckRow` already disarm press-twice state on row/page change and timeout.

## Implemented

### 1. Repeat acceleration state (ch 85 step 2, ch 68)
- POD statics (`menu_native.cpp`): `g_repeatCount`, `g_repeatLastTick`, `g_repeatDir`,
  `g_repeatItem`, `g_repeatPageType`, `g_repeatPageSection`, `g_repeatStackTop`,
  `g_repeatRowKey[48]`, `g_repeatReceiptStage`; constants `kRepeatFastAfter = 6`,
  `kRepeatFastMult = 4`, `kRepeatCountCap = 100000`, `kRepeatIdleResetMs = 500`.
- Applied inside the existing L/R debounce gate only: for `MERK_INT` / `MERK_FLOAT` rows,
  the first 6 accepted repeats use x1; repeat 7+ uses x4. Other kinds
  (BOOL/BOOL8/MASK/ENUM/NOISEQ, nav rows) never accelerate and reset the repeat state.
- Repeat run requires same page (type/section/stack depth), same item, same row key, same
  direction, within 500 ms idle (release proxy; ch 68). Otherwise starts at count 1.
- `ApplySettingEdit(void* row, int dir, int mult)` now returns the effective step
  magnitude; `mult` is clamped 1..4 and only honoured by INT/FLOAT branches. BOOL/ENUM/
  MASK/NOISEQ ignore it.

### 2. Debounce / repeat reset (ch 85 steps 1, 5, 7; ch 15 `Menu_InputReset`)
- Added `ResetRepeatState()` and `ResetInputState()` (clears `g_lastEditTick`, repeat
  state and the last-seen row/page tracker).
- Called from `ClearPageStack` (open/close/stale reset), `PushPageState` (page open),
  `PopPageState` (Back/ESC pop + root Back), `OpenNativeRoot`, and on row/page change in
  the input handler. Accept, read-only/hard-overridden rows and nav-row L/R also reset the
  repeat run.

### 3. Hook-argument consistency (ch 85 step 4, ch 15)
- Reads the `cancelPressed` pointer (non-null, SEH-fenced). If a cancel is already pending
  on entry, navigation/edit/accept is not processed: repeat is reset, all three press-twice
  confirms are disarmed, and the call delegates to vanilla (no double-pop, correct parent
  cursor via existing pop/close path).
- Accept wins over L/R when both arrive in one call (accept branch runs before L/R).
- Back action keeps returning false so vanilla emits its own sounds and sets
  `cancelPressed`; accept-on-Back is therefore vanilla-identical.

### 4. Receipt (ch 85 step 8, ch 93)
- `LogInputRepeatReceipt`: `[NativeMenu] input repeat key=<key> step=<eff> rep=<n>`
  (`snprintf`-bounded key 44 chars, `%g` step). Emitted only on first engage per row
  (`rep=1`, row change) and on first acceleration (`mult=4`), each gated by
  `dbglog_throttle` (`NativeMenu.input_repeat_row` / `NativeMenu.input_repeat_fast`) and
  a per-row stage flag — bounded, no per-frame/per-row flood. No write in draw.

### 5. Hardening
- Wrap-safe timing: `(DWORD)(now - g_lastEditTick) < kEditDebounceMs` and
  `(DWORD)(now - g_repeatLastTick) <= kRepeatIdleResetMs`.
- Overflow-safe INT step math: 64-bit product/step, `kRepeatCountCap`, `SafeF2I()`
  NaN/out-of-range clamp for lo/hi, 64-bit add then clamp lo/hi.
- FLOAT math: NaN guards on value/step/lo/hi/result, bounded scaled step fallback to base
  step, base-step quantise, lo/hi clamp after quantise.
- Null/SEH guards: `self`, `cancelPressed`, `NativeBridge_RowKey` in `__try`, state reads
  inside the existing SEH-fenced handler; `g_itemCount <= 0` still delegates; no heap, no
  timers, fixed POD statics, no static leaks. Existing receipts/hooks/action/type values,
  `legacyFaithful`, vanilla navigation untouched.

## Files changed

- `src/core/menu_native.cpp` — repeat constants/statics, `ResetRepeatState`/
  `ResetInputState`, `SafeF2I`, `ApplySettingEdit` mult + return, `LogInputRepeatReceipt`,
  handler repeat/cancel/reset logic.
- `docs/reports/native-menu-a14-input.md` — this report.
- `src/core/menu_native.h`, `src/core/menu_native_bridge.cpp`, `src/core/menu_internal.h`,
  `build/skygfx.vcxproj` — untouched (no ABI/project change required).
- `menu_core.*`, `menu_settings.cpp`, `menu_rows.cpp`, `menu_presets.cpp`,
  `menu_sections.cpp`, `debugmenu_ui.cpp` — untouched.

## Validation

```
$ date -u
Fri Dec 25 16:44:33 UTC 2026
$ MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH
INFO: No tasks are running which match the specified criteria.
$ df -h /e | tail -1
E:              112G  108G  3.4G  98% /e
$ python tools/fast_build.py --fastest   # exit 0
  Compiling 96 shaders with 16 workers...
  0 compiled, 96 up-to-date, 0 failed
  Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,037,696 bytes)
  ASI already deployed (3,037,696 bytes - post-build)
$ stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
3037696 2026-12-25 16:46:01.485446400 +0000
$ grep -a -o 'stage2b installed' .../skygfx.asi | head -1
stage2b installed
$ grep -a -o '[NativeMenu] input repeat' .../skygfx.asi | head -2
[NativeMenu] input repeat
$ grep -a -o 'input repeat key=%s step=%g rep=%d' .../skygfx.asi | head -1
input repeat key=%s step=%g rep=%d
$ grep -c 'ReportFrontendAudioEvent\|0x506EA0' src/core/menu_native.cpp src/core/menu_native_bridge.cpp
0 / 0
$ grep -c 'GetAsyncKeyState\|IsKeyDown\|IsLeftPressed\|IsRightPressed\|CPad' src/core/menu_native.cpp
0
```

- Build exit code: **0**; shaders 96 up-to-date / 0 failed; MSBuild Release|Win32
  incremental green; deployed ASI fresh. No transient-lock retry needed.
- Skips: no `--check-shaders` (shaders untouched), no in-game runtime test (game not
  running; not launched by this lane). Manual check suggested: hold L/R on an INT/FLOAT
  row -> 6 steps at x1 then x4 within 200 ms gate; `skygfx_dbg.log` shows
  `[NativeMenu] input repeat key=... step=... rep=...` once on row entry and once on first
  acceleration; BOOL/ENUM/MASK/NOISEQ do not accelerate; Back/ESC from section/root
  returns to parent cursor / ADVANCED row 7; press-twice confirm disarms on cancel.

## Rollback

Restore the A14 hunks in `src/core/menu_native.cpp` (repeat constants/statics,
`ResetRepeatState`/`ResetInputState` calls, `SafeF2I`, `ApplySettingEdit` mult/return,
`LogInputRepeatReceipt`, handler repeat/cancel logic). The 200 ms debounce path remains the
fallback; no INI/config/project migration.

Fix type: native-menu | Duration: 16:44:33–16:46:09 UTC (2026-12-25) | Files: src/core/menu_native.cpp, docs/reports/native-menu-a14-input.md
