# RAGE renderer integration map (real GTA V C++ source)

Lane: RGV10 (RAGE redo). Scope: read-only analysis; this document is the only file written.
Date: 2026-12-20.

Evidence tags:

- **[V-SRC]** - real GTA V C++ renderer source on disk:
  `E:/dev(dave)/releases/GTASource/rage/GTAV Source/src/dev_ng/game/renderer/` (126 files:
  `Deferred/`, `Lights/`, `RenderPhases/`, `PostProcessFX.cpp`, `RenderListBuilder.cpp`) and
  `.../dev_ng/rage/base/src/grcore/` (device/config_switches/stateblock),
  `.../dev_ng/game/shader_source/` (matching `.fx`/`.fxh`).
- **[V-PROJ]** - this project's source (`C:/Dev/shaisse_hub/skygfx_plus`).

> Earlier RAGE docs in this folder (`rage-parity-matrix.md`, `rage-lighting-model.md`,
> `rage-shadow-model.md`) were written when only GTA IV shader asm existed locally and marked
> every GTA V claim **[U]**. This lane can read the GTA V renderer C++ itself, so GTA V
> statements below are **[V-SRC]**. Where shader asm and C++ disagree, the C++ wins.
>
> Line numbers in `src/` drift while other lanes edit the tree. Every anchor also quotes a
> symbol name: re-grep the symbol if a line misses.

---

## 1. RAGE pipeline - structure with anchors

### 1.1 Per-frame stage order (GTA V, PC/D3D11 path)

```
Frame
├─ Shadow cascade phase                     RenderPhases/RenderPhaseCascadeShadows.cpp
│   ├─ split computation                    CalcSplitZ        :7056  (+ AdjustSplitZ :7035)
│   ├─ shadow map targets                   CreateRenderTargets :6248
│   ├─ per-cascade caster render            RenderListBuilder.cpp:2229-2230 (subphases)
│   └─ shadow reveal (edge/filter mask)     ShadowReveal()     :9159  "immediately before deferred lighting"
│
├─ G-buffer geometry pass                   Deferred/GBuffer.cpp:472-502 (PC target creation)
│   ├─ depth prime (Z only, no shading)      GBuffer::BeginPrimeZBuffer/EndPrimeZBuffer :1155-1160
│   └─ 4x A8R8G8B8 MRT + depth (+ stencil)   Deferred/DeferredConfig.h:23-40
│
├─ Deferred lighting                        RenderPhases/RenderPhaseDefLight.cpp:1377
│   ├─ SSAO (before scene clear)             SSAO::CalculateAndApply :1461
│   ├─ tiled depth downsample               CTiledLighting::DepthDownsample (TiledLighting.cpp:762)
│   ├─ ambient/directional/tiled dir+shadow DeferredLighting.cpp:1765 / :1844 / :1894
│   ├─ punctual light volumes (CM)          DeferredLighting::CalculateLightPass :1538
│   └─ skin / puddle / foliage / snow       RenderPhaseDefLight.cpp:1527-1616
│
├─ PostFX depth stage                       PostProcessFX.cpp:8667 ProcessDepthFX
│   └─ fog ray, depth blur, shadow-map mini
│
├─ PostFX non-depth stage                   PostProcessFX.cpp:9240 ProcessNonDepthFX
│   ├─ exposure readback + adaptation        :9413-9496, pp_exposure :9575-9586
│   ├─ high DOF buffers                     :9595-9610
│   ├─ bloom / light shafts (calcbloom)     :9692-9696, SSLR/lightrays :9744-9844
│   ├─ composite = tonemap + bloom + DOF
│   │   + noise (+ motion blur variants)    pp_composite :10327
│   ├─ AA (FXAA/TXAA/MLAA)                  :10513
│   ├─ FPV motion blur                     :10640-10659
│   ├─ lens distortion                     :10676
│   └─ blur vignetting / damage overlay     :10690+
│
└─ UI (PostFX::ProcessUISubSampleAlpha :8392)
```

