# INI Audit 2 — `[SkyGfx]` part 1 (skygfx.ini lines 47–140)

Source: `E:/games/gtasa_skygfx_plus/skygfx.ini` lines 48–140 (93 keys).
Consumer scan: `src/core/main.cpp` config read block, plus `debugmenu_ui.cpp` / `forwardplus.cpp` for the two keys not read in main.cpp.
Note on defaults: `gamePreset = 12` = `PRESET_IV_PC` (enum `skygfx.h:245`), applied at `main.cpp:3915` **before** the per-key reads, so it seeds `c->*` and the explicit INI keys then override. "Code default" below is the literal/sentinel in the `readint/readfloat` call (or the seeded `c->*` value where the default is `c->X`).

## Table

| key | ini value | consumer file:line | code default | verdict | reasoning |
|---|---|---|---|---|---|
| CbOffset | 0.000000 | main.cpp:4258 | 0.0f | OK | matches default |
| CbScale | 1.230000 | main.cpp:4257 | 1.23f | OK | matches default |
| CrOffset | 0.000000 | main.cpp:4260 | 0.0f | OK | matches default |
| CrScale | 1.230000 | main.cpp:4259 | 1.23f | OK | matches default |
| YCbCrCorrection | 0 | main.cpp:4254 (`bYCbCrFilter`) | 0 | OK | matches default; =0 gates Cb/Cr/luma keys inert |
| altTimecycEnable | 0 | main.cpp:4611 | 0 | OK | matches default |
| ambientClampEnable | 1 | main.cpp:4615 (`readint2 Ped`) | 0 | OK | toggle; coherent with ambientFloor/ambientMult |
| ambientFloor | 0.102000 | main.cpp:4612 (`readfloat2 Ped`) | 0.10f | OK | near default |
| ambientMult | 0.952000 | main.cpp:4618 (`readfloat2 Ped`) | 1.0f | OK | plausible tuning |
| ambientNightClamp | 1 | main.cpp:4368 | legacy?0:1 | OK | matches non-legacy default |
| bldEnvReflect | 1 | main.cpp:3978 | 1 | OK | matches default |
| bldSkyReflect | 0.150000 | main.cpp:3981 | 0.15f | OK | matches default |
| bloomEnable | 1 | main.cpp:4776 | 0 | OK | feature toggle on |
| bloomIntensity | 0.802000 | main.cpp:4782 | 0.8f | OK | near default |
| bloomQuality | 2 | main.cpp:4777 | 2 | OK | matches default |
| bloomThreshold | 1.096000 | main.cpp:4780 | 1.0f | OK | near default |
| blurBottom | 8 | main.cpp:4188 | 4000 (sentinel→default offset) | OK | explicit offset overrides stream default |
| blurLeft | 8 | main.cpp:4194 | 4000 (sentinel) | OK | same |
| blurRight | 8 | main.cpp:4193 | 4000 (sentinel) | OK | same |
| blurTop | 8 | main.cpp:4191 | 4000 (sentinel) | OK | same |
| buildingPBRWetGGX | 1 | main.cpp:4707 | 1 | OK | matches default |
| buildingPipe | PBR | main.cpp:3934 (map→BUILDING_PBR) | -1 (unset) | OK | valid keyword, explicit override |
| caIntensity | 0.120000 | main.cpp:4795 | 0.0f | SUSPICIOUS | 0.12 vs 0 default → chromatic aberration always on |
| camRasterRepair | 1 | main.cpp:4695 | 1 | OK | matches default |
| chromeClearcoat | 1.000000 | main.cpp:4022 | 0.6f | SUSPICIOUS | 1.0 at clamp max [0,1] (`main.cpp:471`), 0.6 default |
| chromeEnvBoost | 1.000000 | main.cpp:4021 | 1.0f | OK | matches default |
| chromeF0 | 1.000000 | main.cpp:4019 | 0.56f | SUSPICIOUS | 1.0 at clamp max [0,1] (`main.cpp:467`); chrome F0 is ~0.56 |
| chromeGloss | 1.000000 | main.cpp:4020 | 0.90f | OK | near default (clamped [0,1]) |
| chromeMetallic | 1.000000 | main.cpp:4020 | 1.0f | OK | matches default |
| cloudAlphaFix | 1 | main.cpp:4703 | 1 | OK | matches default |
| cloudFilterFix | 1 | main.cpp:4702 | 1 | OK | matches default |
| cloudFogFix | 1 | main.cpp:4704 | 1 | OK | matches default |
| cloudNoiseFix | 1 | main.cpp:4701 | 1 | OK | matches default |
| cloudRenderFix | 1 | main.cpp:4134 | legacy?0:1 | OK | matches non-legacy default |
| cloudStage0Fix | 1 | main.cpp:4705 | 1 | OK | matches default |
| cloudZFix | 1 | main.cpp:4706 | 1 | OK | matches default |
| colorFilter | Modern | main.cpp:4165 (map→COLORFILTER_MODERN) | -1 | OK | valid keyword |
| colorFilterEnable | 1 | main.cpp:4306 | 1 | OK | matches default |
| coronaBlendShield | 1 | main.cpp:4662 | 1 | OK | matches default |
| coronaZtest | 1 | main.cpp:4242 (clamp [-1..1] :4246) | -1 | OK | QoL force-on; valid, clamped |
| cutsceneGlareFix | 1 | main.cpp:4727 | 1 | OK | matches default |
| debugOverlay | 1 | debugmenu_ui.cpp:6710 (`GetPrivateProfileInt`) | 0 | SUSPICIOUS | dev F9 correlation overlay left enabled |
| defaultCbShaderHygiene | 0 | main.cpp:4656 (`readint2 Core`) | 1 | SUSPICIOUS | disables a default-on shader-hygiene safeguard |
| depthPrepassEnable | 0 | main.cpp:4422 | c->depthPrepassEnable (preset 0) | OK | matches seeded default |
| detailMaps | 1 | main.cpp:3968 | c->detailMaps (mode-set) | OK | matches PBR/custom mode value |
| diagLevel | 1 | main.cpp:4649 | 0 | OK | verbose logging on; minor |
| disableClouds | 0 | main.cpp:4130 | 0 | OK | matches default |
| disableGamma | 0 | main.cpp:4135 | 0 | OK | matches default |
| doRadiosity | 1 | main.cpp:4198 | 4000 (sentinel→original_bRadiosity=0) | OK | forces radiosity on |
| dofBokehRadius | 5.825000 | main.cpp:4768 | 4.0f | OK | inert while dofEnable=0 |
| dofEnable | 0 | main.cpp:4763 | 0 | OK | matches default; gates dof block |
| dofFocusDistance | 6.024000 | main.cpp:4764 | 20.0f | SUSPICIOUS | far from default and inert (dofEnable=0) |
| dofFocusRange | 21.613001 | main.cpp:4766 | 15.0f | OK | inert while dofEnable=0 |
| dofMaxBlur | 0.331000 | main.cpp:4770 | 0.5f | OK | inert while dofEnable=0 |
| dualPass | 0 | main.cpp:3922 | 0 | OK | matches default |
| dualPassBuilding | 0 | main.cpp:3971 | dualPassGlobal(0) | OK | matches default |
| dualPassDefault | 0 | main.cpp:4103 | dualPassGlobal(0) | OK | matches default |
| dualPassGrass | 0 | main.cpp:4090 | dualPassGlobal(0) | OK | matches default |
| dualPassPed | 0 | main.cpp:4104 | dualPassGlobal(0) | OK | matches default |
| dualPassVehicle | 0 | main.cpp:3985 | dualPassGlobal(0) | OK | matches default |
| effectsAlphaBlock | 1 | main.cpp:4668 | 1 | OK | matches default |
| envFresnel | 0.400000 | main.cpp:4006 | legacy?0.7:0.4 | OK | matches non-legacy default |
| envMapFarClipMult | 1.000000 | main.cpp:4060 | legacy?1.0:c->envMapFarClipMult | OK | matches legacy default |
| envMapSize | 1024 | main.cpp:4052 (clamp 1..4096 :4056) | c->envMapSize (256/512 by mode) | SUSPICIOUS | 1024 = 2–4× the mode default; 4× GPU memory |
| envMapUseLODs | 1 | main.cpp:4061 | 0 | OK | feature toggle on |
| envPower | 128.000000 | main.cpp:3991 | 20.0f | SUSPICIOUS | 6.4× default specular power |
| envShininessMult | 1.000000 | main.cpp:3989 | 1.0 | OK | matches default |
| envSpecularityMult | 1.000000 | main.cpp:3990 | 1.0 | OK | matches default |
| explicitBuildingPipe | -1 | main.cpp:4223 | -1 | OK | matches default (unset) |
| fixPcCarLight | 0 | main.cpp:4222 | 0 | OK | matches default |
| fixShadowDecalBias | -1 | main.cpp:4140 | -1 | OK | matches default (unset) |
| fixShadowNearPlane | -1 | main.cpp:4143 | -1 | OK | matches default (unset) |
| fixShadows | 0 | main.cpp:4137 | 0 | OK | matches default |
| forceWindShader | 0 | main.cpp:4359 | 0 | OK | matches default |
| forwardPlusDebug | 0 | main.cpp:4758 | 0 | OK | matches default |
| forwardPlusEnable | 1 | main.cpp:4474 | legacy?0:1 | OK | matches non-legacy default |
| forwardPlusFallback | 1 | forwardplus.cpp:162 | 1 | OK | matches default |
| fxaaEnable | 0 | main.cpp:4791 | 0 | OK | matches default |
| gamePreset | 12 | main.cpp:3915 / :4471 | PRESET_CUSTOM(-1) | OK | index 12 = PRESET_IV_PC, valid; seeds then overridden |
| godRaysDecay | 1.000000 | main.cpp:4402 | c->godRaysDecay (doc 1.0) | OK | matches documented intent |
| godRaysDensity | 0.840000 | main.cpp:4403 | c->godRaysDensity (doc 0.84) | OK | matches documented intent |
| godRaysEnable | 1 | main.cpp:4400 | legacy?0:c->godRaysEnable | OK | feature on |
| godRaysExposure | 0.003400 | main.cpp:4401 | c->godRaysExposure (doc 0.0034) | OK | matches documented intent |
| godRaysNumSamples | 20 | main.cpp:4405 | c->godRaysNumSamples (doc 20) | OK | matches documented intent |
| godRaysWeight | 1.000000 | main.cpp:4404 | c->godRaysWeight (doc 1.0) | OK | matches documented intent |
| gpuParticlesEnable | 0 | main.cpp:4730 | 0 | OK | matches default |
| grainEnable | 1 | main.cpp:4312 | 1 | OK | matches default |
| grainFilter | PC | main.cpp:4186 (map→1) | ps2pcMap PC=1 | OK | valid keyword |
| grainIntensity | 0.066000 | main.cpp:4792 | 0.0f | SUSPICIOUS | 0.066 vs 0 → visible film grain |
| grassAddAmbient | 1 | main.cpp:4091 | 0 | OK | feature toggle on |
| grassBackfaceCull | 1 | main.cpp:4094 | 1 | OK | matches default |
| grassFixPlacement | 1 | main.cpp:4093 | 0 | OK | fix enabled; sensible |
| grassInstancing | 0 | main.cpp:4732 | 0 | OK | matches default |

