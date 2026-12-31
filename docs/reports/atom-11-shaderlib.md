# AT11 - Atom shader-library organization -> skygfx_plus include layout

Read-only survey. Atom root: `C:/O3DE/26.10/Gems/Atom`.
Our root: `C:/Dev/shaisse_hub/skygfx_plus/shaders`.

Goal: extract the *organization* ideas from Atom's `.azsli` library layering that
survive without the AZSL toolchain, and map them onto our SM3.0/D3D9 include set.

---

## 0. Files read

Atom (16): `PBR/Surfaces/StandardSurface.azsli`, `PBR/Surfaces/AnisotropicSurfaceData.azsli`,
`ShaderQualityOptions.azsli`, `PBR/LightingOptions.azsli`, `PBR/Microfacet/Brdf.azsli`,
`PBR/Microfacet/Ggx.azsli`, `PBR/MaterialUtils.azsli`, `PBR/LightingUtils.azsli`,
`PBR/Lighting/StandardLighting.azsli`, `PBR/Lighting/LightingData.azsli`,
`PBR/Lights/LightStructures.azsli`, `Pipeline/Forward/ForwardPassEvaluateLighting.azsli`,
`Pipeline/Forward/Readme.md`, `Materials/Pipelines/MainPipeline/ForwardPass_StandardLighting.azsli`,
`Materials/Types/StandardPBR.azsli`, `Materials/Types/StandardPBR_Defines.azsli`,
`Materials/Types/BasePBR.azsli`, `ShaderLib/PRE_HLSL_2021.md` (+ directory listings).

Ours (9): `include/PBR_Common.hlsl`, `include/gta5/RageLighting.hlsl`,
`include/Noise.hlsl`, `include/TemporalCommon.hlsli`, `include/VegBend.hlsl`,
`include/CommonMath.hlsl`, `include/WindHash.hlsl`, `include/colorSpace.hlsl`,
`ps/VehiclePBR_Modern.hlsl` (+ include graph via grep).

Corpus size: Atom gem holds **317 `.azsli` + 120 `.azsl` + 124 `.shader` + 2 `.srgi`**.
Ours holds **100 `.hlsl/.hlsli` files**, of which **8 are shared include headers**;
**16 entry files include at least one shared header** (plus 4 headers that include
other headers).

---

## 1. Atom's structure map

### 1.1 Three tiers, each with its own ShaderLib

| Tier | Location | Contents |
|------|----------|----------|
| Platform / RHI | `RHI/Assets/ShaderLib/Atom/RHI/` | `IndexFormat.azsli`, `VertexFormat.azsli` |
| Engine API | `RPI/Assets/ShaderLib/Atom/RPI/` | `Math.azsli`, `TangentSpace.azsli`, `ShaderResourceGroups/Default*Srg.azsli`, `Platform/Windows/AzslcPlatformHeader.azsli` |
| Feature / lighting | `Feature/Common/Assets/ShaderLib/Atom/Features/` | PBR, Shadow, PostProcessing, Pipeline, Math, LightCulling, RayTracing... (287 `.azsli`) |
| Material types | `Feature/Common/Assets/Materials/Types/` | `BasePBR.azsli`, `StandardPBR.azsli`, `EnhancedPBR.azsli`, `Skin.azsli`, `Eye.azsli` |
| Pipelines | `Feature/Common/Assets/Materials/Pipelines/{MainPipeline,LowEndPipeline,Mobile,MultiView}/` | `ForwardPass_*.azsli` glue |

Anchor: `RPI/Assets/ShaderLib/Atom/RPI/Math.azsli` is included by the BRDF layer
(`Brdf.azsli:17`) - lower tiers never include higher ones.

### 1.2 File taxonomy by extension

- `.azsli` - include-only library (no entry point)
- `.azsl` - a full shader with entry point(s)
- `.srgi` - Shader Resource Group declaration include
- `.shader` - pipeline/material asset descriptor

