# Q03 — Vanilla preset column audit + table structure proof

Lane Q03 (`fixer`), 2026-12-24. Scope: `src/core/presets_vanilla.cpp`,
`src/core/presets_table.cpp` (report only elsewhere). `presets.cpp` /
`main_config.cpp` untouched.

## TL;DR

- **Field audit: 32/32 fields written by `ApplyPreset` are reset by
  `ApplyVanillaBaseline` — 0 gaps.** One gap was found and fixed:
  `c->preset` was assigned by `ApplyPreset` (`presets.cpp:35`) but not reset by
  the baseline; added `c->preset = qol ? PRESET_VANILLA_QOL : PRESET_VANILLA;`
  (`presets_vanilla.cpp:39`, idempotent — `ApplyPreset` already sets the same
  value for the only two callers and never rewrites it after the baseline).
- **`presets_table.cpp` structure: PASS, no defect.** `presetConfigs` has 17
  rows == `NUM_PRESETS` (17); every row has 23 initializers after `name`,
  matching the 22 `int` + 1 `float` columns of `PresetConfig`
  (`skygfx.h:292-320`) including the 6-column extension
  (`detailMaps, stochastic, doglare, neoWaterDrops, envMapSize,
  envMapFarClipMult`). `presetNames` has 17 names + `NULL`. No edit needed.
- Build green: `python tools/fast_build.py --fastest`, exit 0, ASI 2,867,200
  bytes (one transient concurrent-lock retry, see Build).

## 1. Field audit — every field `ApplyPreset` writes

"Applies" = `presets.cpp` write site. "Baseline resets" = `presets_vanilla.cpp`
reset site after this lane's edit. Sentinel columns (`smaaEnable`, `detailMaps`,
`stochastic`, `doglare`, `neoWaterDrops`, `envMapSize` `>= 0`; `envMapFarClipMult`
`>= 0.0f`) still have `-1` / `-1.0f` = leave-live semantics in `ApplyPreset`;
the baseline resets the underlying Config field to its default first, so a
Vanilla row's `-1` leaves the default (not a stale value). For the Vanilla /
Vanilla+QoL rows the core columns agree with the baseline values.

| # | Field | Applied by `ApplyPreset`? | Reset by `ApplyVanillaBaseline`? |
|---|---|---|---|
| 1 | `preset` | yes `presets.cpp:35` (also `:30` CUSTOM) | **yes `presets_vanilla.cpp:39` (added by Q03)** |
| 2 | `buildingPipe` | yes `:42` | yes `:42` (`BUILDING_PS2`) |
| 3 | `vehiclePipe` | yes `:43` | yes `:43` (`CAR_PS2`) |
| 4 | `colorFilter` | yes `:44` | yes `:44` (`COLORFILTER_NONE`) |
| 5 | `tagsBuildingPipe` | yes `:45` | yes `:46` (`0`) |
| 6 | `ps2ModulateGlobal` | yes `:46` | yes `:48` |
| 7 | `dualPassGlobal` | yes `:47` | yes `:51` |
| 8 | `radiosity` | yes `:48` | yes `:57` |
| 9 | `doRadiosity` | yes `:49` | yes `:58` |
| 10 | `vcsTrails` | yes `:50` | yes `:60` |
| 11 | `grainFilter` | yes `:51` | yes `:61` |
| 12 | `infraredVision` | yes `:52` | yes `:63` |
| 13 | `nightVision` | yes `:53` | yes `:64` |
| 14 | `ssaoEnable` | yes `:54` | yes `:65` |
| 15 | `smaaEnable` | yes, sentinel `>=0` `:56-57` | yes `:68` (`0`) |
| 16 | `_reserved_smaaPreset` | yes `:61` (from `smaaPreset`) | yes `:69` |
| 17 | `ivGradeEnable` | yes `:62` | yes `:47` |
| 18 | `detailMaps` | yes, sentinel `>=0` `:64` | yes `:114` (`0`) |
| 19 | `stochastic` | yes, sentinel `>=0` `:65` | yes `:115` (`0`) |
| 20 | `doglare` | yes, sentinel `>=0` `:66` | yes `:90` (`qol ? 1 : 0`) |
| 21 | `neoWaterDrops` | yes, sentinel `>=0` `:67` | yes `:86` (`0`) |
| 22 | `envMapSize` | yes, sentinel `>=0` `:68` | yes `:112` (`256`) |
| 23 | `envMapFarClipMult` | yes, sentinel `>=0.0f` `:69` | yes `:113` (`1.0f`) |
| 24 | `ps2ModulateBuilding` | yes `:72` (cascade) | yes `:49` |
| 25 | `ps2ModulateGrass` | yes `:73` (cascade) | yes `:50` |
| 26 | `dualPassBuilding` | yes `:74` (cascade) | yes `:52` |
| 27 | `dualPassVehicle` | yes `:75` (cascade) | yes `:53` |
| 28 | `dualPassPed` | yes `:76` (cascade) | yes `:54` |
| 29 | `dualPassGrass` | yes `:77` (cascade) | yes `:55` |
| 30 | `dualPassDefault` | yes `:78` (cascade) | yes `:56` |
| 31 | `pedShadows` | yes `:84` | yes `:73` (`-1`) |
| 32 | `stencilShadows` | yes `:85` | yes `:74` (`-1`) |

