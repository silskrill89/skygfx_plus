# INI Key Audit (Q11)

Audit of the key tables in `docs/INI Configuration.md` against the parse and save sites in
`src/core/main_config.cpp`. Read-only audit of `src/`; no code edit.

- **Date:** 2026-12-24 (line numbers re-grepped 06:16-06:34 UTC)
- **Parser:** `readIniFile()` `src/core/main_config.cpp:960-2837`
- **Saver:** `saveConfigTo()` `src/core/main_config.cpp:2910-3454`
- **Fresh-INI defaults:** brand-new INI template `:2524-2658`; existing-INI `ADD_IF_MISSING` block `:2664-2820`

## Summary

| Metric | Count |
|---|---|
| Documented unique table keys in `docs/INI Configuration.md` | **153** |
| Documented keys with a parse site in `main_config.cpp` | **140** |
| Documented keys with no parse site | **13** |
| Parsed keys in `main_config.cpp` (active reads, comments excluded) | **326** |
| Parsed but undocumented | **186** |
| Parsed-only (never written by `saveConfigTo`) | **2** (`ivMode`, `stochastic`; both read-only aliases) |
| `saveConfigTo` writes with no parser | **0** |
| Documented `Parsed In` cells naming `config.cpp` / `main.cpp` | **153 of 153 wrong** - neither file parses keys; all parsing is in `main_config.cpp` |

Keys read outside `main_config.cpp` and whitelisted in `kExternalKeys` (`:2490-2495`):
`debugOverlay` (`src/core/debugmenu_ui.cpp:1419`), `forwardPlusFallback` (`src/render/forwardplus.cpp:182`),
`enableNormalMaps` (**not read anywhere**; only whitelisted at `:2492`), `stochastic` (read at `:2239`).

### Handle line numbers from the queue (re-grepped)

| Queue handle | Current line(s) |
|---|---|
| `gpuParticlesEnable` `~:2256-2257`, `:3275` | parse `:2356-2357`, save `:3404` (fresh-INI/ADD: none) |
| `ivGradeEnable` `~:1741-1755`, `:3038` | parse `:1820-1837` (read `:1820`, migration `:1821-1832`, family default `:1835-1837`), save `:3167`, ADD `:2704`, new-INI `:2587` |

## Top gaps by risk

1. **HIGH - every documented `Parsed In` cell points at files that no longer parse.** All 153
   documented table keys say `config.cpp` or `main.cpp`; `src/core/config.cpp` is not in the tree and
   `main.cpp` does not parse `skygfx.ini`. The single parser is `readIniFile()` in
   `main_config.cpp:960-2837`; the saver is `saveConfigTo()` `:2910-3454`. The `ivMode` citation
   `main_config.cpp:1719-1726` (`INI Configuration.md:282`) is also stale: the block is now `:1815-1837`.
2. **HIGH - 13 documented keys have no parse site:** `smaaPreset`, `smaaPredication`, `smaaTemporal`,
   `normalMapBuilding`, `normalMapVehicle`, `normalMapDebug`, `normalMapDebugMode`, `normalBufferOffset`,
   `normalBufferScale`, `sssPostProcessThreshold`, `enableNormalMaps`, `ps2ModulateVehicle`, `ps2grassFiles`.
   Split:
   - **Renamed key:** doc `enableNormalMaps` has zero readers; the parsed key is `normalMapEnable`
     (`:1489`, default `0`, save `:3090`) and is itself undocumented. `enableNormalMaps` is only
     whitelisted in `kExternalKeys` (`:2492`), so a user following the doc gets no effect.
   - **Retired but documented as active:** `normalBufferOffset`/`normalBufferScale` (reads commented
     `:1769-1770`; comment says "accepted but ignored"), `sssPostProcessThreshold` (read commented `:2042`,
     save commented `:3144`), `smaaPreset`/`smaaPredication`/`smaaTemporal` (Config slots are padding
     `_reserved_*`, `skygfx.h:448-450`; presets write `_reserved_smaaPreset`, `presets.cpp:61`).
   - **Never implemented:** `normalMapBuilding`, `normalMapVehicle`, `normalMapDebug`, `normalMapDebugMode`
     have zero references in `src/`.
   - **Deprecated/removed:** `ps2ModulateVehicle` (only commented in the new-INI template `:2546`),
     `ps2grassFiles` (read commented out `:1506`).
3. **HIGH - 186 parsed keys are undocumented.** The tables cover none of the `water*` surface (37 keys),
   none of the `[Shadows]` surface (12 section keys + `shadowContractEnable`, `sunShadowEnable`,
   `fixShadowDecalBias`, `fixShadowNearPlane`), none of the vehicle env/chrome/tonemap surface, and none of
   the load-order keys: `gamePreset` (`:1263`), `legacyCompat` (`:972-983`), `legacyFaithful` (`:2322`),
   `pipelineOverride` (`:1018`), `gta5Mode` (`:1032`), `noiseDetail` (`:2237`). `waterStyle` appears only in
   prose (`INI Configuration.md:305`), not in a key table. `gpuParticlesEnable` is the queue example
   (`:2356-2357`, save `:3404`). See the full list in section B.
4. **MEDIUM-HIGH - documented defaults differ from code/fresh-INI defaults:**
   - `infraredVision`, `nightVision`, `grainFilter`: doc `PS2`; `ps2pcMap` maps `""` to `1` (PC)
     (`:1578-1582`, reads `:1622-1626`).
   - `pipeChainIntensity`: doc `0.5`; code `0.3f` (`:1774`, comment "was 0.5").
   - `normalBufferEnable`: doc `0`; non-legacy default `1` (`:1765`; legacyIni -> 0).
   - `envFresnel`: doc `0.7` is legacy-only; non-legacy `0.4` (`:1403`).
   - `smaaEnable`: doc `1`; fresh INI writes `0` (`:2574`). `ssaoRadius` `0.8` vs fresh `1.0` (`:2570`);
     `ssaoPower` `1.5` vs `2.0` (`:2571`); `motionBlurStrength` `0.5` vs `0.4` (`:2576`);
     `sssPostProcessStrength` `0.3` vs `0.2` (`:2578`); `sssPostProcessEnable` `0` vs `1` (`:2577`);
     `skinEnhanceEnable`/`hairEnhanceEnable`/`vegetationEnhanceEnable` `0` vs `1` (`:2581-2583`).
   - IV grade: `ivDesaturation` doc `1.0` vs fresh `0.15` (`:2588`); `ivVignetteIntensity` `0.0` vs `0.15`
     (`:2592`); `ivVignetteRadius` `0.75` vs `0.70` (`:2593`); `ivBloomIntensity` `0.0` vs `0.05` (`:2595`);
     `ivExposure` `1.0` vs `2.5` (`:2596`); dead `ivSaturation`/`ivCurves` `0.0` vs `0.3`/`1.0` (`:2590-2591`).
   - Pipeline option lists omit accepted aliases: `pipeline` accepts `GTA5`/`GTAV`/`Modern` (`:1004-1014`),
     `buildingPipe` accepts `PC` (`:1304-1311`), `vehiclePipe` accepts `LCS` (`:1328`).
5. **MEDIUM - many documented tunables have no non-menu consumer at all (stored/menu-only).**
   Documented with zero consumer references: `normalMapIntensity`, `normalMapPlayerOnly`,
   `ssaoKernelSize`, `ssaoSampleCount`, `grassFixPlacement`, `envMapUseLODs` (comment `envmap.cpp:894`
   says inert), `skinWrapFactor`, `skinSpecularPower`, `skinSpecularStrength`, `hairAnisotropicPower`,
   `hairAnisotropicStrength`, `hairSSSStrength`, `hairEnhanceEnable`, `vegetationSSSStrength`,
   `vegetationAmbientBoost`, `vegetationEnhanceEnable`. Documented dead: `ivSaturation`, `ivCurves`,
   `ivWater`, `ivShadows`, `ivPeds`, `ivWeather` (`[IVDeadKey]`; clamp-only for the first two).
   Undocumented dead/inert: `sssIntensity`, `sssVegIntensity`, `sssSkinIntensity`, `sssClothIntensity`,
   `waterUnderwaterFog`, `waterReflectionFarClip`, `buildingPBRWetGGX`, the 7-key `[Effects]` stack
   (`:2287-2289`), the inert `[Shadows]` subset `shadowFilterQuality`, `shadowBlendMode`,
   `shadowDecalPass`, `shadowStatic` (`:2426-2429`), and `ambientMult`. Hidden keys: `waterOverrides`,
   `reflectionOverrides`. None of these has a non-menu consumer.
6. **MEDIUM - legacy alias precedence is subtle and partly guarded.** `iniGet2()` (`:725-733`) makes the
   section value win and `[SkyGfx]` the fallback. New `ivGradeEnable` wins over `ivMode` (`:1820-1832`).
   `[GTAIV]` live aliases are normalised to `-1` in memory (`:1941-1944`) and saved as `-1` (`:3181-3185`).
   `ADD_IF_MISSING` guards `ivBuilding`/`ivVehicle`/`ivColorFilter`/`ivTone` only on `[GTAIV]` presence
   (`:2724-2732`), not on the `[SkyGfx]` fallback; writing `[GTAIV] ivBuilding=-1` can shadow a
   `[SkyGfx]` alias on the next load (the Q01 gap). `ivWater`/`ivShadows`/`ivPeds`/`ivWeather` are added
   unconditionally (`:2730`, `:2733-2735`), while the live aliases are guarded.
7. **LOW - save asymmetry is clean.** Only `ivMode` and `stochastic` are parsed and never written by
   `saveConfigTo` (both intentional read-only aliases). Every `saveConfigTo` write has a parser (0 gaps).
   Retired `normalBufferOffset`/`normalBufferScale`/`sssPostProcessThreshold` are neither parsed nor saved;
   existing user lines are left untouched in the file.

## A. Documented keys (153)

Columns: **Parse site** = first active read line in `main_config.cpp` (`readIniFile()` unless noted);
**Code default** = default expression at the read site (`c->field` = preset/self seed); **Save site** =
first `cfg.set` in `saveConfigTo()` (`new:` = fresh-INI template, `add:` = `ADD_IF_MISSING` section);
**Consumer** = top non-menu/non-preset references with count; **Audit note** = doc-vs-code discrepancy.

