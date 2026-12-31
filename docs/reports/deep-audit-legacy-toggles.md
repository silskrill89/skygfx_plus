# DA9 - Legacy toggles / mix-and-match promise audit

**Task**: verify that with every SkyGFX feature OFF the render is exactly vanilla
(plus explicitly enabled fixes), that every fix is individually togglable, and
that a "vanilla" profile is reproducible.

**Snapshot**: started 2026-12-20T20:14:22Z, finished 2026-12-20T20:39:27Z (UTC).
git HEAD `24d911a`, working tree dirty. The tree was being edited while this
audit ran: `src/core/presets.cpp` grew from 146 to 418 lines mid-audit (the
`Vanilla` / `Vanilla+QoL` presets were added). Everything below reflects the
files as read in that window; re-check line numbers before acting.

**Method**: read `readIniFile` (`src/core/main.cpp:3315-4584`), `Config`
(`src/skygfx.h:308-908`), `resetValues`/`refreshIni`/`derivePipelineFromPipes`
(`main.cpp:288-730`), the hook install sites (`main.cpp:5330-5794`),
`presets.cpp`, and every named consumer of the audited toggles; then a
machine-assisted cross-reference of all 474 field names against all of `src/`
(comments and menu rows excluded). No code was modified.

**Verdict: the mix-and-match promise does NOT hold as a code-path guarantee.**
It holds per-feature for the toggles that have a gate, but there is no master
OFF, the default profile is ULTRA (not vanilla), and a set of always-on patches
survives any INI.

---

## Definitions

| Class | Meaning |
|---|---|
| **LEGACY-SAFE** | The key gates every consumer; OFF reproduces the pre-feature (vanilla or pre-fix) code path. Runtime-switchable unless noted. |
| **OFF-LEAK** | The key exists but OFF leaves part of the same feature running. |
| **NO-TOGGLE** | The behaviour runs with no key at all (always-on), or the feature has no OFF value. |
| **DEAD-KEY** | The key is parsed/saved (and often menu-editable) but no renderer consumer reads the value in this tree. |

---

## 1. Inventory

- **284 distinct INI keys** are read by `readIniFile` (276 `[SkyGfx]`, 4 `[Ped]`,
  2 `[Core]`, 1 `[Effects]`, 1 `[General]`). Full list with defaults: Appendix A.
- `Config` has ~470 declarator names (incl. multi-name declarations and
  padding fields). **226 Config fields have no by-name consumer** outside
  `readIniFile` / `saveConfigTo` / the menu (see §4).
- **76 keys default ON** in a non-legacy INI (values `1` or `x : 1`), plus
  `qualityPreset` which defaults to 3 (ULTRA). 48 keys default explicitly to 0.

### Mechanical survey of the 284 keys

| Mechanical class | Count | Meaning |
|---|---|---|
| GATED | 155 | the field appears in a conditional at a named consumer |
| VALUE-ONLY | 76 | only ever consumed as a value (scalar tuning, or an enable read without a branch) |
| DEAD-KEY | 25 | 11 with no consumer + 14 write-only (see §4) |
| UNMAPPED | 28 | selectors (`pipeline`, `buildingPipe`, ...), init-time gates (`fixShadows`, `disableClouds`, ...), aliases |

GATED is a mechanical signal, not proof of vanilla restoration; the fix family
in §3 was verified by hand.

---

## 2. The three ways "all OFF" still is not vanilla

### 2.1 There is no master OFF for the base renderer (NO-TOGGLE)

`hookBuildingPipe()` and `hookVehiclePipe()` are called unconditionally when
their capability flags are set (`main.cpp:5372-5379`), and
`iCanHasbuildingPipe` / `iCanHasvehiclePipe` are initialised `true`
(`main.cpp:53-54`) and are **never set false anywhere** in `src/`. The
`pipeline` enum has no "vanilla/None" value (`skygfx.h:224-233`): every value
PBR/PS2/Xbox/Mobile/GTAIV is a SkyGFX replacement renderer. So even
`pipeline=-1` (legacy INI) still runs SkyGFX building/vehicle callbacks
(PS2 emulation), not the stock SA PC pipeline.

### 2.2 Always-on exe patches with no INI key (NO-TOGGLE)

Installed in `DllMain` before any config is read (`main.cpp:5553-5734`) or in
`InjectDelayedPatches` with no gate:

