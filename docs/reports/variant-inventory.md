# Variant Inventory - multi-variant systems and their unification targets

Scope: every major family that ships more than one implementation of the same
job. Line spans are from the working tree at time of writing; savings are
estimates, labelled as such.

Convention: "SHOULD follow" names an existing in-tree pattern, not a new idea.
Available patterns: `zstate.h` (single-owner device state), `StateProfile`
(statecontract.h), `WaterProfile` (waterPipe.h), `ReflectionProfile`
(vehicle_env.cpp), `quality.hlsli`, `PresetProfile` (presets.cpp).

---

## 1. Vehicle pipe

Entry point: `CCustomCarEnvMapPipeline__CustomPipeRenderCB_Switch`
(vehiclePipe.cpp:3287) -> `vehiclePipe_switchDispatch` (vehiclePipe.cpp:3212).

| Variant | Entry (file:line) | Span | What differs |
|---|---|---|---|
| PS2 | vehiclePipe.cpp:195 | 446 | Own blend/alpha-test handling, PS2 env-map path, per-material state, no PBR registers |
| Specular | vehiclePipe.cpp:641 | 176 | Simple specular env, no normal map, minimal state save |
| Xbox | vehiclePipe.cpp:817 | 286 | Xbox env map + own texture stages, separate state block |
| IV ("leeds") | vehiclePipe.cpp:1103 | 196 | GTA IV paint look, `IV_Sub(IV_* )` gating, own shader pair |
| Mobile | vehiclePipe.cpp:1299 | 166 | `mobileVehicleVS/PS`, UG_mod gating |
| PBR / modern | vehiclePipe.cpp:1465 | 1516 | Full PBR: c22/c23 via `pipeUploadPBR`, IBL, cloud shadow, TAC alpha, BRDF, dual-pass, material overrides |
| Env (legacy) | vehiclePipe.cpp:2981 | 231 | Legacy env-map-only path |

Shared infra already split out: `vehicle_state.cpp` (931: state save/restore,
TAC alpha, blend map, dedupe), `vehicle_env.cpp` (900: env matrix,
`ReflectionProfile`), `vehicle_glass.cpp`, `vehicle_specular.cpp`,
`neoCarpipe.cpp` (1317: GTA V-style `CarPipe` class).

What differs between variants: state captured/restored (each callback keeps
its own ad-hoc set), constants uploaded, PS/VS pair, alpha-test/blend policy,
texture stage count, and receipts. The PBR variant is 3-4x the size of every
other variant combined because it absorbed all of the new features instead of
the features being layered onto a shared core.

SHOULD follow: **`WaterProfile`-style variant profile** (structural mirrors +
tunables) consumed by ONE render callback, with state handled by
**`StateProfile`/`zstate.h`** and reflection by **`ReflectionProfile`**. Neo's
`CarPipe` is the closest existing skeleton of that shape.

---

## 2. Building pipe

Entry point: `CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch`
(buildingPipe.cpp:4882).

| Variant | Entry (file:line) | Span | What differs |
|---|---|---|---|
| PS2 | buildingPipe.cpp:2234 | 399 | PS2 prelit path, own texture binds, no PBR registers |
| Xbox | buildingPipe.cpp:2633 | 210 | Xbox vertex colour path + wind (`setWindParams`) |
| Sphere | buildingPipe.cpp:2843 | 165 | `sphereBuildingVS`, UV-sphere env mapping |
| PBR | buildingPipe.cpp:3663 | 1051 | PBR registers, TAC alpha, BRDF, terrain splat, DN params, material profiles, receipts |
| IV | iv_mode.cpp / GTAIVBuilding_vs | - | IV façade, separate shader pair |

Shared infra: the `bld*` helper block (buildingPipe.cpp:189-2233, ~2000 lines)
is shared by all variants, but each variant re-implements its own
save/restore, texture bind, alpha-test, and receipt logic inline.

SHOULD follow: same as vehicle - one callback + **variant profile**, state via
**`StateProfile`/`zstate.h`**, texture alpha via the material TAC (family 7),
ambient via `pipeline_ambient.cpp`.

---

## 3. Water styles

Entry: `waterPipe_setRenderState` (waterPipe.cpp:2190) /
`waterPipe_restoreRenderState` (waterPipe.cpp:2387); style selected by
`WaterShaderStyle` (waterPipe.cpp:104).

| Variant | Entry / shader | What differs |
|---|---|---|
| Xbox (default) | `main` (fallback) | Default WaterProfile row (waterPipe.h:113) |
| IV | waterPipe.cpp:1911 preset, `Water_IV.cso` | IV preset constants |
| V | waterPipe.cpp:1916 preset, `Water_V.cso` | watertune preset |
| GTA5 | waterPipe.cpp:1921, `IDR_WATER_GTA5` | RAGE port, `WaterGTA5Profile()` (waterPipe.cpp:1630) resolved via `WaterProfileForStyleExt` (1672) |