### Pipeline Selection

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `pipeline` | :971 | `PBR` (map `""`->PIPELINE_PBR; legacyIni -> -1) | :2960 (new:2531; add:2671) | render/buildingPipe.cpp (16); rw/normalmap_plugin.cpp (14) | Doc options omit `GTA5`/`GTAV` and `Modern` alias (:1004-1014); legacyIni -> -1 (:1015). |
| `qualityPreset` | :1084 | legacyIni ? -1 : 3 | :2965 (new:2533; add:2673) | preset switch :1090; c->qualityPresetLive -> pipeline_state.cpp:1761 | Doc `3`; legacyIni -> -1; preset-seeded (:1084). |
| `buildingPipe` | :1312 | pipeline-derived (map `""` -> -1; legacyIni -> 0) | :2970 | render/buildingPipe.cpp (5); render/vehiclePipe.cpp (5) | Doc options omit `PC` alias -> BUILDING_XBOX (:1304-1311). |
| `vehiclePipe` | :1335 | pipeline-derived (map `""` -> -1; legacyIni -> 0) | :2974 | render/envmap.cpp (7); render/vehiclePipe.cpp (6) | Doc options omit `LCS` alias -> CAR_LCS (:1328). |
| `colorFilter` | :1584 | `PC` (map `""`->COLORFILTER_PC) | :2978 | render/postfx_colourfilter_switch.cpp (15); render/postfx_ivgrade_draw.cpp (2) | Map `""`->PC (:1566-1576) matches doc default. |

### Core Rendering

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `ps2Modulate` | :1299 | `0` | :2994 | default seed for ps2ModulateBuilding/Grass (:1356, :1502); presets.cpp:71-73 | - |
| `dualPass` | :1301 | `0` | :2995 | default seed for dualPass* (:1358, :1381, :1504, :1518, :1520); presets.cpp | - |
| `ps2ModulateBuilding` | :1356 | `c->ps2ModulateGlobal` (preset/self seed) | :2998 | render/buildingPipe.cpp (2); core/main.cpp (1) | - |
| `dualPassBuilding` | :1358 | `c->dualPassGlobal` (preset/self seed) | :2999 | render/buildingPipe.cpp (3); core/main.cpp (1) | - |
| `dualPassVehicle` | :1381 | `c->dualPassGlobal` (preset/self seed) | :3004 | render/vehiclePipe.cpp (9); core/main_scene.cpp (2) | - |
| `dualPassGrass` | :1504 | `c->dualPassGlobal` (preset/self seed) | :3006 | core/main_grass.cpp (3); core/main.cpp (1) | - |
| `dualPassDefault` | :1518 | `c->dualPassGlobal` (preset/self seed) | :3007 | core/main_ped.cpp (3); core/main.cpp (1) | - |
| `dualPassPed` | :1520 | `c->dualPassGlobal` (preset/self seed) | :3008 | core/main_ped.cpp (3); core/main.cpp (1) | - |
| `detailMaps` | :1351 | `c->detailMaps` (preset/self seed) | :2996 | render/bld_receipts.cpp (4); render/bld_variants.cpp (2) | preset-seeded `c->detailMaps`; doc `0` nominal (:1351). |
| `stochasticTexturing` | :1353 | `c->stochastic` (preset/self seed) | :2997 | extras/texdb_parse.cpp (8); extras/texdb_detail.cpp (4) | preset-seeded `c->stochastic`; also legacy fallback for noiseDetail (:2238); save also writes noiseDetail :3429. |
| `usePCTimecyc` | :1627 | `0` | :3304 | render/postfx_colourfilter_switch.cpp (1) | - |
| `grassAddAmbient` | :1505 | `0` | :3010 | core/main.cpp (1); core/main_grass.cpp (1) | - |
| `grassBackfaceCull` | :1508 | `1` | :3011 | core/main.cpp (1); core/main_grass.cpp (1) | - |
| `grassFixPlacement` | :1507 | `0` | :3012 | none (stored only; menu row only) | - |
| `pedShadows` | :1545 (parseShadowToggle) | `boolMap(-1)` | :3017 | render/shadows.cpp (7); core/main_misc.cpp (2) | Sentinel `-1` via boolMap (matches doc "from game"). |
| `stencilShadows` | :1547 (parseShadowToggle) | `boolMap(-1)` | :3018 | render/shadows.cpp (7); core/main_misc.cpp (2) | Sentinel `-1` via boolMap (matches doc "from game"). |
| `disableClouds` | :1548 | `0` | :3333 | core/main.cpp (1); core/main_exports.h (1) | - |
| `disableGamma` | :1553 | `0` | :3334 | core/main.cpp (1); core/main_exports.h (1) | - |
| `fixPcCarLight` | :1688 | `0` | :3335 | core/main_hooks.cpp (2); core/main.cpp (1) | - |
| `lightningIlluminatesWorld` | :1564 | `0` | :3033 | core/main.cpp (1); render/buildingPipe.cpp (1) | - |
| `fixShadows` | :1555 | `0` | :3339 | render/shadows.cpp (9); render/shadows.h (2) | - |
| `transparentLockon` | :1554 | `0` | :3338 | core/main.cpp (1); core/main_exports.h (1) | - |
| `explicitBuildingPipe` | :1689 | `-1` | :3344 | core/main_hooks.cpp:432 (explicitBuildingPipe = explicitBuildingPipe_tmp); buildingPipe.cpp | - |

### Environment Mapping

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `envMapSize` | :1460 | `legacyIni ? 256 : c->envMapSize` | :3084 | render/envmap.cpp (6); render/neo_env.cpp (3) | preset-seeded `c->envMapSize`; legacyIni -> 256 (:1460). |
| `envMapUseLODs` | :1471 | `0` | :3086 | none (inert for capture; comment render/envmap.cpp:894) | - |
| `envMapFarClipMult` | :1470 | `legacyIni ? 1.0f : c->envMapFarClipMult` | :3085 | render/envmap.cpp (2); core/main.cpp (1) | preset-seeded `c->envMapFarClipMult`; legacyIni -> 1.0 (:1470). |
| `envShininessMult` | :1385 | `1.0` | :3052 | render/vehiclePipe.cpp (8); render/vehicle_env.cpp (7) | - |
| `envSpecularityMult` | :1386 | `1.0` | :3053 | render/vehiclePipe.cpp (7); render/vehicle_env.cpp (7) | - |
| `envPower` | :1387 | `20.0` | :3054 | render/vehicle_env.cpp (8); render/vehiclePipe.cpp (2) | - |
| `envFresnel` | :1403 | `legacyIni ? 0.7f : 0.4f` | :3055 | render/vehicle_env.cpp (9); core/main.cpp (1) | Doc `0.7` is legacy-only; non-legacy default `0.4` (:1403). |
| `neoShininessMult` | :1383 | `1.0` | :3050 | core/main.cpp (1); render/neo_render.cpp (1) | - |
| `neoSpecularityMult` | :1384 | `1.0` | :3051 | core/main.cpp (1); render/neo_render.cpp (1) | - |
| `leedsShininessMult` | :1382 | `1.0` | :3049 | core/main.cpp (1); render/vehiclePipe.cpp (1) | - |
| `sunGlare` | :1494 | `-1` | :3013 | core/main_lights.cpp (4); core/main.cpp (1) | - |
| `neoWaterDrops` | :1681 | `-1` | :3014 | render/neoWaterdrops.cpp (6); core/main.cpp (1) | - |
| `neoBloodDrops` | :1687 | `0` | :3015 | core/main.cpp (1); render/neoWaterdrops.cpp (1) | - |

### Color Filters & Vision

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `infraredVision` | :1622 | `PC` (map `""`->1) | :3351 | render/custom_mode.cpp (2); render/mobile.cpp (2) | MISMATCH: doc default `PS2`; ps2pcMap `""`->1 (PC) at :1578-1582. |
| `nightVision` | :1624 | `PC` (map `""`->1) | :3352 | render/custom_mode.cpp (2); render/mobile.cpp (2) | MISMATCH: doc default `PS2`; ps2pcMap `""`->1 (PC). |
| `grainFilter` | :1626 | `PC` (map `""`->1) | :3353 | render/custom_mode.cpp (2); render/mobile.cpp (2) | MISMATCH: doc default `PS2`; ps2pcMap `""`->1 (PC). |
| `blurLeft` | :1629 | `4000` | :3298 | core/main.cpp (1) | - |
| `blurRight` | :1633 | `4000` | :3300 | core/main.cpp (1) | - |
| `blurTop` | :1631 | `4000` | :3299 | core/main.cpp (1) | - |
| `blurBottom` | :1635 | `4000` | :3301 | core/main.cpp (1) | - |
| `rgb1Mult` | :1619 | `1.0f` | :3307 | render/postfx_colourfilter_switch.cpp (3); core/main.cpp (1) | - |
| `rgb2Mult` | :1620 | `1.0f` | :3308 | render/postfx_colourfilter_switch.cpp (3); core/main.cpp (1) | - |

### Radiosity

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `radiosity` | :1649 | `Shader` (map `""`->1) | :3039 | render/postfx_radiosity_body.cpp (4); render/custom_mode.cpp (2) | - |
| `doRadiosity` | :1639 | `4000` | :3034 | render/custom_mode.cpp (2); render/mobile.cpp (2) | Sentinel `4000` -> `original_bRadiosity` (matches doc "from game"). |
| `radiosityFilterPasses` | :1657 | `2` | :3044 | core/main.cpp (1) | - |
| `radiosityRenderPasses` | :1658 | `1` | :3045 | core/main.cpp (1) | - |
| `radiosityIntensity` | :1659 | `0x23` | :3046 | core/main.cpp (1) | - |

### VCS Trails

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `vcsTrails` | :1652 | `0` | :3040 | render/pc_patched_mode.cpp (2); render/postfx_radiosity_body.cpp (2) | - |
| `trailsLimit` | :1653 | `80` | :3041 | render/postfx_radiosity_body.cpp (1) | - |
| `trailsIntensity` | :1654 | `38` | :3042 | render/postfx_radiosity_body.cpp (1) | - |
| `trailsResolution` | :1655 | `1` | :3043 | render/postfx_radiosity_vcs.cpp (2) | - |

