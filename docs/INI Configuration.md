# INI Configuration

#ini #config

## Overview
All features are configured via `skygfx.ini`. Multiple INI files supported (`skygfx.ini`, `skygfx.1.ini` through `skygfx.9.ini`). Most keys live under the `[SkyGfx]` section; `[Race]`, `[World]` and `[General]` are separate sections (see the dedicated section below).

INI parsing happens in one place: `readIniFile()` / `saveConfigTo()` in `src/core/main_config.cpp` (`src/core/main.cpp` only calls `refreshIni()` / reads the resolved config). `config.cpp` and `main.cpp` key parsing are legacy/removed attributions (drift-fix, see `docs/reports/ini-key-audit.md`).

> **Machine-generated key map (2026-12-31):** `docs/ini_map.md` — every key in the live
> `skygfx.ini` (363) with consumers (file:line), code default and verdict (OK / NO-DEFAULT /
> DEAD). It covers the ~186 parsed-but-undocumented keys that this document's hand-written
> tables do not (register: `docs/reports/ini-key-audit.md` §B). Regenerate with
> `python tools/ini_map.py --md docs/ini_map.md`.

## Pipeline Selection

| Key | Type | Default | Options | Notes |
|-----|------|---------|---------|-------|
| `pipeline` | string | `PBR` | `PBR` (`Modern` alias), `PS2`, `Xbox`, `Mobile`, `GTAIV`, `GTA5` (`GTAV` alias) | Locks building/vehicle pipes to preset. `GTAIV` also sets `colorFilter=GTAIV`. Parsed in `main_config.cpp`. |
| `qualityPreset` | int | `3` | `0`=LOW, `1`=MEDIUM, `2`=HIGH, `3`=ULTRA | Sets feature defaults. Individual INI values override. Parsed in `main_config.cpp`. |
| `buildingPipe` | string | *(from pipeline)* | `PS2`, `PC` (Xbox), `Xbox`, `GTAIV`, `PBR` | Explicit override of pipeline mapping. Parsed in `main_config.cpp`. |
| `vehiclePipe` | string | *(from pipeline)* | `PS2`, `PC`, `Xbox`, `Specular`, `Neo`, `Leeds` (`LCS` alias), `VCS`, `Mobile`, `Env`, `GTAIV`, `Modern` | Explicit override of pipeline mapping. Parsed in `main_config.cpp`. |
| `colorFilter` | string | `PC` | `None`, `PS2`, `PC`, `Mobile`, `III`, `VC`, `VCS`, `GTAIV`, `Modern` | Color filter mode. Parsed in `main_config.cpp`; forced to `Modern` when `pipeline=PBR`, forced to `GTAIV` when `pipeline=GTAIV`. |
| `gamePreset` | int | absent -> `14` (`Maximum (Default)`) | `-1`=CUSTOM, `0..16`=preset index | Preset ownership contract (`main_config.cpp:1485-1557`): the preset row **seeds** the load. Absent preset-owned key -> preset value stands. Explicit preset-owned key in a **modern** INI -> **wins** over the preset with a bounded `[PresetOverride]` receipt (next save records `gamePreset=CUSTOM` on divergence). Explicit key in a **legacy** INI (no `gamePreset`/markers) -> ignored with `[PresetOwn]` receipt. `gamePreset=-1` -> no preset apply, every explicit key wins. |

**Pipeline mapping** (when `buildingPipe`/`vehiclePipe` are not explicitly set):

| pipeline | buildingPipe | vehiclePipe | colorFilter |
|----------|-------------|-------------|-------------|
| PBR | PBR | Modern | Modern |
| PS2 | PS2 | PS2 | — |
| Xbox | Xbox | Xbox | — |
| Mobile | Xbox | Mobile | — |
| GTAIV | GTAIV | GTAIV | GTAIV (set by `pipeline=GTAIV` itself) |
| GTA5 | PBR | Modern | Modern (stub: `GTA5_ApplyPipeline` sets the flag, PBR base pipes until RAGE bind) |

## Quality Presets

| Preset | Value | Vehicle | Building | PostFX |
|--------|-------|---------|----------|--------|
| LOW | 0 | PS2 | PS2 | None |
| MEDIUM | 1 | PC | Xbox | SMAA LOW |
| HIGH | 2 | Modern | Xbox | SMAA HIGH + SSAO + Motion Blur + SSS |
| ULTRA | 3 | pipeline-derived (Modern under PBR) | pipeline-derived (PBR under PBR) | SMAA ULTRA + SSAO + Motion Blur + SSS + all enhancements |

