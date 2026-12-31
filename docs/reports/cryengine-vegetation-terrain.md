# CRYENGINE vegetation + terrain model - port notes (lane CE7)

Read-only source survey. No code was modified for this report.

## Sources read

CE (on disk, `E:\SDKs\CRYENGINE-5`, Copyright 2001-2015 Crytek):

- `Engine/Shaders/Vegetation.ext` (131 L), `Engine/Shaders/Terrain.ext` (77 L)
- `Engine/Shaders/HWScripts/CryFX/Vegetation.cfx` (890 L)
- `Engine/Shaders/HWScripts/CryFX/ModificatorVT.cfi` (vertex bending: `_VTBending`, `_MainBending`, `_DetailBending`, wave helpers)
- `Engine/Shaders/HWScripts/CryFX/CommonZPass.cfi` (terrain base + detail-layer VS)
- `Engine/Shaders/HWScripts/CryFX/shadeLib.cfi` (layer blending), `fragLib.cfi` (detail mapping)
- `Code/CryEngine/Cry3DEngine/Vegetation.cpp` (970 L), `3dEngine.cpp` (`SetupBending`), `terrain_sector_render.cpp` (1440 L), `terrain_sector.h`
- `Code/CryEngine/CryCommon/CryRenderer/RenderObject.h`, `CryRenderer/IRenderer.h`
- `Code/CryEngine/RenderDll/XRenderD3D9/D3DHWShader.cpp` (bend constants)

Ours (compared against):

- `src/render/PC_GrassRenderer.cpp` (738 L), `src/render/GrassSystem.h`, `src/core/main.cpp` (`grassRenderCallback`)
- `src/render/treeWind.cpp` (242 L), `src/render/motion_fx.cpp` (414 L), `src/render/treeWind.h`
- `shaders/ps/TreeAlpha.hlsl` (139 L), `shaders/vs/ps2BuildingWindVS.hlsl`, `shaders/vs/xboxBuildingWindVS.hlsl`, `shaders/include/WindHash.hlsl`
- `shaders/buildingPipePS.hlsl:197-230` (`main_terrainSplat`), `src/render/buildingPipe.cpp:1113-1166`
- `docs/reports/rage-vegetation-terrain.md` (RAGE comparison, lane RGV7)

## Scope note on file names

Only a CE5 tree exists on this machine (`E:\SDKs\CRYENGINE-5`, plus a
code-only duplicate at `E:\SDKs\CRYENGINE-1` and a copy under
`E:\dev(dave)\releases\GTASource\CRYENGINE-release`). The CE 3.8-era files named
in the brief are **not on disk**, and CE5 does not use those names either:

| Brief name | Actual CE5 file(s) used here |
|---|---|
| `Vegetation.cfi` / vegetation shader | `HWScripts/CryFX/Vegetation.cfx` + `Vegetation.ext` |
| `VegetationBendable` | `ModificatorVT.cfi` `_VTBending`/`_DetailBending` (GPU, mass vegetation) and `CStatObj::m_pSpines` / `IFoliage` (hero bendable foliage, `StatObj.h:382-387`, `Vegetation.cpp:613-629`) |
| `Terrain.cfi` / `Terrain.hlsl` | `Terrain.ext` + `CommonZPass.cfi` terrain VS + `shadeLib.cfi` layer blending. CE5 has no `Terrain.cfi`/`Terrain.hlsl`. |

All CE anchors below are CE5. Older-tree differences could not be verified.

---

## 1. What CE does

### 1.1 Vegetation bending - per-vertex, painted masks, ALU only

Two systems share the word "bendable":

**(a) GPU detail bending (mass vegetation, the interesting one).**
The vertex type is selected by material flags in `Vegetation.cfx:25-31`
(`VT_DetailBendingGrass` / `VT_DetailBending`). The vertex shader work is in
`ModificatorVT.cfi`:

Vertex-colour channels (`ModificatorVT.cfi:749-752`):

