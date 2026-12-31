# Native Menu — Agent A4: Presets page (ch 75)

Fix type: native-menu | lane A4 | single-writer token held for `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`, `src/core/menu_internal.h`, `build/skygfx.vcxproj` (only `menu_native.cpp`, `menu_native_bridge.cpp`, `menu_native.h` edited; `menu_internal.h` and `build/skygfx.vcxproj` untouched; no other lane running; quiet window: mtimes 16:28:39Z–16:30:09Z at start, first edit 16:31:4xZ).

## Result

Tools & Config now has `Presets` → a paginated 17-row preset browser (10/page when >11 + More + Back) with `(current)` on `config->preset`, a details/confirm page (pipes/filter/grade summary, apply warning, data-driven restart warning, overlay fallback, Back), press-twice-within-2 s confirm (first Accept never applies), apply via the exact ImGui sequence (`ApplyPreset` → `resetValues` → `derivePipelineFromPipes`) and persistence only after confirm. Existing receipts/hooks/action-type values, `menu_core.*`, `menu_presets.cpp`, preset tables and `legacyFaithful` untouched.

## Changes by file

- `src/core/menu_native_bridge.cpp` (**+176 lines, 565 → 741**):
  1. Declares `extern void derivePipelineFromPipes(Config *c);` like `debugmenu_ui.cpp:59`.
  2. `NativeBridge_PresetCount` (`NUM_PRESETS`), `NativeBridge_PresetName(idx)` (bounds-checked, SEH-fenced).
  3. `NativeBridge_PresetSummary(idx, building, vehicle, filter, grade, ssao, trails)` — maps `presetConfigs[idx]` columns through bounded NULL-terminated `s_buildNames/s_vehNames/s_cfNames` lookups (cap 16), seeds/clears all outputs, SEH-fenced, returns 0 on out-of-range/fault.
  4. `NativeBridge_PresetNeedsRestart(idx, keys, n)` — intersects `kPresetColumnKeys[]` with the restart-owned key set (`BridgeRowNeedsRestart`, same 13 keys as `menu_rows.cpp:268-283`); `ApplyVanillaBaseline` (Vanilla / Vanilla+QoL only) also writes `Config::treeWind`, which is restart-owned, so those two report `treeWind`; all other presets return 0 (live-only, no restart claimed). Comma-joined list bounded, no partial key append.
  5. `NativeBridge_PresetApply(idx)` — null config / out-of-range returns 0 with **no write**; re-validates `presetNames[idx]` vs `presetConfigs[idx].name`; runs `ApplyPreset(config, idx); resetValues(); derivePipelineFromPipes(config);` inside `__try/__except(EXCEPTION_EXECUTE_HANDLER)`; on fault logs `[NativeMenu] preset_seh preset=%d`, runs `resetValues()` under nested SEH and returns 0 so caller skips persist.