Dispatch is via draw-list commands: `dlCmdProcessNonDepthFX` (`RenderPhaseStd.cpp:174-181`,
queued at `:467` and `:2311`). Shadows are a subphase of the main scene list
(`RenderListBuilder.cpp:2229`), not a separate frame phase.

### 1.2 G-buffer layout

`Deferred/DeferredConfig.h:23-40` (kept in sync with `lighting.fxh`):

| Target | Contents |
|---|---|
| `GBUFFER_RT_0` | RGB = albedo, A = SSA (sub-sample alpha) |
| `GBUFFER_RT_1` | RGB = normal, A = twiddle |
| `GBUFFER_RT_2` | R = diffuse/specular mix, G = specular exponent, B = fresnel, A = shadow |
| `GBUFFER_RT_3` | R = natural ambient, G = artificial ambient, B = emissive, A = skin/reflection intensity |
| `GBUFFER_DEPTH` | hardware depth |
| `GBUFFER_STENCIL` | separate stencil texture on D3D11/Xenon/Orbis (`:30-32`) |

PC targets are `grctfA8R8G8B8`, MSAA, `UseHierZ = true` (`GBuffer.cpp:444-502`).

### 1.3 Light culling (tiles) - build and consume

Build (`Lights/`):

1. **Depth downsample (GPU compute)** - `TiledLighting.cpp:762` `DepthDownsample()`;
   shader `shader_source/Lighting/tiled_lighting.fx:230-280` reads depth + G-buffer 2,
   reduces min/max depth and a "sky" flag per tile, writes
   `float4(linearDepthMin, linearDepthMax, isSky ? -1 : 0, 0)` into the classification
   texture (`TiledLighting.cpp:648`, format `A16B16G16R16F`, 64 bpp, UAV).
   Tile size is 16 px, 8 px at MSAA>4, 20 px on PS3 (`:469-471`, asserts `:812-818`).
2. **CPU/SPU light classification** - `Lights/LightClassification.inl` `ClassifyLights`
   (~:560). For every tile it builds tile-frustum planes from `[tileNear, tileFar]`
   (`CalcPlanes` :245-271) and intersects point/spot/capsule bounding volumes, producing
   `atFixedBitSet<MAX_STORED_LIGHTS>` per tile and per sub-tile, plus per-light stats
   (`m_numTiles16x16`/`m_numTiles64x64`, `:343`, `:370`, `:396`). The two-level grid
   (coarse 64 px + fine 16 px) is `NUM_TILES (2)` (`DeferredConfig.h:45`).
   `MAX_STORED_LIGHTS` = 1024 on PC (`TiledLightingSettings.h:22`).
   This job also runs on SPU (`SPU/LightClassificationSPU.cpp:175-246`).
3. **Per-light visibility sort** - `Lights/LightsVisibilitySort.cpp:61-79`,
   `lights.cpp:676-722` (`g_lightOrderSet`, `SortedLightArray`), and Hi-Z occlusion
   rejection in `LightCulling.h:42-108` (`COcclusion::IsConeVisible/IsBoxVisible/IsSphereVisible`).

Consume:

- The classification texel is `(TILE_DEPTH_MIN, TILE_DEPTH_MAX, TILE_SPECULAR, TILE_INTERIOR)`
  (`TiledLightingSettings.h:13-19`; note components 2/3 are reused as sky/interior flags in
  `tiled_lighting.fx:263-269`).
- Tile quads are expanded in the VS (`tiled_lighting.fx:653` `VS_lightTile`) and the
  directional/ambient/shadow light is evaluated only for relevant tiles: sky tiles are
  rejected (`:675`), specular/reflection variants gate on tile depth (`:677-680`), the
  direct-light pass gates on `tileData.w` (`:681`). `PS_lightTile` (`:554`) unpacks the
  G-buffer, evaluates one light and adds ambient + reflection.
