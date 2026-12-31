# CryEngine shadows → mapped onto skygfx_plus

Read-only analysis lane. Scope: CryEngine's shadow system (shadow maps, cascaded sun
shadows, PCF/PCSS filters, bias, shadow caching, stencil use), extracted with file:line
anchors, then mapped onto our stack: the stencil-shadow state contract
(`shadowContract.cpp` / `statecontract.cpp`), the quarter-res building depth prepass
(`depthPrepass.cpp`), and the two RAGE shadow reports.

Verification tags:

- **[V-CE]** verified in CE source at `E:/SDKs/CRYENGINE-1` or `E:/SDKs/CRYENGINE-5`
  (file:line below; paths are relative to `Code/CryEngine/` unless the file is a shader
  under `Engine/Shaders/`).
- **[V-RAGE]** carried from `docs/reports/rage-shadow-model.md` / `rage-source-shadows.md`
  (GTA IV asm, GTA V source).
- **[V-PROJ]** verified in this project's source.
- **[U]** unverified or derived by arithmetic.

## 0. Sources actually available

| Source | Version / content | Status |
|---|---|---|
| `E:/SDKs/CRYENGINE-1` | 2016 CE source tree, `Code/CryEngine` only | **[V-CE]** |
| `E:/SDKs/CRYENGINE-5` | Same 2016 CE source plus Editor/Engine/Shaders/Tools | **[V-CE]** |
| `E:/SDKs/Crysis-CE2-ModSDK`, `E:/SDKs/FarCry-CE1` | Earlier CE trees - context only, not the subject of this report | context |
| `docs/reports/rage-shadow-model.md` (372 lines) | RAGE IV asm + project mapping | **[V-RAGE]** |
| `docs/reports/rage-source-shadows.md` (289 lines) | RAGE V CSM source | **[V-RAGE]** |

Important: the shadow sources in the two CE trees are **byte-identical** - `diff -q` on
`ShadowMap.cpp`, `Shadow_Renderer.cpp`, `ShadowUtils.cpp`, `ShadowCache.cpp` and
`D3DShadows.cpp` reports no difference. So every anchor below applies to both the
"3.8-era tree" and the CE5 tree in this workspace. The shader anchors come from the CE5
tree because only it ships `Engine/Shaders`.

Naming note: CE's "GSM" (Geometric Shadow Maps) is its cascaded sun shadow system.
"Stencil" in this renderer is not stencil shadow volumes; see §1.6.

## 1. The CE shadow system as evidenced

### 1.1 How the shadow pass is structured  **[V-CE]**

Two implementations coexist in this tree:

- the modern `CShadowMapStage` (`RenderDll/XRenderD3D9/GraphicsPipeline/ShadowMap.cpp`,
  903 lines), used when the new graphics pipeline is active (`ShadowMap.cpp:257-258`),
- the legacy `CD3D9Renderer::PrepareDepthMap` path
  (`RenderDll/XRenderD3D9/D3DShadows.cpp:744`, 1902-line file), still used by the old
  pipeline.

The modern stage is the clearer design:

1. **Pass groups by frustum type** - `SunCached`, `HeightmapAO`, `SunDynamic`,
   `LocalLight`, `Custom` (`ShadowMap.cpp:54-58`).
2. **One shadow render view per frustum**, with per-cubemap-side render lists
   (`Shadow_Renderer.cpp:73-93`). Casters are gathered per frustum and sorted by light
   (`Shadow_Renderer.cpp:53-70`), then drawn (`Shadow_Renderer.cpp:104-155`).
3. **Prepare** = `PrepareShadowViews()` → `PrepareShadowPool()` → one `CShadowMapPass`
   per frustum side (`ShadowMap.cpp:249-281`).
4. **Target selection per pass** (`ShadowMap.cpp:432-511`): shadow-pool atlas with a
   scissored clear (`:446-455`), a dynamic texture, the nearest-object map, a cached
   cascade map, heightmap AO, or a copy of the cached map (`:541-582`).
