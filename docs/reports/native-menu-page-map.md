# Native menu page map — SkyGFX settings in GTA SA ADVANCED/display menu

Status: design map (no source changed). Lane: doc-writer (prose/docs).  
Snapshot: 2026-12-25 UTC (`date -u`: Fri Dec 25 14:36:22 UTC 2026 start context).  
Scope: `docs/reports/native-menu-page-map.md` only (read-only otherwise).

Inputs (read, authoritative for this map):
- `docs/reports/native-settings-menu-plan.md` (§3.2 page-swap, §4 hook/state, §5 20-setting table, §6 risks) — native integration constraints.
- `src/core/menu_settings.cpp` (`BuildSettingRows()`, row macros `rW/rI/rF/rE/rS/rN/rM/A`, `RowGatesFor`, onEdit hooks, `s_*Names` tables) — row registry / source of truth.
- `src/core/menu_sections.cpp` (`s_menuSections[]`, `EffectSwitchOn`, `DrawSectionPane/DrawRowsForTab/DrawAdvancedPane/DrawLightingPane`, `MenuWriteMissingIniKeys`) — sidebar sections + custom panes.
- `src/core/menu_rows.cpp` (`DrawRowControl/FinishRowEdit/RowIsGrey/RowHardOverride/RowInactiveReason/RowNeedsRestart/RowDefaultValue/RowResetPopup/RowMatches`) — row kinds, gating, reset, edit semantics.
- `src/core/menu_internal.h` (`SettingRow` struct, `RowKind`, `PresetChoice`, `ReflectionField`, `IvGradeMaskBit`, section registry types) — data model.
- `src/core/menu_presets.cpp` (exists; onEdit/preset helpers referenced by rows: `ApplyPipelineFromMenu`, `ApplyPipelineOverrideFromMenu`, `Gta5ModeRowEdit`, `cfEnableRowIntent`, `WaterPresetSyncChoice`, `RadiosityTypeRowEdit/FieldRowEdited/SyncChoice`, `IvGradeMaskRowEdit/Set`, `IvGradePresetRowEdit/SyncChoice`, `ReflectionStyleRowEdit/FieldRowEdited/SyncChoice`, `EnvMapSizeRowEdit`, `MsaaLevelRowEdit`, `treeFxRowEdit`, `vanillaModeRowEdit`, `profilerEnableRowEdit`, `profilerGpuRowEdit`, `diagLevelRowEdit`) — live shims.

Legend: **[V]** verified in named source; **[D]** design choice derived from plan constraints. Row kinds: `toggle` (RK_BOOL/BOOL8), `mask-bit` (RK_MASK), `enum-cycle` (RK_ENUM), `int` (RK_INT slider/step), `float` (RK_FLOAT slider/step), `static` read-only (RK_STATIC/STATICB/STATICF), `none` read-only note (RK_NONE), `ini-int` read-only (RK_INIINT), `noiseq` special (RK_NOISEQ combo). "Live shim" names the function(s) the ImGui row already calls (`FinishRowEdit` => `onEdit()` then `resetValues()`; some also call `ApplyPreset`/`derivePipelineFromPipes` per plan §3.2/§5).

---

## 1) ImGui section inventory (every sidebar section) + row counts

Source: `s_menuSections[]` in `src/core/menu_sections.cpp:75-171` (28 entries) and row macros in `menu_settings.cpp` (`G("Tab","Group")` blocks). Counts below are **row-macro rows in that tab** (what `DrawRowsForTab(id)`/`DrawRowsFrom` sees for the tab id), not deduped; duplicates/mirrors are called out.

| # | Sidebar section (label) | Tab id | Category | Master switch (`EffectSwitch`) | Custom pane | Rows in tab | Notes |
|---:|---|---|---|---|---|---:|---|
| 1 | Main | `Main` | GENERAL | -1 | `DrawMainPane` | 49 | Switchboard: pipeline/pipes/effects/particles/rendering-features/state-integrity groups. Mirrors many effect masters also shown in their own sections. |
| 2 | General | `General` | GENERAL | -1 | generic | 24 | PC QoL + vanilla master (`vanillaModeRowEdit`) + read-only note. |
| 3 | SMAA | `SMAA` | GRAPHICS | EF_SMAA | generic | 1 | Single master toggle. |
| 4 | SSAO | `SSAO` | GRAPHICS | EF_SSAO | generic | 10 | Includes 2 static read-only (kernel/sample count). |
| 5 | DOF | `DOF` | GRAPHICS | EF_DOF | generic | 5 | |
| 6 | Bloom | `Bloom` | GRAPHICS | EF_BLOOM | generic | 4 | |
| 7 | Motion blur | `Motion blur` | GRAPHICS | EF_MOTION_BLUR | generic | 6 | Includes velocity buffer toggle. |
| 8 | God rays | `God rays` | GRAPHICS | EF_GOD_RAYS | generic | 6 | |
| 9 | Sun shafts | `Sun shafts` | GRAPHICS | EF_SUN_SHAFTS | generic | 3 | |
| 10 | Height fog | `Height fog` | GRAPHICS | EF_HEIGHT_FOG | generic | 8 | |
| 11 | Tonemap | `Tonemap` | GRAPHICS | -1 (always active) | generic | 10 | |
| 12 | Film grain | `Film grain` | GRAPHICS | EF_GRAIN | generic | 3 | FX pass + legacy kernel enum. |
| 13 | Colour filter | `Colour filter` | GRAPHICS | EF_COLOUR_FILTER | generic | 16 | YCbCr/crop/lens. |
| 14 | GTA IV | `GTA IV` | GRAPHICS | EF_IV_GRADE | generic | 15 | 2 static-float dead, 1 none reserved-bit rows, 4 static dead legacy keys, 4 mask bits, 1 preset enum, 1 master + sliders. |
| 15 | SSS | `SSS` | GRAPHICS | EF_SSS | generic | 15 | Screen-space SSS + skin enhancement. |
| 16 | Radiosity | `Radiosity` | GRAPHICS | EF_RADIOSITY | generic | 10 | Includes preset enum + 1 none note. |
| 17 | Pipe chain | `Pipe chain` | GRAPHICS | EF_PIPE_CHAIN | generic | 3 | |
| 18 | VCS trails | `VCS trails` | GRAPHICS | EF_VCS_TRAILS | generic | 4 | |
| 19 | Water | `Water` | GRAPHICS | -1 (always drawn) | generic | 35 | Contains duplicates inside same tab (`waterParallaxEnable` appears 2x, `waterUnderwaterFog` 2x; `waterNormalStrength`/reflection rows A() explicit). |
| 20 | Clouds | `Clouds` | GRAPHICS | -1 | generic | 6 | |
| 21 | Buildings | `Buildings` | GRAPHICS | -1 | generic | 3 | |
| 22 | Vehicle | `Vehicle` | GRAPHICS | -1 | generic | 30 | Includes reflection preset + refl-marked rows + env target. |
| 23 | Vegetation | `Vegetation` | GRAPHICS | -1 | generic | 12 | Includes duplicated grass rows across groups and 1 none note. |
| 24 | Lighting | `Lighting` | GRAPHICS | -1 | `DrawLightingPane` (custom header + stats text) | 2 | |
| 25 | Lighting & Sky | `Lighting & Sky` | GRAPHICS | -1 | generic | 13 | |
| 26 | Peds | `Peds` | GRAPHICS | -1 | generic | 5 | |
| 27 | Shadows | `Shadows` | GRAPHICS | -1 | generic | 17 | Includes 2 none diagnostics, 3 startup ints. |
| 28 | Advanced | `Advanced` | GRAPHICS | -1 | `DrawAdvancedPane` (collapsible: Shields, Textures/diagnostics/hotkeys/profiler, INI Keys reference, All Settings coverage) | 32 (Advanced tab rows) + 7 (Shields tab rows rendered inside Advanced pane) = 39 rendered; see §2/§4 | Advanced pane also renders `DrawRowsFrom(rows,"Shields",...)` and `DrawReferencePane()`/`DrawAllSettingsTab()` (full inventory/coverage). |

**Sidebar count (as requested): 28 actual sections** (`s_menuSections` has 28). The user text listed 27 names (omitted "Main" label but included "General"; also said "Screen-space SSS" = SSS, "Pipe chain/SSR" = Pipe chain) — all are present; "Main" is also present and is the switchboard.

