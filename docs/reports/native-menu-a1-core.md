# Native menu A1 — shared menu core extraction (ch 72)

Lane: A1 (P0). Single-writer token held for `menu_native.cpp`, `menu_internal.h`,
`menu_native_bridge.cpp`, `menu_native.h`, `build/skygfx.vcxproj(.filters)`.
No other lane ran concurrently; file mtimes checked before edits.

## Result

- New ImGui-free core: `src/core/menu_core.h` (7,740 B, 138 lines) +
  `src/core/menu_core.cpp` (25,972 B, 637 lines). No ImGui/Windows/D3D include
  directives; core TU includes only `menu_core.h`, `skygfx.h` (Config layout),
  `<stdio.h>`, `<string.h>`.
- ImGui + native + bridge consume the core. ImGui strings/defaults and current
  native strings are byte-identical (harness: 62,364 comparisons, 0 failures).
- Build green: `python tools/fast_build.py --fastest` exit 0; 96 shaders
  up-to-date / 0 failed; ASI deployed 2,971,648 bytes, mtime 2026-12-25 16:23:25 UTC.

## What moved / published (`menu_core.h`)

| Concern | Core symbol | Notes |
|---|---|---|
| Row kinds (12) | `enum RowKind` (RK_BOOL..RK_INIINT) | Moved from `menu_internal.h:37-50`, values unchanged |
| Gate bits (24) | `enum RowGate : unsigned` | Moved from `menu_settings.cpp:13-39` |
| Semantic edit kind | `enum MenuRowEditKind { MERK_READ_ONLY..MERK_NOISEQ, MERK_COUNT }` | Replaces native `NativeRowEditKind`; `menu_native.h` aliases `NativeRowEditKind` = `MenuRowEditKind` and keeps `NREK_*` value aliases for A2 |
| Grey predicate | `MenuCore_RowIsGrey(RowKind)` | Same 5-kind grey set (`:2243-2247`) |
| Edit kind | `MenuCore_RowEditKind(kind, ptr)` | Grey or (`kind!=RK_NOISEQ && !ptr`) -> READ_ONLY |
| Gate ownership | `MenuCore_RowGatesFor(key)` | `RowGatesFor` + key lists moved verbatim |
| Hard override | `MenuCore_HardOverride(gate, cfg, eff, effSize, why)` | Config is an explicit param; exact colourFilter/PBR reason text preserved |
| Enum lookup | `MenuCore_EnumNameAt(names, i)` | Exact copy, bounded scan to terminator |
| ImGui value | `MenuCore_FormatImGui(kind,key,ptr,names,base,buf,n)` | Exact `RowValueStr` reproduction |
| Native value | `MenuCore_FormatNative(..., bool* outReadOnly)` | BOOL/BOOL8/MASK -> ON/OFF, ENUM -> name only, other kinds = ImGui string, read-only appends `" [RO]"` |
| Default string | `MenuCore_FormatDefault(kind,names,base,d,buf,n)` | Exact `RowDefaultStr` reproduction |
| Defaults table | `MenuCore_DefaultValue(key,out)`, `MenuCore_KeyDefaults(&count)` | `kKeyDefaults` moved verbatim; `KeyDefault` struct in core |
| Steps | `MenuCore_StepFor(MERK_FLOAT/MERK_INT, key, lo, hi)` | 4 float + 10 int key overrides + original range fallbacks moved verbatim |

Published receipt counts (compile-time `static_assert` checked): `kinds=12`,
`gates=24`, `step_overrides=14`. `RowKind`/`RowGate` are checked against
`MENUCORE_KIND_COUNT`/`MENUCORE_GATE_COUNT`; step tables sum to
`MENUCORE_STEP_OVERRIDE_COUNT`.

`SettingRow` (and PresetChoice/ReflectionField/IvGradeMaskBit/MenuSection) stay
in `menu_internal.h`, which now `#include "menu_core.h"` and keeps the full
`SettingRow` layout unchanged (including `unsigned gate`). Core predicates take
row fields explicitly so the core stays free of the ImGui-coupled header.

## Changes by file