### Z-Write Threshold

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `zwriteThreshold` | :1700 | `128` | :3094 | extras/texdb_parse.cpp (8); core/main_scene.cpp (6) | - |
| `zwriteThresholdGrass` | :1704 | `128` | :3095 | core/main_grass.cpp (2); core/main.cpp (1) | - |
| `zwriteThresholdPed` | :1708 | `128` | :3096 | core/main_ped.cpp (3); core/main.cpp (1) | - |

### YCbCr Correction

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `YCbCrCorrection` | :1724 | `0` | :3106 | core/main.cpp (1) | - |
| `lumaScale` | :1725 | `219.0f/255.0f` | :3107 | core/main.cpp (1); render/PostFXPipeline.h (1) | - |
| `lumaOffset` | :1726 | `16.0f/255.0f` | :3108 | core/main.cpp (1); render/PostFXPipeline.h (1) | - |
| `CbScale` | :1727 | `1.23f` | :3109 | core/main.cpp (1); render/PostFXPipeline.h (1) | - |
| `CbOffset` | :1728 | `0.0f` | :3110 | core/main.cpp (1); render/PostFXPipeline.h (1) | - |
| `CrScale` | :1729 | `1.23f` | :3111 | core/main.cpp (1); render/PostFXPipeline.h (1) | - |
| `CrOffset` | :1730 | `0.0f` | :3112 | core/main.cpp (1); render/PostFXPipeline.h (1) | - |

### Height Fog

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `heightFogEnable` | :2000 | `legacyIni ? 0 : c->heightFogEnable` | :3192 | render/postfx_atmos.cpp (1); render/postfx_receipts.cpp (1) | - |
| `heightFogDensity` | :2001 | `c->heightFogDensity` (preset/self seed) | :3193 | render/postfx_atmos.cpp (1) | - |
| `heightFogHeightFalloff` | :2002 | `c->heightFogHeightFalloff` (preset/self seed) | :3194 | render/postfx_atmos.cpp (1) | - |
| `heightFogStartHeight` | :2003 | `c->heightFogStartHeight` (preset/self seed) | :3195 | render/postfx_atmos.cpp (2) | - |
| `heightFogR` | :2004 | `c->heightFogR` (preset/self seed) | :3196 | render/postfx_atmos.cpp (1) | - |
| `heightFogG` | :2005 | `c->heightFogG` (preset/self seed) | :3197 | render/postfx_atmos.cpp (1) | - |
| `heightFogB` | :2006 | `c->heightFogB` (preset/self seed) | :3198 | render/postfx_atmos.cpp (1) | - |
| `heightFogTimecycleScale` | :2007 | `c->heightFogTimecycleScale` (preset/self seed) | :3199 | render/postfx_atmos.cpp (2) | - |

### God Rays

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `godRaysEnable` | :2010 | `legacyIni ? 0 : c->godRaysEnable` | :3202 | render/postfx_atmos.cpp (1); render/postfx_receipts.cpp (1) | - |
| `godRaysExposure` | :2011 | `c->godRaysExposure` (preset/self seed) | :3203 | render/postfx_fx_passes.cpp (2); render/postfx_atmos.cpp (1) | - |
| `godRaysDecay` | :2012 | `c->godRaysDecay` (preset/self seed) | :3204 | render/postfx_atmos.cpp (1) | - |
| `godRaysDensity` | :2013 | `c->godRaysDensity` (preset/self seed) | :3205 | render/postfx_atmos.cpp (1) | - |
| `godRaysWeight` | :2014 | `c->godRaysWeight` (preset/self seed) | :3206 | render/postfx_atmos.cpp (1) | - |
| `godRaysNumSamples` | :2015 | `c->godRaysNumSamples` (preset/self seed) | :3207 | render/postfx_atmos.cpp (1) | - |

### SMAA (Anti-Aliasing)

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `smaaEnable` | :1752 | `c->smaaEnable` (preset/self seed) | :3130 (new:2574; add:2684) | render/postfx_finaleffects.cpp (3); render/postfx_temporal.cpp (3) | preset-seeded `c->smaaEnable`; new-INI writes `0` (:2574) vs doc `1`. |
| `smaaPreset` | none | doc claims `3` | none | none | UNPARSED: Config field is padding `_reserved_smaaPreset` (skygfx.h:448); presets write it presets.cpp:61; no INI reader. |
| `smaaPredication` | none | doc claims `0` | none | none | UNPARSED: padding `_reserved_smaaPredication` (skygfx.h:449); no reader. |
| `smaaTemporal` | none | doc claims `0` | none | none | UNPARSED: padding `_reserved_smaaTemporal` (skygfx.h:450); no reader (postfx_smaa_pass.cpp:754 is a log tag only). |

### SSAO (Ambient Occlusion)

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `ssaoEnable` | :1734 | `c->ssaoEnable` (preset/self seed) | :3115 | entities/chars_render.cpp (3); render/postfx_colourfilter_switch.cpp (3) | preset-seeded `c->ssaoEnable`; fresh INI omits key (:2568 comment). |
| `ssaoRadius` | :1736 | `c->ssaoRadius` (preset/self seed) | :3116 (new:2570; add:2678) | render/PostFXPipeline.h (2); core/main.cpp (1) | preset-seeded; new-INI writes `1.0` (:2570) vs doc `0.8`. |
| `ssaoPower` | :1737 | `c->ssaoPower` (preset/self seed) | :3117 (new:2571; add:2679) | render/PostFXPipeline.h (2); core/main.cpp (1) | preset-seeded; new-INI writes `2.0` (:2571) vs doc `1.5`. |
| `ssaoKernelSize` | :1738 | `c->ssaoKernelSize` (preset/self seed) | :3118 (new:2572; add:2680) | none (stored only; menu row only) | preset-seeded; new-INI writes `16` (:2572), matches doc. |
| `ssaoSampleCount` | :1739 | `c->ssaoSampleCount` (preset/self seed) | :3119 (new:2573; add:2681) | none (stored only; menu row only) | preset-seeded; new-INI writes `16` (:2573), matches doc. |

### Motion Blur

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `motionBlurEnable` | :1755 | `legacyIni ? 0 : c->motionBlurEnable` | :3133 (new:2575; add:2685) | render/postfx_temporal.cpp (2); render/custom_mode.cpp (1) | preset-seeded; legacyIni -> 0; new-INI writes `0` (:2575), matches doc. |
| `motionBlurStrength` | :1756 | `c->motionBlurStrength` (preset/self seed) | :3134 (new:2576; add:2686) | render/custom_mode.cpp (1); render/postfx_temporal.cpp (1) | preset-seeded; new-INI writes `0.4` (:2576) vs doc `0.5`. |
| `motionBlurRadial` | :1757 | `c->motionBlurRadial` (preset/self seed) | :3135 | render/custom_mode.cpp (1); render/postfx_temporal.cpp (1) | preset-seeded `c->motionBlurRadial`. |
| `motionBlurSpeedFactor` | :1758 | `c->motionBlurSpeedFactor` (preset/self seed) | :3136 | render/custom_mode.cpp (1); render/postfx_temporal.cpp (1) | preset-seeded `c->motionBlurSpeedFactor`. |
| `motionBlurCameraAware` | :1759 | `c->motionBlurCameraAware` (preset/self seed) | :3137 | render/custom_mode.cpp (1); render/postfx_temporal.cpp (1) | preset-seeded `c->motionBlurCameraAware`. |

### SSS Post-Process

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `sssPostProcessEnable` | :2065 | `legacyIni ? 0 : c->sssPostProcessEnable` | :3140 (new:2577; add:2687) | entities/chars_render.cpp (4); render/custom_mode.cpp (1) | preset-seeded; new-INI writes `1` (:2577) vs doc `0`. |
| `sssPostProcessStrength` | :2034 | `c->sssPostProcessStrength` (preset/self seed) | :3141 (new:2578; add:2688) | entities/chars_render.cpp (1); render/custom_mode.cpp (1) | preset-seeded; new-INI writes `0.2` (:2578) vs doc `0.3`. |
| `sssPostProcessRadius` | :2035 | `c->sssPostProcessRadius` (preset/self seed) | :3142 | entities/chars_render.cpp (1); render/custom_mode.cpp (1) | preset-seeded `c->sssPostProcessRadius`. |
| `sssPostProcessThreshold` | none | doc claims `0.1` | none | none | UNPARSED: read commented out :2042; save commented out :3144; Config field retained. |

### Skin Enhancement

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `skinEnhanceEnable` | :2066 | `legacyIni ? 0 : c->skinEnhanceEnable` | :3148 (new:2581; add:2694) | entities/chars_render.cpp (2); render/custom_mode.cpp (1) | preset-seeded; new-INI writes `1` (:2581) vs doc `0`. |
| `skinWrapFactor` | :2049 | `c->skinWrapFactor` (preset/self seed) | :3149 | none (stored only; menu row only) | preset-seeded `c->skinWrapFactor`. |
| `skinSpecularPower` | :2050 | `c->skinSpecularPower` (preset/self seed) | :3150 | none (stored only; menu row only) | preset-seeded `c->skinSpecularPower`. |
| `skinSpecularStrength` | :2051 | `c->skinSpecularStrength` (preset/self seed) | :3151 | none (stored only; menu row only) | preset-seeded `c->skinSpecularStrength`. |
| `skinSSSStrength` | :2052 | `c->skinSSSStrength` (preset/self seed) | :3152 | entities/chars_render.cpp (6); render/custom_mode.cpp (1) | preset-seeded `c->skinSSSStrength`. |

### Hair Enhancement

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `hairEnhanceEnable` | :2067 | `legacyIni ? 0 : c->hairEnhanceEnable` | :3155 (new:2582; add:2695) | none (stored only; menu row only) | preset-seeded; new-INI writes `1` (:2582) vs doc `0`. |
| `hairAnisotropicPower` | :2055 | `c->hairAnisotropicPower` (preset/self seed) | :3156 | none (stored only; menu row only) | preset-seeded `c->hairAnisotropicPower`. |
| `hairAnisotropicStrength` | :2056 | `c->hairAnisotropicStrength` (preset/self seed) | :3157 | none (stored only; menu row only) | preset-seeded `c->hairAnisotropicStrength`. |
| `hairSSSStrength` | :2057 | `c->hairSSSStrength` (preset/self seed) | :3158 | none (stored only; menu row only) | preset-seeded `c->hairSSSStrength`. |