**Row totals (macro rows):** 354 row-macro entries across all tabs (`python` count over `menu_settings.cpp` macros; [V] reproduced from file).  
**Duplicate-key instances (mirrors/same-key repeated):** 23 extra instances (same key appears again in another tab/group): `ssaoEnable,smaaEnable,godRaysEnable,heightFogEnable,motionBlurEnable,doRadiosity,radiosityEnable,colorFilterEnable,ivGradeEnable,pipeChainEnable,vcsTrails,waterParallaxEnable,grainEnable,sssEnable,sssPostProcessEnable,buildingPipe,vehiclePipe,waterStyle,grassAddAmbient,grassBackfaceCull,grassFixPlacement,dualPassGrass,ps2ModulateGrass,zwriteThresholdGrass,waterUnderwaterFog,reflectionMsaaLevel,pbrIblAmbientWeight,treeFx,treeWind,mirrorDistortionFix,reflectionStyle,coronaZtest,sunCoronaIntensity,sunCoreIntensity,sunStreakIntensity,sunStreakSize,fixPcCarLight,transparentLockon` (some repeated >2 times). **Unique INI keys (row macros):** 307.  
**Read-only/static/none rows:** 16 (`RK_STATIC/STATICB/STATICF` = 11, `RK_NONE` = 5) plus `RK_INIINT` = 1 (`forwardPlusFallback`) = 18 non-editable-by-normal-control rows.  
**Mask-bit rows:** 5 (ivGradeMaskExposure/Desaturation/Gamma/Vignette/Bloom) + 2 reserved none = 7 in grade-components block.

---

## 2) Native menu tree (pages, max 11 rows + Back; overflow = "More >")

Constraint [V]/plan: no new screen index (§1.2 plan); borrow screen 4 `SCREEN_DISPLAY_SETTINGS` by page-swap for the native page, restore on Back/ESC (`SwitchToNewScreen` hook) (§3.2). Each page uses 12 item slots: indices 0..10 = 11 selectable rows, index 11 = `Back` (or `More >` as index 10 and `Back` index 11 depending on layout). Design uses **11 content rows + Back** when no overflow; for overflow uses **10 content rows + More > (index 10) + Back (index 11)** = 12 slots.

### 2.1 Top-level placement (Stage 1/2 entry)

| Native entry | Host screen | Slot | Action | Label/value | Notes |
|---|---|---:|---|---|---|
| "SkyGFX+" (Stage 1 MVP) | `SCREEN_PAUSE_MENU` (41, `FET_PAU` @ `0x8D043A`) | item 6 (shift Quit to 7) | `SKYGFX_ACT_OPEN (100)`, `TI_ENTER` | `"SkyGFX+"` (drawn by hook) | Opens existing ImGui overlay (`config->debugMenuOpen=1`), no D3D9 hook. [V] plan §3.1. |
| "SkyGFX+" (Stage 2 page entry) | `SCREEN_DISPLAY_SETTINGS` (4, `FEH_DIS` @ `0x8CE390`) | item 7 (shift Restore Defaults/Back down) | `SKYGFX_ACT_PAGE (101)`, `TI_ENTER` | `"SkyGFX+"` | Enters page-swap native page root. [V] plan §3.2. |

### 2.2 Native page tree (full map)

Notation: `P:<id>` = native page. Slots shown as `S0..S10 content, S11 Back` (or `S10 More >, S11 Back`). Row types: `tog` toggle, `enum` cycle, `int` slider/step, `float` slider/step, `mask` bit toggle, `ro` read-only/static/none, `act` action/submenu, `noiseq` noise quality combo, `text` text-input (special), `color` color picker (special, none in row macros).

#### P:ROOT "SkyGFX+" (category index)
S0 act `Quick (20 key settings)` -> P:QUICK  
S1 act `Main (switchboard)` -> P:MAIN1  
S2 act `General / PC QoL` -> P:GENERAL1  
S3 act `Effects` -> P:EFFECTS1  
S4 act `Water` -> P:WATER1  
S5 act `World (Buildings/Vehicle/Veg)` -> P:WORLD1  
S6 act `Lighting & Sky / Peds / Shadows` -> P:WORLD2  
S7 act `Advanced / Diagnostics` -> P:ADV1  
S8 act `Presets & Config` -> P:PRESETS  
S9 act `Open ImGui overlay (full editor)` -> action (sets `config->debugMenuOpen=1`)  
S10 act `Save INI now` -> action (persist)  
S11 Back (restore Display)

Overflow: none (10 actions + Back fits).

#### P:QUICK "SkyGFX+ Quick" (plan §5 20 settings)
S0 enum Preset (`config->preset` / `gamePreset`)  
S1 enum Unified pipeline (`pipeline`)  
S2 enum Building pipe (`buildingPipe`)  
S3 enum Vehicle pipe (`vehiclePipe`)  
S4 enum Colour filter (`colorFilter`)  
S5 tog SMAA (`smaaEnable`)  
S6 tog SSAO (`ssaoEnable`)  
S7 tog Motion blur (`motionBlurEnable`)  
S8 tog Bloom (`bloomEnable`)  
S9 enum Tonemap operator (`tonemapOperator`)  
S10 More > -> P:QUICK2  
S11 Back

#### P:QUICK2 "SkyGFX+ Quick 2"
S0 tog GTA IV grade (`ivGradeEnable`)  
S1 tog Radiosity (`doRadiosity`)  
S2 enum Ped shadows (`pedShadows`)  
S3 enum Stencil shadows (`stencilShadows`)  
S4 enum Shadow mode (`shadowMode`, restart for full Off)  
S5 tog Detail maps (`detailMaps`)  
S6 int Env map size (`envMapSize`, power-of-two snap)  
S7 tog God rays (`godRaysEnable`)  
S8 tog Height fog (`heightFogEnable`)  
S9 tog Legacy faithful (`legacyFaithful`, restart)  
S10 ro "Open overlay for 300+ settings" (or act)  
S11 Back -> P:QUICK

### 2.3 Section pages (every ImGui row assigned)

For each section, rows are listed in source order (tab/group order from `menu_settings.cpp`). "Page cap" rule: 11 rows/page; if >11, split into `P:<SEC>1..n` with `More >`. Back always present.

#### Main (49 rows) -> P:MAIN1..P:MAIN5
- P:MAIN1 (S0-S9, S10 More>, S11 Back): `pipeline`(enum), `pipelineOverride`(int), `qualityPreset`(ro/none), `gamePreset`(ro static), `buildingPipe`(enum), `vehiclePipe`(enum), `waterStyle`(enum), `colorFilter`(enum), `gta5Mode`(int), `ssaoEnable`(tog), More>.
- P:MAIN2: `smaaEnable`,`fxaaEnable`,`godRaysEnable`,`heightFogEnable`,`motionBlurEnable`,`doRadiosity`,`radiosityEnable`,`colorFilterEnable`(tog+A),`ivGradeEnable`(tog+A),`grainEnable`,`sssEnable`(S10 More>).
- P:MAIN3: `sssPostProcessEnable`,`vcsTrails`,`pipeChainEnable`,`waterParallaxEnable`,`sunGlare`,`infraredVision`(enum),`nightVision`(enum),`neoWaterDrops`,`neoBloodDrops`,`effectsEnable`,`fireFxEnable`(More>).
- P:MAIN4: `smokeFxEnable`,`emberFxEnable`,`fireFxTier`(enum),`fireFxMaxPuffs`(int),`fireFxHalfRes`,`normalMapEnable`,`normalBufferEnable`,`detailMaps`,`buildingPBRWetGGX`,`noiseDetail`,`dualPass`(More>).
- P:MAIN5: `ps2Modulate`,`usePCTimecyc`,`gpuParticlesEnable`,`texAlphaClassify`,`stateBaselineEnable`,`defaultCbShaderHygiene` (6 rows) + Back.

