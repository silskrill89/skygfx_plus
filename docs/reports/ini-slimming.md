# INI slimming — fix-key purge (lane report)

**Verdict**: 364 machine-scanned INI rows classified → **84 keys purged** (31 FIX/BISECT, 38 DEAD, 7 DEPRECATED, 8 cloud-family → clouds lane), **280 keys kept** (QOL + FEATURE). Every bake was pinned to the **live INI value ⇒ zero behavior change** for the shipped config. Code purge applied in 4 free files (validated `cl /Zs` exit 0); shared dirty files (`main_config.cpp` read/save hunks adjacent to foreign lanes, `skygfx.h`, `presets_vanilla.cpp`, `shadows.cpp`, menu files) carry exact deferred patches in §6/§7.

- Requested by: user @304@ ("we dont need the fix keys in ini … only fixes that should be enableable are qol or feature restores, everything else properly cleaned up in code, optimized and light as possible")
- Report: `docs/reports/ini-slimming.md` (this file) · machine base: `docs/ini_map.md` (363 documented rows; scanner read 364 incl. `betaRestoreEnable` in two sections)
- Date: 2026-12-31 · Lane constraints honored: no E:\games writes, no build/taskkill, logs read-only, no menu/buildingPipe/tree*/vehicle/cloud-render edits, docs untouched except this report.

---

## 0. Method

1. Re-verified `docs/ini_map.md` (363 keys, consumers/default/verdict) against the working tree.
2. Ran a word-boundary consumer scan over `src/` **excluding the parse/save layer** (`main_config.cpp`), the **menu layer** (`menu_*.cpp`, `debugmenu_ui.cpp`) and **presets** → per-key render/init consumers (`C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\ini_consumer_scan.out`).
3. Ran a menu-reference scan over every purge-candidate **field** → proved **all 65 purge-candidate fields are referenced by menu files** ⇒ Config-field removal is gated on the joint menu-lane commit (§7); fields stay as transitional shims this release (the clouds-lane pattern, `docs/reports/cloud-system.md` §Fix-node removal).
4. Cross-checked dead-key verdicts against `docs/reports/spec-match-audit.md` I6 (the 38 inert-field catalog), `docs/reports/deep-audit-legacy-toggles.md` (fix family + DEAD-KEY list) and `docs/Implemented Features.md` (skin/hair/veg "keys inert").
5. Verified `applyLegacyFaithfulOverrides()` and `ApplyVanillaBaseline()`/`ApplyPreset()` order vs every pin site (§10).
6. Edited only **free, clean** files (git-checked before each batch); every foreign-hunk region was skipped → §6.

## 1. Parser behavior on unknown keys (verified — `main_config.cpp`)

- `TrackingIni::get` records every key name read (`readKeys`, `main_config.cpp:922-930`); the **unknown-key report** at the end of `readIniFile` (`:2945+`) logs `[Config] unknown INI key [sec] key = val` (max 10 + count) for identifier-shaped keys present in the file that were never read. **Log-only — never fatal, never rejects the file.**
- Keys consumed outside `readIniFile` are seeded via `kExternalKeys[]` (`:2953`).
- **Therefore "parseable-and-ignored" = keep a tracked read whose value is discarded/pinned.** This release: purged keys keep a tracked read (or join `kExternalKeys`) so old INIs stay silent; the orchestrator deletes the lines from the live INI (§9) and `saveConfigTo`/`ADD_IF_MISSING`/fresh-INI writers no longer re-add them (applied; §5).
- `saveConfigTo` merges (`DirtyIni` + `load_file`) → deleting keys from the live INI is preserved; purged keys are simply not rewritten.

## 2. Classification rules

| Cat | Meaning | Action |
|---|---|---|
| **Q** QOL | user-facing quality-of-life: hotkeys, presets, menu/save behavior, look selectors with a legitimate OFF (vanilla look), UI skin, units | **KEEP** |
| **F** FEATURE | real features + feature restores: pipelines, ACES/tonemap, fog/god-rays, water, shadows-as-system, SSAO/postfx, race/world, reflections, env, peds, enhancement sliders that are live | **KEEP** |
| **X** FIX/BISECT | per-bug levers: render-state hygiene guards, `*Fix` artifact repairs, init-time patch switches, debug/diagnostic switches, A/B forces, receipt/debug views | **PURGE** (bake live value) |
| **D** DEAD | 0 consumers outside parse/save/menu (spec-match I6 catalog + re-verified) | **PURGE** |
| **V** DEPRECATED | superseded (altTimecyc, `[GTAIV]` migration aliases, `ivMode`, `tagsBuildingPipe`) | **PURGE** (migration behavior kept one release) |
| **C** CLOUDS | cloud family — owned by the clouds deep-cleanup lane (`docs/reports/cloud-system.md`); cross-ref only | its report |

**Borderline policy (user carve-out "QOL or feature restores stay enableable")**:
- `pointLightSpriteFix`, `interiorAmbientFix`, `cutsceneGlareFix` — labeled "PC quality-of-life fixes (PARITY-5)" in code **and written by `ApplyVanillaBaseline(qol)`** → purging would break the Vanilla/Vanilla+QoL presets ⇒ **KEPT (Q)**.
- `grassFixPlacement`, `grassBackfaceCull`, `grassAddAmbient`, `coronaZtest` — preset-coupled (`presets_vanilla.cpp:80-90`) / asm-pinned field (`fixGrassPlacement` @ pinned offset 8) ⇒ **KEPT (Q)**.
- `sunGlare`, `transparentLockon`, `lightningIlluminatesWorld`, `usePCTimecyc` — legit ON/OFF look toggles ⇒ **KEPT (F/Q)**.
- `fixShadows`/`disableGamma` reads sit inside a foreign hunk → consumer/pin deferred (§6 D1/D2), classified X.
- `ssaoDebugView` (new, SSAO lane) and `cloudsEnable/cloudStyle/cloudBlend` (new, clouds lane) are other lanes' fresh keys → noted, not purged.

## 3. Full classification table (364 rows)

Legend: Q/F kept · X/D/V purged · C clouds lane. "disp" = disposition (see §4 for detail).

### [Core] (2)
| key | cat | disp |
|---|---|---|
| defaultCbShaderHygiene | X | pin 1 (applied) |
| stateBaselineEnable | X | pin 1 (applied) |

### [Effects] (8) — section leaves the INI entirely
| key | cat | disp |
|---|---|---|
| effectsEnable | D | accept-ignore read kept, not written (applied) |
| emberFxEnable | D | same |
| fireFxEnable | D | same |
| fireFxHalfRes | D | same |
| fireFxMaxPuffs | D | same |
| fireFxTier | D | same |
| smokeFxEnable | D | same |
| texAlphaClassify | X | pin 1 (applied; consumers in tree*/building/vehicle → branch removal deferred §6 D10) |

### [General] (1)
| key | cat | disp |
|---|---|---|
| NoiseQuality | Q | kept (utility-noise texture size, `g_noiseQuality`) |

