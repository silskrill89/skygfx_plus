# veg-C5 - CryENGINE 5 vegetation LOD, culling, batching and fading

Read-only trace of CE's vegetation LOD/instancing in `E:/SDKs/CRYENGINE-5`
(CE 5.x). The renderer in this SDK is DX11/DX12 only - the `XRenderD3D9`
directory is legacy-named, and the sprite code inside it
(`D3DSprites.cpp`) is the old D3D9-era FX pipeline, which is exactly why it is
useful to us.

Sources read: `Code/CryEngine/Cry3DEngine/{Vegetation.cpp/.h, ObjectsTree.cpp,
ObjectsTree_Jobs.cpp, ObjMan.cpp/.h, ObjManFar.cpp, StatObj.h,
StatObj_Jobs.cpp, StatObjPhys.cpp, StatObjLoad.cpp, StatObjConstr.cpp,
3DEngine_Jobs.cpp, 3DEngineRender.cpp, cvars.cpp, terrain_node.cpp}`;
`Code/CryEngine/CryCommon/{Cry3DEngine/I3DEngine.h, Cry3DEngine/IStatObj.h,
CryEntitySystem/IEntityRenderState.h, CryRenderer/RenderObject.h,
CryRenderer/IRenderer.h}`; `Code/CryEngine/RenderDll/...`
(`XRenderD3D9/CompiledRenderObject.cpp`, `XRenderD3D9/D3DSprites.cpp`,
`Common/Include_HLSL_CPP_Shared.h`); `Engine/Shaders/HWScripts/CryFX/
{ModificatorVT.cfi, CommonZPass.cfi, FarTreeSprites.cfx, Vegetation.cfx}`.

---

## 0. Naming: where "VegInstancing" actually lives

There is no module named `VegInstancing` or `IFoliage` implementation in this
SDK. The pieces that do the job are:

| Concept | CE 5 reality |
|---|---|
| vegetation instance | `class CVegetation : public IVegetation, public Cry3DEngineBase` (`Vegetation.h:18-172`); `IVegetation` is only `GetScale()` (`IEntityRenderState.h:504-507`) |
| "IFoliage" | interface of the *bendable-foliage skeleton*, implemented by `CStatObjFoliage` (`I3DEngine.h:1052-1067`, `StatObj.h:69-150`) - not the instance class |
| instancing | `COctreeNode::UpdateStaticInstancing` (`ObjectsTree.cpp:498-629`) implemented with per-instance constant buffers indexed by `SV_InstanceID` |
| sprite LOD batching | `SVegetationSpriteInfo` + `CD3D9Renderer::{GenerateObjSprites, DrawObjSprites}` + `FarTreeSprites.cfx` |

The instance object is deliberately tiny (8-bit quantised position/scale/angle,
`VEGETATION_CONV_FACTOR 64`): "average outdoor level has about 200.000 objects
of this class allocated - so keep it small" (`Vegetation.h:8`, `:17-41`). Every
instance indexes a shared `StatInstGroup` (mesh, material, sprite/lighting,
bending, LOD ratios) held in a global table (`ObjMan.h:55-82`, `:233`;
`Vegetation.h:87-110`).

---

## 1. Culling

### 1.1 Octree node level

Vegetation lives in a per-octree-node list `m_arrObjects[eRNListType_Vegetation]`
(`ObjectsTree_Jobs.cpp:182-194`). Node recursion culls before touching the list
(`COctreeNode::Render_Object_Nodes`, `ObjectsTree.cpp:206-275`):

- occlusion query first: `m_nOccludedFrameId` early-out (`:212-213`), then
  `IsBoxOccluded(...)` on the node box (`:227-234`);
- frustum: `rCam.IsAABBVisible_EH(m_objectsBox, &bNodeCompletelyInFrustum)`
  (`:215-216`; the EH variant reports "completely inside" so children can skip
  the test);
- node distance vs `m_fObjectsMaxViewDist` (`:220-223`);
- only then `CompileObjects()` (`:238-239`), `CheckUpdateStaticInstancing()`
  (`:241`) and, if `e_VegetationSpritesBatching`, the throttled sprite update
  `CheckManageVegetationSprites(fNodeDistance, (int)(fNodeDistance * 0.2f), ...)`
  (`:257-258`; function at `:67`).