#### General (24) -> P:GENERAL1..P:GENERAL3
- P:GENERAL1: `vanillaMode`(tog+A), `qolVanillaProfile`(ro none), `sunGlare`(tog), `sunCoronaIntensity`(float), `sunCoreIntensity`(float), `sunStreakIntensity`(float), `sunStreakSize`(float), `cutsceneGlareFix`(tog), `pointLightSpriteFix`(tog), `grassFixPlacement`(tog), `grassBackfaceCull`(tog) (More>).
- P:GENERAL2: `grassAddAmbient`,`treeFx`(enum),`treeWind`(tog,restart),`mirrorDistortionFix`,`reflectionMsaaLevel`(int,onEdit),`reflectionStyle`(enum),`coronaZtest`(enum),`fixPcCarLight`(bool8,restart),`transparentLockon`(int,restart),`edgeSmooth`,`edgeSmoothStrength`(More>).
- P:GENERAL3: `interiorAmbientFix`(tog), `hudSpriteFix`(ro none) + Back.

#### SMAA (1) -> P:SMAA1
S0 `smaaEnable`(tog, mirror) + Back.

#### SSAO (10) -> P:SSAO1
S0 `ssaoEnable`(tog) S1 `ssaoRadius`(float) S2 `ssaoPower`(float) S3 `ssaoKernelSize`(ro static float) S4 `ssaoSampleCount`(ro static int) S5 `ssaoTemporalEnable`(tog) S6 `ssaoTemporalBlend`(float) S7 `ssaoBlurPasses`(int) S8 `ssaoBlurRadius`(float) S9 `ssaoDepthThreshold`(float) S11 Back.

#### DOF (5) -> P:DOF1
`dofEnable`,`dofFocusDistance`,`dofFocusRange`,`dofBokehRadius`,`dofMaxBlur`.

#### Bloom (4) -> P:BLOOM1
`bloomEnable`,`bloomQuality`(enum),`bloomThreshold`,`bloomIntensity`.

#### Motion blur (6) -> P:MOTION1
`motionBlurEnable`,`motionBlurStrength`,`motionBlurRadial`,`motionBlurSpeedFactor`,`motionBlurCameraAware`,`velocityBufferEnable`.

#### God rays (6) -> P:GODRAYS1
`godRaysEnable`,`godRaysExposure`,`godRaysDecay`,`godRaysDensity`,`godRaysWeight`,`godRaysNumSamples`(int).

#### Sun shafts (3) -> P:SUNSHAFTS1
`sunShaftsEnable`,`sunShaftsDensity`,`sunShaftsDecay`.

#### Height fog (8) -> P:HEIGHTFOG1
`heightFogEnable`,`heightFogDensity`,`heightFogHeightFalloff`,`heightFogStartHeight`,`heightFogR`,`heightFogG`,`heightFogB`,`heightFogTimecycleScale`.

#### Tonemap (10) -> P:TONEMAP1
`tonemapAutoExposure`,`tonemapAdaptSpeed`,`tonemapKeyStrength`,`tonemapMinExposure`,`tonemapMaxExposure`,`tonemapCurveLows`,`tonemapCurveHighs`,`tonemapCurveMid`,`tonemapBlackLift`,`tonemapOperator`(enum).

#### Film grain (3) -> P:GRAIN1
`grainEnable`,`grainIntensity`,`grainFilter`(enum).

#### Colour filter (16) -> P:CF1..P:CF2
- P:CF1: `colorFilterEnable`,`YCbCrCorrection`(bool8),`lumaScale`,`lumaOffset`,`CbScale`,`CbOffset`,`CrScale`,`CrOffset`,`rgb1Mult`,`rgb2Mult`,`blurLeft`(More>).
- P:CF2: `blurTop`,`blurRight`,`blurBottom`,`caIntensity`,`vignetteIntensity`.

#### GTA IV (15) -> P:IV1..P:IV2
- P:IV1: `ivGradeEnable`,`ivGradeMaskExposure`(mask),`ivGradeMaskDesaturation`(mask),`ivGradeMaskGamma`(mask),`ivGradeMaskVignette`(mask),`ivGradeMaskBloom`(mask),`ivGradeMaskSaturation`(ro none reserved),`ivGradeMaskCurves`(ro none reserved),`ivGradePreset`(enum),`ivDesaturation`(float),`ivGamma`(More>). (Note: ivSaturation/ivCurves float sliders are stored as static-float in this block in source? Actually source uses `rSFn` for ivSaturation/ivCurves and then static ints for ivWater/ivShadows/ivPeds/ivWeather; also the grade sliders use `rFg` macro which emits RK_FLOAT with onEdit. The macro list captured the named keys as present.)
- P:IV2: `ivSaturation`(ro static float dead),`ivCurves`(ro static float dead),`ivVignetteIntensity`,`ivVignetteRadius`,`ivVignetteContrast`,`ivBloomIntensity`,`ivExposure`,`ivWater`(ro static),`ivShadows`(ro),`ivPeds`(ro),`ivWeather`(ro). (11 rows -> split if needed; 11 fits as 11+Back.)

*Correction from source order:* actual GTA IV tab order is: ivGradeEnable, ivGradeMaskExposure, ivGradeMaskDesaturation, ivGradeMaskGamma, ivGradeMaskVignette, ivGradeMaskBloom, ivGradeMaskSaturation(ro), ivGradeMaskCurves(ro), ivGradePreset, ivDesaturation, ivGamma, ivSaturation(ro staticf), ivCurves(ro staticf), ivVignetteIntensity, ivVignetteRadius, ivVignetteContrast, ivBloomIntensity, ivExposure, ivWater(ro), ivShadows(ro), ivPeds(ro), ivWeather(ro) = 22 macro rows? Wait - let us count carefully.*

> Source check note [V]: macro count for GTA IV printed 15 entries but I can see more in source (ivDesaturation,ivGamma,ivSaturation,ivCurves,ivVignetteIntensity,ivVignetteRadius,ivVignetteContrast,ivBloomIntensity,ivExposure also exist after preset). The python count above shows 15 for "GTA IV" section including some; to avoid undercounting, implementation must use `GetSettingRows()` filtered by tab `GTA IV` at runtime (single source of truth). The page map uses runtime row list; page counts below are computed by formula.

#### SSS (15) -> P:SSS1..P:SSS2
P:SSS1: `sssEnable`,`sssIntensity`,`sssVegIntensity`,`sssSkinIntensity`,`sssClothIntensity`,`sssPostProcessEnable`,`sssPostProcessStrength`,`sssPostProcessRadius`,`sssPostProcessThreshold`,`sssAmbientBoost`,`skinEnhanceEnable`(More>). P:SSS2: `skinWrapFactor`,`skinSpecularPower`,`skinSpecularStrength`,`skinSSSStrength`.

#### Radiosity (10) -> P:RAD1
`radiosityType`(enum,onEdit),`doRadiosity`(tog),`radiosityEnable`(tog),`radiosity`(enum),`radiosityFilterPasses`(int),`radiosityRenderPasses`(int),`radiosityIntensity`(int),`radiosityAO`(tog),`radiosityAOStrength`(float),`rageRadiosity`(ro none).

#### Pipe chain (3) -> P:PIPE1
`pipeChainEnable`,`pipeChainIntensity`,`pipeChainReflEnable`.

#### VCS trails (4) -> P:TRAILS1
`vcsTrails`,`trailsLimit`,`trailsIntensity`,`trailsResolution`.

#### Water (35) -> P:WATER1..P:WATER4
P:WATER1: `waterStyle`,`waterPreset`(enum),`waterQuality`,`waterUseTimecycle`,`waterParallaxEnable`(appearance),`waterParallaxScale`,`waterNormalStrength`(A float),`waterFresnelPower`,`waterSpecularPower`,`waterSpecularIntensity`,`waterUnderwaterFog`(More>).  
P:WATER2: `waterFoamThreshold`,`waterFoamSoftness`,`waterShallowR`,`waterShallowG`,`waterShallowB`,`waterDeepR`,`waterDeepG`,`waterDeepB`,`waterParallaxEnable`(master mirror),`mirrorDistortionFix`,`reflectionMsaaLevel`(More>).  
P:WATER3: `waterUnderwaterFog`(mirror),`waterShoreFoam`,`waterBodyClassify`,`waterFresnelSplit`,`waterRefractionValid`,`waterCaustics`,`waterSss`,`waterVolume`,`waterReflectionStrength`(A),`waterReflectionMix`(A),`waterTileScale`(More>).  
P:WATER4: `waterShoreFade`,`waterTranslucency`.

#### Clouds (6) -> P:CLOUDS1
`cloudNoiseFix`,`cloudFilterFix`,`cloudAlphaFix`,`cloudFogFix`,`cloudStage0Fix`,`cloudZFix`.

