# INI Audit 4 — `[SkyGfx]` part 3 (skygfx.ini lines 231–340)

Source: `E:/games/gtasa_skygfx_plus/skygfx.ini` lines 231–340 (110 keys, end of file).
Consumer scan: `src/core/main.cpp` config read block (`readIniFile`), plus `debugmenu_ui.cpp` / `waterPipe.cpp` / `postfx.cpp` where the owning subsystem consumes the value.
Note on defaults: this INI has `pipeline = PBR`, `qualityPreset = 3` (ULTRA), `legacyCompat = 0` → `legacyIni = false` (`main.cpp:3626-3636`), so the ULTRA preset (`main.cpp:3842-3901`) seeds `c->*` **before** the per-key reads. "Code default" is the literal/sentinel in the `readint/readfloat` call (or the preset-seeded `c->*` value when the default is `c->field`).
`main.cpp` below = `src/core/main.cpp`.

## Table

| key | ini value | consumer file:line | code default | verdict | reasoning |
|---|---|---|---|---|---|
| skinWrapFactor | 0.400000 | main.cpp:4440 | c->skinWrapFactor (ULTRA=0.4, main.cpp:3861) | OK | equals preset default |
| smaaEnable | 1 | main.cpp:4280 | c->smaaEnable (ULTRA=1, main.cpp:3846) | OK | matches preset |
| spriteFlushShield | 1 | main.cpp:4666 | 1 (clamp 0..1) | OK | matches default |
| spriteStateShield | 1 | main.cpp:4660 | 1 (clamp 0..1) | OK | matches default |
| ssaoBlurPasses | 2 | main.cpp:4415 | 2 (clamp 0..3) | OK | matches default |
| ssaoBlurRadius | 3.000000 | main.cpp:4420 | 3.0f | OK | matches default |
| ssaoDepthThreshold | 0.010000 | main.cpp:4421 | 0.01f | OK | matches default |
| ssaoEnable | 0 | main.cpp:4264 | c->ssaoEnable (ULTRA=1, main.cpp:3847) | SUSPICIOUS | 0 pins SSAO off although qualityPreset=3 enables it — the exact freeze class documented at main.cpp:4927 |
| ssaoKernelSize | 16 | main.cpp:4267 | c->ssaoKernelSize (ULTRA=16, main.cpp:3850); clamp 1..64 | OK | matches preset |
| ssaoPower | 2.000000 | main.cpp:4266 | c->ssaoPower (ULTRA=2.0); clamp [0.5..4] main.cpp:450 | OK | matches preset |
| ssaoRadius | 1.000000 | main.cpp:4265 | c->ssaoRadius (ULTRA=1.0) | OK | matches preset |
| ssaoSampleCount | 16 | main.cpp:4268 | c->ssaoSampleCount (ULTRA=16); clamp 1..64 | OK | matches preset |
| ssaoTemporalBlend | 0.100000 | main.cpp:4414 | 0.1f | OK | matches default |
| ssaoTemporalEnable | 0 | main.cpp:4413 | legacy?0:1 = 1 | OK | explicit off; moot while ssaoEnable=0 |
| sssAmbientBoost | 1.000000 | main.cpp:4437 | 1.0f | OK | matches default |
| sssClothIntensity | 0.524000 | main.cpp:4469 | c->sssClothIntensity (0) | OK | plausible tuning |
| sssEnable | 0 | main.cpp:4465 | legacy?0:1 = 1 | OK | explicit off, consistent with sssPostProcessEnable=0 |
| sssIntensity | 0.373000 | main.cpp:4466 | c->sssIntensity (0) | OK | plausible tuning; inert while sssEnable=0 |
| sssPostProcessEnable | 0 | main.cpp:4456 | c->sssPostProcessEnable (ULTRA=1, main.cpp:3857) | OK | explicit off |
| sssPostProcessRadius | 3.000000 | main.cpp:4426 | c->sssPostProcessRadius (ULTRA=3.0) | OK | matches preset |
| sssPostProcessStrength | 0.200000 | main.cpp:4425 | c->sssPostProcessStrength (ULTRA=0.2) | OK | matches preset |
| sssSkinIntensity | 0.548000 | main.cpp:4468 | c->sssSkinIntensity (0) | OK | plausible tuning |
| sssVegIntensity | 0.440000 | main.cpp:4467 | c->sssVegIntensity (0) | OK | plausible tuning |
| stateBaselineEnable | 0 | main.cpp:4654 (readint2 [Core], SkyGfx fallback) | 1 (clamp 0..1) | OK | explicit off: disables the render-state baseline guard |
| stencilShadows | 1 | main.cpp:4130 (parseShadowToggle) | -1 (game default) | OK | explicit force-on; also feeds shadowVehicle compat (main.cpp:4836) |
| stochasticTexturing | 1 | main.cpp:3969 (aliased into noiseDetail at main.cpp:4625) | c->stochastic (ULTRA=1) | OK | matches preset; note it is read twice (legacy alias) |
| sunCoreIntensity | 0.386000 | main.cpp:4482 | 0.6f | OK | plausible tuning |
| sunCoronaIntensity | 0.289000 | main.cpp:4481 | 0.4f | OK | plausible tuning |
| sunGlare | 0 | main.cpp:4084 | -1 → doglare 0, iCanHasSunGlare=false | OK | explicit off |
| sunShaftsDecay | 0.970000 | main.cpp:4789 | 1.0f (clamp 0..1) | OK | near default |
| sunShaftsDensity | 0.840000 | main.cpp:4786 | 0.84f (clamp 0..1) | OK | matches default |
| sunShaftsEnable | 0 | main.cpp:4785 | 0 | OK | matches default |
| sunStreakIntensity | 0.373000 | main.cpp:4483 | 0.5f | OK | plausible tuning |
| sunStreakSize | 0.386000 | main.cpp:4484 | 0.6f | OK | plausible tuning |
| tagsBuildingPipe | PBR | main.cpp:4227 (buildingPipeMap) | c->buildingPipe = BUILDING_PBR under pipeline=PBR | OK | keyword matches the resolved building pipe |
| texAlphaClassify | 1 | main.cpp:4651 (readint2 [Effects], SkyGfx fallback) | 1 (clamp 0..1) | OK | matches default |
| tonemapAdaptSpeed | 0.618000 | main.cpp:4040 | 0.12f; clamp [0.01..1] main.cpp:428 | OK | ~5x default but in range (faster eye adaptation) |
| tonemapAutoExposure | 0 | main.cpp:4039 | legacy?0:1 = 1 | OK | explicit off (fixed exposure) |
| tonemapBlackLift | 0.002000 | main.cpp:4370 | 0.0f | OK | near default |
| tonemapCurveHighs | -0.186000 | main.cpp:4048 | 0.0f; clamp [-1..1] | OK | in range |
| tonemapCurveLows | 0.029000 | main.cpp:4047 | 0.0f; clamp [-1..1] | OK | near default |
| tonemapCurveMid | 0.277000 | main.cpp:4049 | 0.5f; clamp [0..1] | OK | in range |
| tonemapKeyStrength | 1.000000 | main.cpp:4041 | 1.0f; clamp [0..1] | OK | matches default |
| tonemapMaxExposure | 0.269000 | main.cpp:4045 | 1.0f; clamp [-0.5..1] | OK | in range and > min |
| tonemapMinExposure | 0.054000 | main.cpp:4042 | 0.5f; clamp [-0.5..0.5] | OK | in range and < max |
| tonemapOperator | 2 | main.cpp:4774 | 0; clamp 0..5 | OK | valid operator id |
| trailsIntensity | 38 | main.cpp:4210 | 38 | OK | matches default |
| trailsLimit | 80 | main.cpp:4209 | 80 | OK | matches default |
| trailsResolution | 1 | main.cpp:4211 | 1 (menu 1..4) | OK | matches default |
| transparencyEnable | 0 | main.cpp:4629 (readint2 [Ped], SkyGfx fallback) | 0 (clamp 0..1) | OK | matches default |
| transparentLockon | 0 | main.cpp:4137 | 0 | OK | matches default |
| treeFx | 0 | main.cpp:4754 (applied via TreeAlpha_SetProfile, main.cpp:6251) | 0; clamp 0..3 | OK | matches default |
| treeWind | 0 | main.cpp:4757 (hook gate main.cpp:6448) | 0 | OK | matches default |
| usePCTimecyc | 0 | main.cpp:4187 | 0 | OK (inert) | postfx.cpp:6499 ORs it with `pipeline == PIPELINE_PBR`, so the key cannot change behaviour under PBR |
| vcsTrails | 0 | main.cpp:4208 | 0 | OK | matches default |
| vegetationAmbientBoost | 1.300000 | main.cpp:4452 | c->vegetationAmbientBoost (ULTRA=1.3) | OK | matches preset |
| vegetationEnhanceEnable | 0 | main.cpp:4459 | legacy?0:c->vegetationEnhanceEnable (ULTRA=1) | OK | explicit off |
| vegetationSSSStrength | 0.200000 | main.cpp:4451 | c->vegetationSSSStrength (ULTRA=0.2) | OK | matches preset |
| vehAutoChrome | 1 | main.cpp:4018 | 1 (clampChromeParams pins non-0/1 to 1) | OK | matches default |
| vehChromeEnvThreshold | 1.807000 | main.cpp:4015 | 0.0f; floor clamp ≥0 only (main.cpp:485), menu 0..10 | OK | legal tuning value that enables the auto-chrome threshold path (vehicle_env.cpp:778) |
| vehEnvFallback | 0 | main.cpp:4381 | 1 | OK | explicit legacy rollback (0 = legacy Modern behaviour) |
| vehEnvGlint | 0.380000 | main.cpp:4385 | 0.0f; clamp [0..1] | OK | in range |
| vehEnvIntensity | 0.400000 | main.cpp:4010 | legacy?0.4:1.0 = 1.0 → clamped to 0.4 by clampEnvSliderRanges (main.cpp:371-375) | WRONG-DEFAULT | declared default 1.0 is unreachable: every load clamps it to 0.4 (menu reset default is 0.4, debugmenu_ui.cpp:4088); value itself is at the ceiling |
| vehEnvMask | 0 | main.cpp:4383 | 1 | OK | explicit legacy rollback |
| vehEnvStrengthMode | 0 | main.cpp:4382 | 1 | OK | explicit legacy rollback |
| vehPBRLayers | 255 | main.cpp:4009 | 255 | OK | all eight PBR layers on |
| vehPrelightFallback | 0.000000 | main.cpp:4374 (VS c28.x in main_vehiclePBR) | 0.15f; clamp [0..1] main.cpp:4375-4376 | SUSPICIOUS | 0 restores the documented black-silhouette bug (comment main.cpp:4371-4373 says 0 = legacy bug) |
| vehWetEnv | 1 | main.cpp:4384 | 1 | OK | matches default |
| vehiclePipe | Modern | main.cpp:3955 (vehiclePipeMap) | CAR_MODERN under pipeline=PBR (main.cpp:3704) | OK | consistent with the PBR pipeline |
| velocityBufferEnable | 1 | main.cpp:4290 | legacy?0:1 = 1 | OK | matches non-legacy default |
| waterBodyClassify | 1 | main.cpp:4737 → waterPipe.cpp:2346 | 1 (clamp 0..1) | OK | matches default |
| waterCaustics | 1 | main.cpp:4739 → waterPipe.cpp:816 | 1 (clamp 0..1) | OK | matches default |
| waterDeepB | 0.080000 | main.cpp:4513 → waterPipe.cpp:1887 | 0.08f | OK | matches default |
| waterDeepG | 0.030000 | main.cpp:4512 → waterPipe.cpp:1886 | 0.03f | OK | matches default |
| waterDeepR | 0.010000 | main.cpp:4511 → waterPipe.cpp:1885 | 0.01f | OK | matches default |
| waterFoamSoftness | 0.399000 | main.cpp:4507 → waterPipe.cpp:1945 | 0.2f (menu 0..1) | OK | in range |
| waterFoamThreshold | 0.500000 | main.cpp:4506 → waterPipe.cpp:1944 | 0.6f (menu 0..1) | OK | in range |
| waterFresnelPower | 3.831000 | main.cpp:4502 → waterPipe.cpp:1951 | 5.0f (menu 0..12) | OK | in range |
| waterFresnelSplit | 1 | main.cpp:4550 | 1 (clamp 0..1) | OK | matches default |
| waterNormalStrength | 1.566000 | main.cpp:4501 → waterPipe.cpp:1950 | 1.0f (menu 0..4) | OK | in range |
| waterOverrides | 0x0 | main.cpp:4569 (readhex) | mask 0 (no overrides) | OK | empty override mask; no field pinned |
| waterParallaxEnable | 1 | main.cpp:4499 → waterPipe.cpp:2215 | legacy?0:1 = 1 | OK | matches non-legacy default |
| waterParallaxScale | 3.940000 | main.cpp:4500 → waterPipe.cpp:2001 | 1.0f (menu 0..4) | OK | near max but in range |
| waterQuality | 3 | main.cpp:4532 → waterPipe.cpp:2224 | 3 (clamp 0..3) | OK | Ultra cost tier |
| waterReflectionFarClip | 1000.000000 | main.cpp:4514 | 1000.0f | DEAD | parsed into c->waterReflectionFarClip but no render/menu consumer remains; the menu row was deleted as dead (debugmenu_ui.cpp:3520) |
| waterReflectionMix | 0.319000 | main.cpp:4735 → waterPipe.cpp:2041 | 0.7f (presets reset writes 0.0f, presets.cpp:314) | OK | in range; parser/menu default 0.7 vs preset reset 0.0 is an inconsistency to note |
| waterReflectionStrength | 1.000000 | main.cpp:4519 → waterPipe.cpp:1908-1926 | 0.55f (menu 0..1) | OK | at range max (full reflectivity cap); style multipliers satf() |
| waterRefractionValid | 1 | main.cpp:4738 → waterPipe.cpp:2055 | 1 (clamp 0..1) | OK | matches default |
| waterShallowB | 0.550000 | main.cpp:4510 → waterPipe.cpp:1884 | 0.55f | OK | matches default |
| waterShallowG | 0.450000 | main.cpp:4509 → waterPipe.cpp:1883 | 0.45f | OK | matches default |
| waterShallowR | 0.335000 | main.cpp:4508 → waterPipe.cpp:1882 | 0.13f | OK | plausible warm-shift tuning |
| waterShoreFade | 2.000000 | main.cpp:4517 → waterPipe.cpp:1959 | 2.0f (menu 0..20) | OK | matches default |
| waterShoreFoam | 1 | main.cpp:4736 → waterPipe.cpp:1944/1959 | 1 (clamp 0..1) | OK | matches default |
| waterSpecularIntensity | 0.892000 | main.cpp:4504 → waterPipe.cpp:1907 | 1.0f | OK | plausible tuning |
| waterSpecularPower | 124.252998 | main.cpp:4503 → waterPipe.cpp:1906 | 512.0f (menu 1..1024) | OK | in range; lower = broader highlight |
| waterSss | 1 | main.cpp:4740 → waterPipe.cpp:2070 | 1 (clamp 0..1) | OK | matches default |
| waterStyle | V | main.cpp:4531 (waterStyleMap) → waterPipe.cpp:76 | 0 (Xbox) | OK | valid keyword → 2 (GTA V) |
| waterTileScale | 3.431000 | main.cpp:4516 → waterPipe.cpp:1950 | 1.0f (menu 0.1..8) | OK | in range |
| waterTranslucency | 1.446000 | main.cpp:4518 → waterPipe.cpp:1961 | 1.0f (menu 0..2) | OK | in range |
| waterUnderwaterFog | 1.000000 | main.cpp:4505 | 1.0f | DEAD | only menu rows read it (debugmenu_ui.cpp:3455, 3483); no render path consumes c->waterUnderwaterFog |
| waterUseTimecycle | 0 | main.cpp:4520 → waterPipe.cpp:1546/1856 | 1 | OK | explicit: uses the custom shallow/deep colours instead of SA's timecycle |
| waterVolume | 1 | main.cpp:4741 → waterPipe.cpp:2071 | 1 (clamp 0..1) | OK | matches default |
| waterWaveHeight | 0.000000 | main.cpp:4538 → waterPipe.cpp:1782 | 0.0f | OK | matches default (flat water plane) |
| waterWaveLength | 34.000000 | main.cpp:4544 → waterPipe.cpp:1785 | 34.0f | OK | matches default |
| waterWaveRate | 1.000000 | main.cpp:4545 → waterPipe.cpp:1786 | 1.0f | OK | matches default |
| waterWaveScale | 1.000000 | main.cpp:4539 → waterPipe.cpp:1783 | 1.0f | OK | matches default |
| waterWaveSpeed | 1.000000 | main.cpp:4540 → waterPipe.cpp:1784 | 1.0f | OK | matches default |
| zwriteThreshold | 128 | main.cpp:4231 → main.cpp:238 | 128 (clamp 0..255) | OK | matches default |
| zwriteThresholdGrass | 128 | main.cpp:4235 → main.cpp:816/831 | 128 (clamp 0..255) | OK | matches default |
| zwriteThresholdPed | 128 | main.cpp:4239 → main.cpp:1182 / chars_render.cpp:671 | 128 (clamp 0..255) | OK | matches default |