- `src/core/menu_native.h` (**+24 lines, 76 → 100**): declares the five `NativeBridge_Preset*` accessors in the existing `extern "C"` block.
- `src/core/menu_native.cpp` (**+365 lines, 1545 → 1910**):
  1. `PageType` gained `PT_PRESETS` (list) and `PT_PRESET_DETAILS` (details/confirm); `ItemKind` gained `IK_OPEN_PRESETS`, `IK_PRESET_ROW`, `IK_PRESET_APPLY`, `IK_PAGE_INFO`, `IK_PRESET_WARN` (appended: existing numeric values untouched).
  2. `BuildToolsItems`: `Presets` (`IK_OPEN_PRESETS`) added first, then existing `Save INI`, `Open overlay (full)`, `Back` (Tools page now 4 rows, Back Y=190).
  3. `BuildPresetListItems`: title `SkyGFX+ - Presets`; all `NativeBridge_PresetCount()` (17) names in shipped order; pagination: remaining > 11 → 10 content rows + `More >` (rowIndex = next offset, parentItem = More row) + `Back`; else all remaining + `Back`. Page 1 = idx 0–9 + More + Back (12 items), page 2 = idx 10–16 (7) + Back (8 items). Row whose index equals `config->preset` gets `" (current)"` appended in a bounded per-slot label buffer (64 B); `config==NULL` → marker suppressed (`cur=-1`), no write.
  4. `BuildPresetDetailItems`: title `SkyGFX+ - Preset`, 11 rows: `Apply <name>` (`IK_PRESET_APPLY`), warning row (`IK_PRESET_WARN`), `Building pipe`, `Vehicle pipe`, `Colour filter`, `IV grade`, `SSAO`, `VCS trails` (`IK_PAGE_INFO`, values from `NativeBridge_PresetSummary` in bounded slot buffers), `Restart` (`required: <keys>` only when `NativeBridge_PresetNeedsRestart` returns 1, else `not required (live apply)`), `Open overlay (presets & config)` (`IK_OPEN_OVERLAY`), `Back`.
  5. Accept flow (`HandleAcceptOnItem`): `IK_PRESET_ROW` validates idx/name, pushes `PT_PRESET_DETAILS` (section = preset idx, parentItem = row) only if stack has room, clears confirm, logs throttled `[NativeMenu] preset details name=%s idx=%d current=%d`. `IK_PRESET_APPLY` arm/confirm: first Accept (or expired window) only arms static POD `PresetConfirmState {armed, idx, row, tick, name[48]}` (no apply, no persist); second Accept within 2000 ms re-validates idx bounds + name identity (`strcmp` against armed name under SEH), clears confirm, calls `NativeBridge_PresetApply(idx)`, then (only if it returned 1) `PersistConfigAndExtras()` (`IniPathForSlot + saveConfigTo + NativeBridge_MenuWriteMissingIniKeys`) under SEH and throttled `[NativeMenu] set key=preset value=<name>(<idx>)`; then pops back to the preset list with cursor on the applied row (parentItem clamped). `IK_MORE` unchanged reuses the generic list pager. `IK_PAGE_INFO`/`IK_PRESET_WARN` consume Accept; `IK_OPEN_OVERLAY` clears confirm then sets `debugMenuOpen=1`; `IK_BACK` returns false so vanilla GO_BACK pops.
  6. Confirm state lifecycle: `ClearPresetConfirm()` in `ClearPageStack()` (root open, close, stale-screen reset, any screen switch) and on successful `PopPageState()` (Back/ESC); `PresetConfirmCheckRow(item, CurPage())` at the top of display-page input: expired window → clear; row change / page change / different preset → clear (timer resets). Draw derives armed visuals read-only from state+tick (`[press again]` on the Apply row; `Press Apply again within 2 s to confirm` on the warning row). `PresetConfirmArmed` never applies; L/R is swallowed on preset nav/apply rows (never applies on L/R).
  7. Draw/geometry: `IK_PAGE_INFO`/`IK_PRESET_WARN` use the existing left row geometry (action 102 / type 12 / X=57); `IK_PRESET_ROW`/`IK_PRESET_APPLY`/`IK_OPEN_PRESETS` use the existing centred menu row geometry (action 5 / type 11 / X=320); `IK_PAGE_INFO` right values drawn via `DrawMenuRow`'s existing right column; `BuildCrumbs` maps `PT_PRESETS → Presets`, `PT_PRESET_DETAILS → Preset`.
- `src/core/menu_internal.h`, `build/skygfx.vcxproj`: **unchanged**.

## Inspection test (code inspection only — game not launched)

All 17 preset rows (shipped order, from `presets_table.cpp:4-23` via `NativeBridge_PresetName`; page 1 = 0–9, page 2 = 10–16):

