# PARITY-7: off-state parity evidence

Static audit of `skygfx_plus_expIV` (this tree), read-only pass. Line numbers are
from the audited snapshot (2026-12-20); the working tree is shared and line
numbers drift, so every claim also quotes the code text.

Question under test:

> "With all toggles off the mod is basically vanilla" and "people can mix and
> match without breakage".

## Method and classification

1. Every INI key was taken from `readIniFile()` (`src/core/main.cpp`), which is
   the single parser shared by `readIni`, `reloadAllInis` and `loadConfigFile`.
2. Each key was traced to its consumer (`rg <field> src`), then the consumer's
   OFF branch was read.
3. Classes:
   - **VANILLA-EXACT (VA)** - OFF restores the original function/state, or the
     hook re-executes the original instruction. No residual change.
   - **HARMLESS-EXTRA (HE)** - OFF still runs wrapper code (hook installed,
     texture/RT copy, logging, an upload of a neutral constant) but produces no
     visible change versus vanilla.
   - **STILL-MODIFIES (SM)** - OFF still changes rendering or game behaviour:
     forced render state, a replaced function that does not call the original,
     different math, or a vanilla effect deliberately removed.
   - **INERT** - the key is read/saved but has no renderer consumer in this
     tree; ON and OFF are identical.
   - **CORE** - not an on/off toggle (pipe/pipeline selection). Always active.

For toggles that live *inside* an always-custom pipe (PBR/PS2/Modern), the
classes are "baseline-relative": VA means the toggle's own contribution is fully
removed with no side effect, not that the frame becomes vanilla PC.

## 0. What no toggle can turn off (the always-on core)

These are installed unconditionally in `DllMain` (`main.cpp:5579-5714`) and are
the reason "all toggles off" cannot be literally vanilla:

| Always-on item | Evidence | Effect |
|---|---|---|
| Building/vehicle custom pipe hooks | `main.cpp:5432-5438` (`if(iCanHasbuildingPipe) hookBuildingPipe();`) plus the callbacks' entry contract `buildingPipe.cpp:2892-2920`, `vehiclePipe.cpp:4479` (forces ZWRITE TRUE and `pipeForceAlphaBlock()` on entry, restores on exit) | Every building/vehicle draw goes through the custom switch, which forces and restores state per callback |
| Ped span entry contract | `chars.cpp:1260-1289` (`RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, TRUE)` ... `pipeForceAlphaBlock();`) | Forces depth trio + alpha block for every ped span, independent of ped toggles |
| PBR ambient math | `pipelinecommon.cpp:256-258` (`out = tc * mult * 0.85f`), `:268-269` zero guard, `:277-278` `LiftAmbientToFloor(out, ambientFloor)` | Timecycle ambient is multiplied by 0.85 and floored at `ambientFloor` (default 0.10) for every PBR draw |
| Default pipeline is PBR | `main.cpp:3358-3367` (`"" -> PIPELINE_PBR`), `postfx.cpp:5199-5200` (`if(pipeline == PIPELINE_PBR) colorFilter = MODERN`) | PBR building/vehicle shaders + Modern tonemap are the default; `colorFilter` is forced |
| Colour-filter hook | `main.cpp:5657` `InjectHook(0x704D1E, ColourFilter_switch)` | Replaces the whole postfx colour-filter routine |
| Postfx tail hook | `main.cpp:5645` `InterceptCall(... CPostEffects__Render_hook ...)`; body `main.cpp:2259-2269` runs `effectsForceAlphaBlock` (gated by `effectsAlphaBlock`, default 1) and `pipeApplyWorldBaseline` (gated by `stateBaselineEnable`, default 1) | State repair after every frame's postfx |
| Sprite colour wrapper | `main.cpp:5676` `InjectHook(0x700B6B, CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect)`; body `main.cpp:1586-1634` recomputes r/g/b (saturating) | Point-light sprites use rewritten colour math |
| Material callback replacement | `main.cpp:5392` `Patch(0x5DAEC8, setTextureAndColor)`; body `main.cpp:1239-1265` | Grass/building material colour is computed by the mod's callback |
| Alpha-ref 140 skip | `main.cpp:5618` `InjectHook(0x553AD1, 0x553AE5, PATCH_JUMP)` | Jumps over the PC alpha-ref write |
| Dual-pass alpha force on transparent draws | `main.cpp:243-246` (`}else if(!zwrite){ setAlphaTestTwoLayer(ALWAYS, alpharef); ... restore }`) | With `dualPass*=0`, any draw with ZWRITE off still runs with alpha test forced to ALWAYS for that draw |
| Cloud render wrapper | `main.cpp:5437-5438` intercepts both `CClouds::Render` call sites; body `main.cpp:2580` calls `effectsForceAlphaBlock("Clouds")` **before** the `cloudRenderFix` gate | Clouds get an alpha block even with `cloudRenderFix=0` (unless `effectsAlphaBlock=0`) |
| Water draw interception | `main.cpp:5496-5499` (4 call sites) | Water goes through the hook; falls through to the original only when the gate fails |
| Mirror span | `mirrorPass.cpp:760-839`: `pipeEnterCullMode()`, depth snapshot, `MirrorPass_ForceFFP()` are before the `mirrorDistortionFix` gate at `:868` | With the fix off, the vanilla blit still runs inside an FFP/depth/cull span |
| Corona blend force | `coronaShield.cpp:211-230`: "INI spriteStateShield=0 skips ONLY this four-state normalisation; the blend/ZWRITE force above always runs" | Corona draws always get blend/ZWRITE forced |
| `normalmap_init()` | `main.cpp:5369-5370`; installs the `0x53D903` interception unconditionally (`normalmap.cpp:549-567`) | Hook installed even when normal maps are off (pass-through) |

