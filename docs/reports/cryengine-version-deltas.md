# CryEngine Version Deltas (CE10 lane)

Read-only survey of the CryEngine trees on disk, compared domain by domain.
Prepared: 2026-12-20.

---

## 0. TL;DR

- **The requested tree labels do not match the disk.** `E:/SDKs/CRYENGINE-1`,
  `E:/SDKs/CRYENGINE-5` and `E:/dev(dave)/releases/GTASource/CRYENGINE-release`
  are all the **same CE 3.8-era (2016) source fork**, not CE1 / CE5 / an unknown release.
- **CE1 source is on disk, but at `E:/SDKs/FarCry-CE1`** (FarCry 2004).
- **CE2 source is on disk at `E:/SDKs/Crysis-CE2-ModSDK`** (Crysis 1 mod SDK). `E:/SDKs/Crysis` only contains `Game/Config`.
- **There is no CE5 tree anywhere under `E:/SDKs`** (no `Code/CryEngine/CryRenderer/Common/GraphicsPipeline`, no Vulkan/D3D12 backend layout, only the D3D9/D3D11-era `RenderDll/XRenderD3D9` with a few D3D12 device wrappers).
- The usable comparison is therefore **CE1 (FarCry) → CE2 (Crysis SDK headers) → CE 3.8-era (full source)**.
- For a **D3D9 / SM3.0** target the most valuable CE 3.8-era material is the math that runs in the D3D9 path: Hable tonemap + exact sRGB encode, EV100 exposure, Poisson PCF shadows, static shadow caching, vegetation instancing/bending, water reflection/refraction with gloss, and the shader-cache layout. Everything built on compute / SM4+ (LPV light volumes, tiled shading, GPU particles, SVO clouds, virtual texturing, HW tessellation water) is **SKIP**.

---

## 1. Tree identification (disk evidence)

| Requested label | What is actually there | Evidence |
|---|---|---|
| `E:/SDKs/CRYENGINE-1` = CE1-era | **CE 3.8-era**, sparse checkout of `Code/CryEngine` only | `.git/info/sparse-checkout` contains `/Code/CryEngine/`; `Code/CryEngine/CryCommon/CryCore/Project/Version.h`; `RenderDll/XRenderD3D9`; `waf` build; 2016 headers |
| `E:/SDKs/Crysis` = CE2 | **Not source** — only `Game/Config` | `find E:/SDKs/Crysis -maxdepth 2 -type d` → `Game`, `Game/Config` |
| `E:/SDKs/Crysis-CE2-ModSDK` = CE2 | **CE2-era Crysis 1 SDK** | `Code/CryEngine/CryCommon/IShader.h` with CE2-era `CDLight`; DX10 renderer enum `IRenderer.h:698 R_DX10_RENDERER`, `IRenderer.h:1153 eRT_DX10`; only `CryAction` + `CryCommon` shipped |
| `E:/dev(dave)/releases/GTASource/CRYENGINE-release` = identify | **CE 3.8-era**, identical to `CRYENGINE-1` | `diff -rq` against `CRYENGINE-1`: no differences; README explicitly says "OLD FORK OF CRYENGINE … fork from 2016" |
| `E:/SDKs/CRYENGINE-5` = CE5 | **CE 3.8-era**, full checkout of the same fork | Has `Engine/Shaders/HWScripts/CryFX` (CryFX shader system), `Code/CryEngine/CryLiveCreate`, `RenderDll/XRenderD3D9`, `_WAF_`; diff vs `CRYENGINE-1` shows only missing/extra checkout dirs, no engine-version difference |
| (not requested) `E:/SDKs/FarCry-CE1` | **CE1** (FarCry 2004) | `Cry3DEngine/terrain_water_quad.cpp:31 CWaterOcean`, `RenderDll/Common/Shadow_Renderer.h:15 ShadowMapFrustum`, `RenderDll/XRenderD3D9/D3DHDRRender.cpp` |

