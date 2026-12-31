# Atom (O3DE) lighting → skygfx_plus

Lane: AT4 (read-only research). Sources inspected: the O3DE checkout at
`E:/dev(dave)/sdks/o3de` (Atom renderer + AtomLyIntegration). Paths below are
relative to that root unless prefixed with `skygfx_plus/`. No code was edited;
this report is the only deliverable.

---

## 0. TL;DR

- Atom's forward renderer is **tiled forward ("Forward+"), not a 3D cluster
  grid**: 16×16 screen tiles, each split into up to **8 depth bins** (a 32-bit
  depth-occupancy mask is collapsed to `1<<logMaxBins` bins). Light assignment
  runs in two compute passes (cull → remap); the forward shader walks a compact
  per-bin list.
- Light types: directional, simple point, simple spot, sphere ("point with
  bulb radius"), disk (spot with area), capsule, quad, polygon, plus decals.
  Area lights are evaluated analytically (sphere/disk/capsule) or with
  **LTC** (quad/polygon).
- BRDF: Lambertian diffuse (normalized Disney only when SSS is on),
  **GGX D + height-correlated Smith G + Schlick F**, split-sum IBL with a
  BRDF LUT, and multiscatter compensation.
- AO: half-res SSAO compute with LDS reuse, depth-aware blur, depth-aware
  upsample, multiplied into the diffuse+SSS buffer. Specular occlusion is a
  material-map input, not derived from SSAO.
- Best SM3.0-feasible ports for us: **depth-bin narrowing on the CPU culler**,
  **sphere-light intensity normalization**, **analytic env-BRDF (Lazarov)**,
  and the **half-res SSAO → blur → upsample pass shape**. LTC area lights are
  feasible but rank last.

---

## 1. Light types and delegates

### 1.1 Feature processors (GPU side)

`Gems/Atom/Feature/Common/Code/Source/CoreLights/`:

| Light | Feature processor | Photometric unit |
|---|---|---|
| Directional (sun) | `DirectionalLightFeatureProcessor.cpp` | Lux (`m_rgbIntensityLux`) |
| Simple point (no volume) | `SimplePointLightFeatureProcessor.cpp` | Candela |
| Simple spot (no diameter) | `SimpleSpotLightFeatureProcessor.cpp` | Candela |
| Sphere (point + bulb radius) | `PointLightFeatureProcessor.cpp` | Candela |
| Disk (area spot, optional cone) | `DiskLightFeatureProcessor.cpp` | Candela |
| Capsule | `CapsuleLightFeatureProcessor.cpp` | Candela |
| Quad (rect area) | `QuadLightFeatureProcessor.cpp` | Nits |
| Polygon (N-gon area) | `PolygonLightFeatureProcessor.cpp` | Nits |

GPU structs: `Gems/Atom/Feature/Common/Assets/ShaderLib/Atom/Features/PBR/Lights/LightStructures.azsli:5-140`
(`DirectionalLight:5-14`, `SimplePointLight:18-28`, `SimpleSpotLight:32-47`,
`PointLight:51-62`, `DiskLight:66-87`, `CapsuleLight:91-103`,
`QuadLight:107-128`, `PolygonLight:132-140`).

Photometric unit enum and conversions:
`Gems/Atom/Feature/Common/Code/Include/Atom/Feature/CoreLights/PhotometricValue.h:23-28`
(Candela / Lux / Nit, `LuxToNitsRatio = 1/PI`), EV100 helpers in
`.../ShaderLib/Atom/Features/CoreLights/PhotometricValue.azsli:10-22`.

### 1.2 Delegates — where `LightDelegateManager` went

**There is no `LightDelegateManager` symbol in this checkout.** A full-tree grep
finds only the delegates themselves. The manager has been retired in favour of
per-shape delegate objects owned by the component controller:

- `Gems/AtomLyIntegration/CommonFeatures/Code/Source/CoreLights/LightDelegateBase.h:29-35`
  — `template<typename FeatureProcessorType> class LightDelegateBase : public LightDelegateInterface`.
- `.../AreaLightComponentController.cpp:692-756` — `CreateLightShapeDelegate()`
  switches `LightType` → `SimplePointLightDelegate`, `SimpleSpotLightDelegate`,
  `SphereLightDelegate`, `DiskLightDelegate`, `CapsuleLightDelegate`,
  `QuadLightDelegate`, `PolygonLightDelegate`.
- Each delegate drives its feature processor through
  `GetLightHandle()` (`LightDelegateBase.h:76`) and shape notifications
  (`OnShapeChanged`, `:83`).

So "Atom's lighting types" = the eight feature processors above, each with a
matching delegate that maps an editor shape (sphere/disk/capsule/quad/polygon)
onto the light.

### 1.3 Materials that consume them

`StandardPBR` (`Gems/Atom/Feature/Common/Assets/Materials/Types/StandardPBR.azsli`)
and `EnhancedPBR` (`.../EnhancedPBR.azsli`) are the two material types named in
the request; both are built on `BasePBR` and share the same light-evaluation
library (`ForwardPassEvaluateLighting.azsli`). EnhancedPBR adds SSS,
anisotropy, detail layers and dual-specular; StandardPBR is the baseline.

---

## 2. Culling / clustering design

It is **2.5D tiled forward** (`Forward+`): screen tiles × depth bins, no 3D
cluster grid. The design is NVIDIA's NVLC ("NVIDIA light culling") vendored into
Atom (`NVLC.azsli` keeps the NVIDIA copyright header).

### 2.1 Geometry of the grid

- Tile: **16×16 px** (`LightCullingShared.azsli:14-15`, matching
  `LightCullingConstants.h:18-19`).
- Depth bins per tile: **up to 8** (`NVLC_MAX_BINS 8`, `NVLC.azsli:33`);
  the tile mask is 32 bits, subdivided into `1 << logMaxBins` bins
  (`NVLC.azsli:61-72`, `:111-123`).
- Max light entries per bin: **256** (`NVLC_MAX_POSSIBLE_LIGHTS_PER_BIN`,
  `NVLC.azsli:32`), stored as `lightIndex << 16 | binMask`
  (`NVLC.azsli:80-88`).
- Light types culled per tile: 7 + decals
  (`LightCullingShared.azsli:17-18`; `LightCullingPass.h:79-89`).

### 2.2 Pass 1 — tile prepare (depth analysis)

`Gems/Atom/Feature/Common/Assets/Shaders/LightCulling/LightCullingTilePrepare.azsl`

- One thread per pixel, 16×16 group (`:263-267`).
- Reads the MSAA depth buffer (variants None/2x/4x/8x, `:25`, `:283-326`) plus
  min/max transparent depth buffers (`:71-75`, `:193-208`).
- Computes tile min/max view-space Z through shared memory atomics
  (`:53-65`), then a **32-bit mask with one bit per depth slice where opaque
  geometry exists** (`DepthSamplesToBinMask4x`, `:211-236`; diagram `:27-40`).
- Chooses the bin count from tile depth range: `ratio = tileZ`, `logMaxBins =
  clamp(log2(ratio), 0, 3)` (`:169-190`) and packs
  `{zNear, zFar|logMaxBins, mask, overflow}` into RGBA32_UINT.
- Reversed-depth support via macros (`NVLC.azsli:45-59`).

### 2.3 Pass 2 — cull (per-tile light intersection)

`Gems/Atom/Feature/Common/Assets/Shaders/LightCulling/LightCulling.azsl`

- One threadgroup per tile (`:560-567`, `:586-643`).
- Builds a view-space AABB for the tile from its four corners at zNear/zFar
  (`BuildAabb`, `:536-558`).
- Per light type, a conservative volume test against the AABB:
  sphere-AABB (`:77-90`), sphere-cone (`TestSphereVsCone`, `:94-108`),
  hemisphere (`TestAabbVsLightHemisphere`, `:110-123`), then
  `IsObjectInsideTile()` (`NVLC.azsli:139-177`) which converts the light's Z
  extent to mask bits and ORs the covered bins into the packed entry.
- Visible lights are appended to `groupshared` storage up to 256
  (`MarkLightAsVisibleInSharedMemory`, `:193-201`), per light type, with
  `END_OF_GROUP` markers (`:467-479`). Decals are bitonic-sorted by sort key
  before writing (`:155-191`).

### 2.4 Pass 3 — remap (compaction for the forward shader)

`Gems/Atom/Feature/Common/Assets/Shaders/LightCulling/LightCullingRemap.azsl`

- Reads the raw list + per-tile count, scatters light indices into per-bin
  groups in shared memory (`:70-91`), compacts with `countbits` (`:100-123`),
  writes `END_OF_LIST` terminators (`:156-166`) and stores the worst-bin count
  + overflow bit back into the tile data (`:141-154`, `:188-216`).
- Overflow means flickering lights are possible (`:199-201`).

### 2.5 Forward-shader iteration

`Gems/Atom/Feature/Common/Assets/ShaderLib/Atom/Features/LightCulling/LightCullingTileIterator.azsli:15-74`

- `tileId = svPosition.xy >> 4` (`ComputeTileId`, `LightCullingShared.azsli:26-32`).
- `bin = NVLC_GetBin(viewZ, tileLightData)` (`NVLC.azsli:126-136`), then a
  linear walk of the remapped list until `END_OF_GROUP` (`:47-65`).
- `ENABLE_LIGHT_CULLING=0` falls back to `InitNoCulling()` (`:17-21`;
  default is 1, `LightingOptions.azsli:25-27`).

### 2.6 Pass wiring

`LightCullingPass` is a compute pass (`LightCullingPass.h:25-32`), wired as
`LightCullingPass` in `Gems/Atom/Feature/Common/Assets/Passes/MainPipeline.pass:94-95`
(with its outputs consumed at `:182-189`, `:251-258`, `:401`). The separate
`DepthExponentiationPass` (`CoreLights/DepthExponentiationPass.cpp`) is for
shadow-map ESM encoding, **not** for the light-culling bins.

---

## 3. Forward-pass application

`Gems/Atom/Feature/Common/Assets/ShaderLib/Atom/Features/Pipeline/Forward/ForwardPassEvaluateLighting.azsli:20-44`:

1. `InitializeLightingData` (BRDF LUT lookup, `LightingData.azsli:73-97`).
2. Decals (`ApplyDecals_ForwardPass`).
3. Direct lighting (`ApplyDirectLighting_ForwardPass`).
4. IBL (`ApplyIbl_ForwardPass`).
5. `FinalizeLightingData` (AO multiply, enable masks, `LightingData.azsli:106-123`).

`ForwardPassDirectLighting.azsli:22-66` fixes the order:
directional → simple point/spot → point(sphere) → disk → capsule → quad →
polygon, each only if the corresponding option is enabled
(`LightingOptions.azsli:84-99`).

Per-type utility classes do the actual math:

- **Directional**: `PBR/Lights/DirectionalLight.azsli:39-72` — `litRatio` from
  the single shadowed directional light, angular radius widens the specular
  direction (`:56-62`). Only one directional light can cast shadows
  (`Forward/Readme.md:20-22`; CSM data `ViewSrg.azsli:75-109`, 4 cascades).
- **Sphere/point**: `PointLight.azsli:65-104` — see §4.
- **Disk**: `DiskLight.azsli:92-183` — closest point on disk, penumbra
  smoothstep for the cone (`:121-131`), bulb-radius specular normalization
  (`:178`).
- **Capsule**: `CapsuleLight.azsli:60-119` — analytic line-segment Lambert
  integration, no LTC.
- **Quad / polygon**: LTC (`Ltc.azsli`; `QuadLight.azsli:133-147`,
  `PolygonLight.azsli:76`).

Shadow types and per-light shadow mechanisms are documented in
`Forward/Readme.md:13-40`: CSM for directional, atlas-projected shadow maps for
spot/disk/simple spot, 6-face cube for sphere, ESM/PCF filters
(`ViewSrg.azsli:53-70`, `:97-103`).

---

## 4. BRDF terms

All in `Gems/Atom/Feature/Common/Assets/ShaderLib/Atom/Features/PBR/Microfacet/`.

| Term | Function | Anchor |
|---|---|---|
| Diffuse, Lambert | `DiffuseLambertian` = `albedo * NdotL * INV_PI * diffuseResponse` | `Brdf.azsli:25-29` |
| Diffuse, normalized Disney | `NormalizedDisneyDiffuse` (uses `FresnelSchlickF90`) | `Brdf.azsli:33-48` |
| Diffuse, Respawn/Titanfall | `DiffuseTitanfall` (single + multi scatter approximation) | `Brdf.azsli:52-76` |
| **D**, GGX | `NormalDistributionGGX` = `a2 / (PI * b²)`, `b = (NdotH²(a2-1)+1)` | `Ggx.azsli:36-41` |
| **G**, height-correlated Smith | `GeometricShadowingMaskingGGXCorrelated` = `0.5 / (ggxV + ggxL)` (the `1/(4 NdotL NdotV)` is folded in) | `Ggx.azsli:52-59` |
| **F**, Schlick | `FresnelSchlick` / `FresnelSchlickF90` | `Fresnel.azsli` |
| Specular GGX | `SpecularGGX` = `D * G * F * NdotL * multiScatterCompensation` | `Brdf.azsli:87-108` |
| Anisotropic GGX | `NormalDistibution_AnisotropicGGX` / `ShadowingMasking_AnisotropicSmithGGXCorrelated` / `AnisotropicGGX` | `Ggx.azsli:70-101`, `Brdf.azsli:110-129` |
| Mobile GGX (SIGGRAPH 2015) | `SpecularGGXMobile` | `Brdf.azsli:131-149` |
| Clear coat | `ClearCoatGGX` (Kelemen G) + `ClearCoatSpecular` | `Brdf.azsli:151-185` |
| Importance sampling | `ImportanceSampleGGX` | `Ggx.azsli:112-135` |
| Multiscatter compensation | `GetMultiScatterCompensation` = `F0*(1/(brdf.x+brdf.y)-1)+1` | `LightingUtils.azsli:24-43` |
| Split-sum BRDF LUT lookup | `brdf = m_brdfMap(NdotV, 1-roughness)` | `LightingData.azsli:89-95` |

Notes:

- The default diffuse is **Lambertian** (`StandardLighting.azsli:28-43`);
  EnhancedPBR switches to normalized Disney only when
  `o_enableSubsurfaceScattering` (`EnhancedPBR_LightingBrdf.azsli:34-58`).
- StandardPBR and EnhancedPBR differ only in the BRDF wrapper they bind
  (`StandardPBR_LightingBrdf.azsli:34-68` vs
  `EnhancedPBR_LightingBrdf.azsli:34-86`); D/G/F are shared.
- Area-light energy normalization for sphere/disk:
  `GetIntensityAdjustedByRadiusAndRoughness` (`LightTypesCommon.azsli:16-21`) =
  `(max(a,1e-3) / saturate(a + r/(3*sqrt(d²))))²`.
- LTC: matrix lookup `Ltc.azsli:49-75`, edge integration
  `IntegrateEdge:90-107` (cubic rational fit) and `IntegrateEdgeDiffuse:110-124`
  (quadratic), polygon clipping `:129-140+`, quad evaluate `:382-430`,
  polygon evaluate `:590-670`. LUT comes from `SceneSrg::m_ltcMatrix` /
  `m_ltcAmplification` (`LtcCommon::LoadMatricesForSrg`,
  `CoreLights/LtcCommon.cpp`).

---

## 5. Ambient / IBL handling

`Gems/Atom/Feature/Common/Assets/ShaderLib/Atom/Features/PBR/Lights/Ibl.azsli`

- **Diffuse IBL** (`GetIblDiffuse`, `:34-47`): irradiance cubemap sample along
  the (quaternion-rotated) normal × `diffuseResponse` × albedo. Applied with
  `diffuseAmbientOcclusion` and `2^iblExposure` (`ApplyIBL`, `:110-122`).
- **Specular IBL** (`GetIblSpecular`, `:61-108`): prefiltered specular cubemap,
  mip = `roughness * 5` (`LightingUtils.azsli:58-67`), scaled by the BRDF LUT
  (`specularF0 * brdf.x + brdf.y`, `:75-76`), then multiscatter compensation
  (`:131`).
- **Reflection probes**: OBB parallax correction (`ApplyParallaxCorrectionOBB`,
  `LightingUtils.azsli:84-98`) and inner/outer OBB blend (`:94-105`;
  `Ibl.azsli:79-105`).
- **Clear coat IBL** uses a fixed dielectric F0 = 0.04 and a second BRDF LUT
  lookup (`Ibl.azsli:133-151`).
- There is **no hemispherical sky/ground ambient term** in the PBR path:
  ambient IS the IBL cubemap. `m_iblOrientation` rotates the environment
  (`:39`, `:72`).
- AO is applied at finalize: `specularLighting *= specularOcclusion`,
  `diffuseLighting *= diffuseAmbientOcclusion`
  (`LightingData.azsli:106-123`); the IBL diffuse term is also multiplied by
  diffuse AO inside `ApplyIBL` (`:121`).

---

## 6. AO / SSAO passes

### 6.1 SSAO compute

`Gems/Atom/Feature/Common/Assets/Shaders/PostProcessing/SsaoCompute.azsl`

- 16×16 threads (`THREADS 16`, `:16`), 1024-float LDS covering a 32×32 depth
  region (`:19-26`).
- Normals reconstructed from depth derivatives, with the smaller of the two
  neighbour deltas chosen to avoid object edges (`CalculateNormalFromLDS`,
  `:148-171`).
- **Phase I**: 12 samples from LDS (`LOCAL_SAMPLE_COUNT 12`, `:32`;
  kernel `localSamplesForLDS`, `:49-74`).
- **Phase II**: 10 outer loops × 4 inner samples shared by 4×4 thread
  subgroups via LDS (`OUTER_SAMPLE_LOOPS 10`, `INNER_SAMPLE_COUNT 4`, `:34-46`;
  loop `:340-386`).
- Weight function in use is "Option 4": `w = (rsqrt(d² + 0.07))²`
  (`AccumulateOcclusion`, `:210-257`, comment `:224-252`).
- Output `= 1 - AO*strength`, then gamma-compensated `pow(x, 2.2)`
  (`:388-403`).

### 6.2 Pass graph

`Gems/Atom/Feature/Common/Assets/Passes/SsaoParent.pass:41-124`:

`DepthDownsample (half res) → SsaoCompute → FastDepthAwareBlur → DepthUpsample → ModulateTexture`

and it is inserted after screen-space SSS, before the diffuse/specular merge
(`OpaqueParent.pass:483-521`). Defaults: strength 1.0, sampling radius 0.05
(`Code/Include/Atom/Feature/PostProcess/Ssao/SsaoConstants.h:19-24`), blur
falloff 0.85 / depth falloff strength 200 (`:22-24`).

### 6.3 What AO does and does not touch

- It modulates the **diffuse+SSS** buffer only (the `Modulate` slot,
  `OpaqueParent.pass:488-493`).
- Specular occlusion is a material input from the occlusion property group
  (`EnhancedPBR_SurfaceEval.azsli:152-153`;
  `Materials/Types/MaterialInputs/OcclusionPropertyGroup.json:55-107`),
  not derived from SSAO. There is no GTAO / specular-occlusion-from-AO pass in
  this checkout.

---

## 7. Normal mapping

- No standalone `NormalMap` shader exists in this checkout. Normal mapping is
  a material-input include: `Gems/Atom/Feature/Common/Assets/Shaders/Materials/MaterialInputs/NormalInput.azsli`.
- Two-channel normal sample (`SampleNormalXY`, `:31-68`): BC5_SNORM on PC,
  ASTC unorm remapped `*2-1` (`:60-64`), optional `SampleGrad` with custom
  derivatives (`:48-54`).
- Z is reconstructed in tangent space (`Atom/RPI/TangentSpace.azsli`), world
  transform via `GetWorldSpaceNormal` (`NormalInput.azsli:92-107`), back-face
  flip `:84-89`.
- Tangent frame: interpolated vertex tangent for UV0; **derivative-based
  surface-gradient frame for UV1** (`EvaluateTangentFrame.azsli:11-34`).
- StandardPBR path: `BasePBR_PixelGeometryEval.azsli:20-48` →
  `BasePBR_SurfaceEval.azsli:53-67`. EnhancedPBR adds detail-normal layers
  (`EnhancedPBR_SurfaceEval.azsli:58-70`).

---

## 8. Term table

Columns: what Atom does, RAGE, CryEngine, ours (skygfx_plus), verdict.
RAGE/CE facts are cited from this repo's prior lane reports
(`docs/reports/rage-lighting-model.md`, `docs/reports/cryengine-lighting.md`).

| Term | Atom | RAGE | CE | Ours | Verdict |
|---|---|---|---|---|---|
| Diffuse BRDF | Lambertian (`Brdf.azsli:25-29`); Disney when SSS (`EnhancedPBR_LightingBrdf.azsli:40`) | Lambert + Blinn-Phong (`rage-lighting-model.md` §2) | Oren-Nayar / Burley (`cryengine-lighting.md` §1.3) | Burley everywhere (`VehiclePBR_Modern.hlsl:361-367`) | Keep ours; Atom's Lambert is the cheapest per extra light |
| Specular BRDF | GGX D · Smith G · Schlick F (`Brdf.azsli:87-108`) | Blinn-Phong + custom Fresnel | Phong/Blinn/GGX variants (`cryengine-lighting.md` §1.3) | `D_GGX * V_SmithCorrelated * F_Schlick` (`PBR_Common.hlsl:14-44`) | Parity; add multiscatter |
| NDF | GGX/Trowbridge-Reitz (`Ggx.azsli:36-41`) | Blinn-Phong lobe | GGX among options | GGX (`PBR_Common.hlsl:29`) | Parity |
| Visibility | Height-correlated Smith, `0.5/(V+L)` (`Ggx.azsli:52-59`) | n/a (Phong) | Correlated Smith incl. denominator | Smith correlated (`PBR_Common.hlsl:39`) | Parity |
| Fresnel | Schlick + F90 variant (`Fresnel.azsli`) | `fresnelSlick` with inverted polarity (`rage-lighting-model.md` §2.3) | Schlick + f90 clamp | Schlick / Schlick-LH (`PBR_Common.hlsl:15`, `:121`) | Parity |
| Multiscatter | BRDF LUT compensation (`LightingUtils.azsli:24-43`) | none | none documented | none | Port (via analytic approx) |
| Clear coat | GGX + Kelemen G (`Brdf.azsli:151-185`) | none | none documented | GGX clearcoat lobe (`VehiclePBR_Modern.hlsl:396-398`) | Ours already has it |
| Area lights | LTC quad/polygon (`Ltc.azsli`), analytic sphere/disk/capsule | Punctual only (+ GTA IV volume lights) | Representative-point area GGX (`cryengine-lighting.md` §1.3) | None | Skip LTC for now (§9 #7) |
| Attenuation | inverse-square × `(1-falloff²)²` window (`PointLight.azsli:68-74`) | `pow(saturate(1-d²/r²), exp)` | physical `fade²/(1+d/bulb)²` or window | `(1-d/r)²` window (`VehiclePBR_Modern.hlsl:260-265`) | Keep ours (GTA data is tuned for it); add bulb normalization |
| Light culling | 16×16 tiles × ≤8 depth bins, 256/bin, GPU compute (`LightCulling.azsl:586-643`) | GTA V tiled lighting (`rage-lighting-model.md` §1) | 8×8 tiles, up to 255 lights/tile (`cryengine-lighting.md` §1.4) | 16×16 tiles, CPU cull, 4 indices/tile, 32 constants, nearest 2 resolved (`forwardplus.cpp:9-14`, `VehiclePBR_Modern.hlsl:285-356`) | Keep; add depth bins |
| Max lights | 256/bin (soft), all types | many (tiled) | 255/tile | 32 uploaded, 2 resolved/pixel | SM3.0 constant indexing is the cap |
| IBL diffuse | Irradiance cubemap × AO (`Ibl.azsli:34-47`, `:118-122`) | Dual-paraboloid max mip × 0.5 × Kd | Global cubemap probe + parallax + EnvBRDF LUT | Sky-capture (s3) + sky hemisphere ambient, timecycle-driven (`VehiclePBR_Modern.hlsl:172`, `:974-978`) | Medium priority |
| IBL specular | Prefiltered cube + BRDF LUT + probe blend (`Ibl.azsli:61-108`) | Parab map mip by spec exponent, custom Fresnel | Cube probe + EnvBRDF LUT + spec occlusion | Env map + Fresnel damping (`PBR_Common.hlsl:128-135`, `:177-235`) | Port analytic EnvBRDF |
| AO | Half-res SSAO compute, blur, upsample, modulate diffuse (`SsaoParent.pass`) | not audited in this lane | SSAO in ambient pass + spec occlusion | 16-tap hemisphere SSAO from depth+normal, multiply composite (`SSAO.hlsl:1-16`, `:44`) | Port pass shape |
| Normal mapping | 2-channel + reconstructed Z + derivative TBN (`NormalInput.azsli:31-107`) | normal maps in GTA V shaders | n/a | `PBR_ReconstructNormal2Ch` / `PBR_ComputeTangentFrame` (`PBR_Common.hlsl:288`, `:333`) | Parity |
| Photometric units | Lux / Candela / Nits (`LightStructures.azsli:9`, `:22`, `:122`) | game units | `RENDERER_LIGHT_UNIT_SCALE=10000` | GTA timecycle units, uncalibrated | Document only |
| Shadows | CSM (4 cascades) for 1 directional, atlas for spot/disk, cube for sphere, ESM/PCF (`ViewSrg.azsli:75-109`) | deferred shadows + cascades | shadow maps | Sun shadow module (`docs/reports/sun-shadow-design.md`); no depth-compare PCF (`docs/Forward Plus Rendering.md:116`) | Out of scope |

---

## 9. Ranked SM3.0-feasible ports

Ranked by payoff / cost, assuming we stay within ps_3_0 / vs_3_0 (no compute,
no groupshared, no dynamic constant indexing).

1. **Depth-bin narrowing in the CPU culler (from Atom's NVLC tile design).**
   Our tile AABB spans the whole frustum depth (`tileMinZ = -camFar`,
   `tileMaxZ = -camNear`, `skygfx_plus/src/render/forwardplus.cpp:429-436`), so
   lights behind walls still occupy the 4 tile slots. We already have a depth
   prepass (`skygfx_plus/src/render/depthPrepass.h`, `shaders/ps/DepthPrepass.hlsl`)
   - read per-tile min/max depth on the CPU (or a tiny downsample pass) and
   shrink the AABB's Z range before the sphere test. Atom proves the payoff:
   depth bins are the core of NVLC (`NVLC.azsli:126-177`). **No shader cost,
   biggest gain.**
2. **Sphere-light intensity normalization.** Port
   `GetIntensityAdjustedByRadiusAndRoughness` (`LightTypesCommon.azsli:16-21`)
   into `ClusterDir` / the sun+6 loops. ~4 ALU per light; removes close-range
   specular blow-out without changing the falloff window.
3. **Analytic env-BRDF (Lazarov `EnvBRDFApprox`) for specular IBL.**
   `Ibl.azsli:49-59` is a pure-ALU approximation of the split-sum LUT
   (two `real4` constants + a few ops). It replaces the ad-hoc roughness
   damping in `GetEnvmapFresnel` (`PBR_Common.hlsl:128-135`) without adding a
   texture. ~10 ALU, visible win on car paint/chrome.
4. **SSAO pass shape: half-res AO → depth-aware blur → depth upsample →
   modulate.** Across SSAO, this is our biggest remaining mismatch. Atom's
   `SsaoParent.pass:41-124` structure is all pixel shaders and ports directly;
   keep our 16-tap kernel (`SSAO.hlsl:44`) and our fail-open white contract
   (`SSAO.hlsl:6-16`) instead of Atom's LDS sharing (`SsaoCompute.azsl:24-46`),
   which needs compute.
5. **Two-color hemisphere ambient.** Atom's irradiance-cube ambient and
   RAGE's `A0 + A1*ramp(N.z)` both model sky/ground separation; we currently
   upload one `ambientColor` (c24, `VehiclePBR_Modern.hlsl:51`) plus a sky tint.
   A sky/ground lerp on `N.y` is nearly free (VS or PS) and is the cheapest
   way to move off flat ambient.
6. **Raise per-tile index capacity 4 → 8.** Our tile texture is RGBA8 = 4
   indices (`forwardplus.cpp:14`, `:49`). Two texels (or two samples) allow 8
   candidates while still resolving only the nearest 2
   (`VehiclePBR_Modern.hlsl:285-356`). One extra fetch per pixel; medium gain
   in dense night scenes.
7. **LTC area lights (quad only).** `LtcQuadEvaluate` (`Ltc.azsli:382-430`)
   needs a 32×32 LUT and ~32-64 ALU per light, but no compute/MRT, so it is
   technically SM3.0-feasible. Rank last: GTA SA has no quad emitters, and the
   per-light cost competes with our 2-light budget.

Deliberately **not** ported: photometric-unit calibration (no consumer),
multi-view/MV stereo loops, MSAA-aware bins, 256-lights-per-bin buffers, NVLC
bin remap (we have the idea already), ESM shadow filtering, GPU compute
culling, and LDS-shared SSAO.

---

## 10. Where Atom and we actually differ (and where our docs are stale)

- **Culling:** Atom is GPU-compute, depth-binned, per-type volume tests,
  structured-buffer light lists (`LightCulling.azsl:586-643`). Ours is
  CPU-side, one full-depth AABB per tile, sphere-only, RGBA8 index texture
  (`forwardplus.cpp:326-487`). Same tile size (16), very different precision.
- **Shading model:** Atom evaluates all lights per pixel against an
  unshadowed BRDF and adds IBL + AO afterwards. Ours starts from a
  vertex-baked GTA base (`IN.color.rgb` = ambient + 7 directional × matCol,
  `VehiclePBR_Modern.hlsl:431-436`) and adds PBR sun/6-light specular plus the
  two cluster lights on top.
- **Light count per pixel:** Atom walks a bin list of up to 256; we resolve
  exactly 2 nearest of 4 candidates because ps_3_0 constant indexing compiles
  to a compare cascade (`VehiclePBR_Modern.hlsl:271-283`).
- **Doc drift in this repo:** `docs/Forward Plus Rendering.md:10` says "up to 8
  dynamic lights per tile" (shader stores 4, `forwardplus.cpp:14`); `:24`
  says 64×64 tiles (code is 16, `forwardplus.cpp:10`); `:37` lists Oren-Nayar
  for buildings (the shader uses Burley, `VehiclePBR_Modern.hlsl:361`).