### 1.2 Per-instance level

`COctreeNode::RenderVegetations` (`ObjectsTree_Jobs.cpp:218-296`):

- `ERF_HIDDEN` skip (`:241-242`);
- `if (pObj->m_dwRndFlags & ERF_STATIC_INSTANCING) break;` (`:244-245`) - the
  update pass moves secondary instances to the tail of the list, so one
  `break` skips the whole group (see 3.2);
- bbox: `m_pInstancingInfo->m_aabbBox` for a group, else the quantised
  `m_boxExtends` (`:256-259`, `Vegetation.h:145-171`);
- frustum: `bNodeCompletelyInFrustum || passInfo.GetCamera().IsAABBVisible_FM(objBox)`
  (`:261`);
- distance: `Distance::Point_AABBSq(vCamPos, objBox) * zoom^2 < m_fWSMaxViewDist^2`
  (`:263-265`);
- per-object occlusion only when the node is big enough:
  `m_vNodeAxisRadius.len2() > e_CoverageBufferCullIndividualBrushesMaxNodeSize^2`
  (`:227`), then `CheckOcclusion_TestAABB(objBox, fEntDistance)` (`:291`);
- finally `CObjManager::RenderVegetation(...)` (`:289-292`).

Max view distance of an instance (`ObjectsTree_Jobs.cpp:1472-1485`):

```
max(e_ViewDistMin,
    group.fVegRadius * GetScale() * e_ViewDistRatioVegetation * GetViewDistRatioNormilized())
```

`e_ViewDistRatioVegetation` defaults to `30` (`cvars.cpp:817`); the detail spec
uses `e_ViewDistRatioDetail` instead (`:1478-1479`);
`GetViewDistRatioNormilized()` is `m_ucViewDistRatio*0.01` (`IEntityRenderState.h:399-404`),
and `m_ucViewDistRatio` is set from the group's `fMaxViewDistRatio`
(`3DEngine_Jobs.cpp:654`). Terrain-side placement uses the same formula
(`terrain_node.cpp:793`).

### 1.3 Instancing groups

A static-instancing group is culled **once for the whole group**: the union AABB
(`pInsts->m_aabbBox`, `ObjectsTree.cpp:585`, `:618`) replaces the per-instance
bbox (`Vegetation.h:147-151`), so one frustum/distance/occlusion test covers up
to hundreds of instances. Streaming priority also uses the group bbox centre
(`ObjectsTree.cpp:1929-1934`). The price: all instances share the master's
distance, LOD and visibility decision.

### 1.4 Sprites and spines

- Sprite quads are culled again per sprite by sphere: `rCamera.IsSphereVisible_F(vi.sp)`
  (`D3DSprites.cpp:728`), after the owning node already passed 1.1.
- Physical spines are distance-gated per tree: `e_CullVegActivation` (default
  `200`, `cvars.cpp:865`) with a 6-8 s hysteresis and an "awake trunk" exemption
  (`StatObjPhys.cpp:3959-3974`); beyond it the rope simulation is disabled
  (`:3975-3984`).

---

## 2. LOD

### 2.1 The StatObj LOD chain

`CStatObj` owns a LOD array and the counters that bound it
(`StatObj.h:307-312`, `MAX_STATOBJ_LODS_NUM = 6` in
`CryCommon/Cry3DEngine/CGF/CryHeaders.h:18`):

| field | meaning |
|---|---|
| `m_pLODs` | array of LOD `CStatObj`s |
| `m_pLod0` | pointer to LOD0 from any LOD |
| `m_nMinUsableLod0` / `m_nMaxUsableLod0` | usable range when this LOD is the base |
| `m_nMaxUsableLod` | highest LOD that may be drawn |
| `m_nLoadedLodsNum` | streaming state |

Selection is clamped and stream-safe (`StatObj_Jobs.cpp:430-434`, `:437-467`,
`StatObj.h:536-539`, `:645-652`): `GetMinUsableLod()` = max(LOD0 min, `e_LodMin`);
`FindNearesLoadedLOD()` walks up to the first LOD whose render mesh is loaded.
`RenderSubObjectInternal` then clamps again and walks further up until a
renderable LOD is found (`StatObj_Jobs.cpp:229`, `:237-268`).