```
// vVertexInfo.x = vertex color R ( edge info )
// vVertexInfo.y = vertex color G ( brach phase )
// vVertexInfo.z = 1 - vertex color B ( brach bend amount ), ...
// vVertexInfo.w = bend detail branch amplitude
```

`_VTBending` (`:795-804`) inverts B so the shader works with stiffness
(`vVertexInfo.z = 1-vVertexInfo.z`) and calls `_DetailBending` then
`_MainBending`.

`_DetailBending` (`:754-793`) - two phase streams, four triangle waves:

```hlsl
half fObjPhase   = dot(worldPos.xyz, 2);                  // :774  per-object phase
fBranchPhase    += fObjPhase;                             // :775
half fVtxPhase   = dot(vPos, fBranchPhase);               // :776  per-vertex phase
half2 vWavesIn   = fTime + half2(fVtxPhase, fBranchPhase); // :780-781
half4 vWaves     = (frac(vWavesIn.xxyy * half4(1.975, 0.793, 0.375, 0.193)) * 2 - 1)
                   * fDetailFreq * fSpeed;                 // :783  four frequencies
vWaves           = TriangleWave(vWaves);                   // :784
half2 vWavesSum  = vWaves.xz + vWaves.yw;                   // :787  edge pair / branch pair
vPos += vWavesSum.xxy * half3(fEdgeAtten * fDetailLeafAmp * vNormal.xy,
                              fBranchAtten * fDetailBranchAmp); // :790
```

- `TriangleWave` = `abs(frac(x+0.5)*2-1)` (`:656-659`); `SmoothTriangleWave`
  = `SmoothCurve(TriangleWave(x))` (`:666-669`).
- Edge motion is along the **normal's xy**, branch motion is **vertical z**.
- Grass scales the speed by vertex height: `fSpeed *= vPos.z` (`:761-763`).
- Painted stiffness is the B channel; edge attenuation is R; phase is G.

`_MainBending` (`:722-742`) - the per-object bend, applied on top:

```hlsl
half fBF = vPos.z * vBendParams.z;   // height * bending strength
fBF *= fBF;                          // quadratic falloff
vPos.xy += vBendParams.xy * fBF;      // grass: done
half fLength = length(vPos.xyz);      // non-grass:
vPos = normalize(vNewPos) * fLength;  // length preserved - a bend, not a stretch
```

Per-object inputs (`:956-979`): `vBendingInfo = Get_SPI_BendInfo(...)`,
`vBendDetailParams = (bendDetailFrequency, bendDetailLeafAmplitude,
bendDetailBranchAmplitude, vBendingInfo.w)`.

**CPU side** (`3dEngine.cpp:3351-3433`, `C3DEngine::SetupBending`):

- per-object wind queried at the bbox: `userData.vCurrentWind = GetWind(bbox, visArea)` (`:3386`);
- soft clamp instead of a hard cap: `vBending *= fMAX_BENDING / (fMAX_BENDING + |vBending|)` (`:3394`);
- distance attenuation `1 - dist/(maxViewDist*e_WindBendingDistRatio)` (`:3366, :3395`);
- two waves, parallel/transverse amplitudes, frequency from vertical radius
  `fWaveFreq = 0.4/(fRadiusVert+1)+0.2` (`:3399, :3414-3420`);
- temporal smoothing `m_vBending += (target - m_vBending)*fInterp` (`:3410-3411`);
- result packed into `SVegetationBending` (`RenderObject.h:106-121`) and converted
  to shader constants in `D3DHWShader.cpp:1298-1329` (per-object phase from
  object position `vObjPos.x*0.125` / `.y*0.125`, sine waves).
- `CVegetation::UpdateBending/AddBending` (`Vegetation.cpp:792-809`), called from
  `OnRenderNodeBecomeVisible` (`:770`) and `Vegetation.cpp:443` per render object.

**(b) Hero bendable foliage.** `CStatObj::m_pSpines` + `IFoliage`
(`StatObj.h:382-387`); physicalized per vegetation instance
(`Vegetation.cpp:613-629`). Skeletal branch bending, not usable in our forward
atomic path.

### 1.2 Vegetation shading / detail mapping