5. **Execute** = for every prepared pass, bind resources and draw
   `EFSLIST_SHADOW_GEN` render items (`ShadowMap.cpp:853-903`).

Supporting machinery:

- **Shadow pool**: `e_ShadowsPoolSize` default 2048² (`Cry3DEngine/cvars.cpp:386-387`),
  block-packed atlas with one eviction per frame (`D3DDeferredShading.cpp:3004-3120`,
  `r_ShadowPoolMaxFrames` eviction at `:3074-3078`).
- **Formats**: `D32F` default, `D16`, `D24S8` (`ShadowMap.cpp:190-210`;
  `D3DShadows.cpp:244-260`), controlled by `r_shadowtexformat`.
- **Caster culling**: each render node is tagged with the GSM LODs it contributes to,
  max 4 masked LODs (`Cry3DEngine/ObjManShadows.cpp:235-280`).
- **Terrain special cases**: sun shadows cull nothing for terrain, local lights cull
  front faces (`ShadowMap.cpp:128-136`).
- **Frustum limits**: `MAX_GSM_LODS_NUM = 16` (`CryCommon/CryRenderer/IRenderer.h:1283`),
  `MAX_SHADOWMAP_FRUSTUMS = 1024` (`RenderDll/Common/RenderPipeline.h:37`).

### 1.2 Cascaded sun shadows: cascade "splits"  **[V-CE]**

CE does **not** split the camera frustum like RAGE. Sun cascades are camera-centred
boxes that grow geometrically:

| Item | Value / code | Anchor |
|---|---|---|
| Cascade count | `e_GsmLodsNum` default 5, max 16; HQ mode forces `MAX_GSM_LODS_NUM` | `Cry3DEngine/cvars.cpp:420`, `IRenderer.h:1283`, `Cry3DEngine/3dEngine.cpp:4499-4503` |
| LOD 0 box half-extent | `e_GsmRange` default 3.0 m | `cvars.cpp:416-417`, `LightEntity.cpp:273` |
| Growth | each LOD × `e_GsmRangeStep` default 3.0 | `cvars.cpp:418-419`, `LightEntity.cpp:326` |
| Cascade box | `AABB(focus - box, focus + box)` | `LightEntity.cpp:301` |
| Focus | `camPos + (camDir with sun component removed) * boxSize` | `LightEntity.cpp:297-300` |
| Max shadow distance | `range * step^count` = 3·3⁵ = 729 m by default | `Cry3DEngine/3DEngineRender.cpp:1476` |
| Distance-from-view per LOD | derived from the camera near-screen edge (`GSM_GetLODProjectionCenter`) | `LightEntity.cpp:218-226`, `:284-287`, `:325-329` |
| Projection | perspective, `fov = 2·atan(radius/DISTANCE_TO_THE_SUN)` clamped | `LightEntity.cpp:601-604` |
| Near/far | `fDist ± maxFrustEdge`, extended by `m_fSunClipPlaneRange`, clamped to light radius | `LightEntity.cpp:642-656` |
| Texel snapping | `mathMatrixLookAtSnap`: XY snapped to `2 * texelWorldSize`, Z snap disabled | `RenderDll/Common/ShadowUtils.cpp:445-505`; cvar `r_ShadowsGridAligned` default 1, `RendererCVars.cpp:1805` |
| Cascade blend | a second camera with `fov *= e_ShadowsBlendCascadesVal` (0.75) | `LightEntity.cpp:676-688`; `cvars.cpp:341-343` |
| HQ tuning | range `min(0.15, …)`, step `min(2.8, …)` | `3DEngineRender.cpp:1431-1434` |

Two structural consequences:

- The box is **not fitted to the frustum slice**. It is a fixed-size box around the
  camera, so resolution at distance is governed purely by the geometric series, and
  the map is naturally stable (the box only moves with the camera).