- Punctual lights are drawn as deferred light volumes (`DeferredLighting.cpp`), with the
  per-tile bitsets driving visibility/shortlisting.

### 1.4 Shadow cascade phase

- 4 cascades: `CASCADE_SHADOWS_COUNT 4` (`rage/base/src/shaderlib/rage_constants.h:59`),
  1024x1024 per cascade on PC (`cascadeshadows_common.fxh:34-35`), atlas of
  `shadowResY * CASCADE_SHADOWS_COUNT` when no texture array (`RenderPhaseCascadeShadows.cpp:6261-6266`).
- Depth format: `grctfD32F` on PC, `grctfD24S8` (or D32F) on console, `grctfD16` at Medium
  shadow quality (`:6283-6310`).
- Splits: initialized linearly (`:3814-3819`), then `AdjustSplitZ` (`:7035`) blends the
  linear split with an exponential one: `z_exp = z0 * pow(zn/z0, (z_lin-z0)/(zn-z0))`,
  `z = z_lin + (z_exp - z_lin) * expWeight`. `CalcSplitZ` (`:7056`) applies the timecycle
  distance multiplier and high-altitude 7000 m clamp.
- Render: casters are built into the shadow subphases (`RenderListBuilder.cpp:2184-2285`),
  cascade viewports updated via `CCSMGlobals::UpdateViewport` (`:7931`).
- Reveal: `CCSMGlobals::ShadowReveal()` (`:9159`) runs immediately before deferred lighting:
  edge detection + bilateral filtering of the raw shadow map into a reveal mask, consuming
  `GBUFFER_STENCIL` for edges. Soft filtering is PC/console (`cascadeshadows_common.fxh:55`).

### 1.5 PostFX ordering

`ProcessDepthFX` (`PostProcessFX.cpp:8667`) runs before `ProcessNonDepthFX` (`:9240`).
The non-depth order, from the code read: exposure/adaptation (:9413-9590) → high-DOF
buffers (:9595) → bloom/light-shaft extraction (:9692) → SSLR/lightrays (:9744-9844) →
composite/tonemap with optional motion blur and noise (`pp_composite*` :10327) → AA
(:10513) → FPV motion blur (:10640) → lens distortion (:10676) → vignette/damage (:10690+).
Bloom is extracted before tonemap; AA runs after tonemap; lens effects run last.

### 1.6 Device state management

- Immutable state objects created once, bound per pass:
  `grcStateBlock::SetRasterizerState/SetDepthStencilState/SetBlendState`
  (`grcore/stateblock.h:367-396`), `SetStates(rs, dss, bs)` (`:406`).
- Pass entry/exit canonical blocks: `DeferredLighting::DefaultState()` /
  `DefaultExitState()` (`DeferredLighting.cpp:1196-1218`) - bind defaults on entry,
  restore a known exit block (including `grcViewport::SetCurrent(NULL)`).
- Render-target locking discipline: `GBuffer::LockTargets/LockSingleTarget/UnlockTargets`
  (`GBuffer.h:58-70`), `CRenderTargets::LockSceneRenderTargets/UnlockSceneRenderTargets`
  (`RenderPhaseDefLight.cpp:1469-1499`).
- Device lost/reset handling: `GBuffer::DeviceLost/DeviceReset` (`GBuffer.h:53-56`),
  `PostFX::DeviceLost/DeviceReset` (`PostProcessFX.cpp:4239-4243`).
- Shader variable ownership: global sampler slots assigned once for all light shaders
  (`DeferredLighting.cpp:1216-1232`), restored after shadow work
  (`CCSMSharedShaderVars::RestoreShadowMap`, `RenderPhaseCascadeShadows.cpp:5679`).

---

## 2. Mapping: ours vs RAGE, stage by stage

Verdicts: **matches** (same structural role), **divergent** (same role, different mechanism),
**missing** (RAGE has it, we have no equivalent).

