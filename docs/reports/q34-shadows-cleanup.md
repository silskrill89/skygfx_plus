# Q34 - Shadows facade stale header/comment/declaration cleanup

Lane: `Q34` (`docs/plans/overnight-queue.md:181`, wave W6).
Scope written: `src/render/shadows.cpp`, `src/render/shadows.h` (+ this report only).
No logic change except one documented initializer defect (`Shadows_Shutdown`, below).
No other source file touched; no INI key, preset, guard or `legacyFaithful` path touched
(none of the two files carries a `legacyFaithful` gate - `grep -n "legacyFaithful\|lf(" src/render/shadows.*` = 0 hits).

Started 2026-12-24 06:37:51 UTC.

## 1. Real wiring verified before editing (grep, 06:39-06:53 UTC)

| Entry point | Real call site | Reference |
|---|---|---|
| `Shadows_Init()` / `Shadows_ConfigureFromIni(config)` | `afterStreamIni()` in `src/core/main_config.cpp` | `main_config.cpp:3515-3516` (log `:3518-3519`) |
| `Shadows_InstallLegacyFixes()` | `InjectDelayedPatches()` in `src/core/main_hooks.cpp` | `main_hooks.cpp:528` |
| `ShadowContract_InstallHooks()` (contract hooks + composite) | `installDeferredHooks()` in `src/core/main_hooks.cpp` | `main_hooks.cpp:167` |
| Contract composite consuming the decal-opacity policy | `ShadowContract_CompositeDecalColor` -> `Shadows_DecalOpacity` | `src/render/shadowContract.cpp:1194,1200` (call site `:1345`) |
| `Shadows_InteriorSunActive()` | `CTimeCycleUpdate_InteriorSunHook()` in `src/core/main_scene.cpp` | `main_scene.cpp:355` |
| `Shadows_Shutdown()` | `DllMain` `DLL_PROCESS_DETACH` in `src/core/main.cpp` | `main.cpp:902` |
| `Shadows_InstallHooks()` | **no caller** (reserved M2/M3 seam; body still has `TODO(hook) M3` at `shadows.cpp:278`) | grep over `src/` = 0 external refs |
| `Shadows_FrameBegin()` / `Shadows_FrameEnd()` | **no caller** (reserved M3 seam) | grep over `src/` = 0 external refs |
| `Shadows_GetField/SetField` | **no caller** (debug menu edits `Config` directly in `menu_settings.cpp`) | grep over `src/` = 0 external refs |
| `Shadows_LegacyDecalAlpha` | **no caller anywhere** (dead M2 wrapper; contract composite uses `Shadows_DecalOpacity` + `Shadows_DecalDrawAlpha` directly) | grep over `src/` = 0 hits (before edit: def `shadows.cpp:643`, decl `shadows.h:353`) |

## 2. Cleanup list

### `src/render/shadows.h`
1. **Banner/wiring reconciled** (`:5-58`): title now "(M1 skeleton, M2 legacy ownership, M4 receipt/config cleanup)"; added a "Real wiring in the current tree (re-grepped 2026-12-24)" block naming the real callers (`afterStreamIni`, `InjectDelayedPatches`, `ShadowContract_InstallHooks`/contract composite, `Shadows_InteriorSunActive`, `DLL_PROCESS_DETACH`); lifecycle list marks `Shadows_InstallHooks`/`Shadows_FrameBegin`/`Shadows_FrameEnd` as reserved seams with no caller today and adds `Shadows_ConfigureFromIni`.
2. **Stale M4 claim fixed** (`:22-26`): `ShadowField` get/set is the facade's debug-menu bridge, "(no menu row calls it yet; the menu edits the Config keys directly)".
3. **Stale receipt comment fixed** (`:99-100`): removed "M1 only defines the kinds (§7)" (receipts are implemented; kinds are defined and written through `Shadows_Receiptf`).
4. **Stale `Shadows_InstallHooks` header comment fixed** (`:216-224`): removed `// from installDeferredHooks(); mode-gated`; now says reserved M2/M3 seam (latches only, no caller today, M3 `TODO(hook)` in body) and names the live wiring: `ShadowContract_InstallHooks()` (contract decal/composite hooks, called from `installDeferredHooks()` in `main_hooks.cpp`) and `Shadows_InstallLegacyFixes()` (legacy patch sites, called from `InjectDelayedPatches()`).
5. **Lifecycle comments aligned** (`:217-218`): `Shadows_Init` "from afterStreamIni(); no device assumed"; `Shadows_Shutdown` "from DLL_PROCESS_DETACH; idempotent; hooks stay latched".
6. **Legacy ownership comment names caller** (`:226-235`): `Called once from InjectDelayedPatches() (main_hooks.cpp) at the position of the old inline block.` (was "from the startup path").
7. **Capability-query stale claim fixed** (`:272-275`): removed "intended replacements ... no consumer is migrated in M1"; now states `shadowContract.cpp` consumes them via `ShadowContract_SessionEnabled()` (`Shadows_ContractActive()`/`Shadows_ConfigContractEnable()`), the debug menu still writes `config->shadowContractEnable` directly (`menu_settings.cpp`).
8. **`Shadows_ConfigContractEnable` comment fixed** (`:290-296`): removed "It changes no consumer; a later lane migrates the direct reads"; now describes the `ShadowContract_SessionEnabled()` comparison.
9. **DEAD DECLARATION DELETED** (`:377-378` formerly `:347-353`): `Shadows_LegacyDecalAlpha` decl + its legacy-composite comment removed. `Shadows_AlphaForDraw` and the `[ShadowAlpha]` boot-probe contract are kept (live via `Shadows_Init`).
10. `Shadows_InstallLegacyFixes`, `Shadows_DecalOpacity` policy block, bias model and receipt contracts kept verbatim.