Verdict on this section alone: a build with every feature key at 0 still runs
custom pipes, a forced colour-filter/tonemap, ambient reshaping and a set of
state-repair wrappers. It is **not** vanilla PC.

## 1. Toggle inventory and OFF-path classification

Defaults: "fresh" = no INI, `qualityPreset` defaults to 3 (ULTRA), so preset
values apply; "legacy" = `legacyCompat` auto-detected (see section 5), which
skips the preset (`qualityPreset` default -1) and turns most modern features
off. `Config configs[10]` is zero-initialised, so keys whose default is
`c->field` inherit 0 unless the preset set them.

### A. Pipeline / pipe selection (CORE, not on/off)

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `pipeline` | PBR | -1 (derived from pipes) | No "off": `pipeline>=0` maps to building/vehicle/filter (`main.cpp:3394-3412`); `derivePipelineFromPipes` re-derives from the actual pipes every frame (`main.cpp:578-684`) | CORE |
| `qualityPreset` | 3 (ULTRA) | -1 (no preset) | `switch(preset)` skipped for -1 (`main.cpp:3433`) | CORE |
| `buildingPipe` | PBR (3) | PS2 (0) | Not a toggle; selects the callback in `buildingPipe.cpp:2923-2935` | CORE |
| `vehiclePipe` | Modern (10) | PS2 (0) | Not a toggle; `vehiclePipe.cpp:4481+` switch | CORE |
| `colorFilter` | Modern (8) | PC (2) | Not a toggle; forced to Modern under PBR (`main.cpp:3805-3813`, `postfx.cpp:5199`) | CORE |
| `pipelineOverride` | -1 | -1 | -1 = no force (`main.cpp:3372-3375`) | VA |
| `explicitBuildingPipe` | -1 | -1 | -1 = no force | VA |
| `ivMode` | 0 (1 if pipeline GTAIV) | 0 | `DrawIVGrade` returns (`postfx.cpp:3663`); building IV swap needs `ivMode || buildingPipe==GTAIV` (`buildingPipe.cpp:1306`) | VA |

### B. Modulation / dual pass

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `ps2Modulate` (global) | 0 | 0 | `colorScale = ps2ModulateBuilding ? 1.95 : 1.0` (`buildingPipe.cpp:1266, 2422`) | VA |
| `ps2ModulateBuilding` | global | global | same as above | VA |
| `ps2ModulateGrass` | global | global | `if(config->ps2ModulateGrass)` binds grass PS/colour (`main.cpp:743-747`); else default callback | VA |
| `dualPass` (global) | 0 | 0 | Feeds per-asset defaults (`main.cpp:3564, 3612-3613, 3627, 3731-3732, 3745-3746`) | VA |
| `dualPassBuilding` | 1 (ULTRA) | 0 | `D3D9RenderDual(0, ...)` still hits the `!zwrite` branch that forces ALPHAFUNC=ALWAYS for the draw (`main.cpp:243-246`) | **SM** (transient, restored) |
| `dualPassVehicle` | 1 (ULTRA) | 0 | same `D3D9RenderDual` path | **SM** (transient) |
| `dualPassDefault` | 1 (ULTRA) | 0 | same `D3D9RenderDual` path | **SM** (transient) |
| `dualPassPed` | 1 (ULTRA) | 0 | same `D3D9RenderDual` path | **SM** (transient) |
| `dualPassGrass` | 1 (ULTRA) | 0 | `else pipe = RxPipelineExecute(pipe, atomic, 1)` (`main.cpp:795-796`); grass callback itself clean | VA |
| `zwriteThreshold` / `Grass` / `Ped` | 128 | 128 | Only read inside the dual branch (`main.cpp:226-229`) | VA |

### C. Detail maps / noise

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `detailMaps` | 1 (ULTRA) | 0 | `if(!terrainSplatPS || !config->detailMaps) return;` (`buildingPipe.cpp:1115`); `if(detailMaps && texinfo->detail)` (`:1152`) | VA |
| `stochastic` / `stochasticTexturing` | 1 (ULTRA) | 0 | Stochastic shader variant only selected when `texinfo->stochastic && config->stochastic` (`buildingPipe.cpp:1147, 1156`) | VA |
| `noiseDetail` | 0 | 0 | Chooses blue-noise channel vs white (`utilitynoise.cpp:306`) | VA |

### D. Building PBR terms

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `bldEnvReflect` | 1 | 1 | Shader constants zeroed: `bldEnvP[4] = { bldEnvReflect?1:0, envWeight, skyRefl, 0 }`, `skyRefl = bldEnvReflect && ... ? bldSkyReflect : 0` (`buildingPipe.cpp:2639-2641`); env path skipped at `:2588` | VA |
| `bldSkyReflect` | 0.15 | 0.15 | 0 -> sky reflection term 0 (`buildingPipe.cpp:2639-2640`) | VA |
| `buildingPBRWetGGX` | 1 | 1 | `en = (buildingPBRWetGGX && !gRenderingSpheremap) ? 1 : 0` (`buildingPipe.cpp:2451`); wet block skipped at `:2194` | VA |
| `pbrIblAmbientWeight` | 0.5 | 0.5 | 0 uploads `iblAmbient = {0,0,0,0}` (`buildingPipe.cpp:2342`) - comment: "Set 0 to reproduce the previous look" | VA |
| `depthPrepassEnable` | 0 | 0 | Prepass skipped (`buildingPipe.cpp:2724`, `postfx.cpp:5835-5839`) | VA |