Related, not in the written list: `colorFilterEnable` is not written by
`ApplyPreset`; the baseline bypasses it through the user-intent setter
`cfEnableSetUserIntent(c, 0)` (`:45`), the correct latch path.

Baseline also resets `_reserved_smaaPredication` (`:70`), `_reserved_smaaTemporal`
(`:71`) and ~110 other visual Config fields `ApplyPreset` does not touch
(extras, not gaps).

## 2. `presets_table.cpp` structure proof

- `NUM_PRESETS` (`skygfx.h:288`) = 17 enum entries after `PRESET_CUSTOM = -1`:
  III_PS2, III_XBOX, III_PC, VC_PS2, VC_XBOX, VC_PC, SA_PS2, SA_XBOX, SA_PC,
  LCS_PS2, VCS_PS2, IV_XBOX360, IV_PC, BEST_PC, SKYGFXPLUSULTRAMAXDELUXE,
  VANILLA, VANILLA_QOL.
- `presetConfigs[NUM_PRESETS]`: 17 initializer rows (parsed by script):
  III PS2, III Xbox, III PC, VC PS2, VC Xbox, VC PC, SA PS2, SA Xbox, SA PC,
  LCS PS2, VCS PS2, IV Xbox 360, IV PC, Best PC (Default),
  skygfxplusultramaxdeluxe, Vanilla, Vanilla+QoL.
- Each row: 1 `const char*` + 23 value initializers = `PresetConfig`
  (buildingPipe, vehiclePipe, colorFilter, ps2ModulateGlobal, dualPassGlobal,
  radiosity, doRadiosity, vcsTrails, pedShadows, stencilShadows, grainFilter,
  infraredVision, nightVision, ssaoEnable, smaaEnable, smaaPreset,
  ivGradeEnable, detailMaps, stochastic, doglare, neoWaterDrops, envMapSize,
  envMapFarClipMult) — 23/23 on all 17 rows, order matches the struct
  (`skygfx.h:294-319`).
- `presetNames[NUM_PRESETS + 1]`: 17 strings + `NULL`, same order as rows.
- Non-IV rows keep the `-1` / `-1.0f` sentinels on the 6 new columns, smaaEnable
  0/1 as before; IV rows (`:66,:68`) carry `detailMaps=0, stochastic=0,
  doglare=0, neoWaterDrops=0, envMapSize=256, envMapFarClipMult=1.0f`,
  smaaEnable `-1`. Vanilla / Vanilla+QoL rows agree with the baseline's core
  values; their `-1` extras leave the baseline-reset defaults.

## 3. Diff summary

- `src/core/presets_vanilla.cpp`: +3 lines at top of the core block —
  `c->preset = qol ? PRESET_VANILLA_QOL : PRESET_VANILLA;` + 2 comment lines.
  No other change; sentinel handling untouched.
- `src/core/presets_table.cpp`: no change (structure verified correct).

## 4. Build

- Command: `python tools/fast_build.py --fastest`
- Attempt 1 (06:15Z): exit 1, transient concurrent lock:
  `C:\Dev\shaisse_hub\skygfx_plus\src\core\menu_settings.cpp(1,1): error C1083:
  Cannot open compiler generated file:
  'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\menu_settings.obj':
  Permission denied [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]`
- Retry (after 25 s, 06:16Z): exit 0. Shaders 98 up-to-date, 0 failed;
  MSBuild incremental 3.70s; `Output: E:\games\gtasa_skygfx_plus\skygfx.asi
  (2,867,200 bytes)`; deploy "ASI already deployed (2,867,200 bytes - post-build)".
- Proof the change is in the binary: `build/obj/Release/presets_vanilla.obj`
  06:16:12Z (source edit 06:16:07Z), ASI 06:16:45Z, 2,867,200 bytes.

Fix type: iv-rework | Duration: 06:15:39-06:17:43 UTC | Files: src/core/presets_vanilla.cpp, docs/reports/q03-vanilla-preset-columns.md