### Vegetation Enhancement

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `vegetationEnhanceEnable` | :2068 | `legacyIni ? 0 : c->vegetationEnhanceEnable` | :3161 (new:2583; add:2696) | none (stored only; menu row only) | preset-seeded; new-INI writes `1` (:2583) vs doc `0`. |
| `vegetationSSSStrength` | :2060 | `c->vegetationSSSStrength` (preset/self seed) | :3162 | none (stored only; menu row only) | preset-seeded `c->vegetationSSSStrength`. |
| `vegetationAmbientBoost` | :2061 | `c->vegetationAmbientBoost` (preset/self seed) | :3163 | none (stored only; menu row only) | preset-seeded `c->vegetationAmbientBoost`. |

### Normal Mapping

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `enableNormalMaps` | none | doc claims `1` | none | none | UNPARSED: zero readers; whitelisted as external known key :2492; actual parser key is `normalMapEnable` :1489. |
| `normalMapIntensity` | :1490 | `1.0f` | :3090 (new:2585) | none (stored only; menu row only) | - |
| `normalMapPlayerOnly` | :1491 | `1` | :3091 (new:2586) | none (stored only; menu row only) | - |
| `normalMapBuilding` | none | doc claims `1` | none | none | UNPARSED: zero references in src/. |
| `normalMapVehicle` | none | doc claims `1` | none | none | UNPARSED: zero references in src/. |
| `normalMapDebug` | none | doc claims `0` | none | none | UNPARSED: zero references in src/. |
| `normalMapDebugMode` | none | doc claims `0` | none | none | UNPARSED: zero references in src/. |

### Normal Buffer (Faux)

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `normalBufferEnable` | :1765 | `legacyIni ? 0 : 1` | :3216 (add:2740) | render/postfx_pipechain_pass.cpp (3); render/postfx_colourfilter_switch.cpp (2) | MISMATCH: doc `0`; non-legacy default `1` (:1765); legacyIni -> 0. |
| `normalBufferOffset` | none | doc claims `0.5` | none | none | UNPARSED/retired: read commented :1769; save commented :3218 (comment :1767-1770 says accepted but ignored). |
| `normalBufferScale` | none | doc claims `1.0` | none | none | UNPARSED/retired: read commented :1770; save commented :3219. |

### Pipe Chain (4-Pass)

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `pipeChainEnable` | :1773 | `0` | :3221 (add:2741) | render/postfx_pipechain_pass.cpp (2); render/postfx_receipts.cpp (2) | - |
| `pipeChainIntensity` | :1774 | `0.3f` | :3222 | render/postfx_pipechain_pass.cpp (3) | MISMATCH: doc `0.5`; code default `0.3f` (:1774 comment "was 0.5"). |

### GTA IV Grade and Preset

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `ivGradeEnable` | :1820 | IV pipe/filter family default (`1` if any of buildingPipe/vehiclePipe/colorFilter is GTAIV, else `0`); preset owns column when `gamePreset` is real | :3167 (new:2587; add:2704) | render/postfx_ivgrade_draw.cpp (4); render/buildingPipe.cpp (2) | Matches doc: new key wins :1824-1832; IV family default :1835-1837; preset owns column :1816-1818. Doc line citation `1719-1726` is stale. |
| `ivGradeMask` | :1959 | `0x7F` | :3189 (add:2736) | render/postfx_ivgrade_draw.cpp (2) | Doc `0x7F` matches read default :1959; ADD_IF_MISSING :2736. |
| `ivDesaturation` | :1842 | `c->ivDesaturation` (preset/self seed) | :3168 (new:2588; add:2705) | render/postfx_ivgrade_draw.cpp (2); core/main.cpp (1) | preset-seeded; new-INI writes `0.15` (:2588) vs doc `1.0`. |
| `ivGamma` | :1843 | `c->ivGamma` (preset/self seed) | :3169 (new:2589; add:2706) | render/postfx_ivgrade_draw.cpp (2); core/main.cpp (1) | preset-seeded `c->ivGamma`; new-INI writes `1.0` (:2589), matches doc. |
| `ivSaturation` | :1846 | `c->ivSaturation` (preset/self seed) | :3170 (new:2590; add:2707) | none (dead stored key; clampIvGradeParams :841 only) | DEAD stored key; new-INI writes `0.3` (:2590) vs doc `0.0`. |
| `ivCurves` | :1847 | `c->ivCurves` (preset/self seed) | :3171 (new:2591; add:2708) | none (dead stored key; clampIvGradeParams :842 only) | DEAD stored key; new-INI writes `1.0` (:2591) vs doc `0.0`. |
| `ivVignetteIntensity` | :1850 | `c->ivVignetteIntensity` (preset/self seed) | :3172 (new:2592; add:2709) | render/postfx_ivgrade_draw.cpp (2); core/main.cpp (1) | preset-seeded; new-INI writes `0.15` (:2592) vs doc `0.0`. |
| `ivVignetteRadius` | :1851 | `c->ivVignetteRadius` (preset/self seed) | :3173 (new:2593; add:2710) | render/postfx_ivgrade_draw.cpp (2); core/main.cpp (1) | preset-seeded; new-INI writes `0.70` (:2593) vs doc `0.75`. |
| `ivVignetteContrast` | :1852 | `c->ivVignetteContrast` (preset/self seed) | :3174 (new:2594; add:2711) | render/postfx_ivgrade_draw.cpp (2); core/main.cpp (1) | preset-seeded `c->ivVignetteContrast`; new-INI `1.5` (:2594), matches doc. |
| `ivBloomIntensity` | :1853 | `c->ivBloomIntensity` (preset/self seed) | :3175 (new:2595; add:2712) | render/postfx_ivgrade_draw.cpp (2); core/main.cpp (1) | preset-seeded; new-INI writes `0.05` (:2595) vs doc `0.0`. |
| `ivExposure` | :1854 | `c->ivExposure` (preset/self seed) | :3176 (new:2596; add:2713) | render/postfx_ivgrade_draw.cpp (2); core/main.cpp (1) | preset-seeded; new-INI writes `2.5` (:2596) vs doc `1.0`. |

### `[GTAIV]` section keys (load-time aliases and dead keys)

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `ivBuilding` | :1866 (readint2) | `-1` | [GTAIV]:3181 (add:2725) | load-time alias -> buildingPipe (:1872-1888); normalised -1 :1941 | Matches doc: alias; save writes normalised -1 :3181; ADD guarded by [GTAIV] presence only :2724 (Q01). |
| `ivVehicle` | :1867 (readint2) | `-1` | [GTAIV]:3182 (add:2727) | load-time alias -> vehiclePipe (:1889-1906); normalised -1 :1942 | Matches doc: alias; save writes normalised -1 :3182; ADD guard :2726 (Q01). |
| `ivColorFilter` | :1868 (readint2) | `-1` | [GTAIV]:3183 (add:2729) | load-time alias -> colorFilter (:1907-1918); normalised -1 :1943 | Matches doc: alias; save writes normalised -1 :3183; ADD guard :2728 (Q01). |
| `ivTone` | :1869 (readint2) | `-1` | [GTAIV]:3185 (add:2732) | load-time alias -> ivGradeEnable (:1919-1924); normalised -1 :1944 | Matches doc: 0/1 -> ivGradeEnable :1919-1924; save writes normalised -1 :3185. |
| `ivWater` | :1947 (readint2) | `-1` | [GTAIV]:3184 (add:2730) | none (dead stored key; [IVDeadKey] :1952-1956) | Doc dead key matches; stored, [IVDeadKey]; ADD unconditional :2730. |
| `ivShadows` | :1948 (readint2) | `-1` | [GTAIV]:3186 (add:2733) | none (dead stored key; [IVDeadKey] :1952-1956) | Doc dead key matches; stored, [IVDeadKey]; ADD unconditional :2733. |
| `ivPeds` | :1949 (readint2) | `-1` | [GTAIV]:3187 (add:2734) | none (dead stored key; [IVDeadKey] :1952-1956) | Doc dead key matches; stored, [IVDeadKey]; ADD unconditional :2734. |
| `ivWeather` | :1950 (readint2) | `-1` | [GTAIV]:3188 (add:2735) | none (dead stored key; [IVDeadKey] :1952-1956) | Doc dead key matches; stored, [IVDeadKey]; ADD unconditional :2735. |

### Debug / Misc

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `keySwitch` | :989 | `0x0` (kept if absent) | :2988 | render/shader_variants.cpp (6); render/state_txn.cpp (3) | Read only when present :989-991; default 0 from zero-init. |
| `keyReload` | :992 | `0x0` (kept if absent) | :2990 | render/shader_variants.cpp (6); render/state_txn.cpp (3) | Read only when present :992-994; default 0 from zero-init. |
| `privateHooks` | :1961 | `0` | :3336 | core/main_hooks.cpp (2); core/main.cpp (1) | - |
| `forceWindShader` | :1964 | `0` | :3337 | rw/extendedplg.cpp (2); core/main.cpp (1) | - |
| `coronaZtest` | :1712 | `-1` | :3099 | render/corona_window.cpp (3); core/main.cpp (1) | - |

### Deprecated / Removed Keys

| Key | Parse site | Code default | Save site | Consumer | Audit note |
|---|---|---|---|---|---|
| `ps2ModulateVehicle` | none | doc claims `Use dualPassVehicle instead` | none | none | UNPARSED: no read; only commented in new-INI template :2546. |
| `ps2grassFiles` | none | doc claims `Was commented out in aap, never used` | none | none | UNPARSED/removed: read is commented out :1506. |
| `tagsBuildingPipe` | :1696 | follows `buildingPipe` | :2982 | presets.cpp:149 (PresetDivergentField); core/main.cpp:369 (X macro) | Deprecated but still parsed :1696 and saved :2982. |
| `ivMode` | :1821 | absent (migration alias; see :1821) | none | -> c->ivGradeEnable; render/postfx_ivgrade_draw.cpp:180-201 | Alias only; read :1821; not saved (save writes ivGradeEnable :3167). Doc citation `1719-1726` is stale. |

## B. Parsed but undocumented (186)