- The sun projection is **perspective**, not orthographic (`LightEntity.cpp:601-604`,
  `ShadowUtils.cpp:508-567`), which redistributes depth precision toward the near
  cascade.

Cached (static) cascades are the far LODs: `m_nGsmCache` (from `r_ShadowsCache`)
determines the first cached LOD (`LightEntity.cpp:236-245`).

### 1.3 Shadow filters: PCF and PCSS variants  **[V-CE]**

The kernel is a rotated Poisson disk, evaluated either in the deferred full-screen mask
pass (`Engine/Shaders/HWScripts/CryFX/ShadowMaskGen.cfx`) or the forward path
(`ShadowCommon.cfi`).

| Piece | Implementation | Anchor |
|---|---|---|
| Poisson disk | generated once, max-min distance, sorted by radius, 2 taps packed per float4 | `ShadowUtils.cpp:666-762`, `:764-813` |
| Tap count | 4 (low) / 8 (medium) / 16 (high, very high) | `ShadowCommon.cfi:155-190` |
| Kernel radius | `r_ShadowJittering` default 3.4 × frustum width/blur, quality-scaled | `RendererCVars.cpp:1795-1799`, `D3DShadows.cpp:1465-1480`, `ShadowCommon.cfi:193-214` |
| Rotation | rotation texture `rotrandom.dds`, per-pixel noise | `ShadowCommon.cfi:93-124`, `:319-327` |
| Compare | hardware comparison sampler, bilinear PCF (`SampleCmpLevelZero`) | `ShadowCommon.cfi:216-226` |
| Loop shape | step 2 over kernel, 4 taps per iteration (`DoubleSampleRotated`) | `ShadowCommon.cfi:241-252`, `:256-310` |
| Result shaping | `shadowTest = pow(shadowTest, 2)` | `ShadowCommon.cfi:310` |
| Forward path | per-cascade containment test; first cascade filtered, later cascades single-tap | `ShadowCommon.cfi:381-450` |
| Deferred mask | reconstruct view pos from scene depth, filter, cascade fade | `ShadowMaskGen.cfx:520-575`; `DeferredShadows.cfi:26-105` |
| PCSS / contact hardening | optional 4-tap blocker search per iteration, penumbra = (receiver−avgBlocker)·scale clamped by `vAdaption` | `ShadowCommon.cfi:256-310` |
| PCSS gate | `%_RT_SAMPLE1`, only set at `eSQ_VeryHigh` ("DX10 only") | `ShadowMaskGen.cfx:546-552`; `D3DDeferredRender.cpp:590-593` |
| Screen-space sun shadows | 16-step depth ray march with growing step (×1.05); `r_ShadowsScreenSpace` default 0 | `ShadowCommon.cfi:452-496`; `RendererCVars.cpp:1751` |

So CE's "PCSS" is a PCSS-lite contact-hardening branch in the same Poisson filter, not a
separate algorithm; on D3D9-quality settings it is off.

### 1.4 Bias and normal offset  **[V-CE]**

CE's bias is a per-cascade stack, not a single constant:

Per-cascade source arrays (time-of-day presets), defaults:
`const = {1, 1, 1.9, 3, 2, 2, 2, 2}`, `slope = {4, 2, 0.24, 0.24, 0.5, 0.5, 0.5, 0.5}`
(`Cry3DEngine/EnvironmentPreset.cpp:397-398`, uploaded at `Cry3DEngine/TimeOfDay.cpp:1274-1293`).

The per-LOD computation (`Cry3DEngine/LightEntity.cpp:691-726`), with
`vlad = min(boxSize/2, 1)`:

```
constBias = arrConst[lod]  * e_ShadowsConstBias  * vlad * (far-near) / (872727.27*2)
testBias  = vlad * (far-near) * (boxSize*0.25 + 0.5) * 5e-7
slopeBias = arrSlope[lod]  * e_ShadowsSlopeBias  * vlad * (boxSize / e_GsmRange) * 0.1
```