Atom separates "library" from "shader" by extension, so a file's role is visible
from its name. Include guards are uniformly `#pragma once` (every file read).

### 1.3 Options vs. defines vs. quality tiers

`PBR/LightingOptions.azsli:11-18` states the taxonomy explicitly:

- `#define ENABLE_*` - compile-time feature strip for *material types* (uber-shader pruning)
- `option ...` - runtime material-editor switches (72 `option bool o_*`, 6 `option enum class`, 1 int across the gem)

Every define is wrapped `#ifndef ... #define ... 1 #endif` (`LightingOptions.azsli:21-78`),
so an outer file or build flag can override it before include.

Quality is a thin translation layer, not a separate code path:
`ShaderQualityOptions.azsli:11-13` (`QUALITY_LOW_END_TIER1`), `:31` (`TIER2`) map tiers
onto the same `ENABLE_*` defines (`ENABLE_SHADOWS`, `ENABLE_LIGHT_CULLING`,
`ENABLE_AREA_LIGHTS`, `ENABLE_SPECULARAA`, ...). Only these two tier macros exist in
the whole gem.

`StandardPBR_Defines.azsli:10-33` shows the third axis: *pipeline capability*
defines (`PIPELINE_HAS_OBJECT_SRG`, `PIPELINE_HAS_DRAW_SRG`,
`MATERIALPIPELINE_SHADER_HAS_PIXEL_STAGE`) gate whole SRG/struct includes.

### 1.4 The Surface / LightingData struct pattern

`PBR/Surfaces/StandardSurface.azsli`:

- `class SurfaceSettings` (`:29`) - per-surface-but-uniform settings
- `class Surface` (`:39`) - plain data (`position`, `normal`, `baseColor`, `metallic`,
  `roughnessA`, `roughnessA2`, `specularF0`, `emissiveLighting`, AO...) plus methods
  (`:81-93`): `CalculateRoughnessA()`, `SetAlbedoAndSpecularF0()`,
  `GetDiffuseNormal()`, `GetSpecularNormal()`, `GetDefaultNormal()`.
- The getters are the seam: lighting code asks the surface for a normal instead of
  reaching into a field, so a variant surface (`AnisotropicSurfaceData.azsli`,
  `ClearCoatSurfaceData`, `TransmissionSurfaceData`) can override behaviour without
  touching the lighting loop.

`PBR/Lighting/LightingData.azsli:24` mirrors it for accumulators:
`diffuseLighting`, `specularLighting[MAX_SHADING_VIEWS]`, `diffuseResponse`,
`specularResponse`, `dirToCamera[]`, `multiScatterCompensation`, `brdf[]`, `NdotV[]`,
AO. `MAX_SHADING_VIEWS`/`GET_SHADING_VIEW_COUNT` are `#ifndef` defaults (`:16-22`)
for multiview (VR). Lifecycle is explicit methods: `Init()` (`:73`),
`CalculateMultiscatterCompensation()` (`:99`), `FinalizeLighting()` (`:106,:125`).

Pattern: **data struct + lifecycle methods + getters**, no free-floating globals.

### 1.5 BRDF as a micro-library split by concern

`PBR/Microfacet/`:

- `Brdf.azsli` - diffuse and specular *combinations* (`DiffuseLambertian:25`,
  `NormalizedDisneyDiffuse:33`, `DiffuseTitanfall:52`, `SpecularGGX:87`,
  `SpecularGGXMobile:131`, `ClearCoatGGX:151`)
- `Ggx.azsli` - the D and G terms (`NormalDistributionGGX:36`,
  `GeometricShadowingMaskingGGXCorrelated:52`), with `GGX_EPSILON 1e-8` (`:22`)
- `Fresnel.azsli` - the F terms