Preset defaults are applied first, then individual INI values override them (modulo the `gamePreset` ownership contract above). `qualityPreset` does not override `buildingPipe`/`vehiclePipe` in case 3 — they come from the pipeline switch.

## Core Rendering

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `ps2Modulate` | int | `0` | main_config.cpp | Global PS2 modulate |
| `dualPass` | int | `0` | main_config.cpp | Global dual-pass |
| `ps2ModulateBuilding` | int | *(from ps2Modulate)* | main_config.cpp | Per-type override |
| `dualPassBuilding` | int | *(from dualPass)* | main_config.cpp | Per-type override |
| `dualPassVehicle` | int | *(from dualPass)* | main_config.cpp | Per-type override |
| `dualPassGrass` | int | *(from dualPass)* | main_config.cpp | Per-type override |
| `dualPassDefault` | int | *(from dualPass)* | main_config.cpp | Default dual-pass |
| `dualPassPed` | int | *(from dualPass)* | main_config.cpp | Ped dual-pass |
| `detailMaps` | int | `0` | main_config.cpp | Detail map rendering |
| `stochasticTexturing` | int | `0` | main_config.cpp | Stochastic sampling |
| `usePCTimecyc` | int | `0` | main_config.cpp | Use PC timecycle |
| `grassAddAmbient` | int | `0` | main_config.cpp | Grass add ambient |
| `grassBackfaceCull` | int | `1` | main_config.cpp | Grass backface culling |
| `grassFixPlacement` | int | `0` | main_config.cpp | Grass placement fix |
| `pedShadows` | bool | *(from game)* | main_config.cpp | Ped shadows |
| `stencilShadows` | bool | *(from game)* | main_config.cpp | Stencil shadows |
| `disableClouds` | int | `0` | main_config.cpp | Disable clouds |
| `disableGamma` | int | `0` | main_config.cpp | Disable gamma |
| `fixPcCarLight` | int | `0` | main_config.cpp | Fix PC car lighting |
| `lightningIlluminatesWorld` | int | `0` | main_config.cpp | Lightning illuminates world |
| `fixShadows` | int | `0` | main_config.cpp | Fix shadow rendering |
| `transparentLockon` | int | `0` | main_config.cpp | Transparent lock-on |
| `explicitBuildingPipe` | int | `-1` | main_config.cpp | Explicit building pipe override (-1 = auto) |

## Environment Mapping

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `envMapSize` | int | `256` (preset row 14; ULTRA case-3 would seed 512, legacy INI 256) | main_config.cpp | Reflection map size (rounded to power of 2) |
| `envMapUseLODs` | int | `0` | main_config.cpp | Use LODs for env map |
| `envMapFarClipMult` | float | `1.0` (preset row 14; legacy INI 1.0) | main_config.cpp | Far clip multiplier |
| `envShininessMult` | float | `1.0` | main_config.cpp | Environment shininess |
| `envSpecularityMult` | float | `1.0` | main_config.cpp | Environment specularity |
| `envPower` | float | `20.0` | main_config.cpp | Environment power |
| `envFresnel` | float | `0.4` (modern; legacy INI `0.7`) | main_config.cpp | Fresnel reflection |
| `neoShininessMult` | float | `1.0` | main_config.cpp | Neo shininess |
| `neoSpecularityMult` | float | `1.0` | main_config.cpp | Neo specularity |
| `leedsShininessMult` | float | `1.0` | main_config.cpp | Leeds shininess |
| `sunGlare` | int | `-1` | main_config.cpp | Sun glare (-1 = auto/disable) |
| `neoWaterDrops` | int | `-1` | main_config.cpp | Neo water drops (-1 = auto/disable) |
| `neoBloodDrops` | int | `0` | main_config.cpp | Neo blood drops |