Columns as in section A. **Section** is the first-lookup section of the key (`iniGet2` falls back to
`[SkyGfx]`; `readint2`/`readfloat2` keys read `[Section]` first). `save` column includes the `[Section]`
only when it is not `[SkyGfx]`.

### B1. `[Shadows]`, `[Ped]`, `[Effects]`, `[Core]`, `[General]` (27)

| Key | Section | Parse site | Default | Save site | Consumer | Status / note |
|---|---|---|---|---|---|---|
| `shadowBiasLift` | `Shadows` | :2473 (readfloat2) | `1.0f` | [Shadows]:3031 (new:2654; add:2816) | render/shadows.cpp (1) | - |
| `shadowBiasModel` | `Shadows` | :2470 (readint2) | `0` | [Shadows]:3030 (new:2653; add:2815) | render/shadows.cpp (1) | runtime shadow bias model, default 0 off; consumed by shadowContract. |
| `shadowBiasSlope` | `Shadows` | :2476 (readfloat2) | `1.0f` | [Shadows]:3032 (new:2655; add:2817) | render/shadows.cpp (1) | - |
| `shadowBlendMode` | `Shadows` | :2443 (readint2) | `0` | [Shadows]:3024 (new:2645; add:2809) | none (inert [Shadows] surface; comment :2426-2429) | inert [Shadows] surface (:2426-2429). |
| `shadowDarkness` | `Shadows` | :2440 (readint2) | `50` | [Shadows]:3023 (new:2644; add:2808) | render/shadows.cpp (2); render/shadows.h (2) | - |
| `shadowDecalPass` | `Shadows` | :2449 (readint2) | `1` | [Shadows]:3026 (new:2647; add:2811) | none (inert [Shadows] surface; comment :2426-2429) | inert [Shadows] surface (:2426-2429). |
| `shadowFilterQuality` | `Shadows` | :2437 (readint2) | `0` | [Shadows]:3022 (new:2643; add:2807) | none (inert [Shadows] surface; comment :2426-2429) | inert [Shadows] surface (:2426-2429). |
| `shadowMode` | `Shadows` | :2431 (readint2) | `1` | [Shadows]:3021 (new:2642; add:2806) | render/shadowContract.cpp:2960; render/bld_shadow.cpp:185 | parsed into [Shadows] surface; consumed by shadowContract/bld_shadow. |
| `shadowPed` | `Shadows` | :2453 (readint2) | `-1` | [Shadows]:3027 (new:2649; add:2812) | render/shadows.cpp (1) | - |
| `shadowStatic` | `Shadows` | :2465 (readint2) | `-1` | [Shadows]:3029 (new:2651; add:2814) | none (inert [Shadows] surface; comment :2426-2429) | inert [Shadows] surface (:2426-2429). |
| `shadowStencilVolumes` | `Shadows` | :2446 (readint2) | `1` | [Shadows]:3025 (new:2646; add:2810) | render/shadows.cpp (1); render/shadows.h (1) | - |
| `shadowVehicle` | `Shadows` | :2459 (readint2) | `-1` | [Shadows]:3028 (new:2650; add:2813) | render/shadows.cpp (1); render/shadows.h (1) | - |
| `NoiseQuality` | `General` | :1000 | `0` | [General]:3346 (new:2658; add:2820) | refreshIni :453 -> GenerateUtilityTexture (utility noise) | `[General]`; global utility noise resolution 32/128/512/1024. |
| `ambientClampEnable` | `Ped` | :2229 (readint2) | `0` | [Ped]:3367 | render/pipeline_ambient.cpp (1) | - |
| `ambientFloor` | `Ped` | :2226 (readfloat2) | `0.10f` | [Ped]:3366 | render/buildingPipe.cpp (1); render/pipeline_ambient.cpp (1) | - |
| `ambientMult` | `Ped` | :2232 (readfloat2) | `1.0f` | [Ped]:3368 | none (stored only; no non-menu consumer) | - |
| `defaultCbShaderHygiene` | `Core` | :2271 (readint2) | `1` | [Core]:3387 | core/main_ped.cpp (3); entities/chars_render.cpp (1) | - |
| `effectsEnable` | `Effects` | :2290 (readint2) | `0` | [Effects]:3379 (add:2794) | none (inert [Effects] stack; comment :2287-2289) | inert [Effects] stack by design (:2287-2289). |
| `emberFxEnable` | `Effects` | :2299 (readint2) | `0` | [Effects]:3382 (add:2797) | none (inert [Effects] stack; comment :2287-2289) | inert [Effects] stack by design. |
| `fireFxEnable` | `Effects` | :2293 (readint2) | `0` | [Effects]:3380 (add:2795) | none (inert [Effects] stack; comment :2287-2289) | inert [Effects] stack by design. |
| `fireFxHalfRes` | `Effects` | :2308 (readint2) | `1` | [Effects]:3385 (add:2800) | none (inert [Effects] stack; comment :2287-2289) | inert [Effects] stack by design. |
| `fireFxMaxPuffs` | `Effects` | :2305 (readint2) | `96` | [Effects]:3384 (add:2799) | none (inert [Effects] stack; comment :2287-2289) | inert [Effects] stack by design. |
| `fireFxTier` | `Effects` | :2302 (readint2) | `0` | [Effects]:3383 (add:2798) | none (inert [Effects] stack; comment :2287-2289) | inert [Effects] stack by design. |
| `smokeFxEnable` | `Effects` | :2296 (readint2) | `0` | [Effects]:3381 (add:2796) | none (inert [Effects] stack; comment :2287-2289) | inert [Effects] stack by design. |
| `stateBaselineEnable` | `Core` | :2267 (readint2) | `1` | [Core]:3386 | core/main_scene.cpp (3); render/postfx_finaleffects.cpp (1) | - |
| `texAlphaClassify` | `Effects` | :2264 (readint2) | `1` | [Effects]:3377 | render/treeWind.cpp (2); render/vehiclePipe.cpp (2) | - |
| `transparencyEnable` | `Ped` | :2242 (readint2) | `0` | [Ped]:3369 | render/transparency.cpp (2); core/main_hooks.cpp (1) | - |

### B2. `[SkyGfx]` (fallback section for all remaining keys) (159)