- `e_ShadowsConstBias` / `e_ShadowsSlopeBias` default 1.0; HQ variants 0.05 / 0.25
  (`cvars.cpp:398-401`, `:394-397`).
- Clamps: `testBias ≤ 0.005`; for local lights `≥ 0.0005`
  (`LightEntity.cpp:720-725`); cached cascades clamp const bias to `0.005`
  (`:708-711`).
- Rasterizer bias during the caster pass: `DepthBias = 0`,
  `DepthBiasClamp = r_ShadowsBias * 20`, `SlopeScaledDepthBias = fDepthSlopeBias`
  (`D3DShadows.cpp:1088-1119`; PSO equivalent `ShadowMap.cpp:212-219`).
- Nearest-object frustum multiplies slope by 7 and const by 3
  (`D3DShadows.cpp:1093-1095`, `:1414-1428`).
- Receiver-side constant bias subtracted in the filter shader:
  `P0.z -= fDepthTestBias` (`DeferredShadows.cfi:11-24`; `ShadowMaskGen.cfx:386`).

**Normal offset does not exist in this CE shadow code.** Grepping the shadow sources
for normal-offset terms finds only area-light position offsets
(`ShadowUtils.cpp:419`, `D3DShadows.cpp:346`). CE relies on depth/slope bias plus the
Poisson filter instead. **[V-CE, negative result]**

### 1.5 Shadow caching  **[V-CE]**

- `r_ShadowsCache` default **0** (`RendererCVars.cpp:1737`); cache format default 1
  (`D16`; 0 = `R32F`) (`:1741`, `D3DTexture.cpp:3713`); per-cascade resolutions come
  from `r_ShadowsCacheResolutions` (`:1746`, `D3DTexture.cpp:3694-3712`).
- Cached textures are one per cascade (`CTexture::s_ptexCachedShadowMap`,
  `D3DTexture.cpp:3732-3749`); cached cascade count is derived from `r_ShadowsCache`
  and `e_GsmLodsNum` (`:3723-3728`).
- `Cry3DEngine/ShadowCache.cpp` owns the update policy:
  - full update when the camera approaches the cache border (`:21-37`),
  - incremental update otherwise, with processed-caster sets (`:116-129`),
  - texel snapping of the cached bounds (`:174-181`),
  - a down-looking "heightmap AO" variant (`:131-200`).
- Static cached depth is merged into the dynamic-distance map either by a
  `ReprojectShadowMap` full-screen copy or by a crop of the cached texture
  (`ShadowMap.cpp:541-582`, `:770-851`; sub-frustum matrix
  `ShadowUtils.cpp:633-656`).
- The pool evicts old allocations after `r_ShadowPoolMaxFrames`
  (`D3DDeferredShading.cpp:3074-3078`).

### 1.6 Stencil shadows  **[V-CE]**

There are **no stencil shadow volumes** in this renderer. Stencil is used for:

- **cascade-blend masking** in the deferred shadow mask pass: a stencil pre-pass
  marks each cascade and its blend region, then the shadow mask is drawn per region
  (`RenderDll/XRenderD3D9/D3DDeferredRender.cpp:1806-1901`), controlled by
  `r_ShadowsStencilPrePass` default 1 (`RendererCVars.cpp:1783-1785`);
- **light-volume culling** (`FX_StencilFrustumCull`, `D3DDeferredRender.cpp:1035`);
- general deferred-light stencil bookkeeping (`D3DDeferredShading.cpp:1285`,
  `:1637`).

The only "shadow volume" code is AABB shadow-volume math used for visibility-area
culling (`CryCommon/CryMath/AABBSV.h:31-48`), not rendering. Stencil shadow volumes
belong to earlier CE generations (the CE1-era FarCry tree is present) and are not part
of this renderer.

## 2. Design table

Legend: CE = CryEngine 3.8/5 tree, RAGE = GTA IV/V evidence, Ours = skygfx_plus.

