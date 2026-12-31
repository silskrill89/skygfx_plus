# INI Audit 3 — `[SkyGfx]` lines 141-230 (skygfx.ini)

Source INI: `E:/games/gtasa_skygfx_plus/skygfx.ini` lines 141-230 (90 keys).
Context: `legacyCompat = 0` (line 169) → `legacyIni = false`, so every `legacyIni ? x : y`
fallback takes the **non-legacy** branch. `qualityPreset = 3` (ULTRA) seeds the
preset block first; `gamePreset` is absent so the CUSTOM preset row is then applied
(main.cpp:3914-3920), after which each explicit key overrides.
Code default column: the fallback at the read site; `c->X` means the field's
pre-INI value (ULTRA/CUSTOM preset seed, else zero-init since `Config configs[10]`
is zero-initialised).

Verdicts: **OK** = sane (equals default or a deliberate, in-range override),
**SUSPICIOUS** = value far from the default or contradictory with another key,
**DEAD** = read into a field no renderer consumes, **WRONG-DEFAULT** = code default
contradicts documented intent.

| key | ini value | consumer file:line | code default | verdict | reasoning |
|---|---|---|---|---|---|
| gta5Mode | 0 | src/core/main.cpp:3687 | `(pipeline==GTA5)?1:0` → 0 | OK | pipeline=PBR, no GTA5 promotion. |
| hairAnisotropicPower | 48.0 | src/core/main.cpp:4446 | `c->hairAnisotropicPower` (ULTRA 48) | OK | Equals ULTRA seed. |
| hairAnisotropicStrength | 0.4 | src/core/main.cpp:4447 | 0.4 (ULTRA) | OK | Equals ULTRA seed. |
| hairEnhanceEnable | 1 | src/core/main.cpp:4458 | `legacy?0:c->hairEnhanceEnable` (ULTRA 1) | OK | On, matching ULTRA. |
| hairSSSStrength | 0.15 | src/core/main.cpp:4448 | 0.15 (ULTRA) | OK | Equals ULTRA seed. |
| heightFogB | 0.0 | src/core/main.cpp:4397 | `c->heightFogB` (0) | OK | 0 ⇒ timecycle skyBot colour is used (postfx.cpp:11127). |
| heightFogDensity | 0.002 | src/core/main.cpp:4392 | `c->heightFogDensity` (0-init) | OK | postfx clamps to [0.0015..0.004] (postfx.cpp:11107-11108); 0.002 survives. |
| heightFogEnable | 1 | src/core/main.cpp:4391 | `legacy?0:c->heightFogEnable` (0) | OK | Explicit on; pass needs the depth alias (postfx.cpp:11091). |
| heightFogG | 0.0 | src/core/main.cpp:4396 | 0 | OK | Timecycle fallback as above. |
| heightFogHeightFalloff | 0.8 | src/core/main.cpp:4393 | `c->heightFogHeightFalloff` (0-init) | OK | >0 avoids the 0.1 floor (postfx.cpp:11110). |
| heightFogR | 0.0 | src/core/main.cpp:4395 | 0 | OK | `fogFromConfig` false ⇒ timecycle colour. |
| heightFogStartHeight | 0.0 | src/core/main.cpp:4394 | 0 | OK | World-origin start. |
| heightFogTimecycleScale | 1.0 | src/core/main.cpp:4398 | `c->heightFogTimecycleScale` (0-init) | OK | tcDensity capped at 0.001 (postfx.cpp:11114). |
| infraredVision | PC | src/core/main.cpp:4184 | ps2pcMap `""`→1 (PC) | OK | Equals default. |
| interiorAmbientFix | 1 | src/core/main.cpp:4725 (use: src/render/pipeline_ambient.cpp:74) | 1 | OK | Clamped [0..1]; equals default. |
| ivBloomIntensity | 0.795 | src/core/main.cpp:4342 | `c->ivBloomIntensity` (ULTRA 0.05) | SUSPICIOUS | 16× the ULTRA seed; IV grade is off (ivMode=0). |
| ivCurves | 1.53 | src/core/main.cpp:4338 | `c->ivCurves` (ULTRA 1.0) | DEAD | No shader stage reads it (postfx.cpp:4489-4490; menu labels it "Curves [dead]"). |
| ivDesaturation | 0.0 | src/core/main.cpp:4335 | 0.15 (ULTRA) | OK | Explicit neutral value. |
| ivExposure | 0.982 | src/core/main.cpp:4343 | 2.5 (ULTRA) | SUSPICIOUS | 2.5× below default and near 1.0 (shader guard 0.01, postfx.cpp:4739). |
| ivGamma | 0.783 | src/core/main.cpp:4336 | 1.0 (ULTRA) | SUSPICIOUS | <1 darkens the grade; far from 1.0 default. |
| ivMode | 0 | src/core/main.cpp:4322-4324 | `(pipeline==GTAIV)?1:0` → 0 | OK | pipeline=PBR ⇒ 0. |
| ivSaturation | -0.116 | src/core/main.cpp:4337 | 0.3 (ULTRA) | DEAD | Reserved bit only, no shader consumer (postfx.cpp:4514). |
| ivVignetteContrast | 2.259 | src/core/main.cpp:4341 | 1.5 (ULTRA) | SUSPICIOUS | 1.5× default, IV grade off. |
| ivVignetteIntensity | 0.602 | src/core/main.cpp:4339 | 0.15 (ULTRA) | SUSPICIOUS | 4× default, IV grade off. |
| ivVignetteRadius | 1.411 | src/core/main.cpp:4340 | 0.70 (ULTRA) | SUSPICIOUS | 2× default, 71 % of menu max 2.0; shader does rcp(radius) so the falloff is weakened. |
| keyReload | 0x0 | src/core/main.cpp:3647-3649 | keys[1] kept when key empty | OK | `0x0` parsed by readhex ⇒ 0, hotkey disabled. |
| keySwitch | 0x0 | src/core/main.cpp:3644-3646 | keys[0] kept when key empty | OK | Same. |
| leedsShininessMult | 1.0 | src/core/main.cpp:3986 | 1.0 | OK | Neutral. |
| legacyCompat | 0 | src/core/main.cpp:3627-3638 | auto-detect | OK | Explicit modern mode; selects every non-legacy default. |
| lightningIlluminatesWorld | 0 | src/core/main.cpp:4147 | 0 | OK | Equals default. |
| lumaOffset | 0.062745 | src/core/main.cpp:4257 | 16/255 | OK | Exact default. |
| lumaScale | 0.858824 | src/core/main.cpp:4256 | 219/255 | OK | Exact default. |
| mirrorDistortionFix | 1 | src/core/main.cpp:4717 (use: src/render/mirrorPass.cpp:711) | 0 | OK | Explicit enable; consumer gates the mirror composite. |
| moonMaskAlpha | 1 | src/core/main.cpp:4644 (use: main.cpp:1905) | 1 | OK | Equals default. |
| motionBlurCameraAware | 1 | src/core/main.cpp:4287 | `c->motionBlurCameraAware` (ULTRA 1) | OK | Equals ULTRA seed. |
| motionBlurEnable | 0 | src/core/main.cpp:4283 | `legacy?0:c->motionBlurEnable` (ULTRA 1) | OK | Explicit off even though ULTRA seeds 1. |
| motionBlurRadial | 0.965 | src/core/main.cpp:4285 | 0.2 (ULTRA) | SUSPICIOUS | Near clamp max 1.0 with motion blur disabled ⇒ stale knob. |
| motionBlurSpeedFactor | 1.902 | src/core/main.cpp:4286 | 0.3 (ULTRA) | SUSPICIOUS | 6× default; menu range tops at 1.0 (debugmenu_ui.cpp:3110 style row) ⇒ out of menu range, inert only because MB=0. |
| motionBlurStrength | 0.007 | src/core/main.cpp:4284 | 0.4 (ULTRA) | OK | Tiny but harmless while MB is off. |
| neoBloodDrops | 0 | src/core/main.cpp:4222 | 0 | OK | Equals default. |
| neoShininessMult | 1.0 | src/core/main.cpp:3987 | 1.0 | OK | Neutral. |
| neoSpecularityMult | 1.0 | src/core/main.cpp:3988 | 1.0 | OK | Neutral. |
| neoWaterDrops | 0 | src/core/main.cpp:4217-4221 | -1 ⇒ `iCanHasNeoDrops=false` | OK | Explicit off (ULTRA seeds 1). |
| nightVision | PC | src/core/main.cpp:4185 | ps2pcMap `""`→1 | OK | Equals default. |
| noiseDetail | 1 | src/core/main.cpp:4624-4627 (use: src/render/utilitynoise.cpp:306) | `c->noiseDetail` (preset/zero) | OK | Enables the blue-noise utility mask. |
| normalBufferEnable | 0 | src/core/main.cpp:4293 | `legacy?0:1` → 1 | OK | Deliberate off despite the non-legacy default of 1. |
| normalMapEnable | 0 | src/core/main.cpp:4079 | 0 | OK | Equals default. |
| normalMapIntensity | 1.0 | src/core/main.cpp:4080 | 1.0 | OK | Equals default. |
| normalMapPlayerOnly | 0 | src/core/main.cpp:4081 | 1 | OK | Inert while normalMapEnable=0. |
| pbrAmbientFloor | 0.202 | src/core/main.cpp:4367 | 0.0 | OK | Opt-in floor; menu range [0..1]. |
| pbrIblAmbientWeight | 1.753 | src/core/main.cpp:4368 | 0.5 | SUSPICIOUS | 3.5× default, 87 % of menu max 2.0 (debugmenu_ui.cpp:277). |
| pedAlphaTestEnable | 1 | src/core/main.cpp:4638 | 1 | OK | Clamped [0..1]. |
| pedCullMode | -1 | src/core/main.cpp:4635-4637 | -1 | OK | Sentinel = no override. |
| pedOpaqueContract | 1 | src/core/main.cpp:4632 | 1 | OK | Equals default. |
| pedShadows | 1 | src/core/main.cpp:4129 | boolMap `""`→-1 | OK | Forces ped shadows on; clamped [-1..1]. |
| pedTexResync | 1 | src/core/main.cpp:4641 | 1 | OK | Equals default. |
| pipeChainEnable | 0 | src/core/main.cpp:4301 | 0 | OK | Chain off. |
| pipeChainIntensity | 0.808 | src/core/main.cpp:4302, re-read at 4493 | 0.3 | SUSPICIOUS | 2.7× default while the chain is disabled; read twice (4302 then 4493). |
| pipeChainReflEnable | 1 | src/core/main.cpp:4711 (use: postfx.cpp:9562) | 0 | OK | Inert while pipeChainEnable=0. |
| pipeline | PBR | src/core/main.cpp:3670 | `""`→PBR | OK | Unified PBR pipeline. |
| pipelineOverride | -1 | src/core/main.cpp:3673 | -1 | OK | Debug force disabled. |
| pointLightSpriteFix | 1 | src/core/main.cpp:4722 (use: main.cpp:6658) | 1 | OK | Equals default. |
| postfxDumpDebug | 0 | src/core/main.cpp:4314 | 0 | OK | Equals default. |
| privateHooks | 0 | src/core/main.cpp:4359 | 0 | OK | Equals default. |
| profilerEnable | 0 | src/core/main.cpp:4760 | 1 | OK | Explicit off; the code default of 1 is the unusual one. |
| profilerGpuTimers | 0 | src/core/main.cpp:4761 | 0 | OK | Equals default. |
| ps2Modulate | 0 | src/core/main.cpp:3922 | 0 | OK | PBR pipeline. |
| ps2ModulateBuilding | 0 | src/core/main.cpp:3970 | ps2ModulateGlobal (0) | OK | Follows global. |
| ps2ModulateGrass | 0 | src/core/main.cpp:4089 | ps2ModulateGlobal (0) | OK | Follows global. |
| qualityPreset | 3 | src/core/main.cpp:3743 | 3 (non-legacy) | OK | ULTRA. |
| radiosity | Shader | src/core/main.cpp:4206 | `""`→1 (Shader) | OK | Equals default. |
| radiosityAO | 1 | src/core/main.cpp:4311 | 0 | OK | Explicit on; strength is the default 0.5. |
| radiosityAOStrength | 0.5 | src/core/main.cpp:4312 | 0.5 | OK | Equals default. |
| radiosityEnable | 1 | src/core/main.cpp:4310 | `legacy?1:0` → 0 | OK | Explicit on for a non-legacy INI. |
| radiosityFilterPasses | 2 | src/core/main.cpp:4213 | 2 | OK | Equals default. |
| radiosityIntensity | 35 | src/core/main.cpp:4215 | 0x23 = 35 | OK | Exact default. |
| radiosityRenderPasses | 4 | src/core/main.cpp:4214 | 1 | OK | Within menu range [0..8] (debugmenu_ui.cpp:3187); quality choice. |
| ragdollEnable | 1 | src/core/main.cpp:4363 | `legacy?0:1` → 1 | OK | Equals non-legacy default. |
| reflectionMode | Full | src/core/main.cpp:4035 | `""`→3 (Full) | OK | Equals default. |
| reflectionMsaaLevel | 0 | src/core/main.cpp:4714-4716 | 0 | OK | Only 2/4/8 survive the clamp. |
| reflectionOverrides | 0x0 | src/core/main.cpp:4037 | readhex→0 | OK | No per-field pin. |
| rgb1Mult | 1.0 | src/core/main.cpp:4182 | 1.0 | OK | Neutral; overrides ULTRA 0.88. |
| rgb2Mult | 1.0 | src/core/main.cpp:4183 | 1.0 | OK | Neutral; overrides ULTRA 0.92. |
| rwFixesEnable | 1 | src/core/main.cpp:4718 (use: coronaShield.cpp:2007, spriteFlushShield.cpp:1081) | 1 | OK | Equals default; gates both fix installers. |
| shadowContractEnable | 0 | src/core/main.cpp:4699 (use: shadowContract.cpp:1416) | 0 | OK | Install skipped, as default. |
| skidmarkAlphaFix | 1 | src/core/main.cpp:4647 (use: main.cpp:2099) | 1 | OK | Equals default. |
| skinEnhanceEnable | 0 | src/core/main.cpp:4457 (use: chars_render.cpp:188,270) | `legacy?0:c->skinEnhanceEnable` (ULTRA 1) | SUSPICIOUS | Off while hairEnhanceEnable=1 and all skin* params sit at ULTRA values ⇒ likely unintended asymmetry. |
| skinSSSStrength | 0.3 | src/core/main.cpp:4443 | 0.3 (ULTRA) | OK | Inert while skinEnhanceEnable=0. |
| skinSpecularPower | 24.0 | src/core/main.cpp:4441 | 24.0 (ULTRA) | OK | Inert while skinEnhanceEnable=0. |
| skinSpecularStrength | 0.2 | src/core/main.cpp:4442 | 0.2 (ULTRA) | OK | Inert while skinEnhanceEnable=0. |