Both `CRYENGINE-*` repositories are on branch `release`, no tags, no version override file
(`Version_override.h` is empty of `#define`s), so the exact CE 3.8 minor cannot be proven from disk.
The layout (`CryCommon/CryCore/Project/Version.h`, `CryFX`, waf) is the 2016 public 3.8 line.

---

## 2. Method and limitations

- `CE2` on disk is **headers only** (`CryCommon` + `CryAction` interfaces). Formula-level diffs
  involving CE2 are therefore **not possible**; only interface deltas are.
- CE1 and CE 3.8-era are full source, so those two can be compared at code/formula level.
- "Present in" below means **present on disk in that tree**. Absence in the CE2 SDK is not proof
  that the CE2 engine lacked it (the renderer/3DEngine implementations were not shipped).
- No code was edited. Only this report was written.

---

## 3. Shader-model ladder (context for every verdict)

| Era | What the tree shows | Anchor |
|---|---|---|
| CE1 (FarCry) | ps_2_0 / vs_2_0 dominant, ps_1_1 for old cards, a ps_3_0/vs_3_0 path; HDR passes reference `..._PS20` shaders | `RenderDll` profile strings: ps_2_0 ×12, vs_2_0 ×9, ps_1_1 ×8, ps_3_0 ×7, vs_3_0 ×7; `RenderDll/XRenderD3D9/D3DHDRRender.cpp:1666` |
| CE2 (Crysis) | DX9 SM3.0 + DX10 renderer | `IRenderer.h:698 R_DX10_RENDERER`, `IRenderer.h:1153 eRT_DX10` |
| CE 3.8-era | D3D9 SM3.0 minimum, DX11 SM5 path, compute, tessellation | SM4+/compute markers in `Engine/Shaders/HWScripts/CryFX` (see §9) |

Anything that ships with a `ps_3_0`/`vs_3_0` D3D9 path in CE 3.8-era is a candidate for this
project; anything using `RWTexture`, `StructuredBuffer`, `cbuffer`, compute or hull shaders is not.

---

## 4. Lighting

### What got better

| Feature | Present in | Anchor | Change | Verdict |
|---|---|---|---|---|
| Monolithic `CDLight` owning its shader and light image | CE1, CE2 | `CE1 CryCommon/IShader.h:552` (`m_pShadowFrustum` union with `m_pLightImage`/`m_pLight`), `CE2 IShader.h:2098` (`CDLight`), `:2236 m_pLightImage`, `:2242 m_Shader` | Light render data and resource ownership mixed into one class | — |
| `SRenderLight` POD + thin `CDLight` wrapper | CE 3.8 | `CRYENGINE-5/Code/CryEngine/CryCommon/CryRenderer/IShader.h:2332` (`struct SRenderLight`), `:2554` (`class CDLight : public SRenderLight`) | Light data separated from renderer resources; easier to copy/queue/serialize | **ADOPT** — cheap refactor pattern for the project's own light structs |
| Area light sampling | CE2 | `CE2 IShader.h:2277-2278` (`m_AreaLightType`, `m_nAreaSampleNumber`), `:2084-2086 DLAT_SPHERE/RECTANGLE/POINT` | Multiple samples per area light | **ADAPT** — useful for SA street lamps; keep sample count low for SM3.0 |
| Sun shadow LOD projection (GSM) | CE 3.8 | `Cry3DEngine/LightEntity.cpp:219 GSM_GetLODProjectionCenter`, `:228 UpdateGSMLightSourceShadowFrustum`, `:292` box-size vs radius/distance test | Shadow map texel density follows view distance | **ADAPT** — SA has one sun; LOD selection is portable, cascade count is not |
| Sun shadow frustum init + bias | CE 3.8 | `LightEntity.cpp:568 InitShadowFrustum_SUN_Conserv`, `:691 CalculateShadowBias` | Conservative sun frustum + slope-scaled bias | **ADOPT** bias math (PCF-friendly) |
| Omni cube shadow frustums | CE 3.8 | `LightEntity.cpp:1265 CheckValidFrustums_OMNI`, `ShadowUtils.h:65 GetCubemapFrustum` | Point-light cube shadows | **SKIP** for SA-scale D3D9 (6 passes per light) |
| Deferred shading | CE 3.8 | `RenderDll/Common/RendElements/CREDeferredShading.cpp` | G-buffer + deferred light pass | **SKIP** — SA is forward; full pipeline rewrite |
| Light propagation volumes (LPV) | CE 3.8 | `Cry3DEngine/LightVolumeManager.cpp`, shader `Engine/Shaders/HWScripts/CryFX/LightVolumes.cfi` (uses SM4+ resources) | GI via 3D texture propagation | **SKIP** — compute/SM4+ |
| Nishita sky with LUTs | CE2 interface, CE 3.8 implementation | `CE2 I3DEngine.h:1032 SSkyLightRenderParams`, `:1478 GetSkyLightParameters`; `Cry3DEngine/SkyLightNishita.cpp:93 IntegrateOpticalDepthInternal`, `:202 SamplePartialInScatteringAtHeight` | Parametric sky → CPU-precomputed optical-depth/inscattering LUTs (f64 integration) | **ADAPT** — LUT approach is SM3.0-safe, but GTA SA sky is timecyc-driven |
| Spot-light projection formula | CE1 → CE2 → CE 3.8 | see below | **Unchanged across three generations** | nothing to adopt |