### [GTAIV] (8) — section leaves the INI entirely
| key | cat | disp |
|---|---|---|
| ivBuilding | V | load-time migration KEPT one release; read tracked, no longer written (applied) |
| ivVehicle | V | same |
| ivColorFilter | V | same |
| ivTone | V | same (maps to `ivGradeEnable`) |
| ivWater | D | accept-ignore read kept (receipts keep firing), not written (applied) |
| ivShadows | D | same |
| ivPeds | D | same |
| ivWeather | D | same |

### [Ped] (4)
| key | cat | disp |
|---|---|---|
| ambientClampEnable | F | kept |
| ambientFloor | F | kept |
| ambientMult | F | kept |
| transparencyEnable | F | kept |

### [Race] (13 → 11 kept)
| key | cat | disp |
|---|---|---|
| raceEnable | F | kept |
| raceUnlockMode | F | kept |
| raceHudEnable | F | kept |
| raceRouteLineEnable | F | kept |
| raceUnits | Q | kept (HUD unit preference) |
| raceDifficulty | F | kept |
| raceOpponentsEnable | F | kept |
| raceRubberbandEnable | F | kept |
| raceRubberbandStrength | F | kept |
| raceDataDir | F | kept |
| raceProgress | D | accept-ignore read kept, pin 0, not written (applied) — progress lives in `progress.dat` |
| raceGateDebug | X | pin 0 (applied) |

### [Shadows] (12 → 8 kept)
| key | cat | disp |
|---|---|---|
| shadowMode | F | kept |
| shadowFilterQuality | D | accept-ignore read kept, not written (applied) |
| shadowDarkness | F | kept |
| shadowBlendMode | D | same |
| shadowDecalPass | D | same |
| shadowStencilVolumes | F | kept |
| shadowPed | F | kept |
| shadowVehicle | F | kept |
| shadowStatic | D | accept-ignore read kept, not written (applied) |
| shadowBiasModel | F | kept (shadow-bias-model) |
| shadowBiasLift | F | kept |
| shadowBiasSlope | F | kept |

