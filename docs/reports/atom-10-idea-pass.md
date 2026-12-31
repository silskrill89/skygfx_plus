# AT10 - Atom idea pass, merged with the RAGE / CryEngine / ReVC surveys

Lane AT10 (read-only). Date 2026-12-21. Project `C:\Dev\shaisse_hub\skygfx_plus`.
The only file written is this report. No code was changed.

## 0. Sources and method

**Atom root.** `C:/Dev/shaisse_hub/oDerby/build/windows/External/Atom-443702a9` is a CMake
artifact directory only (`CMakeFiles/`, `INSTALL.vcxproj`, no sources). The real source behind
it is the O3DE SDK checkout the oDerby build was configured against:
`C:/O3DE/26.10/Gems/Atom` (RPI, RHI, Feature/Common, plus `AtomLyIntegration`). All Atom
anchors below are relative to that root. Header line numbers are from O3DE 26.10.

**Existing surveys merged.**

- RAGE: `docs/reports/rage-{parity-matrix,renderer-integration,lighting-model,shadow-model,megashader-helpers,sky-atmosphere,source-tonemap}.md`
- CryEngine: `docs/reports/cryengine-{d3d9-renderer,postfx,shadows,lighting,materials,antialiasing}.md`
- ReVC: `docs/reports/revc-{04-rendering,08-perf,10-plan}.md`
- Atom: no prior `atom-*.md` existed. `docs/reports/bulk-forwardplus-idea-pass.md:24-30`
  explicitly says "no atom-*.md source analysis exists in this tree", so this pass is the first.

**Dedup rule (the "not yet in a workstream" filter).** An idea is excluded when it already
has a row in one of:

| Existing workstream | Where | Absorbs |
|---|---|---|
| Bulk idea pass, ranks 1-124 | `docs/reports/bulk-forwardplus-idea-pass.md` | most RAGE/CE/OE/deep-audit ports |
| GTA V mode program GV3-GV7 | `docs/plans/gta5-mode-program.md:119-238` | RAGE vehicle / lighting / water / shadows / tonemap |
| Particle overhaul M0-M9 | `docs/reports/revc-10-plan.md:89-277` | every ReVC/OE particle feature |
| Shadow module M0-M5 | `docs/reports/shadows-module-design.md:395-411` | sun shadow map, contract, caching |

Excluded items are still listed, with their destination, in Appendix A. Items whose gap has
already been closed in our tree are in Appendix C - several "obvious" ports from the older
reports turned out to be done already (RAGE tangent frame, normal reconstruct, parallax
reflection, white-point tonemap normalization, tree stipple, c112-c116 removal).

**Ranking.** Expected gain x confidence / effort for *our* stack. Ties go to always-on work
over default-off work. Effort: **S** <= 2 days, **M** = 3-10 days, **L** = 2-4 weeks.
Feasibility: **Yes**, **Yes-limited** (reason stated), **No** (Appendix B).

**Lanes used in this pass** (proposed, not yet registered):

`AT-PASS` pass graph & RT ownership, `AT-SHADER` shader variants/collections/upload,
`AT-RHI` resource lifetime & memory, `AT-DEPTH` depth sources, `AT-PROF` measurement,
`AT-SHADOW` Atom shadow config (feeds the shadow lane), `AT-MAT` material model,
`AT-POSTFX` post-processing passes, `AT-DEBUG` debugging tools,
`RG-SKY` RAGE sky/IBL, `RG-WATER` RAGE water, `RG-LIGHT` RAGE lighting/ambient,
`RG-BUILD` RAGE building/world materials, `RG-HELP` RAGE shader helpers,
`CE-LIGHT` CryEngine lighting, `CE-MAT` CryEngine materials, `CE-AA` antialiasing,
`CE-POSTFX` post-processing, `VC-STATE` ReVC state/batching.

---

## 1. Master ranked table (top 30)