### 2.2 Per-instance LOD selection

`CVegetation::ComputeLod` (`Vegetation.cpp:141-257`) + `CObjManager::GetObjectLOD`
(`ObjectsTree_Jobs.cpp:1233-1264`):

1. distance is `sqrt(Point_AABBSq(cam, bbox)) * zoom` (`Vegetation.cpp:155`,
   `:302`), i.e. distance to the bbox, not to the pivot;
2. `e_LodFaceArea` (default 1, `cvars.cpp:764`) selects the face-area path:
   `CVegetation::GetLodDistances` fills `distances[i] = lodDistance*(i+1)/(lodRatioNorm*targetSize)`
   (`Vegetation.cpp:945-970`), where `lodDistance = GetLodDistance() =
   sqrt(geometric mean face area)` (`StatObj.h:652`; computed at
   `StatObjLoad.cpp:1183-1185` from `SMeshLodInfo::fGeometricMean`,
   `I3DEngine.h:212-252`) and `targetSize = e_LodFaceAreaTargetSize` (0.005,
   `cvars.cpp:805`; frame info `3dEngine.cpp:551-557`);
3. otherwise the classic radius formula
   `d * lodRatio^2 / (e_LodRatio * min(radius, e_LodCompMaxSize))`
   (`ObjectsTree_Jobs.cpp:1256-1261`, `e_LodRatio` 6 at `cvars.cpp:803`);
4. clamp to `[minUsableLod, maxUsableLod]`, then `FindNearesLoadedLOD` for
   non-compound objects (`Vegetation.cpp:159-163`);
5. `e_LodMax` / `e_Lods` / `e_LodMin` cap the whole thing
   (`cvars.cpp:829`, `:760-764`).

`OnRenderNodeBecomeVisible` recomputes the wanted LOD once when the node becomes
visible and initialises the dissolve state (`Vegetation.cpp:761-790`).
`StatObj::RenderSubObject` uses `lodValue.LodA()` for the main draw.

### 2.3 LOD dissolve (cross-fade between two LODs)

`CLodValue` carries **two** LODs and one dissolve ref:
`CLodValue(nLodA, nDissolveRef, nLodB)` with `DissolveRefB() = 255-ref`
(`IRenderer.h:2748-2783`). `ComputeLod` fills it from
`SLodDistDissolveTransitionState` via `CObjManager::GetLodDistDissolveRef`
(`Vegetation.cpp:185-209`; band `e_DissolveDistband`). Rendering duplicates the
render object and draws both LODs:
`StatObj_Jobs.cpp:95-126` (compound) and `:169-174` (simple), toggling
`FOB_DISSOLVE` / `FOB_DISSOLVE_OUT` and `m_DissolveRef`.
Pixel shaders read it as an alpha-test threshold ("noise dissolve"):

- `CommonZPass.cfi:85-118` - `Get_SPI_AlphaTest()` -> `OUT.baseTC.wz`, normal w
  carries the dissolve-out sign;
- `Vegetation.cfx:807-818` - final `clip(alpha - alphaRef)`.

A second dissolve runs at max view distance: the last 10 % of
`m_fWSMaxViewDist` (clamped by `e_DissolveDistMin/Max`) fades the object out
instead of popping (`Vegetation.cpp:236-253`, cvars `cvars.cpp:664-672`).

Important: in this SDK `e_Dissolve` is forced to `0` -
"not supported in new graphics pipeline" (`cvars.cpp:756-759`) - so the code is
kept but the feature is off by default. The D3D9-era mechanisms below it are
still intact.

### 2.4 Sprite LOD (a pseudo-LOD of -1)

Far trees can be replaced by pre-rendered billboards. LOD `-1` is the sprite:

| mechanism | anchor |
|---|---|
| switch distance `18 * fVegRadius * fSize * spriteRatio * e_VegetationSpritesDistanceRatio * max(1, screenRes/1024)`, floor `e_VegetationSpritesMinDistance` | `ObjMan.cpp:1021-1031`, `Vegetation.cpp:461-466` |
| per-instance sprite record (`Sphere`, H/V scale, terrain tex, per-slot light info, `ucAlphaTestRef`, `ucDissolveOut`, `ucShow3DModel`) | `IEntityRenderState.h:515-536` |
| 12 fixed yaw slots (`FAR_TEX_COUNT 12`, 30 deg) with per-slot sun lighting | `IEntityRenderState.h:538-540`, `:543-559`; `Vegetation.cpp:852-867` |
| 3D model <-> sprite transition driven by the same dissolve state | `Vegetation.cpp:165-233`; `ObjectsTree.cpp:124-198` |
| sprite dropped when dissolve finished or beyond `1.1 * MVD` | `ObjectsTree.cpp:156-166` |
| per-node update throttled to `0.2 * nodeDistance` frames | `ObjectsTree.cpp:257-258`, `:1859-1860` |

`e_VegetationSprites` defaults to `0` and is marked deprecated
(`cvars.cpp:304`); the batching cvar `e_VegetationSpritesBatching` defaults to 1
(`:310`). So the sprite path is legacy but complete.

---

## 3. Batching

### 3.1 Sprite batching (`FarTreeSprites`)

1. `RenderVegetations` pushes accepted sprite records into a per-thread,
   per-recursion-level container (`ObjectsTree_Jobs.cpp:229-230`, `:267-286`;
   also `Vegetation.cpp:404-408`).
2. `CObjManager::RenderFarObjects` merges all thread lists into one
   `PodArray<SVegetationSpriteInfo>` and submits a single `CREFarTreeSprites`
   render element (`ObjManFar.cpp:20-63`).
3. `CD3D9Renderer::DrawObjSprites` (`D3DSprites.cpp:1012-1290`) walks the list,
   emits 4 vertices / 6 indices per sprite into one dynamic VB/IB, and flushes
   only when the atlas texture or terrain-sector texture changes
   (`:1141-1154`, `:1216-1224`, flush `ObjSpritesFlush :950-1008`).
   Atlas UVs are stored as 8-bit texcoords (`:895-902`) and expanded back
   through `sfTableTCFloat` when the quads are built (`:1242-1245`).
4. The atlas (`SVegetationSpriteLightInfo::m_pDynTexture`) is generated on
   demand: `GenerateObjSprites` (`:640-948`) builds `SSpriteInfo` (sphere
   cull, screen-space H/V extents, `:714-746`), throttles lighting updates
   (`:750-758`), creates/updates a dynamic texture per slot (`:802-841`) and
   calls `MakeSprites` (`:307-...`), which renders the StatObj into the atlas
   with a per-sprite perspective camera (`:449-461`) at 2x supersampling
   (`:330-334`).
5. Draw: `FarTreeSprites.cfx` - `SpriteVS_Z` (`:75-93`) writes alpha-test ref and
   dissolve factor into the interpolators, `SpritePS_Z` (`:354-382`) does the
   dithered clip, `SpritePS` (`:220-278`) shades with sun contribution and
   optional terrain colour blend, techniques at `:419-449`.

### 3.2 Static instancing (`e_StaticInstancing`)

`COctreeNode::UpdateStaticInstancing` (`ObjectsTree.cpp:498-629`), run lazily
from `CheckUpdateStaticInstancing()` (`:2529-2542`) when the node is compiled
(`:345-347`, `:241`):

- walks the vegetation list, clears old groups (`:514-530`);
- groups by `(IStatObj*, IMaterial*)` (`:532-568`);
- groups with `> e_StaticInstancingMinInstNum` (default 32,
  `cvars.cpp:960`) get one `PodArrayAABB<SInstanceData>` stored on the
  **first** instance (`:578-587`);
- every other instance is flagged `ERF_STATIC_INSTANCING` (bit 20,
  `IEntityRenderState.h:114`), unlinked and re-linked at the tail
  (`:593-599`) and removed from the shadow-caster list (`:601-608`);
- per-instance data: matrix, `m_vBendInfo = (radiusVert, 0, 0, 0.1*fBending)`,
  `m_vDissolveInfo = 0` (`:611-619`); the union AABB is accumulated (`:618`).

At render time the group's permanent render object gets a copy of the instance
array (`Vegetation.cpp:276-287`, under `m_updateStaticInstancingLock`).
`CRenderObject::SInstanceData` is `{ Matrix34 m_MatInst; Vec4 m_vBendInfo;
Vec4 m_vDissolveInfo; }` (`RenderObject.h:218-223`, array at `:280-281`).