### E. Vehicle PBR terms

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `vehPBRLayers` | 255 | 255 | Bitmask 0 uploaded to c46.x (`vehiclePipe.cpp:3611, 3894`); shader layers all off. Degrades to an unlit/black paint, no crash | VA (mask is the feature) |
| `vehEnvIntensity` | 1.0 (clamped <=0.4) | 0.4 | 0 with `vehEnvStrengthMode=1` multiplies Fresnel coverage by 0, body intact (`vehiclePipe.cpp:2880` region; `main.cpp:3682-3683` clamp) | VA |
| `vehEnvFallback` | 1 | 1 | 0 = legacy env path (can darken when env missing; the comment at `skygfx.h:698-704` documents it) | VA (deliberate legacy model) |
| `vehEnvStrengthMode` | 1 | 1 | 0 = legacy strength scaling (darker at low intensity) | VA |
| `vehEnvMask` | 1 | 1 | 0 = no CarReflectionMask modulation | VA |
| `vehWetEnv` | 1 | 1 | 0 = wet boost folded as 0 (`vehiclePipe.cpp:3972` region) | VA |
| `vehEnvGlint` | 0 | 0 | 0 = no glint | VA |
| `vehChromeEnvThreshold` | 0 | 0 | 0 = no chrome promotion (`main.cpp:3687`) | VA |
| `vehAutoChrome` | 1 | 1 | 0 = never frame-name chrome | VA |
| `envShininessMult` / `envSpecularityMult` / `envPower` / `envFresnel` | 1/1/128 (ULTRA) or 20/0.4 | 1/1/20/0.7 | Knobs uploaded to the env cb; no branch. `envPower` clamped [1..128] only when `!legacyIni` (`main.cpp:3668`); `envFresnel` clamped [0..0.4] only when `!legacyCompat` (`main.cpp:354-358`) | VA |
| `leedsShininessMult` / `neoShininessMult` / `neoSpecularityMult` | 1 | 1 | Multipliers only | VA |
| `envMapSize` / `envMapFarClipMult` / `envMapUseLODs` | 512 / 2.0 / 0 | 256 / 1.0 / 0 | Raster size / clip only; OFF-ish default | VA |
| `reflectionMsaaLevel` | 0 | 0 | 0 = single sample (`envmap.cpp:220`) | VA |

### F. Ambient / timecycle / tonemap

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `ambientNightClamp` | 1 | 0 | `if(!ambientNightClamp && !ambientClampEnable) return;` (`pipelinecommon.cpp:166-167`) | VA for this term |
| `ambientClampEnable` | 0 | 0 | same gate (`pipelinecommon.cpp:166`) | VA |
| `ambientFloor` | 0.10 | 0.10 | `LiftAmbientToFloor(out, config ? config->ambientFloor : 0)` runs unconditionally for exteriors (`pipelinecommon.cpp:277-278`); only 0 disables. **Default is on** | **SM** (default on, not off) |
| `ambientMult` | 1 | 1 | No renderer consumer (only read/save/menu) | **INERT** |
| `altTimecycEnable` | 0 | 0 | `if(!config || !config->altTimecycEnable) ... vanilla ambient` (`weather.cpp:485-489`) | VA |
| `pbrAmbientFloor` | 0 | 0 | `if(config && pbrAmbientFloor > 0)` (`pipelinecommon.cpp:305-308`) | VA |
| `tonemapAutoExposure` | 1 | 0 | Luminance passes only when `tonemapAutoExposure && luminanceReducePS && luminanceAdaptPS` (`postfx.cpp:2435`); tonemap pass still runs | VA (baseline-relative) |
| `tonemapOperator` | 0 | 0 | 0 = built-in filmic; LUT path only when `>0` (`postfx.cpp:2797`) | VA |
| `usePCTimecyc` | 0 | 0 | 0 = PS2->PC conversion of colour-filter inputs (`postfx.cpp:5035-5097`), i.e. **not** the PC timecycle path | **SM** (OFF applies PS2 conversion) |
| `lightningIlluminatesWorld` | 0 | 0 | Extra light only when set (`buildingPipe.cpp:355`) | VA |

### G. PostFX master toggles

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `colorFilterEnable` | 1 | 1 | Early return at `postfx.cpp:5142-5196`: still runs Modern tonemap under PBR (`:5153-5165`), still runs SSS blur (`:5184`), CA/grain if enabled | **SM** |
| `radiosityEnable` | 0 | 1 | `if(!radiosityEnable) return;` (`postfx.cpp:2024-2025`) - the hook replaced the game's Radiosity, so returning **removes** the game effect when it would have run | **SM** (removal) |
| `grainEnable` | 1 | 1 | `Grain_PS2` returns without calling `CPostEffects::Grain` (`postfx.cpp:3164-3165`) - removes the game's grain | **SM** (removal) |
| `doRadiosity` | game value | game value | `if(!doRadiosity) return;` (`postfx.cpp:2076`) - same removal class | **SM** (removal) |
| `vcsTrails` | 0 | 0 | Trails branch not taken (`postfx.cpp:2057`) | VA |
| `ssaoEnable` | 1 (ULTRA) | 0 | `if(!ssaoEnable || !SSAO) return;` (`postfx.cpp:6283-6285`); dispatch also gated `:4945` | VA |
| `ssaoTemporalEnable` | 1 | 0 | History weight 0 (`postfx.cpp:6693`) | VA |
| `ssaoBlurPasses` | 2 | 2 | 0 = no blur loop (`postfx.cpp:6721`) | VA |
| `smaaEnable` | 1 (ULTRA) | 0 | `if(!smaaEnable || !SMAA_Edge ...) return;` (`postfx.cpp:8338-8345`); also releases static resources when off | VA / HE |
| `motionBlurEnable` | 1 (ULTRA) | 0 | `if(!motionBlurEnable || !MotionBlur_Burnout) return;` (`postfx_temporal.cpp:559-561`) | VA |
| `pipeChainEnable` | 0 | 0 | `DrawPipeChain` returns (`postfx.cpp:7724-7728`) and dispatch is gated (`:4967`) | VA |
| `pipeChainReflEnable` | 0 | 0 | Reflection half skipped (`postfx.cpp:7390, 7639, 7779`) | VA |
| `normalBufferEnable` | 1 | 0 | `if(!normalBufferEnable || !NormalBufferShader) return;` (`postfx.cpp:7405-7406`); pipe chain requires it (`:7730`) | VA |
| `velocityBufferEnable` | 1 | 0 | `if(!velocityBufferEnable || !VelocityReconstruct) return;` (`postfx_temporal.cpp:310`). Note: the draw can self-disable the config on failure (`:360` `config->velocityBufferEnable = 0`) | VA |
| `forwardPlusEnable` | 1 | 0 | `if(!forwardPlusEnable){ ... return; }` (`forwardplus.cpp:642-653`); but `PfFrame`, `FpRestoreStage5`, `FpUpdateDebugView` still run (`:630-641`) and `ForwardPlus_SetConstants` writes c45=0 (`:789-800`) | **HE** |