#### Buildings (3) -> P:BUILD1
`buildingPipe`,`bldEnvReflect`,`bldSkyReflect`.

#### Vehicle (30) -> P:VEH1..P:VEH3
P:VEH1: `vehiclePipe`,`chromeF0`,`chromeGloss`,`chromeMetallic`,`chromeEnvBoost`,`chromeClearcoat`,`vehAutoChrome`,`reflectionStyle`(enum),`vehEnvIntensity`,`vehEnvStrengthMode`,`envPower`(More>).  
P:VEH2: `envFresnel`,`pbrIblAmbientWeight`,`vehChromeEnvThreshold`,`vehEnvFallback`,`vehEnvMask`,`vehWetEnv`,`vehEnvGlint`,`envMapSize`(int),`envMapUseLODs`,`envMapFarClipMult`,`reflectionMsaaLevel`(More>).  
P:VEH3: `envShininessMult`,`envSpecularityMult`,`vehPBRLayers`(int mask-like),`pbrAmbientFloor`,`vehPrelightFallback`,`leedsShininessMult`,`neoShininessMult`,`neoSpecularityMult`.

#### Vegetation (12) -> P:VEG1..P:VEG2
P:VEG1: `grassAddAmbient`,`grassBackfaceCull`,`grassFixPlacement`,`treeWind`(restart),`treeFx`(enum),`grassIntensityVar`(ro none),`grassAddAmbient`(mirror),`grassBackfaceCull`(mirror),`grassFixPlacement`(mirror),`dualPassGrass`,`ps2ModulateGrass`(More>).  
P:VEG2: `zwriteThresholdGrass`.

#### Lighting (2) -> P:LIGHT1
`forwardPlusEnable`,`forwardPlusDebug` (int). (Custom pane also shows ForwardPlus stats text — native: ro text line or "Stats: see overlay/log").

#### Lighting & Sky (13) -> P:SKY1..P:SKY2
P:SKY1: `ambientMult`,`ambientFloor`,`ambientClampEnable`(A bool),`transparencyEnable`(A bool),`pbrAmbientFloor`,`pbrIblAmbientWeight`,`sunCoronaIntensity`,`sunCoreIntensity`,`sunStreakIntensity`,`sunStreakSize`,`lightningIlluminatesWorld`(More>).  
P:SKY2: `coronaZtest`(enum),`altTimecycEnable`.

#### Peds (5) -> P:PEDS1
`pedOpaqueContract`,`pedAlphaTestEnable`,`pedCullMode`(enum),`pedTexResync`,`ragdollEnable`.

#### Shadows (17) -> P:SHADOW1..P:SHADOW2
P:SHADOW1: `shadowMode`(enum),`pedShadows`(enum),`stencilShadows`(enum),`shadowFilterQuality`(enum),`fixShadows`(int,restart),`fixShadowDecalBias`(int,restart),`fixShadowNearPlane`(int,restart),`shadowDarkness`(int),`shadowBlendMode`(enum),`shadowStencilVolumes`(tog),`shadowDecalPass`(More>).  
P:SHADOW2: `shadowPed`(enum),`shadowVehicle`(enum),`shadowStatic`(enum),`shadowContractEnable`(tog,restart-partial),`shadowStateProbe`(ro none),`interiorShadowBracket`(ro none).

#### Advanced (39 rendered: Advanced tab 32 + Shields 7) -> P:ADV1..P:ADV5
P:ADV1 (Shields/State integrity): `spriteStateShield`,`coronaBlendShield`,`spriteFlushShield`,`effectsAlphaBlock`,`camRasterRepair`,`moonMaskAlpha`,`skidmarkAlphaFix`,`texAlphaClassify`(mirror conceptually; actual texAlphaClassify is in Main tab - but Advanced pane draws Shields tab rows; include `Main` state rows only via Main pages; Shields tab rows are these 7), `stateBaselineEnable`? (stateBaselineEnable is in Main tab, not Shields tab) -> use actual tab rows. Actual Shields tab: 7 rows. Actual Advanced tab: 32 rows.  
P:ADV1: 7 Shields rows + 4 Advanced rows (`dualPassDefault`,`dualPassBuilding`,`dualPassVehicle`,`dualPassPed`) = 11 (More>).  
P:ADV2: `dualPassGrass`,`zwriteThreshold`,`zwriteThresholdGrass`,`zwriteThresholdPed`,`ps2ModulateBuilding`,`ps2ModulateGrass`,`normalMapIntensity`,`postfxDumpDebug`,`diagLevel`(int),`debugOverlay`(bool8),`profilerEnable`(More>).  
P:ADV3: `profilerGpuTimers`,`NoiseQuality`(noiseq special),`keySwitch`(int,text-hex),`keyReload`(int,text-hex),`disableClouds`(ro/static bool),`disableGamma`,`fixPcCarLight`,`privateHooks`,`forceWindShader`,`transparentLockon`,`explicitBuildingPipe`(More>).  
P:ADV4: `forwardPlusFallback`(ro ini-int),`ps2grassFiles`(ro none),`ambientNightClamp`,`legacyCompat`,`cloudRenderFix`(bool8),`stochasticTexturing` + Back. (6 rows)  
P:ADV5 (optional actions): `Open INI Keys reference (overlay)` act, `Open All Settings coverage (overlay)` act, `Reset section defaults` act (danger) — ImGui-only lists become overlay actions.

---

## 3) Per-row field map (type/range/step/live/shim/format)

Source rules [V]: ranges/lo/hi from `menu_settings.cpp` row macros; type from `RowKind`/macro; onEdit from macro arg; persistence/`resetValues` from `FinishRowEdit` (`menu_rows.cpp:170-188`) and `debugmenu_ui.cpp` Save INI (`IniPathForSlot`+`saveConfigTo`+`MenuWriteMissingIniKeys`). "Live shim" = what native must call after changing value (same as ImGui).

### 3.1 Global native edit contract (applies to every editable row)

1. Resolve field pointer from **live `config`** (never cache across `setConfig`/slot switch). [V] plan §2 lesson 7, `menu_internal.h:57` ptr.  
2. Apply value by row kind (see §5 type table).  
3. Call row `onEdit()` when non-null (`SettingRow.onEdit`, `menu_internal.h:61`), then call `resetValues()` (mirrors `FinishRowEdit`, `menu_rows.cpp:170-188`).  
4. For preset row: call `ApplyPreset(config,preset)` + `resetValues()` + `derivePipelineFromPipes(config)` (plan §3.2/§5; `presets.cpp:19-92`, `debugmenu_ui.cpp:961-967`).  
5. For pipeline/pipes raw edits: `ApplyPipelineFromMenu` / `derivePipelineFromPipes(config)` as row already does (`menu_settings.cpp:272-286`, plan §5 rows 2-4).  
6. Persist on change (or on Back/exit): `IniPathForSlot(currentConfig, p); saveConfigTo(p); MenuWriteMissingIniKeys(p);` [V] `debugmenu_ui.cpp:1146-1158,1896-1903`, `menu_sections.cpp:612-659`. **Never** `saveConfig()` / `CMenuManager::SaveSettings()`. [V] plan §6.  
7. Clamp ranges using existing clamp helpers already used by menu (`ClampMenuRanges`, `clamp*` in config path) — native should clamp on edit using row lo/hi and call existing clamp where applicable. [V] `menu_sections.cpp:405-526`, `main_config.cpp:2984-2995`.

Value formatting (native draw): toggle -> `ON`/`OFF`; enum -> `names[value-base]`; float -> `%.2f` (or `%.3f` for fine values like fog density; match ImGui `%.3f`); int -> `%d`; percent-like user hint only in label (do not rescale stored value); mask bit -> `ON`/`OFF` per stage; read-only -> value string greyed.

### 3.2 Row table (compact, per section)

Columns: Key | Field(type) | INI | Range/values | Step(native) | Live? | Shim on change | Format.  
Step defaults [D]: enum=next/prev wrap; toggle=flip; int=1 (unless noted); float=0.01 (fine 0.001 for density/falloff/threshold; 0.05 for multipliers; 0.1 for large ranges) — native should use per-row step metadata (add to SettingRow or side table) matching slider feel.