Each file includes only what it needs (`Brdf.azsli:17-19`: RPI Math, Ggx, Fresnel).
Functions are pure, take explicit parameters, and document units
(`roughnessA2` is "alpha roughness ^ 2", `Brdf.azsli:85`).

### 1.6 One file per light type

`PBR/Lights/` has `DirectionalLight.azsli`, `PointLight.azsli`, `DiskLight.azsli`,
`CapsuleLight.azsli`, `QuadLight.azsli`, `PolygonLight.azsli`,
`SimplePointLight.azsli`, `SimpleSpotLight.azsli`, `Ibl.azsli`, `Ltc.azsli`,
`Lights.azsli` (aggregator), and `LightStructures.azsli` (the GPU structs:
`DirectionalLight:5`, `SimplePointLight:18`, `PointLight:51`, `DiskLight:71`,
`CapsuleLight:91`, `QuadLight:114`, `PolygonLight:132`).
Structs are explicitly padded `[[pad_to(16)]]` (`:27`, `:46`) - the same
constant-buffer alignment discipline we hand-maintain in D3D9.

### 1.7 Forward pass: orchestration file, not a monolith

`Pipeline/Forward/` splits by data flow: `ForwardPassSrg.azsli`,
`ForwardPassVertexData.azsli`, `ForwardPassPipelineCallbacks.azsli`,
`ForwardPassDecals.azsli`, `ForwardPassDirectLighting.azsli`,
`ForwardPassIbl.azsli`, `ForwardPassOutput.azsli`, `ForwardPassEvaluateLighting.azsli`,
plus one file per light category.

`ForwardPassEvaluateLighting.azsli:20-44` is a short readable pipeline:
cull iterator -> `ApplyDecals_ForwardPass` -> `InitializeLightingData` ->
`ApplyDirectLighting_ForwardPass` -> `ApplyIbl_ForwardPass` -> `FinalizeLightingData`.
Entry point is overridable: `#ifndef EvaluateLighting #define EvaluateLighting EvaluateLighting_ForwardPass` (`:11-13`).

`Readme.md:1-40` documents the assumptions (tile-based light assignment, SRG
availability, supported light/shadow types) next to the code.

### 1.8 Material type = glue, not implementation

`Materials/Types/StandardPBR.azsli`:

- `:11` pull in `StandardPBR_MaterialInputs.azsli`
- `:13` branch on pipeline stage (`MATERIALPIPELINE_SHADER_HAS_PIXEL_STAGE`)
- `:15-24` enable feature blocks by macro call: `COMMON_OPTIONS_BASE_COLOR()`, `..._NORMAL()`, `..._CLEAR_COAT()`, `..._PARALLAX()`
- `:26-41` declare capability callbacks: `ShouldHandleParallax()`, `NeedsTangentFrame()`, `GetDepth(...)`
- `:44-47` assemble the stage pipeline from small eval files: `BasePBR_VertexEval`, `StandardPBR_PixelGeometryEval`, `..._SurfaceEval`, `..._LightingEval`
- `:49`/`:86` alternate stage variants (geometric pixel stage, depth-only)

`BasePBR.azsli` is the same shape with fewer `COMMON_OPTIONS_*` calls (`:13-18`).

The pipeline glue `MainPipeline/ForwardPass_StandardLighting.azsli` shows the
canonical include order (`:12-45`):

1. set stage defines (`OUTPUT_DEPTH`, `FORCE_OPAQUE`, `ENABLE_TRANSMISSION`, `ENABLE_CLEAR_COAT`)
2. include material defines via macro path `MATERIAL_TYPE_DEFINES_AZSLI_FILE_PATH` (`:25-27`)
3. include SRGs (`viewsrg_all.srgi`, `scenesrg_all.srgi`, `ForwardPassSrg.azsli`)
4. include vertex data + callbacks
5. include material type via `MATERIAL_TYPE_AZSLI_FILE_PATH` (`:39`)
6. include lighting evaluation (`:43`)
7. include vertex/pixel entry (`:45`)

