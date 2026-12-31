# CRYENGINE grass + terrain detail rendering - port notes (lane C3)

Read-only source survey. No code was modified for this report.

## Sources read

CE (on disk, `E:\SDKs\CRYENGINE-5`, Copyright 2001-2016 Crytek):

- `Engine/Shaders/HWScripts/CryFX/CommonZPass.cfi` (terrain base + detail-layer VS, grass PS paths, alpha/height blend call site)
- `Engine/Shaders/HWScripts/CryFX/shadeLib.cfi` (layer blending `:705-734`, leaf/grass shading `:664-677`)
- `Engine/Shaders/HWScripts/CryFX/ModificatorVT.cfi` (grass vertex bending `:722-804`)
- `Engine/Shaders/HWScripts/CryFX/Vegetation.cfx` (grass VS, per-vertex lighting, translucency)
- `Engine/Shaders/Vegetation.ext` (`%GRASS` material property)
- `Code/CryEngine/Cry3DEngine/terrain_sector.h` (surface-type palette / layer budget `:145-214`)
- `Code/CryEngine/Cry3DEngine/terrain_sector_render.cpp` (detail-layer render-element emission `:437-532`)
- `Code/CryEngine/Cry3DEngine/Vegetation.h` / `Vegetation.cpp` (per-instance object, LOD/dissolve, bending)
- `Code/CryEngine/Cry3DEngine/ObjectsTree.cpp` (`:170-200` far sprites, `:555-609` static instancing), `MergedMeshRenderNode.h:165-185`
- `Code/CryEngine/CryCommon/CryRenderer/IShader.h:428`, `CryCommon/CryEntitySystem/IEntityRenderState.h:515`, `RenderDll/XRenderD3D9/D3DHWShaderCompiling.cpp:1297-1298`, `RenderDll/XRenderD3D9/D3DSprites.cpp:640`