| File | Change | Diff vs pre-lane snapshot |
|---|---|---|
| `src/core/menu_core.h` | NEW | 138 lines |
| `src/core/menu_core.cpp` | NEW | 637 lines |
| `src/core/menu_internal.h` | Includes `menu_core.h`; `RowKind` enum removed (now in core); `SettingRow` kept | +5 / -14 |
| `src/core/menu_settings.cpp` | `RowGate` enum + `RowGatesFor` moved; `kKeyDefaults` moved; `RowValueStr`, `RowDefaultStr`, `RowDefaultValue`, `RowHardOverride`, `RowIsGrey`, `EnumNameAt` are thin wrappers over core; `RowInactiveReason`/reset logic untouched; local `KeyInList` kept for `CoverageGroupIndex` | +16 / -432 (130,109 -> 110,568 B) |
| `src/core/menu_rows.cpp` | No edit required; consumes core through the existing `Row*` wrappers declared in `menu_internal.h` | +0 / -0 |
| `src/core/menu_native.h` | Includes `menu_core.h`; `NativeRowEditKind` is `typedef MenuRowEditKind` + `NREK_*` value aliases; adds C ABI `NativeBridge_RowFormatNative(row,buf,n)` (returns 1 if RO) over `MenuCore_FormatNative` for A2 | +20 / -12 |
| `src/core/menu_native_bridge.cpp` | `NativeBridge_RowEditKind` -> `MenuCore_RowEditKind`; `NativeBridge_RowValueStr` -> `MenuCore_FormatImGui`; adds `NativeBridge_RowFormatNative`; C ABI names kept | +13 / -14 |
| `src/core/menu_native.cpp` | Include `menu_core.h`; local `KeyStep`/`kFloatKeySteps`/`kIntKeySteps`/`LookupKeyStep` deleted; `FloatStepForRow`/`IntStepForRow` are forwarders to `MenuCore_StepFor`; one-shot receipt added in `NativeMenu_Install` | +10 / -44 |
| `build/skygfx.vcxproj` | `ClInclude` menu_core.h, `ClCompile` menu_core.cpp (hand edit, no premake) | +2 / -0 |
| `build/skygfx.vcxproj.filters` | Same two entries under `src` filter (hand edit) | +6 / -0 |
| `docs/reports/native-menu-a1-core.md` | This report | — |

`menu_native.cpp` never includes `menu_internal.h`; its only include additions
are `menu_core.h` (also via `menu_native.h`). `NativeBridge_RowValueStr` keeps
the ImGui string (so existing `FormatRowValue` fallbacks stay identical);
`NativeBridge_RowFormatNative` exposes the new native presentation without
changing any current native output.

## Receipt

One-shot in `NativeMenu_Install` (`..\src\core\menu_native.cpp`), after the
install guard, before the ADV table precheck, via `dbglog_first`:

```
[NativeMenu] core init kinds=12 gates=24 step_overrides=14
```

`dbglog_first` tag is `NativeMenu.coreInit` (chosen because the original
`NativeMenu.core_init` hash collided with existing `corona_draw_first` in the
64-slot one-shot table). Counts are emitted from the published enum constants
(12/24/14), matching the real tables. No per-frame logging added; existing
`[NativeMenu] stage2b installed` unchanged.

## Golden evidence (ImGui + native strings unchanged)

Temp harness outside the repo
(`C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\a1_harness`, not added to
project; generated `harness.cpp` embeds verbatim pre-lane functions extracted
from the saved source snapshot and links against the new `menu_core.cpp` with
a minimal stub `skygfx.h`). Result saved at
`...\a1_golden\golden_result.txt`:

```
gate keys tested=1095
HARNESS CASES=62364 FAIL=0
```

Coverage compared old vs new byte-for-byte:
- `RowValueStr`/`MenuCore_FormatImGui`: all 12 `RowKind`s, BOOL/BOOL8/INT/FLOAT
  value grids, MASK on/off/null, ENUM across 7 real/synthetic name tables for
  values -3..20 with base 0/-1/-5 and NULL names, `gamePreset` static special
  case for -2..20, STATIC/STATICF/STATICB with/without ptr, NONE, INIINT
  (including NULL key), NOISEQ q=-1..7; each also at 16-byte buffer.
- `FormatRowValue`+`AppendReadOnlyMarker` vs `MenuCore_FormatNative`: same row
  matrix at 128-byte and 8-byte buffers, plus read-only flag equality.
- `RowDefaultStr`/`MenuCore_FormatDefault`: every key in `kKeyDefaults` across
  12 kinds (128-byte and 8-byte buffers).
- `kKeyDefaults`: count, key order, values (100,000x-scaled compare), lookup
  hits for every key, absent keys, NULL key/out.
- `RowGatesFor`/`MenuCore_RowGatesFor`: 1,095 unique string literals extracted
  from pre-lane `menu_settings.cpp` (all keys/labels) + NULL -> 0 mismatches.
- `RowHardOverride`/`MenuCore_HardOverride`: gate grid x pipeline/buildingPipe
  completely 4x4 x NULL config x buffer sizes 0/1/8/64 x eff NULL/NULL-why;
  exact bool, eff string, and colourFilter/PBR reason string.
- Steps: `FloatStepForRow`/`IntStepForRow` vs `MenuCore_StepFor`: all 1,095
  literals + 14 override keys + NULL key across 20 (lo,hi) ranges; float
  bit-exact.