### 1.9 Include-order discipline inside a library file

`PBR/Lighting/StandardLighting.azsli:13-26` is the clearest statement:

> "Include options first" -> options -> data types (`LightingData`, `StandardSurface`)
> -> utils (`LightingUtils`) -> BRDF (`Brdf.azsli`) -> helpers (`SampleBrdfMap`,
> `GoboTexture`) -> *then* define `GetDiffuseLighting` (`:28`) / `GetSpecularLighting`
> (`:45`) -> *then* include light implementations (`Lights.azsli`, `:61`).

The functions must exist before the light files that call them. Dependencies flow
downward and are visible in file order.

---

## 2. Our current layout

`shaders/include/` (all files below are ours):

| File | Lines | Declares GPU state? | Included by |
|------|------:|--------------------|-------------|
| `PBR_Common.hlsl` | 402 | no | 6 PS entries (`VehiclePBR_Modern`, `Glass_Vehicle`, `CarPaint_Reflections`, `Rubber_Vehicle`, `IBL_SkyCloud`, `SkinSSS`) |
| `gta5/RageLighting.hlsl` | 525 | no (consumer owns cbuffer, `:36-45`) | none yet |
| `Noise.hlsl` | 241 | **yes**: `s9`, `c49-c52` (`:48-52`) | 4 PS entries (`CloudsPS`, `SSAO`, `SSAO_Temporal`, `Water_Parallax`) |
| `TemporalCommon.hlsli` | 159 | no (pure math, `:8-14`) | 3 PS entries (`SSAO_Temporal`, `SMAA_Temporal`, `MotionBlur_Burnout`) |
| `VegBend.hlsl` | 237 | no (ALU only) | 3 VS entries (`grassSwayVS`, `ps2BuildingWindVS`, `xboxBuildingWindVS`) |
| `colorSpace.hlsl` | 336 | no (documents c28-c43 layout) | `unifiedPipe.hlsl` |
| `CommonMath.hlsl` | 131 | no | none yet (header says so, `:10-12`) |
| `WindHash.hlsl` | 47 | no (VS-safe) | not yet wired |

Our entry points are typically **one big file per pipeline stage** with several
`main_*` variants compiled from it - e.g. `VehiclePBR_Modern.hlsl:4-11` lists 7
entry points and `:410-1059` defines `main`, `main_ps2EnvSpecFx`, `main_specCarFx`,
`main_mobileVehicle`, `main_normMapVehicle`, `main_building`, `main_rubber`.
Includes are relative-path quoted (`#include "../include/PBR_Common.hlsl"`,
`VehiclePBR_Modern.hlsl:20`).

Observations:

- Guards are `#ifndef X_INCLUDED` (all 8 headers), not `#pragma once`.
- `PBR_Common.hlsl` is a single file with many commented sections: Fresnel
  (`:14-26`), GGX D (`:29`), Smith V (`:39`), env UV (`:57`), sun (`:69`),
  cloud noise (`:88-115`), CryEngine utilities (`:117-147`), unified reflection
  API (`:149-251`), RAGE normal/reflection helpers (`:253-400`).
- Name spacing is by prefix convention: `RAGE_*` (`RageLighting.hlsl:88-523`),
  `PBR_*` (`PBR_Common.hlsl:177-400`), `Noise*` (`Noise.hlsl:55-234`).
- Pure-math files already follow the "no samplers/uniforms" rule
  (`TemporalCommon.hlsli:8-14`, `RageLighting.hlsl:36-37`, `VegBend.hlsl:16-19`).
- `Noise.hlsl` is the exception: it owns `s9` and `c49-c52` (`:48-52`) and
  documents the register budget at `:10-26`.
- `RageLighting.hlsl` already has an Atom-style quality preset system
  (`RAGE_LIGHTING_QUALITY` 0/1/2 at `:59-81`, per-feature `#ifndef` override)
  and a provenance/contract header per function (`[V]`, `[IV]`, `[D]`).