### Formula diff: spot-light projection (unchanged for ~10 years)

`CE2 IShader.h:2161-2162`
```cpp
float scaleFactor = cry_tanf((90.0f-m_fLightFrustumAngle)*gf_PI/180.0f);
m_ProjMatrix = Matrix33(Matrix) * Matrix33::CreateScale(Vec3(1,scaleFactor,scaleFactor));
```
`CE 3.8 IShader.h:2682-2683`
```cpp
float scaleFactor = tan_tpl((90.0f - m_fLightFrustumAngle) * gf_PI / 180.0f);
m_ProjMatrix = Matrix33(Matrix) * Matrix33::CreateScale(Vec3(1, scaleFactor, scaleFactor));
```
Only the tan implementation changed. No improvement to adopt.

---

## 5. Water

### What got better

| Feature | Present in | Anchor | Change | Verdict |
|---|---|---|---|---|
| Recursive quadtree ocean LOD with per-LOD vertex buffers | CE1 | `Cry3DEngine/terrain_water_quad.cpp:103` (`RECURSION_LEVELS_NUM` loop), `:147 DrawWaterQuad`, `:304` per-level `m_pLeafBufferWaters` | Recursive patch tessellation on CPU | — |
| Screen-space projected water grid | CE 3.8 | `Cry3DEngine/terrain_water_quad.cpp:211-268` (`e_WaterTessellationAmount`, grid vertex generation), `:436 Render` | Grid projected from camera, tex-coord warp; optional HW tessellation | **ADAPT** — projected grid is vertex-shader math, fine on SM3.0; drop the HW tess path |
| HW tessellated water | CE 3.8 | `terrain_water_quad.cpp:224` (`bUseTessHW`), `:227` | Hull/domain shaders | **SKIP** — SM5 |
| FFT ocean displacement | CE 3.8 | `Engine/Shaders/HWScripts/CryFX/Water.cfx:257` (`FFTVertexTexSampler`), `:599-613` (displacement + finite-difference normals); CPU match `terrain_water_quad.cpp:750 GetWave` | GPU FFT texture sampled with `tex2Dlod` | **ADAPT** — `tex2Dlod` needs vs_3_0, available; FFT generation cost is the real limit |
| Wave-form descriptor | CE1 → CE2 → CE 3.8 | `CE1 IShader.h:788`, `CE2 IShader.h:792`, `CE3 IShader.h:469` | Same 10 fields; duplicate `friend operator==` removed, `const` added | **ADOPT** as-is (already conceptually in SA water) |
| Water reflections/refractions with gloss | CE 3.8 | `Water.cfx:260 ReflectionSampler`, `:287 RefractionSampler`, `:1092` gloss reduction with distance, `:1096` normal lerp, `:1099` HDR cubemap specular | Distance-based gloss + 4-layer normal map + parallax | **ADOPT** — SA already has reflection/refraction targets; the gloss falloff is a cheap quality win |
| Water volume render node + caustics | CE 3.8 | `Cry3DEngine/WaterVolumeRenderNode.h:74`, `:90-93 SetCaustics/SetCausticIntensity/SetCausticTiling/SetCausticHeight` | Editor-driven water volumes with caustic parameters | **ADAPT** for underwater areas |
| Water interface | CE2 | `CE2 I3DEngine.h:599-626 IWaterVolume`, `:918 SetOceanWaterLevel`; `IRenderer.h:1583 EF_GetWaterZElevation` | Volume-level API | reference only |