| # | Patch | Site |
|---|---|---|
| 1 | VS composed-transform matrix fix | `InjectHook(0x7646E0, _rwD3D9VSGetComposedTransformMatrix)` |
| 2 | Default render callback replaced | `0x7491C0 -> myDefaultCallback`, `0x756DFE -> rxD3D9DefaultRenderCallback_Hook` |
| 3 | Dual-pass injected into PC vehicle pipe | `0x5D9EEB D3D9RenderDefault_DUAL`, `0x5D9EFB D3D9RenderBlack_DUAL` |
| 4 | Upgrade-part vehicle pipe | `InjectHook(0x4C88F0, 0x5DA610)` |
| 5 | Alpha-ref 140 skip | `InjectHook(0x553AD1, 0x553AE5)` |
| 6 | **PS2 RNG replaces the game RNG** | `0x42453B`, `0x42454D`, `0x44E82E`, `0x44ECEE`, `0x5A3C75/0x5A3CB9/0x5A3CDB/0x5A3CF2/0x5A3476/... -> ps2rand`, `ps2srand` at `0x5A3C7D/0x5A3DFB` |
| 7 | Multi-pass draw distance x1000 | `Patch<float*>(0x73290A+2, &multipassMultiplier)` |
| 8 | Visibility dot-product checks NOPed | `0x733313`, `0x73405A`, `0x733403`, `0x73431A`, `0x73444A` |
| 9 | Grass close/far -> PS2 78.0 | `Patch<float>(0x5DDB3D+1, 78.0f)` |
| 10 | Water colour multiplier NOPs | `Nop(0x6E716B, 6)`, `Nop(0x6E7176, 6)` |
| 11 | Camera plane patches | `Patch(0x553C7D+2, &zoffset)`, `Nop(0x553C78/0x553C9A/0x553CD1/0x553CEC, 5)` |
| 12 | Mirror distance 216.1 | `0x726516/0x726534/0x726552/0x726570 + 6` |
| 13 | Tag manager render hooks | `InterceptCall` at `0x534335`, `0x4C4412`, `TagRenderCB` at `0xA9AD78` |
| 14 | Point-light fog sprite wrapper | `InjectHook(0x700B6B, CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect)` |
| 15 | PostFX hooks always installed | `0x704D1E ColourFilter_switch`, `0x704D5D/0x704FB3 Radiosity`, `0x704D48 DarknessFilter_fix`, `0x704F4B/0x704F59/0x704EDA/0x704EE8/0x705078/0x705091` vision+grain, `0x53EBE9 DrawFinalEffects` |
| 16 | Skidmarks hook | `InterceptCall(..., CSkidmarks__Render, 0x53E175)` |
| 17 | Corona/effects window machinery | `CoronaWindow_InstallHooks()` (`main.cpp:5732`), gated only by `rwFixesEnable` |
| 18 | Sprite-flush shield install | `SpriteFlushShield_InstallHooks()` (`main.cpp:5336`), gated only by `rwFixesEnable` |
| 19 | **Sun corona/core/streak scaling always applied** | `Weather_ApplySunConfig()` (`weather.cpp:294-307`), called from `main.cpp:1963`; no enable key, defaults 0.4/0.6/0.5/0.6, neutral is 1.0 |
| 20 | Water pipe interception (4 call sites) | `main.cpp:5469-5473` (falls back to the original draw when the pipe is off - see §3) |

Items 6, 7, 8, 9, 10, 11, 12 and 19 change visible game behaviour with every
feature key at 0. Item 6 (PS2 RNG) changes gameplay-relevant randomness
globally - it is the strongest single counterexample to "all OFF = vanilla".

### 2.3 The default profile is not vanilla

`qualityPreset` defaults to `3` (ULTRA) when the key is absent in a non-legacy
INI (`main.cpp:3402`), and `pipeline` defaults to `PBR`
(`main.cpp:3354-3363`). The ULTRA case (`main.cpp:3501-3560`) sets, among
others: SSAO on, SMAA on, motion blur on, SSS post-process on, skin/hair/
vegetation enhancement on, detail maps on, stochastic texturing on, all
dual-pass modes on, sun glare on, neo water drops on, env map 512, env far clip
2.0, IV grade (desaturation 0.15, saturation 0.3, curves 1, vignette 0.15,
bloom 0.05, exposure 2.5), env Fresnel 0.4, rgb multipliers. The fresh-INI
writer also persists `pipeline=PBR` and `qualityPreset=3` (`main.cpp:4372-4373`).

`qualityPreset` has **no "none" value**: every case 0-3 sets a bundle of
features. Case 0 (LOW) still forces `colorFilter=PS2` and a pipe pair. Only
`legacyCompat` (pipeline=-1, preset=-1) leaves the preset block out entirely.

### 2.4 The Vanilla preset exists but is unreachable

`ApplyVanillaBaseline()` (`presets.cpp:176-366`) explicitly resets every visual
toggle, and `PRESET_VANILLA` / `PRESET_VANILLA_QOL` are in `GamePreset`
(`skygfx.h:278-286`) and `presetConfigs`. However, as of this snapshot:

- The INI key `gamePreset` is **display-only**: `main.cpp:4055-4056` reads it
  into `config->preset` ("Style combo display only"); `ApplyPreset` is not
  called at load.
- The menu's Style combo has only `{ "PS2", "Xbox", "PC", "Custom Maxed" }`
  (`debugmenu_ui.cpp:4135-4150`) and the preset buttons are
  PS2/Xbox/PC/IV/Modern (`:4154-4168`). No row references `PRESET_VANILLA`.
- `rg PRESET_VANILLA src` matches only `skygfx.h` and `presets.cpp`.

So a user cannot select the Vanilla preset. Even when applied by code, it
leaves the render-state fixes untouched by design (`presets.cpp:156-175`), and
`derivePipelineFromPipes()` rewrites its `pipeline=-1` to `PIPELINE_PS2` on the
next frame (rule 6, `main.cpp:612-613`), because the derivation always maps
`BUILDING_PS2` to PS2.