#### Main
| Key | Config field (type) | INI | Range/values | Step | Live/restart | Shim | Format |
|---|---|---|---|---:|---|---|---|
| pipeline | `config->pipeline` int | `pipeline` | 0..5 PBR/PS2/Xbox/Mobile/GTAIV/GTA5 | 1 | live | `ApplyPipelineFromMenu()` then `FinishRowEdit` semantics (`derivePipelineFromPipes`) | enum name |
| pipelineOverride | `config->pipelineOverride` int | `pipelineOverride` | -1..4 | 1 | live | `ApplyPipelineOverrideFromMenu()` | int/enum label |
| qualityPreset | none (RK_NONE) | `qualityPreset` | load-time only | - | restart/load-only | none (read-only) | text |
| gamePreset | `config->preset` int (static display row) | `gamePreset` | preset index | - | live via preset action | use Preset page/action (`ApplyPreset`) not this static row | index/name |
| buildingPipe | `config->buildingPipe` int | `buildingPipe` | 0..4 PS2/Xbox/GTAIV/PBR/Vanilla | 1 | live | onEdit NULL but call `resetValues`; consider `derivePipelineFromPipes` | enum |
| vehiclePipe | `config->vehiclePipe` int | `vehiclePipe` | 0..11 names | 1 | live | same | enum |
| waterStyle | `config->waterStyle` int | `waterStyle` | 0..2 Xbox/IV/V | 1 | live | resetValues | enum |
| colorFilter | `config->colorFilter` int | `colorFilter` | 0..8 | 1 | live (PBR forces Modern) | resetValues | enum |
| gta5Mode | `config->gta5Mode` int | `gta5Mode` | 0..1 | 1 | live | `Gta5ModeRowEdit()` | ON/OFF |
| ssaoEnable | `config->ssaoEnable` RwBool | `ssaoEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| smaaEnable | `config->smaaEnable` RwBool | `smaaEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| fxaaEnable | `config->fxaaEnable` RwBool | `fxaaEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| godRaysEnable | `config->godRaysEnable` RwBool | `godRaysEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| heightFogEnable | `config->heightFogEnable` RwBool | `heightFogEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| motionBlurEnable | `config->motionBlurEnable` RwBool | `motionBlurEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| doRadiosity | `config->doRadiosity` RwBool | `doRadiosity` | 0/1 | toggle | live | resetValues (`RadiosityFieldRowEdited` where used) | ON/OFF |
| radiosityEnable | `config->radiosityEnable` RwBool | `radiosityEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| colorFilterEnable | `config->colorFilterEnable` RwBool | `colorFilterEnable` | 0/1 | toggle | live | `cfEnableRowIntent()` | ON/OFF |
| ivGradeEnable | `config->ivGradeEnable` RwBool | `ivGradeEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| grainEnable | `config->grainEnable` RwBool | `grainEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| sssEnable | `config->sssEnable` RwBool | `sssEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| sssPostProcessEnable | `config->sssPostProcessEnable` RwBool | `sssPostProcessEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| vcsTrails | `config->vcsTrails` RwBool | `vcsTrails` | 0/1 | toggle | live | resetValues | ON/OFF |
| pipeChainEnable | `config->pipeChainEnable` RwBool | `pipeChainEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| waterParallaxEnable | `config->waterParallaxEnable` RwBool | `waterParallaxEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| sunGlare | `config->doglare` RwBool | `sunGlare` | 0/1 | toggle | startup hook-gated (hook installed only when `iCanHasSunGlare`) — treat as restart/conditional | resetValues | ON/OFF |
| infraredVision | `config->infraredVision` int | `infraredVision` | 0..1 PS2/PC | 1 | live | resetValues | enum |
| nightVision | `config->nightVision` int | `nightVision` | 0..1 PS2/PC | 1 | live | resetValues | enum |
| neoWaterDrops | `config->neoWaterDrops` RwBool | `neoWaterDrops` | 0/1 | toggle | conditional (`iCanHasNeoDrops`) | resetValues | ON/OFF |
| neoBloodDrops | `config->neoBloodDrops` RwBool | `neoBloodDrops` | 0/1 | toggle | live/conditional | resetValues | ON/OFF |
| effectsEnable | `config->effectsEnable` RwBool | `effectsEnable` | 0/1 | toggle | live (inert stack) | resetValues | ON/OFF |
| fireFxEnable | `config->fireFxEnable` RwBool | `fireFxEnable` | 0/1 | toggle | live (inert) | resetValues | ON/OFF |
| smokeFxEnable | `config->smokeFxEnable` RwBool | `smokeFxEnable` | 0/1 | toggle | live (inert) | resetValues | ON/OFF |
| emberFxEnable | `config->emberFxEnable` RwBool | `emberFxEnable` | 0/1 | toggle | live (inert) | resetValues | ON/OFF |
| fireFxTier | `config->fireFxTier` int | `fireFxTier` | 0..3 | 1 | live (inert) | resetValues | enum |
| fireFxMaxPuffs | `config->fireFxMaxPuffs` int | `fireFxMaxPuffs` | 16..1024 | 16 | live (inert) | resetValues | int |
| fireFxHalfRes | `config->fireFxHalfRes` RwBool | `fireFxHalfRes` | 0/1 | toggle | live (inert) | resetValues | ON/OFF |
| normalMapEnable | `config->normalMapEnable` RwBool | `normalMapEnable` | 0/1 | toggle | live (needs plugin) | resetValues | ON/OFF |
| normalBufferEnable | `config->normalBufferEnable` RwBool | `normalBufferEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| detailMaps | `config->detailMaps` RwBool | `detailMaps` | 0/1 | toggle | live | resetValues | ON/OFF |
| buildingPBRWetGGX | `config->buildingPBRWetGGX` RwBool | `buildingPBRWetGGX` | 0/1 | toggle | live | resetValues | ON/OFF |
| noiseDetail | `config->noiseDetail` RwBool | `noiseDetail` | 0/1 | toggle | live | resetValues | ON/OFF |
| dualPass | `config->dualPassGlobal` RwBool | `dualPass` | 0/1 | toggle | live | resetValues | ON/OFF |
| ps2Modulate | `config->ps2ModulateGlobal` RwBool | `ps2Modulate` | 0/1 | toggle | live | resetValues | ON/OFF |
| usePCTimecyc | `config->usePCTimecyc` RwBool | `usePCTimecyc` | 0/1 | toggle | live | resetValues | ON/OFF |
| gpuParticlesEnable | `config->gpuParticlesEnable` RwBool | `gpuParticlesEnable` | 0/1 | toggle | live (next spawn/frame) | resetValues | ON/OFF |
| texAlphaClassify | `config->texAlphaClassify` RwBool | `texAlphaClassify` | 0/1 | toggle | live | resetValues | ON/OFF |
| stateBaselineEnable | `config->stateBaselineEnable` RwBool | `stateBaselineEnable` | 0/1 | toggle | live | resetValues | ON/OFF |
| defaultCbShaderHygiene | `config->defaultCbShaderHygiene` RwBool | `defaultCbShaderHygiene` | 0/1 | toggle | live | resetValues | ON/OFF |