### `src/render/shadows.cpp`
1. **Banner reconciled** (`:2-32`): title includes M2; removed the false claim "No D3D calls, no hooks, no callers" and replaced with the real wiring (pure-state entry points called from `main_config.cpp`/`main.cpp`/`main_scene.cpp`; the only executable-touching code is `Shadows_InstallLegacyFixes()` and the read-only depth-stencil query in `Shadows_ComputeBias()`).
2. **M2 paragraph reconciled** (`:15-24`): removed `Shadows_LegacyDecalAlpha`; states the `Shadows_DecalOpacity`/`Shadows_DecalDrawAlpha` consumer is `ShadowContract_CompositeDecalColor` (`shadowContract.cpp`), the interior-sun bracket gate is `Shadows_InteriorSunActive()` (`main_scene.cpp`) (no longer "stay in main_hooks.cpp"), and the ped/stencil quality queries are exported with no caller yet.
3. **M4 paragraph reconciled** (`:26-31`): `ShadowField` get/set "(no menu row calls it yet)".
4. **Map-Mode comments de-M1'd** (`:62-64`, `:382-383`): "not implemented yet" / "restart-only today" (no behavior change).
5. **`Shadows_Shutdown` initializer defect FIXED** (`:247-250`): the reset aggregate listed only the 11 first fields, so `biasModel`/`biasLift`/`biasSlope` were silently zero-initialized (`biasLift=0.0f`, `biasSlope=0.0f`) instead of the documented defaults (`0`, `1.0f`, `1.0f` in the file's `s_cfg` initializer and `shadows.h:142-144`). Added `0, 1.0f, 1.0f`. Only reachable after `DLL_PROCESS_DETACH` reset; no runtime path reads the reset config, but the reset now matches the documented default state.
6. **`Shadows_InstallHooks` stale M2 TODO removed, M3 seam kept** (`:273-280`): the old `TODO(hook) M2: install the legacy decal/near-plane patch hooks` contradicted M2 (they live in `Shadows_InstallLegacyFixes()`); now documents the reserved seam and the real installers, keeps `TODO(hook) M3: fold the contract hook install into this entry point ...`. Log text updated to `InstallHooks latched (reserved M2/M3 seam; no sites installed)` (uncalled path).
7. **Config-bridge section header fixed** (`:442`): "(read-only view of the legacy key; see shadows.h)".
8. **Decal-policy section header fixed** (`:528-532`): names the live consumer `ShadowContract_CompositeDecalColor` (`shadowContract.cpp`).
9. **DEAD DEFINITION DELETED** (`shadows.cpp:643-656` before edit): `Shadows_LegacyDecalAlpha` and its duplicate comment block removed (0 callers in `src/`; the contract composite at `shadowContract.cpp:1194-1200` already applies `Shadows_DecalOpacity` -> `Shadows_DecalDrawAlpha`). No live API removed; `Shadows_AlphaForDraw` stays.
10. **Stale debug-menu comment fixed** (`:718-722`): the INI parse/persist and menu rows live in `main_config.cpp`/`menu_settings.cpp` and edit `Config` directly; `Shadows_GetField/SetField` remain the facade bridge with no menu caller yet (was "main.cpp / debugmenu_ui.cpp: they reach these fields through Shadows_GetField/SetField").
11. **z-hack comment truth fixed** (`:1366-1367`, `:1379-1383`): the near-plane multiplier read offset is the decal near-clip block `0x53E02B-0x53E0AD` (was `0x53E032`), and the z-hack wraps only the decal passes: the exe restores the saved near clip at `0x53E0D8-0x53E0E9` before `jmp 0x7113B0` (`0x53E159`), so the stencil volume z-fail test never sees it. This reconciles the error documented in `docs/reports/shadow-bias-model.md` §1 #9 (was "the depth precision the volume's z-fail test runs against"). Comment only; patch logic untouched.
12. All `TODO(hook) M3`/`M5` seams, `SHADOW_MAP_IMPLEMENTED=0`, mode resolution, clamping, guards, legacy gating (`Shadows_LegacyActive()`), patch sites/byte-verify arrays and receipt formats preserved verbatim.

## 3. Provable-dead proof (grep, post-edit)

```text
grep -rn "Shadows_LegacyDecalAlpha" src --include=*.cpp --include=*.h        -> 0 matches
grep -rn "from installDeferredHooks(); mode-gated" src --include=*.cpp --include=*.h -> 0 matches
grep -n "TODO(hook) M3" src/render/shadows.cpp                               -> :209, :278, :295, :308 (seam kept)
```

## 4. Observations surfaced, not changed (out of cleanup scope)

- `Shadows_InteriorSunActive()` returns `s_mode != SHADOW_MODE_OFF` and does not consult
  `s_cfg.interiorSun`; `Shadows_SetInteriorSun()` stores a value no query reads (same dormant
  status as `decalBiasMode`/`nearPlaneMode` after the one-shot install, already noted in
  `shadow-bias-model.md` §1 #11). Left untouched: matches the §3 mode table in `shadows.h`;
  wiring is an M2/M3 policy decision, not a comment fix.
- Docs that still cite the deleted symbol (`docs/reports/shadow-bias-model.md` §1 #16,
  `docs/reports/dead-source-inventory.md` §6) are historical snapshots and were not edited
  in this lane.

## 5. Validation

Build command (queue rule 5, retried on transient concurrent-lane locks):

```text
python tools/fast_build.py --fastest
```

Transient failures before the green run (other W6 lanes building in the same tree, 06:39-06:52 UTC):

```text
ERROR: LINK : fatal error LNK1181: cannot open input file 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\envmap.obj'
PermissionError: [Errno 13] Permission denied: 'E:\\games\\gtasa_skygfx_plus\\skygfx.dll'
ERROR: C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Microsoft\VC\v170\Microsoft.CppCommon.targets(787,5): error MSB6003: The specified task executable "CL.exe" could not be run. System.IO.IOException: The process cannot access the file 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\skygfx.tlog\CL.write.1.tlog' because it is being used by another process.
ERROR: LINK : fatal error LNK1104: cannot open file 'E:\games\gtasa_skygfx_plus\skygfx.dll'
```

Final run (06:53:02-06:53:07 UTC, no compiler/linker active):

```text
exit code: 0
--- MSBuild ---
  MSBuild Release|Win32 (incremental)
  Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,889,728 bytes)
    (3.76s)
  Build fingerprint saved
--- Deploy ---
  ASI already deployed (2,889,728 bytes - post-build)
    (0.24s)
Build Summary (4.58s total): Shader Compilation 0.53s / MSBuild 3.76s / Deploy 0.24s
ASI: E:\games\gtasa_skygfx_plus\skygfx.asi, 2,889,728 bytes, 06:53:08Z (mtime later re-stamped by a concurrent lane's post-build copy, same 2,889,728 bytes)
shadows.obj: build\obj\Release\shadows.obj, 151,917 bytes, 06:51:02Z (newer than shadows.cpp 06:39:38Z / shadows.h 06:43:45Z), contains the new literal "InstallHooks latched (reserved M2/M3 seam; no sites installed)" and 0 hits of "Shadows_LegacyDecalAlpha"
E: free space at build start: 3.2 GB (> 500 MB abort threshold)
```

No shaders touched; `--shaders` reported `0 failed` inside the same `--fastest` run.

Fix type: shadows | Duration: 06:37-06:54 UTC | Files: src/render/shadows.h, src/render/shadows.cpp, docs/reports/q34-shadows-cleanup.md