Upload and draw (`CompiledRenderObject.cpp`):

- `CompileInstancingData` splits the array into constant buffers of at most
  **800 instances** ("4096 Vec4 entries max in DX11", `:234-269`, `:250`);
- the instancing flag is `HWSR_ENVIRONMENT_CUBEMAP` - a naming quirk
  (`:416-419`);
- draws become `DrawIndexed(numIndices, instanceCount, ...)` per CB chunk
  (`:543-552`).

Shader side (`ModificatorVT.cfi`):

- `cbuffer CBStaticPerInst : register(b12) { float3x4 SPIObjWorldMat;
  float4 SPIBendInfo; float4 SPIAlphaTest; } SPIData[800];` (`:14-20`);
- `uint InstIndex : SV_InstanceID;` in the vertex input (`:214`);
- `nInstance = IN.nInstance` (`:497`) and `GetInstanceMatrix(nInstance)`
  (`:1356-1371`, `:1375-1391`);
- `Get_SPI_BendInfo` (`:122-131`) and `Get_SPI_AlphaTest` (`:143-146`) index the
  same array.

Trade-offs of this design, all visible in the code:

- one draw call per 800 instances instead of one per instance;
- one LOD, one cull test and one view distance for the whole group;
- per-instance dissolve is zeroed (`ObjectsTree.cpp:615`), so instances do not
  fade individually;
- it needs `SV_InstanceID` + a large constant buffer, i.e. D3D11+.

`e_StaticInstancing` defaults to `0` in this SDK (`cvars.cpp:955-958`), with
debug modes 2/3/4 to show instanced/non-instanced objects
(`ObjectsTree_Jobs.cpp:247-254`, `Vegetation.cpp:268-269`).

### 3.3 Permanent render objects

Independently of instancing, each visible node caches one `CRenderObject` per
LOD and per pass (general/shadow) across frames
(`CObjManager::AddOrCreatePersistentRenderObject`, `ObjMan.cpp:1201-1294`;
`e_PermanentRenderObjects` defaults to 1, `cvars.cpp:82`). This is the CE
equivalent of "don't rebuild render state every frame" and is what makes the
instance array copy in `Vegetation.cpp:276-287` cheap.

---

## 4. Spines / IFoliage (bendable foliage)

This is the touch-reactive part of trees, separate from wind bending.

- `SSpine` (`StatObj.h:52-67`): one chain of `pVtx` (rest), `pVtxCur`
  (current), `pSegDim`, `nVtx`, `len`, `navg`, material id and parent
  spine/segment for branching.
- `CStatObj` owns `m_pSpines/m_nSpines` (`StatObj.h:384-385`) filled from the
  CGF foliage info at load (`StatObjPhys.cpp:2948-3091`); cloning/copying is at
  `:2460-2510`.
- `CStatObjFoliage` (`StatObj.h:69-150`) creates one physical rope per spine
  when a tree is rendered (`CVegetation::PhysicalizeFoliage`,
  `Vegetation.cpp:613-638`; `CStatObj::PhysicalizeFoliage`,
  `IStatObj.h:322`) and computes a skinning palette every frame from the rope
  points (`StatObjPhys.cpp:3706-3786`), exposed as `IFoliage::GetSkinningData`
  (`:3787`). `CVegetation::Render` attaches it to the render object as
  `FOB_SKINNED` (`Vegetation.cpp:383-393`).
- Simulation is updated in `CStatObjFoliage::Update` (`StatObjPhys.cpp:3895`),
  with collision-driven branch breaking (`:3918-3945`) and the distance gate
  described in 1.4.
- Wind additionally bends the geometry in the vertex shader; that part is the
  C4 lane (`DecodeBending`, `ModificatorVT.cfi:94-120`).

The cost model is "physics only near the camera": ropes are disabled beyond
`e_CullVegActivation` and re-enabled with hysteresis.

---

## 5. Portability to D3D9 / SM3.0