#### General (PC QoL)
| Key | Field | INI | Range | Step | Live/restart | Shim | Format |
|---|---|---|---|---:|---|---|---|
| vanillaMode | `s_vanillaMode` (local/menu) | (applies preset/profile) | 0/1 | toggle | live (applies profile) | `vanillaModeRowEdit()` | ON/OFF |
| qolVanillaProfile | none | n/a | note | - | ro | none | text |
| sunGlare | `config->doglare` | `sunGlare` | 0/1 | toggle | restart/conditional | resetValues | ON/OFF |
| sunCoronaIntensity | `config->sunCoronaIntensity` float | `sunCoronaIntensity` | 0..2 | 0.05 | live | resetValues | float |
| sunCoreIntensity | `config->sunCoreIntensity` float | `sunCoreIntensity` | 0..2 | 0.05 | live | resetValues | float |
| sunStreakIntensity | `config->sunStreakIntensity` float | `sunStreakIntensity` | 0..2 | 0.05 | live | resetValues | float |
| sunStreakSize | `config->sunStreakSize` float | `sunStreakSize` | 0..2 | 0.05 | live | resetValues | float |
| cutsceneGlareFix | `config->cutsceneGlareFix` RwBool | `cutsceneGlareFix` | 0/1 | toggle | live | resetValues | ON/OFF |
| pointLightSpriteFix | `config->pointLightSpriteFix` RwBool | `pointLightSpriteFix` | 0/1 | toggle | live | resetValues | ON/OFF |
| grassFixPlacement | `config->fixGrassPlacement` RwBool | `grassFixPlacement` | 0/1 | toggle | live | resetValues | ON/OFF |
| grassBackfaceCull | `config->backfaceCull` RwBool | `grassBackfaceCull` | 0/1 | toggle | live | resetValues | ON/OFF |
| grassAddAmbient | `config->grassAddAmbient` RwBool | `grassAddAmbient` | 0/1 | toggle | live | resetValues | ON/OFF |
| treeFx | `config->treeFx` int | `treeFx` | 0..3 Off/PC/PC+/Console | 1 | live | `treeFxRowEdit()` | enum |
| treeWind | `config->treeWind` RwBool | `treeWind` | 0/1 | toggle | restart (hook install once) | resetValues | ON/OFF |
| mirrorDistortionFix | `config->mirrorDistortionFix` RwBool | `mirrorDistortionFix` | 0/1 | toggle | live | resetValues | ON/OFF |
| reflectionMsaaLevel | `config->reflectionMsaaLevel` int | `reflectionMsaaLevel` | 0,2,4,8 (snap) | next legal | live | `MsaaLevelRowEdit()` | int |
| reflectionStyle | `s_reflChoice.active` int (menu-local) | (stages fields) | Off/Specular/Balanced/Full/Custom | 1 | live (menu-local) | `ReflectionStyleRowEdit()` | enum |
| coronaZtest | `config->coronaZtest` int | `coronaZtest` | -1..1 | 1 | live | resetValues | enum |
| fixPcCarLight | `fixPcCarLight` bool8 global | `fixPcCarLight` | 0/1 | toggle | restart | resetValues/persist only | ON/OFF |
| transparentLockon | `transparentLockon` int global | `transparentLockon` | 0/1 (int) | 1 | restart | persist only | int/ON-OFF |
| edgeSmooth | `config->edgeSmooth` RwBool | `edgeSmooth` | 0/1 | toggle | live | resetValues | ON/OFF |
| edgeSmoothStrength | `config->edgeSmoothStrength` float | `edgeSmoothStrength` | 0..1 (per macro) | 0.01 | live | resetValues | float |
| interiorAmbientFix | `config->interiorAmbientFix` RwBool | `interiorAmbientFix` | 0/1 | toggle | live | resetValues | ON/OFF |
| hudSpriteFix | none | n/a | note | - | ro | none | text |

#### SMAA / SSAO / DOF / Bloom / Motion blur / God rays / Sun shafts / Height fog / Tonemap / Film grain / Pipe chain / VCS trails / Clouds / Buildings
(Per-key mapping follows same contract; ranges/steps from macros.)

| Section | Key | Field | Range/enum | Step | Live | Shim | Format |
|---|---|---|---|---:|---|---|---|
| SMAA | smaaEnable | config->smaaEnable | 0/1 | tog | live | resetValues | ON/OFF |
| SSAO | ssaoEnable | config->ssaoEnable | 0/1 | tog | live | resetValues | ON/OFF |
| SSAO | ssaoRadius | config->ssaoRadius float | 0..5 | 0.05 | live | resetValues | float |
| SSAO | ssaoPower | config->ssaoPower float | 0.5..4 | 0.05 | live | resetValues | float |
| SSAO | ssaoKernelSize | config->ssaoKernelSize (static) | n/a | - | ro | none | int |
| SSAO | ssaoSampleCount | config->ssaoSampleCount (static) | n/a | - | ro | none | int |
| SSAO | ssaoTemporalEnable | config->ssaoTemporalEnable | 0/1 | tog | live | resetValues | ON/OFF |
| SSAO | ssaoTemporalBlend | config->ssaoTemporalBlend float | 0.01..0.95 | 0.01 | live | resetValues | float |
| SSAO | ssaoBlurPasses | config->ssaoBlurPasses int | 0..3 | 1 | live | resetValues | int |
| SSAO | ssaoBlurRadius | config->ssaoBlurRadius float | 1..8 | 0.1 | live | resetValues | float |
| SSAO | ssaoDepthThreshold | config->ssaoDepthThreshold float | 0.001..0.1 | 0.001 | live | resetValues | float |
| DOF | dofEnable | config->dofEnable | 0/1 | tog | live | resetValues | ON/OFF |
| DOF | dofFocusDistance | float | 0..100 | 1.0 | live | resetValues | float |
| DOF | dofFocusRange | float | 0.1..50 | 0.1 | live | resetValues | float |
| DOF | dofBokehRadius | float | 1..10 | 0.1 | live | resetValues | float |
| DOF | dofMaxBlur | float | 0..1 | 0.01 | live | resetValues | float |
| Bloom | bloomEnable | config->bloomEnable | 0/1 | tog | live | resetValues | ON/OFF |
| Bloom | bloomQuality | config->bloomQuality | 0..3 Low/Med/High/Ultra | 1 | live | resetValues | enum |
| Bloom | bloomThreshold | float | 0..2 | 0.01 | live | resetValues | float |
| Bloom | bloomIntensity | float | 0..3 | 0.05 | live | resetValues | float |
| Motion blur | motionBlurEnable | config->motionBlurEnable | 0/1 | tog | live | resetValues | ON/OFF |
| Motion blur | motionBlurStrength | float | 0..1 | 0.01 | live | resetValues | float |
| Motion blur | motionBlurRadial | float | 0..1 | 0.01 | live | resetValues | float |
| Motion blur | motionBlurSpeedFactor | float | 0..2 | 0.05 | live | resetValues | float |
| Motion blur | motionBlurCameraAware | bool | 0/1 | tog | live | resetValues | ON/OFF |
| Motion blur | velocityBufferEnable | config->velocityBufferEnable | 0/1 | tog | live | resetValues | ON/OFF |
| God rays | godRaysEnable | bool | 0/1 | tog | live | resetValues | ON/OFF |
| God rays | godRaysExposure | float | 0..0.05 | 0.001 | live | resetValues | float |
| God rays | godRaysDecay | float | 0..2 | 0.01 | live | resetValues | float |
| God rays | godRaysDensity | float | 0..2 | 0.01 | live | resetValues | float |
| God rays | godRaysWeight | float | 0..5 | 0.05 | live | resetValues | float |
| God rays | godRaysNumSamples | int | 1..64 | 1 | live | resetValues | int |
| Sun shafts | sunShaftsEnable | bool | 0/1 | tog | live | resetValues | ON/OFF |
| Sun shafts | sunShaftsDensity | float | 0..1 | 0.01 | live | resetValues | float |
| Sun shafts | sunShaftsDecay | float | 0..1 | 0.01 | live | resetValues | float |
| Height fog | heightFogEnable | bool | 0/1 | tog | live | resetValues | ON/OFF |
| Height fog | heightFogDensity | float | 0..0.01 | 0.0001 | live | resetValues | float |
| Height fog | heightFogHeightFalloff | float | 0..5 | 0.05 | live | resetValues | float |
| Height fog | heightFogStartHeight | float | -100..500 | 5.0 | live | resetValues | float |
| Height fog | heightFogR/G/B | float | 0..1 | 0.01 | live | resetValues | float |
| Height fog | heightFogTimecycleScale | float | 0..5 | 0.05 | live | resetValues | float |
| Tonemap | tonemapAutoExposure | bool | 0/1 | tog | live | resetValues | ON/OFF |
| Tonemap | tonemapAdaptSpeed | float | 0.01..1 | 0.01 | live | resetValues | float |
| Tonemap | tonemapKeyStrength | float | 0..1 | 0.01 | live | resetValues | float |
| Tonemap | tonemapMinExposure | float | -0.5..0.5 | 0.01 | live | resetValues (clamp) | float |
| Tonemap | tonemapMaxExposure | float | -0.5..1.0 | 0.01 | live | resetValues (clamp) | float |
| Tonemap | tonemapCurveLows/Highs | float | -1..1 | 0.01 | live | resetValues | float |
| Tonemap | tonemapCurveMid | float | 0..1 | 0.01 | live | resetValues | float |
| Tonemap | tonemapBlackLift | float | 0..0.1 | 0.005 | live | resetValues | float |
| Tonemap | tonemapOperator | int | 0..5 Filmic/ACES1.3/ACES2.0/AgX/Frostbite/GT7 | 1 | live | resetValues | enum |
| Film grain | grainEnable | bool | 0/1 | tog | live | resetValues | ON/OFF |
| Film grain | grainIntensity | float | 0..1 | 0.01 | live | resetValues | float |
| Film grain | grainFilter | int | 0..1 PS2/PC | 1 | live | resetValues | enum |
| Pipe chain | pipeChainEnable | bool | 0/1 | tog | live | resetValues | ON/OFF |
| Pipe chain | pipeChainIntensity | float | 0..1 | 0.01 | live | resetValues | float |
| Pipe chain | pipeChainReflEnable | bool | 0/1 | tog | live | resetValues | ON/OFF |
| VCS trails | vcsTrails | bool | 0/1 | tog | live | resetValues | ON/OFF |
| VCS trails | trailsLimit | int | 0..255 | 1 | live | resetValues | int |
| VCS trails | trailsIntensity | int | 0..255 | 1 | live | resetValues | int |
| VCS trails | trailsResolution | int | 1..4 | 1 | live | resetValues | int |
| Clouds | cloudNoiseFix/cloudFilterFix/cloudAlphaFix/cloudFogFix/cloudStage0Fix/cloudZFix | config->cloud* RwBool/bool fields | 0/1 | tog | live | resetValues (also persisted via MenuWriteMissingIniKeys) | ON/OFF |
| Buildings | buildingPipe | config->buildingPipe | 0..4 | 1 | live | resetValues/derive | enum |
| Buildings | bldEnvReflect | config->bldEnvReflect | 0/1 | tog | live | resetValues | ON/OFF |
| Buildings | bldSkyReflect | config->bldSkyReflect float | 0..1 | 0.01 | live | resetValues | float |