| Topic | CE **[V-CE]** | RAGE **[V-RAGE]** | Ours **[V-PROJ]** | Verdict |
|---|---|---|---|---|
| Sun shadow representation | Shadow maps, perspective sun projection (`LightEntity.cpp:601-604`) | CSM, orthographic (`rage-source-shadows.md` §1.2) | Stencil volumes + projected decals (`shadowContract.cpp`) | Keep ours; shadow maps only as an additive layer |
| Cascade count | 5 default, up to 16 (`cvars.cpp:420`, `3dEngine.cpp:4499-4503`) | 4 fixed, 1..4 runtime (`rage-source-shadows.md` §1.1) | None | Adopt a small count (1, then 2) |
| Split scheme | Camera-centred geometric boxes, ×3 per LOD (`LightEntity.cpp:273-336`) | Frustum-slice splits, 90% geometric (`rage-source-shadows.md` §1.3) | N/A | **Adapt CE**: fixed boxes are far cheaper (no fitting) and stable; RAGE splits give better distant resolution |
| Cascade fitting | AABB around camera focus, no caster fitting (`LightEntity.cpp:297-301`) | Min enclosing sphere of slice + ortho viewport (`rage-source-shadows.md` §1.4) | N/A | Adopt CE's simpler box for stage A |
| Texel snapping | XY snap to 2×texel, Z snap off (`ShadowUtils.cpp:465-503`) | Snap with hysteresis against previous matrix (`rage-source-shadows.md` §1.4) | N/A | **Adopt** - cheapest shimmer fix |
| Cascade selection | Forward: containment test (`ShadowCommon.cfi:381-402`); deferred: mask pass | Rectangle containment, no blend (`rage-source-shadows.md` §1.5) | N/A | Adopt RAGE-style containment in a composite pass |
| Cascade blending | Stencil-masked blend band, 0.75 FOV | None (edge dither only) | N/A | Later; maps onto our stencil contract |
| Depth encoding | Normalized depth, far-distance divide (`ShadowCommon.cfi:126-152`) | Standard depth, ortho (V) | N/A | Standard |
| Shadow depth format | D32F / D16 / D24S8 (`ShadowMap.cpp:190-210`) | D32F (D16 at medium) | We already render `R32F` colour RT + `D24S8` DS (`depthPrepass.cpp:154-176`) | **Use R32F colour, manual compare** - avoids INTZ |
| Hardware PCF compare | Comparison sampler when `bHWPCFCompare` (`D3DShadows.cpp:266-272`) | `__tex2DPCF` returns 0 below SM4 (`rage-source-shadows.md` §1.7) | Not available in SM3.0 on R32F | Skip; manual compare only |
| Filter kernel | Rotated Poisson, 4/8/16 taps, `pow(x,2)` (`ShadowCommon.cfi:155-310`) | 16-tap Poisson + RPDB default; SOFT16 PCSS-lite (`rage-source-shadows.md` §1.7) | None | **Adopt 4-tap rotated Poisson** first |
| PCSS / contact hardening | Optional in-filter blocker search, VeryHigh/DX10 only (`ShadowMaskGen.cfx:546-552`) | SOFT16 4-tap blocker + 16-tap; AMD/NV libs on PC | None | Adapt later (2-3 d) |
| Constant bias | Per-cascade array × cvar × ratio (`LightEntity.cpp:691-712`) | HW depth bias scaled by cascade extent + RPDB (`rage-source-shadows.md` §1.6) | Static `0.06` z-offset patch (`main.cpp:5486-5517`) | **Adapt**: CE's ratio model is the reference |
| Slope bias | Per-cascade array × cvar, fed to rasterizer (`D3DShadows.cpp:1098-1111`) | `slopeBias` 3.3 / 0.82 RPDB (`rage-source-shadows.md` §1.6) | Only the `2.0 → 256.0` z-hack multiplier (`main.cpp:5507`) | **Adopt rasterizer slope bias** |
| Normal offset | Absent | Dead in V; present in IV (`rage-source-shadows.md` §1.6, `rage-shadow-model.md` §1.5) | N/A to stencil volumes | Only for a future shadow-map caster pass |
| Caching | Static cached cascades + incremental update + reprojection (`ShadowCache.cpp:10-129`, `ShadowMap.cpp:541-582`) | Static cache for local lights only (`rage-source-shadows.md` §1.8) | None | **Adopt later**; buildings are static, big win |
| Pool / atlas | 2048² packed pool for local shadows (`cvars.cpp:386-387`, `D3DDeferredShading.cpp:3004-3120`) | Vertical strip atlas (`rage-source-shadows.md` §1.2) | None | Skip pool; a single 1024² map first |
| Stencil role | Cascade-blend mask + light culling (`D3DDeferredRender.cpp:1806-1901`) | None in shadow path | Contract over game stencil passes (`shadowContract.cpp:228-286`) | **Already have the infrastructure**; reuse for blend later |
| Caster pass | All casters per frustum, dedicated render views (`Shadow_Renderer.cpp:73-155`) | All world/characters/vehicles into cascades (`rage-source-shadows.md` §1.8) | Buildings only, quarter-res (`buildingPipe.cpp:2797-2806`) | Extend coverage before shadow maps |
| Receiver pass | Separate deferred full-screen mask + forward path (`ShadowMaskGen.cfx`) | Separate full-screen `ShadowRender` pass (`rage-source-shadows.md` §1.5) | None | **Always composite, never the PBR shader** |
| Local light shadows | Pooled 2D/cubemaps, up to 1024 frustums (`ShadowMap.cpp:54-58`, `RenderPipeline.h:37`) | Paraboloid maps, SM4+ (`rage-source-shadows.md` §1.8) | None | Skip |
| Terrain | Casts into cascades with special culling (`ShadowMap.cpp:128-136`, `ShadowCache.cpp:251-282`) | Not detailed | N/A | Skip |