## Top 3

### 1. `ssaoEnable = 0` (SUSPICIOUS)
Path: `qualityPreset = 3` is read at `main.cpp:3743`; `case 3:` at `main.cpp:3847` sets `c->ssaoEnable = 1`; then `main.cpp:4264` overwrites it with the INI value:
```cpp
c->ssaoEnable = readint(cfg.get("SkyGfx", "ssaoEnable", ""), c->ssaoEnable);
```
Result: the ULTRA preset is silently overridden by a stale `0`, SSAO never runs, and the same footgun is already documented at `main.cpp:4927` ("writing 0 froze SSAO off on every later launch") which is why the fresh-INI writer deliberately omits the key. All SSAO keys that follow (`ssaoRadius/Power/KernelSize/SampleCount/Temporal*`) become inert.

### 2. `vehPrelightFallback = 0.000000` (SUSPICIOUS)
Path: `main.cpp:4374` reads it with default `0.15f`, `main.cpp:4375-4376` clamp it to `[0..1]` (0 passes), and it is uploaded as VS `c28.x` for `main_vehiclePBR`. The parser's own comment (`main.cpp:4371-4373`) states the legacy value 0 "is exactly the black-silhouette bug" because SA vehicle geometry is never prelit. The INI is therefore asking for the known-bad legacy behaviour.