### Formula diff: wave descriptor (CE1 vs CE 3.8)

Fields are identical (`m_eWFType, m_Flags, m_Level/1, m_Amp/1, m_Phase/1, m_Freq/1`).
`CE 3.8 IShader.h:501` made `operator==` `const` and dropped the redundant by-value overload
(`CE1 IShader.h:812` + `:830` had two identical comparison operators). Structural cleanup only.

---

## 6. Vegetation / Terrain

### What got better

| Feature | Present in | Anchor | Change | Verdict |
|---|---|---|---|---|
| CPU-side vegetation instances (`CStatObjInst`) | CE1 | `Cry3DEngine/Vegetation.h:1`, `Vegetation.cpp:634 GetShadowMapCasters`, `:681 PreloadInstanceResources` | One object per instance | — |
| Runtime veg instance API | CE2 | `CE2 I3DEngine.h:915 AddVegetationInstance` | Instances creatable at runtime through the interface | reference |
| Static GPU instancing | CE 3.8 | `Cry3DEngine/Vegetation.cpp:268` (`e_StaticInstancing == 3`), `:276-285` (instance data copied into `CRenderObject::m_Instances`), `Vegetation.h:27 m_pInstancingInfo` | One draw call per veg type, per-instance data buffer | **ADOPT** — D3D9 supports instancing on SM3.0; big draw-call win |
| Per-instance LOD + sprite switch | CE 3.8 | `Vegetation.cpp:141 ComputeLod`, `:260 Render`, `:461 GetSpriteSwitchDist` | Smooth lod blending and billboard distance | **ADOPT** |
| Procedural bending | CE1 has bending state, CE 3.8 has AABB-aware update | `CE1 Vegetation.h:8-9 m_fCurrentBending/m_fFinalBending`; `CE3 Vegetation.h:74 AddBending`, `:127 UpdateBending` | Bending accumulated per instance and applied to AABB | **ADOPT** |
| Terrain texture cache | CE 3.8 | `Cry3DEngine/TerrainTextureCache.cpp` | Cached terrain texture nodes | **ADAPT** |
| Terrain AO/shadow casters | CE 3.8 | `ShadowCache.cpp:251 AddTerrainCastersToFrustum`, `:131 InitHeightMapAOFrustum` | Terrain participates in shadow cache + heightmap AO | **ADAPT** |
| Vegetation compression table | CE 3.8 | `Vegetation.cpp:28 g_scBoxDecomprTable`, `:31 InitVegDecomprTable` | 8-bit quantised instance data | **ADOPT** pattern for instance buffers |

---

## 7. Shadows

### What got better