### [SkyGfx] (316 rows incl. cross-section dups)
| key | cat | disp |
|---|---|---|
| altTimecycEnable | V | pin 0 + read kept (applied; atmosphere-unification consumer removed — their deferred main_config patch landed here) |
| ambientClampEnable | F | kept (fallback of [Ped]) |
| ambientFloor | F | kept |
| ambientMult | F | kept |
| ambientNightClamp | F | kept |
| anisoLevel | Q | kept |
| bldEnvReflect | F | kept |
| bldSkyReflect | F | kept |
| bldSplatTerrainOnly | F | kept (default-off lever) |
| bldTacOpaqueAlphaGuard | X | pin 1 pre-LF (applied; buildingPipe consumer → §6 D10) |
| bloomEnable | F | kept |
| bloomIntensity | F | kept |
| bloomQuality | F | kept |
| bloomThreshold | F | kept |
| blurBottom | Q | kept (`offBottom` colour-filter crop) |
| blurLeft | Q | kept |
| blurRight | Q | kept |
| blurTop | Q | kept |
| buildingPBRWetGGX | D | save/fresh removed (applied); read in foreign hunk → §6 D3 (field inert) |
| buildingPipe | F | kept |
| caIntensity | F | kept |
| camRasterRepair | X | pin 1 (applied; main_scene consumer → §6 D7) |
| CbOffset | Q | kept (YCbCr, `resetValues` → `CPostEffects::m_cbOffset`) |
| CbScale | Q | kept |
| chromeClearcoat | F | kept (vehicle slider) |
| chromeEnvBoost | F | kept |
| chromeF0 | F | kept |
| chromeGloss | F | kept |
| chromeMetallic | F | kept |
| cloudAlphaFix | C | clouds lane (accepted-and-ignored there) |
| cloudFilterFix | C | clouds lane |
| cloudFogFix | C | clouds lane |
| cloudNoiseFix | C | clouds lane |
| cloudRenderFix | C | clouds lane |
| cloudStage0Fix | C | clouds lane |
| cloudZFix | C | clouds lane |
| colorFilter | F | kept |
| colorFilterEnable | F | kept |
| coronaBlendShield | X | pin 1 pre-LF (applied; coronaShield consumer → §6 D8) |
| coronaZtest | Q | kept (preset-coupled `qol?1:-1`) |
| CrOffset | Q | kept |
| CrScale | Q | kept |
| customSkinning | Q | kept (UI-look toggle) |
| cutsceneGlareFix | Q | kept (PARITY-5, preset-coupled) |
| debugOverlay | X | menu-layer read (`debugmenu_ui.cpp:1610`) → §7 proposal only |
| defaultCbShaderHygiene | X | pin 1 (applied; main_ped/chars gates → §6 D12) |
| depthPrepassEnable | F | kept |
| detailMapIntensity | F | kept |
| detailMaps | F | kept |
| diagLevel | X | pin 1 (applied; live value = throttled receipts) |
| disableClouds | C | clouds lane cross-ref |
| disableGamma | X | consumer branch removed (applied, `main_hooks.cpp`); read pin → §6 D2 |
| dofBokehRadius | F | kept |
| dofEnable | F | kept |
| dofFocusDistance | F | kept |
| dofFocusRange | F | kept |
| dofMaxBlur | F | kept |
| doRadiosity | F | kept |
| dualPass | F | kept |
| dualPassBuilding | F | kept |
| dualPassDefault | F | kept |
| dualPassGrass | F | kept |
| dualPassPed | F | kept |
| dualPassVehicle | F | kept |
| ededWindEnable | F | kept |
| edgeSmooth | F | kept (`edgeSmoothEnable`, building edge normals) |
| edgeSmoothStrength | F | kept |
| effectsAlphaBlock | X | pin 1 pre-LF (applied; main_scene → §6 D7) |
| envFresnel | F | kept |
| envMapFarClipMult | F | kept |
| envMapSize | F | kept |
| envMapUseLODs | D | accept-ignore read kept, not written (applied; inert since envmap rework) |
| envPower | F | kept |
| envShininessMult | F | kept |
| envSpecularityMult | F | kept |
| explicitBuildingPipe | X | pin −1 (applied; buildingPipe branches see −1 → dead; §6 D10) |
| fixPcCarLight | X | pin false + consumer block removed (applied) |
| fixShadowDecalBias | X | pin −1 (applied; shadows.cpp consumer → §6 D6) |
| fixShadowNearPlane | X | pin −1 (applied; §6 D6) |
| fixShadows | X | **deferred** (read inside foreign hunk1; §6 D1) |
| forceWindShader | X | pin false + `extendedplg.cpp` branch removed (applied) |
| forwardPlusDebug | X | pin 0 (applied; `fp_debug` gate stays = the bake) |
| forwardPlusEnable | F | kept |
| forwardPlusFallback | Q | kept (external read, `forwardplus.cpp`) |
| fxaaEnable | F | kept |
| gamePreset | Q | kept (`ApplyPreset` at load, `main_config.cpp:1550`) |
| godRaysDecay | F | kept |
| godRaysDensity | F | kept |
| godRaysEnable | F | kept |
| godRaysExposure | F | kept |
| godRaysNumSamples | F | kept |
| godRaysWeight | F | kept |
| gpuParticlesEnable | F | kept (wake-foam module, stub but gated) |
| grainEnable | F | kept |
| grainFilter | F | kept |
| grainIntensity | F | kept |
| grassAddAmbient | Q | kept (preset-coupled) |
| grassBackfaceCull | Q | kept (field `backfaceCull`, preset-coupled) |
| grassFixPlacement | Q | kept (field `fixGrassPlacement`, asm-pinned offset 8, preset-coupled) |
| grassInstancing | D | pin 0 + `main_grass.cpp` log-gate removed (applied) |
| gta5Mode | F | kept (pipeline family) |
| hairAnisotropicPower | D | accept-ignore read kept, not written (applied) |
| hairAnisotropicStrength | D | same |
| hairEnhanceEnable | D | same |
| hairSSSStrength | D | same |
| heightFogB | F | kept |
| heightFogDensity | F | kept |
| heightFogEnable | F | kept |
| heightFogG | F | kept |
| heightFogHeightFalloff | F | kept |
| heightFogR | F | kept |
| heightFogStartHeight | F | kept |
| heightFogTimecycleScale | F | kept |
| infraredVision | F | kept |
| interiorAmbientFix | Q | kept (PARITY-5, preset-coupled) |
| ivBloomIntensity | F | kept |
| ivCurves | D | accept-ignore read kept, not written (applied) |
| ivDesaturation | F | kept |
| ivExposure | F | kept |
| ivGamma | F | kept |
| ivGradeEnable | F | kept |
| ivGradeMask | F | kept |
| ivMode | V | migration read KEPT one release (legacy alias → `ivGradeEnable`); not written |
| ivSaturation | D | accept-ignore read kept, not written (applied) |
| ivVignetteContrast | F | kept |
| ivVignetteIntensity | F | kept |
| ivVignetteRadius | F | kept |
| keyReload | Q | kept (hotkey → `c->keys[1]`) |
| keySwitch | Q | kept (hotkey → `c->keys[0]`) |
| leedsShininessMult | F | kept |
| legacyCompat | Q | kept (legacy-INI auto-detect → `legacyIni`) |
| legacyFaithful | Q | kept (host gate; 382 consumers) |
| lightningIlluminatesWorld | F | kept |
| lumaOffset | Q | kept (YCbCr) |
| lumaScale | Q | kept |
| mirrorDistortionFix | X | pin 1 (applied; `mirrorPass.cpp` gates → §6 D11 optional) |
| moonMaskAlpha | X | pin 1 (applied; main_misc/main_hooks/main_scene gates → §6 D7) |
| motionBlurCameraAware | F | kept |
| motionBlurEnable | F | kept |
| motionBlurRadial | F | kept |
| motionBlurSpeedFactor | F | kept |
| motionBlurStrength | F | kept |
| neoBloodDrops | F | kept |
| neoShininessMult | F | kept |
| neoSpecularityMult | F | kept |
| neoWaterDrops | F | kept |
| nightVision | F | kept |
| noiseDetail | F | kept |
| normalBufferEnable | F | kept |
| normalMapEnable | F | kept |
| normalMapIntensity | D | accept-ignore read kept, not written (applied) |
| normalMapPlayerOnly | D | same |
| pbrAmbientFloor | F | kept |
| pbrIblAmbientWeight | F | kept |
| pedAlphaTestEnable | X | pin 1 pre-LF (applied) |
| pedCullMode | Q | kept (−1 = game cull selector) |
| pedOpaqueContract | X | pin 1 pre-LF (applied) |
| pedShadows | Q | kept (−1 selector) |
| pedTexResync | X | pin 1 pre-LF (applied) |
| pipeChainEnable | F | kept |
| pipeChainIntensity | F | kept |
| pipeChainReflEnable | F | kept |
| pipeline | F | kept (the master selector) |
| pipelineOverride | X | pin −1 (applied; debug A/B force) |
| pointLightSpriteFix | Q | kept (PARITY-5, preset-coupled; LF deliberately does not zero it) |
| postfxDumpDebug | X | pin 0 (applied; not written) |
| privateHooks | X | pin false + `main_hooks.cpp` block removed (applied) |
| profilerEnable | X | pin 0 (applied; not written) |
| profilerGpuTimers | X | pin 0 (applied; not written) |
| ps2Modulate | F | kept |
| ps2ModulateBuilding | F | kept |
| ps2ModulateGrass | F | kept |
| qualityPreset | Q | kept (LOW..ULTRA) |
| radiosity | F | kept |
| radiosityAO | F | kept |
| radiosityAOStrength | F | kept |
| radiosityEnable | F | kept |
| radiosityFilterPasses | F | kept |
| radiosityIntensity | F | kept |
| radiosityRenderPasses | F | kept |
| ragdollEnable | D | INI-only orphan → `kExternalKeys` entry added (applied); delete from INI |
| reflectionMode | F | kept |
| reflectionMsaaLevel | F | kept |
| reflectionOverrides | F | kept |
| rgb1Mult | F | kept |
| rgb2Mult | F | kept |
| rwFixesEnable | X | pin 1 (applied; coronaShield/spriteFlush consumers → §6 D8/D9) |
| shadowContractEnable | X | pin 0 (applied; experiment, shipped OFF) |
| skidmarkAlphaFix | X | pin 1 (applied; main_scene → §6 D7) |
| skinEnhanceEnable | F | kept (live gate in `chars_render.cpp`) |
| skinSpecularPower | D | accept-ignore read kept, not written (applied) |
| skinSpecularStrength | D | same |
| skinSSSStrength | F | kept (`chars_render.cpp`, 6 hits) |
| skinWrapFactor | D | same as skinSpecular* |
| smaaEnable | F | kept |
| spriteFlushShield | X | pin 1 (applied; consumer file went dirty mid-lane → §6 D9) |
| spriteStateShield | X | pin 1 pre-LF (applied) |
| ssaoBlurPasses | F | kept |
| ssaoBlurRadius | F | kept |
| ssaoDepthThreshold | F | kept |
| ssaoEnable | F | kept |
| ssaoKernelSize | D | accept-ignore read kept, not written (applied; SSAO uses Power/Radius/SampleCount) |
| ssaoPower | F | kept |
| ssaoRadius | F | kept |
| ssaoSampleCount | F | kept |
| ssaoTemporalBlend | F | kept |
| ssaoTemporalEnable | F | kept |
| sssAmbientBoost | F | kept |
| sssClothIntensity | D | accept-ignore read kept, not written (applied) |
| sssEnable | F | kept (master gate, `chars_drawSSSBlur`) |
| sssIntensity | D | same |
| sssPostProcessEnable | F | kept |
| sssPostProcessRadius | F | kept |
| sssPostProcessStrength | F | kept |
| sssSkinIntensity | D | accept-ignore (applied) |
| sssVegIntensity | D | same |
| stencilShadows | Q | kept (−1 selector) |
| stochasticTexturing | F | kept (field `c->stochastic`, texdb) |
| sunCoreIntensity | F | kept |
| sunCoronaIntensity | F | kept |
| sunGlare | F | kept (capability −1/0/1, hook install) |
| sunShadowEnable | F | kept (live: `SunShadow_SetEnabled`, `main_config.cpp:738`) |
| sunShaftsDecay | F | kept |
| sunShaftsDensity | F | kept |
| sunShaftsEnable | F | kept |
| sunStreakIntensity | F | kept |
| sunStreakSize | F | kept |
| tagsBuildingPipe | V | save/fresh removed (applied); load read kept → field follows `buildingPipe`; menu row labeled "(deprecated)" → §7 |
| texAlphaClassify | X | (see [Effects]) |
| textureDetile | F | kept (inline consumer `skygfx.h:1189`) |
| textureDetileStrength | F | kept |
| tonemapAdaptSpeed | F | kept (ACES/tonemap family) |
| tonemapAutoExposure | F | kept |
| tonemapBlackLift | F | kept |
| tonemapCurveHighs | F | kept |
| tonemapCurveLows | F | kept |
| tonemapCurveMid | F | kept |
| tonemapKeyStrength | F | kept |
| tonemapMaxExposure | F | kept |
| tonemapMinExposure | F | kept |
| tonemapOperator | F | kept (0..6 filmic/ACES/AgX/GT7…) |
| trailsIntensity | F | kept |
| trailsLimit | F | kept |
| trailsResolution | F | kept |
| transparencyEnable | F | kept (see [Ped]) |
| transparentLockon | Q | kept (PC QoL, default-off) |
| treeAlphaMipBoost | F | kept |
| treeFx | F | kept |
| treeWind | F | kept |
| ui_preset | Q | kept (`uiPreset`, `radar_hooks.cpp`) |
| ui_radar_compass | Q | kept (`uiRadarCompass`) |
| ui_radar_overlay | Q | kept (`uiRadarOverlay`) |
| ui_radar_square | Q | kept (`uiRadarSquare`) |
| usePCTimecyc | F | kept (timecyc style; LF forces 1) |
| vcsTrails | F | kept |
| vegetationAmbientBoost | D | accept-ignore read kept, not written (applied) |
| vegetationEnhanceEnable | D | same |
| vegetationSSSStrength | D | same |
| vehAutoChrome | F | kept (vehicle slider; vehicle lane owns files) |
| vehChromeEnvThreshold | F | kept |
| vehEnvFallback | F | kept |
| vehEnvGlint | F | kept |
| vehEnvIntensity | F | kept |
| vehEnvMask | F | kept |
| vehEnvStrengthMode | F | kept |
| vehiclePipe | F | kept |
| vehPBRLayers | F | kept |
| vehPrelightFallback | F | kept |
| vehWetEnv | F | kept |
| velocityBufferEnable | F | kept |
| waterBodyClassify | F | kept |
| waterCaustics | F | kept |
| waterDeepB/G/R | F | kept ×3 |
| waterFoamSoftness | F | kept |
| waterFoamThreshold | F | kept |
| waterFresnelPower | F | kept |
| waterFresnelSplit | F | kept |
| waterNormalStrength | F | kept |
| waterOverrides | F | kept |
| waterParallaxEnable | F | kept |
| waterParallaxScale | F | kept |
| waterQuality | F | kept |
| waterReflectionFarClip | D | accept-ignore read kept, not written (applied) |
| waterReflectionMix | F | kept |
| waterReflectionStrength | F | kept |
| waterRefractionValid | F | kept |
| waterShallowB/G/R | F | kept ×3 |
| waterShoreFade | F | kept |
| waterShoreFoam | F | kept |
| waterSpecularIntensity | F | kept |
| waterSpecularPower | F | kept |
| waterSss | F | kept |
| waterStyle | F | kept |
| waterTileScale | F | kept |
| waterTranslucency | F | kept |
| waterUnderwaterFog | F | kept (live: `water_upload.cpp`; deep-audit "dead" verdict stale) |
| waterUseTimecycle | F | kept |
| waterVolume | F | kept |
| waterWaveHeight/Length/Rate/Scale/Speed | F | kept ×5 |
| YCbCrCorrection | Q | kept (field `bYCbCrFilter` → `resetValues` → `CPostEffects::m_bYCbCrFilter`) |
| zwriteThreshold | F | kept |
| zwriteThresholdGrass | F | kept |
| zwriteThresholdPed | F | kept |