Our target is the RenderWare D3D9 path with `vs_3.0`/`ps_3.0`: 256/224 float4
constants, 16 PS samplers, no constant buffers, no `SV_InstanceID`, no
structured buffers, no compute; instancing exists in D3D9 only via
`SetStreamSourceFreq` on a per-instance vertex stream, which the RW atomic draw
path does not expose.

| CE mechanism | Verdict | Why |
|---|---|---|
| Octree node cull + per-object AABB/distance test (`ObjectsTree.cpp:206-275`, `ObjectsTree_Jobs.cpp:218-296`) | **ADAPT (concept)** | CPU logic, but we do not own the world object list; RW already culls sectors/atomics. Only the per-atomic bbox + view-distance math is reusable |
| Per-object software occlusion (`CheckOcclusion_TestAABB`) | **SKIP** | Needs CE's coverage-buffer culler; SA has its own occlusion |
| Face-area LOD distance chain (`Vegetation.cpp:945-970`, `ObjectsTree_Jobs.cpp:1233-1264`) | **PORT** | Pure CPU math (geometric mean, clamps, nearest loaded LOD); no renderer dependency |
| Dual-LOD dissolve (`IRenderer.h:2748-2783`, `StatObj_Jobs.cpp:95-126`, `CommonZPass.cfi:85-118`) | **PORT** | Alpha-test noise `clip()` + one noise sampler is fully SM3.0; two draws per object, both RenderWare LOD atomics must be reachable |
| Far-tree sprite LOD + atlas batching (`D3DSprites.cpp:640-1290`, `FarTreeSprites.cfx`) | **ADAPT** | The shader is D3D9-era SM2/3 code (`tex2D`, `clip`, VPOS); the hard part is the atlas generator (RTT, dynamic textures, per-angle lighting) and the 12-slot lighting cache |
| Static instancing via 800-entry CB + `SV_InstanceID` (`ObjectsTree.cpp:498-629`, `CompiledRenderObject.cpp:234-269`, `ModificatorVT.cfi:14-20`) | **SKIP** | vs_3.0 has 256 constants total (800 instances need ~4000 float4) and no `SV_InstanceID`; D3D9 stream-frequency instancing would be a different implementation |
| Per-instance bend/alpha from the instance CB (`ModificatorVT.cfi:122-146`) | **SKIP** | Same constant-buffer limit; bend/alpha could only come from an instanced vertex stream |
| Bendable foliage spines + skinning (`StatObj.h:52-67`, `StatObjPhys.cpp:3706-3786`, `:3895`) | **SKIP (full) / ADAPT (visual)** | Needs rope physics, a joint palette and per-vertex bone weights that SA tree meshes do not have; approximate with VS bending instead |
| Wind bending decode (`ModificatorVT.cfi:94-120`) | already C4 | ALU-only part is portable; the wind-grid VS fetch is not (C4) |
| Permanent render object cache (`ObjMan.cpp:1201-1294`) | **ADAPT** | Concept is trivial to keep; our callbacks already cache per-atomic state |
| Terrain-colour blend + distance (`Vegetation.cpp:318-381`, `Vegetation.cfx:489-498`) | **PORT** | One extra sampler + distance blend, already partially analysed in C1 |

Net: CE's *modern* default path (instancing, no dissolve, no sprites, DX11+)
is the least portable part. The *legacy* D3D9-era paths (sprite LOD, dissolve,
LOD distance chain, atlas batching) are the most portable - they were built for
the kind of hardware we target.

---

## 6. Ours (skygfx_plus) in one line

Grass is a CPU per-plant loop through `RpAtomicRender` with near/far squared-distance
culling and alpha fade (`src/render/PC_GrassRenderer.cpp:273-460`); `grassInstancing`
is state-churn reduction only, explicitly "not a different draw method - the
SM2-level pipeline has no D3D9 instancing" (`src/render/GrassSystem.h:17-39`).
Trees get CPU lean/tilt and alpha-profile lighting (`src/render/treeWind.{h,cpp}`,
`src/render/motion_fx.cpp`). There is no LOD chain, no billboard/impostor LOD, no
sprite atlas, no dissolve cross-fade and no branch-level touch reaction.

---

## 7. Candidate matrix rows