RAGE (GTA V shader source, `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\`):

- `Vegetation/Grass/grass.fx` (micro-movement `:682-697`, collision `:704-741`, alpha fade `:743-763`, GBuffer pack `:1360-1374`)
- `Terrain/terrain_cb_common.fxh` (blend weights `:2263-2268`, height blend `:2280-2289`, normal blend `:1871-1915`)

Ours (compared against):

- `src/render/PC_GrassRenderer.cpp` (738 L), `src/render/GrassSystem.h`
- `shaders/buildingPipePS.hlsl:197-255` (`main_terrainSplat`)

---

## 1. What CE does

### 1.1 Grass is vegetation, not a separate renderer

CE5 has no dedicated detail-grass system: the old header is still commented out in
`terrain_init.cpp:22` (`//#include "detail_grass.h"`). Grass is a **material property**
on ordinary vegetation objects:

- `Vegetation.ext:56-62`: `%GRASS`, mask `0x2000`, "Use simple grass rendering".
- The property turns on the vertex modificator `VT_DetailBendingGrass`
  (`Vegetation.cfx:24-31`), i.e. `MDV_DET_BENDING_GRASS` (`IShader.h:428`), which
  `D3DHWShaderCompiling.cpp:1297-1298` maps to `%_VT_GRASS`.
- `%GRASS` is also a legacy shader flag (`ShaderCore.cpp:762`, mask `0x200000`).

The `%GRASS` shading path is deliberately cheaper than leaves/trees:

| Behaviour | Where |
|---|---|
| No tangent basis - grass only outputs a normal | `CommonZPass.cfi:354-356` (identity basis), `:471-480` |
| World normal face-flipped, then bent toward the viewer (`NormalViewDependency`) | `CommonZPass.cfi:477-479`, `:515-518` |
| Per-vertex sun lighting (no per-pixel normal) | `Vegetation.cfx:449` (`saturate(dot(sunDir, N))`) |
| No hemisphere ambient for grass/leaves | `Vegetation.cfx:563` |
| Diffuse floor 0.5, no specular | `shadeLib.cfi:664-677` (`max(NdotL, 0.5)`) |
| Back-diffuse translucency (`LIGHTINGMODEL_TRANSMITTANCE`) | `CommonZPass.cfi:596-604` |
| Double-sided (no back-face cull) | `CommonZPass.cfi:738-740` |
| Vertex alpha = baked AO (or blend-layer id in B) | `CommonZPass.cfi:128-142` |

### 1.2 Grass instancing in the 3DEngine

`CVegetation` is **one vegetation instance** (`Vegetation.h:17-27`) - the comment warns
that an average outdoor level has ~200,000 of them. Three batch systems sit on top:

1. **Static instancing.** `ObjectsTree.cpp:555-609` groups vegetation by
   `(IStatObj*, IMaterial*)`. When a group exceeds `e_StaticInstancingMinInstNum`
   (default 32, `cvars.cpp:960`), all instances are folded into the first object's
   `m_pInstancingInfo` (`PodArrayAABB<SInstanceData>`, `Vegetation.h:27`) and drawn as
   one render object with a per-instance array (`RenderObject.h:281`).
2. **Merged meshes.** `CMergedMeshRenderNode` (`MergedMeshRenderNode.h:165-185`) keeps
   linear lists of instances of a preprocessed cgf, runs a culling job per instance
   type each frame, and bakes the visible instances into one large render mesh to get
   the minimum number of draw calls. Touch-bending (foliage spines) is simulated and
   skinned inside the same node.
3. **Far sprites.** Distant vegetation collapses to camera-facing sprite billboards:
   `SVegetationSpriteInfo` (`IEntityRenderState.h:515`), created in
   `ObjectsTree.cpp:170-200`, drawn by `CD3D9Renderer::GenerateObjSprites`
   (`D3DSprites.cpp:640`).

LOD/dissolve between those representations is `CVegetation::ComputeLod`
(`Vegetation.cpp:141-233`) plus the object manager; per-object wind scale is
`CVegetation::UpdateBending` (`Vegetation.cpp:792-809`).

### 1.3 Grass vertex animation (ALU only, vs_3_0 class)

`ModificatorVT.cfi:754-793` (`_DetailBending`):

- Vertex channels (`:749-752`): R = edge info, G = branch phase, B = 1-stiffness,
  W = branch amplitude.
- Grass scales wave speed by vertex height: `fSpeed *= vPos.z` (`:761-763`).
- Object phase `dot(worldPos.xyz, 2)` (`:774`) is added to the branch phase (`:775`),
  then a per-vertex phase `dot(vPos, branchPhase)` (`:776`).
- Four triangle waves at fixed frequencies `(1.975, 0.793, 0.375, 0.193)` (`:783-784`),
  summed pairwise (`:787`), offsetting the position along the normal's xy for edges and
  along z for branches (`:790`).

`_MainBending` (`:722-742`): `fBF = vPos.z * bendStrength; fBF *= fBF;` then grass just
adds the xy offset (`:730-731`), while non-grass renormalises the vector to preserve
length (`:733-738`). `_VTBending` (`:795-804`) inverts B into stiffness and calls both.

### 1.4 Terrain detail rendering - base pass + per-layer alpha passes

`CommonZPass.cfi:159`: *"Terrain is separated into 2 different passes (base and detail
layers)"*.

- **Base pass VS** (`:161-165`): sector UVs from `Get_SPI_BlendWithTerrainColInfo()`, and
  a distance gate for normal mapping (`:165`).
- **Detail-layer VS** (`:167-214`): one render mesh per surface type and projection.
- **Detail PS**: `fAlpha = saturate(IN.vTangent.w)` (`:681`), optional height blend
  (`:684-685`), then `SetGBufferBlending` (`:703-710`).
- **C++ selection** (`terrain_sector_render.cpp:437-532`): for every surface type and
  each X/Y/Z projection material, if inside the projection's max distance, the layer
  mesh is added to `EFSLIST_TERRAINLAYER` (`:525`) with `FOB_TERRAIN_LAYER` (`:485`).
  Distances come from `e_TerrainDetailMaterialsViewDistXY` (default 2048) and
  `e_TerrainDetailMaterialsViewDistZ` (default 128) (`cvars.h:91,105`). Layers are
  drawn in two alpha passes - XY and Z (`:470-531`) - over the *same* terrain vertex
  buffer (`pMesh->GetVertexContainer() == pRenderMesh`, `:518`).

**Layer budget (`terrain_sector.h:205-214`).**

```
enum {
  e_index_undefined = 14,   // per-sector palette slots
  e_index_hole,            // 15
  e_palette_size,          // 16  -> 14 usable layers + hole + undefined per sector
  e_undefined = 127,
  e_hole,                  // 128
  e_max_surface_types      // 129 -> 127 global materials + hole + undefined
};
```