### H. PostFX extra passes

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `heightFogEnable` | 0 | 0 | `if(!heightFogEnable || !HeightFog) return;` (`postfx.cpp:9167`) | VA |
| `godRaysEnable` | 0 | 0 | `if(!godRaysEnable || !GodRays) return;` (`postfx.cpp:9405`) | VA |
| `dofEnable` | 0 | 0 | returns (`postfx.cpp:4462`) | VA |
| `bloomEnable` | 0 | 0 | returns (`postfx.cpp:4542`) | VA |
| `sunShaftsEnable` | 0 | 0 | returns (`postfx.cpp:4399`) | VA |
| `fxaaEnable` | 0 | 0 | returns (`postfx.cpp:4698`); late slot also gated (`:5390`) | VA |
| `caIntensity` | 0 | 0 | `<=0` returns (`postfx.cpp:4626`) | VA |
| `grainIntensity` | 0 | 0 | `<=0` returns (`postfx.cpp:4665`) - the game grain (via `grainEnable`) is a separate lane | VA |
| `postfxDumpDebug` | 0 | 0 | Debug-only logging/dumps (`postfx.cpp:383, 457, 474`) | VA |

### I. Water

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `waterParallaxEnable` | 1 | 0 | Hook calls the original draw (`main.cpp:3064-3071`: "Original function renders AND empties the buffer (vanilla behaviour)"); `waterPipe.cpp:2009` returns | **VA** |
| `waterStyle` / `waterQuality` / `waterWaveHeight` | 0 / 3 / 0 | same | Knobs inside the custom water pipe; only reached when `waterParallaxEnable=1` | N/A (custom water is the feature) |
| `waterFresnelSplit` | 1 | 1 | 0 = legacy lerp composite (`main.cpp:4179`) | VA |
| `waterShoreFoam` | 1 | 1 | `WF_MIX(0)` and foam threshold 0 (`waterPipe.cpp:1433, 1738-1739`) | VA (within custom water) |
| `waterBodyClassify` | 1 | 1 | `bodyOn = false` (`waterPipe.cpp:2140`) | VA |
| `waterRefractionValid` | 1 | 1 | refraction off (`waterPipe.cpp:1849`) | VA |
| `waterCaustics` / `waterSss` / `waterVolume` | 1 | 1 | WF_MIX(0) / branch off (`waterPipe.cpp:1430-1432, 1864-1865`) | VA |

### J. Ped / effects / state-shield lanes

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `transparencyEnable` | 0 | 0 | Hooks only installed when 1 at startup (`main.cpp`: `if(config && config->transparencyEnable)`); runtime gates return (`transparency.cpp:261, 345`) | VA (but see mixed combos) |
| `pedOpaqueContract` | 1 | 1 | Piece skipped, but the entry contract still forces ZWRITE/ZTEST/ZFUNC and alpha block (`chars.cpp:1260-1289`) | **SM** |
| `pedAlphaTestEnable` | 1 | 1 | Same: only the later opaque-contract piece is gated (`chars.cpp:1230-1231`) | **SM** |
| `pedCullMode` | -1 | -1 | -1 keeps the span cull `pipeEnterCullMode()` enforced (`chars.cpp:1244-1256`) | **SM** (pipe contract) |
| `pedTexResync` | 1 | 1 | `if(!pedTexResync) return;` (`chars.cpp:1141-1142`) | VA |
| `moonMaskAlpha` | 1 | 1 | Hook only installed when set (`main.cpp`: `if(config && config->moonMaskAlpha)`); body also re-checks (`:1721, :1746`) | VA |
| `skidmarkAlphaFix` | 1 | 1 | Force and restore share the same gate; original always runs (`main.cpp:1911-1921`) | VA |
| `texAlphaClassify` | 1 | 1 | Classification skipped (`buildingPipe.cpp:2496`, `vehiclePipe.cpp:3923` region) | VA |
| `stateBaselineEnable` | 1 | 1 | Baseline skipped (`postfx.cpp:5505`; `main.cpp:2245-2246, 2267-2268`) | VA |
| `defaultCbShaderHygiene` | 1 | 1 | Unbind skipped ("keeps its pre-port behaviour", `main.cpp:986-991`) | VA |
| `spriteStateShield` | 1 | 1 | Only the 4-state normalisation skipped; blend/ZWRITE force stays (`coronaShield.cpp:211-224`) | **SM** (blend force) |
| `coronaBlendShield` | 1 | 1 | Intercepts not installed when 0 at startup (`main.cpp`: `if(config->coronaBlendShield)`); the `CPostEffects__Render_hook` still applies `effectsForceAlphaBlock` when `effectsAlphaBlock=1` (`main.cpp:2264`) | **SM** (via effects lane) |
| `spriteFlushShield` | 1 | 1 | `if(config && !spriteFlushShield) return;` (`spriteFlushShield.cpp:588`); hooks pass through (`:639, :770`) | VA / HE |
| `effectsAlphaBlock` | 1 | 1 | `if(config && !effectsAlphaBlock) return;` (`main.cpp:2122`) | VA |
| `camRasterRepair` | 1 | 1 | Adoption skipped (`main.cpp:2027`); the probe above still only logs (`:2020-2026`) | HE |
| `rwFixesEnable` | 1 | 1 | Corona/sprite-flush hooks not installed (`coronaShield.cpp:783`, `spriteFlushShield.cpp:798`) | VA |
| `shadowContractEnable` | 0 | 0 | `if(!config || !shadowContractEnable){ ... return; }` (`shadowContract.cpp:275`) | VA |
| `gpuParticlesEnable` | 0 | 0 | `if(!config || !gpuParticlesEnable) return false;` (`particles_gpu.cpp:169`) | VA |
| `profilerEnable` | 1 | 1 | Profiler off; `PfFrame()` still ticks the always-on frame clock (`forwardplus.cpp:630-634`) | HE |
| `diagLevel` | 0 | 0 | Logging verbosity only | VA |

