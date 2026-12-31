# Atom Renderer Source Inventory (O3DE 26.10)

Date: 2026-12-21
Scope: read-only inventory of the O3DE Atom renderer modules available on this machine.
Project: `C:\Dev\shaisse_hub\skygfx_plus`

## 1. Where the real source lives

The `Atom-*` folders under `C:\Dev\shaisse_hub\oDerby\build\windows\External\` are **CMake/MSBuild build trees only** (`.vcxproj`, `cmake_install.cmake`, stamp/depend files, no code). Their `cmake_install.cmake` files point at the real source:

| Build copy | Points at |
|---|---|
| `External/Atom-443702a9` | `C:/O3DE/26.10/Gems/Atom` |
| `External/AtomBridge-e6a701fc` | `C:/O3DE/26.10/Gems/AtomLyIntegration/AtomBridge` |
| `External/AtomContent-31358df5` | `C:/O3DE/26.10/Gems/AtomContent` |
| `External/AtomFont-4cd95177` | `C:/O3DE/26.10/Gems/AtomLyIntegration/AtomFont` |
| `External/AtomLyIntegration-3028c86d` | `C:/O3DE/26.10/Gems/AtomLyIntegration` |
| `External/AtomRenderOptions-ad6471f5` | `C:/O3DE/26.10/Gems/AtomLyIntegration/AtomRenderOptions` |
| `External/AtomToolsFramework-e1eba3d7` | `C:/O3DE/26.10/Gems/Atom/Tools/AtomToolsFramework` |
| `External/AtomTressFX-157a8eb8` | `C:/O3DE/26.10/Gems/AtomTressFX` |
| `External/AtomUtils_Core-27922592` | `C:/Dev/shaisse_hub/oDerby/Submodules/AtomUtils_Core` |
| `External/AtomViewportDisplayIcons-b26c732b` | `C:/O3DE/26.10/Gems/AtomLyIntegration/AtomViewportDisplayIcons` |
| `External/AtomViewportDisplayInfo-88d191a4` | `C:/O3DE/26.10/Gems/AtomLyIntegration/AtomViewportDisplayInfo` |

`C:\Dev\shaisse_hub\oDerby\build\windows\o3de\Gems\Atom*` is likewise a build/install tree (34 `.vcxproj` + install scripts), not source.

**Real source root: `C:/O3DE/26.10/Gems/Atom`** (plus `AtomLyIntegration`, `AtomContent`, `AtomTressFX` under `C:/O3DE/26.10/Gems/`, and `AtomUtils_Core` in `C:/Dev/shaisse_hub/oDerby/Submodules/`).

### Critical caveat: headers + shaders only

`C:/O3DE/26.10` is an **installed O3DE SDK**, not a full engine checkout. There are **zero `.cpp` files** in the Atom gems. What is on disk:

- 853 `.h` (public/interface headers)
- 317 `.azsli` + 120 `.azsl` (shader source)
- 205 `.cmake`, 168 `.pass`, 124 `.shader`, 110 `.materialgraphnode`, 98 `.material`, plus assets

So the inventory covers public API surface, shader library and pass/material assets. Implementation bodies (`.cpp`) are not present anywhere on this machine (verified by searching `C:/O3DE`, `C:/Dev/shaisse_hub`, `C:/gci_build`, `C:/backup` for `Renderer.cpp` / `Device_DX12.cpp`).

No code was modified for this report.

## 2. Module inventory

Ratings for **SM3.0/D3D9 relevance** are 0–5: 0 = none, 1 = tooling/editor only, 2 = conceptual (architecture/algorithms), 3 = portable technique, 4 = directly adaptable, 5 = direct SM3/D3D9 code. Atom targets SM5+/DX12/Vulkan/Metal, so nothing scores above 3.

### 2.1 `Atom` (core gem) — `C:/O3DE/26.10/Gems/Atom`

- Kind: **RHI + RPI framework, feature set, shader assets, tools**
- Total: 2556 files (853 `.h`, 317 `.azsli`, 120 `.azsl`, 168 `.pass`, 124 `.shader`, 205 `.cmake`, 110 `.materialgraphnode`, 98 `.material`, ...)
- SM3.0/D3D9 relevance: **2 / 5** overall (architecture and shader concepts; no SM3 backend)

Top-level layout: `Asset/`, `Bootstrap/`, `Component/`, `Feature/`, `Platform/`, `RHI/`, `RPI/`, `Tools/`, `Utils/`.

#### RHI (render hardware interface)

| Path | Files | Contents |
|---|---|---|
| `RHI/Code` | 249 `.h`, 21 `.cmake`, 1 `.inl` | Core RHI API |
| `RHI/DX12` | 12 `.h`, 23 `.cmake` | D3D12 backend |
| `RHI/Vulkan` | 32 `.h`, 27 `.cmake` | Vulkan backend + Glad loader headers |
| `RHI/Metal` | `.cmake` only | Metal backend build files |
| `RHI/Null` | 10 `.h`, 16 `.cmake` | Null backend |
| `RHI/Assets` | `IndexFormat.azsli`, `VertexFormat.azsli` | Shared shader includes |
| `RHI/Registry` | per-platform `PlatformLimits.setreg`, `PhysicalDeviceDriverInfo.setreg` | Runtime limits |

Key core headers (`RHI/Code/Include/Atom/RHI/`, 171 headers):
`Device.h`, `PhysicalDevice.h`, `CommandList.h`, `CommandQueue.h`, `SwapChain.h`,
`PipelineState.h`, `ShaderResourceGroup.h`, `Buffer.h`, `BufferPool.h`, `Image.h`,
`DeviceDrawPacket.h`, `DeviceDrawPacketBuilder.h`, `DeviceShaderResourceGroup.h`,
`DeviceRayTracingPipelineState.h`, `DeviceRayTracingShaderTable.h`, `Factory.h`,
`Limits.h`, `ConstantsData.h`, `DeviceFeatures.h` (in `RHI.Reflect`).

- **D3D12 backend** (`RHI/DX12`): `RHIDX12Interface.h`, `DX12Bus.h`, `ShaderStageFunction.h`, `BufferPoolDescriptor.h`, `PipelineLayoutDescriptor.h`, `PlatformLimitsDescriptor.h`, `ReflectSystemComponent.h`, platform `Base.h`/`Base_Windows.h`, OpenSSL `md5.h`.
- **No D3D9 backend, and no D3D11 backend.** Backends are DX12, Vulkan, Metal, Null. A grep for `d3d9|direct3d9|DX9` finds nothing but binary `.exr` matches.
- SM3.0/D3D9 relevance: **1 / 5** for RHI itself. The abstraction (device/command list/SRG pool/swapchain) maps loosely onto D3D9, but the API assumes modern features (descriptor tables, render passes, compute, RT).

#### RPI (render pipeline interface)

| Path | Files | Contents |
|---|---|---|
| `RPI/Code` | 239 `.h`, 16 `.cmake`, 3 `.inl` | Public + Reflect + Edit + Builders headers |
| `RPI/Assets` | 15 `.azsli`, 3 `.azsl`, 3 `.shader`, 8 `.resourcepool`, textures | Core shaders/SRGs |
| `RPI/Tools` | — | (empty in SDK layout) |

Header groups under `RPI/Code/Include/Atom/`:
- `RPI.Public`: `RPISystem.h`, `RenderPipeline.h`, `Scene.h`, `View.h`, `ViewGroup.h`,
  `FeatureProcessor.h`, `FeatureProcessorFactory.h`, `MeshDrawPacket.h`, `PipelineState.h`,
  `ViewportContext.h`, `WindowContext.h`, `Configuration.h`.
- `RPI.Public/Pass` (+ `Pass/Specific`): `Pass.h`, `ParentPass.h`, `RenderPass.h`,
  `RasterPass.h`, `ComputePass.h`, `CopyPass.h`, `FullscreenTrianglePass.h`,
  `SwapChainPass.h`, `EnvironmentCubeMapPass.h`, `MSAAResolvePass.h`,
  `DownsampleMipChainPass.h`, `SelectorPass.h`, `PassSystem.h`, `PassFactory.h`.
- `RPI.Public/Shader`: `Shader.h`, `ShaderSystem.h`, `ShaderResourceGroup.h`,
  `ShaderVariant.h`, `ShaderVariantAsyncLoader.h`.
- `RPI.Reflect`: `Material/`, `Shader/`, `Model/`, `Image/`, `Buffer/`, `Pass/`, `System/`.
- `RPI.Edit` / `RPI.Builders`: material/shader authoring descriptors.
- SM3.0/D3D9 relevance: **2 / 5** (pass graph + variant/SRG concepts are portable; implementation is SM5+).

#### Feature/Common

| Path | Files | Contents |
|---|---|---|
| `Feature/Common` | 287 `.azsli`, 168 `.pass`, 121 `.shader`, 117 `.azsl`, 110 `.h`, 96 `.material` | Feature processors, passes, shaders |

- Feature processor headers (`Feature/Common/Code/Include/Atom/Feature/`):
  `CoreLights`, `Shadows`, `ImageBasedLights`, `Decals`, `ScreenSpace`, `PostProcess`/`PostProcessing`
  (`Bloom`, `Ssao`, `DepthOfField`, `MotionBlur`, `ColorGrading`, `ExposureControl`,
  `ChromaticAberration`, `FilmGrain`, `LookModification`, `PaniniProjection`),
  `ReflectionProbe`, `SpecularReflections`, `CubeMapCapture`, `SkyBox`, `Mesh`, `SkinnedMesh`,
  `MorphTargets`, `RayTracing`, `SplashScreen`, `DisplayMapper`, `ACES`, `Utils`.
- Passes (`Assets/Passes/`, 165 `.pass`): `Forward.pass`, `Deferred*.pass`, `Shadow*.pass`,
  `Bloom*.pass`, `Ssao*.pass`, `Taa.pass`, `Transparent.pass`, `SkyBox.pass`,
  `SilhouetteGather.pass`, `Skinning.pass`, `UI.pass`, plus a `Mobile/` set (13 passes:
  `Pipeline.pass`, `Forward.pass`, `DeferredFog.pass`, `DisplayMapper.pass`, ...).
- Shaders (`Assets/Shaders/`): `ForwardPassSrg.azsl`, `DeferredPassSrg.azsl`, `Depth/DepthPass.azsl`,
  `Shadow/`, `PostProcessing/` (Bloom, ColorGrading, LUTs), `Reflections/`, `ScreenSpace/` (SSAO),
  `SkyBox/`, `LightCulling/`, `MorphTargets/`, `MotionVector/`, `BRDFTexture/`, `ImGui/`, `AuxGeom/`.
- Shader library (`Assets/ShaderLib/Atom/Features/`): `PBR`, `Materials`, `Math`, `Shadow`,
  `CoreLights`, `Decals`, `LightCulling`, `MeshInfo`, `MorphTargets`, `Pipeline`,
  `PostProcessing`, `RayTracing`, `ScreenSpace`, `Skin`, `ColorManagement`.
- SM3.0/D3D9 relevance: **3 / 5** for algorithm ideas (SSAO, culling, shadow passes, post chain are the same concepts SkyGFX implements); AZSL source itself is SM5+ and uses cbuffers, SRGs, compute.

#### Tools

| Path | Files | Notes |
|---|---|---|
| `Tools/AtomToolsFramework` | 91 `.h` + cmake | Tool/document framework |
| `Tools/MaterialCanvas` | 165 files | Node-graph material authoring |
| `Tools/MaterialEditor` | 60 files | Material editing UI |
| `Tools/PassCanvas` | 13 files | Pass graph tooling |
| `Tools/ShaderManagementConsole` | 10 files | Shader management |

- SM3.0/D3D9 relevance: **1 / 5** (concept of material/pass authoring only).

#### Other Atom subdirs

| Path | Files | Kind | SM3/D3D9 |
|---|---|---|---|
| `Asset/Shader` | 14 `.h`, 9 `.settings`, config under `Assets/Config/Shader/Platform` | Shader asset builder | 1 |
| `Asset/ImageProcessingAtom` | 68 `.h`, 42 `.preset` | Texture/image processing builder | 1 |
| `Utils/Code` | 16 `.h`, 8 `.inl` | Math/serialization/image helpers | 1 |
| `Bootstrap/Code` | 3 `.h` | Launcher bootstrap | 0 |
| `Component/DebugCamera` | 7 `.h` | Debug camera component | 0 |
| `Platform/` | `.cmake` only | Platform permutations | 0 |

### 2.2 `AtomLyIntegration` — `C:/O3DE/26.10/Gems/AtomLyIntegration`

Kind: **integration/glue + feature gems (editor and runtime)**. Total 351 files (99 `.h`).

| Module | Files | Contents | SM3/D3D9 |
|---|---|---|---|
| `AtomBridge` | 25 | `AtomBridgeBus.h`, `FlyCameraInputBus.h`, `PerViewportDynamicDrawInterface.h`; shaders in `Assets/Shaders` | 1 |
| `AtomFont` | 23 | `AtomFont.h`, `FontRenderer.h`, `GlyphCache.h`, `FontTexture.h`, `FFont.h` | 1 |
| `AtomRenderOptions` | 8 | Registry settings + Windows platform cmake only | 0 |
| `AtomViewportDisplayIcons` | 10 | Icon shaders + platform build | 0 |
| `AtomViewportDisplayInfo` | 13 | `AtomViewportInfoDisplayBus.h` | 0 |
| `AtomImGuiTools` | 19 | ImGui bus/headers | 1 |
| `CommonFeatures` | 139 | Largest integration gem: components for lights, mesh, decal, camera, material, post FX (`Code/Include/AtomLyIntegration/CommonFeatures/...`) | 1 |
| `ImguiAtom` | 17 | ImGui integration | 1 |
| `EditorModeFeedback` | 31 | Editor-mode feedback effects | 0 |
| `TechnicalArt` | 30 | Technical art tooling | 0 |

### 2.3 `AtomContent` — `C:/O3DE/26.10/Gems/AtomContent`

Kind: **asset/content gem**. 477 files: 156 `.material`, 118 `.png`, 88 `.jpg`, 40 `.ppm`, 16 `.fbx`, plus `.exr`.
`ReferenceMaterials/Assets` holds the reference PBR material set. SM3.0/D3D9 relevance: **1 / 5** (material definitions are conceptually useful, but tied to Atom's materialtype system).

### 2.4 `AtomTressFX` — `C:/O3DE/26.10/Gems/AtomTressFX`

Kind: **feature gem (hair simulation/rendering)**. 78 files: 16 `.pass`, 12 `.shader`, 11 `.azsli`, 7 `.azsl`, test data (`HeadBoneChainHairStyle`, `.xgen`).
Dirs: `Assets/Passes`, `Assets/Shaders`, `Assets/TestData`. Uses GPU compute (SM5+). SM3.0/D3D9 relevance: **0 / 5**.

### 2.5 `AtomUtils_Core` — `C:/Dev/shaisse_hub/oDerby/Submodules/AtomUtils_Core`

Kind: **shader/utility gem (project submodule)**. 69 files: 9 `.cpp`, 8 `.h`, 36 `.cmake`, 3 `.azsli`, 1 `.azsl`, plus material assets.
Note: this is the one Atom module on disk that does contain `.cpp` implementation files (9).
Key assets:
- `Assets/ShaderLib/AtomUtils/Core/PBR/Lighting/StandardLighting_Brdf.azsli`
- `Assets/ShaderLib/AtomUtils/Core/PBR/Lighting/StandardLighting_Customizable.azsli`
- `Assets/Shaders/ExampleMinimalPBR/` (`ExampleMinimalPBR.azsl`, `.azsli`, `.material`, `.materialtype`, `.shader`)
- `Assets/LightingPresets/White_4x2_iblskyboxcm.exr`

Code: `Code/Include/AtomUtils/Core/Utils.h`, `AtomUtils_CoreBus.h`, `AtomUtils_CoreConfiguration.h`, `AtomUtils_CoreTypeIds.h`, with per-platform cmake.
SM3.0/D3D9 relevance: **2 / 5** (PBR lighting BRDF organization is a useful reference; the shader code is SM5+).

## 3. RHI backends summary

| Backend | Path | Present | SM3.0/D3D9 |
|---|---|---|---|
| D3D12 | `Gems/Atom/RHI/DX12` | yes (headers/cmake) | no (SM5/6, DX12) |
| Vulkan | `Gems/Atom/RHI/Vulkan` | yes | no |
| Metal | `Gems/Atom/RHI/Metal` | cmake only | no |
| Null | `Gems/Atom/RHI/Null` | yes | no |
| D3D11 | — | **absent** | — |
| **D3D9** | — | **absent** | — |

Atom's shader pipeline is AZSL (`*.azsl`/`*.azsli`) compiled by AZSLc/dxc to DXIL or SPIR-V, i.e. SM5.0+/SM6.x. It has no SM3.0 path, no fixed-function path and no D3D9 device.

## 4. Notes for SkyGFX

- The only genuinely portable material is conceptual: pass graph (`.pass`), feature processors, SRG/cbuffer layout, and the algorithm choices in `Feature/Common` (SSAO, light culling, shadows, bloom/tonemap chain) — all of which SkyGFX already does in D3D9 SM3.0.
- The PBR shader library (`ShaderLib/Atom/Features/PBR`, `AtomUtils_Core/.../StandardLighting_Brdf.azsli`) is the closest analogue to SkyGFX's `PBR_Common.hlsl`; useful for formula cross-checking, not for code reuse under SM3.0.
- Nothing in Atom targets or supports D3D9/SM3.0, so no code here can be lifted directly into the SkyGFX D3D9 pipeline.