### [World] (4)
| key | cat | disp |
|---|---|---|
| betaRestoreEnable | F | kept |
| worldAssetPackEnable | F | kept |
| worldDataDir | F | kept |
| worldZoneEnable | F | kept |

### Parsed-idiom / external keys (not in the 364; kept)
`stochastic` (legacy `noiseDetail` alias), `uiPreset` (alias of `ui_preset`), `DrawSort` (`buildingPipe.cpp` direct reader), `enableNormalMaps` (`normalmap.cpp`), `forwardPlusFallback` (`forwardplus.cpp`) — all live, `kExternalKeys`-seeded where needed.

### New keys from parallel lanes (not purged; cross-ref)
`cloudsEnable`, `cloudStyle`, `cloudBlend` (clouds lane, FEATURE) · `ssaoIntensity`, `ssaoBias`, `ssaoLightGate`, `ssaoFadeStart`, `ssaoFadeEnd`, `ssaoDebugView` (SSAO lane — `ssaoDebugView` is a debug view but it is their fresh surface; flagged, not touched) · `vehicleStyle`, `vehGlassOpacity`… (vehicle lane, parse deferred in their report).

## 4. Purge list with disposition

| Disposition | Count | Meaning |
|---|---|---|
| **accept-ignore (applied)** | 38 DEAD | tracked read kept, value discarded/pinned; **save + ADD_IF_MISSING + fresh-INI writer lines removed**; key leaves the INI |
| **pin-bake (applied)** | 26 X | tracked read kept, field/global pinned to live value (read site = before `applyLegacyFaithfulOverrides` ⇒ LF still wins); save/ADD removed; consumer branches removed where the file was free |
| **branch-removed (applied)** | 6 | `fixPcCarLight`, `disableGamma`, `privateHooks` blocks (`main_hooks.cpp`), `forceWindShader` (`extendedplg.cpp`), `grassInstancing` gate (`main_grass.cpp`), plus the pins above |
| **deferred (§6)** | 7 | `fixShadows`/`disableGamma` reads + `buildingPBRWetGGX` read (foreign hunks in `main_config.cpp`); consumer-only removals in dirty/forbidden files (`shadows.cpp`, `main_scene.cpp`, `coronaShield.cpp`, `spriteFlushShield.cpp`, `treeWind/bld_variants/texalpha`, `vehiclePipe/buildingPipe`) |
| **menu proposal (§7)** | all X/D/V with rows | menu row + `kKeyDefaults` + `MENUSETTINGS` removal — menu lane owns `menu_*.cpp`/`debugmenu_ui.cpp` |
| **field removal → joint menu commit (§7)** | 65 fields | every purge-candidate field is menu-referenced; fields stay as pinned shims this release (clouds-lane pattern) |
| **clouds lane** | 8 | `cloudRenderFix` + 6 sub-fixes + `disableClouds` — already accepted-and-ignored in their uncommitted work; cross-ref `docs/reports/cloud-system.md` |