| # | Stage | RAGE [V-SRC] | Ours [V-PROJ] | Verdict |
|---|---|---|---|---|
| 1 | Depth ownership | Full-res depth prime before G-buffer (`GBuffer.cpp:1155-1160`) | Quarter-res R32F + own D24S8 during building PBR draws (`depthPrepass.cpp:128-201`, call site `buildingPipe.cpp:2797-2806`) | **divergent** - same doctrine (own the depth, never read the game's), wrong resolution/owner for anything but SSAO |
| 2 | Material buffer / G-buffer | 4x A8R8G8B8 MRT + depth + stencil (`DeferredConfig.h:23-40`) | No G-buffer. Forward PBR draws (`buildingPipe.cpp:2102`, `vehiclePipe.cpp:2957`); depth-derived normal buffer RGBA8 (`postfx.cpp:7283`, `:7398`); PipeChain classify pack RGBA8 written by geometry, consumed only for reflections (`postfx.cpp:7544-7660`, `:7715`) | **divergent** - 0 true material targets vs 4; our classify pack is the closest analogue but is not consumed by lighting |
| 3 | Shadow map | 4 cascades x 1024², D32F, split blend, reveal mask (`RenderPhaseCascadeShadows.cpp:6248`, `:7035`, `:7056`, `:9159`) | None (`src/**/*shadow*` = `shadowContract.*` only). Contract only snapshots/restores state around SA stencil decals (`shadowContract.cpp:155-229`) | **missing** - the contract is state hygiene, not a shadow algorithm |
| 4 | SSAO | `SSAO::CalculateAndApply` before scene clear (`RenderPhaseDefLight.cpp:1461`); quarter linear depth reused by postfx (`PostProcessFX.cpp:9700`) | `DrawSSAO_Overhaul` (`postfx.cpp:4946`) on depthPrepass quarter depth, temporal + bilateral | **matches** - same role, same resource scale; ours adds temporal |
| 5 | Light culling | 16 px tiles; A16B16G16R16F classification with per-tile min/max depth + sky; two-level tile/subtile; 1024 lights; sorted, per-light stats (`TiledLighting.cpp:469`, `:648`, `:762`; `LightClassification.inl:560`; `TiledLightingSettings.h:13-22`) | 16 px tiles, 128x128 atlas RGBA8, 4 slots/tile, full `[near,far]` tile AABB, no sort/stats, 32 GPU lights (`forwardplus.cpp:10-15`, `:286-438`) | **divergent** - same tile size, far lower capacity, no depth bounds, no importance order |
| 6 | Light application | Deferred light volumes + tiled directional/ambient/shadow passes, stencil-marked (`DeferredLighting.cpp:1538`, `:1765`, `:1844`, `:1894`) | Forward per-material PS: 7 directionals + cluster lights (`VehiclePBR_Modern.hlsl:633`, `:913`; resolver `:251`) | **divergent** - per-material forward vs screen-space deferred |
| 7 | Ambient model | 3 bundles (natural/artificial interior/exterior) + emissive from `GBUFFER_RT_3` (`DeferredConfig.h:28`), evaluated in `tiled_lighting.fx` | Single ambient colour c4/c24 (`buildingPipe.cpp:2422`, `vehiclePipe.cpp:3649`, `:3967`); RAGE bundle shader functions exist (`RageLighting.hlsl`) but are not wired | **divergent** |
| 8 | Shadow phase ordering | Shadows render before lighting; reveal immediately before lighting (`:9159`) | Game stencil decals render inside the scene pass; contract wraps them in place (`shadowContract.cpp:179-229`) | **missing** (no phase to order) |
| 9 | PostFX depth stage | Dedicated `ProcessDepthFX` (`:8667`) before non-depth FX | SSAO + depth/normal history at the top of `ColourFilter_switch` (`postfx.cpp:4937-4964`); height fog later (`:5317`) | **divergent** - our depth consumers are scattered through the chain, no dedicated stage |
| 10 | Exposure / adaptation | Readback of 4 floats, hysteresis, `pp_exposure` (`:9413-9590`) | `EnsureLuminanceTargets` (`postfx.cpp:884`), `RenderLumaPass` (`:947`), `HystereticAdaptSpeed` (`:1053`) | **matches** |
| 11 | DOF | High-DOF buffers + bokeh sort + composite variants (`:9605`, `:10327`) | `DrawDOF` (`postfx.cpp:4459`), default off | **matches** in role, weaker (no compute bokeh) |
| 12 | Bloom / light shafts | `calcbloom` (`:9692-9696`), SSLR/lightrays (`:9744-9844`) | `DrawBloom` (`postfx.cpp:4539`), `DrawSunShafts` (`:4396`), `DrawGodRays` (`:5321`) | **matches** |
| 13 | Tonemap / composite | `pp_composite*` (`:10327`), filmic params (`:4082-4135`) | `ColourFilter_Modern` tonemap (`postfx.cpp:2404-2444`) inside the filter switch (`:5240-5245`) | **matches** |
| 14 | AA | AA pass after composite (`:10513`), TXAA/MLAA/FXAA, MSAA edge pass | SMAA (`postfx.cpp:5383`) / FXAA3 (`:5394`) in `DrawFinalEffects` | **matches** in role; **divergent** technique set |
| 15 | Motion blur / lens | MB inside composite (`pp_composite_mb*`), FPV MB after AA (`:10640-10659`), lens distortion last (`:10676`) | `DrawMotionBlur` (`postfx.cpp:5311`) after grade; CA (`:5288`) and grain (`:5290`) before AA; no lens distortion | **divergent** ordering |
| 16 | Height fog / god rays | Fog ray in the depth stage (`:8667`); light shafts (`:9744`) | `DrawHeightFog` (`postfx.cpp:5317`), `DrawGodRays` (`:5321`) after motion blur | **divergent** mapping |
| 17 | Device state | State objects bound per pass, default entry/exit, RT lock/unlock, lost/reset (`stateblock.h:367-406`; `DeferredLighting.cpp:1196-1218`; `GBuffer.h:53-70`) | `StateTxn`/`StateProfile` capture-restore (`statecontract.cpp:261-330`), `pipeDeviceStateSet` L1/L2/L3 chokepoint, raw saved blocks (`depthPrepass.cpp:58-73`), `ReleaseDefaultPoolResources`/`OnDeviceReset` (`postfx.cpp:5642`, `:5781`) | **matches** in intent; **divergent** mechanism (per-state 3 layers vs whole-block state objects) |
| 18 | Debug / telemetry | `__BANK` widgets, debug RT views (`RenderPhaseCascadeShadows.cpp:5269`) | ImGui menu, `ForwardPlus_DrawClusterDebug` (`forwardplus.cpp:963`), profiler scopes | **matches** |

---

## 3. The 5 highest-value structural alignments we can actually do (SM3.0 / D3D9)

Effort scale: **S** = 1-2 days, **M** = 3-6 days, **L** = 2-3 weeks, **XL** = 4+ weeks.

### 3.1 Single-cascade sun shadow map, seeded by the cascade split math - effort L

- RAGE: `RenderPhaseCascadeShadows.cpp:6248` (D32F map), `:7035-7056` (linear/exponential
  split blend), `:9159` (reveal mask before lighting), sampled from the G-buffer `shadow` channel
  (`DeferredConfig.h:27`).
- Ours: nothing (no shadow map exists in `src/`).
- Change: render one 1024² cascade of the sun into our own `R32F` colour depth target (the
  exact pattern `depthPrepass.cpp:128-201` already proves: own RT + own D24S8 + raw state
  save/restore), with the light matrix built from `weather.cpp`'s sun direction and
  `AdjustSplitZ`'s split formula (even one cascade benefits from the exponential split so
  the map's depth range matches the PBR depth encoding). Sample with 4-tap PCF on a free
  sampler (s6; s0-s5 are taken) and multiply the sun/directional terms in
  `VehiclePBR_Modern.hlsl`. The shadow-reveal pass (half-res bilateral filter of the raw
  map) is a second full-screen pass and can land later.
- Why it is the highest value: `rage-parity-matrix.md` §5 already names a single-cascade
  sun shadow map as the next real step; RAGE's whole shadow phase is built on it.
- Target: `src/render/depthPrepass.cpp` (extend into a shared own-depth module), or a new
  `src/render/sunShadow.cpp`; consumer `shaders/ps/VehiclePBR_Modern.hlsl`.
- Risk: state safety around the RT swap (solved pattern already in the file), sampler budget,
  and the D3D9 depth-as-texture format choice (R32F colour is the portable one).

### 3.2 Importance-sorted, compacted light list with per-light tile stats - effort S

- RAGE: `LightsVisibilitySort.cpp:61-79` (sort by importance), `lights.cpp:676-722`
  (`g_lightOrderSet`), per-light tile statistics `LightClassification.inl:343`, `:370`, `:396`.
- Ours: `CollectLights` keeps array order (`forwardplus.cpp:245-283`); tiles fill the first
  4 indices in order (`:403-419`); the first 32 collected lights are uploaded whether or not
  any tile uses them (`:480-498`).
- Change: after `CullLightsToTiles`, count per-light tile hits and screen coverage, sort
  descending by `tileCount * intensity`, remap the 1-based bytes in `g_fpTileData`, reorder
  `g_fpLights` before `UploadLightConstants`, and only upload lights with `tileCount > 0`.
  Keep the "tile bytes are 1:1 with g_fpLights order" invariant documented at `:54-58`.
- Target: `src/render/forwardplus.cpp`.

### 3.3 Depth-bounded tile culling from the quarter-res depth we already render - effort M

- RAGE: per-tile `[min,max]` linear depth in the classification texture
  (`TiledLightingSettings.h:13-19`, `tiled_lighting.fx:230-280`), consumed by
  `ClassifyLights` when building tile planes (`LightClassification.inl:590-650`).
- Ours: every tile is treated as a full frustum slab from near to far
  (`forwardplus.cpp:394-395`: `tileMinZ = -camFar`, `tileMaxZ = -camNear`), so a light 5 m
  behind the camera wall still takes slots in every tile it projects over.
- Change: reduce the existing quarter-res depth (`depthPrepass.cpp`) to per-tile min/max
  view-space Z and feed those bounds into the AABB test; a tile whose max depth is the far
  plane and whose min depth is near can also be flagged "sky/empty" and skipped.
  D3D9 constraint: the depth RT is `D3DPOOL_DEFAULT`, so readback is
  `GetRenderTargetData` -> sysmem surface -> `LockRect`; do it once per frame with a
  one-frame delay to avoid stalling the GPU on the same frame's depth.
- Target: `src/render/forwardplus.cpp` (+ a lockable depth copy in `src/render/depthPrepass.cpp`).

### 3.4 Per-tile capacity 4 -> 8 with an explicit count channel - effort M

- RAGE: arbitrary per-tile light lists (`atFixedBitSet<MAX_STORED_LIGHTS>`, up to 1024 stored
  lights), consumed by tile-expanded passes (`tiled_lighting.fx:554`, `:653`).
- Ours: 4 index bytes per tile (`forwardplus.cpp:14`, `:49`), no count; the shader ranks the
  4 candidates and shades the top 2 (`VehiclePBR_Modern.hlsl:251-322`).
- Change: two RGBA8 texels per tile (8 indices) or one extra channel for a count, so dense
  night tiles stop dropping lights at the cap (`FP_STAT_INST_OVER` in `forwardplus.cpp:43`
  already measures the drops). The resolver ranks 8 candidates for top-2.
- Constraint: the ps_3_0 constant-index cascade grows with the candidate count; fxc
  instruction counts must be checked before shipping (ps_3_0 has a hard static limit on
  the constant-index expansion). Keep the 32-light GPU bank unchanged.
- Target: `src/render/forwardplus.cpp` + `shaders/ps/VehiclePBR_Modern.hlsl`.

### 3.5 Reorder PostFX to the RAGE stage order - effort S

- RAGE: composite/tonemap with motion blur at `PostProcessFX.cpp:10327`, AA at `:10513`,
  FPV motion blur at `:10640-10659`, lens distortion at `:10676`.
- Ours: `postfx.cpp:5119-5322` (SunShafts -> DOF -> Bloom -> filter/tonemap -> CA/grain ->
  IV grade -> motion blur -> height fog -> god rays) and `:5380-5395` (SMAA/FXAA).
- Change: (a) move `DrawMotionBlur` into the pre-tonemap group so it blurs HDR linear
  radiance like RAGE's composite, not the graded LDR image; (b) move the CA/grain lens
  pair after SMAA/FXAA so the lens stage is last, matching RAGE's post-AA lens passes;
  (c) keep height fog and god rays before AA (RAGE's fog ray also runs before AA).
- Target: `src/render/postfx.cpp`.

Runner-up (not in the five): snapshotting the shadow-contract state with an
`IDirect3DStateBlock9` instead of the per-column 3-layer loop (`statecontract.cpp:309-330`)
- effort M, mostly a CPU-time win, no visual change.

---

## 4. What is impossible on our platform, and why

| RAGE structure | Anchor | Why it cannot be done in D3D9 / SM3.0 |
|---|---|---|
| Full deferred G-buffer pipeline (4 MRT + depth + stencil, lighting from G-buffer) | `DeferredConfig.h:23-40`, `GBuffer.cpp:472-502` | We hook SA's forward RW draw calls, not the scene traversal. A G-buffer requires intercepting every drawable (buildings, peds, vehicles, terrain, sky, transparents, decals) and replacing its shader; D3D9 also cannot sample a stencil surface as a texture (`GBUFFER_STENCIL`), which the lighting passes and shadow reveal rely on. |
| Compute-shader tile classification / UAV writes / groupshared reduction | `TiledLighting.cpp:785` (`SetVarUAV`), `:822` (`RunComputation`); `tiled_lighting.fx:230-280` | D3D9 has no compute shaders, UAVs, groupshared memory, atomics or thread groups. Our equivalent is CPU classification (`forwardplus.cpp:286`). |
| Reading MSAA G-buffer/depth samples with `Load`/sample index | `tiled_lighting.fx` `SAMPLE_INDEX`, `gbufferTexture2Global.Load` | D3D9 cannot read an MSAA surface as a texture and has no sample-index loads; MSAA resolves only. |
| 4-cascade texture array + stencil-reveal edge pass | `RenderPhaseCascadeShadows.cpp:9159`, `CASCADE_SHADOW_TEXARRAY` | D3D9 has no texture arrays (an atlas and 4 sampler slots would be needed), and no stencil-as-texture for the reveal edge detection. |
| 1024 stored lights, arbitrary per-tile light counts, per-pixel light loops | `TiledLightingSettings.h:22` | ps_3_0 has 224 float4 constants total; our 32-light bank already occupies c48-c111. A per-pixel list of 1024 lights cannot be addressed from constants, and there is no light-list buffer. |
| Deferred light volumes with ~70 light-pass permutations and stencil marking | `DeferredConfig.h:148-228`, `DeferredLighting.cpp:1538` | Requires the G-buffer above; the pass matrix is also a compile-time explosion of SM3.0 shaders. |
| Hi-Z / Hi-Stencil depth restore, fast depth clears | `GBuffer.h:86-103` | D3D9 exposes no HiZ API and no stencil texture; the fast depth-restore trick is Xenon-specific. |
| MSAA edge pass / EQAA fragment masks | `DeferredConfig.h:11-12`, `:33-38` | No fragment-mask exposure in D3D9; our passes own non-MSAA targets by design (`depthPrepass.cpp:169-176`). |
| PCSS / Nvidia / AMD shadow libraries, gather4 filters | `RenderPhaseCascadeShadows.cpp` (NvShadowReveal/AMDShadowReveal `:8968`, `:9043`) | SM3.0 has no gather and no compute; the vendor libraries are DX11-only. |
| Compute bokeh DOF with depth sort and UAV accumulation | `PostProcessFX.cpp:9605`, `pp_composite` bokeh variants | No UAV/compute in D3D9; a point-sprite approximation is possible but is not the same algorithm. |
| Tiled PostFX (`pcTiledPostFx`) | `PostProcessFX.cpp:202` param, `CTiledLighting::RenderTiles` | Tile dispatch and classification are compute-driven; full-screen passes are what D3D9 does well. |
| Deferred decals writing into the G-buffer, G-buffer MSAA resolve | `DeferredLighting.cpp:2170-2197` (`PrepareDecalPass`) | Same G-buffer ownership problem as the first row. |

Everything in this table is a platform/ownership limit, not an effort limit.

---

## 5. Cross-cutting notes for the next lanes

1. **The closest structural match we already have is SSAO**: RAGE computes it in the lighting
   phase from a quarter-res depth and reuses that depth in postfx; we compute it in postfx
   from our own quarter depth. Do not "align" it further; it is already the same shape.
2. **Tile size 16 is already identical** (`TiledLighting.cpp:469` vs `forwardplus.cpp:10`),
   so the classification math is directly comparable. The gaps are data (depth bounds,
   importance) and capacity, not geometry.
   Note: RAGE's `TILE_SPECULAR`/`TILE_INTERIOR` components show the classification texel is a
   general per-tile record, while ours is only a 4-light index list.
3. **Shadow work should start from the depth-target pattern**, not from SA's stencil path:
   `depthPrepass.cpp` already proves we can own an RT + DS pair, save/restore raw state, and
   survive a device reset inside a pipe callback.
4. **PostFX has one consumer-order contract**: `ColourFilter_switch` and `DrawFinalEffects`
   own the stage order (`postfx.cpp:4900-5395`). Any reorder must keep the
   `UFB_BeginWindow`/`UFB_MarkCameraDirty` copy tracking valid (`:5115-5117`, `:5350`).
5. **State ownership**: new passes must go through `pipeDeviceStateSet`
   (`pipelinecommon.cpp:1310-1404`) or save/restore raw device state exactly like
   `depthPrepass.cpp`; RAGE's equivalent discipline is the state-object + default/exit block
   pattern (`DeferredLighting.cpp:1196-1218`).

## 6. Anchor index

RAGE: `renderer/Deferred/{GBuffer,DeferredLighting,DeferredConfig}.{h,cpp}`,
`renderer/Lights/{TiledLighting,TiledLightingSettings,LightClassification.inl,LightCulling.h,LightsVisibilitySort.cpp,lights.cpp}`,
`renderer/RenderPhases/{RenderPhaseDefLight,RenderPhaseCascadeShadows}.cpp`,
`renderer/PostProcessFX.cpp`, `renderer/RenderListBuilder.cpp`, `renderer/RenderPhases/RenderPhaseStd.cpp`,
`shader_source/Lighting/tiled_lighting.fx`, `shader_source/Lighting/Shadows/cascadeshadows_common.fxh`,
`rage/base/src/grcore/stateblock.h`, `rage/base/src/shaderlib/rage_constants.h`.

Ours: `src/render/{forwardplus,postfx,depthPrepass,shadowContract,statecontract,pipelinecommon}.cpp`,
`src/render/{buildingPipe,vehiclePipe}.cpp`, `src/core/main.cpp`,
`shaders/ps/VehiclePBR_Modern.hlsl`, `shaders/include/gta5/RageLighting.hlsl`.

Companion docs: `docs/reports/rage-parity-matrix.md`, `rage-lighting-model.md`,
`rage-shadow-model.md`, `docs/SM3.0 D3D9 Limits and Restrictions.md`.