| idx | Name | Page/slot | Summary (building/vehicle/filter, grade/ssao/trails) | Restart row |
|---|---|---|---|---|
| 0 | III PS2 | p1/0 | PS2 / PS2 / III, OFF/OFF/OFF | not required (live apply) |
| 1 | III Xbox | p1/1 | Xbox / PS2 / III, OFF/OFF/OFF | not required (live apply) |
| 2 | III PC | p1/2 | Xbox / PC / III, OFF/OFF/OFF | not required (live apply) |
| 3 | VC PS2 | p1/3 | PS2 / PS2 / VC, OFF/OFF/OFF | not required (live apply) |
| 4 | VC Xbox | p1/4 | Xbox / PS2 / VC, OFF/OFF/OFF | not required (live apply) |
| 5 | VC PC | p1/5 | Xbox / PC / VC, OFF/OFF/OFF | not required (live apply) |
| 6 | SA PS2 | p1/6 | PS2 / PS2 / PS2, OFF/OFF/OFF | not required (live apply) |
| 7 | SA Xbox | p1/7 | Xbox / Xbox / PC, OFF/OFF/OFF | not required (live apply) |
| 8 | SA PC | p1/8 | Xbox / PC / PC, OFF/OFF/OFF | not required (live apply) |
| 9 | LCS PS2 | p1/9 | PS2 / LCS / VCS, OFF/OFF/OFF | not required (live apply) |
| 10 | VCS PS2 | p2/0 | PS2 / VCS / VCS, OFF/OFF/ON | not required (live apply) |
| 11 | IV Xbox 360 | p2/1 | GTAIV / GTAIV / GTAIV, OFF/OFF/OFF | not required (live apply) |
| 12 | IV PC | p2/2 | GTAIV / GTAIV / GTAIV, OFF/OFF/OFF | not required (live apply) |
| 13 | Best PC (Default) | p2/3 | Xbox / Neo / VCS, OFF/ON/OFF | not required (live apply) |
| 14 | skygfxplusultramaxdeluxe | p2/4 | Xbox / Modern / VCS, OFF/ON/ON | not required (live apply) |
| 15 | Vanilla | p2/5 | PS2 / PS2 / None, OFF/OFF/OFF | required: treeWind |
| 16 | Vanilla+QoL | p2/6 | PS2 / PS2 / None, OFF/OFF/OFF | required: treeWind |

| Check | Result (inspection) |
|---|---|
| List order/count | Bridge returns `NUM_PRESETS` (17); names read from `presetNames[]` (no duplicated table in native). |
| Pagination | 17 remaining > 11 → page 1: 10 rows + `More >` + `Back` = 12 items; page 2: 7 rows + `Back` = 8 items. `More` parentItem=10, Back from More restores `More >`; Back from details restores the preset row. |
| Current marker | `i == config->preset` → `"<name> (current)"` in bounded slot label; `-1`/out-of-range/null config marks nothing. After confirmed apply `ApplyPreset` sets `config->preset=idx`, pop+rebuild moves marker. |
| First Accept | Arms only: sets `armed=1, idx, row, tick=GetTickCount()`; no bridge apply, no persist, no page stack push (no modal stack). Label shows `Apply <name> [press again]`. |
| Second Accept ≤ 2 s | Identity re-checked (bounds + name `strcmp`), `NativeBridge_PresetApply(idx)` → `ApplyPreset` (logs `[Preset] applied=...` in presets.cpp:90-91), `resetValues()`, `derivePipelineFromPipes(config)`; then `PersistConfigAndExtras()`; pops to list on applied row. |
| Second Accept > 2 s | `PresetConfirmCheckRow` sees `now - tick > 2000` → clears; Accept re-arms fresh (never applies on stale arm). |
| Cancel / Back / ESC | Details Back returns false → vanilla GO_BACK → `PopPageState` (clears confirm) → list restored at preset row; second Back returns to Tools. Root close/ESC → `ClosePageToAdvanced` → `ClearPageStack` clears confirm. |
| Row change | Cursor move on details page: `PresetConfirmCheckRow(item, CurPage())` sees `item != armed row` → clears (timer resets). |
| Screen change / stale | All `ClearPageStack()` paths (stale screen, Draw hook unexpected exit, SwitchToNewScreen non-GO_BACK) clear confirm; `OpenNativeRoot` clears via `ClearPageStack`. |
| Null config / out-of-range | `IK_PRESET_ROW`: bounds check before push/name copy; `IK_PRESET_APPLY`: `!config` → clear+consume, idx bounds → clear+consume; `NativeBridge_PresetApply`: `!config`/out-of-range → 0 with no write; `IK_PAGE_INFO` shows `?`. |
| L/R | Swallowed on preset rows/details (non-`IK_SETTING` path returns true) — never applies from L/R. |
| INI `gamePreset` | Confirmed apply sets `config->preset = idx`; PersistConfigAndExtras → `IniPathForSlot(currentConfig,p)` → `saveConfigTo(p)` (writes `gamePreset` from `preset`, `PresetDivergentField` stays NULL for table columns) → `MenuWriteMissingIniKeys(p)` (menu/helper keys). Same write path as every native edit (`menu_native.cpp:596-604`). |
| Restart warning truthfulness | Only Vanilla/Vanilla+QoL touch a restart-owned key (`treeWind` via `ApplyVanillaBaseline`, presets_vanilla.cpp:181; `BridgeRowNeedsRestart("treeWind")` true); all other presets claim `not required (live apply)`. No restart claim for live-only columns. |
| Receipts | `[NativeMenu] preset details name=%s idx=%d current=%d` throttled (`NativeMenu.preset`) on details open; `[Preset] applied=...` existing from presets.cpp; `[NativeMenu] set key=preset value=<name>(<idx>)` throttled on successful apply; `[NativeMenu] preset_seh preset=%d` on apply fault. No per-frame/per-row logs. |
| Existing hooks/action types | `kActBack`/`kActMenu`/`kActRow`/`kTypeEnter`/`kTypeOption` values untouched; hook install/verify code untouched. |
| Hardening | Static POD confirm state (56 B) + static label/value buffers (12×64 + 12×48); `snprintf` with explicit NUL everywhere; no `new`/`malloc`/STL; SEH around bridge apply/name/summary/restart/persist; every exit clears confirm; stack depth guarded before preset pushes; preset names read-only from table. |