## Color Filters & Vision

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `infraredVision` | string | `PC` | main_config.cpp | `PS2` or `PC` (empty/absent maps to PC via `ps2pcMap`) |
| `nightVision` | string | `PC` | main_config.cpp | `PS2` or `PC` (empty/absent maps to PC via `ps2pcMap`) |
| `grainFilter` | string | `PC` | main_config.cpp | `PS2` or `PC` (empty/absent maps to PC via `ps2pcMap`) |
| `blurLeft` | int | `4000` | main_config.cpp | Blur offset left (4000 = game default) |
| `blurRight` | int | `4000` | main_config.cpp | Blur offset right |
| `blurTop` | int | `4000` | main_config.cpp | Blur offset top |
| `blurBottom` | int | `4000` | main_config.cpp | Blur offset bottom |
| `rgb1Mult` | float | `1.0` | main_config.cpp | RGB filter 1 multiplier |
| `rgb2Mult` | float | `1.0` | main_config.cpp | RGB filter 2 multiplier |

## Radiosity

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `radiosity` | string | `Shader` | main_config.cpp | `PS2` or `Shader` |
| `doRadiosity` | int | *(from game)* | main_config.cpp | Enable radiosity |
| `radiosityFilterPasses` | int | `2` | main_config.cpp | Filter passes |
| `radiosityRenderPasses` | int | `1` | main_config.cpp | Render passes |
| `radiosityIntensity` | int | `0x23` | main_config.cpp | Intensity |

## VCS Trails

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `vcsTrails` | int | `0` | main_config.cpp | Enable VCS trails |
| `trailsLimit` | int | `80` | main_config.cpp | Trail limit |
| `trailsIntensity` | int | `38` | main_config.cpp | Trail intensity |
| `trailsResolution` | int | `1` | main_config.cpp | Trail resolution |

## Z-Write Threshold

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `zwriteThreshold` | int | `128` | main_config.cpp | Z-write threshold (0-255) |
| `zwriteThresholdGrass` | int | `128` | main_config.cpp | Grass Z-write (0-255) |
| `zwriteThresholdPed` | int | `128` | main_config.cpp | Ped Z-write (0-255) |

## YCbCr Correction

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `YCbCrCorrection` | int | `0` | main_config.cpp | Enable YCbCr correction |
| `lumaScale` | float | `219/255` | main_config.cpp | Luma scale |
| `lumaOffset` | float | `16/255` | main_config.cpp | Luma offset |
| `CbScale` | float | `1.23` | main_config.cpp | Cb scale |
| `CbOffset` | float | `0.0` | main_config.cpp | Cb offset |
| `CrScale` | float | `1.23` | main_config.cpp | Cr scale |
| `CrOffset` | float | `0.0` | main_config.cpp | Cr offset |

## Atmospheric (Phase F)

### Height Fog

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `heightFogEnable` | int | `0` | main_config.cpp | Enable height fog |
| `heightFogDensity` | float | `0.002` | main_config.cpp | Fog density (0-0.1) |
| `heightFogHeightFalloff` | float | `0.8` | main_config.cpp | Height falloff factor (0-5) |
| `heightFogStartHeight` | float | `0.0` | main_config.cpp | Fog start Y height (-100 to 500) |
| `heightFogR` | float | `0.5` | main_config.cpp | Fog color red (0-1) |
| `heightFogG` | float | `0.5` | main_config.cpp | Fog color green (0-1) |
| `heightFogB` | float | `0.5` | main_config.cpp | Fog color blue (0-1) |
| `heightFogTimecycleScale` | float | `1.0` | main_config.cpp | Timecycle fog influence on density (0-5) |

### God Rays

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `godRaysEnable` | int | `0` | main_config.cpp | Enable god rays |
| `godRaysExposure` | float | `0.0034` | main_config.cpp | Ray exposure (0-0.05) |
| `godRaysDecay` | float | `1.0` | main_config.cpp | Decay falloff (0-2) |
| `godRaysDensity` | float | `0.84` | main_config.cpp | Ray density (0-2) |
| `godRaysWeight` | float | `1.0` | main_config.cpp | Ray weight/intensity (0-5) |
| `godRaysNumSamples` | int | `20` | main_config.cpp | Blur samples (1-64) |

## SMAA (Anti-Aliasing)

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `smaaEnable` | int | `1` (ULTRA preset; fresh-INI template writes `0`, which — under the modern-INI override contract — wins from the 2nd launch) | main_config.cpp | Enable SMAA |
| `smaaPreset` | int | ignored | — | Not parsed: `Config` slot is padding `_reserved_smaaPreset` (`skygfx.h:455`); live SMAA preset is an internal constant. Preset rows still carry the column but only write the padding. |
| `smaaPredication` | int | ignored | — | Not parsed: padding `_reserved_smaaPredication` (`skygfx.h:456`). |
| `smaaTemporal` | int | ignored | — | Not parsed: padding `_reserved_smaaTemporal` (`skygfx.h:457`). |