| Key | Section | Parse site | Default | Save site | Consumer | Status / note |
|---|---|---|---|---|---|---|
| `altTimecycEnable` | `SkyGfx` | :2225 | `0` | :3365 | core/weather.cpp (3) | - |
| `ambientNightClamp` | `SkyGfx` | :1978 | `legacyIni ? 0 : 1` | :3321 (new:2629; add:2783) | render/pipeline_ambient.cpp (1) | - |
| `bldEnvReflect` | `SkyGfx` | :1365 | `1` | :3000 (add:2752) | render/buildingPipe.cpp (1) | - |
| `bldSkyReflect` | `SkyGfx` | :1368 | `0.15f` | :3001 (add:2753) | render/buildingPipe.cpp (1) | - |
| `bloomEnable` | `SkyGfx` | :2402 | `0` | :3417 | render/postfx_receipts.cpp (4); render/postfx_wfreceipt.cpp (3) | - |
| `bloomIntensity` | `SkyGfx` | :2408 | `0.8f` | :3420 | render/postfx_fx_post.cpp (1); render/postfx_receipts.cpp (1) | - |
| `bloomQuality` | `SkyGfx` | :2403 | `2` | :3418 | render/postfx_fx_post.cpp (1); render/postfx_receipts.cpp (1) | - |
| `bloomThreshold` | `SkyGfx` | :2406 | `1.0f` | :3419 | render/postfx_fx_post.cpp (1); render/postfx_receipts.cpp (1) | - |
| `buildingPBRWetGGX` | `SkyGfx` | :2333 | `1` | :3396 | none (stored only; no render reference) | dead stored key (no non-menu reference). |
| `caIntensity` | `SkyGfx` | :2421 | `0.0f` | :3426 | render/postfx_colourfilter_switch.cpp (5); render/postfx_fx_post.cpp (3) | - |
| `camRasterRepair` | `SkyGfx` | :2311 | `1` | :3392 | core/main_scene.cpp (2) | - |
| `chromeClearcoat` | `SkyGfx` | :1427 | `0.6f` | :3063 | render/vehicle_env.cpp (8); render/vehiclePipe.cpp (1) | - |
| `chromeEnvBoost` | `SkyGfx` | :1426 | `1.0f` | :3062 | render/vehicle_env.cpp (7); render/vehiclePipe.cpp (1) | - |
| `chromeF0` | `SkyGfx` | :1423 | `0.56f` | :3059 | render/vehicle_env.cpp (6); render/vehiclePipe.cpp (1) | - |
| `chromeGloss` | `SkyGfx` | :1424 | `0.90f` | :3060 | render/vehicle_env.cpp (6); render/vehiclePipe.cpp (1) | - |
| `chromeMetallic` | `SkyGfx` | :1425 | `1.0f` | :3061 | render/vehicle_env.cpp (6); render/vehiclePipe.cpp (1) | - |
| `cloudAlphaFix` | `SkyGfx` | :2329 | `1` | :3327 | core/main_scene.cpp (1) | - |
| `cloudFilterFix` | `SkyGfx` | :2328 | `1` | :3326 | core/main_scene.cpp (1) | - |
| `cloudFogFix` | `SkyGfx` | :2330 | `1` | :3328 | core/main_scene.cpp (1) | - |
| `cloudNoiseFix` | `SkyGfx` | :2327 | `1` | :3325 | core/main_scene.cpp (1) | - |
| `cloudRenderFix` | `SkyGfx` | :1552 | `legacyIni ? 0 : 1` | :3323 (new:2630; add:2784) | core/main_scene.cpp (7); core/main.cpp (1) | - |
| `cloudStage0Fix` | `SkyGfx` | :2331 | `1` | :3329 | core/main_scene.cpp (1) | - |
| `cloudZFix` | `SkyGfx` | :2332 | `1` | :3330 | core/main_scene.cpp (1) | - |
| `colorFilterEnable` | `SkyGfx` | :1789 | `cfEnableDefault` | :3290 | render/postfx_colourfilter_switch.cpp (2); render/postfx_ivgrade_draw.cpp (1) | - |
| `coronaBlendShield` | `SkyGfx` | :2278 | `1` | :3389 | render/corona_draw.cpp (3); render/coronaShield.cpp (2) | - |
| `cutsceneGlareFix` | `SkyGfx` | :2353 | `1` | :3403 (add:2788) | core/main_lights.cpp:76 (MASM offsetof kOffCutsceneGlareFix :44) | - |
| `depthPrepassEnable` | `SkyGfx` | :2031 | `c->depthPrepassEnable` (preset/self seed) | :3127 | render/depthPrepass.cpp (2); render/postfx_depth.cpp (2) | - |
| `diagLevel` | `SkyGfx` | :2263 | `0` | :3376 | render/bld_material.cpp (2); render/postfx_ssao.cpp (2) | - |
| `dofBokehRadius` | `SkyGfx` | :2394 | `4.0f` | :3414 | render/postfx_fx_passes.cpp (2) | - |
| `dofEnable` | `SkyGfx` | :2389 | `0` | :3411 | render/postfx_colourfilter_switch.cpp (2); render/postfx_fx_passes.cpp (1) | - |
| `dofFocusDistance` | `SkyGfx` | :2390 | `20.0f` | :3412 | render/postfx_fx_passes.cpp (2) | - |
| `dofFocusRange` | `SkyGfx` | :2392 | `15.0f` | :3413 | render/postfx_fx_passes.cpp (2) | - |
| `dofMaxBlur` | `SkyGfx` | :2396 | `0.5f` | :3415 | render/postfx_fx_passes.cpp (3) | - |
| `edgeSmooth` | `SkyGfx` | :1374 | `0` | :3002 (add:2754) | render/buildingPipe.cpp (1) | - |
| `edgeSmoothStrength` | `SkyGfx` | :1376 | `1.0f` | :3003 (add:2755) | render/buildingPipe.cpp (1) | - |
| `effectsAlphaBlock` | `SkyGfx` | :2284 | `1` | :3391 | core/main_scene.cpp (1) | - |
| `fixShadowDecalBias` | `SkyGfx` | :1558 | `-1` | :3340 (add:2790) | render/shadows.cpp (2); core/main.cpp (1) | - |
| `fixShadowNearPlane` | `SkyGfx` | :1561 | `-1` | :3341 (add:2791) | render/shadows.cpp (2); core/main.cpp (1) | - |
| `forwardPlusDebug` | `SkyGfx` | :2384 | `0` | :3408 | render/fp_debug.cpp (3); render/postfx_finaleffects.cpp (1) | - |
| `forwardPlusEnable` | `SkyGfx` | :2085 | `legacyIni ? 0 : 1` | :3213 (add:2738) | render/buildingPipe.cpp (1); render/forwardplus.cpp (1) | - |
| `fxaaEnable` | `SkyGfx` | :2417 | `0` | :3424 | render/postfx_finaleffects.cpp (3); render/postfx_fx_post.cpp (1) | - |
| `gamePreset` | `SkyGfx` | :1263 | `-1` (PRESET_CUSTOM) | :3359 | presets.cpp ApplyPreset (called :1266); preset ownership :1251-1267 | load-order key: selects preset row and claims preset-owned columns. |
| `gpuParticlesEnable` | `SkyGfx` | :2356 | `0` | :3404 | render/particles_gpu.cpp (3); render/particles_gpu.h (1) | queue Q11 example: parse :2356-2357, save :3404. |
| `grainEnable` | `SkyGfx` | :1796 | `1` | :3294 | render/postfx_colourfilter_switch.cpp (4); render/postfx.cpp (1) | - |
| `grainIntensity` | `SkyGfx` | :2418 | `0.0f` | :3425 | render/postfx_colourfilter_switch.cpp (3); render/postfx_fx_post.cpp (3) | - |
| `grassInstancing` | `SkyGfx` | :2358 | `0` | :3405 | core/main_grass.cpp (2) | - |
| `gta5Mode` | `SkyGfx` | :1032 | `0` (or 1 when pipeline=GTA5) | :2962 (new:2532; add:2672) | render/gta5_mode.cpp (4) | promotes pipeline to GTA5 or turns GTA5 off (:1032-1038). |
| `interiorAmbientFix` | `SkyGfx` | :2350 | `1` | :3402 (add:2787) | render/buildingPipe.cpp (1); render/pipeline_ambient.cpp (1) | - |
| `legacyCompat` | `SkyGfx` | :972 | not present -> 0 | :3322 | readIniFile gating :972-983 (meta key; menu_sections.cpp:424) | legacy INI parity mode, inferred when legacy markers absent (:972-983). |
| `legacyFaithful` | `SkyGfx` | :2322 | `0` | :3395 (new:2638; add:2699) | entities/chars_contract.cpp (11); render/zstate.cpp (7) | master parity switch; applyLegacyFaithfulOverrides :893-955 rewrites many fields in memory. |
| `mirrorDistortionFix` | `SkyGfx` | :2342 | `0` | :3399 | render/mirrorPass.cpp (8) | - |
| `moonMaskAlpha` | `SkyGfx` | :2257 | `1` | :3374 | core/main_misc.cpp (2); core/main_hooks.cpp (1) | - |
| `noiseDetail` | `SkyGfx` | :2237 | preset-seeded `c->noiseDetail` (then `stochasticTexturing`, then `stochastic`) | :3429 | render/utilitynoise.cpp (1) | canonical noise-detail key; aliases stochasticTexturing/stochastic (:2237-2240); saved :3429. |
| `normalMapEnable` | `SkyGfx` | :1489 | `0` | :3089 (new:2584; add:2697) | rw/normalmap.cpp (2) | actual key behind the documented-but-unparsed `enableNormalMaps`. |
| `pbrAmbientFloor` | `SkyGfx` | :1971 | `0.0f` | :3312 (add:2743) | render/pipeline_ambient.cpp (4) | - |
| `pbrIblAmbientWeight` | `SkyGfx` | :1972 | `0.5f` | :3313 (add:2744) | render/buildingPipe.cpp (1); render/custom_mode.cpp (1) | - |
| `pedAlphaTestEnable` | `SkyGfx` | :2251 | `1` | :3372 | core/main_ped.cpp (3); entities/chars_contract.cpp (1) | - |
| `pedCullMode` | `SkyGfx` | :2248 | `-1` | :3371 | entities/chars_contract.cpp (6); core/main_ped.cpp (1) | - |
| `pedOpaqueContract` | `SkyGfx` | :2245 | `1` | :3370 | core/main_ped.cpp (1); entities/chars_contract.cpp (1) | - |
| `pedTexResync` | `SkyGfx` | :2254 | `1` | :3373 | entities/chars_texture.cpp (4); core/main_ped.cpp (3) | - |
| `pipeChainReflEnable` | `SkyGfx` | :2336 | `0` | :3397 | render/postfx_pipechain_pass.cpp (3); render/postfx_normal.cpp (1) | - |
| `pipelineOverride` | `SkyGfx` | :1018 | `-1` | :2961 | render/postfx_colourfilter_switch.cpp (1) | debug force -1..4; owns pipeline while active (:1018-1021). |
| `pointLightSpriteFix` | `SkyGfx` | :2347 | `1` | :3401 (add:2786) | core/main.cpp (2) | - |
| `postfxDumpDebug` | `SkyGfx` | :1797 | `0` | :3295 (add:2742) | render/postfx_receipts.cpp (8); core/main_scene.cpp (3) | - |
| `profilerEnable` | `SkyGfx` | :2385 | `1` | :3409 | core/diagnostics.cpp (3); render/forwardplus.cpp (1) | - |
| `profilerGpuTimers` | `SkyGfx` | :2386 | `0` | :3410 | core/diagnostics.cpp (1) | - |
| `ps2ModulateGrass` | `SkyGfx` | :1502 | `c->ps2ModulateGlobal` (preset/self seed) | :3009 | core/main_grass.cpp (5); core/main.cpp (1) | - |
| `radiosityAO` | `SkyGfx` | :1794 | `0` | :3292 | render/postfx_radiosity.cpp (3) | - |
| `radiosityAOStrength` | `SkyGfx` | :1795 | `0.5f` | :3293 | render/postfx_radiosity.cpp (1) | - |
| `radiosityEnable` | `SkyGfx` | :1793 | `legacyIni ? 1 : 0` | :3291 | render/postfx_radiosity_body.cpp (2) | - |
| `ragdollEnable` | `SkyGfx` | :1967 | `legacyIni ? 0 : 1` | :3311 (add:2737) | extras/ragdoll_death.cpp:584,1186,1395 (via g_ragdollDeathEnable :1968) | - |
| `reflectionMode` | `SkyGfx` | :1442 | `Full` (map `""`->3) | :3071 | render/vehiclePipe.cpp (vehiclePipe_getReflectionMode/setReflectionMode) | - |
| `reflectionMsaaLevel` | `SkyGfx` | :2339 | `0` | :3398 | render/envmap.cpp (2); render/env_mips.cpp (1) | - |
| `reflectionOverrides` | `SkyGfx` | :1444 | `0x0` | :3074 | render/vehiclePipe.cpp (vehiclePipe_getReflectionOverrideMask) | hidden key: hex override mask for reflection modes. |
| `rwFixesEnable` | `SkyGfx` | :2343 | `1` | :3400 | render/coronaShield.cpp (2); render/spriteFlushShield.cpp (2) | - |
| `shadowContractEnable` | `SkyGfx` | :2314 | `0` | :3393 | render/shadowContract.cpp (7); render/shadows.cpp (2) | - |
| `skidmarkAlphaFix` | `SkyGfx` | :2260 | `1` | :3375 | core/main_scene.cpp (2) | - |
| `spriteFlushShield` | `SkyGfx` | :2281 | `1` | :3390 | render/spriteFlushShield.cpp (4); render/coronaShield.cpp (1) | - |
| `spriteStateShield` | `SkyGfx` | :2275 | `1` | :3388 | render/coronaShield.cpp (1); render/corona_draw.cpp (1) | - |
| `ssaoBlurPasses` | `SkyGfx` | :2024 | `2` | :3124 | render/postfx_temporal.cpp (2); render/postfx_ssao_overhaul.cpp (1) | - |
| `ssaoBlurRadius` | `SkyGfx` | :2029 | `3.0f` | :3125 | render/postfx_ssao_overhaul.cpp (2) | - |
| `ssaoDepthThreshold` | `SkyGfx` | :2030 | `0.01f` | :3126 | render/postfx_ssao_overhaul.cpp (3) | - |
| `ssaoTemporalBlend` | `SkyGfx` | :2023 | `0.1f` | :3123 | render/postfx_ssao_overhaul.cpp (1) | - |
| `ssaoTemporalEnable` | `SkyGfx` | :2022 | `legacyIni ? 0 : 1` | :3122 | render/postfx_temporal.cpp (2); render/postfx_ssao_overhaul.cpp (1) | - |
| `sssAmbientBoost` | `SkyGfx` | :2046 | `1.0f` | :3145 (new:2580; add:2693) | entities/chars_render.cpp (1) | - |
| `sssClothIntensity` | `SkyGfx` | :2078 | `c->sssClothIntensity` (preset/self seed) | :3358 | none (stored only; menu row only) | dead stored key (no non-menu reference). |
| `sssEnable` | `SkyGfx` | :2074 | `legacyIni ? 0 : 1` | :3354 (new:2579; add:2692) | entities/chars_render.cpp (2) | - |
| `sssIntensity` | `SkyGfx` | :2075 | `c->sssIntensity` (preset/self seed) | :3355 | none (stored only; menu row only) | dead stored key (no non-menu reference). |
| `sssSkinIntensity` | `SkyGfx` | :2077 | `c->sssSkinIntensity` (preset/self seed) | :3357 | none (stored only; menu row only) | dead stored key (no non-menu reference). |
| `sssVegIntensity` | `SkyGfx` | :2076 | `c->sssVegIntensity` (preset/self seed) | :3356 | none (stored only; menu row only) | dead stored key (no non-menu reference). |
| `stochastic` | `SkyGfx` | :2239 | fallback for `noiseDetail` only | none | render/utilitynoise.cpp (1) | legacy fallback for `noiseDetail`; parsed-only (not saved by saveConfigTo). |
| `sunCoreIntensity` | `SkyGfx` | :2092 | `0.6f` | :3101 | core/weather_sun.cpp (1) | - |
| `sunCoronaIntensity` | `SkyGfx` | :2091 | `0.4f` | :3100 | core/weather_sun.cpp (1) | - |
| `sunShadowEnable` | `SkyGfx` | :2318 | `0` | :3394 (new:2634; add:2698) | refreshIni :475 -> SunShadow_SetEnabled; render/sunShadow.cpp:167, render/buildingPipe.cpp:4467 | M1 sun shadow map master switch; consumed via refreshIni (:475). |
| `sunShaftsDecay` | `SkyGfx` | :2414 | `1.0f` | :3423 | render/postfx_fx_passes.cpp (2) | - |
| `sunShaftsDensity` | `SkyGfx` | :2411 | `0.84f` | :3422 | render/postfx_fx_passes.cpp (2) | - |
| `sunShaftsEnable` | `SkyGfx` | :2410 | `0` | :3421 | render/postfx_colourfilter_switch.cpp (2); render/postfx_fx_passes.cpp (1) | - |
| `sunStreakIntensity` | `SkyGfx` | :2093 | `0.5f` | :3102 | core/weather_sun.cpp (1) | - |
| `sunStreakSize` | `SkyGfx` | :2094 | `0.6f` | :3103 | core/weather_sun.cpp (1) | - |
| `tonemapAdaptSpeed` | `SkyGfx` | :1446 | `0.12f` | :3077 | render/custom_mode.cpp (1); render/postfx_colourfilter_modern.cpp (1) | - |
| `tonemapAutoExposure` | `SkyGfx` | :1445 | `legacyIni ? 0 : 1` | :3076 | render/custom_mode.cpp (1); render/postfx_colourfilter_modern.cpp (1) | - |
| `tonemapBlackLift` | `SkyGfx` | :1979 | `0.0f` | :3314 (add:2745) | render/postfx_colourfilter_modern.cpp (1) | - |
| `tonemapCurveHighs` | `SkyGfx` | :1454 | `0.0f` | :3082 | render/postfx_colourfilter_modern.cpp (1) | - |
| `tonemapCurveLows` | `SkyGfx` | :1453 | `0.0f` | :3081 | render/postfx_colourfilter_modern.cpp (1) | - |
| `tonemapCurveMid` | `SkyGfx` | :1455 | `0.5f` | :3083 | render/postfx_colourfilter_modern.cpp (1) | - |
| `tonemapKeyStrength` | `SkyGfx` | :1447 | `1.0f` | :3078 | render/postfx_colourfilter_modern.cpp (3); render/custom_mode.cpp (1) | - |
| `tonemapMaxExposure` | `SkyGfx` | :1451 | `1.0f` | :3080 | render/custom_mode.cpp (1); render/postfx_colourfilter_modern.cpp (1) | - |
| `tonemapMinExposure` | `SkyGfx` | :1448 | `0.5f` | :3079 | render/custom_mode.cpp (1); render/postfx_colourfilter_modern.cpp (1) | - |
| `tonemapOperator` | `SkyGfx` | :2399 | `0` | :3416 | render/postfx_colourfilter_modern.cpp (4); render/postfx_ivgrade_draw.cpp (2) | - |
| `treeFx` | `SkyGfx` | :2379 | `0` | :3406 | core/main_hooks.cpp (2); render/pipeline_shaders.cpp (2) | - |
| `treeWind` | `SkyGfx` | :2382 | `0` | :3407 | render/buildingPipe.cpp (3); render/pipeline_shaders.cpp (2) | - |
| `vehAutoChrome` | `SkyGfx` | :1422 | `1` | :3058 | extras/veh_shaders.cpp (1) | - |
| `vehChromeEnvThreshold` | `SkyGfx` | :1419 | `0.0f` | :3057 | render/custom_mode.cpp (1); render/vehicle_env.cpp (1) | - |
| `vehEnvFallback` | `SkyGfx` | :1990 | `1` | :3316 (add:2747) | render/vehicle_env.cpp (1) | - |
| `vehEnvGlint` | `SkyGfx` | :1994 | `0.0f` | :3320 (add:2751) | render/vehicle_env.cpp (1) | - |
| `vehEnvIntensity` | `SkyGfx` | :1414 | `0.4f` | :3056 | render/vehicle_env.cpp (2); render/vehicle_env.h (2) | - |
| `vehEnvMask` | `SkyGfx` | :1992 | `1` | :3318 (add:2749) | render/vehiclePipe.cpp (1); render/vehicle_env.cpp (1) | - |
| `vehEnvStrengthMode` | `SkyGfx` | :1991 | `1` | :3317 (add:2748) | render/vehicle_env.cpp (1) | - |
| `vehPBRLayers` | `SkyGfx` | :1405 | `255` | :3005 | render/vehiclePipe.cpp (6) | - |
| `vehPrelightFallback` | `SkyGfx` | :1983 | `0.15f` | :3315 (add:2746) | render/vehiclePipe.cpp (2) | - |
| `vehWetEnv` | `SkyGfx` | :1993 | `1` | :3319 (add:2750) | render/vehicle_env.cpp (1) | - |
| `velocityBufferEnable` | `SkyGfx` | :1762 | `legacyIni ? 0 : 1` | :3210 (add:2739) | render/postfx_temporal.cpp (5); render/postfx_smaa_pass.cpp (3) | - |
| `waterBodyClassify` | `SkyGfx` | :2362 | `1` | :3283 | render/waterPipe.cpp (1); render/water_upload.cpp (1) | - |
| `waterCaustics` | `SkyGfx` | :2364 | `1` | :3285 | render/water_shared.h (1) | - |
| `waterDeepB` | `SkyGfx` | :2126 | `0.08f` | :3239 (new:2613; add:2772) | render/water_upload.cpp (1) | - |
| `waterDeepG` | `SkyGfx` | :2125 | `0.03f` | :3238 (new:2612; add:2771) | render/water_upload.cpp (1) | - |
| `waterDeepR` | `SkyGfx` | :2124 | `0.01f` | :3237 (new:2611; add:2770) | render/water_upload.cpp (1) | - |
| `waterFoamSoftness` | `SkyGfx` | :2120 | `0.2f` | :3233 (new:2607; add:2766) | render/water_upload.cpp (1) | - |
| `waterFoamThreshold` | `SkyGfx` | :2119 | `0.6f` | :3232 (new:2606; add:2765) | render/water_upload.cpp (1) | - |
| `waterFresnelPower` | `SkyGfx` | :2115 | `5.0f` | :3228 (new:2602; add:2761) | render/water_upload.cpp (1) | - |
| `waterFresnelSplit` | `SkyGfx` | :2163 | `1` | :3259 (new:2626; add:2782) | render/waterPipe.cpp (global g_waterFresnelSplit) | - |
| `waterNormalStrength` | `SkyGfx` | :2114 | `1.0f` | :3227 (new:2601; add:2760) | render/water_upload.cpp (1) | - |
| `waterOverrides` | `SkyGfx` | :2182 | `0x0` (empty mask) | :3279 | render/waterPipe.cpp ApplyWaterOverrides (hidden; mask bits consumed with profile) | hidden key: `<hex mask>[:<v>,<v>,...]`; mask/value list round-trip. |
| `waterParallaxEnable` | `SkyGfx` | :2112 | `legacyIni ? 0 : 1` | :3225 (new:2599; add:2758) | core/main_scene.cpp (2); render/waterPipe.cpp (1) | - |
| `waterParallaxScale` | `SkyGfx` | :2113 | `1.0f` | :3226 (new:2600; add:2759) | render/water_upload.cpp (1) | - |
| `waterQuality` | `SkyGfx` | :2145 | `3` | :3251 (new:2624; add:2781) | render/waterPipe.cpp (1) | - |
| `waterReflectionFarClip` | `SkyGfx` | :2127 | `1000.0f` | :3240 (new:2614; add:2773) | none (stored only; menu row only; menu comment :1107) | dead stored key (no non-menu reference; menu comment :1107). |
| `waterReflectionMix` | `SkyGfx` | :2360 | `0.7f` | :3281 | render/water_upload.cpp (1) | - |
| `waterReflectionStrength` | `SkyGfx` | :2132 | `0.55f` | :3245 (new:2619; add:2778) | render/water_upload.cpp (4) | - |
| `waterRefractionValid` | `SkyGfx` | :2363 | `1` | :3284 | render/water_upload.cpp (2) | - |
| `waterShallowB` | `SkyGfx` | :2123 | `0.55f` | :3236 (new:2610; add:2769) | render/water_upload.cpp (1) | - |
| `waterShallowG` | `SkyGfx` | :2122 | `0.45f` | :3235 (new:2609; add:2768) | render/water_upload.cpp (1) | - |
| `waterShallowR` | `SkyGfx` | :2121 | `0.13f` | :3234 (new:2608; add:2767) | render/water_upload.cpp (1) | - |
| `waterShoreFade` | `SkyGfx` | :2130 | `2.0f` | :3243 (new:2617; add:2776) | render/water_upload.cpp (1) | - |
| `waterShoreFoam` | `SkyGfx` | :2361 | `1` | :3282 | render/water_upload.cpp (4) | - |
| `waterSpecularIntensity` | `SkyGfx` | :2117 | `1.0f` | :3230 (new:2604; add:2763) | render/water_upload.cpp (4) | - |
| `waterSpecularPower` | `SkyGfx` | :2116 | `512.0f` | :3229 (new:2603; add:2762) | render/water_upload.cpp (1) | - |
| `waterSss` | `SkyGfx` | :2365 | `1` | :3286 | render/water_upload.cpp (2) | - |
| `waterStyle` | `SkyGfx` | :2144 | `Xbox` (map `""`->0) | :3250 (new:2622; add:2780) | render/waterPipe.cpp (1) | only appears in prose (INI Configuration.md:305), no key-table row. |
| `waterTileScale` | `SkyGfx` | :2129 | `1.0f` | :3242 (new:2616; add:2775) | render/water_upload.cpp (1) | - |
| `waterTranslucency` | `SkyGfx` | :2131 | `1.0f` | :3244 (new:2618; add:2777) | render/water_upload.cpp (1) | - |
| `waterUnderwaterFog` | `SkyGfx` | :2118 | `1.0f` | :3231 (new:2605; add:2764) | none (stored only; menu row only) | dead stored key (no non-menu reference). |
| `waterUseTimecycle` | `SkyGfx` | :2133 | `1` | :3246 (new:2620; add:2779) | render/water_upload.cpp (2) | - |
| `waterVolume` | `SkyGfx` | :2366 | `1` | :3287 | render/water_upload.cpp (2) | - |
| `waterWaveHeight` | `SkyGfx` | :2151 | `0.0f` | :3254 | render/water_upload.cpp (1) | - |
| `waterWaveLength` | `SkyGfx` | :2157 | `34.0f` | :3257 | render/water_upload.cpp (1) | - |
| `waterWaveRate` | `SkyGfx` | :2158 | `1.0f` | :3258 | render/water_upload.cpp (1) | - |
| `waterWaveScale` | `SkyGfx` | :2152 | `1.0f` | :3255 | render/water_upload.cpp (1) | - |
| `waterWaveSpeed` | `SkyGfx` | :2153 | `1.0f` | :3256 | render/water_upload.cpp (1) | - |