| Feature | Present in | Anchor | Change | Verdict |
|---|---|---|---|---|
| Stencil shadow volumes | CE1 (and still an interface in CE2) | `CE1 Cry3DEngine/StencilShadowConnectivityBuilder.cpp`, `IndoorShadowVolumes.h`, `StatObjShadowVolumes.cpp`; `CE2 IEdgeConnectivityBuilder.h:26 IStencilShadowConnectivity` | Edge connectivity + silhouette extrusion | **SKIP** — CPU/fill heavy; RW-era SA does not need it |
| Shadow-map frustum as a plain struct with per-light lists | CE1 | `CE1 RenderDll/Common/Shadow_Renderer.h:15` (`depth_tex_id`, `pLs`, `pPenumbra`, `pModelsList`, `pEntityList`, `m_fCeachedFrustumScale`) | Manual lifetime, lists owned by frustum | — |
| Ref-counted frustum with typed modes | CE 3.8 | `RenderDll/Common/Shadow_Renderer.h:18 ShadowMapFrustum : CMultiThreadRefCount`, `eFrustumType` (`e_GsmDynamic`, `e_GsmCached`, `e_HeightMapAO`, `e_Nearest`, `e_PerObject`), `ShadowCacheData::eUpdateStrategy` | Lifetime, frustum role and update strategy made explicit | **ADOPT/ADAPT** — the typing/refcount model is portable; drop MGPU fields |
| Cascaded/GSM static LODs | CE 3.8 | `Shadow_Renderer.h:462 m_staticShadowMapFrustums` (`MAX_GSM_LODS_NUM`), `Cry3DEngine/LightEntity.cpp:228` | Multiple pre-baked sun cascades | **ADAPT** — 1-2 cascades max for D3D9 |
| Static shadow caching / incremental update | CE 3.8 | `Cry3DEngine/ShadowCache.cpp:10 InitShadowFrustum`, `:85 InitCachedFrustum`, `:284 HashValue`, `ObjectsTree` path sets in `Shadow_Renderer.h` | Reuse shadow map across frames, update only dirty octree nodes | **ADOPT** — largest perf win for a static SA world |
| Tight caster lists | CE 3.8 | `Cry3DEngine/ObjManShadows.cpp:30 MakeShadowCastersList`, `:163 MakeStaticShadowCastersList`, `:224 GetShadowFrustumsList` | Caster culling per frustum with render-node flags | **ADOPT** |
| Poisson disk PCF | CE 3.8 | `RenderDll/Common/ShadowUtils.h:19 CPoissonDiskGen`, `:48 CShadowUtils`, `:69 mathMatrixLookAtSnap` | Generated Poisson kernels + texel snapping | **ADOPT** — pure SM3.0 |
| Cubemap/omni shadow matrices | CE 3.8 | `ShadowUtils.h:65 GetCubemapFrustum`, `ShadowUtils.h:90 GetSubfrustumMatrix` | Cube-face frustums and sub-frustum extraction | **ADAPT** only if point-light shadows are added |
| Shadow mode enum | CE 3.8 | `CryCommon/Cry3DEngine/I3DEngine.h:173 EShadowMode` (`ESM_NORMAL`, `ESM_HIGHQUALITY`), `:2117 SetShadowMode` | Runtime quality switch | **ADOPT** (trivial) |

---

## 8. PostFX / Tonemap

### What got better