## 3. The SM3.0 / D3D9-feasible subset

Constraints (from `docs/plans/dx9-sm30-limits.md` and this project): ps_3_0 = 512
guaranteed instruction slots, 224 ps constants, 16 samplers, 32 temps, `texldl` = 2
slots for 2D, no dynamic `c#` indexing, no gradient ops inside varying flow control, no
integer bit ops, no texture arrays, no compute/geometry shaders, no MSAA depth resolve.
Our PBR shaders are already 1110-1247 slots, so nothing new goes there.

What CE does that fits:

- **Rotated Poisson PCF, manual compare, in a dedicated pass** - 4 taps (8 at most) with
  a small noise texture, `texldl` on an `R32F` map. The CE kernel is directly portable
  (`ShadowCommon.cfi:193-327`).
- **`pow(shadow,2)` shaping** - one instruction, sharpens 4-tap PCF.
- **Per-cascade constant blocks (A/B scale/offset)** - 4 float4s per cascade, unrolled
  compares; no dynamic indexing needed.
- **Texel snapping** - CPU-side matrix math, free (`ShadowUtils.cpp:465-503`).
- **Hardware slope-scaled depth bias in the caster pass** - `D3DRS_SLOPESCALEDEPTHBIAS`
  and `D3DRS_DEPTHBIAS` are D3D9 rasterizer states (`D3DShadows.cpp:1098-1111`).
- **Per-cascade const/slope bias ratio model** - CPU arithmetic into existing constants
  (`LightEntity.cpp:691-726`).
- **Static shadow-map caching with incremental updates** - pure CPU bookkeeping plus
  "clear or not" decisions; no GPU feature needed (`ShadowCache.cpp:10-129`).
- **Separate full-screen shadow mask composite** - one full-screen quad, `R32F`/`A8R8G8B8`
  target, reads the prepass depth; this is exactly the CE/RAGE architecture and it
  keeps cost out of the PBR shaders.
- **Stencil-masked cascade blend** - our extended stencil block already captures the
  stencil state (`statecontract.h:66-91`), so a CE-style blend band is expressible.