## Verdict counts

- Keys audited: **93**
- OK: **84**
- SUSPICIOUS: **9** (caIntensity, chromeClearcoat, chromeF0, debugOverlay, defaultCbShaderHygiene, dofFocusDistance, envMapSize, envPower, grainIntensity)
- WRONG-DEFAULT: **0**
- DEAD: **0**

## Top 3 suspicious keys (exact code path)

1. **chromeF0 = 1.000000** — `main.cpp:4019` `c->chromeF0 = readfloat(..., 0.56f)` → `clampChromeParams` `main.cpp:467` clamps to [0.0, 1.0] (no-op at 1.0) → `vehicle_env.cpp:779` `ov.values.chromeF0 = config->chromeF0` → `vehiclePipe.cpp:2407` `specular = refl.chromeF0`. Chrome's physical F0 is ~0.56; 1.0 is the clamp ceiling and makes the chrome term a full mirror. All six chrome knobs sit at 1.0, which reads like a "max everything" dump rather than tuning.

2. **envPower = 128.000000** — `main.cpp:3991` `c->envPower = readfloat(..., 20.0f)`. 6.4× the code default with no clamp at the read site; sharpens the environment specular lobe dramatically.

3. **defaultCbShaderHygiene = 0** — `main.cpp:4656` `readint2(cfg, "Core", "defaultCbShaderHygiene", 1)`. The key lives in `[SkyGfx]` but is read from `[Core]` first (`iniGet2` falls back to SkyGfx), so it resolves to 0 and disables a safeguard whose code default is 1 (on). Any CB/state-hygiene protection the code expects to be active is switched off in the shipped INI.