### 3. `vehEnvIntensity = 0.400000` (WRONG-DEFAULT)
Path: `main.cpp:4010` declares the non-legacy default as `1.0f` (`legacyIni ? 0.4f : 1.0f`), but `main.cpp:4014` calls `clampEnvSliderRanges`, which at `main.cpp:371-375` pins the value to `[0..0.4]`. With this INI (`legacyCompat = 0`) an absent key would load 1.0 and be immediately clamped to 0.4 with a log line; the menu reset default is also 0.4 (`debugmenu_ui.cpp:4088`). The declared default is unreachable, so the init value is a lie (same class as the `tonemapMaxExposure` HIGH-1 note at `main.cpp:4043`).

## Notes
- Key count: 110.
- Verdicts: OK 105, SUSPICIOUS 2, DEAD 2, WRONG-DEFAULT 1.
- The two DEAD keys (`waterReflectionFarClip`, `waterUnderwaterFog`) are parsed, round-tripped and menu-editable but consumed by nothing; they are harmless but misleading.
- `usePCTimecyc` is technically live yet inert under this INI because `postfx.cpp:6499` ORs it with `pipeline == PIPELINE_PBR`.
- `stochasticTexturing` is read twice (once into `c->stochastic` at `main.cpp:3969`, once as the legacy `noiseDetail` alias at `main.cpp:4625`); both end up with 1.