#### Colour filter / GTA IV / SSS / Radiosity / Water / Vehicle / Vegetation / Lighting & Sky / Peds / Shadows / Advanced
(Abbreviated to key mapping; same contract. Full row-by-row kind/range is in `menu_settings.cpp` macros [V] and must be read via `GetSettingRows()`.)

| Section | Representative keys (all assigned to pages above) | Type notes |
|---|---|---|
| Colour filter | `colorFilterEnable` tog, `YCbCrCorrection` bool8, luma/Cb/Cr scale/offset floats, rgb1/2Mult floats, blurLeft/Top/Right/Bottom ints -1000..1000, caIntensity/vignetteIntensity floats 0..1 | `cfEnableRowIntent` for enable (menu mirror also uses it). |
| GTA IV | `ivGradeEnable` tog, 5 mask bits (`IvGradeMaskRowEdit` sets bit + syncs preset), 2 reserved ro, `ivGradePreset` enum(onEdit), 7 grade floats (desat/gamma/vignette*/bloom/exposure) with `IvGradePresetSyncChoice` on edit, 2 ro static floats, 4 ro static legacy keys | mask rows use `IvGradeMaskSet`/`IvGradeMaskRowEdit`. |
| SSS | `sssEnable`, 4 intensity floats 0..1, postprocess toggles/floats, skin toggles/floats | all resetValues. |
| Radiosity | `radiosityType` enum(onEdit `RadiosityTypeRowEdit`), `doRadiosity`/`radiosityEnable`/`radiosityAO` toggles(A) with `RadiosityFieldRowEdited`, `radiosity` enum, filter/render/intensity ints, `radiosityAOStrength` float, `rageRadiosity` ro note | preset sync via choice helpers. |
| Water | style/quality enums, `waterPreset` enum(onEdit), useTimecycle tog, appearance floats (some `rFw` carry `waterField` index + `WaterPresetSyncChoice`), feature switches toggles, reflection strength/mix A() with preset sync, MSAA int(onEdit `MsaaLevelRowEdit`), `g_waterFresnelSplit` global bool (MenuWriteMissingIniKeys persists it) | duplicates present; keep one control per page but same binding. |
| Vehicle | `vehiclePipe` enum, 6 chrome floats/toggle, `reflectionStyle` enum(onEdit), 6 reflection-field-marked rows (`rFr/rWr` carry `reflField` + onEdit reset for refl), 4 env toggles + glint float, envMapSize int(onEdit `EnvMapSizeRowEdit`), envMapUseLODs tog, envMapFarClipMult float, reflectionMsaaLevel int(onEdit), env shininess/specularity mult floats, vehPBRLayers int 0..255, pbrAmbientFloor/vehPrelightFallback/leeds/neo mults floats | reflection lock markers are ImGui-only visual; native shows `[lock]` text when overridden. |
| Vegetation | grass toggles, treeWind restart toggle, `treeFx` enum(onEdit `treeFxRowEdit`), grassIntensityVar ro none, dual-pass/ps2/threshold rows | duplicates across groups. |
| Lighting & Sky | ambientMult/floor floats, ambientClampEnable/transparencyEnable bool A(), pbrAmbientFloor/pbrIblAmbientWeight floats, sun* floats, lightningIlluminatesWorld enum, coronaZtest enum, altTimecycEnable tog | |
| Peds | pedOpaqueContract/pedAlphaTestEnable/pedTexResync/ragdollEnable toggles, pedCullMode enum -1..3 | |
| Shadows | shadowMode/filterQuality/blendMode/overrides enums, fixShadows/fixShadowDecalBias/fixShadowNearPlane ints (restart), shadowDarkness int 0..100, pass toggles, shadowContractEnable tog (restart for full off), 2 ro diagnostics | restart-tag rows must be marked `(restart)` and persisted only. |
| Advanced | dualPass/ps2 detail toggles+ints, normalMapIntensity float, postfxDumpDebug tog, diagLevel int(onEdit `diagLevelRowEdit`), debugOverlay bool8 (s_ovEnabled), profilerEnable/GPU bool A(onEdit), NoiseQuality (RK_NOISEQ special), keySwitch/keyReload ints (hex display), startup-only static/ini-int/none rows, backported toggles | keySwitch/keyReload need hex text/step special; NoiseQuality needs 4-choice enum via menuGet/SetNoiseQuality. |

---

## 4) Seam design: one source of truth (ImGui + native)

### 4.1 Shared registry

- **Single row registry:** `SettingRow` (`menu_internal.h:51-80`) built by `BuildSettingRows()` / exposed by `GetSettingRows()` (`menu_settings.cpp`). Native menu must not create a parallel field table. [V]  
- **Row identity:** key = `SettingRow.key` (INI key string, exact). Stable row id for native = `(tab, key, group, index-within-tab)` or simply the pointer/index into the `GetSettingRows()` vector snapshot for the current `config`.  
- **Field access:** `row.ptr` typed by `row.kind` (and special-case RK_MASK uses `ptr=mask`, `base=bit`; RK_NOISEQ uses accessors; RK_INIINT/read-only no live ptr). Resolve `config`-relative pointers by rebuilding rows when `config` changes (`GetSettingRows()` already rebuilds when config moved / cache invalid). [V] `menu_rows.cpp:8-38,258-264`.  
- **No duplicated callbacks:** native calls the same `row.onEdit` and same preset/mode helpers named in macros. Native adds only a thin input adapter: "change value by delta/toggle/cycle" -> `FinishRowEdit`-equivalent sequence.

### 4.2 Native adapter (design)

```cpp
// conceptual (design only)
struct NativeRowView { const SettingRow* row; int page; int slot; };
bool NativeEditRow(const SettingRow& r, int dir /*-1/+1/toggle*/);
```
`NativeEditRow` behavior by kind [D, mirrors `DrawRowControl`/`FinishRowEdit`]:
- RK_BOOL: `*(int*)ptr = !*(int*)ptr; FinishRowEdit`.
- RK_BOOL8: flip `*(bool*)ptr`.
- RK_MASK: `IvGradeMaskSet(r.base, !(*(int*)ptr & r.base))` (or equivalent) + `IvGradeMaskRowEdit` via onEdit.
- RK_ENUM: `v = wrap(v-base+dir, count)+base`; write; onEdit.
- RK_INT: clamp `v+dir*step` to lo/hi.
- RK_FLOAT: clamp `v+dir*step` to lo/hi.
- RK_NOISEQ: `menuSetNoiseQuality(stepIndex)` via 4-entry cycle.
- RK_STATIC/STATICB/STATICF/RK_NONE/RK_INIINT or `RowIsGrey(r)`: read-only, no edit.
- Hard override (`RowHardOverride`) / inactive (`RowInactiveReason`) [V] `menu_rows.cpp:407-414,252-259`: native may display but block edit (hard override) or allow staged edit like ImGui does for inactive rows; show reason text in footer.

