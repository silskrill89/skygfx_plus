# Q02 — PresetConfig column audit (src/core/presets.cpp)

Scope: `src/skygfx.h` `struct PresetConfig` (lines 292-320) vs `ApplyPreset()` / `PresetDivergentField()` in `src/core/presets.cpp`.
Method: one grep per column (`grep -n "p-><col>\b" src/core/presets.cpp`) plus manual read of the full function.

Result: **24/24 columns accounted for, 0 unaccounted, 0 unapplied.**
Line numbers below are in `src/core/presets.cpp` after the audit comment block was added (comments only; no behavior change).

## Column table

| # | Column (skygfx.h line) | Applied? | Where (presets.cpp) | Notes |
|---|---|---|---|---|
| 1 | `name` (294) | yes (receipt) | L90-91 | Logged in the single `[Preset] applied=%s(%d) ...` receipt. |
| 2 | `buildingPipe` (295) | yes | L42 | Direct. Also copied to `tagsBuildingPipe` (L45). |
| 3 | `vehiclePipe` (296) | yes | L43 | Direct. |
| 4 | `colorFilter` (297) | yes | L44 | Direct. |
| 5 | `ps2ModulateGlobal` (298) | yes | L46 | Direct; cascaded to `ps2ModulateBuilding/Grass` (L72-73). |
| 6 | `dualPassGlobal` (299) | yes | L47 | Direct; cascaded to `dualPassBuilding/Vehicle/Ped/Grass/Default` (L74-78). |
| 7 | `radiosity` (300) | yes | L48 | Direct. |
| 8 | `doRadiosity` (301) | yes | L49 | Direct. |
| 9 | `vcsTrails` (302) | yes | L50 | Direct. |
| 10 | `pedShadows` (303) | yes | L84 | Unconditional (resets on `-1`; old `>=0` guard was a partial-preset bug, see comment L80-83). |
| 11 | `stencilShadows` (304) | yes | L85 | Same reset semantics as `pedShadows`. |
| 12 | `grainFilter` (305) | yes | L51 | Direct. |
| 13 | `infraredVision` (306) | yes | L52 | Direct. |
| 14 | `nightVision` (307) | yes | L53 | Direct. |
| 15 | `ssaoEnable` (308) | yes | L54 | Direct. |
| 16 | `smaaEnable` (309) | yes | L56-57 | Sentinel-guarded: `-1` leaves live `c->smaaEnable` unchanged. |
| 17 | `smaaPreset` (310) | yes (padding) | L61 | Written to `c->_reserved_smaaPreset`; SMAA preset is now an internal constant so the slot is padding (comment L58-60). Kept so no column is silently dropped. |
| 18 | `ivGradeEnable` (311) | yes | L62 | Direct. |
| 19 | `detailMaps` (314) | yes | L64 | Sentinel-guarded `>= 0`; `-1` leaves live value unchanged. |
| 20 | `stochastic` (315) | yes | L65 | Sentinel-guarded `>= 0`. |
| 21 | `doglare` (316) | yes | L66 | Sentinel-guarded `>= 0`. |
| 22 | `neoWaterDrops` (317) | yes | L67 | Sentinel-guarded `>= 0`. |
| 23 | `envMapSize` (318) | yes | L68 | Sentinel-guarded `>= 0`. |
| 24 | `envMapFarClipMult` (319) | yes | L69 | Sentinel-guarded `>= 0.0f`. |

## Contract checks

- `grep -c "\[Preset\] applied=" src/core/presets.cpp` == **1** (pass).
- Vanilla family (`PRESET_VANILLA`, `PRESET_VANILLA_QOL`) runs `ApplyVanillaBaseline()` first (L39-40) so no field depends on the previous preset.
- Sentinel fields keep their guarded assignments: `smaaEnable>=0`, extras `>=0` / `envMapFarClipMult>=0.0f`.
- `PresetDivergentField()` mirrors the same ownership set (direct, sentinel-gated, cascade, shadows, `tagsBuildingPipe`).
- No edits to `src/core/main_config.cpp` or `src/core/presets_table.cpp`.

## Changes

- `src/core/presets.cpp`: added an audit comment block above `ApplyPreset()` mapping every `PresetConfig` column to its handling. No code/behavior change.
- `docs/reports/q02-preset-columns.md`: this report.

## Validation

- `grep -c "\[Preset\] applied=" src/core/presets.cpp` -> `1` (pass).
- `python tools/fast_build.py --fastest` -> exit code `0`, 0 shader failures (98 up-to-date), MSBuild incremental Release|Win32 ok (4.19s), deploy ok.
  - Deployed: `E:\games\gtasa_skygfx_plus\skygfx.asi`, 2,867,200 bytes, sha256 `868a73760c5930f258a678e19ab96355a0a00cde456a51754ad81472cfef7142`, mtime 2026-12-24 06:15:30 UTC; `build/obj/Release/presets.obj` rebuilt 06:15:28 UTC.
  - No retry needed; no errors.
