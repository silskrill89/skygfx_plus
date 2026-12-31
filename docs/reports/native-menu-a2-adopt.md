# Native Menu — Agent A2: Native adopts shared core (ch 73)

Fix type: native-menu | lane A2 | single-writer token held for `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h` (plus this report). No other lane running; quiet window verified from mtimes (`menu_native.cpp` 16:23:22Z at start, unchanged at 16:23:50Z).

## Result

Native menu now consumes the A1 shared core for edit-kind, value presentation and edit steps. No duplicate `NREK_*` / `NativeRowEditKind` mirror, no native format switch, no native step tables/forwarders, no native `[RO]` marker helper. Observable behaviour preserved.

## Changes by file

| File | Change |
|---|---|
| `src/core/menu_native.h` | **-11 lines.** Deleted `typedef MenuRowEditKind NativeRowEditKind` and the 8 `NREK_*` value aliases. Only `#include "menu_core.h"` + bridge C ABI remain; `NativeBridge_RowFormatNative` declaration kept (`:36`). |
| `src/core/menu_native_bridge.cpp` | **1 line.** `NativeBridge_RowEditKind` null-row fallback returns `MERK_READ_ONLY` (core enum) instead of `NREK_READ_ONLY` (`:34`); already returned `MenuCore_RowEditKind(r->kind, r->ptr)` directly. No switch mapping existed. |
| `src/core/menu_native.cpp` | Removed `FormatRowValue` kind switch + `AppendReadOnlyMarker`; `FormatRowValue` now calls `NativeBridge_RowFormatNative` (→ `MenuCore_FormatNative`, `:457-471`) and sets `outReadOnly` from its return. Deleted `FloatStepForRow`/`IntStepForRow` forwarders; `ApplySettingEdit` calls `MenuCore_StepFor(MERK_INT/MERK_FLOAT, key, lo, hi)` inline (`:515-516`, `:531-532`). All 13 `NREK_*` uses renamed `MERK_*`. DrawPage no longer re-appends `[RO]` (core owns it); stale-row `"?"` fallback and SEH `"?"` fallback unchanged (`:719-728`). Added one-shot `[NativeMenu] core adopt` receipt (`:1211-1213`). |

Sizes after A2: `menu_native.cpp` 1,238 lines, `menu_native.h` 44 (was 55 at A1 handoff), `menu_native_bridge.cpp` 207.

## Step-by-step (ch 73)

1. **Core include / enum dedupe.** `menu_core.h` included by `menu_native.h:5` and `menu_native.cpp:3`; bridge inherits via `menu_internal.h` + `menu_native.h`. `NREK_*` and `NativeRowEditKind` deleted repo-wide (deployed ASI contains neither string).
2. **FormatRowValue.** Single call to `NativeBridge_RowFormatNative(row, out, outSize)` inside the existing `__try`; bridge returns 1 when read-only and core appends `" [RO]"` under the same `len + 5 < n` guard as the old `AppendReadOnlyMarker`. `outSize <= 0` guarded (`outSize <= 0` early return); buffer always NUL-terminated (`out[outSize-1] = '\0'`). Stale-row `"?"` in `NativeMenu_DrawPage:723-728` untouched; SEH fallback `"?"` (`:467-469`) preserved.
3. **Steps.** Native `KeyStep` tables / `LookupKeyStep` / `FloatStepForRow` / `IntStepForRow` no longer exist in `menu_native.cpp`; only `menu_core.cpp:580-637` defines them (14 overrides asserted there). Range fallbacks intact in `ApplySettingEdit` (`step <= 0 -> 1`; `step <= 1e-7f -> 0.01f`; lo/hi swap; clamp; `floorf(nv/step+0.5f)*step` quantise).
4. **ApplySettingEdit.** Unchanged write order: read value → write via `NativeBridge_RowSetInt/Float` or noise setter → `NativeBridge_FinishRowEdit(row,1)` inside `__try` with `resetValues()` SEH fallback → `PersistConfigAndExtras()` inside `__try` → throttled `[NativeMenu] set key=` receipt formatted with `FormatRowValue`. Same as pre-A2, only `MERK_*` names and inline `MenuCore_StepFor`.
5. **Untouched.** Page model, page stack, hook sites and byte verification (`VerifySiteBytes` at `menu_native.cpp:1083,1100,1116`; install receipts `:1226-1228`), action/type values, `kEditDebounceMs` 200 ms, read-only Accept behaviour (`:951`), slot-4 backup/restore, `stage2b installed ... sections=%d` text byte-identical.
6. **Receipt.** `dbglog_first("NativeMenu.core_adopt")` → `[NativeMenu] core adopt edit_kinds=8 steps=14` (`menu_native.cpp:1211-1213`), emitted once at install after `[NativeMenu] core init`. **Slot key note:** `dbglog_first` hash of `"NativeMenu.coreAdopt"` is slot 25, already used by `ShadowBias` (`main_config.cpp`) and `shadowcontract_stencil_capture_fault`; `"NativeMenu.core_adopt"` hashes to slot 8, which is unused by every `dbglog_first` tag in `src/`, so the receipt cannot be suppressed by an earlier log. Real counts: `edit_kinds=MERK_COUNT=8` (READ_ONLY, BOOL, BOOL8, INT, FLOAT, ENUM, MASK, NOISEQ); `steps=MENUCORE_STEP_OVERRIDE_COUNT=14` (4 float + 10 int, `static_assert` in `menu_core.cpp:599`). No per-frame log added.
7. **Build + inspection.** See below.