- `EnumNameAt` direct over 7 tables x -3..20.
- Excluded: ENUM row with `ptr==NULL` (old `RowValueStr` dereferences it;
  no such row exists in the registry — verified no live-kind row with NULL
  ptr). Core returns `n/a` safely instead of faulting.

## Validation

Game process check (before builds):
`MSYS2_ARG_CONV_EXCL='*' tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH`
-> `INFO: No tasks are running which match the specified criteria.` (exit 0).

Disk: `df -h /e` -> 112G size, 3.4G available (>500 MB floor).

Command: `python tools/fast_build.py --fastest` (run 3 times: first failed on
my missed `KeyInList` restore, second succeeded, third after the one-shot tag
rename succeeded; final output):
- exit code 0
- shaders: `0 compiled, 96 up-to-date, 0 failed`
- MSBuild Release|Win32 incremental success, no new warnings observed in touched TUs
- Deploy: `E:\games\gtasa_skygfx_plus\skygfx.asi` 2,971,648 bytes
  mtime 2026-12-25 16:23:25.896 UTC (sha256 prefix 2cc293d4cfd9c935; size grew
  +512 B vs pre-lane 2,971,136 B)
- Binary greps: `stage2b installed` present; `[NativeMenu]` present;
  `core init kinds=` present; `step_overrides=` present.

Errors encountered verbatim (fixed before final run):
- `src\core\menu_settings.cpp(1756,5): error C3861: 'KeyInList': identifier not found`
  (restored local `KeyInList` in `menu_settings.cpp` for `CoverageGroupIndex`).
- No errors in final two builds.

## Hardening pass

- No allocations/COM in core; only caller buffers + static read-only tables;
  no new mutable statics; no pointer retained across calls.
- All formatting via bounded `snprintf` with explicit `buf[n-1]='\0'`; buffer
  null/`n<=0` guarded in every core function; `outSize<=0` guarded.
- Null checks on kind/ptr/key/names/out/keyDefaults; `MenuCore_EnumNameAt`
  scans to terminator (no OOB read); `MASK` null-ptr safe; live kinds with
  null ptr return `n/a` in core instead of faulting.
- No Config writes anywhere in core (`ReadCurrentIniInt`/`menuGetNoiseQuality`
  are read-only; hard override only reads Config fields).
- SEH remains in callers (`FormatRowValue` still has its `__try/__except` and
  `?` fallback; bridge accessors do not add SEH); core adds none.
- Tables size-checked: `static_assert` on `RowKind` count, `RowGate` top bit,
  `MenuRowEditKind` count, and step override count == 14; `KeyDefaults` lookup
  bounded by `sizeof`; enum scan bounded.
- `legacyFaithful` untouched; no shader/resource changes; no unrelated files
  edited; `premake5.lua` never run.
- `dbglog_first` tag collision checked across all existing one-shot tags
  (`NativeMenu.coreInit` has none).

## Rollback

Pre-lane snapshot (byte-exact, taken before any edit):
`C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\a1_golden\before\` containing
`menu_settings.cpp`, `menu_native.cpp`, `menu_rows.cpp`, `menu_internal.h`,
`menu_native.h`, `menu_native_bridge.cpp`, `skygfx.vcxproj`,
`skygfx.vcxproj.filters`, plus `sha256.txt` (note: several native/menu files
had pre-lane uncommitted changes at 15:12 UTC, so restore from this snapshot,
not from git HEAD).

To roll back A1: delete `src/core/menu_core.h` and `src/core/menu_core.cpp`;
copy the 8 snapshot files back over the repo paths (removes project entries and
restores all wrapper/original bodies); rebuild `python tools/fast_build.py --fastest`
and verify ASI bytes/mtime + `stage2b installed`. `menu_rows.cpp` was not
modified. Core state is memory-only; no INI/config/persistent state was
introduced by this lane.

## Handoff

Single-writer lock released by A1 for the next P1 lane (A2). A2 can: include
`menu_core.h`; delete `NREK_*` aliases/`NativeRowEditKind` typedef and the
native `FormatRowValue`/step forwarding wrappers; replace `FormatRowValue` with
`NativeBridge_RowFormatNative` (or core calls); use `MenuCore_StepFor` directly;
emit `[NativeMenu] core adopt edit_kinds=8 steps=14`.

Fix type: native-menu | Duration: 2026-12-25 16:16:45 UTC – 2026-12-25 16:24:00 UTC | Files: src/core/menu_core.h, src/core/menu_core.cpp, src/core/menu_internal.h, src/core/menu_settings.cpp, src/core/menu_native.h, src/core/menu_native_bridge.cpp, src/core/menu_native.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/native-menu-a1-core.md