## SSAO (Ambient Occlusion)

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `ssaoEnable` | int | `1` (ULTRA preset) | main_config.cpp | Enable SSAO |
| `ssaoRadius` | float | `1.0` (ULTRA preset / fresh INI; HIGH seeds `0.8`) | main_config.cpp | AO radius |
| `ssaoPower` | float | `2.0` (ULTRA preset / fresh INI; HIGH seeds `1.5`) | main_config.cpp | AO power |
| `ssaoKernelSize` | float | `16` | main_config.cpp | Kernel size |
| `ssaoSampleCount` | int | `16` | main_config.cpp | Sample count |

## Motion Blur

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `motionBlurEnable` | int | `0` (fresh INI; legacy INI 0) | main_config.cpp | Enable motion blur |
| `motionBlurStrength` | float | `0.4` (ULTRA preset / fresh INI) | main_config.cpp | Overall intensity |
| `motionBlurRadial` | float | `0.2` (ULTRA preset) | main_config.cpp | Radial component |
| `motionBlurSpeedFactor` | float | `0.3` (ULTRA preset) | main_config.cpp | Speed factor |
| `motionBlurCameraAware` | int | `1` | main_config.cpp | Reduce on fast camera |

## SSS Post-Process

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `sssPostProcessEnable` | int | `1` (ULTRA preset / fresh INI; legacy INI `0`) | main_config.cpp | Enable post-process SSS |
| `sssPostProcessStrength` | float | `0.2` (ULTRA preset / fresh INI) | main_config.cpp | SSS strength |
| `sssPostProcessRadius` | float | `3.0` (ULTRA preset) | main_config.cpp | Blur radius |
| `sssPostProcessThreshold` | float | ignored | — | RETIRED: read commented out in `main_config.cpp`; accepted key but no render path reads it |

## Skin Enhancement

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `skinEnhanceEnable` | int | `1` (ULTRA preset / fresh INI; legacy INI `0`) | main_config.cpp | Enable skin enhancement |
| `skinWrapFactor` | float | `0.4` (ULTRA preset) | main_config.cpp | Wrap lighting factor |
| `skinSpecularPower` | float | `24.0` (ULTRA preset) | main_config.cpp | Specular sharpness |
| `skinSpecularStrength` | float | `0.2` (ULTRA preset) | main_config.cpp | Specular intensity |
| `skinSSSStrength` | float | `0.3` (ULTRA preset) | main_config.cpp | SSS strength |

## Hair Enhancement

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `hairEnhanceEnable` | int | `1` (ULTRA preset / fresh INI; legacy INI `0`) | main_config.cpp | Enable hair enhancement |
| `hairAnisotropicPower` | float | `48.0` (ULTRA preset) | main_config.cpp | Highlight sharpness |
| `hairAnisotropicStrength` | float | `0.4` (ULTRA preset) | main_config.cpp | Highlight intensity |
| `hairSSSStrength` | float | `0.15` (ULTRA preset) | main_config.cpp | Hair SSS strength |

## Vegetation Enhancement

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `vegetationEnhanceEnable` | int | `1` (ULTRA preset / fresh INI; legacy INI `0`) | main_config.cpp | Enable vegetation enhancement |
| `vegetationSSSStrength` | float | `0.2` (ULTRA preset) | main_config.cpp | Translucency strength |
| `vegetationAmbientBoost` | float | `1.3` (ULTRA preset) | main_config.cpp | Ambient multiplier |

## Normal Mapping

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `enableNormalMaps` | int | — | — | NOT PARSED: no reader anywhere in `src/` (only whitelisted as a known key). Use `normalMapEnable` (default `0`). Verified 2026-12-26. |
| `normalMapIntensity` | float | `1.0` | main_config.cpp | Normal map intensity |
| `normalMapPlayerOnly` | int | `1` | main_config.cpp | Player-only normals |
| `normalMapBuilding` | int | — | — | NOT PARSED: never implemented (zero references in `src/`). Verified 2026-12-26. |
| `normalMapVehicle` | int | — | — | NOT PARSED: never implemented (zero references in `src/`). Verified 2026-12-26. |
| `normalMapDebug` | int | — | — | NOT PARSED: never implemented (zero references in `src/`). Verified 2026-12-26. |
| `normalMapDebugMode` | int | — | — | NOT PARSED: never implemented (zero references in `src/`). Verified 2026-12-26. |