Material properties (`Vegetation.ext`): `LEAVES` (`:48-54`), `GRASS`
(`:56-62`), `DETAIL_BENDING` (`:64-70`), `DETAIL_MAPPING` (`:72-79`),
`BLENDLAYER` (`:81-87`).

`Vegetation.cfx`:

- per-vertex grass lighting `frontLight = saturate(dot(sunDir, N))` (`:447-455`);
- normal flipped toward the viewer for leaves/grass (`:437-440`);
- leaf translucency: `TransmittanceColor`, `NormalViewDependency`,
  `BackDiffuseMultiplier` (`:118-151`), back shading (`:654-661`),
  front/back accumulation (`:676-718`);
- terrain-colour blend under vegetation: samples terrain base/normal map with
  terrain UVs and distance factor (`:489-498`, `:722-725`, `:774-779`) - hides
  the intersection of a tree with the ground;
- ambient hemisphere term (`:729-748`);
- detail mapping hookup (`:570-575`) into `fragLib.cfi:372-393` (detail bump
  added to the bump map) and `:431-435` (detail diffuse and gloss modulated);
- alpha test `clip(diffuse.a - alphaTest)` (`:807-818`).

### 1.3 Terrain - base pass + per-layer detail passes, height blend

CE5 splits terrain rendering: "Terrain is separated into 2 different passes
(base and detail layers)" (`CommonZPass.cfi:159`).

**Detail-layer VS** (`CommonZPass.cfi:167-214`):

```hlsl
float4x4 terrainLayerInfo = Get_SPI_TerrainLayerInfo();
vDiffPos.xy -= terrainLayerInfo[3].xy;
tcLayer.xy  = mul((float2x3)terrainLayerInfo, vDiffPos);    // :175 layer tiling/proj
float3 Tangent  = normalize(terrainLayerInfo[0].xyz);       // :184
float3 Binormal = normalize(terrainLayerInfo[1].xyz);       // :185
float  fWeight  = saturate(1 - abs(Color.g*255 - terrainLayerInfo[2].w)); // :197 layer id
float3 NormalAbs = abs(vertPassPos.Normal.xyz);
// slope: pick the dominant axis weight (x/y/z projection)
fWeight *= terrainLayerInfo[2].x/y/z;                       // :198-205
fDist = pow(min(fDist/terrainLayerInfo[0].w, 1), 4);        // :208-209
OUT.vTangent.w = fWeight * (1-fDist);                        // :210
```

So a detail layer is a render mesh with its own material and tiling, drawn only
when (a) the vertex-colour G byte matches the layer id and (b) the vertex normal
favours the layer's projection axis and (c) within the layer's view distance.

**C++ side** (`terrain_sector_render.cpp:437-532`): for every surface type and
each of the X/Y/Z projections (`:452-467`), if inside the per-projection
material distance, add render elements to `EFSLIST_TERRAINLAYER` (`:525`).
Terrain supports a palette of 127 material layers + hole + undefined
(`terrain_sector.h:205-214`, `e_max_surface_types`).

**Height-based blending** (`shadeLib.cfi:720-734`):

```hlsl
half4 blendMap = GetHeightTex(heightTex, uv);
blendMap = saturate(saturate(vtxAlpha*2-1) + blendMap.x); // :729 height shifts midpoint
half blendFac = vtxAlpha * blendMap.r * (1 + blendFactor);
blendFac = saturate(pow(blendFac, blendFalloff));          // :731-732
```

Note the CE blend is a **one-layer-at-a-time alpha blend** with a height offset
and pow falloff, not RAGE's normalised N-layer weight vector. That is why CE can
afford per-layer materials (normal map, specular, POM, OBM -
`Terrain.ext:22-77`).

### 1.4 Grass

Same `Vegetation.cfx` with `%GRASS`: per-vertex sun lighting (`:447-455`),
detail bending with height-scaled speed (`ModificatorVT.cfi:761-763`), no
branch bend. LOD is object-manager level (`Vegetation.cpp:777-789`), not a
shader LOD chain.

---

## 2. Term table