What does not fit:

- **Hardware PCF comparison** on our `R32F` map (`SampleCmpLevelZero` is SM4+/D3D11
  syntax; D3D9 hardware compare exists only on depth-stencil/INTZ formats, and the INTZ
  hook was removed by decision - `depthhook.h:1-51`). Manual compare only.
- **D32F/D16 depth textures** as shadow maps - same INTZ/DF issue; use the proven
  `R32F` colour target + `D24S8` depth (`depthPrepass.cpp:154-176`).
- **16-tap PCSS at full res** - 16 depth fetches + blocker search would blow the
  composite budget at 1080p on old hardware; quarter/half-res composite only.
- **Pool packing / viewport arrays / texture arrays / MGPU** - D3D9 has one viewport per
  pass and no arrays.
- **RSM, tessellated shadow passes, per-object shadow maps, omni cube shadows** - all
  D3D11-class features in this CE tree.
- **Compute-based shadow blur** (`cascadeshadows_processing.fx` in RAGE is ps_4_1+;
  `ShadowBlur.cfx` in CE5 is SM4+) - do the blur in ps_3_0 or skip.

## 4. Ranked implementation plan

Effort = one familiar developer-day including in-game verification, same unit as the
RAGE reports.

### Stage 0 - cheap wins on what already exists (2-3 d)

| # | Item | CE anchor | Why | Effort |
|---|---|---|---|---|
| 1 | **Enable and stabilise the shadow state contract** | CE isolates each shadow pass and restores state around it (`ShadowMap.cpp:853-903`, `D3DShadows.cpp:1088-1180`) | Already written, default off (`main.cpp:4282-4284`); the intro-shadow analysis blames state leaks for the black slabs | 1-2 d |
| 2 | **Runtime bias model for the stencil path** | CE per-cascade bias ratio (`LightEntity.cpp:691-726`) + rasterizer slope bias (`D3DShadows.cpp:1098-1111`) | Replaces the static `0.06 → 0` patch (`main.cpp:5486-5517`) with live `D3DRS_DEPTHBIAS` / `D3DRS_SLOPESCALEDEPTHBIAS` around the hooked stencil pass (`shadowContract.cpp:228-286`) | 0.5-1 d |

### Stage 1 - a real depth source (7-11 d)

| # | Item | CE anchor | Why | Effort |
|---|---|---|---|---|
| 3 | **Extend the quarter-res depth prepass to all opaque pipes** | CE renders every caster into its shadow views (`Shadow_Renderer.cpp:104-155`); RAGE receivers need full G-buffer depth | Currently buildings only (`buildingPipe.cpp:2797-2806`); peds/vehicles/non-PBR buildings are holes | 3-5 d |
| 4 | **Screen-space contact shadows from the prepass depth** | `CalculateDetailSSShadow` 16-step ray march (`ShadowCommon.cfi:452-496`), `r_ShadowsScreenSpace` (`RendererCVars.cpp:1751`) | Only soft-shadow technique that works with today's depth; attacks missing ground shadows | 4-6 d |

### Stage 2 - a real sun shadow map (19-27 d)

| # | Item | CE anchor | Why | Effort |
|---|---|---|---|---|
| 5 | **Single-cascade sun shadow map for buildings** | Whole structure: fixed box (`LightEntity.cpp:273-301`), snap (`ShadowUtils.cpp:445-505`), hw slope bias (`D3DShadows.cpp:1098-1111`), 4-tap Poisson (`ShadowCommon.cfi:193-327`) | Smallest real shadow-map step; prepass proves the R32F caster pattern; composite pass keeps PBR shader untouched | 7-10 d |
| 6 | **Static shadow cache for the building cascade** | `ShadowCache.cpp:10-129`, cached textures `D3DTexture.cpp:3694-3728`, reprojection `ShadowMap.cpp:770-851` | Buildings are static; turns the per-frame caster cost into an amortised one | 3-4 d (after 5) |
| 7 | **Second cascade + stencil blend band** | Cascade growth (`LightEntity.cpp:326`), blend camera (`:676-688`), stencil mask (`D3DDeferredRender.cpp:1806-1901`) | Doubles usable shadow distance; blend hides the seam using our existing stencil contract | 3-4 d |
| 8 | **PCSS-lite contact hardening in the composite** | Blocker search + penumbra clamp (`ShadowCommon.cfi:256-310`) | Softens contact edges where 4-tap PCF is blocky; only at half/quarter res | 2-3 d |
| 9 | **Full 4-cascade composite** | CE can use up to 16 LODs (`3dEngine.cpp:4499-4503`) | Only after casters exist; diminishing returns before that | 4-6 d |