---

## 3. Mapping table

| Atom pattern | Our equivalent | Verdict |
|---|---|---|
| Tiered ShaderLib (`RHI` -> `RPI` -> `Features`) with one-way includes (`Brdf.azsli:17`) | flat `shaders/include/`; `PBR_Common.hlsl` mixes math, env, noise, and RAGE helpers | **Partial** - we have one tier, not three; split `PBR_Common` by concern |
| Extension taxonomy: `.azsli` library vs `.azsl` entry vs `.srgi` SRG | `.hlsl` used for both entries and includes; `.hlsli` only for pure math (`SMAA.hlsli`, `TemporalCommon.hlsli`) | **Adopt** - use `.hlsli` for all no-GPU-state includes, `.hlsl` for entries |
| `#pragma once` guards | `#ifndef *_INCLUDED` | **Skip** - ours is equivalent and works in FXC; no reason to churn |
| Options vs defines vs quality tiers (`LightingOptions.azsli:11-18`, `ShaderQualityOptions.azsli:11`) | `RageLighting.hlsl:59-81` quality preset; most other headers have no feature switches | **Adopt** - RageLighting is the model; add the same preset pattern where variants exist |
| Every define wrapped `#ifndef` so an outer file overrides | `RageLighting.hlsl:60-81` does this; `PBR_Common.hlsl` has no switches | **Adopt** |
| Surface class: data + getters + lifecycle (`StandardSurface.azsli:39-94`) | free functions over loose parameters (`PBR_Common.hlsl:87`, `:177`, `:234`) | **Partial** - structs would help but SM3.0 register pressure and our per-entry PS_INPUT layouts fight it; keep free functions, add the *naming* discipline |
| LightingData accumulator with `Init`/`Finalize` (`LightingData.azsli:24-136`) | lighting is accumulated inline in each `main_*` (`VehiclePBR_Modern.hlsl:410+`) | **Skip for now** - refactoring 7 entry points is high risk; no functional gain |
| BRDF split: `Microfacet/{Brdf,Ggx,Fresnel}.azsli` | all in `PBR_Common.hlsl` sections | **Adopt** - split into `microfacet.hlsli` (Fresnel/GGX/Smith), `env.hlsli`, `noise_cloud.hlsli` |
| One file per light type + `LightStructures.azsli` (`PBR/Lights/`) | `RageLighting.hlsl` covers all light math in one file; our lights come from the game's own pipeline | **Partial** - keep one file, but group by section with a header index like `RageLighting.hlsl:110-192` |
| Forward pass orchestration file (`ForwardPassEvaluateLighting.azsli:20-44`) | each `main_*` is a self-contained 100-300 line function | **Partial** - we cannot restructure entry points cheaply; document the per-entry stage order instead |
| Material type = glue assembled from `*_Eval.azsli` files (`StandardPBR.azsli:44-47`) | monolithic `VehiclePBR_Modern.hlsl` with 7 entries | **Skip** - this is the AZSL material-pipeline concept; D3D9 has no material type system |
| Include order: options -> types -> utils -> BRDF -> lights -> entry (`StandardLighting.azsli:13-26`) | ad hoc; `PBR_Common.hlsl` is included first (`VehiclePBR_Modern.hlsl:20`) then registers are declared (`:32-69`) | **Adopt** - document and enforce one order per entry |
| Pure math libs declare no SRG/samplers (`TemporalCommon.hlsli:8-14`, `RageLighting.hlsl:36-37`) | `TemporalCommon`, `VegBend`, `RageLighting`, `CommonMath`, `WindHash`, `colorSpace` comply; `Noise.hlsl:48-52` does not | **Adopt / already aligned** - decide Noise's status explicitly (see §4.3) |
| Documented register/struct layouts (`LightStructures.azsli:27` `[[pad_to(16)]]`) | register contracts in comments (`VehiclePBR_Modern.hlsl:57-70`, `Noise.hlsl:10-26`) | **Aligned** - keep the comments; they are our equivalent of `[[pad_to]]` |
| Per-file provenance and units (`Brdf.azsli:85`, our `[V]/[IV]/[D]` in `RageLighting.hlsl`) | already strong in `RageLighting.hlsl:1-52` and `PBR_Common.hlsl:253-262` | **Already aligned** - best of both |
| Platform headers (`RPI/Platform/Windows/AzslcPlatformHeader.azsli`) | D3D9 fixed target, no platform layer | **Skip** |
| `option` keyword / material-pipeline macro paths (`MATERIAL_TYPE_AZSLI_FILE_PATH`, `ForwardPass_StandardLighting.azsli:25-39`) | FXC `/D` flags and per-shader `#define`s | **Skip** - toolchain-specific |