| Feature | Present in | Anchor | Change | Verdict |
|---|---|---|---|---|
| HDR post-processing as CPU-driven D3D9 code with PS2.0 shaders | CE1 | `RenderDll/XRenderD3D9/D3DHDRRender.cpp:1666 HDR_MeasureLuminance`, `:2766 EF_HDRPostProcessing`, `:275-296` render-target setup; `RenderDll/Common/RendElements/CREHDRProcess.h:16` | 2,871-line C++ HDR driver, explicit surfaces, bloom/glare/ghost/star/afterimage stack | — |
| HDR as data type in the render-element enum | CE2 | `CE2 CryCommon/RendElement.h:43-46 eDATA_PostProcess / eDATA_HDRProcess / eDATA_HDRSky`; `IRenderer.h:728 RFT_HW_HDR`, `:752 SHDF_ALLOWHDR`, `:1667 EFQ_HDRModeEnabled`; `I3DEngine.h:1492 GetHDRDynamicMultiplier` | HDR became a first-class render path | reference |
| Shader-driven HDR chain | CE 3.8 | `RenderDll/XRenderD3D9/D3DHDRRender.cpp:69-74 MeasureLuminance/EyeAdaptation/BloomGeneration/ToneMapping`, `:201-254` (R11G11B10F bloom, R16G16F adapted luminance), shader `Engine/Shaders/HWScripts/CryFX/HDRPostProcess.cfx` | 1,522-line driver; math moved to CryFX | **ADOPT** the shader math |
| EV100 exposure model | CE 3.8 | `HDRPostProcess.cfx:265 ComputeExposure`, `:273 maxLum` | Physically-based camera exposure | **ADOPT** (adapt constants) |
| Hable filmic curve + exact sRGB | CE 3.8 | `HDRPostProcess.cfx:301-305`, `:308` | Filmic shoulder/toe plus piecewise sRGB instead of plain pow(1/2.2) | **ADOPT** |
| Adaptive luminance via log-average | CE1 → CE 3.8 | `CE1 D3DHDRRender.cpp:1666` (9-tap log-luminance downsample chain) → `HDRPostProcess.cfx:199-229` (`log(fLum + 1e-6)`, `exp(vResampleSum)`) | Same idea, now in shader with emissive compensation (`:193`) | **ADOPT** |
| Colour grading | CE 3.8 | `HDRPostProcess.cfx:294-297` (saturation + balance), `RenderDll/Common/PostProcess/PostProcess.cpp:411 CColorGrading` | Grading as a post effect | **ADAPT** to timecyc |
| Full post-effect chain | CE 3.8 | `PostProcess.cpp:396-427` (28 effects incl. `CSunShafts`, `CDepthOfField`, `CMotionBlur`, `CUnderwaterGodRays`, `CVolumetricScattering`, `CWaterDroplets`, `CFilterSharpening`, `CColorGrading`, `CPostAA`) | Composable effect list | **ADAPT** selectively |
| FXAA 3.9 | CE 3.8 | `Engine/Shaders/HWScripts/CryFX/PostAA.cfx:62` (`// Nvidia FXAA 3.9`), `:64 FXAA_EXTREME_QUALITY` | SM3.0 edge AA | **ADOPT** as fallback; note CE 3.8 ships **no SMAA and no SSAO** — the project's SMAA/SSAO come from elsewhere |
| Bloom targets | CE 3.8 | `D3DHDRRender.cpp:201-203` (`eTF_R11G11B10F`), `:214` (`eTF_R16G16F`) | Float targets, hardware filtering | **ADAPT** — D3D9 float-filtering caps vary |

### Formula diff: tonemap (CE1 CPU/PS2.0 chain → CE 3.8 shader)

CE1 measured log-average luminance by repeatedly sampling a 9-tap neighbourhood into a
1×1 chain (`D3DHDRRender.cpp:1666`, shaders `CGRC_HDR_SampleAvgLum_PS20` /
`..._FromMRT_PS20`), then applied glare/bloom/afterimage on fixed-function blends.