Pinned values (all = live INI values ⇒ zero behavior change): hygiene/ped/shield/moon/skid/texAlpha/camRaster/rwFixes/mirrorDistortion/bldTac/stateBaseline/defaultCb = **1**; diagLevel = **1**; forwardPlusDebug/postfxDumpDebug/profiler×2/raceGateDebug/grassInstancing/shadowContract = **0**; pipelineOverride/explicitBuildingPipe/fixShadowDecalBias/fixShadowNearPlane = **−1**; privateHooks/forceWindShader/fixPcCarLight = **false**; altTimecycEnable = **0**; raceProgress = discarded.

## 5. Applied code changes (this lane, validated)

| File | Change |
|---|---|
| `src/core/main_config.cpp` | 40+ edits: pin blocks for hygiene/ped/diag/debug/init keys; accept-ignore discard loops for `[Effects]`, skin/hair/veg, `[Shadows]` dead knobs, `ivSaturation/ivCurves`, `[GTAIV]` dead 4, `normalMap*`, `envMapUseLODs`, `waterReflectionFarClip`, `ssaoKernelSize`, `raceProgress`; `kExternalKeys` += `ragdollEnable` + 3 retired keys; ~55 `cfg.set` save lines removed; ~20 fresh-INI + `ADD_IF_MISSING` writer lines removed. Foreign hunks (clouds/SSAO) verified intact after every batch (15 hits for `cloudsEnable\|cloudStyle\|ssaoIntensity\|ssaoLightGate`). |
| `src/core/main_hooks.cpp` | removed `fixPcCarLight` patch block (22 lines), `disableGamma` hook line, `privateHooks` block (25 lines). |
| `src/core/main_grass.cpp` | removed `grassInstancing` log-only gate. |
| `src/rw/extendedplg.cpp` | removed `forceWindShader` WIND branch (baked DEFAULT = live). |

Validation: `cl /Zs` (VS2022 x86, vcxproj include set) → **RESULT_FAIL=0** on all four files (only pre-existing C4005/C4530 warnings).

## 6. Deferred patches (exact old/new — shared or forbidden files)

**D1 — `main_config.cpp` `fixShadows` read (inside foreign hunk `@@ -1842,10 +1842,19 @@`):**
```diff
 	fixShadows = readint(cfg.get("SkyGfx", "fixShadows", ""), 0);
+	fixShadows = 0;	// purged fix key baked OFF (shipped default, INI slimming)
```
**D2 — `main_config.cpp` `disableGamma` read (same foreign hunk):**
```diff
 	disableGamma = readint(cfg.get("SkyGfx", "disableGamma", ""), 0);
+	disableGamma = false;	// purged fix key baked OFF (INI slimming)
```
**D3 — `main_config.cpp` `buildingPBRWetGGX` read (inside foreign hunk `@@ -2674,12 +2697,41 @@`):**
```diff
-	c->buildingPBRWetGGX = readint(cfg.get("SkyGfx", "buildingPBRWetGGX", ""), 1);	// building pipe only
-	c->buildingPBRWetGGX = clampInt(c->buildingPBRWetGGX, 0, 1);
+	// buildingPBRWetGGX — purged dead key (0 render consumers, INI slimming):
+	// read-to-track only, value discarded; field stays for the menu row.
+	cfg.get("SkyGfx", "buildingPBRWetGGX", "");
```
**D4 — `src/skygfx.h` field removals (file dirty: clouds/vehicle/SSAO hunks; AND all 65 fields menu-referenced):** remove the Config fields **only in the joint menu-lane commit** that removes the rows — one commit, both sides (clouds-lane pattern). Field list: §4 "65 fields" = every X/D/V field above except the globals (`fixShadows`, `disableGamma`, `fixPcCarLight`, `privateHooks`, `forceWindShader`, `fixShadowDecalBias/NearPlane`, `explicitBuildingPipe_tmp` — those live in `main.cpp`/`main_internal.h`) and except the 4 `[GTAIV]` migration fields while the migration read still normalises them.

**D5 — `src/core/presets_vanilla.cpp` (dirty: atmosphere hunks at :155-163, :215-224; my lines are outside):** dead-key writes to remove (cosmetic — fields are inert/pinned, preset values already align with the bakes):
```diff
-	c->tagsBuildingPipe = 0;
 	...
-	c->envMapUseLODs = 0;
 	...
-	c->normalMapIntensity = 1.0f;
-	c->normalMapPlayerOnly = 1;
 	...
-	c->hairEnhanceEnable = 0;
-	c->vegetationEnhanceEnable = 0;
 	...
-	c->forwardPlusDebug = 0;      // (pin 0 — may keep)
-	c->pipelineOverride = -1;     // (pin -1 — may keep)
-	c->postfxDumpDebug = 0;       // (pin 0 — may keep)
 	...
-	c->grassInstancing = 0;       // (pin 0 — may keep)
 	...
-	c->buildingPBRWetGGX = 0;
```
(Only the four "may keep" lines are genuinely optional; the first block is dead-weight removal.)

**D6 — `src/render/shadows.cpp` (dirty, foreign hunks):** simplify `shadowDecalMode/shadowNearMode` (now constant) and drop the `fixShadows` legacy-fix gates:
```diff
-	const int shadowDecalMode = fixShadowDecalBias < 0 ? (fixShadows ? 1 : 0) : fixShadowDecalBias;
-	const int shadowNearMode  = fixShadowNearPlane  < 0 ? (fixShadows ? 1 : 0) : fixShadowNearPlane;
+	const int shadowDecalMode = 0;	// fixShadows/fixShadow* purged, baked OFF (INI slimming)
+	const int shadowNearMode  = 0;
```
plus the `if(fixShadows)` install block in `Shadows_InstallLegacyFixes` (live value 0 → dead code).

**D7 — `src/core/main_scene.cpp` (dirty):** gates for `stateBaselineEnable`(3), `camRasterRepair`(4), `effectsAlphaBlock`(2), `skidmarkAlphaFix`(3), `moonMaskAlpha`(3) → remove `if(config->…)` (field pinned 1; live 1 → zero change).

**D8 — `src/render/coronaShield.cpp` / `corona_draw.cpp` / `corona_window.cpp` (dirty):** `rwFixesEnable` install gates + `coronaBlendShield`/`spriteStateShield` per-draw forces → unconditional (pinned 1).

**D9 — `src/render/spriteFlushShield.cpp` (went dirty mid-lane):** `rwFixesEnable` install gate → unconditional.

**D10 — building/tree consumers (lane-forbidden):** `buildingPipe.cpp` (`bldTacOpaqueAlphaGuard`, `texAlphaClassify`, `explicitBuildingPipe` dead branches), `treeWind.cpp`/`bld_variants.cpp`/`texalpha.cpp` (`texAlphaClassify`) → building/tree owner removes; fields pinned meanwhile.

**D11 — `src/render/mirrorPass.cpp` (clean, optional):** `mirrorDistortionFix` gates → unconditional (pin already bakes 1).