## Normal Buffer (Faux)

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `normalBufferEnable` | int | `1` (legacy INI `0`) | main_config.cpp | Enable faux normal buffer |
| `normalBufferOffset` | float | — | — | RETIRED: read commented out in `main_config.cpp`; accepted-but-ignored key, no consumer |
| `normalBufferScale` | float | — | — | RETIRED: read commented out in `main_config.cpp`; accepted-but-ignored key, no consumer |

## Pipe Chain (4-Pass)

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `pipeChainEnable` | int | `0` | main_config.cpp | Enable 4-pass pipe chain |
| `pipeChainIntensity` | float | `0.3` (was doc-stale `0.5`; code comment "was 0.5") | main_config.cpp | Chain intensity |

## GTA IV Grade and Preset

GTA IV is no longer a hard-wired mode: it is an ordinary preset row (`IV Xbox 360`, `IV PC` in `presets_table.cpp`) plus ordinary pipe/filter/grade settings. `iv_mode.cpp` and `iv_mode_modular.h/.cpp` were deleted in the 2026-12-24 rework (`docs/reports/iv-mode-rework-plan.md`, Waves 1-6). The `ivMode` Config/PresetConfig field and INI key are renamed `ivGradeEnable`.

The IV preset rows (`IV Xbox 360` / `IV PC`) set `buildingPipe=GTAIV`, `vehiclePipe=GTAIV`, `colorFilter=GTAIV`, `ivGradeEnable=1` (and the preset columns the old `IVMode_ApplyDefaults` applied: `detailMaps/stochasticTexturing/sunGlare/neoWaterDrops/envMapSize/envMapFarClipMult`, SMAA `-1` sentinel). `pipeline=GTAIV` sets building/vehicle pipes to GTAIV and `colorFilter=COLORFILTER_GTAIV`.

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `ivGradeEnable` | int | *(from IV pipe/filter family)* | main_config.cpp | Enable the GTA IV grade pass (`[IVGrade] enable= mask=` receipt). Defaults to 1 when `buildingPipe=GTAIV`, `vehiclePipe=GTAIV` or `colorFilter=GTAIV`, else 0. New key wins over legacy `ivMode`. Save writes `ivGradeEnable` and stops writing `ivMode`. Fresh-INI template writes `0` — explicit, so it wins from the 2nd launch under the modern-INI contract (Verified 2026-12-26). |
| `ivGradeMask` | int (hex) | `0x7F` | main_config.cpp | Grade stage bitmask; `0` clears every bit (no grade). |
| `ivDesaturation` | float | `0.15` (ULTRA/fresh INI; was doc-stale `1.0`) | main_config.cpp | Desaturation strength (`1.0` = no desaturation) |
| `ivGamma` | float | `1.0` | main_config.cpp | Gamma correction |
| `ivSaturation` | float | `0.3` (ULTRA/fresh INI) | main_config.cpp | DEAD stored key: parsed/clamped/saved, no shader stage reads it (`[IVDeadKey]` receipt) |
| `ivCurves` | float | `1.0` (ULTRA/fresh INI) | main_config.cpp | DEAD stored key: parsed/clamped/saved, no shader stage reads it (`[IVDeadKey]` receipt) |
| `ivVignetteIntensity` | float | `0.15` (ULTRA/fresh INI) | main_config.cpp | Vignette intensity |
| `ivVignetteRadius` | float | `0.70` (ULTRA/fresh INI; clamped `[0.05, 2.0]`) | main_config.cpp | Vignette radius |
| `ivVignetteContrast` | float | `1.5` | main_config.cpp | Vignette contrast |
| `ivBloomIntensity` | float | `0.05` (ULTRA/fresh INI) | main_config.cpp | Bloom intensity |
| `ivExposure` | float | `2.5` (ULTRA/fresh INI) | main_config.cpp | Exposure |

### Legacy `ivMode` migration alias

The old `[SkyGfx] ivMode` key is still read as a **migration alias only** (`src/core/main_config.cpp:1820-1833`). Precedence:

1. `[SkyGfx] ivGradeEnable` present -> used (new key wins, no receipt).
2. else `[SkyGfx] ivMode` present -> value copied to `ivGradeEnable`, one `[IVMigrate] key=ivMode value=N -> ivGradeEnable` receipt.
3. else -> default from the IV pipe/filter family (1 if any of `buildingPipe`/`vehiclePipe`/`colorFilter` is GTAIV, else 0).