Each sector owns a 16-entry palette mapping local heightmap IDs to global surface
types (`terrain_sector.h:145-190`, field `pSTPalette` at `:199`); global per-sector
arrays are preallocated to the max (`terrain.cpp:734`). So CE's budget is *unbounded
layer count, tiny per-draw shader*: one material per layer per draw, capped only by
draw calls and the 16-slot per-sector palette.

### 1.5 Layer-blend formulas

**Terrain height blend** (`shadeLib.cfi:720-734`, called from `CommonZPass.cfi:684-685`
only when the layer material uses POM/OBM):

```hlsl
half4 blendMap = GetHeightTex(heightTex, uv);                  // :723  x = height
blendMap = saturate(saturate(vtxAlpha*2-1) + blendMap.x);      // :729  height shifts midpoint
half blendFac = vtxAlpha * blendMap.r * (1 + blendFactor);     // :731
blendFac = saturate(pow(blendFac, blendFalloff));              // :732
```

`vtxAlpha` here is the VS layer weight, not vertex colour:

```hlsl
Color = vertPassPos.Color;                                        // CommonZPass.cfi:193
if (Color.g > 127.f/255.f) Color.g -= 128.f/255.f;                 // :194-195 signed layer id
fWeight = saturate(1 - abs(Color.g*255 - terrainLayerInfo[2].w));  // :197
fWeight *= terrainLayerInfo[2].x/y/z;  // dominant |normal| axis  // :198-205
fDist = pow(min(fDist / max(0.001, terrainLayerInfo[0].w), 1), 4); // :208-209
OUT.vTangent.w = fWeight * (1-fDist);                              // :210
```

**Regular blend layer** (vegetation/building version, same file):

```hlsl
half blendFac = vtxAlpha * blendMap.r * (1 + blendFactor);     // shadeLib.cfi:713
blendFac = saturate(pow(blendFac, blendFalloff));              // :714
```

The only difference is that terrain pre-adds the height offset into the weight
(`:729`) and reuses the pow falloff.

**RAGE equivalent** (GTA V, for comparison):

```hlsl
float4 bw = blendWeights * pow(blendWeights * float4(n0.a,n1.a,n2.a,n3.a), 10); // terrain_cb_common.fxh:2280-2289
if (dot(bw,bw) > 0) blendWeights = normalize(bw);
```

with blend weights from a lookup texture xyz + complementary w, lerped against the
CPV override (`terrain_cb_common.fxh:2263-2268`). RAGE normalises N layers against
each other; CE blends one layer at a time with an alpha.

**Ours** (`buildingPipePS.hlsl:225-253`): one base texture, one detail texture sampled
at two frequencies, `mask = s2.a * luma(vcol) * gain` (`:235`), slope term
`saturate((N.z - bias)/range)` (`:242`), elevation band (`:249`), and
`base.rgb *= lerp(1, detail * gain, mask * lerp(1, slope, elev))` (`:251-253`).
No per-layer materials, no height term, no layer palette.

---

## 2. SM3.0 portability

Our target is the vs_3_0 / ps_3_0 D3D9 pipeline, forward atomics, no compute, no
tessellation.

| Technique | CE anchor | SM3.0? | Notes |
|---|---|---|---|
| Height-offset blend | `shadeLib.cfi:729-733` | **Yes** | One extra sample (already have height in detail alpha), 2 MAD + pow. |
| Detail-layer VS weight (layer id + slope + distance) | `CommonZPass.cfi:194-210` | **Yes** | Pure ALU; needs per-layer constants, but one layer fits. |
| Per-vertex grass sway | `ModificatorVT.cfi:749-790` | **Yes** | ~30 ALU in VS; reuse existing vertex colour stream. |
| Grass per-vertex sun + translucency | `Vegetation.cfx:449`, `CommonZPass.cfi:596-604`, `shadeLib.cfi:664-677` | **Yes** | Needs a grass VS/PS bound for the plant atomics. |
| Double-sided grass | `CommonZPass.cfi:738-740` | **Yes** | Render state only. |
| POM/OBM layer parallax | `CommonZPass.cfi:367-447` | Technically yes, practically no | ps_3_0 supports it but it is the most expensive path; already SKIP. |
| Tessellation displacement | `VegetationTess.cfi`, `CommonZPassTess.cfi` | **No** | Hull/domain = SM5. |
| Merged-mesh batching / sprites / static instancing | `MergedMeshRenderNode.h:165-185`, `ObjectsTree.cpp:170-200,555-609` | Not shader-limited | CPU/renderer architecture; our path is one `RpAtomicRender` per plant (`PC_GrassRenderer.cpp:515-518`). |