**D12 — `src/core/main_ped.cpp:707` + `src/entities/chars_render.cpp` (clean, optional):** `defaultCbShaderHygiene` gates → unconditional (pin already bakes 1).

**D13 — `src/render/vehiclePipe.cpp` / `vehicle_*` (vehicle lane):** `texAlphaClassify`, `postfxDumpDebug`, `diagLevel`, `heightFogEnable`-adjacent diagnostics reads — pin keeps behavior; vehicle lane removes gates at its leisure.

## 7. Menu-lane proposals (menu owns `menu_*.cpp` + `debugmenu_ui.cpp`; exact rows)

Remove rows + `kKeyDefaults` entries + `MENUSETTINGS` `X(...)` entries for **every purged key**. High-signal locations (from the menu-reference scan):

- `menu_core.cpp` `kKeyDefaults[]`: `effectsEnable/fireFx*/smokeFx/emberFx` (:177-179), `shadowFilterQuality/shadowBlendMode/shadowDecalPass/shadowStatic` (:173-175), `sssIntensity/sssVeg/sssSkin/sssCloth` (:88-89), `skinWrapFactor/skinSpecular*` (:92-93), `hairAnisotropic*/hairEnhance` (:191-192), `vegetation*` (:193-194), `ivBuilding/ivVehicle/ivColorFilter/ivTone/ivWater/ivShadows/ivPeds/ivWeather` (:77-82), `envMapUseLODs` (:94), `grassInstancing` (:125), `buildingPBRWetGGX` (:127), `ssaoKernelSize` (:42), `raceProgress/raceGateDebug` (:200-201), `fixShadowDecalBias/fixShadowNearPlane` (:167), `privateHooks/forceWindShader` (:413-414), `forwardPlusDebug` (:142), `profilerEnable/profilerGpuTimers` (:143), `diagLevel/debugOverlay` (:161), `altTimecycEnable` (:135), `tagsBuildingPipe`, `postfxDumpDebug`, `pipelineOverride`, `explicitBuildingPipe`, `disableGamma/fixPcCarLight/fixShadows` (:415-416).
- `menu_settings.cpp`: `[Effects]` rows (:229-245), `[Shadows]` dead rows (:444/:477/:485/:496), SSS/skin rows (:988-1002), `waterReflectionFarClip` (:1106), `grassInstancing` (:1163-1169), `tagsBuildingPipe` (:1221), `envMapUseLODs` (:1325), `profiler*` (:1354-1359), `privateHooks/forceWindShader/explicitBuildingPipe` (:1380-1389), `fixShadow*` (:456-464), `fixShadows` (:410-458), `pipelineOverride` (:159), `raceProgress/raceGateDebug` (:1604), `ivSaturation/ivCurves` [dead] rows (:920-951), `[GTAIV]` dead rows (:967-982), `normalMap*` (:584-592), `ssaoKernelSize` (:636), `diagLevel/debugOverlay/postfxDumpDebug` (:604-626), `altTimecycEnable` (:565), `buildingPBRWetGGX` (:261), `mirrorDistortionFix` (:1058) — **note: `mirrorDistortionFix`/`fixShadows`/PARITY-5 rows are QOL-vs-X borderline; keep PARITY-5 rows.**
- `menu_sections.cpp`: hair/veg blocks (:547-573), `waterReflectionFarClip` (:541), `raceProgress` RK_STATIC (:603), `raceGateDebug` (:600), `sunShadowEnable` KEPT, writers: drop `WritePrivateProfileString` for `diagLevel`, `privateHooks`, `forceWindShader`, `explicitBuildingPipe` (:1301-1305, :1294-1300) — **keep `keySwitch/keyReload` writers** (:1289-1292).
- `debugmenu_ui.cpp`: `MENUSETTINGS` `X()` entries (:74-163) for every purged field; rows `envMapUseLODs` (:240, already commented), `ssaoKernelSize` (:322), `grassInstancing`, `profiler*` (:467-475).
- `menu_rows.cpp`/`menu_native.cpp`: purge-key rows (key-string driven) — grep the key name.

Field removal (skygfx.h) must land **in the same commit** as these rows.

## 8. Slimmed INI — final spec (what `skygfx.ini` should contain after cleanup)

Values for keys already present stay **exactly as the user's live INI has them** (the orchestrator only deletes lines — §9). "default" = code default when the key is absent (from `docs/ini_map.md`). Sections after cleanup: **[SkyGfx] (≈255), [Ped] (4), [Shadows] (8), [Race] (11), [World] (4), [General] (1)** — `[Core]`, `[Effects]`, `[GTAIV]` are gone. Plus the new lanes' keys: `cloudsEnable/cloudStyle/cloudBlend` (clouds), `ssaoIntensity/ssaoBias/ssaoLightGate/ssaoFadeStart/ssaoFadeEnd` (+`ssaoDebugView`, SSAO lane), future `vehicleStyle/veh*` (vehicle lane).

### [SkyGfx] — QOL (kept)
`pipeline`-family presets & switches: `qualityPreset` (3), `gamePreset` (−1), `legacyCompat` (0), `legacyFaithful` (0) · hotkeys `keySwitch` (0x0), `keyReload` (0x0) · UI: `customSkinning` (0), `ui_preset` ("SA"), `ui_radar_square/overlay/compass` (−1) · AF/noise: `anisoLevel` (16), `noiseDetail` (1) · colour-filter crop: `blurLeft/Top/Right/Bottom` (4000 sentinel → defaults) · YCbCr: `YCbCrCorrection` (0), `lumaScale` (219/255), `lumaOffset` (16/255), `CbScale` (1.23), `CbOffset` (0), `CrScale` (1.23), `CrOffset` (0) · look toggles: `coronaZtest` (−1), `transparentLockon` (0), `sunGlare` (−1), `grassAddAmbient` (0), `grassBackfaceCull` (1), `grassFixPlacement` (0), `forwardPlusFallback` (1) · PARITY-5: `pointLightSpriteFix` (1), `interiorAmbientFix` (1), `cutsceneGlareFix` (1) · race: `raceUnits` lives in [Race].