## C. Legacy / migration / retired aliases (separate list)

| Key | Section | Parse site | Behaviour | Save site | Consumer |
|---|---|---|---|---|---|
| ivMode | `[SkyGfx]` | :1821 (`get`, string) | If `ivGradeEnable` present, `ivMode` ignored with `[IVMigrate]` receipt (:1825-1826); else value 0/1 copied to `ivGradeEnable` (:1828-1832), preset-owned path skips both (:1815-1818). | none (save writes `ivGradeEnable` :3167) | -> `c->ivGradeEnable`; `postfx_ivgrade_draw.cpp` |
| ivBuilding | `[GTAIV]` (fallback `[SkyGfx]`) | :1866 (`readint2`, `-1`) | `1` -> `buildingPipe=GTAIV` (:1872-1879); `0` demotes `GTAIV` -> `PS2` (:1880-1888); normalised to `-1` in memory (:1941). | `[GTAIV]:3181` (writes `-1`); ADD `:2725` guarded on `[GTAIV]` only | -> `c->buildingPipe` (no direct consumer) |
| ivVehicle | `[GTAIV]` (fallback `[SkyGfx]`) | :1867 (`readint2`, `-1`) | `1` -> `vehiclePipe=GTAIV` (:1889-1897); `0` demotes -> `PS2` (:1898-1906); normalised `-1` (:1942). | `[GTAIV]:3182` (writes `-1`); ADD `:2727` guarded | -> `c->vehiclePipe` |
| ivColorFilter | `[GTAIV]` (fallback `[SkyGfx]`) | :1868 (`readint2`, `-1`) | `1` -> `colorFilter=GTAIV` (:1907-1915); `0` demotes -> `PC` (:1916-1918); normalised `-1` (:1943). | `[GTAIV]:3183` (writes `-1`); ADD `:2729` guarded | -> `c->colorFilter` |
| ivTone | `[GTAIV]` (fallback `[SkyGfx]`) | :1869 (`readint2`, `-1`) | `0`/`1` copied to `ivGradeEnable` (:1919-1924); normalised `-1` (:1944). | `[GTAIV]:3185` (writes `-1`); ADD `:2732` guarded | -> `c->ivGradeEnable` |
| ivWater | `[GTAIV]` (fallback `[SkyGfx]`) | :1947 (`readint2`, `-1`) | Stored dead key, clamped `[-1..1]` via `clampIvSub`; `[IVDeadKey] key=ivWater` (:1952). | `[GTAIV]:3184`; ADD `:2730` unconditional | none (dead) |
| ivShadows | `[GTAIV]` (fallback `[SkyGfx]`) | :1948 (`readint2`, `-1`) | Stored dead key; `[IVDeadKey]` (:1953). | `[GTAIV]:3186`; ADD `:2733` unconditional | none (dead) |
| ivPeds | `[GTAIV]` (fallback `[SkyGfx]`) | :1949 (`readint2`, `-1`) | Stored dead key; `[IVDeadKey]` (:1954). | `[GTAIV]:3187`; ADD `:2734` unconditional | none (dead) |
| ivWeather | `[GTAIV]` (fallback `[SkyGfx]`) | :1950 (`readint2`, `-1`) | Stored dead key; `[IVDeadKey]` (:1955). | `[GTAIV]:3188`; ADD `:2735` unconditional | none (dead) |
| stochastic | `[SkyGfx]` | :2239 (`get`, string) | Read only as last-resort fallback for `noiseDetail` (after `noiseDetail`, `stochasticTexturing`). | none (read-only; comment :3432-3434) | `c->noiseDetail` |
| stochasticTexturing | `[SkyGfx]` | :1353 (`readint`, default `c->stochastic`) + :2238 fallback | Parsed to `c->stochastic`; alias of `noiseDetail`; save writes both `stochasticTexturing` (:2997) and `noiseDetail` (:3429). | :2997 (and `noiseDetail` :3429) | `c->stochastic`/`c->noiseDetail` |
| tagsBuildingPipe | `[SkyGfx]` | :1696 (`get`, StrAssoc) | Deprecated; parsed and saved; follows `buildingPipe` when absent or preset-owned (:1691-1698). | :2982 | presets.cpp:149 (`PresetDivergentField`); core/main.cpp:369 (X macro); no direct render reference |
| ps2ModulateVehicle | `[SkyGfx]` | none (only commented `:2546`) | Deprecated/not parsed; doc says use `dualPassVehicle`. | none | none |
| ps2grassFiles | `[SkyGfx]` | none (read commented `:1506`) | Removed; never used. | none | none |
| normalBufferOffset | `[SkyGfx]` | none (read commented `:1769`) | Retired; comment says key accepted but ignored; Config field retained. | none (save commented :3218) | none |
| normalBufferScale | `[SkyGfx]` | none (read commented `:1770`) | Retired; comment says key accepted but ignored. | none (save commented :3219) | none |
| sssPostProcessThreshold | `[SkyGfx]` | none (read commented `:2042`) | Retired; Config field retained, slider only. | none (save commented :3144) | none |
| enableNormalMaps | `[SkyGfx]` | none | Not parsed; only whitelisted in `kExternalKeys` (:2492). Actual parsed key: `normalMapEnable` (:1489). | none | none |

