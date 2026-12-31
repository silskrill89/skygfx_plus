# Full ImGui Menu Recovery + Feature Backport Program

Source lineage: `E:/dev(dave)/skygfx_plus_expIV` (very-experimental, HEAD e46be5d + uncommitted).
Target: this repo (expIV-work). The two trees share no git history (140 files / ~105k line diff).

User decision (2026-12-19): **Interface + backport features wave by wave.**

## Wave 0 - Interface merge (in progress)

> [!NOTE] 2026-12-20 (L67): Wave 0 is DONE per `docs/MASTER-TODO.md` §1 - interface merged, 58 fields wired, green build (debugmenu_ui.cpp 5161 lines at that report; 5151 in the tree at this check). The checklist below is kept as the original wave definition; remaining work is Waves 1-8.

- Replace `src/core/debugmenu_ui.cpp` with the 4403-line target interface.
- Re-add our unique rows (hair*, vegetation*, unified*, legacyCompat, ambientNightClamp, cloudRenderFix).
- Add 58 missing Config fields to `src/skygfx.h` + INI readers in `main.cpp` (defaults/clamps from their `src/core/config.cpp`).
- Menu-only stubs marked `// BACKPORT-TODO:` where a feature backend is missing.
- Validation: `python tools/fast_build.py` exit 0; every `config->` field of the old menu still present.

## Wave 1 - Render-state integrity pack (highest value: matches 2026-12-18 regression family)
Fields: stateBaselineEnable, defaultCbShaderHygiene, spriteStateShield, spriteFlushShield,
effectsAlphaBlock, coronaBlendShield, shadowContractEnable, transparencyEnable,
texAlphaClassify, mirrorDistortionFix.

Recon map (2026-12-19): the old tree grew whole modules we don't have (rw_fixes.cpp, shadows.cpp,
texalpha.cpp, mirrorPass.cpp, transparency.cpp, config.cpp, render_callbacks.cpp, modeManager.cpp).
| field | consumers | gated lines | difficulty | blocking deps |
|---|---|---|---|---|
| stateBaselineEnable | main.cpp:1675/1683, depthhook.cpp:408 | ~65 | medium | pipeApplyWorldBaseline, pipeRwParkSet/L2/L3, CoronaWindow_Close |
| defaultCbShaderHygiene | render_callbacks.cpp:739 | ~31 | easy | none |
| spriteStateShield | rw_fixes.cpp:333 | ~12 | easy | coronaDrawRawShield, g_inCoronasRender |
| spriteFlushShield | rw_fixes.cpp:1041/1390/1815 | ~456 | hard | spriteFlushShieldCapture/Close, pipeDeviceStateSet, spriteBlendContract |
| effectsAlphaBlock | main.cpp:1968 | ~139 | medium | spriteProducerWindowActive, g_inCoronasRender |
| coronaBlendShield | rw_fixes.cpp:302/347, main.cpp:3431 | ~30 | medium | coronaDrawRawShield, stateProfileValue |
| shadowContractEnable | shadows.cpp:446 | ~375 | hard | ShadowContractState + Capture/Drift/Force/Restore, CShadowCamera hooks |
| transparencyEnable | none (dead config even there) | 0 | easy | transparency module absent |
| texAlphaClassify | texalpha.cpp:1451 + 6 pipe sites | ~1685 | hard | TexAlpha_Classify module, TAC enum, vehClassForceOpaque |
| mirrorDistortionFix | mirrorPass.cpp:676 | ~351 | hard | MirrorPass_Composite/Restore, CMirrors globals |

Recommended order inside the wave: defaultCbShaderHygiene, spriteStateShield, coronaBlendShield,
stateBaselineEnable (the cheap safety levers first), then effectsAlphaBlock, then the hard modules
(shadowContractEnable, mirrorDistortionFix, spriteFlushShield, texAlphaClassify) one lane each.

## Wave 2 - PostFX pack (INI keys already shipped in skygfx.ini)
Fields: dofEnable/dofBokehRadius/dofFocusDistance/dofFocusRange/dofMaxBlur,
bloomEnable/bloomQuality/bloomThreshold/bloomIntensity, sunShaftsEnable/sunShaftsDecay/sunShaftsDensity,
caIntensity, grainIntensity, tonemapOperator, fxaaEnable.
Note: our 30-lane Wave B already has B1 (SMAA) and lighting/tonemap lanes - coordinate, don't duplicate.

## Wave 3 - Water pack
waterBodyClassify, waterCaustics, waterReflectionMix, waterRefractionValid, waterShoreFoam, waterSss, waterVolume.
Consumers: their `waterPipe.cpp` (~differs from ours).

## Wave 4 - Clouds pack
cloudAlphaFix, cloudFilterFix, cloudFogFix, cloudNoiseFix, cloudStage0Fix, cloudZFix.
Related to our 0x7F9ECB-class issues - coordinate with the 30-lane program.

## Wave 5 - Ped + skidmark pack
pedAlphaTestEnable, pedCullMode, pedOpaqueContract, pedTexResync, skidmarkAlphaFix.

## Wave 6 - Trees / grass pack
treeFx, treeWind, grassInstancing.

## Wave 7 - Profiler / diagnostics
profilerEnable, profilerGpuTimers, diagLevel, forwardPlusDebug.

## Wave 8 - Misc
altTimecycEnable, ambientClampEnable, ambientFloor, camRasterRepair, moonMaskAlpha,
noiseDetail, gpuParticlesEnable, buildingPBRWetGGX, reflectionMsaaLevel, pipeChainReflEnable.

## Rules per wave
- One writer lane per wave, disjoint files; orchestrator reconciles before build.
- Every BACKPORT-TODO removed only when its real implementation is ported.
- Each wave: build (`python tools/fast_build.py`), then in-game verification of the wave's INI keys.
- Never port a consumer that depends on a subsystem we don't have without porting the subsystem first.