Sequence logic: 1+2 are independent of everything else and validate the contract;
3 unlocks 4 and 5 (the receiver depth and the caster draw hook); 6 is only meaningful
after 5; 7-9 are quality steps.

**Total**: ~28-41 d for the full ladder, ~9-14 d for stages 0+1, which is where most of
the visible payoff is.

### What would change the estimates

- Hooking vehicles/peds into the caster pass: +3-5 d (each pipe needs its own state
  contract and gate) and it is the main quality unlock for any shadow map.
- If the shadow composite must be split ambient/direct to avoid darkening sunlight:
  +1 d.
- If `R32F` linear filtering is unavailable on the target device, PCF taps must be
  point-sampled (4× more taps for the same quality): +1 d.

## 5. What not to do here

- **Port the CE pool/atlas or local-light cube shadows** - D3D9, 1024-frustum machinery
  for a problem we do not have yet.
- **Port hardware PCF compare** - blocked by the removed INTZ path and SM3.0.
- **Put cascade selection/PCF into the PBR shaders** - the CE receiver is a separate
  mask pass (`ShadowMaskGen.cfx`), and our PBR shaders are already over the guaranteed
  slot budget.
- **Port CE's HQ mode (16 cascades, 0.15 m LOD0)** - it exists for D3D11-class hardware.
- **Stencil shadow volumes from CE** - they are not in this CE tree at all; ours is the
  only implementation in the comparison.

## 6. Open questions

1. Does the game's stencil pass (`0x7113B0`) tolerate a rasterizer depth-bias change
   around it without changing shadow volume shape? Needs an in-game A/B; CE's bias is
   caster-side, ours would be volume-side. **[U]**
2. Can the prepass be extended to vehicles without breaking their PBR constant
   contract (`pipeUploadPBR` c22/c23)? Each pipe must save/restore exactly. **[U]**
3. What is the cheapest R32F shadow map size that is useful at GTA SA draw distances -
   1024² or 2048²? Depends on the cascade box size we pick (CE's 3 m LOD0 is far too
   small for us; RAGE's 256 m far split is far too large for one map). **[U]**
4. Do we want the shadow mask at full res or quarter res? CE uses native res; our only
   depth is quarter res, so the composite is naturally quarter res unless we upscale
   depth. **[U]**

## Atom cross-reference (AT9)

Atom source: O3DE 26.10 (`C:/O3DE/26.10/Gems/Atom`). Atom's CSM has the same shape as the CE subset in §3: depth-only cascade pass, separate full-screen mask composite, per-cascade constant blocks, PCF 4/9/16 or ESM, optional cascade blend (`DirectionalLightShadowCalculator.azsli:74-96`, `FullscreenShadow.azsl`). It lacks CE's stencil shadows, shadow caching, PCSS contact hardening and rotated Poisson, and is a D3D12/Vulkan-class renderer, so nothing about hardware-compare PCF maps to D3D9.

Verdict: **equal to CE on the portable core, worse on caching and PCSS.** Port: Atom adds two concrete confirmations - the mask-composite architecture and ESM as a cheap alternative filter on an `R32F` target. Both are already inside the Stage 0-2 plan; no re-rank.