### [SkyGfx] — FEATURE (kept; default in parens)
- **Pipes**: `buildingPipe` (PBR), `vehiclePipe` (Modern), `gta5Mode` (0), `dualPass` (0), `dualPassBuilding/Vehicle/Ped/Grass/Default` (global), `ps2Modulate` (0), `ps2ModulateBuilding/Grass` (global), `detailMaps` (1), `stochasticTexturing` (1), `bldEnvReflect` (1), `bldSkyReflect` (0.15), `bldSplatTerrainOnly` (0), `ededWindEnable` (0), `treeAlphaMipBoost` (1), `treeFx` (0), `treeWind` (0), `edgeSmooth` (0), `edgeSmoothStrength` (1), `texAlphaClassify`… (purged — see §9).
- **Ped/chars**: `skinEnhanceEnable`, `skinSSSStrength`, `sssEnable`, `sssPostProcessEnable/Strength/Radius`, `sssAmbientBoost`, `pedCullMode` (−1), `pedShadows` (−1), `stencilShadows` (−1), `transparencyEnable` (0).
- **Shadows** (8): `shadowMode` (1), `shadowDarkness` (50), `shadowStencilVolumes` (1), `shadowPed` (−1), `shadowVehicle` (−1), `shadowBiasModel` (0), `shadowBiasLift` (1), `shadowBiasSlope` (1) + `sunShadowEnable` (0).
- **PostFX**: `colorFilter` (Modern), `colorFilterEnable`, `radiosity` (Shader), `doRadiosity` (4000), `radiosityEnable`, `radiosityAO/AOStrength/FilterPasses/RenderPasses/Intensity`, `vcsTrails` (0), `trailsLimit/Intensity/Resolution` (80/38/1), `bloomEnable/Quality/Threshold/Intensity` (0/2/1.8/0.12), `dofEnable/FocusDistance/FocusRange/BokehRadius/MaxBlur`, `sunShaftsEnable/Density/Decay`, `godRaysEnable/Exposure/Decay/Density/Weight/NumSamples`, `grainEnable/Filter/Intensity`, `caIntensity`, `fxaaEnable`, `smaaEnable`, `motionBlurEnable/Strength/Radial/SpeedFactor/CameraAware`, `velocityBufferEnable`, `normalBufferEnable`, `pipeChainEnable/Intensity/ReflEnable`, `depthPrepassEnable`, `forwardPlusEnable`, `tonemapOperator/AutoExposure/AdaptSpeed/KeyStrength/MinExposure/MaxExposure/CurveLows/CurveHighs/CurveMid/BlackLift`, `ivGradeEnable/ivGradeMask/ivMode?(purged)/ivDesaturation/ivGamma/ivVignetteIntensity/ivVignetteRadius/ivVignetteContrast/ivBloomIntensity/ivExposure`, `ssaoEnable/Radius/Power/SampleCount/TemporalEnable/TemporalBlend/BlurPasses/BlurRadius/DepthThreshold` (+ new SSAO-lane keys), `heightFogEnable/Density/HeightFalloff/StartHeight/R/G/B/TimecycleScale`, `infraredVision` (PS2), `nightVision` (PS2), `usePCTimecyc` (0), `rgb1Mult/rgb2Mult` (1).
- **Env/reflection**: `envMapSize` (512), `envMapFarClipMult` (2), `envFresnel` (0.4), `envPower` (20), `envShininessMult/envSpecularityMult` (1), `leedsShininessMult/neoShininessMult/neoSpecularityMult` (1), `reflectionMode` (Full), `reflectionOverrides` (0x0), `reflectionMsaaLevel` (0), `bldEnvReflect`, `normalMapEnable` (0), `textureDetile` (1), `textureDetileStrength` (0.65), `detailMapIntensity` (1.15).
- **Vehicle sliders**: `vehEnvIntensity` (0.4), `vehPBRLayers` (255), `vehPrelightFallback` (0.15), `vehEnvFallback/StrengthMode/Mask/WetEnv` (1), `vehEnvGlint` (0), `vehAutoChrome` (1), `vehChromeEnvThreshold` (0), `chromeF0/Gloss/Metallic/EnvBoost/Clearcoat` (0.56/0.9/1/1/0.6).
- **Water** (~36): `waterStyle` (V live), `waterQuality` (3), `waterParallaxEnable/Scale`, `waterNormalStrength`, `waterFresnelPower/Split`, `waterSpecularPower/Intensity`, `waterUnderwaterFog`, `waterFoamThreshold/Softness`, `waterShallowR/G/B`, `waterDeepR/G/B`, `waterTileScale`, `waterShoreFade`, `waterTranslucency`, `waterReflectionStrength/Mix`, `waterUseTimecycle`, `waterWaveHeight/Scale/Speed/Length/Rate`, `waterOverrides`, `waterBodyClassify`, `waterRefractionValid`, `waterCaustics`, `waterSss`, `waterVolume`, `waterShoreFoam`.
- **Sun/legacy visuals**: `sunCoronaIntensity` (0.4), `sunCoreIntensity` (0.6), `sunStreakIntensity/Size` (0.55/0.43 live), `moonMaskAlpha`… (purged — §9), `lightningIlluminatesWorld` (0), `neoWaterDrops` (−1), `neoBloodDrops` (0).
- **Ambient/PBR**: `pbrAmbientFloor` (0.135 live), `pbrIblAmbientWeight` (0.5), `ambientNightClamp` (1), `ambientFloor/ClampEnable/Mult` (0.092/1/0.965 live in [Ped]+fallback), `zwriteThreshold/Grass/Ped` (128), `gpuParticlesEnable` (0), `customSkinning`… (above).
- **Diagnostics kept**: none (all X purged) — only `forwardPlusFallback`-style QOL remains.

### [Ped] (4): `ambientFloor` (0.10), `ambientClampEnable` (0), `ambientMult` (1.0), `transparencyEnable` (0)
### [Shadows] (8): see above.
### [Race] (11): `raceEnable` (0), `raceUnlockMode` (0), `raceHudEnable` (1), `raceRouteLineEnable` (1), `raceUnits` (0), `raceDifficulty` (1), `raceOpponentsEnable` (1), `raceRubberbandEnable` (1), `raceRubberbandStrength` (1.0), `raceDataDir` ("race"), — `raceProgress`/`raceGateDebug` deleted.
### [World] (4): `worldAssetPackEnable` (0), `worldZoneEnable` (0), `betaRestoreEnable` (0), `worldDataDir` ("asset_packs")
### [General] (1): `NoiseQuality` (0)

**Gone from the spec**: `[Core]` (2), `[Effects]` (8), `[GTAIV]` (8) sections entirely; `[SkyGfx]` loses 66 keys; `[Race]` loses 2; `[Shadows]` loses 4. Net: **364 → ~280 lines** (−23%), before counting the 8 cloud keys (clouds lane) and new-lane additions.

## 9. Keys to DELETE from the live INI (orchestrator applies with backup + mirror)