| Term | CE5 | RAGE (GTA V) | Ours | Verdict |
|---|---|---|---|---|
| Tree sway driver | per-object `_MainBending` + per-vertex `_DetailBending` (`ModificatorVT.cfi:722-793`) | per-vertex branch bend + 3 smoothed triangle waves (`trees_windfuncs.fxh:381-440`) | rigid object lean (`motion_fx.cpp:279-334`) or 2D noise translate (`ps2BuildingWindVS.hlsl:44-49`) | GAP - no per-vertex bend |
| Per-vertex bend channels | vcol R edge / G phase / B stiffness (`ModificatorVT.cfi:749-752`) | vcol R hAmp / G phase / B vAmp / A stiffness (`trees_windfuncs.fxh:154-180`) | none - prelit RGBA only, day alpha = wind mask (`ps2BuildingWindVS.hlsl:36-38`) | GAP |
| Phase source | per-vertex phase + per-object `dot(worldPos,2)` (`ModificatorVT.cfi:774-776`) | per-vertex + global `c218.w` (`trees_common.fxh:202-204`) | per-atomic pointer seed only (`motion_fx.cpp:179`) | GAP |
| Stiffness | painted B, inverted (`ModificatorVT.cfi:798-799`) | painted A via `1-exp(...)` (`trees_windfuncs.fxh:205-223`) | height mask only (`motion_fx.cpp:406`, VS c23.x) | PARTIAL |
| Length-preserving bend | yes (`ModificatorVT.cfi:733-738`) | yes, pivot re-normalised (`trees_windfuncs.fxh:381-404`) | no - rigid tilt / matrix scale (`PC_GrassRenderer.cpp:505-506`) | GAP |
| Gust / spatial wind | per-object `GetWind(bbox)` (`3dEngine.cpp:3386`) | 3D SFX wind texture (`trees_windfuncs.fxh:309-338`) | single global scalar + per-atomic seed | GAP (CE's version is cheap) |
| Soft clamp / distance | `max/(max+len)` + view-dist attenuation (`3dEngine.cpp:3366, 3394-3395`) | `ApplySoftClamp` (`trees_windfuncs.fxh:346-360`) | none | PORT (S) |
| Grass sway | per-vertex waves, speed * height (`ModificatorVT.cfi:761-763`) | per-plant sin + collisions (`grass.fx:682-741`) | rigid CPU matrix bend per plant (`PC_GrassRenderer.cpp:498-513`) | GAP |
| Grass collision | no (physics foliage separate) | player + 4 vehicles in VS (`grass.fx:704-741`) | none | GAP |
| Grass LOD / batching | object-manager LOD (`Vegetation.cpp:777-789`) | 3 LOD + CS cull/batch (`BatchCS.fxh`) | none, per-plant `RpAtomicRender` (`PC_GrassRenderer.cpp:515-518`) | GAP, CS not SM3.0 |
| Terrain layers per draw | up to 127 materials, one pass per layer (`terrain_sector_render.cpp:437-532`) | 4-8 layers in one uber-shader (`terrain_cb_common.fxh:2263-2268`) | 1 base + 1 detail at 2 frequencies (`buildingPipePS.hlsl:197-230`) | GAP |
| Terrain layer selection | vcol G layer id + slope projection + distance (`CommonZPass.cfi:194-210`) | blend map + CPV override (`terrain_cb_common.fxh:2263-2268`) | `s2.a * vtx luma * slope * elevation` heuristic (`buildingPipePS.hlsl:208-227`) | PARTIAL |
| Terrain height blend | height map offsets midpoint, pow falloff (`shadeLib.cfi:729-733`) | `bw *= pow(bw*n.a, 10); normalize` (`terrain_cb_common.fxh:2280-2289`) | none | GAP |
| Terrain detail normals | `NORMAL_MAP` property (`Terrain.ext:22-31`), TBN from layer info (`CommonZPass.cfi:184-214`) | 4-8 blended normal maps (`terrain_cb_common.fxh:1871-1915`) | none - world normal only for slope (`buildingPipePS.hlsl:215-218`) | GAP |
| Detail mapping | one detail texture drives bump + diffuse + gloss (`Vegetation.cfx:570-575`, `fragLib.cfi:372-393, 431-435`) | detail normals / layer normals | detail texture reused at 2 frequencies, no detail normal (`buildingPipePS.hlsl:205-206`) | PARTIAL |
| Macro variation | layer density + distance fade (no tint term) | tint texture with distance blend (`terrain_cb_common.fxh:2294-2299`) | none | GAP |
| Parallax | OBM/POM properties (`Terrain.ext:46-69`) | POM + self-shadow (`terrain_cb_common.fxh:2102-2225`) | none | SKIP (cost) |
| Vegetation-terrain colour blend | terrain base/normal sampled in veg PS (`Vegetation.cfx:489-498, 722-725`) | n/a | none | OPTIONAL |
| Tree cutout | `clip(diffuse.a - alphaTest)` (`Vegetation.cfx:807-818`) | SSTAA 4x + translucency (`trees_common.fxh:1806-1929`) | CPU ALPHAREF scale + PS clip (`TreeAlpha.hlsl:111-123`, `treeWind.cpp:186-223`) | PARTIAL |
| Leaf translucency | back diffuse + transmittance (`Vegetation.cfx:654-718`) | translucency from alpha (`trees_common.fxh:1911-1967`) | none | GAP |
| Tessellation | SM5 only (`VegetationTess.cfi`) | SM5 only | n/a | N/A |

---

## 3. What CE does better

1. **Bend quality per ALU.** CE gets the whole per-vertex bend from a handful of
   vertex-colour channels and ~30 ALU in a vs_3_0-class shader
   (`ModificatorVT.cfi:754-793`). No compute, no tessellation, no extra vertex
   streams. This is the most portable of the three vegetation models (CE, RAGE,
   ours) and it shipped on D3D9-generation consoles.
2. **A real bend, not a shear.** `_MainBending` re-normalises the offset vector
   to the original length (`:733-738`), so a tall tree curves instead of
   stretching. Our path tilts the whole object or scales `at.x/at.y`
   (`motion_fx.cpp:311-332`, `PC_GrassRenderer.cpp:505-506`).
3. **Terrain layer architecture.** Per-layer materials with their own
   tiling/projection, height-map blend and distance fade scale to 127 layers
   while keeping each pixel shader tiny (`CommonZPass.cfi:167-214`,
   `terrain_sector_render.cpp:437-532`). RAGE's uber-shader is more elegant per
   draw but capped at 4-8 layers and far heavier.
4. **Shared detail mapping.** One detail texture drives bump, diffuse and gloss
   for vegetation and terrain (`Vegetation.cfx:570-575`, `fragLib.cfi:372-435`).
5. **Vegetation shading.** View-facing normal flip, back-light/translucency,
   per-vertex grass light and terrain-colour blending (`Vegetation.cfx:437-498,
   654-748`).
6. **Cheap CPU wind response.** Soft clamp, distance attenuation, temporal
   smoothing and radius-derived wave frequencies (`3dEngine.cpp:3366-3422`) -
   all directly portable to `motion_fx.cpp`.

---

## 4. Ranked port list

Effort: S < 1 day, M 1-3 days, L > 3 days. SM3.0 feasibility is for our
vs_3_0/ps_3_0 D3D9 pipeline.

1. **Per-vertex tree detail bend with painted stiffness (M).**
   CE: `ModificatorVT.cfi:749-804`. Target: `shaders/vs/ps2BuildingWindVS.hlsl`
   and `xboxBuildingWindVS.hlsl` (or a new `shaders/include/TreeBend.hlsl`),
   constants uploaded from `motion_fx.cpp:398-413` / `TreeWind_UploadWindExt`.
   Our wind VS already receives two colour streams (`DayColor` COLOR0,
   `NightColor` COLOR1, `ps2BuildingWindVS.hlsl:22-23`) - enough channels for
   edge/phase/stiffness/amplitude without a new stream; day alpha is already the
   wind mask. SM3.0: **yes** - ALU only, ~10 extra constants after our c36.
2. **Height-blended splat weights in `main_terrainSplat` (S).**
   CE: `shadeLib.cfi:729-733`. Target: `shaders/buildingPipePS.hlsl:197-230`
   and `buildingPipe.cpp:1135-1140`. Use the detail texel luma (or `s2.a`) as a
   height proxy:
   `w = saturate(mask*2-1 + height); mask = pow(w*height, k)`. SM3.0: **yes**.
3. **Per-vertex grass sway (M).**
   CE: `ModificatorVT.cfi:761-763`. Target: replace the matrix bend at
   `PC_GrassRenderer.cpp:498-513` with a grass VS bound in
   `main.cpp grassRenderCallback`; phase/amp from plant vertex colour, speed
   scaled by height. SM3.0: **yes** if the plant vertex format exposes colour
   and normal (verify the SA plant atomics first).
4. **Leaf translucency + view-facing normal flip in `TreeAlpha.hlsl` (S-M).**
   CE: `Vegetation.cfx:437-440, 654-718`. Target: `TreeAlpha.hlsl:111-139`
   (after the existing clip; reuse `COLOR0` and `ambient`). SM3.0: **yes**.
5. **Terrain detail normal from derivatives (S).**
   CE: `CommonZPass.cfi:184-214` + `Terrain.ext:22-31`. Target:
   `main_terrainSplat` - derive a tangent-space normal from the detail texel's
   `ddx/ddy` luma, rotate by the VS world normal, feed the 7-light loop. SM3.0:
   **yes** (`ddx/ddy` are ps_3_0).
6. **Wind soft clamp + distance attenuation in `motion_fx.cpp` (S).**
   CE: `3dEngine.cpp:3366, 3394-3395`. Target: `treeWind_computeLean`
   (`motion_fx.cpp:166-205`). CPU only, no shader limit.
7. **Macro tint variation on terrain (S).**
   CE analogue: per-layer density + distance fade; RAGE:
   `terrain_cb_common.fxh:2294-2299`. Target: `main_terrainSplat` - low-frequency
   colour modulation from a re-used noise tile or vertex colour. SM3.0: **yes**.
8. **3-4 layer terrain with per-layer projection (M-L).**
   CE: `terrain_sector_render.cpp:437-532` + `CommonZPass.cfi:167-214`.
   Target: `main_terrainSplat` + a VS that exports tangent basis; needs
   `s3/s4` for a second detail + normal and per-layer tiling constants.
   SM3.0: **yes for 3-4 layers** (16 ps samplers); the full 127-layer
   multi-pass is architectural, not shader-limited.
9. **Tree cutout supersampling (M).**
   RAGE: `trees_common.fxh:1806-1853`; CE is a plain clip
   (`Vegetation.cfx:807-818`). Target: `TreeAlpha.hlsl` - 4 taps along
   `ddx/ddy`, average into alpha or ordered dither. SM3.0: **yes**, but no real
   alpha-to-coverage without MSAA.
10. **Do NOT port:** hero bendable foliage (`IFoliage`/spines, needs skeletal
    path), full per-surface terrain material passes, SM5 tessellation
    (`VegetationTess.cfi`), compute-shader grass batching.

---

## 5. Mapping summary

- CE's per-vertex bend is the closest match to our SM3.0 forward atomics and
  the biggest missing piece: our trees have wind *masks* and a global noise
  translate, but no per-vertex bend, no painted stiffness and no per-vertex
  phase. The CE shader is a direct template for the missing VS math.
- CE's terrain is the opposite of RAGE's: many simple per-layer passes with a
  height offset versus one heavy uber-shader. For our pipe, port the *height
  blend* and *detail normal* ideas first (cheap, ps_3_0), and only grow layers
  as sampler budget allows.
- CE's detail-mapping pattern (one detail texture into bump + diffuse + gloss)
  is the cheapest visual upgrade for both our terrain splat and tree bark.

Fix type: ce-veg | Date: 2026-12-20 | Files: docs/reports/cryengine-vegetation-terrain.md