---

## 3. Fixes family (per-fix audit)

Row names are the current ImGui labels.

| Fix | INI key | Default | OFF path | Class |
|---|---|---|---|---|
| Sun glare (vehicle glare; also the cutscene sun) | `sunGlare` | -1 (absent -> 0, hook not installed) | `doglare` asm tests `[config+12] <= 0` and skips `CVehicle::DoSunGlare` (`main.cpp:1538-1551`) | LEGACY-SAFE (runtime), hook install decided at load (`:5415`) |
| Sun corona intensity | `sunCoronaIntensity` | 0.4 | no enable; 1.0 = neutral | NO-TOGGLE |
| Sun core intensity | `sunCoreIntensity` | 0.6 | no enable; 1.0 = neutral | NO-TOGGLE |
| Streak intensity | `sunStreakIntensity` | 0.5 | no enable; 1.0 = neutral | NO-TOGGLE |
| Streak size | `sunStreakSize` | 0.6 | no enable; 1.0 = neutral | NO-TOGGLE |
| Corona z-test | `coronaZtest` | -1 | `switch`: -1 = don't touch, 0 = PS2 off, 1 = PC on (`main.cpp:326-340`) | LEGACY-SAFE (runtime via `resetValues`) |
| Ped shadows | `pedShadows` | -1 | -1 returns the game's FX quality (`main.cpp:1475-1476`) | LEGACY-SAFE via -1 |
| Stencil shadows | `stencilShadows` | -1 | same (`:1497-1498`) | LEGACY-SAFE via -1 |
| PS2 shadow constants | `fixShadows` | 0 | `if(fixShadows){...} else { log }` (`main.cpp:5422-5454`) - no patch applied | LEGACY-SAFE (restart required) |
| Disable clouds | `disableClouds` | 0 | `if(disableClouds) InjectHook` (`:5405`) | LEGACY-SAFE (restart) |
| PC car light | `fixPcCarLight` | 0 | `if(fixPcCarLight){...}` (`:5396-5403`) | LEGACY-SAFE (restart) |
| Transparent lock-on | `transparentLockon` | 0 | `if(transparentLockon > 0)` (`:5417-5420`) | LEGACY-SAFE (restart) |
| Gamma | `disableGamma` | 0 | `if(disableGamma) InjectHook` (`:5413`) | LEGACY-SAFE (restart) |
| Lightning illuminates world | `lightningIlluminatesWorld` | 0 | branch in `buildingPipe.cpp:355` | LEGACY-SAFE (runtime) |
| Grass placement | `grassFixPlacement` | 0 | `fixSeed` asm branches to `fld [esi+48]` (`main.cpp:1272-1296`) | LEGACY-SAFE (runtime) |
| Grass backface cull | `grassBackfaceCull` | 1 | `if(!config->backfaceCull)` (`main.cpp:754`) | LEGACY-SAFE (runtime) |
| Grass add ambient | `grassAddAmbient` | 0 | `if(config->grassAddAmbient)` (`:1249`) | LEGACY-SAFE |
| Cloud render-state hygiene (master) | `cloudRenderFix` | 1 (legacy 0) | `if(!cloudRenderFix || !orig){ orig(); return; }` (`main.cpp:2588-2599`) | LEGACY-SAFE (runtime), except `effectsForceAlphaBlock("Clouds")` which runs before the gate under its own key |
| Cloud noise field (s9) | `cloudNoiseFix` | 1 | gated AND master (`:2565`, `:2727`) | LEGACY-SAFE |
| Cloud linear filtering | `cloudFilterFix` | 1 | gated AND master (`:2566`, `:2699-2710`, `:2754`) | LEGACY-SAFE |
| Cloud alpha-test fringe | `cloudAlphaFix` | 1 | gated AND master (`:2567`, `:2701`, `:2756`) | LEGACY-SAFE |
| Cloud fog off | `cloudFogFix` | 1 | gated AND master (`:2568`, `:2703`, `:2762`) | LEGACY-SAFE |
| Cloud stage-0 + shader hygiene | `cloudStage0Fix` | 1 | forces gated (`:2691-2698`, `:2721`), but the stage-0 texture **save** runs unconditionally in the master-on path (`:2601-2620`) | OFF-LEAK (partial) |
| Cloud depth guard | `cloudZFix` | 1 | key gates only the disagreement guard; Z-test/Z-func save+restore is unconditional in the master-on path (`:2641-2658`, `:2766-2769`) | OFF-LEAK (partial, documented as required repair) |
| Moon-mask alpha bracket | `moonMaskAlpha` | 1 | runtime `if(config->moonMaskAlpha)` at the two draw sites (`:1721`, `:1746`); hook install gated at `:5483` | LEGACY-SAFE (runtime once installed) |
| Skidmark alpha fix | `skidmarkAlphaFix` | 1 | force and restore both gated (`main.cpp:1908-1918`) | LEGACY-SAFE |
| Road signs | - | - | hooks defined (`main.cpp:1637-1658`) but **never installed** (no InjectHook/InterceptCall references them) | NO-TOGGLE (dead implementation) |
| Tags/graffiti render | - | - | `CTagManager` intercepts always installed (`:5622-5624`) | NO-TOGGLE |
| Ped opaque contract | `pedOpaqueContract` | 1 | `s_contractOn = (!config || config->pedOpaqueContract != 0)` (`chars.cpp:1230`) | LEGACY-SAFE |
| Ped alpha test | `pedAlphaTestEnable` | 1 | `chars.cpp:1231` | LEGACY-SAFE |
| Ped cull mode | `pedCullMode` | -1 | -1 = keep game cull (`chars.cpp:1245-1253`) | LEGACY-SAFE via -1 |
| Ped stage-0 resync | `pedTexResync` | 1 | `if(config && !config->pedTexResync) return` (`chars.cpp:1141`) | LEGACY-SAFE |
| Texture alpha classify | `texAlphaClassify` | 1 | gated in `buildingPipe.cpp:2496`, `vehiclePipe.cpp:3923` | LEGACY-SAFE |
| Frame state baseline | `stateBaselineEnable` | 1 | gated at 4 sites (`main.cpp:2064/2245/2267`, `postfx.cpp:5505`) | LEGACY-SAFE |
| Default-callback shader hygiene | `defaultCbShaderHygiene` | 1 | `if(config->defaultCbShaderHygiene)` (`main.cpp:991`) | LEGACY-SAFE |
| Camera-raster repair | `camRasterRepair` | 1 | `if(config && config->camRasterRepair)` (`main.cpp:2027`) | LEGACY-SAFE |
| Shadow state contract | `shadowContractEnable` | 0 | pass-through when off (`shadowContract.cpp:124`); hooks stay latched | LEGACY-SAFE (restart to re-enable after install-time skip) |
| Corona blend shield | `coronaBlendShield` | 1 | per-draw force gated (`coronaShield.cpp:177`, `:227`); the CCoronas entry hook and window are installed under `rwFixesEnable`, not this key | OFF-LEAK |
| Sprite state shield | `spriteStateShield` | 1 | four-state force gated (`coronaShield.cpp:213`); window machinery stays | OFF-LEAK |
| Sprite-flush shield | `spriteFlushShield` | 1 | OFF clears window flags and skips the canonical push (`spriteFlushShield.cpp:586-588`); hook still installed under `rwFixesEnable` | LEGACY-SAFE for the shield body, hook stays |
| Effects alpha block | `effectsAlphaBlock` | 1 | early return (`main.cpp:2122-2123`) at every call site | LEGACY-SAFE |
| RW fixes master | `rwFixesEnable` | 1 | skips corona/flush shield installs (`coronaShield.cpp:783-790`, `spriteFlushShield.cpp:798-802`) | LEGACY-SAFE (install-time) |
| PC timecyc | `usePCTimecyc` | 0 | **ignored under PBR**: `if(config->usePCTimecyc || config->pipeline == PIPELINE_PBR)` (`postfx.cpp:5031`) | OFF-LEAK (under PBR, the default) |
| Env map LODs | `envMapUseLODs` | 0 | no effect - `envmap.cpp:1348-1353` says the flag is now inert | DEAD-KEY |