| rank | idea | source | anchor | improvement class | our system | gain [EST] | SM3.0/D3D9 feasibility | effort | lane |
|---:|---|---|---|---|---|---|---|---|---|
| 1 | Declared pass dependency graph + runtime pass insert/enable | Atom | `RPI.Reflect/Pass/PassRequest.h:49-52` (`m_executeAfterPasses`/`m_executeBeforePasses`), `RPI.Public/Pass/Pass.h:460-465`, `RPI.Public/RenderPipeline.h:237-241` (`AddPassBefore`/`AddPassAfter`), `PipelinePassChanges.h:19-25` | PASS-ARCH | postfx chain | No direct ms; makes every reorder safe and individually bisectable; replaces the implicit inline sequence | **Yes** (CPU-side) | M | AT-PASS |
| 2 | Shader variant key: bit-packed option layout + per-variant cost estimate + one upload path | Atom (+CE P8) | `RPI.Reflect/Shader/ShaderOptionGroupLayout.h:102-108,180-199` (`GetBitOffset`/`GetBitCount`/`GetCostEstimate`/`EncodeBits`), `ShaderVariant.h:46-56`, `ShaderResourceGroup.h:100-103` | SHADER-VARIANT | PBR shader family, `pipelinecommon.cpp` | Prevents another 996-slot shader shipping silently; prunes dead blocks per variant (8-56 constants); kills upload/read drift | **Yes-limited** - register sets only, no constant buffers or reflection | L | AT-SHADER |
| 3 | Per-pipeline shader collection + fallback chain | Atom | `RPI.Reflect/Material/ShaderCollection.h:40-90,169`, `MaterialTypeAsset.h:78-93` (`MaterialPipelinePayload`), `ShaderVariant.h:46-56` (`UseKeyFallback`) | SHADER-VARIANT / CORRECTNESS | pipeline switch (PBR/PS2/Xbox/IV/mobile) | A missing CSO degrades to a declared fallback instead of a latched failed pass (`smaaBroken`, `ivGradePSFailed` class); one readable table of shader-per-pipeline | **Yes** | M | AT-SHADER |
| 4 | Transient attachment pool: lifetime-declared RT reuse | Atom | `RHI/TransientAttachmentPool.h:38-90` (`BeginScope`/`EndScope`), `AliasedHeap.h`, `ResourcePoolDatabase.h:30` | MEMORY / PERF-CPU | postfx RTs, SSAO alias, depthPrepass | VRAM: removes duplicate camera-sized/half-res rasters across non-overlapping passes; no per-pass create/destroy churn | **Yes-limited** - D3D9 cannot alias one allocation, but a pre-created surface pool keyed by lifetime is equivalent for our small RT set | M | AT-RHI |
| 5 | Explicit per-attachment load/store policy | Atom | `PassTemplate` slots (`LoadStoreAction` in every `*.pass`, e.g. `Assets/Passes/EsmShadowmaps.pass`), `RPI.Public/Pass/PassAttachment.h:133` | PERF-GPU / bandwidth | postfx passes, front-buffer copies | Skips redundant clears and full-screen copies; generalizes the copy-collapse win already booked in bulk rank 3 to every pass | **Yes** | S | AT-PASS |
| 6 | Shared depth mip pyramid module | Atom | `Assets/Passes/DepthMax.pass`, `DepthDownsample.pass`, `DepthToLinearDepth.pass`; `RHI/ImagePool.h:69` | PERF-GPU / ENABLER | `depthPrepass.cpp`, SSAO depth alias | One pyramid feeds SSAO, contact shadows, DoF, soft particles, SMAA depth edges instead of each pass building its own downsample | **Yes** - R32F point-sampled mip chain | M | AT-DEPTH |
| 7 | Per-pass GPU timestamp queries | Atom | `RHI/QueryPool.h`, `RPI.Public/GpuQuery/*`, `PerformanceCollectionNotificationBus.h` | TOOLING / PERF | profiler, postfx | Attributes ms per pass; makes every ranking here measurable instead of estimated | **Yes-limited** - `D3DQUERYTYPE_TIMESTAMP` is optional; `EVENT` + one-frame latency always works | S | AT-PROF |
| 8 | ESM filter + per-light shadow config (filter method, sample count, normal bias, cascade count/split, cached shadows) | Atom | `Feature/CoreLights/ShadowConstants.h:32-40`, `Feature/Shadows/ProjectedShadowFeatureProcessorInterface.h:26-88`, `CoreLights/DirectionalLightFeatureProcessorInterface.h:84-107`, `Assets/Passes/EsmShadowmaps.pass` | VISUAL / QUALITY | shadow module (`shadows.cpp`, reserved M5 map) | Soft shadows from a blurred depth map instead of 16-tap PCF; normal-offset bias removes acne; config per light instead of hard-coded bias | **Yes-limited** - ESM needs an FP target + `exp`; Atom's Kawase blur is a compute pass and must become a raster blur | M | AT-SHADOW |
| 9 | Material functor table: material property -> shader config/constants | Atom | `RPI.Reflect/Material/MaterialFunctor.h:63-165,195-212`, `MaterialTypeAsset.h:78-86`, `MaterialPropertiesLayout.h:23-39` | ARCH / MAINTAIN | `building_materials.h`, `brdfLibrary.h`, constant upload | One rule table replaces the hand-maintained INI -> constant -> shader lists; enables per-texture overrides; no ms by itself but removes the dead-constant class permanently | **Yes** | M | AT-MAT |
| 10 | Wire the physical point/spot attenuation that already exists | CE (+RAGE) | CE `shadeLib.cfi:251-276`; ours `shaders/include/gta5/RageLighting.hlsl:145` (`RAGE_PointAttenuation`), `:162` (`RAGE_SpotAttenuation`, both currently unused), `VehiclePBR_Modern.hlsl:260` (`ClusterDir`, `atten = a*a`) | VISUAL | PBR cluster lights | Street lamps get physical falloff and a real spot cone for ~15 ALU, replacing the squared window | **Yes** | S | CE-LIGHT |
| 11 | Building height-map parallax | RAGE | `rage-parity-matrix.md` §3; RAGE `gta_parallaxPS1.asm` (BumpSampler s1) | VISUAL | `VehiclePBR_Modern.hlsl` `main_building` | Wall/road depth without geometry; 2 extra taps, no new constant block if the height rides in an existing map | **Yes** - `tex2D` with a bias, no gradient in a branch | M | RG-BUILD |
| 12 | Planar water reflection capture | RAGE | `rage-parity-matrix.md` §4; RAGE `water/waterPS1.asm:86` (`texldl ..., s1`, `waterReflectionScale`) | VISUAL | water (`waterPipe.cpp`, `Water_Parallax.hlsl:498` `SkyReflection`) | Real reflections instead of a sky tint + analytic sun glint; costs one extra scene render, so tier 3 only | **Yes-limited** - needs a mirrored camera, a clip plane and a half-res target; the RW 3.6 camera path can be re-entered like the envmap sphere capture (`envmap.cpp`) | L | RG-WATER |
| 13 | HDR IBL capture target + dither | Atom (+RAGE #3) | RHI `Image.h` float formats (`A16B16G16R16F`); RAGE `rage-sky-atmosphere.md` §4 item 3 | VISUAL | `postfx.cpp:7495` `GetIBLTexture` | Removes 8-bit banding that every smooth sky/reflection gradient exposes; ~0 ALU, one format change | **Yes-limited** - query the format, keep the existing A8R8G8B8 fallback | S | RG-SKY |
| 14 | Mie sun lobe + non-additive sky | RAGE | `rage-sky-atmosphere.md` §4 item 1; RAGE `sky_system.fx:556-583` | VISUAL | `shaders/ps/DynamicSky.hlsl` | Removes the flat radial glow; bright halo / dark rim; ~10 ALU, no new sampler | **Yes** | S | RG-SKY |
| 15 | Hemisphere fill ambient | RAGE | `rage-megashader-helpers.md` §3 row 5 (`SkyLightCalculateFillLights`, `CalcAmbient` n² branch) | VISUAL | `shaders/include/PBR_Common.hlsl` / ambient block (`pipelinecommon.cpp:195` `ClampAmbientToSky`) | Directional ambient: cool sky above, warm bounce below, AO-aware; few ALU, additive so shadows stay | **Yes** - needs an AO source (SSAO exists) | S | RG-LIGHT |
| 16 | Histogram-percentile exposure | Atom | `Assets/Passes/LuminanceHistogramGenerator.pass`, `EyeAdaptation.pass`, `DownsampleMinAvgMaxCS.pass` | VISUAL / QUALITY | `LuminanceReduce.hlsl`, `LuminanceAdapt.hlsl`, exposure in `postfx.cpp` | Percentile exposure ignores sun/specular outliers that a mean chases; a min/avg/max reduction is the cheap middle ground | **Yes-limited** - Atom's histogram and min/avg/max passes are compute; ps_3_0 can do a fixed-point mip reduction, not a true 64-bin histogram | M | AT-POSTFX |
| 17 | Sky view-direction gradient | RAGE | `rage-sky-atmosphere.md` §4 item 2; RAGE `sky_system.fx:556-583` (`zenithBlend = abs(dir.z)`, `azimuthBlend`) | VISUAL | `DynamicSky.hlsl` | Fixes the view-dependent screen-space capture and the sun-disc smearing; needs a camera basis (spare constants or a VS view ray) | **Yes** | M | RG-SKY |
| 18 | Cloud dimming -> sun/moon scatter | RAGE | `rage-sky-atmosphere.md` §4 item 4; RAGE `sky_system.fx:587-633,688-730` | VISUAL | `DynamicSky.hlsl` | Two-layer density (large/small), squared base/mid/shadow colours, dimming feeding the sun halo; biggest sky gap after the sun | **Yes** - ~20-30 ALU | M | RG-SKY |
| 19 | Filtered abs + octave-fade fBm | RAGE | `rage-megashader-helpers.md` §3 row 6 (`filteredabs`) | VISUAL / ALU | `shaders/include/Noise.hlsl:116` `NoiseFbm3` | Distant cloud/sky noise stops shimmering and crawling; no change up close; 2 smoothsteps | **Yes** | S | RG-HELP |
| 20 | Sky-driven ambient ceiling | RAGE | `rage-sky-atmosphere.md` §4 item 6 | VISUAL | `pipelinecommon.cpp:195` `ClampAmbientToSky` | Night ambient derives from the captured sky's mean luminance instead of only skyTop/skyBot | **Yes-limited** - mean of `g_iblTex` needs a small readback; do it on the env-update cadence, not per frame | M | RG-LIGHT |
| 21 | Producer window around `CMBlur::OverlayRenderFx` | ReVC | `revc-04-rendering.md` §4 item 2; ours `coronaShield.h` window + `spriteFlushShield.h` | STATE / CORRECTNESS | effects-phase state ownership | Closes the last unowned state block in the effects phase (stencil, front-buffer texture, up to three blend pairs) | **Yes** | M | VC-STATE |
| 22 | Water height-map parallax tap | RAGE | `rage-parity-matrix.md` §4; RAGE `waterPS1.asm:46-61` | VISUAL | `Water_Parallax.hlsl:498`/`:1420` `main_v` | Cheap depth illusion in the water surface; 1-2 taps if the height already rides in a sampled map | **Yes** | S | RG-WATER |
| 23 | Post-AA contrast-adaptive sharpen | Atom (+CE AA #3) | `Assets/Passes/ContrastAdaptiveSharpening.pass` | VISUAL | after SMAA (`postfx.cpp` `DrawSMAA` exit) | Recovers detail softened by temporal SMAA; 5 taps, ~0.1 ms at 1080p | **Yes** | S | AT-POSTFX |
| 24 | SRG frequency split (per-frame / per-view / per-material) | Atom | `RPI.Public/Shader/ShaderResourceGroupPool.h`, `ShaderResourceGroup.h`, `RHI/ShaderResourceGroupPool.h` | PERF-CPU | `pipeUploadPBR` (`pipelinecommon.cpp:1383`) + per-draw register writes | Per-draw uploads shrink to material-only registers; frame/view blocks upload once; removes hundreds of `SetPixelShaderConstantF` calls per frame | **Yes** - no constant buffers in D3D9, but the frequency split is CPU policy | M | AT-SHADER |
| 25 | Resolve the surface type once per material and pass an int | CE | CE `SurfaceTypeManager.cpp:233`; ours `src/extras/brdfLibrary.h:740` `GetSurfaceTypeFromMaterial`, unused field `src/skygfx.h:1175` `materialType` | PERF-CPU | material classification | Removes a per-mesh strstr/hash chain; ~0.1-0.5 ms in the dense city (follow-on half of bulk rank 17) | **Yes** | S | CE-MAT |
| 26 | Moon phase + star occlusion | RAGE | `rage-sky-atmosphere.md` §4 item 5 | VISUAL | `DynamicSky.hlsl` (`moonData.w` is already uploaded as moon phase) | Moon shaped by phase and lunar dimming; stars gated by cloud dimming and the moon disc, not sun brightness alone | **Yes** | S | RG-SKY |
| 27 | DoF min-CoC tile pyramid | Atom (+CE postfx #7) | `Assets/Passes/NewDepthOfFieldTile3x3.pass`, `NewDepthOfFieldTileReduce.pass`, `NewDepthOfFieldFilterLarge/Small.pass` | PERF-GPU / QUALITY | `postfx.cpp` `DrawDOF` + `shaders/ps/DOFChain.hlsl` | Wide blur runs only where CoC needs it; fewer taps at equal bokeh. DoF is default off, so payoff is conditional | **Yes** | M | AT-POSTFX |
| 28 | SSR-lite for water and car glass | Atom | `Assets/Passes/ReflectionScreenSpace{Trace,Blur,Composite}.pass` | VISUAL | water, vehicle glass | Local reflections on water and glass; 6-12 step half-res march | **Yes-limited** - no Hi-Z, fixed steps, needs the colour + depth copy that water already makes | L | AT-POSTFX |
| 29 | Split the sprite batch on a ztest policy change | ReVC | `revc-04-rendering.md` §4 item 4; ours `spriteFlushShield.cpp` batch policy | CORRECTNESS | sprite flush shield | Removes "last caller's ztest applies to the whole batch" | **Yes** | S | VC-STATE |
| 30 | GTAO horizon-based AO (algorithm only) | Atom | `Assets/Passes/GtaoCompute.pass`, `GtaoParent.pass` | VISUAL | `postfx.cpp` `DrawSSAO_Overhaul`, `SSAO.hlsl` | Better noise-free AO than the current kernel SSAO at similar cost | **Yes-limited** - the Atom pass is compute; only the horizon search transfers to ps_3_0 (no groupshared denoise) | L | AT-POSTFX |

---

## 2. Top 30, fully sketched

Each entry: what to change, where, expected effect. Anchors are symbol-first because line
numbers drift across concurrent lanes.

### 1. Pass dependency graph + runtime insert/enable (Atom, M, AT-PASS)

- **Atom:** `PassRequest` carries `m_executeAfterPasses` / `m_executeBeforePasses`
  (`PassRequest.h:49-52`), resolved into `Pass::m_executeBeforePasses/m_executeAfterPasses`
  (`Pass.h:460-465`); `RenderPipeline::AddPassBefore/AddPassAfter` (`RenderPipeline.h:237-241`)
  mutate the tree at runtime; `PipelinePassChanges` (`:19-25`) notifies consumers when passes
  change or hot-reload.
- **Ours:** `ColourFilter_switch` + `DrawPipeChain` in `src/render/postfx.cpp` encode the order
  as an inline sequence; `src/render/PostFXPipeline.h` is a dead skeleton with no `.cpp`.
- **Change:** replace the inline order with a static table of
  `{name, fn, inputs, outputs, enableKey, requiredShaders}`; resolve order from declared
  before/after edges, not from row order; expose per-row enable and a debug "disable this pass"
  key that walks the same table. Keep `ColourFilter_switch` as the single walker.
- **Effect:** every later reorder (motion blur before tonemap, lens after AA) becomes a table
  edit with a bisect key instead of moving calls in a 486-line function. No direct ms.

### 2. Shader variant key + cost table + one upload path (Atom/CE, L, AT-SHADER)

- **Atom:** `ShaderOptionDescriptor` stores `m_bitOffset`, `m_bitCount` and `m_costEstimate`
  (`ShaderOptionGroupLayout.h:196-199`), encodes/decodes into a `ShaderVariantKey`
  (`:180-189`), and the SRG can carry a fallback key (`ShaderResourceGroup.h:100-103`).
- **Ours:** `makePS` (`pipelinecommon.cpp:1040`), `makeVS` (`:1092`), `CreateShaders` (`:1177`);
  per-pipe manual constant uploads; `pipeUploadPBR` (`:1383`) is the one existing chokepoint
  (AGENTS.md c22/c23 rule).
- **Change:** define a `ShaderVariantKey` struct (pipeline, PBR flags, normal-map, mobile, water
  tier) with bit offsets and a cost field; select the PS/VS pair from it; route every constant
  write through one `pipeUploadShaderParams(stage)` that knows the frequency and the layout.
  Reuse the existing c22/c23 contract as the first block.
- **Effect:** no shader can silently grow past its budget unnoticed (cost is data), and the
  upload path stops drifting from the HLSL declarations. Frees registers when a variant prunes
  an unused block.

### 3. Per-pipeline shader collection + fallback (Atom, M, AT-SHADER)

- **Atom:** a material type holds a `MaterialPipelineMap` of `MaterialPipelinePayload`
  (`MaterialTypeAsset.h:78-93`), each with its own `ShaderCollection`; a `ShaderCollection::Item`
  (`ShaderCollection.h:40-90`) carries the shader asset, a `ShaderVariantId` and a draw-item type;
  `ShaderVariant::UseKeyFallback` (`ShaderVariant.h:46-56`) covers unbaked variants.
- **Ours:** the pipeline enum in `src/skygfx.h` + per-pipe `CreateShaders` branches; failures are
  latched (`smaaBroken`, `fxFloatRT`, `ivGradePSFailed` - see bulk rank 117).
- **Change:** one table `pipeline -> ordered list of {csо id, variant key, fallback id}`; resolve
  at init, log the chosen item once, and fall back down the list on create failure instead of
  latching a black pass.
- **Effect:** a missing CSO becomes a degraded mode, not a black screen; the table is the only
  place that knows which shader a pipeline uses.

### 4. Transient attachment pool (Atom, M, AT-RHI)

- **Atom:** `TransientAttachmentPool::Begin/BeginScope/EndScope/End` (`:57-90`) hands out
  transient images per scope; `AliasedHeap` reuses memory across non-overlapping lifetimes;
  `ResourcePoolDatabase` (`:30`) is the central registry of pools.
- **Ours:** ad-hoc `CreateTexture`/`RwRasterCreate` sites in `postfx.cpp` (`TrackRaster:787`),
  `depthPrepass.cpp`, and the SSAO alias; `OnDeviceReset` (`postfx.cpp:6195`) re-creates them.
- **Change:** a small `RtPool` with fixed descriptors (size, format, lifetime tag
  `frame / half-res / quarter-res / persistent`) and acquire/release by tag. No aliasing of the
  same bytes; just stop creating a second 1920x1080 surface when the first is free.
- **Effect:** lower VRAM and fewer create/destroy calls per frame; the reset path becomes one
  loop over the pool.

### 5. Explicit load/store policy (Atom, S, AT-PASS)

- **Atom:** every pass slot declares `LoadStoreAction` (`LoadAction` / `StoreAction`), e.g.
  `EsmShadowmaps.pass` uses `Load` for the depth input and `DontCare` for the stored output.
- **Ours:** passes clear or copy by habit; the front-buffer copy collapse is already booked in
  bulk rank 3, but the policy is not centralized.
- **Change:** add `{load, store}` to each row of the pass table from item 1 and honour it:
  `DontCare` -> skip the clear, `Store` -> keep, `Load` -> no redundant copy. D3D9 equivalents
  are `Clear`, `LoadSurf`, and `StretchRect`.
- **Effect:** removes redundant clears/copies per frame; the largest single win is the same one
  bulk rank 3 measures (~4 x 8 MP blits + camera End/Begin pairs).

### 6. Shared depth mip pyramid (Atom, M, AT-DEPTH)

- **Atom:** `DepthMax`, `DepthDownsample`, `DepthToLinearDepth` are separate declared passes
  over a depth chain (`Assets/Passes/*.pass`), so every consumer shares one set of mips.
- **Ours:** `src/render/depthPrepass.cpp` renders quarter-res depth for PBR buildings; SSAO has
  its own alias (`depthPrepass.h`, `postfx.cpp` SSAO lifecycle).
- **Change:** own one depth chain (quarter, eighth, sixteenth + linearized variant) rebuilt once
  per frame after the prepass; expose `DepthPyramid_Get(level)` to SSAO, contact shadows, DoF,
  soft particles and SMAA depth edges.
- **Effect:** each consumer stops building its own downsample; new depth-based features get a
  ready input. Enabler, not a direct ms win.

### 7. Per-pass GPU timestamps (Atom, S, AT-PROF)

- **Atom:** `RHI::QueryPool` + `GpuQuery` in RPI.Public; `PerformanceCollectionNotificationBus`
  publishes per-pass timing.
- **Ours:** profiler is CPU-side (`diagnostics.cpp` slots); pass cost is inferred from reports.
- **Change:** create a timestamp query pool when `D3DQUERYTYPE_TIMESTAMP` is supported (query
  caps at init), bracket each pass-table row, resolve one frame late, print a per-pass ms line
  with the existing `dbglog_throttle`. Fall back to `D3DQUERYTYPE_EVENT` + CPU span.
- **Effect:** the ranking in this document becomes measurable; every future perf claim gets a
  number per pass. ~0.05 ms CPU overhead for issue/resolve.

### 8. ESM + per-light shadow config (Atom, M, AT-SHADOW)

- **Atom:** `ShadowFilterMethod` = `None/Pcf/Esm/EsmPcf` (`ShadowConstants.h:32-40`);
  `ProjectedShadowDescriptor` carries bias, normal bias, filter method, sample count, cached
  shadows (`ProjectedShadowFeatureProcessorInterface.h:30-88`); the directional light exposes
  `SetCascadeCount` (1-4), split scheme, per-cascade far depth
  (`DirectionalLightFeatureProcessorInterface.h:84-107`); `EsmShadowmaps.pass` chains a
  `DepthExponentiation` pass and a `KawaseShadowBlur` pass.
- **Ours:** `src/render/shadows.cpp/.h` facade; map mode is the reserved M5 in
  `shadows-module-design.md`.
- **Change:** when M5a lands, make the filter and bias fields per-light data instead of
  constants; add the ESM path (store `exp(k*d)` into an FP target, raster blur, sample and
  recover with `log`/division) behind `shadowFilter=esm`; keep PCF as the default A/B.
- **Effect:** soft contact edges at a fraction of the 16-tap PCF cost, and acne removed by the
  normal-offset bias. Feeds an existing lane, does not fork a new one.

### 9. Material functor table (Atom, M, AT-MAT)

- **Atom:** `MaterialFunctor` subclasses read material properties and configure shaders
  (`MaterialFunctor.h:63-165`), invoked per pipeline payload (`MaterialTypeAsset.h:78-86`);
  properties resolve by name to an index once (`MaterialPropertiesLayout.h:23-39`).
- **Ours:** `src/render/building_materials.h` profiles + `src/extras/brdfLibrary.h`
  (`GetSurfaceTypeFromMaterial:740`) + manual constant blocks in `buildingPipe.cpp`.
- **Change:** a rules table `{predicate on material class/tex flags -> {shader variant key,
  constants, render states}}`, evaluated once when a material is first seen and memoized on
  `TexInfo`. Property -> index resolution cached at init.
- **Effect:** no per-mesh decisions, one place to change behaviour, per-texture overrides become
  possible without touching shader code.

### 10. Wire the physical attenuation (CE/RAGE, S, CE-LIGHT)

- **Atom/other:** CE `shadeLib.cfi:251-276`; RAGE helpers already written in our tree:
  `RAGE_PointAttenuation` (`RageLighting.hlsl:145`) and `RAGE_SpotAttenuation` (`:162`).
- **Ours:** `ClusterDir` (`VehiclePBR_Modern.hlsl:260`) computes `atten = Content(lightC) * a * a`
  (squared window).
- **Change:** call the existing RAGE helpers in `ClusterDir` and the building light loop, using
  the radius already in `c48.w` (per the CE report) and a direction/scale-offset pair for the
  spot cone. Keep the old form behind a key for one wave.
- **Effect:** believable street-lamp pools and headlight cones; ~15 ALU, no new sampler.

### 11. Building height-map parallax (RAGE, M, RG-BUILD)

- **RAGE:** `gta_parallaxPS1.asm` samples `TextureSampler s0` + `BumpSampler s1` and offsets UVs
  by the height before the second tap (`rage-parity-matrix.md` §3).
- **Ours:** `VehiclePBR_Modern.hlsl` `main_building` (the env block comments on parallax at
  `:827` but only for `SphereEnvMapUV`).
- **Change:** after the diffuse tap, read height from the normal map alpha (or a spare channel),
  offset UV by `viewDir.xy * height * scale`, re-tap. One new scale constant, or pack it into the
  existing material block.
- **Effect:** visible depth on walls and roads for 2 taps; pairs with item 19's fBm detail.

### 12. Planar water reflection capture (RAGE, L, RG-WATER)

- **RAGE:** `water/waterPS1.asm:86` samples a rendered reflection texture scaled by
  `waterReflectionScale`; the header declares `ReflectTextureSampler`.
- **Ours:** `SkyReflection` (`Water_Parallax.hlsl:498`) is a sky tint + analytic sun glint; no
  planar capture (the `WATER_FRESNEL_IV_PLANAR` profile is a fresnel model only).
- **Change:** in `waterPipe.cpp`, before the water draw at tier 3, render the scene into a
  half-res reflection raster with a mirrored camera about the water plane and a clip plane
  (reuse the `envmap.cpp` sphere-capture camera re-entry pattern); bind it as a new sampler and
  blend with the existing fresnel split. Keep the sky tint as the low-tier fallback.
- **Effect:** real reflections of buildings, vehicles and the sun on water. Cost is a second
  scene render, so gate on tier and distance.

### 13. HDR IBL capture + dither (Atom/RAGE, S, RG-SKY)

- **Atom:** RHI float image formats (`A16B16G16R16F`) are supported through `Image.h`.
- **Ours:** `GetIBLTexture` (`postfx.cpp:7495`).
- **Change:** create the IBL target as `A16B16G16R16F` when `CheckDeviceFormat` passes, keep the
  8-bit fallback, add a triangular dither before the final sky write in `DynamicSky.hlsl`.
- **Effect:** removes banding in the sky and in every reflection that samples it. No meaningful
  ALU cost.

### 14. Mie sun lobe + non-additive sky (RAGE, S, RG-SKY)

- **RAGE:** `sky_system.fx:556-583` (phase `(1+cos^2)/(1+g^2-2g cos)^1.5`, `sky *= saturate(1-phase)`,
  then add the sun lobe).
- **Ours:** `DynamicSky.hlsl` - a horizon/zenith lerp, no phase term.
- **Change:** `cosTheta = dot(viewDir, -sunDir)` (sun direction already in constants), phase with
  `g` as a constant or a spare knob, multiply the base sky by `saturate(1-phase)` and add
  `sunColorHdr * saturate(phase)`.
- **Effect:** bright halo and dark rim around the sun instead of a flat glow; ~10 ALU.

### 15. Hemisphere fill ambient (RAGE, S, RG-LIGHT)

- **RAGE:** `rage-megashader-helpers.md` §3 row 5 (`SkyLightCalculateFillLights`, the `n²`
  branch of `CalcAmbient`).
- **Ours:** ambient is a flat colour clamped by `ClampAmbientToSky` (`pipelinecommon.cpp:195`),
  consumed by buildings/vehicles/peds/trees.
- **Change:** add `PBR_HemisphereFill(N, AO, bounce)` in `PBR_Common.hlsl` as an *additive* fill
  gated by the existing ambient intensity: `skyColor * saturate(N.z*0.5+0.5)` plus
  `groundColor * saturate(-N.z*0.5+0.5)`, multiplied by AO.
- **Effect:** directional ambient (cool above, warm bounce below) while the multiplicative tint
  and shadows stay untouched.

### 16. Histogram-percentile exposure (Atom, M, AT-POSTFX)

- **Atom:** `LuminanceHistogramGenerator`, `EyeAdaptation`, `DownsampleMinAvgMaxCS` passes.
- **Ours:** `LuminanceReduce.hlsl`, `LuminanceAdapt.hlsl`, exposure applied in `TonemapPass.hlsl`
  (`c5.x`), plus a diagnostic histogram receipt (`postfx.cpp:677`).
- **Change:** keep the existing reduction, add a min/avg/max chain (raster mips, point sampling)
  and let the adaptation target a percentile proxy (e.g. `avg` clamped to `[min*4, max*0.5]`)
  instead of the raw mean. A true 64-bin histogram is not worth it on ps_3_0.
- **Effect:** exposure stops chasing the sun disc and specular highlights; night scenes stay
  readable without a per-scene key.

### 17. Sky view-direction gradient (RAGE, M, RG-SKY)

- **RAGE:** `sky_system.fx:556-583` uses `zenithBlend = abs(dir.z)` and
  `azimuthBlend = sqrt(-dir.x*0.5+0.5)` from a world-space direction, not screen position.
- **Ours:** `DynamicSky.hlsl` blends colours by screen/horizon factors.
- **Change:** pass the world view ray (VS output or reconstructed from camera basis constants in
  spare slots) and drive the gradient from it.
- **Effect:** the sky stops being view-dependent, and the sun disc stops smearing when the camera
  rotates. Prereq for items 14/18 to look right.

### 18. Cloud dimming -> sun/moon scatter (RAGE, M, RG-SKY)

- **RAGE:** `sky_system.fx:587-633` (two cloud layers + detail), `:688-730` (dimming), `:637-683`
  (sun/moon scatter through clouds).
- **Ours:** `DynamicSky.hlsl` clump field (`cloudField:70`), no dimming/scatter coupling.
- **Change:** two-layer density (large/small) from `NoiseFbm3`, squared base/mid/shadow colours,
  a `dimming` term that multiplies the sun lobe from item 14 and a horizon fade by `dir.z`.
- **Effect:** clouds shade the sky and eat the sun halo; the single biggest visual gap after the
  sun itself. ~20-30 ALU.

### 19. Filtered abs + octave-fade fBm (RAGE, S, RG-HELP)

- **RAGE:** `filteredabs` helper (`rage-megashader-helpers.md` §3 row 6).
- **Ours:** `NoiseFbm3` (`Noise.hlsl:116`), 3-tap infinite fBm.
- **Change:** add `NoiseFilteredAbs(x, dx)` and an optional footprint argument that fades the
  high-frequency taps by `smoothstep(0.2, 0.75, width)`.
- **Effect:** distant procedural clouds/sky stop shimmering; up-close look unchanged.

### 20. Sky-driven ambient ceiling (RAGE, M, RG-LIGHT)

- **RAGE:** `rage-sky-atmosphere.md` §4 item 6.
- **Ours:** `ClampAmbientToSky` (`pipelinecommon.cpp:195`) uses `skyTop`/`skyBot` only.
- **Change:** generate a 1x1 (or 4x4) mean-luminance mip of the IBL cube during the existing capture, read it back on the env-update cadence (not per frame), and use it as the ceiling with the current values as a floor/fallback.
- **Effect:** night ambient is derived from what is actually drawn; the night law stays but stops being disconnected from the sky.

### 21. CMBlur producer window (ReVC, M, VC-STATE)

- **ReVC:** `revc-04-rendering.md` §4 item 2 - `CMBlur::OverlayRenderFx` sets stencil, binds a
  front-buffer texture and changes up to three blend pairs inside one function.
- **Ours:** `coronaShield` producer window (`coronaShield.h`) + `spriteFlushShield` capture/close.
- **Change:** bracket `CMBlur::OverlayRenderFx` with the same window/capture contract, and add
  its blend pair to the profile table.
- **Effect:** closes the last unowned state block in the effects phase; removes a class of cross-producer leaks.

### 22. Water height-map parallax (RAGE, S, RG-WATER)

- **RAGE:** `waterPS1.asm:46-61` samples the surface height and offsets the second tap.
- **Ours:** `Water_Parallax.hlsl:1420` `main_v` (despite the name, there is no height offset today).
- **Change:** read height from the normal map's unused channel (or a spare texel), offset the detail/normal tap by `height * depthScale`, keep the existing refraction UV path separate.
- **Effect:** the surface reads as having volume; 1-2 taps.

### 23. Post-AA CAS sharpen (Atom, S, AT-POSTFX)

- **Atom:** `ContrastAdaptiveSharpening.pass` (AMD CAS).
- **Ours:** SMAA/TSAA output with no sharpen; the temporal rest weight visibly softens
  (`SMAA_Temporal.hlsl`).
- **Change:** add a CAS pass (5 taps, min/max weighted) right after the AA resolve, strength from INI, default low (0.2). The CE unsharp-mask item is the same slot - one implementation, not two.
- **Effect:** recovers edge detail lost to TAA; ~0.1 ms at 1080p.

### 24. SRG frequency split (Atom, M, AT-SHADER)

- **Atom:** `ShaderResourceGroupPool` / `ShaderResourceGroup` model per-frequency groups
  (per-frame, per-view, per-material) so each is updated once.
- **Ours:** `pipeUploadPBR` (`pipelinecommon.cpp:1383`) plus per-draw register writes in the pipes.
- **Change:** classify every constant by frequency, keep per-frame/per-view blocks in a shadow struct uploaded once per frame, and let the per-draw path write only material registers. No API change; this is CPU policy.
- **Effect:** removes hundreds of `SetPixelShaderConstantF` calls per frame; the c22/c23 dedupe already shows the pattern works.

### 25. Surface type resolved once (CE, S, CE-MAT)

- **CE:** `SurfaceTypeManager.cpp:233` resolves once and stores the id.
- **Ours:** `GetSurfaceTypeFromMaterial` (`brdfLibrary.h:740`) walks the material every mesh; `TexInfo::materialType` (`skygfx.h:1175`) is unused.
- **Change:** classify in `readTxt`/`TexDbFindCB`, store on `TexInfo`, read a byte in the pipes.
- **Effect:** removes the per-mesh classification chain (bulk rank 17 measures 0.1-0.5 ms in dense city); kills the reset invalidation.

### 26. Moon phase + star occlusion (RAGE, S, RG-SKY)

- **RAGE:** `sky_system.fx` moon block (`rage-sky-atmosphere.md` §1.4).
- **Ours:** `DynamicSky.hlsl`; `moonData.w` already carries phase.
- **Change:** shape the moon disc by phase (two arcs), multiply by lunar dimming, and gate stars by cloud density and moon disc coverage instead of sun brightness.
- **Effect:** correct crescent/gibbous moon and stars that disappear behind clouds. Few ALU.

### 27. DoF min-CoC tile pyramid (Atom/CE, M, AT-POSTFX)

- **Atom:** `NewDepthOfFieldTile3x3`, `TileReduce`, `FilterLarge/Small` passes.
- **Ours:** `DrawDOF` (`postfx.cpp`) + `DOFChain.hlsl` (CoC -> bokeh -> tent -> combine).
- **Change:** build a min-CoC pyramid (3x3 min then reduce), select the large or small blur per tile, composite only the needed taps.
- **Effect:** wide bokeh at a fraction of the taps; DoF is default off, so this matters only when it is enabled.

### 28. SSR-lite trace/blur/composite (Atom, L, AT-POSTFX)

- **Atom:** `ReflectionScreenSpaceTrace/Blur/Composite.pass` - a separable structure we can copy without the D3D11 bits.
- **Ours:** water has the scene colour + depth copies already; vehicle glass uses env maps only.
- **Change:** half-res ray march in screen space against the copied depth (6-12 steps, no Hi-Z), binary-refine 2 steps, blur, composite by fresnel. Reuse `EnsureSceneTexture`/`EnsureDepthTexture` (`waterPipe.cpp`).
- **Effect:** local reflections on water and glass; ~0.3-0.8 ms at half res [EST].

### 29. Sprite batch ztest split (ReVC, S, VC-STATE)

- **ReVC:** `Sprite.cpp:73-79` applies the last caller's ztest to the whole batch.
- **Ours:** `spriteFlushShield.cpp` enforces a depth contract on the batch.
- **Change:** key the batch on `(blend, texture, ztest, zwrite)` and flush when the policy changes instead of inheriting.
- **Effect:** correct depth on mixed batches; no extra draws in the common case.

### 30. GTAO horizon AO (Atom, L, AT-POSTFX)

- **Atom:** `GtaoCompute.pass` / `GtaoParent.pass` (compute; algorithm is horizon search).
- **Ours:** `DrawSSAO_Overhaul` (`postfx.cpp`), `SSAO.hlsl`.
- **Change:** port the horizon-based gather (per-pixel slice rotation, 2-4 slices, horizon angle search, analytic weight) to ps_3_0 at half res; keep a small spatial blur instead of the compute denoise.
- **Effect:** less noise and fewer halos than the kernel SSAO at comparable cost. SSAO is default off, so this is a quality upgrade only when enabled.

---

## 3. Tail table (ranks 31+)

Same columns; no sketches.

| rank | idea | source | anchor | improvement class | our system | gain [EST] | SM3.0/D3D9 feasibility | effort | lane |
|---:|---|---|---|---|---|---|---|---|---|
| 31 | Fullscreen triangle pass (3-vertex draw, no IB) | Atom | `RPI.Public/Pass/FullscreenTrianglePass.h` | PASS-ARCH | every fullscreen pass | Removes the quad IB and one vertex per pass; ~0 ms | **Yes-limited** - vs_3_0 has no `SV_VertexID`; use a static 3-vertex VB | S | AT-PASS |
| 32 | Bloom dual-Gaussian energy mix | Atom (+CE) | `Assets/Passes/Bloom{Downsample,Blur,Composite}.pass` | VISUAL | `BloomPyramid.hlsl`, `DrawBloom` | Slightly more energy-preserving bloom | **Yes** | S | AT-POSTFX |
| 33 | Kawase wide blur (raster form) | Atom | `KawaseShadowBlur.pass` is compute; the filter is a 4-tap iteration | PERF-GPU | shadow blur, glow, half-res smoke | Wide blur with 4 taps per iteration instead of a big Gaussian | **Yes** - implement as ps_3_0, ignore the compute pass | S | AT-POSTFX |
| 34 | Horizon fog fade in the sky gradient | RAGE | `rage-sky-atmosphere.md` §4 item 7 | VISUAL | `DynamicSky.hlsl` | Sky meets fog smoothly at the horizon | **Yes** | S | RG-SKY |
| 35 | Azimuth east/west transition colours | RAGE | `rage-sky-atmosphere.md` §4 item 8 | VISUAL | `DynamicSky.hlsl` + upload in `postfx.cpp` | Sunrise/sunset asymmetry; needs new INI colours | **Yes** | M | RG-SKY |
| 36 | Packing helpers (`Pack2ZeroOneToU8`, `Pack2ZeroToOneToU8_5_3`, `DecompressHDR`) | RAGE | `rage-megashader-helpers.md` §3 row 7 | ALU / MEMORY | `CommonMath.hlsl` | No look change; enables storing two masks or an HDR sky in 8 bits | **Yes** | S | RG-HELP |
| 37 | Guarded `NlerpDir` | RAGE | `rage-megashader-helpers.md` §3 row 8 | CORRECTNESS | `CommonMath.hlsl` | Smooth blend without the `a ~= -b` blow-up | **Yes** | S | RG-HELP |
| 38 | Bicubic texture sampling | RAGE | `rage-megashader-helpers.md` §3 row 9 | VISUAL | `CommonMath.hlsl`, detail maps | Sharper detail upscale; 4 taps | **Yes** | S | RG-HELP |
| 39 | Normal from height map (GPG3 4-tap) | RAGE | `rage-megashader-helpers.md` §3 row 10 | VISUAL | `PBR_Common.hlsl` | Surface detail where only height exists; pairs with item 11 | **Yes** | S | RG-HELP |
| 40 | Emissive compensation in the tonemap | CE | `cryengine-postfx.md` §4 item 8 | VISUAL | `TonemapPass.hlsl` | Emissives stop clipping to white before the curve | **Yes** | S | CE-POSTFX |
| 41 | AA debug zoom view | CE | `cryengine-antialiasing.md` §5 item 7 | TOOLING | SMAA debug logging | Zoomed edge/blend view for tuning items in CE-AA | **Yes** | S | CE-AA |
| 42 | SMAA 2TX jitter + subsample indices | CE | `cryengine-antialiasing.md` §5 item 8 | VISUAL | `postfx.cpp` SMAA indices hard-zero | Real 2TX quality, but jittering SA's projection risks culling/pickups/depth | **Yes-limited** - feasible, high risk; defer | L | CE-AA |
| 43 | Separate gameplay surface from visual BRDF | CE | `cryengine-materials.md` §6 item 4 | ARCH | `brdfLibrary.h:36-259` | Enables future physics/audio surface hooks | **Yes** | S | CE-MAT |
| 44 | Surface-pair effect matrix | CE | `SurfacesLookupTable.h:17` | ARCH | none | Only if surface-dependent FX/decals are added | **Yes** | M | CE-MAT |
| 45 | Panini projection | Atom | `Assets/Passes/PaniniProjection.pass` | VISUAL | postfx | Straight verticals at wide FOV; niche | **Yes** | S | AT-POSTFX |
| 46 | Attachment readback / pass preview | Atom | `RPI.Public/Pass/AttachmentReadback.h` | TOOLING | debug menu | See any pass output without a capture tool | **Yes-limited** - readback is a `GetRenderTargetData` stall; debug only | S | AT-DEBUG |
| 47 | Shadow atlas priorities / caster prioritization | Atom | `ProjectedShadowFeatureProcessorInterface` shadow ids + `ProjectedShadowmaps.pass` | PERF-GPU | shadow module | Spend shadow texels on visible casters first | **Yes-limited** - D3D9 has one viewport per pass; priority is CPU policy | M | AT-SHADOW |
| 48 | IBL mip streaming / tail expansion | Atom | `RHI/StreamingImagePool.h:72-97` | MEMORY | `g_iblTex` | Only the sky capture, already tiny; low value | **Yes-limited** - no world texture streaming in our code | M | AT-RHI |
| 49 | Pipeline state cache keyed by pass | Atom | `RHI/PipelineStateCache.h` | PERF-CPU | `postfx.cpp` raw state writes | Dedupe identical state blocks per pass; overlaps the captured `IDirect3DStateBlock9` item | **Yes** | S | AT-PASS |
| 50 | Deferred fog from depth | Atom | `Assets/Passes/DeferredFog.pass`, `DeferredFogParams.inl` | VISUAL | `HeightFog.hlsl` + `DrawHeightFog` | Consistent depth-driven fog instead of per-object (check whether ours is already post-only) | **Yes** | S | AT-POSTFX |
| 51 | Material property name -> index cached | Atom | `MaterialPropertiesLayout.h:23-39` | PERF-CPU | material lookups | Micro; folded into item 9 | **Yes** | S | AT-MAT |
| 52 | Image/buffer access tags for one-frame lifetime | Atom | `ImageProperty.h`, `BufferProperty.h` | MEMORY | RT pool | The bookkeeping half of item 4 | **Yes** | S | AT-RHI |

---

## 4. Appendix A - captured elsewhere (excluded from the ranking)

Not re-listed because they already have a destination. The destination is the authority.

| Idea | Source | Destination |
|---|---|---|
| `IDirect3DStateBlock9` as the restore primitive | CE P1 | bulk rank 26 |
| Explicit RT stack `pipePushRT`/`pipePopRT` | CE P2 | bulk rank 27 |
| Ordered postfx pass table | CE P3 | **not captured before** - it is item 1 here |
| Motion blur before tonemap | CE P4 | bulk rank 58 / item 1 makes it a table edit |
| Resource registry + deferred release | CE P5 | bulk rank 30 |
| State chokepoint for textures/samplers | CE P6 | bulk rank 28 |
| Fullscreen input-dirty tracking | CE P7 | bulk rank 29 |
| Shader variant key + single upload | CE P8 | item 2 here (Atom's bit/cost model is the new part) |
| Canonical reset after device reset | CE P9 | bulk rank 118 |
| Pass-boundary receipts | CE P10 | bulk rank 119 |
| Output dither / log luminance / NaN guards | CE postfx | bulk ranks 55, 56 |
| EV100 + range adaptation | CE postfx | bulk rank 47 |
| Analytic height fog + sun lobe | CE postfx | bulk rank 48 |
| Sun-shaft mask + two-pass blur | CE postfx | bulk rank 49 |
| One-owner grading | CE postfx | bulk rank 50 |
| DoF near/far + min-CoC tiles | CE postfx | bulk rank 51 + item 27 here |
| Motion-blur velocity tiles | CE postfx | bulk rank 52 |
| Bloom dual-Gaussian | CE postfx | item 32 here (Atom pass structure) |
| Fused final composite | CE postfx | bulk rank 57 |
| Specular occlusion / env BRDF LUT / area-light sun / box-projected probe / Oren-Nayar | CE lighting | bulk ranks 41-45 |
| Atmospheric sky phase | CE lighting | bulk rank 46 |
| AA history rejection / adaptive history / unsharp / AABB clip / stencil cull / FXAA 3.9 | CE AA | bulk ranks 74-79 |
| Shadow contract enable / runtime bias / depth prepass extension / contact shadows / CSM / static cache | CE+RAGE shadows | bulk ranks 31-35 + shadow module M0-M5 |
| Material class on `TexInfo` | CE materials | bulk rank 17 |
| Physical tile culling / importance sort / 4->8 capacity | RAGE | bulk ranks 7, 8, 20 |
| Gloss-driven env mip | RAGE vehicles | bulk rank 37 |
| Particle batching / LOD / quotas / screen cap / 2D branch / soft depth | ReVC + OE | particle overhaul M0-M9 (`revc-10-plan.md`) |
| GTA V water/lighting/shadows/tonemap feature sets | RAGE | GV3-GV7 (`gta5-mode-program.md`) |

## 5. Appendix B - not portable (Atom / RAGE / CE)

| Idea | Anchor | Why not |
|---|---|---|
| Compute cluster assignment, structured-buffer light lists | Atom RHI compute model; `GtaoCompute.pass` | D3D9 has no compute, UAVs, atomics or groupshared memory |
| Draw-indirect / indirect arguments | `RHI/IndirectBufferWriter.h`, `DeviceIndirectArguments.h` | D3D9 has no `DrawIndirect` |
| Bindless SRG descriptors | `RHI/BindlessSrgDescriptor.h` | D3D9 binds per stage slot |
| Multi-device / XR / view groups | `MultiDeviceObject.h`, `XR/*`, `ViewGroup.h` | Single device, no stereo path in the hook |
| GPU pipeline libraries and PSO compilation | `DevicePipelineLibrary.h`, `PipelineState.h` | D3D9 has no PSO; shaders are precompiled CSOs |
| Async compute / async work queue | `AsyncWorkQueue.h` | Single render thread in the game |
| 3D render targets (volumetric fog) | `RHI/Image.h` (3D descriptor exists only for sampling in D3D9) | No 3D render targets in D3D9 |
| Texture arrays (cascades, shadow atlas as array) | `RHI/ImageView.h` | D3D9 has no texture arrays |
| Hardware PCF compare sampler | `RageLighting.hlsl` shadow path | `SampleCmpLevelZero` is SM4+; INTZ hook removed by decision |
| MSAA sample-frequency shading | `MSAAResolvePass.h` | D3D11-only |
| Atom's Kawase shadow blur as written | `KawaseShadowBlur.pass` (ComputePass) | Compute; item 33 is the raster substitute |
| Atom GTAO denoise as written | `GtaoCompute.pass` | Compute; item 30 keeps only the horizon search |

## 6. Appendix C - already implemented (no longer a gap)

Verified today; these are the "obvious" ports from the older reports that are already in our tree.
"Helper present" means the function exists and is SM3.0-guarded; whether every call site uses it
is a separate wiring question (item 10 is exactly that case for the light attenuation).

| Idea | Where it already is |
|---|---|
| RAGE cotangent tangent frame | `shaders/include/PBR_Common.hlsl:288` `PBR_ComputeTangentFrame` |
| RAGE normal reconstruct from 2 channels | `shaders/include/PBR_Common.hlsl:333` `PBR_ReconstructNormal2Ch` |
| RAGE parallax-corrected reflection | `shaders/include/PBR_Common.hlsl:362` `PBR_ReflectParallax` |
| RAGE roughness-aware env lobe | `shaders/include/PBR_Common.hlsl:394` `PBR_ReflLobeWeight` |
| RAGE white-point tonemap normalization | `shaders/ps/TonemapPass.hlsl:335-337` (`1.372511`) |
| RAGE stippled tree alpha | `shaders/ps/TreeAlpha.hlsl:56-65,173` (2x2 stipple + band) |
| c112-c116 dead-constant upload | removed - `src/render/buildingPipe.cpp:5,3107` says no shader declares those registers |
| RAGE point/spot attenuation helpers | written but unused - `shaders/include/gta5/RageLighting.hlsl:145,162` (item 10 wires them) |

## 7. What the merge says

1. **Atom's contribution is architecture, not shaders.** Its pass graph, per-pipeline shader
   collections, variant cost metadata and resource lifetime model are exactly the pieces our
   postfx/state layer lacks, and all four are CPU-side so SM3.0 is irrelevant to them.
2. **The Atom shading ideas that survive are few but good:** ESM shadow filtering, CAS sharpen,
   min-CoC DoF, the depth pyramid and the horizon AO. The rest of Atom's postfx is either
   compute-bound or already matched.
3. **The RAGE/CE tail is mostly helper-level now.** After the dedup, the surviving RAGE/CE
   items are small shader helpers, sky composition and one attenuation wiring - the big
   structural ports are already in the bulk pass or in GV/shadow/particle workstreams.
4. **Recommended first wave** (highest gain per day, all independent):
   item 10 (attenuation, S), item 13 (HDR IBL + dither, S), item 14 (Mie lobe, S),
   item 19 (filtered fBm, S), item 25 (surface type once, S) - and item 7 (GPU timestamps)
   first so the rest can be measured.