## Counts

- Keys audited: **90**
- OK: **77**
- SUSPICIOUS: **11**
- DEAD: **2** (`ivCurves`, `ivSaturation`)
- WRONG-DEFAULT: **0**

## Top 3 suspicious keys

### 1. `ivVignetteRadius = 1.411000` (with the whole iv* block)
Path: `skygfx.ini:165` → `readIniFile` `src/core/main.cpp:4340`
`c->ivVignetteRadius = readfloat(cfg.get("SkyGfx","ivVignetteRadius",""), c->ivVignetteRadius);`
→ consumed by `DrawIVGrade` in `src/render/postfx.cpp:4754` (`config->ivVignetteRadius` uploaded, no clamp at the read site; menu range is 0..2 at `debugmenu_ui.cpp:3322`).
Why: ULTRA seeds 0.70; 1.411 is 2× that. The shader does `rcp(radius)`, so >1 weakens the vignette instead of strengthening it. `ivMode = 0` means the whole block is currently inert, which points at values copied from a different (IV-grade) configuration. Same block: `ivBloomIntensity = 0.795` (default 0.05), `ivVignetteIntensity = 0.602` (0.15), `ivExposure = 0.982` (2.5), `ivGamma = 0.783` (1.0).

### 2. `pbrIblAmbientWeight = 1.753000`
Path: `skygfx.ini:191` → `src/core/main.cpp:4368`
`c->pbrIblAmbientWeight = readfloat(cfg.get("SkyGfx","pbrIblAmbientWeight",""), 0.5f);`
→ IBL ambient term in the PBR shaders; menu slider clamps 0..2 at `src/core/debugmenu_ui.cpp:277`.
Why: 3.5× the code default and 87 % of the maximum. On a PBR pipeline (`pipeline = PBR`) this nearly saturates the IBL ambient contribution and can wash out direct-light contrast. No clamp on the read path, so hand-edited INI values above 2.0 would pass through untouched.