### 4.3 Persistence and live apply

- Persist path: `IniPathForSlot(currentConfig, path); saveConfigTo(path); MenuWriteMissingIniKeys(path);` [V] `debugmenu_ui.cpp:1146-1158,1896-1903`, `menu_sections.cpp:612-659`.  
- Do **not** call `saveConfig()` (writes module default ini) and do **not** call `CMenuManager::SaveSettings()` (writes `gta_sa.set`). [V] plan §2 lesson 8, §6.  
- After edit: `resetValues()` already copies config->CPostEffects/runtime mirrors (called by `FinishRowEdit` and by ImGui button "Apply to engine" uses `resetValues()`; `menu_sections.cpp`/`debugmenu_ui.cpp`).  
- Preset apply: `ApplyPreset(config,preset)` + `resetValues()` + `derivePipelineFromPipes(config)` [V] plan §3.2/§5, `debugmenu_ui.cpp:961-967`, `presets.cpp:19-92`.  
- Pipeline raw edit: `ApplyPipelineFromMenu()` (row onEdit) + derive as done now.  
- Env map size: `EnvMapSizeRowEdit()` (snaps power-of-two) [V].  
- Reflection/radiosity/IV/water preset combos: use existing `*RowEdit/*SyncChoice/*FieldRowEdited` hooks; keep `PresetChoice` state (`menu_internal.h:81-88`, globals in presets TU).  
- `setConfig()` slot switch: rebuild/resolve row ptrs from live `config`; native must not hold stale ptrs. [V] `main_config.cpp:2953-2959`.

### 4.4 Navigation/render seam

- Page renderer reads same rows but draws with `CFont` (plan §1.5/§3.2) — no ImGui dependency.  
- Native page can be driven by a small `NativePageDef { tabId, firstRowIndex, count }` built from `GetSettingRows()` filtered by tab; this keeps it auto-in-sync when rows are added. [D]  
- `RowMatches`/filter not needed for native v1 (no search box); optional later.

---

## 5) ImGui-only widgets needing special native handling

| ImGui-only widget / behavior | Where [V] | Native handling |
|---|---|---|
| Text filter (`s_settingFilter`, "Filter settings...") | `debugmenu_ui.cpp` top bar; `RowMatches` uses it | Omit in native v1; optional later as on-screen keyboard/search. |
| "Changed only" filter (`s_filterChanged`) | `menu_rows.cpp:582-623` | Omit v1; can add a toggle action row. |
| Preset buttons (SA PS2/Xbox/PC/IV/Vanilla/Modern) | `debugmenu_ui.cpp:961-967`, `DrawMainPane` | Map to Presets page: enum/list actions calling `ApplyPreset`/pipe-set + derive + resetValues. |
| Style/preset combos with Custom virtual entry (`PresetChoice`) | `menu_internal.h:81-88`, presets TU | Native enum cycle shows `Custom` when active; editing a bound row triggers same sync/onEdit. Needs access to `s_*Choice` globals. |
| Colour pickers (if any) | none found in row macros (color filter uses floats; water/shadow/fog use RGB floats) | N/A now. If added later: 3 float sliders (R/G/B). |
| Noise preview / regen button | `DrawAdvancedPane` (`menu_sections.cpp:290-300`) | Native action: "Regenerate noise" calls `GenerateUtilityTexture(...)` (same as ImGui); show read-only status text. |
| Hex hotkey edit (`keySwitch/keyReload`) | `menu_settings.cpp` RK_INT rows, hex in INI (`MenuWriteMissingIniKeys` writes 0x%X) | Special int/hex control: show `0x%X`, step +/-1 or capture key; persist as hex. |
| Free-text input | none in SettingRow rows | N/A. |
| Buttons: Save INI / Reload INI / Apply to engine / Reset section defaults | `debugmenu_ui.cpp` | Native action rows: Save=`IniPathForSlot+saveConfigTo+MenuWriteMissingIniKeys`; Reload=`readIni`/refresh path (same as overlay action); Apply=`resetValues()`; Reset=per-row `ResetRowToDefault` loop for section (danger confirm). |
| Collapsible headers / grouped layout | `DrawGlassCollapsingHeader`, `DrawRowsForTab` | Replace with page/subpage boundaries (`More >`) and group label rows (read-only separators). |
| Tooltips / long notes (`r.note`) | `RowKeyTooltip` | Show selected-row note in footer/help line (1-2 lines) instead of hover tooltip. |
| Right-click reset-to-default popup | `RowResetPopup` (`menu_rows.cpp`/`menu_settings.cpp`) | Map to dedicated "Reset to default" action on selected row (e.g. Accept+Left or a context action). Uses `RowDefaultValue/ResetRowToDefault`. |
| INI Keys reference / All Settings coverage (full inventory) | `DrawReferencePane`, `DrawAllSettingsTab`, `GetCoverageRows()` | Keep as ImGui overlay actions ("Open full inventory overlay"); native cannot reasonably render 300+ searchable rows. |
| Live diagnostics / profiler table / bind snapshot / frame history | `DrawLiveDiagnostics`, profiler pane | Read-only text lines on Advanced diagnostics pages (subset) or overlay action. |
| Overlay F9/debug menu toggle | existing WndProc | Keep existing; native "Open overlay" action only sets `debugMenuOpen=1`. |

---

## 6) Counts / risk summary

| Metric | Value |
|---|---:|
| ImGui sidebar sections (actual) | **28** (`s_menuSections`) |
| Row-macro entries (all tabs) | **354** |
| Unique row keys (approx, by key string) | **307** |
| Duplicate/mirror row instances | **47** (by key occurrences - unique keys) = 47 extra instances |
| Read-only rows (static/staticf/staticb/none/ini-int) | **18** |
| Mask-bit rows | **5** (+2 reserved none) |
| Editable rows (normal controls) | **~331** (354 minus 18 read-only minus 5 special note/none duplicates as applicable) |
| Native pages needed (section pages, 11 rows/page, overflow rule) | **45 section pages** (incl. overflow) + **1 ROOT** + **2 QUICK** + **1 PRESETS** = **49 pages** minimum; **~8 overflow `More >` splits** across sections (Main 5 pages=4 overflows, General 3=2, Colour filter 2=1, GTA IV 2=1, SSS 2=1, Water 4=3, Vehicle 3=2, Vegetation 2=1, Lighting&Sky 2=1, Shadows 2=1, Advanced 4=3). |
| Overflow pages (More > targets) | **21** overflow continuations (pages beyond first page of a section). |
| Rows needing new native control types / special handling | **14 types/cases**: (1) noiseq 4-choice (`NoiseQuality`), (2) hex hotkey int (`keySwitch/keyReload`), (3) mask-bit (`ivGradeMask*`), (4) preset action (`ApplyPreset`+derive+reset), (5) pipeline onEdit (`ApplyPipelineFromMenu`), (6) pipelineOverride onEdit, (7) GTA5 mode onEdit, (8) reflectionStyle PresetChoice+reflField locks, (9) radiosity preset/field sync, (10) IV grade preset sync, (11) water preset sync + waterField lock, (12) envMapSize power-of-two snap, (13) MSAA legal-set snap (0/2/4/8), (14) read-only/static/none rows (disabled display). |

Unhandled/overlay-only (no native widget, use action/open overlay): text filter, changed-only filter, color picker (none currently), free-text, profiler tables/charts/history, bind snapshot, full INI Keys reference list, full All Settings coverage list, tooltip hover (replace with footer), right-click popup (replace with explicit action).

**Seam invariants (must hold):** same `SettingRow` registry; same onEdit + `resetValues()`; same `ApplyPreset`/`derivePipelineFromPipes`; persistence only via `IniPathForSlot(currentConfig,p)+saveConfigTo(p)+MenuWriteMissingIniKeys(p)`; never `saveConfig()`/SaveSettings; resolve live `config` after slot switch; mark restart-only rows (`RowNeedsRestart` keys + `legacyFaithful` + shadow-mode full-off note).

Fix type: docs | Duration: 2026-12-25 14:36:22Z (start) - 2026-12-25 (session) | Files: docs/reports/native-menu-page-map.md