CE 3.8 (`HDRPostProcess.cfx:265-310`):
```hlsl
#define LIGHT_UNIT_SCALE 10000.0f
half ComputeExposure(float fIlluminance) {
    half EV100 = log2(fIlluminance * LIGHT_UNIT_SCALE * 100.0 / 330.0);
    EV100 -= ((clamp(log10(fIlluminance * LIGHT_UNIT_SCALE + 1), 0.1, 5.2) - 3.0) / 2.0) * HDREyeAdaptation.z;
    EV100 = clamp(EV100, HDREyeAdaptation.x, HDREyeAdaptation.y);
    float maxLum = 1.2 * exp2(EV100) / LIGHT_UNIT_SCALE;
    return 1 / maxLum;
}
// legacy path
const half fSceneKey = 1.03h - 2.0h / (2.0h + log2(vAdaptedLum.x + 1.0));
fExposure = clamp(fSceneKey / vAdaptedLum.x, HDREyeAdaptation.y, HDREyeAdaptation.z);
// Hable filmic
half4 c = half4(max(cColor.rgb, 0), HDRFilmCurve.w);
const half ShoStren = 0.22 * HDRFilmCurve.x, LinStren = 0.3 * HDRFilmCurve.y,
           LinAngle = 0.1, ToeStren = 0.2,
           ToeNum = 0.01 * HDRFilmCurve.z, ToeDenom = 0.3;
half4 compressedCol = ((c * (ShoStren * c + LinAngle * LinStren) + ToeStren * ToeNum)
                     / (c * (ShoStren * c + LinStren) + ToeStren * ToeDenom)) - (ToeNum / ToeDenom);
cScene.xyz = saturate(compressedCol / compressedCol.w);
cScene.xyz = (cScene.xyz < 0.0031308) ? 12.92h * cScene.xyz
                                     : 1.055h * pow(cScene.xyz, 1.0h / 2.4h) - half3(0.055h, 0.055h, 0.055h);
```
Verdict: **ADOPT** the Hable curve and the exact sRGB encode (pure ps_3_0 math);
**ADAPT** the exposure model to the game's timecyc exposure instead of EV100.

---

## 9. Shader system

### What got better

| Feature | Present in | Anchor | Change | Verdict |
|---|---|---|---|---|
| Single `IShader.h` with shader item + light + render-object types | CE1, CE2 | `CE1 CryCommon/IShader.h:229-230`, `:552`, `:592`; `CE2 IShader.h:106`, `:2098` | One giant interface header | — |
| Shader quality profiles | CE2, CE 3.8 | `CE2 IShader.h:1732 EShaderQuality` (`eSQ_Low..eSQ_Max`), `:1755 SShaderProfile`; `CE3 IShader.h:1885`, `:1906` | Runtime quality tiers | **ADOPT** (cheap; project already has INI options) |
| Split shader subsystem | CE 3.8 | `RenderDll/Common/Shaders/`: `Shader.h`, `CShader.h`, `ShaderCache.cpp`, `ShaderSerialize.cpp`, `Parser.cpp`, `RemoteCompiler.cpp`, `ShaderScript.cpp`, `ShaderTemplate.cpp`, `ShaderComponents.cpp`, `ShaderRenderResources.cpp` | Parsing, caching, serialisation, compilation separated | **ADAPT** conceptually to the project's FXC/CSO build |
| Binary shader cache with header/optimisation | CE 3.8 | `Shaders/Shader.h:472 SShaderCacheHeaderItem`, `:489 SShaderCacheHeaderItemVar`, `:569 FXShaderCache`, `:814 mfOptimiseCacheFile`, `:817 mfInitCache` | Versioned cache items, per-combination cache maps, async init | **ADOPT** pattern (maps directly to the embedded `.cso` resource pipeline) |
| Remote shader compiler | CE 3.8 | `Shaders/RemoteCompiler.cpp` | Off-process compilation | **SKIP** |
| Effect-file-driven pipeline (`.ext` + CryFX) | CE 3.8 | `Engine/Shaders/Water.ext`, `Engine/Shaders/HWScripts/CryFX/*.cfx` | Materials declare effects; shaders are data | **SKIP** — project uses HLSL + FXC, not CryFX |
| Shader model unified via `SShaderItem` | CE2 | `CE2 IShader.h:259 IShaderPublicParams` | Parameter interface on shader items | reference |
| SM4+/compute shader usage | CE 3.8 | `Engine/Shaders/HWScripts/CryFX/`: `BitonicSort.cfx`, `Clouds.cfx`, `CommonSVO.cfi`, `GpuMergeSort.cfx`, `GpuParticles.cfx`, `GpuParticlesCommon.cfi`, `GpuPhysicsParticleFluid.cfx`, `LightVolumes.cfi`, `ModificatorVT.cfi`, `Particles.cfi`, `ParticleVT.cfi`, `TiledShading.cfi`, `Total_Illumination.cfx`, `VolumeLighting.cfi` (markers: `RWTexture`, `StructuredBuffer`, `cbuffer`) | Compute / SM4+ only | **SKIP** for D3D9/SM3.0 |

