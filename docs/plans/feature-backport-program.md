# Feature Backport Program — recover the very-experimental lineage

Source of truth: `E:/dev(dave)/skygfx_plus_expIV` (branch very-experimental + local
commits e46be5d/5e23f6a/34f24bd). Our tree has no shared git history with it, so
every port is a manual transplant, reconciled against our build.

Status: the full ImGui menu + Config surface is already ported into this tree
(debugmenu_ui.cpp 5161 lines, backported config surface in main.cpp, build green,
ASI 2,222,080 bytes). Remaining: the FEATURES behind the 58 menu fields.

## Priority signal

Keys that exist in the shipped `E:\games\gtasa_skygfx_plus\skygfx.ini` are the
ones the user actually sees; port those first.

## Waves (each lane = one subsystem, disjoint files)

| Wave | Lane | Fields | Target files | Status |
|------|------|--------|--------------|--------|
| 1 | W1 State integrity | stateBaselineEnable, defaultCbShaderHygiene, effectsAlphaBlock, spriteStateShield, spriteFlushShield, coronaBlendShield | postfx.cpp, pipelinecommon.cpp | TODO |
| 1 | W2 PostFX passes | dofEnable + dof params, sunShaftsEnable + params, bloom* , grainIntensity, caIntensity, tonemapOperator | postfx.cpp (single writer) | DONE 2026-12-20 — passes wired; inert until FX shader packs (.cso/HLSL) land |
| 1 | W3 Water | waterBodyClassify, waterCaustics, waterReflectionMix, waterRefractionValid, waterShoreFoam, waterSss, waterVolume | waterPipe.cpp/h | DONE 2026-12-20 — green build |
| 1 | W4 Peds | pedAlphaTestEnable, pedCullMode, pedOpaqueContract, pedTexResync | chars.cpp, entities | DONE 2026-12-20 — green build (ASI 2,264,576) |
| 1 | W5 Clouds/timecyc | cloud*Fix (7), altTimecycEnable, moonMaskAlpha | clouds/timecyc code | PARTIAL 2026-12-20 — moonMaskAlpha DONE (L32); cloudNoise assets/wiring partial (L33/L59/L69) |
| 1 | W6 Diagnostics | profilerEnable, profilerGpuTimers, diagLevel, forwardPlusDebug, noiseDetail | diagnostics.cpp, debugmenu | DONE 2026-12-20 — profiler+diagLevel+forwardPlusDebug+noiseDetail wired; residuals in MASTER-TODO §5b |
| 2 | W7 Misc render | camRasterRepair, reflectionMsaaLevel, shadowContractEnable, mirrorDistortionFix, skidmarkAlphaFix, texAlphaClassify, transparencyEnable, fxaaEnable, gpuParticlesEnable, grassInstancing, treeFx, treeWind, buildingPBRWetGGX, pipeChainReflEnable | mixed | PARTIAL 2026-12-20 — W7-1 (L45), W7-2 (L48), W7-3 (L52) |
| 2 | W8 Ambient | ambientClampEnable, ambientFloor | pipelinecommon.cpp | TODO |

## Rules

- One writer per file per wave; postfx.cpp belongs to ONE lane at a time.
- Each lane: port from the source tree, keep our existing fixes, build with
  `python tools/fast_build.py`, report exit status and diff.
- Menu rows whose feature is not yet ported stay visible but marked TODO in
  this table; never silently dead.

## Status update 2026-12-20

- W5 Clouds/timecyc: cloud hygiene parity DONE - blend/write restore via
  `pipeDeviceStateSet` (`main.cpp:2544-2567`), unconditional Z restore
  (`main.cpp:2537-2543`); moonMaskAlpha DONE (L32). cloudNoise assets/wiring
  remain partial (L33/L59/L69).
- W1 State integrity: in progress - `statecontract` (L50) and `coronaShield`
  (L35) modules landed (no callers yet), `spriteFlushShield` phase 1 (L44/L49),
  `mirrorPass` phase 1 (L54).
- TreeAlpha: IDR_TREEALPHAPS 257 embedded (696-byte CSO); `treeAlphaPS` unify
  lane dispatched (M5).
- envmap reset-generation invalidation landed (M9).