Saving a config writes `ivGradeEnable` and no longer writes `ivMode`; the old key remains only as an input alias.

### `[GTAIV]` section keys (load-time aliases and dead keys)

Keys live in the `[GTAIV]` section (legacy `[SkyGfx]` section is the fallback; section value wins). They are parsed once at load and never drive a render branch directly.

| Key | Type | Default | Status | Notes |
|-----|------|---------|--------|-------|
| `ivBuilding` | int | `-1` | Load-time alias | `1` sets `buildingPipe=GTAIV`; `0` demotes `buildingPipe=GTAIV` to `PS2`; emitted `[IVMigrate] key=ivBuilding value= -> field=buildingPipe(N)`. Normalised to `-1` in memory after the parse. |
| `ivVehicle` | int | `-1` | Load-time alias | `1` sets `vehiclePipe=GTAIV`; `0` demotes `vehiclePipe=GTAIV` to `PS2`; `[IVMigrate] key=ivVehicle value= -> field=vehiclePipe(N)`. Normalised to `-1`. |
| `ivColorFilter` | int | `-1` | Load-time alias | `1` sets `colorFilter=GTAIV`; `0` demotes `colorFilter=GTAIV` to `PC`; `[IVMigrate] key=ivColorFilter value= -> field=colorFilter(N)`. Normalised to `-1`. |
| `ivTone` | int | `-1` | Load-time alias | `0`/`1` copied to `ivGradeEnable`; `[IVMigrate] key=ivTone value= -> field=ivGradeEnable(N)`. Normalised to `-1`. |
| `ivWater` | int | `-1` | Dead stored key | No render consumer; stored for INI compatibility only; `[IVDeadKey] key=ivWater` receipt |
| `ivShadows` | int | `-1` | Dead stored key | No render consumer; `[IVDeadKey] key=ivShadows` receipt |
| `ivPeds` | int | `-1` | Dead stored key | No render consumer; `[IVDeadKey] key=ivPeds` receipt |
| `ivWeather` | int | `-1` | Dead stored key | No render consumer; `[IVDeadKey] key=ivWeather` receipt |

If an alias changes a pipe/filter, the pipeline is re-derived from the pipes (`derivePipelineFromPipes`). The `[GTAIV]` section is materialised on first run with all keys at `-1`. The old per-subsystem gates (`IV_WATER`, `IV_SHADOWS`, `IV_PEDS`, `IV_WEATHER`) have no consumer and were removed with the façade; the IV water look is `waterStyle = IV`.

## Debug / Misc

| Key | Type | Default | Parsed In | Notes |
|-----|------|---------|-----------|-------|
| `keySwitch` | hex | `0x0` | main_config.cpp | Key to switch configs |
| `keyReload` | hex | `0x0` | main_config.cpp | Key to reload INI |
| `privateHooks` | int | `0` | main_config.cpp | Private hooks |
| `forceWindShader` | int | `0` | main_config.cpp | Force wind shader |
| `coronaZtest` | int | `-1` | main_config.cpp | Corona Z-test |

## Deprecated / Removed Keys

| Key | Status | Notes |
|-----|--------|-------|
| `ps2ModulateVehicle` | Deprecated | Use `dualPassVehicle` instead |
| `ps2grassFiles` | Removed | Was commented out in aap, never used |
| `tagsBuildingPipe` | Deprecated | Now follows `buildingPipe` automatically |
| `ivMode` | Renamed (migration alias) | Renamed to `ivGradeEnable` 2026-12-24; still read as a legacy alias (new key wins), no longer written on save. `[IVMigrate] key=ivMode` receipt |
| `ivSaturation`, `ivCurves` | Dead stored keys | Parsed/saved only, no shader stage reads them (`[IVDeadKey]`) |
| `[GTAIV] ivWater/ivShadows/ivPeds/ivWeather` | Dead stored keys | No render consumer (`[IVDeadKey]`) |
| `[GTAIV] ivBuilding/ivVehicle/ivColorFilter/ivTone` | Load-time aliases | Map onto `buildingPipe`/`vehiclePipe`/`colorFilter`/`ivGradeEnable` at load, then normalise to `-1` (`[IVMigrate]`) |

## [Race] / [World] / [General] sections