## Acceptance greps (deployed ASI `E:\games\gtasa_skygfx_plus\skygfx.asi`, 2,972,672 bytes, 2026-12-25 16:24:35Z)

- `[NativeMenu] core adopt` present (format string `[NativeMenu] core adopt edit_kinds=%d steps=%d`).
- `[NativeMenu] core init` present (`kinds=%d gates=%d step_overrides=%d`).
- `stage2b installed` present (`[NativeMenu] stage2b installed hooks=3 advRow=1 ... sections=%d`).
- `[NativeMenu] set key=` present.
- `NativeMenu.core_adopt` present; `NREK_` and `NativeRowEditKind` absent.

## Smoke test (code inspection — no runtime test, game was not launched)

- **Toggle (BOOL/BOOL8/MASK):** kind = `MERK_BOOL*`/`MERK_MASK`; L/R flips via `RowGetInt`/`RowSetInt`, `FinishRowEdit`, persist, receipt. Presentation via `MenuCore_FormatNative` → `ON`/`OFF`; read-only rows get ImGui string + ` [RO]` and `valueDisabled = true`.
- **Enum:** `MERK_ENUM`; wraps `base + ((v-base)+dir+count)%count`; displays name-only `MenuCore_EnumNameAt` with `FormatImGui` fallback (`"Name (v)"` / `"%d (out of list)"`), byte-identical to old `NativeBridge_RowValueStr` path.
- **Float:** `MERK_FLOAT`; `MenuCore_StepFor` returns per-key overrides (e.g. `heightFogDensity` 0.0005) then range fallback (≤0.1→0.001 … else 1.0, range≤0→0.01); old clamp/quantise retained.
- **Read-only:** `MenuCore_RowEditKind` → `MERK_READ_ONLY`; input path consumes L/R and Accept opens overlay when `config` non-null (`:951-953`, unchanged); never writes.
- **Stale row:** `ResolvePageRow` returns NULL → `"?"` disabled (`:723-728`, unchanged).

## Hardening

Stack buffers only (`valBuf[96]`, `p[MAX_PATH]`); no new allocation; no static mutable state added; every core formatter writes NUL (`buf[n-1]='\0'`) and guards `n <= 0`; `FormatRowValue` guards `out`/`outSize <= 0`; no pointer retained across calls; SEH fences around row read/write (`ApplySettingEdit` `:562-566`), formatting (`:463-469`), DrawPage read (`:719-720`), persist (`:568`) untouched.

## Validation commands

```
$ MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH
INFO: No tasks are running which match the specified criteria.          (exit 0)
$ df -h /e
E: 112G 108G 3.4G 98% /e                                                (>500MB floor)
$ python tools/fast_build.py --fastest
exit 0 (PIPE_EXIT=0, 5.28s)
  Shader Compilation: 0 compiled, 96 up-to-date, 0 failed
  MSBuild Release|Win32 (incremental): Output E:\games\gtasa_skygfx_plus\skygfx.asi (2,972,672 bytes)
  Deploy: ASI already deployed (2,972,672 bytes - post-build)
$ stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
2972672 2026-12-25 16:24:35.928425900 +0000
```
No errors; no retries needed; shaders untouched. (Pre-A2 ASI was 2,971,648 bytes at 16:23:25 UTC.)

## Rollback

Revert the three files to the A1 handoff state (A1 snapshot / orchestrator copy): restore `NativeRowEditKind` typedef + `NREK_*` block in `menu_native.h`, restore `NREK_READ_ONLY` in bridge `:34`, restore old `FormatRowValue`, `AppendReadOnlyMarker`, `FloatStepForRow`/`IntStepForRow`, `MERK_`→`NREK_` uses, remove `NativeMenu.core_adopt` receipt. Core (`menu_core.*`) stays. Rebuild `--fastest`. Current file SHA-256: menu_native.cpp `39ce6fa1…018d`, menu_native.h `5c6963d5…c6c`, menu_native_bridge.cpp `f3979613…2a1`.

Fix type: native-menu | Duration: 2026-12-25T16:23:50Z–2026-12-25T16:24:43Z | Files: src/core/menu_native.h, src/core/menu_native_bridge.cpp, src/core/menu_native.cpp, docs/reports/native-menu-a2-adopt.md