## Validation commands

```
$ tasklist //FI "IMAGENAME eq gta_sa.exe" //FO CSV //NH
INFO: No tasks are running which match the specified criteria.
$ df -h /e
E: 112G 108G 3.4G 98% /e   (>500 MB floor)
$ python tools/fast_build.py --fastest
exit 0 (PIPE_EXIT=0, 5.39s total)
  Shader Compilation: 0 compiled, 96 up-to-date, 0 failed
  MSBuild Release|Win32 (incremental): Output E:\games\gtasa_skygfx_plus\skygfx.asi (2,988,032 bytes)
  Deploy: ASI already deployed (2,988,032 bytes - post-build)
$ stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
2988032 2026-12-25 16:32:10.788715400 +0000
$ sha256sum /e/games/gtasa_skygfx_plus/skygfx.asi
27a32daa0a9d89ea3279c09a1196072a6e76e2bd01b48bb3ce753d84ad19a0ba
```

Receipt / key-string grep in deployed ASI (`grep -a -o -F`): `preset details name=%s idx=%d current=%d`, `set key=preset value=%s(%d)`, `preset_seh preset=%d`, `[Preset] applied=%s(%d) bp=%d vp=%d cf=%d grade=%d`, `Apply %.40s`, `%.44s (current)`, `No presets available`, `Overwrites pipes, filter and effect switches`, `Press Apply again within 2 s to confirm`, `required: %.32s`, `not required (live apply)`, `Open overlay (presets & config)`, `stage2b installed`, `[NativeMenu]` — all present.

Skips: no runtime/game test (game not launched; validation scope = ch 75 `fast_build --fastest` only, no `--check-shaders`). Rollback: remove `IK_OPEN_PRESETS`/preset page code and bridge `NativeBridge_Preset*`; preset/INI path unchanged.

Fix type: native-menu | Duration: 16:30:43–16:32:35 UTC | Files: src/core/menu_native.cpp, src/core/menu_native_bridge.cpp, src/core/menu_native.h, docs/reports/native-menu-a4-presets.md