Summary of the fixes family (44 rows above):

- LEGACY-SAFE: 32
- OFF-LEAK: 5 (`cloudStage0Fix`, `cloudZFix`, `coronaBlendShield`,
  `spriteStateShield`, `usePCTimecyc`)
- NO-TOGGLE: 6 (the four sun scaling parameters, road signs, tags)
- DEAD-KEY: 1 (`envMapUseLODs`)

Every fix that has a key is individually togglable **except** the sun corona
scaling (parameter-only) and the no-key render/tag hooks. The "intro-cutscene
sun/glare fix" is split: `sunGlare` has a toggle, the corona/core/streak scale
does not (it is always applied; set all four to 1.0 to neutralize).

---

## 4. DEAD-KEY list (25 INI keys, 226 fields)

Keys read from the INI but with no by-name consumer outside read/save/menu:

`envMapUseLODs`, `normalMapPlayerOnly`, `sssClothIntensity`, `sssIntensity`,
`sssPostProcessThreshold`, `sssSkinIntensity`, `sssVegIntensity`,
`tagsBuildingPipe`, `waterReflectionFarClip`, `waterUnderwaterFog`,
`hairAnisotropicPower`, `hairAnisotropicStrength`, `hairEnhanceEnable`,
`hairSSSStrength`, `ivCurves`, `ivSaturation`, `normalMapIntensity`,
`skinSpecularPower`, `skinSpecularStrength`, `skinWrapFactor`,
`ssaoKernelSize`, `vegetationAmbientBoost`, `vegetationEnhanceEnable`,
`vegetationSSSStrength`, plus `ragdollEnable`, which is only consumed at load
time through `g_ragdollDeathEnable` (`main.cpp:3974`) and therefore counts as
live-but-indirect.