## D. Method and coverage checks

- Documented keys extracted from all markdown table rows of `docs/INI Configuration.md` whose first
  cell is a backticked key: 153 unique keys (the `ivSaturation`/`ivCurves` row appears twice; the two
  composite `[GTAIV] ...` cleanup rows are not key rows and are not counted).
- Parsed keys extracted from active (non-comment) `cfg.get` / `readint` / `readfloat` / `readint2` /
  `readfloat2` / `parseShadowToggle` calls in `readIniFile()`: 326 unique key names. Variable-key loops
  (`kProfileKeys`, `kExternalKeys`, `skipPresetOwned`) add no new key names beyond the explicit reads
  (`waterTileScale`/`waterFresnelPower`/`waterSpecularPower`/`waterSpecularIntensity`/`waterFoamThreshold`
  are read explicitly at `:2115-2129`; `debugOverlay`/`forwardPlusFallback` are external readers).
- Defaults are the literal/expression at the read site. `c->field` means preset- or self-seeded; the
  fresh-INI template (`:2524-2658`) can write a different explicit value, which then overrides the
  preset on every later load. Where that differs from the doc default it is named in the audit note.
- Consumers are non-menu, non-preset source references (`src/**/*.cpp/.h`, excluding `skygfx.h`,
  `menu_*`, `debugmenu_ui.*`, `presets*`). `main_config.cpp` references count only outside `readIniFile()`
  and `saveConfigTo()` (i.e. `resetValues()`, `refreshIni()`, `derivePipelineFromPipes()`, clamps). A zero
  count is reported as `none` and classified as dead/inert/hidden/indirect; no row is left unknown.
- Save sites: `saveConfigTo()` `cfg.set` lines (`:2910-3454`). For keys also written by the fresh-INI
  template or `ADD_IF_MISSING`, those line numbers follow in parentheses. `saveConfigTo` sets 325 unique
  key names; the only parsed key without a save site is `ivMode` (documented alias) and `stochastic`
  (undocumented fallback alias).

Fix type: docs | Duration: 06:16-06:34 UTC | Files: docs/reports/ini-key-audit.md