---

## 3. Five candidate matrix rows

Effort: S < 1 day, M 1-3 days, L > 3 days. RAGE anchors are GTA V shader source
verified locally; CE anchors are CE5.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| VEG-C3-01 | Height-offset terrain blend | Normal-map alpha as height: `bw *= pow(bw*n.a, 10)` then `normalize` (`terrain_cb_common.fxh:2280-2289`) | Height shifts the layer midpoint, then pow falloff (`shadeLib.cfi:729-733`, called at `CommonZPass.cfi:684-685`) | No height term: `mask = saturate(s2.a * luma(vcol) * gain)` (`buildingPipePS.hlsl:235`), detail mix `:251-253` | **PORT** | **S** |
| VEG-C3-02 | Detail-layer selection (layer id + slope + distance fade) | Blend-map xyz + complementary w, lerp with CPV override, normalised (`terrain_cb_common.fxh:2263-2268`) | Signed vertex-colour G = layer id, dominant-normal-axis projection weight, `dist^4` fade (`CommonZPass.cfi:194-210`) | Slope/elevation heuristic on the same mask (`buildingPipePS.hlsl:242-251`) | **PARTIAL** | **M** |
| VEG-C3-03 | Per-vertex grass sway | Vertex-colour r/b amplitude, g phase, per-instance movement params, `sin` waves (`grass.fx:682-697`); player + 4-vehicle collision (`:704-741`) | Four triangle waves, height-scaled speed, painted stiffness (`ModificatorVT.cfi:749-790`) | Rigid per-plant matrix bend, no phase/frequency (`PC_GrassRenderer.cpp:498-506`) | **PORT** | **M** |
| VEG-C3-04 | Grass lighting + translucency | Deferred GBuffer pack with grass material bit and ground-colour blend (`grass.fx:1360-1374`) | Per-vertex sun, 0.5 diffuse floor, no specular, back-diffuse transmittance (`Vegetation.cfx:449`, `shadeLib.cfi:664-677`, `CommonZPass.cfi:596-604`) | Vanilla SA atomic shading; no translucency, no grass-specific PS | **PORT** | **S-M** |
| VEG-C3-05 | Terrain layer budget / multi-pass | 4-8 layers in one uber-shader (`terrain_cb_common.fxh:2263-2268`) | 16-slot sector palette (14 layers + hole + undefined), 129 global surface types, one material per layer, up to 2 alpha passes per sector (`terrain_sector.h:205-214`, `terrain_sector_render.cpp:437-532`) | 1 base + 1 detail texture at 2 frequencies (`buildingPipePS.hlsl:197-255`) | **SKIP** (multi-pass is architectural; the portable subset is rows 01/02) | **L** |

Secondary candidates not in the five (cheap to add later): grass LOD/billboard
dissolve (CE `Vegetation.cpp:141-233` + sprites vs RAGE `grass.fx` LOD0/1/2 vs our
near/far alpha fade `PC_GrassRenderer.cpp:299-371`), and grass collision (RAGE
`grass.fx:704-741`; CE has none - physics foliage is separate).

---

## 4. Takeaways

- CE grass is the most SM3.0-friendly of the three references: no compute, no
  tessellation, no extra streams - just vertex-colour channels and triangle waves in
  the VS (`ModificatorVT.cfi:749-790`), plus a translucency term in the PS
  (`CommonZPass.cfi:596-604`).
- CE terrain detail is the opposite of RAGE's uber-shader: many tiny per-layer draws
  with a height-biased alpha blend. For us the transferable parts are the *weight
  formula* (`:729-733`) and the *layer selection* (`:194-210`), not the 129-type
  palette/draw architecture.
- Our `main_terrainSplat` already has the shape of the CE detail pass (mask + slope +
  distance-ish falloff); adding a height term and a signed layer/lateral projection
  weight is the cheapest visual win.

Fix type: ce-grass-terrain | Date: 2026-12-20 | Files: docs/reports/veg-C3-ce-grass.md