Notable field blocks with no renderer consumer (menu-only, no INI key):
the Expanded Weather/Timecycle block (sky/sun/moon/cloud/light/postfx/vignette/
grading/lens, `skygfx.h:490-562`), the `unified*` node-graph fields
(`:608-622`), and the three `_reserved_smaa*` padding fields (`:431-433`).

Caveat: classification is by name reference. A field consumed only through an
aggregate copy would be misclassified; none was found.

---

## 5. Preset system

- **`qualityPreset`** (`main.cpp:3400-3561`): 0=LOW 1=MEDIUM 2=HIGH 3=ULTRA,
  default 3, applied before every unconditional key read. Each case silently
  sets a bundle of features (see §2.3). Individual keys override afterwards.
- **Unconditional reads after the preset block clobber two preset values when
  the key is absent**: `sunGlare` (absent -> `doglare=0` and
  `iCanHasSunGlare=false`, `main.cpp:3711-3715`) and `neoWaterDrops` (absent ->
  0 and `iCanHasNeoDrops=false`, `:3836-3840`). So ULTRA's `doglare=1` /
  `neoWaterDrops=1` never survive a fresh INI (the writer does not write either
  key; the `sunGlare` line is a comment at `:4391`).
- **`ApplyPreset`** (`presets.cpp:369-418`) cascades `ps2ModulateGlobal` and
  `dualPassGlobal` into all six sub-keys, overwriting per-pipe user values
  (`:403-410`). It assigns `pedShadows`/`stencilShadows` unconditionally
  (`:412-417`).
- **IV mode row** snapshots the whole `Config` before applying
  `IVMode_ApplyDefaults` and restores it on OFF (`debugmenu_ui.cpp:1176-1197`) -
  correct.
- The other `*Mode_ApplyDefaults` functions have no caller in this tree; only
  `IVMode_ApplyDefaults` is invoked (`debugmenu_ui.cpp:1186`).
- **Vanilla presets are not wired** to the INI or the menu (§2.4).
- `gamePreset` in the INI is display-only (`main.cpp:4056`).

---

## 6. Findings

| # | Severity | Finding |
|---|---|---|
| F1 | High | No master OFF: building/vehicle pipe hooks always install; `pipeline` has no vanilla value (`main.cpp:5372-5379`). |
| F2 | High | ~20 always-on exe patches change behaviour with every key at 0; `ps2rand` replaces the game RNG (`main.cpp:5657-5693`). |
| F3 | High | Default profile is ULTRA: `qualityPreset` defaults to 3 and enables 20+ features (`main.cpp:3402`, `:3501-3560`). |
| F4 | Medium | `Vanilla`/`Vanilla+QoL` presets exist but no INI or menu path applies them (`presets.cpp`, `debugmenu_ui.cpp:4135-4168`). |
| F5 | Medium | Intro-cutscene sun corona/core/streak scaling has no enable key; defaults 0.4/0.6/0.5/0.6 are applied always (`weather.cpp:294-307`). |
| F6 | Medium | `sunGlare` / `neoWaterDrops` absent keys overwrite qualityPreset values and clear the capability flags (`main.cpp:3711-3715`, `:3836-3840`). |
| F7 | Medium | `ps2ModulateGlobal` / `dualPassGlobal` are read into `config->` instead of `c->` (`main.cpp:3563-3564`): loading `skygfxN.ini` writes into the live config and leaves each slot's own globals at 0. |
| F8 | Medium | Corona/effects window machinery is installed under `rwFixesEnable` only; `coronaBlendShield=0`/`spriteStateShield=0` do not remove it (OFF-LEAK, `coronaShield.cpp:772-790`, `main.cpp:5732`). |
| F9 | Low | `cloudZFix=0` still repairs Z state; `cloudStage0Fix=0` still saves stage-0 raster (`main.cpp:2601-2620`, `:2766-2769`). |
| F10 | Low | `usePCTimecyc=0` is ignored under PBR (`postfx.cpp:5031`). |
| F11 | Low | Six init-time fixes need a restart to change (`fixShadows`, `disableClouds`, `fixPcCarLight`, `transparentLockon`, `disableGamma`, `moonMaskAlpha` hook install). |
| F12 | Low | `iCanHasSunGlare` / `iCanHasNeoDrops` are globals mutated by every INI read: with several INIs the last file decides the install. |
| F13 | Low | Vegetation and hair enhancement keys have no renderer consumer - the features do not exist in this tree (`vegetationEnhanceEnable`, `hairEnhanceEnable`, ...). |
| F14 | Low | `envMapUseLODs` is inert (`envmap.cpp:1348-1353`). |
| F15 | Info | The roadsign fix hooks are defined but never installed (`main.cpp:1637-1658`). |

---

## 7. ImGui "PC Quality-of-Life" tab plan

Add one `MenuSection` to `s_menuSections` (`debugmenu_ui.cpp:3821`), category
`MC_GENERAL`, e.g. `{ "PC Quality-of-Life", "PC Quality-of-Life", MC_GENERAL,
"PC-only fixes: sun/glare, shadows, clouds, effects alpha, state integrity, grass.
Every row is individually togglable; Vanilla = all off.", -1, NULL }`.
Existing row names are reused so INI keys stay stable.