### K. Clouds

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `cloudRenderFix` | 1 | 0 | Wrapper still calls `effectsForceAlphaBlock("Clouds")` before the gate (`main.cpp:2580`); with the gate off it wraps the original in a producer window (`:2588-2598`). Vanilla only if `effectsAlphaBlock=0` too | **SM** (by default) |
| `cloudNoiseFix` ... `cloudZFix` (6 keys) | 1 each | 1 each | Each sub-fix only adds its own piece (`main.cpp:2565-2570`); with `cloudRenderFix=1` the wrapper still saves/restores and alpha-blocks | HE (sub-fix off) / SM (master on) |

### L. Misc world hooks

| Key | Fresh | Legacy | OFF path | Class |
|---|---|---|---|---|
| `normalMapEnable` | 0 | 0 | Attach skipped (`normalmap.cpp:464-465`); the 0x53D903 intercept is still installed but chains (`normalmap.cpp:565`) | **HE** |
| `sunGlare` (`doglare`) | 1 (ULTRA), else 0 | 0 | Naked `doglare` compares `[ecx+12]` then falls through to the vanilla continuation `6ABD04` (`main.cpp:1538-1550`) | VA |
| `neoWaterDrops` | 1 (ULTRA) | 0 | Each hook calls the original first, then gates on the flag (`neoWaterdrops.cpp:189-193, 199-205, 214-220`) | VA |
| `neoBloodDrops` | 0 | 0 | Same pattern | VA |
| `fixPcCarLight` | 0 | 0 | Patches only when 1 (`main.cpp`: `if(fixPcCarLight)`) | VA |
| `coronaZtest` | -1 | -1 | -1 = don't touch (`resetValues`, `main.cpp:326-340`) | VA |
| `pedShadows` / `stencilShadows` | -1 | -1 | Wrapper returns `this->fxQuality` when -1 (`main.cpp:1475-1477, 1497-1499`) | VA |
| `disableClouds` | 0 | 0 | Jump only when 1 (`main.cpp`: `if(disableClouds)`) | VA |
| `disableGamma` | 0 | 0 | Jump only when 1 (`main.cpp`: `if(disableGamma)`) | VA |
| `transparentLockon` | 0 | 0 | Two jumps only when >0 (`main.cpp`: `if(transparentLockon > 0)`) | VA |
| `fixShadows` | 0 | 0 | Patches only when 1 (`main.cpp`: `if(fixShadows)`) | VA |
| `privateHooks` | 0 | 0 | Patches only when 1 (`main.cpp`: `if(privateHooks)`) | VA |
| `forceWindShader` | 0 | 0 | Sets a global only when 1 (`readIniFile`, key `forceWindShader`) | VA |
| `YCbCrCorrection` | 0 | 0 | YCbCr pass only when `m_bYCbCrFilter` (`postfx.cpp:5405`) | VA |
| `infraredVision` / `nightVision` / `grainFilter` | 1 (PC) | 1 | PC path calls the game function (`postfx.cpp:3083-3085, 3121-3123, 3166-3168`) | VA |
| `grassFixPlacement` | 0 | 0 | `fixSeed` re-executes the vanilla `fld [esi+48h]` and jumps back (`main.cpp:1289-1293`) | VA |
| `grassAddAmbient` | 0 | 0 | Material callback still replaced (`main.cpp:1239-1265`) but no ambient add | VA (callback baseline) |
| `grassBackfaceCull` | 1 | 1 | Set to 0 forces CULLNONE during the grass draw and restores (`main.cpp:754-757, 800-801`). The toggle is inverted by name: "0" is the modification | **SM when set 0** (intended) |
| `treeWind` | 0 | 0 | Hook only installed when 1 at startup (`main.cpp`: `if(config && config->treeWind)`) | VA |
| `treeFx` | 0 | 0 | Profile 0 = inert; PS only binds for profile >= 2 (`treeWind.cpp:93, 102-118`) | VA |
| `ragdollEnable` | 1 | 0 | All consumers return (`ragdoll_death.cpp:412, 964, 1171`); `Ragdoll_Init` still ran at startup (`main.cpp:5400-5401`) | HE |
| `grassInstancing` | 0 | 0 | No readers; even 1 only logs "inert" (`main.cpp:1467-1468`) | **INERT** |
| `mirrorDistortionFix` | 0 | 0 | Composite returns false (`mirrorPass.cpp:433-438, 868-877`), but the hook span still forces FFP/depth/cull around the vanilla blit (`:771-839`) | **SM** (wrapper) |
| `reflectionMsaaLevel` | 0 | 0 | 0 = no supersampled reflection (`envmap.cpp:220`) | VA |
| `shadowContractEnable` | 0 | 0 | See J | VA |

### M. Backported config surface with no consumer (INERT)