---

## 10. CE5

**No CE5 source is present on disk.** `E:/SDKs/CRYENGINE-5` is CE 3.8-era (§1), and no other
directory under `E:/SDKs` contains the CE5 layout (no `Code/CryEngine/CryRenderer/Common/GraphicsPipeline`,
no Vulkan/D3D12 backends, no CMake-only CE5 tree). Therefore I cannot give CE5 `file:line` anchors,
and I have not invented any.

What can be said without a CE5 tree: the CE 3.8-era code already contains the SM4+/compute features
that later CE versions build on (`LightVolumes.cfi`, `TiledShading.cfi`, `GpuParticles.cfx`,
`CommonSVO.cfi`, `ParticleVT.cfi`, `Total_Illumination.cfx`). For a D3D9/SM3.0 target those are all
**SKIP** regardless of CE5, because they require compute/structured buffers. If CE5 source is
obtained later, the same domain scan (§4–§9) can be repeated with the tables as a template.

---

## 11. Adoption shortlist for skygfx (D3D9/SM3.0)

Ordered by value/effort, all supported by anchors above:

**ADOPT (pure SM3.0 math or cheap pattern)**
1. Hable filmic curve + exact sRGB encode — `HDRPostProcess.cfx:301-308`.
2. Poisson-disk PCF kernel + texel snapping — `ShadowUtils.h:19`, `:69`.
3. Static shadow caching / incremental updates — `ShadowCache.cpp:10`, `:85`, `:284`.
4. Tight per-frustum caster lists — `ObjManShadows.cpp:30`, `:163`, `:224`.
5. Vegetation static instancing + per-instance LOD/sprite switch + bending — `Vegetation.cpp:268`, `:141`, `:461`; `Vegetation.h:74`, `:127`.
6. Water gloss falloff + multi-layer normal compositing — `Water.cfx:1092-1099`.
7. Light data/resource separation (`SRenderLight` / `CDLight`) — `IShader.h:2332`, `:2554`.
8. Shader-cache header/combination pattern for the CSO pipeline — `Shaders/Shader.h:472`, `:569`, `:814`.

**ADAPT (portable core, drop the heavy part)**
1. Projected water grid without HW tessellation — `terrain_water_quad.cpp:211-268`.
2. FFT ocean sampling (vs_3_0 `tex2Dlod`) if the wave simulation budget allows — `Water.cfx:599-613`.
3. Sun-shadow LOD projection, 1–2 cascades max — `LightEntity.cpp:219-329`.
4. EV100-style exposure adapted to timecyc exposure ranges — `HDRPostProcess.cfx:265-284`.
5. FXAA 3.9 as a fallback AA (CE 3.8-era ships no SMAA) — `PostAA.cfx:62`.
6. Nishita LUT sky only if sky gradient quality becomes a priority — `SkyLightNishita.cpp:93`, `:202`.
7. Water caustics for underwater areas — `WaterVolumeRenderNode.h:90-93`.

**SKIP (SM4+/DX11/compute or pipeline rewrite)**
1. LPV / light volumes, tiled shading, GPU particles, SVO clouds, virtual texturing, GPU sort/fluid — §9 list.
2. Hardware-tessellated water and terrain — `terrain_water_quad.cpp:224`.
3. Deferred shading G-buffer pipeline — `CREDeferredShading.cpp`.
4. Omni cube shadows at SA scale — `LightEntity.cpp:1265`.
5. Stencil shadow volumes from CE1 — `StencilShadowConnectivityBuilder.cpp`.
6. Remote shader compiler and the CryFX effect system.