---

## 4. Ranked adoption list for SM3.0 / D3D9

What transfers is **file organization and contract documentation**, not the AZSL
material pipeline. Ranked by value / risk.

### 4.1 Rank 1 - Split `PBR_Common.hlsl` by concern into `.hlsli` libraries

Atom anchor: `PBR/Microfacet/{Brdf,Ggx,Fresnel}.azsli` (each includes only what it needs, `Brdf.azsli:17-19`).

Our `PBR_Common.hlsl` is 402 lines and serves 6 entries with four unrelated
concerns. Proposed split, keeping every function body byte-identical:

```
include/microfacet.hlsli   F_Schlick, SchlickFresnelScalar, D_GGX, V_SmithCorrelated,
                          F_SchlickLH, GetEnvmapFresnel, SmoothnessToRoughness,
                          EnergyConservation                      (from :14-147)
include/env.hlsli         SphereEnvMapUV, PBR_ReflectionUV,
                          PBR_ReflectionFresnel, PBR_EnvComposite   (from :51-251)
include/noise_cloud.hlsli NoiseHashSin2, NoiseCloudWorks3D,
                          NoiseCloudWorksFBM                       (from :88-115)
include/rage_helpers.hlsli PBR_ComputeTangentFrame, PBR_ReconstructNormal2Ch,
                          PBR_ReflectParallax, PBR_ReflLobeWeight (from :253-400)
```

`PBR_Common.hlsl` can stay as a compatibility umbrella that includes all four, so
the 6 existing include sites do not change. This is Atom's layering without a
build-system change. SM3.0 cost: zero (same inlined code).

### 4.2 Rank 2 - Standardize the include taxonomy and include order

Atom anchors: extension taxonomy (§1.2) and `StandardLighting.azsli:13-26` order comment.

- `.hlsli` = no GPU state (no `sampler`, no `register`, no `cbuffer`); `.hlsl` = entry point or state-owning header.
- Every include header gets a one-paragraph header block stating: purpose, declared registers (or "none"), SM3.0 constraints, and include path (we already do this in `TemporalCommon.hlsli:8-22`, `VegBend.hlsl:16-19` - apply it uniformly).
- Fix the order per entry: `#include` headers -> declare registers -> globals -> helpers -> entry functions. Today `VehiclePBR_Modern.hlsl` includes at `:20` but declares registers at `:32-69`; that is correct but undocumented, and other entries vary.

### 4.3 Rank 3 - Make the feature/quality switch layer explicit

Atom anchors: `LightingOptions.azsli:11-18` (defines vs options), `ShaderQualityOptions.azsli:11-31` (tier -> define translation).

`RageLighting.hlsl:59-81` already implements the whole pattern
(`RAGE_LIGHTING_QUALITY` 0/1/2, then per-feature `#ifndef RAGE_LIGHT_*`).
Transfer it:

- Add a single `include/quality.hlsli` with `SG_QUALITY_FAST/STANDARD/HIGH` and
  `#ifndef`-guarded feature macros for the toggles that already exist implicitly
  (cloud shadows, FBM octaves, SSAO taps, SMAA edge mode).
- Translate tiers once, in that file, instead of scattering `#if` in entries -
  exactly what `ShaderQualityOptions.azsli:13-73` does.
- Decide `Noise.hlsl` explicitly: it is the one "library" that owns registers
  (`s9`, `c49-c52`, `:48-52`). Either (a) keep it as a state-owning header and
  label it `.hlsl`, or (b) split `NoiseUniversal` sampling out so the math helpers
  become `.hlsli`. Atom's rule would pick (b); our register budget makes (a)
  defensible. Document the choice.

### 4.4 Rank 4 - Section index + contract comments inside big includes

Atom anchor: `LightStructures.azsli` (one struct per light, 140 lines with a comment each) and `Brdf.azsli` (units documented per function).

`RageLighting.hlsl` is already the best example (`:83-110` utilities, `:110-190`
punctual, `:192-224` BRDF, `:226-265` Fresnel, `:267-359` ambient, `:361-414` IBL,
`:416-460` shadow, `:462-477` back-lighting, `:479-523` composites). Add a table
of contents at the top and apply the same to `PBR_Common.hlsl` and `Noise.hlsl`.
No code change, purely navigational value.

### 4.5 Not worth adopting

- Material type / pipeline glue (`StandardPBR.azsli`, `ForwardPass_StandardLighting.azsli`) - needs the AZSL material pipeline and `option` reflection.
- `Surface`/`LightingData` class lifecycle - would require rewriting 7 entry points for no SM3.0 benefit, and structs can increase register pressure.
- `#pragma once` - our `#ifndef` guards are equivalent.
- Platform / SRG layers - D3D9 fixed function state, no SRG model.
- `real`/`half` type abstraction - SM3.0 is `float`-only in practice.

---

## 5. Non-transferable: what is AZSL-toolchain-specific

These look like organization but depend on the Atom Shader System:

- `option` declarations and their runtime reflection (`LightingOptions.azsli:82-111`)
- macro include paths resolved by the material pipeline (`MATERIAL_TYPE_AZSLI_FILE_PATH`, `ForwardPass_StandardLighting.azsli:25-39`)
- `.srgi` SRG generation and `PassSrg::`/`ViewSrg::` namespaces (`LightingData.azsli:92`)
- `[[pad_to(16)]]` attribute (`LightStructures.azsli:27`) - we do this by hand
- `.shader` pipeline assets and per-stage entry selection (`MATERIALPIPELINE_SHADER_HAS_PIXEL_STAGE`, `StandardPBR.azsli:13`)
- HLSL-version compatibility shims (`PRE_HLSL_2021.md`) - FXC is fixed at SM3.0

D3D9/FXC gives us none of that, but it gives us the same *file-level* freedom:
include-only headers, `#ifndef` feature strips, and documented register contracts.

---

## 6. Summary

**Files read: 25** (16 Atom, 9 ours), plus directory listings.

**Top 3 adoptions:**

1. **Split `PBR_Common.hlsl` by concern** into `microfacet.hlsli` / `env.hlsli` /
   `noise_cloud.hlsli` / `rage_helpers.hlsli`, keeping `PBR_Common.hlsl` as a
   compatibility umbrella (Atom: `Microfacet/{Brdf,Ggx,Fresnel}.azsli`).
2. **Standardize the include taxonomy and order**: `.hlsli` = no GPU state,
   `.hlsl` = entry/state, one documented include order per entry
   (Atom: `.azsli` vs `.azsl`, `StandardLighting.azsli:13-26`).
3. **Centralize quality/feature switches** in one `quality.hlsli` that translates
   tiers to `#ifndef` feature macros, generalizing what `RageLighting.hlsl:59-81`
   already does (Atom: `ShaderQualityOptions.azsli:13-73`).
