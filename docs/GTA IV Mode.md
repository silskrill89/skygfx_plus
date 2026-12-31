# GTA IV Mode

#postfx #gtaiv #tonemapping

## Overview

GTA IV rendering is an ordinary selectable preset ("IV PC" / "IV Xbox 360" rows in `presets_table.cpp`), not a hard-wired mode. It is composed from the mod's normal parts: `buildingPipe=BUILDING_GTAIV`, `vehiclePipe=CAR_GTAIV`, `colorFilter=COLORFILTER_GTAIV`, the preset's render columns, and the `ivGradeEnable` post-FX grade pass. The old `ivMode` master flag and `iv_mode_modular` façade were removed in the 2026-12-24 rework (`docs/reports/iv-mode-rework-plan.md`).

## Preset Configuration

| Component | Value | Effect |
|-----------|-------|--------|
| `buildingPipe` | `BUILDING_GTAIV` | Selects the GTA IV building VS/PS pair (`[IVBld]`) |
| `vehiclePipe` | `CAR_GTAIV` | Selects the frozen GTA IV vehicle PS/VS branch (`[VehIV]`/`[VehIVpost]`) |
| `colorFilter` | `COLORFILTER_GTAIV` | Bypass-style filter (no SA colour filter) |
| `ps2ModulateGlobal` | 0 | No PS2 colour modulation |
| `dualPassGlobal` | 0 | No dual-pass rendering |
| `radiosity` | 0 | No radiosity |
| `ivGradeEnable` | 1 | Runs the IV grade pass (ordinary effect bool) |
| `detailMaps` / `stochastic` / `doglare` / `neoWaterDrops` | 0 | Preset columns copied from former IV defaults |
| `envMapSize` / `envMapFarClipMult` | 256 / 1.0 | Preset columns |
| `smaaEnable` | -1 | Leave current AA setting unchanged |

`pipeline=GTAIV` selects the same building/vehicle pipes and also sets `colorFilter=COLORFILTER_GTAIV`. Legacy INI key `ivMode` is read only as a migration alias for `ivGradeEnable` (`[IVMigrate]`); the new key wins. `[GTAIV] ivBuilding/ivVehicle/ivColorFilter/ivTone` are load-time aliases normalized to `-1`; `ivWater/ivShadows/ivPeds/ivWeather/ivSaturation/ivCurves` are stored dead keys (`[IVDeadKey]`).

## IV Post-Processing Parameters

| INI Field | Default | Description |
|-----------|---------|-------------|
| `ivGradeEnable` | family default (1 when IV pipes/filter selected) | Runs the IV grade pass |
| `ivGradeMask` | 0x7F | Stage bitmask (0 = all stages off) |
| `ivDesaturation` | 0.15 | Desaturation lerp factor (1.0 = no desaturation) |
| `ivGamma` | 1.0 | Gamma correction |
| `ivVignetteIntensity` | 0.15 | Vignette strength |
| `ivVignetteRadius` | 0.70 | Vignette radius |
| `ivVignetteContrast` | 1.5 | Vignette edge contrast |
| `ivBloomIntensity` | 0.05 | Bloom strength |
| `ivExposure` | 2.5 | Exposure compensation |

Defaults are the ULTRA quality seed / fresh-INI template values (`main_config.cpp`); absent keys inherit them. Verified 2026-12-26.

`ivSaturation` and `ivCurves` are stored dead keys with no shader input.

## Tonemapping

**Hable (Uncharted 2) luminance-only curve** — applied to luminance only, NOT RGB independently (which would desaturate).

## Key Design Decisions

- **IV is a preset, not a mode**: pipes/filter are selected by ordinary enum values; grade is an ordinary bool.
- **`ivDesaturation` semantics**: 1.0 = no desaturation (not 0.0)
- **Filmic params at c7+**: Safe from `ColourFilter_Generic` (c0-c1)
- **UI unbinding**: Shaders unbound after `ColourFilter_Generic` draw to prevent UI disappearing
- **GTAIV color filter is bypass**: Relies on SA's own timecycle/carcols values
- **SMAA preserved**: IV preset rows set `smaaEnable = -1` (leave unchanged)

## See Also

- [[PostFX Pipeline]] — Other post-processing effects
- [[Vehicle Pipeline]] — Vehicle pipe modes
- [[Building Pipeline]] — Building pipe modes
- `docs/reports/iv-mode-rework-plan.md` — rework plan and waves