Parsed in `readIniFile()` (`src/core/main_config.cpp:2647-2660` region; save sites `:3122-3137`).
These sections had **zero coverage** in this document until 2026-12-31 (source-coverage-map §4).

### `[Race]` (12 keys — race feature, see `race-R*` reports)

| Key | Type | Default | Parsed in | Notes |
|-----|------|---------|-----------|-------|
| `raceEnable` | int | `0` | main_config.cpp:3122 | Master race-system lever (`legacyFaithful` forces off) |
| `raceHudEnable` | int | `1` | main_config.cpp:3124 | Race HUD |
| `raceRouteLineEnable` | int | `1` | main_config.cpp:3125 | Route line drawing |
| `raceUnits` | int | `0` | main_config.cpp:3126 | Speed units |
| `raceDifficulty` | int | `1` | main_config.cpp:3127 | AI difficulty |
| `raceOpponentsEnable` | int | `1` | main_config.cpp:3128 | Opponent racers |
| `raceRubberbandEnable` | int | `1` | main_config.cpp:3129 | Rubberbanding |
| `raceRubberbandStrength` | float | `1.0` | main_config.cpp:3130 | Rubberband strength |
| `raceDataDir` | string | `race` (INI) / `""` (code) | main_config.cpp:3131 | Path string — **no menu row** (INI-only) |
| `raceProgress` | int | `0` | main_config.cpp:3132 | Progression state |
| `raceGateDebug` | int | `0` | main_config.cpp:3133 | Race gate debug |
| `raceUnlockMode` | int | `0` | main_config.cpp:3123 | Unlock mode |

### `[World]` (4 keys — MCLA world packs, see `world-W*` reports)

| Key | Type | Default | Parsed in | Notes |
|-----|------|---------|-----------|-------|
| `worldAssetPackEnable` | int | `0` | main_config.cpp:3134 | Asset-override pack loader |
| `worldZoneEnable` | int | `0` | main_config.cpp:3135 | Zone/territory label layer |
| `betaRestoreEnable` | int | `0` | main_config.cpp:3136 | Gates beta packs |
| `worldDataDir` | string | `asset_packs` | main_config.cpp:3137 | Pack root directory |

### `[General]` (1 key)

| Key | Type | Default | Parsed in | Notes |
|-----|------|---------|-----------|-------|
| `NoiseQuality` | int | `0` | main_config.cpp:1261 (save `:3268`) | Noise/detail quality |

**Dead key found by the machine map:** `ragdollEnable` (in `skygfx.ini`, default `1`) has **no
consumer in `src/`** — `docs/ini_map.md` verdict `DEAD`. Ragdoll was never implemented
(`ragdoll.*` files are still PLANNED per File Inventory). Treat as inert.

## INI-only keys (no menu row)

14 parsed keys have **no ImGui/native menu row** (string not present in `menu_*.cpp` /
`debugmenu_ui.cpp`) — source-coverage-map §4. They can only be set by editing `skygfx.ini`.

| Key | Class | Notes |
|-----|-------|-------|
| `grassInstancing` | **user-facing lever** | flag for UI affordance (menu-row backlog) |
| `legacyFaithful` | **user-facing lever** | master vanilla-parity mode; forces many levers off |
| `reflectionMode` | **user-facing lever** | env reflection mode |
| `tagsBuildingPipe` | **user-facing lever** (deprecated) | follows `buildingPipe` automatically |
| `ivGradeMask` | internal | IV grade mask path |
| `ivMode` | read-only alias | migration alias → `ivGradeEnable` |
| `normalBufferOffset` / `normalBufferScale` | retired | reads commented out; accepted-but-ignored |
| `normalMapPlayerOnly` | config | ped/player-only normal maps |
| `raceDataDir` | path string | see `[Race]` table |
| `reflectionOverrides` | config blob | reflection override list |
| `stochastic` | alias | alias of `stochasticTexturing` |
| `uiPreset` | internal UI state | written by the menu itself |
| `waterOverrides` | CSV blob | per-body water overrides |

## See Also
- [[Vehicle Pipeline]] — Vehicle pipe options
- [[Backwards Compatibility]] — All settings verified
- [[Three-Codebase Comparison]] — Full INI comparison across codebases
- `docs/ini_map.md` — machine-generated key → consumer → default map (all 363 INI keys)
- `docs/reports/ini-key-audit.md` — key-level gap register (§A dead keys, §B undocumented)