These are read and saved but never consumed by a renderer in this tree (the
`skygfx.h:794-801` note says the menu may be the only consumer). ON and OFF are
identical, so they cannot break anything - and cannot do anything either.

`unifiedEnable` + the whole `unified*` block (`debugmenu_ui.cpp:2480-2481`:
"32 fields. Zero readers"), `ambientMult`, `hairEnhanceEnable`,
`vegetationEnhanceEnable`, `rwFixesEnable` consumers are startup-only (J),
`gpuParticlesEnable` (gated), `profilerGpuTimers`.

## 2. Summary of STILL-MODIFIES cases (toggles set to 0)

These are the cases where "off" does not mean "vanilla":

1. **`dualPass*` = 0** - `D3D9RenderDual` still forces alpha test ALWAYS on any
   ZWRITE-off draw (`main.cpp:243-246`).
2. **`colorFilterEnable` = 0** - under PBR the Modern tonemap still runs
   (`postfx.cpp:5153-5165`), SSS blur still runs (`:5184`).
3. **`radiosityEnable` = 0 / `doRadiosity` = 0** - the hook returns instead of
   calling the game's radiosity (`postfx.cpp:2024-2025, 2076-2077`), removing
   the vanilla effect where the game would have applied it.
4. **`grainEnable` = 0** - removes the game's film grain
   (`postfx.cpp:3164-3165`).
5. **`pedOpaqueContract` = 0 / `pedAlphaTestEnable` = 0 / `pedCullMode` = -1** -
   the ped span still forces the depth trio, alpha block and cull span
   (`chars.cpp:1241-1289`).
6. **`spriteStateShield` = 0** - corona blend/ZWRITE force still runs
   (`coronaShield.cpp:211-230`).
7. **`coronaBlendShield` = 0** - the `CPostEffects::Render` hook still applies
   the effects alpha block when `effectsAlphaBlock=1` (`main.cpp:2264`).
8. **`cloudRenderFix` = 0** - clouds still get `effectsForceAlphaBlock`
   (`main.cpp:2580`) unless `effectsAlphaBlock=0`.
9. **`mirrorDistortionFix` = 0** - the vanilla mirror blit runs inside an
   FFP/depth/cull span (`mirrorPass.cpp:771-839`).
10. **`usePCTimecyc` = 0** - colour-filter inputs go through the PS2->PC
    conversion (`postfx.cpp:5035-5097`), not the PC values.
11. **`grassBackfaceCull` = 0** - forces CULLNONE for grass (intended, but it
    is a modification "off" by name).
12. **`ambientFloor`** - default 0.10 means the floor is ON out of the box
    (`pipelinecommon.cpp:277-278`); setting 0 is required to turn it off.

## 3. legacyCompat

Detection (`main.cpp:3322-3333`):

```
bool legacyFlag    = INI legacyCompat == "1";
bool legacyFlagOff = INI legacyCompat == "0";
bool legacyMarkersAbsent = pipeline, qualityPreset, forwardPlusEnable,
                           vehEnvIntensity, vehPBRLayers, waterParallaxEnable,
                           legacyCompat are all missing;
legacyIni = iniExisted && (legacyFlag || (!legacyFlagOff && legacyMarkersAbsent));
c->legacyCompat = legacyIni ? 1 : 0;
```

So a pre-existing INI with none of those 7 markers is silently treated as
legacy. A brand-new INI is not (it does not exist when read, `iniExisted` false).

What legacyCompat changes:

| Knob | Non-legacy | Legacy | Evidence |
|---|---|---|---|
| `pipeline` | PBR default | -1 (no pipeline mapping) | `main.cpp:3363` |
| `qualityPreset` | 3 (ULTRA) | -1 (no preset) | `main.cpp:3402` |
| building/vehicle pipe when keys absent | PBR/Modern | PS2/PS2 | `main.cpp:3578-3579, 3599-3600` |
| `envPower` clamp | [1..128] | not clamped | `main.cpp:3637` |
| `envFresnel` default + clamp | 0.4, clamp [0..0.4] | 0.7, no clamp | `main.cpp:3648`, `:354` |
| `vehEnvIntensity` default | 1.0 | 0.4 | `main.cpp:3651` |
| `tonemapAutoExposure` | 1 | 0 | `main.cpp:3680` |
| `motionBlurEnable` | preset value | 0 | `main.cpp:3916` |
| `velocityBufferEnable` | 1 | 0 | `main.cpp:3923` |
| `normalBufferEnable` | 1 | 0 | `main.cpp:3926` |
| `radiosityEnable` | 0 | 1 | `main.cpp:3943` |
| `ragdollEnable` | 1 | 0 | `main.cpp:3967` |
| `ambientNightClamp` | 1 | 0 | `main.cpp:3973` |
| `ssaoTemporalEnable` | 1 | 0 | `main.cpp:4017` |
| `sssPostProcessEnable`, `skin/hair/vegEnhanceEnable` | preset | 0 | `main.cpp:4054-4057` |
| `sssEnable` | 1 | 0 | `main.cpp:4063` |
| `forwardPlusEnable` | 1 | 0 | `main.cpp:4073` |
| `waterParallaxEnable` | 1 | 0 | `main.cpp:4097` |
| `heightFogEnable`, `godRaysEnable` | current | 0 | `main.cpp:3995, 4005` |
| `cloudRenderFix` | 1 | 0 | `main.cpp:3776` |
| `envMapSize`, `envMapFarClipMult` | preset | 256 / 1.0 | `main.cpp:3680, 3688` |
| `envFresnel` clamp | active | skipped | `main.cpp:354` |

Verdict: `legacyCompat=1` is **not vanilla**. It selects the PS2 building and
vehicle callbacks (custom re-implementations), the PC colour filter, and turns
the modern extras off. It is "legacy SkyGFX look", which is the intended
meaning, but the name invites the wrong reading.