**Sun, glare & corona** (intro-cutscene sun fix)
- `sunGlare` - "Sun glare"
- `sunCoronaIntensity` - "Corona intensity"
- `sunCoreIntensity` - "Core intensity"
- `sunStreakIntensity` - "Streak intensity"
- `sunStreakSize` - "Streak size"
- `coronaZtest` - "Corona z-test"
- `moonMaskAlpha` - "Moon-mask alpha bracket"

**Shadows**
- `pedShadows` - "Ped shadows"
- `stencilShadows` - "Stencil shadows"
- `fixShadows` - "fixShadows" (rename to "PS2 shadow constants")
- `shadowContractEnable` - "Shadow state contract"

**Clouds**
- `cloudRenderFix` - "Cloud render-state hygiene"
- `cloudNoiseFix` - "Noise field (s9)"
- `cloudFilterFix` - "Linear filtering"
- `cloudAlphaFix` - "Alpha-test fringe"
- `cloudFogFix` - "Fog off"
- `cloudStage0Fix` - "Stage-0 + shader hygiene"
- `cloudZFix` - "Depth guard"

**Effects, sprites & alpha shields**
- `effectsAlphaBlock` - "Effects alpha block"
- `coronaBlendShield` - "Corona blend shield"
- `spriteStateShield` - "Sprite state shield (4-state)"
- `spriteFlushShield` - "Sprite-flush shield"
- `texAlphaClassify` - "Tex alpha classify"
- `skidmarkAlphaFix` - "Skidmark alpha fix"

**Render-state integrity**
- `stateBaselineEnable` - "Frame state baseline"
- `defaultCbShaderHygiene` - "Default-callback shader hygiene"
- `camRasterRepair` - "Camera-raster repair"
- `rwFixesEnable` - "RW fixes master" (gates the corona/flush shields)

**Peds**
- `pedOpaqueContract` - "Ped opaque contract"
- `pedAlphaTestEnable` - "Ped alpha test"
- `pedTexResync` - "Ped stage-0 texture resync"
- `pedCullMode` - "Ped cull mode"

**Grass & vegetation**
- `grassFixPlacement` - "Fix placement"
- `grassBackfaceCull` - "Backface cull"
- `grassAddAmbient` - "Add ambient"

**Misc PC fixes**
- `disableClouds`, `disableGamma`, `fixPcCarLight`, `transparentLockon`,
  `lightningIlluminatesWorld`

Missing rows the tab should add (they are NO-TOGGLE today): a sun-scaling
enable (one checkbox for the four corona sliders), a tag-render toggle, and a
roadsign-fix toggle (the hooks are dead until installed).

---

## Appendix A - INI key inventory (284 keys, defaults from `readIniFile`)

Section `[SkyGfx]` unless marked. "implicit" = no numeric default (string
selector, hex, alias or capability sentinel). `legacyIni` = a legacy/vanilla
SkyGFX INI was detected (`legacyCompat`).

**[SkyGfx]** (276)