This family is **already unified**: one VS, one draw-state body, four
`WaterProfile` rows, and a `static_assert` pin block (waterPipe.cpp:2401).
The only residual duplication is the parallel lookup
`WaterProfileForStyleExt` next to `waterProfileForStyle`.

SHOULD follow: **`WaterProfile`** - it is the reference design the others
should copy. Small cleanup: fold the GTA5 row into `waterProfileForStyle`.

---

## 4. PostFX colour filters

Dispatch: `CPostEffects::ColourFilter_switch` (postfx.cpp:5937); enum
`COLORFILTER_*` at skygfx.h:1041-1049.

| Variant | Entry (file:line) | Span | What differs |
|---|---|---|---|
| PC / NONE | postfx.cpp:3703 | 41 | Game's own PC filter |
| PS2 | postfx.cpp:3617 | 86 | PS2 filter, blur flag, own state restore |
| Mobile | postfx.cpp:3528 | 89 | Mobile filter, UG_mod gate |
| III / VC / VCS | `ColourFilter_Generic` postfx.cpp:2889 | 44 | Parameterised by trails PS (`iiiTrailsPS`, `vcTrailsPS`) |
| Modern | postfx.cpp:2933 | 595 | Grading PS, tonemap LUT, s1 auto-exposure, SMAA/SSAO/motion-blur coupling, front-buffer sync |
| GTAIV | switch case postfx.cpp:6327 | - | Bypass + shader unbind |

`_Generic` is the one variant already parameterised. `_Modern` owns ~600 lines
of the chain and is the de-facto real path; the others are near-stubs.

SHOULD follow: **`PresetProfile`**-style `FilterProfile { ps, blur, usesGrading,
usesTonemap, usesAutoExposure, stateRestore }` with ONE `ColourFilter_Apply`.
The existing `_Generic(rgb1, rgb2, ps)` signature is proof the shape works.

---

## 5. Corona / sprite / point-light windows

Files: `coronaShield.cpp` (1993), `spriteFlushShield.cpp` (1132).

| Variant | Entry (file:line) | What differs |
|---|---|---|
| Corona blend | CoronaWinFamily[0], coronaShield.cpp:871 | capture/restoreExit/restoreClose trio |
| Corona depth | CoronaWinFamily[1] | same trio |
| Corona alpha-test | CoronaWinFamily[2] | same trio |
| Corona raw | CoronaWinFamily[3] | same trio (no distinct close) |
| Sprite flush | `SpriteFlushShield_Capture` spriteFlushShield.cpp:95, `SpriteFlushIndexedDraw_hook` :891 | Full device replay, blend/z sanitise, texture-stage replay, reapply consensus |
| Point-light | `PostFxFlush_701FE9_hook` spriteFlushShield.cpp:1038; `pointLightSpriteFix` skygfx.h:928 | Point-light sprite fog/colour, shares the sprite window |
| PostFX flush | PostFxFlush hook :1038 | Window spanning the postfx chain |

Already partially unified: `CoronaWinFamily` is a table of function trios and
`StateProfile` (statecontract.h) is the single state definition (the old private
`SP_`/`SC_` copy was removed - coronaShield.cpp:218 comment).

SHOULD follow: **`StateProfile` + `zstate.h`**, extended so the sprite flush is
just another profile row rather than a parallel 1100-line state machine.

---

## 6. Ped contract

File: `chars.cpp` (1983); shaders `pedPBRVS.hlsl`, `SkinSSS.hlsl`,
`SkinEnhance.hlsl`, `HairEnhance.hlsl`; hook `skinNodeHook.cpp`.

| Variant / stage | Entry (file:line) | What differs |
|---|---|---|
| Entry contract | chars_PedEntryContract chars.cpp:1221 | ONE Z capture for the span, zstate forces |
| Dual-layer alpha test | chars_setAlphaTestTwoLayer :642 | Two-layer alpha-test policy |
| Dual-layer zwrite | chars_setZWriteTwoLayer :659 | Two-layer zwrite policy |
| Opaque capture/enforce/restore | :737 / :816 / :865 | Local `CharsOpaqueState` (parallel to StateProfile) |
| Stage0 texture resync | chars_PedStage0Resync :935 | Texture bind repair, multimat/white receipts |
| Stage0 handback | chars_PedStage0HandBack :1139 | Restores stage0 after the ped span |
| SSS blur | chars_drawSSSBlur :226 | Own rasters + camera swap |

The ped path already uses `ZState_*`, but it carries its own
`CharsOpaqueState`/`CharsPedSpan` structs instead of `StateProfile` rows.