### 3. `pipeChainIntensity = 0.808000`
Path: `skygfx.ini:198` → `src/core/main.cpp:4302`
`c->pipeChainIntensity = readfloat(cfg.get("SkyGfx","pipeChainIntensity",""), 0.3f); // was 0.5`
→ then read a **second time** at `src/core/main.cpp:4493` `... readfloat(..., c->pipeChainIntensity);` (harmless only because the first read already stored the INI value).
Why: `pipeChainEnable = 0` (line 197), so the value is inert, yet it is 2.7× the default and was clearly tuned with the chain on. The duplicate read site is also a maintenance hazard: changing the default at 4302 does not change the effective fallback order at 4493.

## Notes
- Both DEAD keys are IV-grade fields with reserved mask bits only: `postfx.cpp:4514-4515` (`IVG_SATURATION`, `IVG_CURVES`) and `postfx.cpp:4489-4490`; `debugmenu_ui.cpp:3317` already labels ivCurves "[dead]".
- `motionBlurRadial = 0.965` / `motionBlurSpeedFactor = 1.902` are borderline top-3: 0.965 is near the 1.0 clamp and 1.902 is above the menu range, both inert while `motionBlurEnable = 0`.
- No WRONG-DEFAULT found in this range; the only default-intent mismatches are soft (profile default 1 at `main.cpp:4760`, height-fog fields documented in `skygfx.h:655-659` but zero-initialised and sanitised at `postfx.cpp:11107-11110`).