`pipeline`=(StrAssoc; default PBR), `legacyCompat`=(flag: explicit 1/0, else auto-detect), `qualityPreset`=legacyIni ? -1 : 3, `forwardPlusEnable`=legacyIni ? 0 : 1, `vehEnvIntensity`=legacyIni ? 0.4f : 1.0f, `vehPBRLayers`=255, `waterParallaxEnable`=legacyIni ? 0 : 1, `keySwitch`=(hex), `keyReload`=(hex), `pipelineOverride`=-1, `ps2Modulate`=0, `dualPass`=0, `buildingPipe`=(StrAssoc; pipeline-derived), `vehiclePipe`=(StrAssoc; pipeline-derived), `detailMaps`=c->detailMaps, `stochasticTexturing`=c->stochastic, `ps2ModulateBuilding`=config->ps2ModulateGlobal, `dualPassBuilding`=config->dualPassGlobal, `bldEnvReflect`=1, `bldSkyReflect`=0.15f, `dualPassVehicle`=config->dualPassGlobal, `leedsShininessMult`=1.0, `neoShininessMult`=1.0, `neoSpecularityMult`=1.0, `envShininessMult`=1.0, `envSpecularityMult`=1.0, `envPower`=20.0, `envFresnel`=legacyIni ? 0.7f : 0.4f, `vehChromeEnvThreshold`=0.0f, `vehAutoChrome`=1, `chromeF0`=0.56f, `chromeGloss`=0.90f, `chromeMetallic`=1.0f, `chromeEnvBoost`=1.0f, `chromeClearcoat`=0.6f, `reflectionMode`=(vehiclePipe static; default Full), `reflectionOverrides`=(hex mask), `tonemapAutoExposure`=legacyIni ? 0 : 1, `tonemapAdaptSpeed`=0.12f, `tonemapKeyStrength`=1.0f, `tonemapMinExposure`=0.5f, `tonemapMaxExposure`=1.0f, `tonemapCurveLows`=0.0f, `tonemapCurveHighs`=0.0f, `tonemapCurveMid`=0.5f, `envMapSize`=legacyIni ? 256 : c->envMapSize, `envMapFarClipMult`=legacyIni ? 1.0f : c->envMapFarClipMult, `envMapUseLODs`=0, `normalMapEnable`=0, `normalMapIntensity`=1.0f, `normalMapPlayerOnly`=1, `sunGlare`=-1, `ps2ModulateGrass`=config->ps2ModulateGlobal, `dualPassGrass`=config->dualPassGlobal, `grassAddAmbient`=0, `grassFixPlacement`=0, `grassBackfaceCull`=1, `dualPassDefault`=config->dualPassGlobal, `dualPassPed`=config->dualPassGlobal, `disableClouds`=0, `cloudRenderFix`=legacyIni ? 0 : 1, `disableGamma`=0, `transparentLockon`=0, `fixShadows`=0, `lightningIlluminatesWorld`=0, `colorFilter`=(StrAssoc; default PC, forced Modern under PBR), `rgb1Mult`=1.0f, `rgb2Mult`=1.0f, `infraredVision`=(StrAssoc; default PC=1), `nightVision`=(StrAssoc; default PC=1), `grainFilter`=(StrAssoc; default PC=1), `usePCTimecyc`=0, `blurLeft`=4000, `blurTop`=4000, `blurRight`=4000, `blurBottom`=4000, `doRadiosity`=4000, `radiosity`=(StrAssoc; default Shader=1), `vcsTrails`=0, `trailsLimit`=80, `trailsIntensity`=38, `trailsResolution`=1, `radiosityFilterPasses`=2, `radiosityRenderPasses`=1, `radiosityIntensity`=0x23, `neoWaterDrops`=-1, `neoBloodDrops`=0, `fixPcCarLight`=0, `explicitBuildingPipe`=-1, `tagsBuildingPipe`=(follows buildingPipe), `zwriteThreshold`=128, `zwriteThresholdGrass`=128, `zwriteThresholdPed`=128, `coronaZtest`=-1, `YCbCrCorrection`=0, `lumaScale`=219.0f/255.0f, `lumaOffset`=16.0f/255.0f, `CbScale`=1.23f, `CbOffset`=0.0f, `CrScale`=1.23f, `CrOffset`=0.0f, `ssaoEnable`=c->ssaoEnable, `ssaoRadius`=c->ssaoRadius, `ssaoPower`=c->ssaoPower, `ssaoKernelSize`=c->ssaoKernelSize, `ssaoSampleCount`=c->ssaoSampleCount, `smaaEnable`=c->smaaEnable, `motionBlurEnable`=legacyIni ? 0 : c->motionBlurEnable, `motionBlurStrength`=c->motionBlurStrength, `motionBlurRadial`=c->motionBlurRadial, `motionBlurSpeedFactor`=c->motionBlurSpeedFactor, `motionBlurCameraAware`=c->motionBlurCameraAware, `velocityBufferEnable`=legacyIni ? 0 : 1, `normalBufferEnable`=legacyIni ? 0 : 1, `pipeChainEnable`=0, `pipeChainIntensity`=0.3f, `colorFilterEnable`=1, `radiosityEnable`=legacyIni ? 1 : 0, `grainEnable`=1, `postfxDumpDebug`=0, `ivMode`=(family default), `ivDesaturation`=c->ivDesaturation, `ivGamma`=c->ivGamma, `ivSaturation`=c->ivSaturation, `ivCurves`=c->ivCurves, `ivVignetteIntensity`=c->ivVignetteIntensity, `ivVignetteRadius`=c->ivVignetteRadius, `ivVignetteContrast`=c->ivVignetteContrast, `ivBloomIntensity`=c->ivBloomIntensity, `ivExposure`=c->ivExposure, `privateHooks`=0, `forceWindShader`=0, `ragdollEnable`=legacyIni ? 0 : 1, `pbrAmbientFloor`=0.0f, `pbrIblAmbientWeight`=0.5f, `ambientNightClamp`=legacyIni ? 0 : 1, `tonemapBlackLift`=0.0f, `vehPrelightFallback`=0.15f, `vehEnvFallback`=1, `vehEnvStrengthMode`=1, `vehEnvMask`=1, `vehWetEnv`=1, `vehEnvGlint`=0.0f, `heightFogEnable`=legacyIni ? 0 : c->heightFogEnable, `heightFogDensity`=c->heightFogDensity, `heightFogHeightFalloff`=c->heightFogHeightFalloff, `heightFogStartHeight`=c->heightFogStartHeight, `heightFogR/G/B`=c->..., `heightFogTimecycleScale`=c->..., `godRaysEnable`=legacyIni ? 0 : c->godRaysEnable, `godRaysExposure/Decay/Density/Weight/NumSamples`=c->..., `ssaoTemporalEnable`=legacyIni ? 0 : 1, `ssaoTemporalBlend`=0.1f, `ssaoBlurPasses`=2, `ssaoBlurRadius`=3.0f, `ssaoDepthThreshold`=0.01f, `depthPrepassEnable`=c->depthPrepassEnable, `sssPostProcessStrength/Radius/Threshold`=c->..., `sssAmbientBoost`=1.0f, `skinWrapFactor/SpecularPower/SpecularStrength/SSSStrength`=c->..., `hairAnisotropicPower/Strength/SSSStrength`=c->..., `vegetationSSSStrength/AmbientBoost`=c->..., `sssPostProcessEnable`=legacyIni ? 0 : c->..., `skinEnhanceEnable/hairEnhanceEnable/vegetationEnhanceEnable`=legacyIni ? 0 : c->..., `sssEnable`=legacyIni ? 0 : 1, `sssIntensity/VegIntensity/SkinIntensity/ClothIntensity`=c->..., `gamePreset`=PRESET_CUSTOM, `sunCoronaIntensity`=0.4f, `sunCoreIntensity`=0.6f, `sunStreakIntensity`=0.5f, `sunStreakSize`=0.6f, `waterParallaxScale`=1.0f, `waterNormalStrength`=1.0f, `waterFresnelPower`=5.0f, `waterSpecularPower`=512.0f, `waterSpecularIntensity`=1.0f, `waterUnderwaterFog`=1.0f, `waterFoamThreshold`=0.6f, `waterFoamSoftness`=0.2f, `waterShallowR/G/B`=0.13/0.45/0.55, `waterDeepR/G/B`=0.01/0.03/0.08, `waterReflectionFarClip`=1000.0f, `waterTileScale`=1.0f, `waterShoreFade`=2.0f, `waterTranslucency`=1.0f, `waterReflectionStrength`=0.55f, `waterUseTimecycle`=1, `waterStyle`=(StrAssoc; default Xbox=0), `waterQuality`=3, `waterWaveHeight`=0.0f, `waterWaveScale`=1.0f, `waterWaveSpeed`=1.0f, `waterWaveLength`=34.0f, `waterWaveRate`=1.0f, `waterFresnelSplit`=1, `waterOverrides`=(hex mask), `altTimecycEnable`=0, `noiseDetail`=(alias chain), `stochastic`=(alias), `pedOpaqueContract`=1, `pedCullMode`=-1, `pedAlphaTestEnable`=1, `pedTexResync`=1, `moonMaskAlpha`=1, `skidmarkAlphaFix`=1, `diagLevel`=0, `spriteStateShield`=1, `coronaBlendShield`=1, `spriteFlushShield`=1, `effectsAlphaBlock`=1, `camRasterRepair`=1, `shadowContractEnable`=0, `cloudNoiseFix`=1, `cloudFilterFix`=1, `cloudAlphaFix`=1, `cloudFogFix`=1, `cloudStage0Fix`=1, `cloudZFix`=1, `buildingPBRWetGGX`=1, `pipeChainReflEnable`=0, `reflectionMsaaLevel`=0, `mirrorDistortionFix`=0, `rwFixesEnable`=1, `gpuParticlesEnable`=0, `grassInstancing`=0, `waterReflectionMix`=0.7f, `waterShoreFoam`=1, `waterBodyClassify`=1, `waterRefractionValid`=1, `waterCaustics`=1, `waterSss`=1, `waterVolume`=1, `treeFx`=0, `treeWind`=0, `forwardPlusDebug`=0, `profilerEnable`=1, `profilerGpuTimers`=0, `dofEnable`=0, `dofFocusDistance`=20.0f, `dofFocusRange`=15.0f, `dofBokehRadius`=4.0f, `dofMaxBlur`=0.5f, `tonemapOperator`=0, `bloomEnable`=0, `bloomQuality`=2, `bloomThreshold`=1.0f, `bloomIntensity`=0.8f, `sunShaftsEnable`=0, `sunShaftsDensity`=0.84f, `sunShaftsDecay`=1.0f, `fxaaEnable`=0, `grainIntensity`=0.0f, `caIntensity`=0.0f