## 4. Mixed combinations

Dependencies found (a toggle whose consumer assumes another toggle). "Safe"
means it degrades to a no-op or a documented fallback; "changed" means the
combination silently changes what the user asked for.

| Combination | Behaviour | Safe? |
|---|---|---|
| `pipeChainEnable=1` + `normalBufferEnable=0` | Pipe chain never runs (`postfx.cpp:4967`, `:7730-7734`) | Safe (silent skip) |
| `pipeChainReflEnable=1` + `pipeChainEnable=0` | Reflection half never runs (`postfx.cpp:7390`, `:7639-7640`) | Safe |
| `sssPostProcessEnable=1` + `ssaoEnable=0` (or no depth tex) | SSS blur bails (`chars.cpp:518-519`) | Safe, logged |
| `skinEnhanceEnable=1` + `sssPostProcessEnable=0` | Skin path lives inside the SSS blur, never runs (`chars.cpp:570` after the `:499` bail) | Safe |
| `smaaEnable=1` + `velocityBufferEnable=0` | SMAA temporal resolve disabled (`postfx_temporal.cpp:142`) | Safe |
| `motionBlurEnable=1` + `velocityBufferEnable=0` | Motion blur uses its camera-only path (`postfx.cpp:8889, 9010`) | Safe |
| `waterShoreFoam` etc + `waterParallaxEnable=0` | Water sub-gates unreachable; vanilla water (`main.cpp:3062-3071`) | Safe |
| `vehiclePipe=Modern` + neo car unavailable | Falls back to PS2 callback (`vehiclePipe.cpp:4390-4395` region) | Safe |
| `vehiclePipe=Mobile` + building pipe unavailable | Mobile callback skipped (`vehiclePipe.cpp:4380-4381` region) | Safe (can leave a hole) |
| `vehiclePipe=Env` + missing building/neo | Skipped (`vehiclePipe.cpp:4383-4387` region) | Safe (can leave a hole) |
| `buildingPipe=PBR` + `vehiclePipe=Mobile` | `derivePipelineFromPipes` rewrites vehicle to Modern and colorFilter to Modern (`main.cpp:641-656`) | **Changed** (user's vehicle choice overwritten, by design) |
| `colorFilter=None` + `pipeline=PBR` | Forced to Modern (`main.cpp:3805-3813`, `postfx.cpp:5199-5200`) | **Changed** (intentional) |
| `colorFilterEnable=0` + `pipeline=PBR` | Colour filter bypassed but tonemap still applied (`postfx.cpp:5153-5165`) | **Changed** (not a true bypass) |
| `ivMode=1` + non-GTAIV pipes | Grade runs; vehicle IV branch is inside the GTAIV-ish callbacks (`vehiclePipe.cpp:1427, 1462`); building IV swap only if `ivMode` (`buildingPipe.cpp:1306`) | Partially safe; visual mismatch possible |
| `ivMode` + pipe change | `ivMode` auto-syncs to the pipe family on change (`main.cpp:659-683`) | Safe |
| `transparencyEnable` changed 0->1 at runtime | Hooks were only installed when it was 1 at startup (`main.cpp:5366-5367`) | **Not safe** until restart |
| `coronaBlendShield` changed 0->1 at runtime | Intercepts only installed at startup (`main.cpp:5651-5656`) | **Not safe** until restart |
| `treeWind` / `moonMaskAlpha` changed at runtime | Hooks installed only at startup (`main.cpp:5501-5504`, `5497-5500`) | **Not safe** until restart |
| `effectsAlphaBlock=0` + `coronaBlendShield=0` + `cloudRenderFix=0` | The effects state repair is fully off; wrappers pass through | Safe (closest to vanilla) |
| Multiple INIs (`skygfx1.ini..3.ini`) | `ps2ModulateGlobal`/`dualPassGlobal` are written through the global `config` pointer (`main.cpp:3563-3564`), not through the `c` being parsed; slot 0 ends up with the last INI's globals while each INI's per-asset defaults read the just-written value | **Bug**: cross-INI leakage |

## 5. Verdict

- **"All toggles off = basically vanilla": DISPROVED for the default config.**
  With the shipped default (`pipeline=PBR`), the PBR pipes, the forced Modern
  tonemap, the ambient floor/multiplier and the state-repair wrappers stay
  active no matter which feature keys are 0. The closest achievable state is a
  legacy INI (`pipeline` absent, PS2 pipes) **plus** `ambientFloor=0`,
  `effectsAlphaBlock=0`, `stateBaselineEnable=0`, `cloudRenderFix=0`,
  `mirrorDistortionFix` untouched, `grainEnable=1`, `radiosityEnable=1` - and
  even then the PS2 pipe callbacks and ped/vehicle/corona state forces remain.
- **Individual feature toggles are mostly clean.** The large majority of OFF
  branches are an explicit `if(!flag) return;` or an unmodified original. The
  exceptions are listed in section 2 and are concentrated in the state-repair
  lanes (alpha block, baseline, ped/vehicle/corona spans) and in the
  postfx hooks that replace game functions (radiosity, grain).
- **"Mix and match without breakage": mostly TRUE for crashes, NOT true for
  intent.** All the dependency combinations above degrade to a no-op or a
  documented fallback; none was found to crash. But several combinations
  silently override user choices (PBR pipe lock, forced Modern filter), and
  four toggles only take effect after a restart when enabled at runtime.
- **legacyCompat is a look preset, not a vanilla switch.**

## 6. Capture protocol

Purpose: verify each STILL-MODIFIES case in-game. Use the same save, same
interior/exterior spot, same time of day and weather, HUD off, fixed camera
(no movement), one screenshot per variant with `pipeline` and all unrelated
keys identical.

### INI variants

A one-key-per-line template for the "all off" variants (anything omitted keeps
its default; every value here is a boolean master or a master that gates a
family):

```ini
[SkyGfx]
; V1 legacy floor: pipeline absent, legacyCompat=1
legacyCompat=1
buildingPipe=PS2
vehiclePipe=PS2
colorFilter=PC
ambientFloor=0
effectsAlphaBlock=0
stateBaselineEnable=0
cloudRenderFix=0
; V2 all-off PBR: pipeline=PBR instead of legacyCompat/buildingPipe/vehiclePipe
; pipeline=PBR
ssaoEnable=0
smaaEnable=0
motionBlurEnable=0
pipeChainEnable=0
pipeChainReflEnable=0
normalBufferEnable=0
velocityBufferEnable=0
forwardPlusEnable=0
waterParallaxEnable=0
sssEnable=0
sssPostProcessEnable=0
skinEnhanceEnable=0
heightFogEnable=0
godRaysEnable=0
dofEnable=0
bloomEnable=0
sunShaftsEnable=0
fxaaEnable=0
caIntensity=0
grainIntensity=0
colorFilterEnable=1   ; keep 1 for the "does OFF still filter?" test, set 0 for the bypass test
radiosityEnable=0
grainEnable=1         ; keep 1 to see the game grain; 0 to prove the hook removes it
ivMode=0
vcsTrails=0
normalMapEnable=0
ragdollEnable=0
treeWind=0
treeFx=0
grassInstancing=0
mirrorDistortionFix=0
shadowContractEnable=0
```

| Variant | Purpose | Key content |
|---|---|---|
| **V0 - vanilla reference** | ground truth | rename `skygfx.asi` away (no mod). Capture the same shots. |
| **V1 - legacy floor** | closest-to-vanilla mod state | `pipeline` absent, `buildingPipe=PS2`, `vehiclePipe=PS2`, `colorFilter=PC`, `ambientFloor=0`, `effectsAlphaBlock=0`, `stateBaselineEnable=0`, `cloudRenderFix=0`, every other boolean 0, `qualityPreset` absent, `legacyCompat=1` |
| **V2 - all-off PBR** | shipped default with features 0 | `pipeline=PBR`, `qualityPreset` absent, every boolean 0, `ambientFloor=0` |
| **V3 - V2 + ambientFloor default** | isolate the ambient floor | V2 but `ambientFloor=0.10` |
| **V4 - V2 + effectsAlphaBlock=1** | isolate the effects alpha lane | V2 but `effectsAlphaBlock=1` |
| **V5 - single-toggle isolation** | one row at a time | V1 with exactly one key set to the value under test |

### Shots and expected tells

| Case | Variant | Scene | What to compare |
|---|---|---|---|
| colourFilterEnable bypass still tonemaps | V2 (`colorFilterEnable=0`) vs V2 with `colorFilterEnable=1` vs V0 | same sunlit street | The bypass frame must still be gamma/tonemap-encoded (not raw linear) and the log must show `[PostFX] ColourFilter_switch BYPASSED`; if the bypass frame matches V0's encoding while the log says BYPASSED, the tonemap did not run (contradiction to prove/disprove) |
| ambient floor | V2 vs V3 vs V0 | dark alley at 00:00 | Mean luminance of a wall patch; V3 must be brighter than V2, both above V0 |
| dual-pass alpha force | V5 `dualPassVehicle=0` vs 1 | rotor/alpha-tested vehicle part | Jagged edges / missing triangles if the forced ALWAYS test changes the draw |
| ped span contract | V5 `pedOpaqueContract=0` `pedAlphaTestEnable=0` `pedCullMode=-1` | CJ close-up, transparent clothing | Alpha fringes / cull differences vs V0 |
| corona blend force | V5 `spriteStateShield=0` `coronaBlendShield=0` `effectsAlphaBlock=0` | night street lamp glare | Corona shape/alpha vs V0 and vs default |
| grain removal | V5 `grainEnable=0` | any dark scene | Grain must be gone (proves the hook suppresses the game grain) |
| radiosity removal | V5 `radiosityEnable=0` `doRadiosity=1` `radiosity=Shader` | outdoor noon | The radiosity bounce glow should disappear vs `radiosityEnable=1` |
| cloud wrapper | V5 `cloudRenderFix=0` `effectsAlphaBlock=1` vs both 0 | sky with sun | Sun/corona square or alpha difference between the two |
| mirror span | V5 `mirrorDistortionFix=0` | mirror in a shop | Mirror content vs V0 (wrapper forces FFP during the blit) |
| water fallback | V5 `waterParallaxEnable=0` | beach, looking down | Water must match V0 exactly if the fallthrough is truly vanilla |
| PBR pipe baseline | V1 vs V0 | any street | Remaining differences are the irreducible PS2-pipe + state-force baseline |

### Log receipts

Run each variant with `diagLevel=0` and grep `skygfx_dbg.log` for:
`[PostFX] ColourFilter_switch BYPASSED`, `[PostFX] DrawSSAO bailing`,
`[PipeChain] skip`, `[water] gate failed`, `[MirrorPass] gate`,
`[CloudShield]`, `[PedAlphaTest] enabled`, `[Config] pipeline re-derived`.

A variant whose log shows the expected `... off` line while the screenshot
differs from V0 is the proof that the OFF path still modifies.

## 7. Caveats

- This is static evidence plus code reading; no in-game capture was run in this
  pass. Classifications marked SM are code-provable (forced state / no original
  call); VA rows assume the restore paths are correct, which the code comments
  document but hardware must still confirm.
- Line numbers were current at the audit snapshot; the tree is shared and
  drifts. Each row quotes the identifying code so it can be re-located.
- The largest unverified surface is `pipelinecommon.cpp` state baselines and
  the D3D9 driver-cache repair paths: they intentionally force state and
  restore it, so they are "SM transient" by construction.