SHOULD follow: **`StateProfile` (`SP_PedSkinOpaque` already exists) +
`zstate.h`**, with the two-layer alpha-test/zwrite policy expressed as profile
fields.

---

## 7. Material classification (TexInfo / BRDF / TAC)

Three overlapping classifiers plus duplicated texture decoders.

| Classifier | Entry (file:line) | Output | Consumers |
|---|---|---|---|
| TexInfo | `TexInfo` skygfx.h:1183, `FindTexInfo`/`RwTextureGetTexDBInfo` | `materialType`, `surfaceType`, detail/dualpass/zwrite flags | all pipes |
| BuildingMaterialClass | building_materials.h:25, `BuildingMaterials_Resolve` :314 | 17 classes + `BuildingMaterialProfile` tunables | building PBR |
| BRDF SurfaceType | brdfLibrary.h:36, `ClassifyVisualSurface` :685 / `ClassifySurfaceTypeByName` :699 / `GameplayClassFromVisual` :708 | visual + gameplay surface | vehicle + building PBR |
| TAC (tex alpha) | `bldClassifyTextureAlpha` buildingPipe.cpp:3205 | OPAQUE/CUTOUT/FADED/UNKNOWN | building PBR |
| TAC (vehicle) | `vehClassifyTextureAlpha` vehicle_state.cpp:221 | same enum, separate copy | vehicle PBR |
| TAC (tree) | treeWind.cpp:268-355 | same decode, third copy | vegetation |

Duplicated helpers (near-identical bodies):

- Raster -> D3D9 texture: `bldRasterToD3DTex` (buildingPipe.cpp:3178),
  `vehRasterToD3DTex` (vehicle_state.cpp:134),
  `chars_rasterToD3DTex` (chars.cpp:910),
  `RadiosityRasterToD3DTex` (postfx.cpp:2392),
  `SkinNode_RasterToD3DTex` (skinNodeHook.cpp:132),
  `EnvRasterToD3DTex` (envmap.cpp:338),
  `MirrorRasterToD3DTex` (mirrorPass.cpp:538).  **7 copies.**
- Texel alpha + format bpp + DXT1/3/5 block decoders: buildingPipe.cpp
  :3099-3178, vehicle_state.cpp:55-134, treeWind.cpp:268-355.  **3 copies.**

SHOULD follow: **one `TexInfo`-centric classification pipeline** - TexInfo as
the record, BRDF as the surface resolver, one shared `texAlphaClassify` +
`rasterToD3DTex` utility module. This is the family with the most
byte-identical duplication and the lowest behavioural risk.

---

## Ranked unification plan

| # | Family | Pattern to adopt | Est. line savings | Risk | Why this rank |
|---|---|---|---|---|---|
| 1 | Material classification | TexInfo record + one `texAlphaClassify` + one `rasterToD3DTex` | 300-450 | Low | 7 raster copies + 3 alpha copies; pure functions, no render state, easy to verify by receipt parity |
| 2 | Vehicle pipe | `WaterProfile`-style variant profile + `StateProfile` + `ReflectionProfile` | 1200-1600 | Med-High | Largest single blob (PBR 1516); every variant re-owns state; high regression surface, needs capture diffs |
| 3 | Building pipe | same variant-profile shape, `StateProfile` for state | 600-900 | Med-High | PBR 1051 + 4 variants; shares the `bld*` block already, so the split is natural but blend/alpha-test is fragile |
| 4 | PostFX colour filters | `FilterProfile` + one `ColourFilter_Apply` | 300-500 | Medium | `_Generic` already proves the shape; `_Modern` is the hard case (LUT/auto-exposure coupling) |
| 5 | Corona/sprite/ped state | `StateProfile` rows + `zstate.h` | 150-300 | Medium | Already half-migrated (CoronaWinFamily table, `SP_PedSkinOpaque`); finishing it removes parallel state structs |
| - | Water styles | (already `WaterProfile`) | ~20 | Low | Reference design; only fold `WaterProfileForStyleExt` into `waterProfileForStyle` |

### Top 5 unification targets
1. **Material classification** (TexInfo / BRDF / TAC + shared raster/alpha utils)
2. **Vehicle pipe** (7 callbacks -> 1 callback + variant profile)
3. **Building pipe** (5 callbacks -> 1 callback + variant profile)
4. **PostFX colour filters** (9 branches -> FilterProfile)
5. **Corona / sprite / ped state** (finish the `StateProfile` migration)

### Sequencing note
Do #1 first: it is a dependency of #2 and #3 (the pipes call the alpha
classifier and raster helper). Then #5 (state) before #2/#3, so the pipe merge
lands on top of a single state owner instead of re-inventing one. #4 is
independent and can run in parallel.