**[General]** (1)

`NoiseQuality`=0

**[Ped]** (4)

`ambientFloor`=0.10f, `ambientClampEnable`=0, `ambientMult`=1.0f, `transparencyEnable`=0

**[Effects]** (1)

`texAlphaClassify`=1

**[Core]** (2)

`stateBaselineEnable`=1, `defaultCbShaderHygiene`=1

---

## Appendix B - verified gate sites (quick index)

- `readIniFile`: `main.cpp:3315-4584`
- `resetValues` / `refreshIni` / `derivePipelineFromPipes`: `main.cpp:288-342`, `:705-730`, `:578-684`
- Hook installation: `main.cpp:5330-5491`, `DllMain` `:5553-5734`
- Cloud hygiene: `main.cpp:2557-2800`
- Effects alpha block: `main.cpp:2114-2200`
- Corona/sprite shields: `coronaShield.cpp:152-253`, `:772-830`; `spriteFlushShield.cpp:580-650`, `:789-815`
- Water gate/fallback: `main.cpp:3053-3072`, `waterPipe.cpp:2009`
- Sun scaling: `weather.cpp:294-307`
- Presets: `presets.cpp:107-146` (ApplyPreset at snapshot start) / `:369-418` (current)

---

Fix type: audit | Duration: 2026-12-20T20:14:22Z-2026-12-20T20:39:27Z | Files: docs/reports/deep-audit-legacy-toggles.md