The RAGE column is reference-level from `docs/reports/rage-vegetation-terrain.md`
(GTA V shader source), not re-read in this lane; GTA SA itself is RenderWare.
Verdict vocabulary follows `rage-parity-matrix.md`; effort S/M/L/XL.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| VL-01 | LOD chain + distance selection | Grass LOD0/1/2 with VS distance fades and LOD2 billboard; trees LOD/imposter (`grass.fx:647-1006` per rage-vegetation-terrain.md) | Face-area geometric-mean distances per instance, clamped to usable/loaded LODs (`ObjectsTree_Jobs.cpp:1233-1264`, `Vegetation.cpp:945-970`, `StatObj_Jobs.cpp:229-267`) | No LOD chain: one model per plant, near/far distance cull + fade (`PC_GrassRenderer.cpp:299-460`) | **PORT** | M |
| VL-02 | Dual-LOD dissolve cross-fade | Alpha-clip fade + randomised dither on trees (`trees.fx:21` per rage-vegetation-terrain.md) | `CLodValue(LodA, dissolveRef, LodB)` + `FOB_DISSOLVE` + noise alpha test (`IRenderer.h:2748-2783`, `StatObj_Jobs.cpp:95-126`, `CommonZPass.cfi:85-118`) | None (hard switch between atomics) | **PORT** | M |
| VL-03 | Far billboard/sprite LOD with atlas batching | Tree LOD2 billboard/imposter, no sprite atlas (rage-vegetation-terrain.md 1.5) | 12-angle pre-lit atlas, throttled per-node updates, batched quads, alpha-ref dissolve (`IEntityRenderState.h:515-540`, `ObjectsTree.cpp:67-204`, `D3DSprites.cpp:640-1290`, `FarTreeSprites.cfx`) | None | **ADAPT** | L |
| VL-04 | Static vegetation instancing | GPU instancing + compute cull/LOD/indirect for grass; instanced trees (`BatchCS.fxh:77-138`, `:226-240` per report) | Group by (StatObj, material), min 32, one RO with 800 instance matrices in b12 indexed by `SV_InstanceID` (`ObjectsTree.cpp:498-629`, `CompiledRenderObject.cpp:234-269`, `ModificatorVT.cfi:14-20`) | `grassInstancing` = state-churn reduction only, one `RpAtomicRender` per plant (`GrassSystem.h:17-39`) | **SKIP** | XL |
| VL-05 | Bendable foliage spines (touch reaction) | Branch bend + tree collision (`trees_common.fxh`, `TreesApplyCollisionInternal` `:1273-1343` per report) | `SSpine` chains + physical ropes + runtime skinning palette, distance-gated at 200 m (`StatObj.h:52-67`, `StatObjPhys.cpp:3706-3786`, `:3895-3984`) | CPU tree lean only; no branch-level reaction (`treeWind.cpp`, `motion_fx.cpp`) | **SKIP** | XL |

---

## 8. Takeaways

- The cheap, high-value imports are VL-01 and VL-02: both are CPU/PS-side, need
  no new hardware feature, and fit our SM3.0 forward pipeline. They also compose:
  a LOD chain without dissolve looks worse than one with it.
- VL-03 (sprites) is a self-contained D3D9-era subsystem and the most "native"
  to our target, but it is a large build: atlas RTT, per-angle lighting cache,
  per-thread batching. It is the only CE mechanism here that literally ran on
  D3D9 hardware.
- VL-04 is where CE's architecture diverges hardest from ours: the whole design
  assumes DX11 constant buffers and `SV_InstanceID`. In D3D9 the only real
  instancing route is a per-instance vertex stream fed by `SetStreamSourceFreq`,
  which means bypassing `RpAtomicRender` - the same wall documented in
  `GrassSystem.h`. Treat it as a separate renderer project, not a port.
- VL-05 is physics, not graphics: full parity needs rope simulation, joint
  palettes and per-vertex bone weights SA tree meshes do not have. A VS bending
  approximation (C4 lane) gets most of the look for a fraction of the cost.
- CE5 itself has moved away from dissolve and sprites (`e_Dissolve` forced 0 at
  `cvars.cpp:756-759`, sprite cvars deprecated at `:304-330`) and instancing is
  opt-in (`e_StaticInstancing` 0 at `:955`). The legacy code remains the best
  reference for a D3D9 target.