**[Core]** `defaultCbShaderHygiene`, `stateBaselineEnable`
**[Effects]** (whole section): `effectsEnable`, `emberFxEnable`, `fireFxEnable`, `fireFxHalfRes`, `fireFxMaxPuffs`, `fireFxTier`, `smokeFxEnable`, `texAlphaClassify`
**[GTAIV]** (whole section): `ivBuilding`, `ivVehicle`, `ivColorFilter`, `ivTone`, `ivWater`, `ivShadows`, `ivPeds`, `ivWeather`
**[Shadows]** `shadowFilterQuality`, `shadowBlendMode`, `shadowDecalPass`, `shadowStatic`
**[Race]** `raceProgress`, `raceGateDebug`
**[SkyGfx]** — FIX/BISECT (31): `bldTacOpaqueAlphaGuard`, `camRasterRepair`, `coronaBlendShield`, `debugOverlay`, `diagLevel`, `disableGamma`, `explicitBuildingPipe`, `fixPcCarLight`, `fixShadowDecalBias`, `fixShadowNearPlane`, `fixShadows`, `forceWindShader`, `forwardPlusDebug`, `grassInstancing`, `mirrorDistortionFix`, `moonMaskAlpha`, `pedAlphaTestEnable`, `pedOpaqueContract`, `pedTexResync`, `pipelineOverride`, `postfxDumpDebug`, `privateHooks`, `profilerEnable`, `profilerGpuTimers`, `rwFixesEnable`, `shadowContractEnable`, `skidmarkAlphaFix`, `spriteFlushShield`, `spriteStateShield`, `effectsAlphaBlock`, `stateBaselineEnable`/`defaultCbShaderHygiene` (also [Core])
— DEAD (add `buildingPBRWetGGX`, `envMapUseLODs`, `normalMapIntensity`, `normalMapPlayerOnly`, `ssaoKernelSize`, `waterReflectionFarClip`, `hairAnisotropicPower`, `hairAnisotropicStrength`, `hairEnhanceEnable`, `hairSSSStrength`, `vegetationAmbientBoost`, `vegetationSSSStrength`, `vegetationEnhanceEnable`, `skinWrapFactor`, `skinSpecularPower`, `skinSpecularStrength`, `sssIntensity`, `sssVegIntensity`, `sssSkinIntensity`, `sssClothIntensity`, `ivSaturation`, `ivCurves`, `raceProgress` (above), `ragdollEnable`)
— DEPRECATED (7): `altTimecycEnable`, `ivMode`, `tagsBuildingPipe`, + `[GTAIV]` 4 (above)
**Clouds lane's list (coordinate, their spec)**: `cloudRenderFix`, `cloudNoiseFix`, `cloudFilterFix`, `cloudAlphaFix`, `cloudFogFix`, `cloudStage0Fix`, `cloudZFix` (+`disableClouds` per their report).

Delete count ≈ 76 (mine) + 8 (clouds) = **84 lines**. Deleting `[GTAIV]` is safe: all live values are `-1` (no-op migration). Deleting `ragdollEnable` also silences the last `[Config] unknown INI key` warning (now double-covered by `kExternalKeys`).

## 10. legacyFaithful / preset proof

1. **legacyFaithful**: `applyLegacyFaithfulOverrides()` runs **after every read/pin** (call site after the `ADD_IF_MISSING` block, `main_config.cpp` ~3380; pins are at read sites ≤ ~2830). Every LF-owned lever (`pedOpaqueContract`, `pedTexResync`, `pedAlphaTestEnable`, `coronaBlendShield`, `spriteStateShield`, `spriteFlushShield`, `effectsAlphaBlock`, `bldTacOpaqueAlphaGuard`, `shadowContractEnable`, `shadowMode`, `shadowBiasModel`, `textureDetile`, `customSkinning`, race/world gates, …) is pinned **before** LF ⇒ LF still zeroes them ⇒ `legacyFaithful=1` byte-behavior unchanged. The LF comment "rwFixesEnable and pointLightSpriteFix are deliberately NOT zeroed" is preserved (both keys kept/pinned as shipped).
2. **legacyIni auto-detect** (`legacyCompat`): untouched; the only purged reads that had `legacyIni ?` variants were `hairEnhanceEnable`/`vegetationEnhanceEnable` (DEAD — variance irrelevant).
3. **Presets**: `ApplyVanillaBaseline` writes PARITY-5 trio, `doglare`, `coronaZtest`, `grass*`, `envMap*`, `normalMap*`, `hair/vegEnhance`, `grassInstancing`, `pipelineOverride`, `postfxDumpDebug`, `forwardPlusDebug`, `buildingPBRWetGGX`, `tagsBuildingPipe` — every one of those keys is either **kept (Q/F)** or **discard-read (preset value survives)** or **pinned to exactly the preset's value** (0/−1) ⇒ no preset delta. `ApplyPreset`/`gamePreset` path untouched. `grassFixPlacement`'s asm-pinned field (offset 8) untouched.
4. **Live-value proof**: every pin equals the live INI value (§4) ⇒ for the shipped `skygfx.ini` all baked paths behave identically; the only observable change is that the purged keys can no longer be flipped (by design) and fresh INIs no longer grow them.

## 11. Cross-lane notes

- **Clouds deep-cleanup**: cloud keys = their report (`docs/reports/cloud-system.md`); I did not touch `cloud*Fix`/`cloudRenderFix`/`disableClouds` code — their uncommitted accept-ignore work in `main_config.cpp`/`skygfx.h` was verified intact after every one of my batches (foreign hunks `@@ -1842`, `@@ -2322`, `@@ -2674`, `@@ -2978`, `@@ -3229`, `@@ -3676`, `@@ -3869` all preserved).
- **Vehicle unification**: `skygfx.h` appended `vehicleStyle`/`veh*` fields + `main_config` deferred parse — untouched by me; all `veh*`/`chrome*` keys stay in the spec.
- **SSAO lane**: new `ssao*` keys kept (note: `ssaoDebugView` is a debug view — flagged for them, their call).
- **Atmosphere lane**: their `altTimecycEnable` "deferred main_config patch" comment is now fulfilled here (pin 0 + read kept + save/ADD removed); their `skygfx.h` field comment can be deleted when the menu row goes (§7 `menu_settings.cpp:565`).
- **Menu lane**: §7 is the full proposal; field removal (§6 D4) must be the same commit as the row removal.
- **Race lane**: `raceGateDebug` consumer (`race_gate.cpp:205`) left in place — pin 0 bakes it; `raceProgress` has no consumer anywhere (verified `->raceProgress` grep: parse/clamp/save/menu only).

## 12. Validation

- `cl /Zs` (VS2022 14.44 x86, vcxproj include/define set) → **exit 0 / RESULT_FAIL=0** for `main_config.cpp`, `main_hooks.cpp`, `main_grass.cpp`, `rw/extendedplg.cpp` (warnings only: pre-existing C4005 macro redefinition, C4530 without `/EHsc`).
- Foreign-hunk integrity: `grep -c "cloudsEnable\|cloudStyle\|\ssaoIntensity\|ssaoLightGate" src/core/main_config.cpp` = 15 hits after all edits.
- Coordination: `git status --porcelain` + `git diff` run before every edit batch; dirty shared files (`skygfx.h`, `presets_vanilla.cpp`, `shadows.cpp`, `main_scene.cpp`, `corona*`, `spriteFlushShield.cpp`, menu files) were **not** edited — their patches are §6/§7.
- No E:\games writes, no build, no taskkill, logs untouched.

---

Fix type: refactor (INI slimming, fix-key purge) | Duration: 2026-12-31 ~20:15Z–21:00Z (≈45 min) | Files: docs/reports/ini-slimming.md, src/core/main_config.cpp, src/core/main_hooks.cpp, src/core/main_grass.cpp, src/rw/extendedplg.cpp (deferred: src/skygfx.h, src/core/presets_vanilla.cpp, src/render/shadows.cpp, src/core/main_scene.cpp, src/render/coronaShield.cpp, src/render/spriteFlushShield.cpp, src/render/mirrorPass.cpp, src/core/main_ped.cpp, src/entities/chars_render.cpp, menu_*.cpp, docs/reports/ini-slimming.md)
