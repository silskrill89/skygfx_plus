# veg-C1-ce-system

CE vegetation system, read from `E:/SDKs/CRYENGINE-5` (CE 5.x source). Scope: `Engine/Shaders/HWScripts/CryFX/Vegetation.cfx`, `ModificatorVT.cfi`, `VegetationTess.cfi`, `VegetationValidations.cfi`, `shadeLib.cfi`, `CommonZPass.cfi`, `Engine/Shaders/Vegetation.ext`, and the engine-side `CVegetation`/`IFoliage`/spine code.

(Saved by the orchestrator from the read-only lane's report body.)

## 1. Feature inventory (CE)

### Shader entry / variants
| Feature | Anchor |
|---|---|
| Vegetation shader template; flags VERTCOLORS, DETAIL_BENDING (Grass/Leaves variants), HWTessellation, deferred shading, NoChunkMerging, Cull=NONE | `Vegetation.cfx:15-39` |
| Two-sided culling for grass/leaves; back-face cull otherwise | `Vegetation.cfx:864-868` |
| Material flags: LEAVES, GRASS, DETAIL_BENDING, DETAIL_MAPPING, BLENDLAYER, VERTCOLORS, TEMP_VEGETATION | `Vegetation.ext:48-103` |
| Tessellation flags (displacement, Phong, PN) | `Vegetation.ext:105-131` |
| Flag pruning (detail bending only for leaves/grass; no blend layer on leaves; tessellation feature-gated) | `VegetationValidations.cfi:10-44` |

### Bending
| Feature | Anchor |
|---|---|
| Main bending: quadratic height factor, normalized-length preserve for trees, simple XY push for grass | `ModificatorVT.cfi:722-742` |
| Detail bending: two triangle waves (edge + branch), driven by vertex color | `ModificatorVT.cfi:754-793` |
| Vertex-color semantics: R=edge attenuation, G=branch phase, B=branch amount (inverted), A=amp | `ModificatorVT.cfi:749-752` |
| Bending decode from wind grid: radius-based frequency, parallel/transverse amplitudes, per-instance bend scale | `ModificatorVT.cfi:94-120` |
| Per-instance bend info `[VertRadius, 0, 0, BendScale]` | `ModificatorVT.cfi:27-30`, `:122-131`, `:962-979` |
| Bending-combine order: detail bending then main bending | `ModificatorVT.cfi:795-804` |
| Engine bending scale + additive wind (`e_VegetationBending`) | `Vegetation.cpp:792-809` |
| Touch-bending "spines": physical branch skeletons, skinned at render time | `StatObj.h:382-388`; `MergedMeshRenderNode.h:345-362`, `:437-450`; `I3DEngine.h:1052-1067` (`IFoliage`) |

### Wind
| Feature | Anchor |
|---|---|
| Wind grid texture `WIND_GRID_MAP`, sampled in VS | `ModificatorVT.cfi:9`, `:104-105` |
| Global animation time `g_VS_AnimGenParams.z` | `ModificatorVT.cfi:96`, `:758`, `:874` |
| General procedural wind (cloth/hair) with 4 wave components | `ModificatorVT.cfi:810-884` |
| Vertex-modifier framework, types 1-12 incl. sin wave, bulge, squeeze, Perlin, fixed offset, bending | `ModificatorVT.cfi:614-642`, `:888-982` |

### Alpha / opacity
| Feature | Anchor |
|---|---|
| Alpha test value from material CB or per-instance attribute | `ModificatorVT.cfi:143-154`; `CommonZPass.cfi:93-112` |
| Alpha-test clip in main PS | `Vegetation.cfx:807-818` |
| Parallel-view (cap) opacity falloff: remaps alpha ref by view·normal, clamped by cap falloff | `Vegetation.cfx:502-509`; `shadeLib.cfi:682-700`; `CommonZPass.cfi:110-112` |
| Vertex alpha = baked AO; blend layer borrows blue channel; optional `VertexAlphaBlendFactor` | `Vegetation.cfx:458-475`; `CommonZPass.cfi:128-142` |
| Blend layer: second diffuse/bump/height/gloss + blend mask | `Vegetation.cfx:65-97`, `:210-264`, `:667-670` |
| Sampler set: opacity, env cubemap, dissolve noise, terrain base/normal | `Vegetation.cfx:48-52` |

### Lighting
| Feature | Anchor |
|---|---|
| Leaf front shading: wrapped diffuse (grass `max(NdotL,0.5)`) + Blinn specular | `shadeLib.cfi:664-677`; `Vegetation.cfx:692-695` |
| Leaf back shading / transmittance: view-dependent + wrapped NdotL mix | `shadeLib.cfi:649-662`; `Vegetation.cfx:707-710` |
| Deferred G-buffer transmittance output (`LIGHTINGMODEL_TRANSMITTANCE`) | `CommonZPass.cfi:596-604` |
| Normal flip toward viewer (avoids dark backfaces) | `Vegetation.cfx:423`, `:437-440` |
| Normal-view dependency + transmittance color + back-diffuse multiplier | `Vegetation.cfx:118-151` |
| Hemisphere lighting toggle; leaves/grass use custom path | `Vegetation.cfx:554-576` |
| Ambient from sky color, weighted by normal z | `Vegetation.cfx:729-748` |
| Blend with terrain color (distance-based) | `Vegetation.cfx:489-498`, `:722-725`, `:774-779`; `CommonZPass.cfi:314-355` |
| Render-quality attenuation of backlight/specular | `Vegetation.cfx:434-435`, `:479-487`, `:783` |

### LOD / sprites
| Feature | Anchor |
|---|---|
| `ComputeLod`: zoom-aware LOD, nearest loaded LOD, sprite switch and dissolve transition | `Vegetation.cpp:141-236` |
| Sprite switch distance scaled by vegetation scale | `Vegetation.cpp:461-466` |
| Sprite-generation shader path (`%_RT_SPRITE`) | `Vegetation.cfx:688-689`, `:700-702`, `:820-826` |
| Frame LOD distances | `Vegetation.cpp:945`; `Vegetation.h:129` |
| Memory note: ~200k vegetation objects per outdoor level, class kept small | `Vegetation.h:17` |

### Instancing
| Feature | Anchor |
|---|---|
| Instancing attribute streams (instance matrix, bend info, alpha test, ambient/fog) | `Vegetation.cfx:7-13`; `ModificatorVT.cfi:163-166`, `:210-225`, `:360-373` |
| `#fetchinst` for matrix/alpha/bend | `ModificatorVT.cfi:493-512` |
| Per-instance matrix application | `ModificatorVT.cfi:1356-1391` |
| Static instancing in render node (`e_StaticInstancing`) | `Vegetation.cpp:268-285` |
| Per-instance CB (`CBPerInstanceNewBackend`, 800-entry static CB) | `ModificatorVT.cfi:13-41` |

### Tessellation
| Feature | Anchor |
|---|---|
| HS/DS for vegetation (Phong/PN/displacement) | `VegetationTess.cfi:1-167`; `Vegetation.cfx:833`, `:352-358`, `:855-858` |
| HS constant data, control-point passthrough, domain evaluation | `VegetationTess.cfi:43-97`, `:102-165` |

## 2. SM3.0 portability

Project compiles `ps_3_0`/`vs_3_0`. Relevant D3D9 caps: no instancing, no constant buffers or structured buffers, no HS/DS, no integer/bitwise ops; 16 PS samplers; vertex texture fetch only through `D3DVERTEXTEXTURESAMPLER` with explicit-LOD `texldl`, max 4 VS samplers.

| CE feature | SM3.0 | Why |
|---|---|---|
| Detail bending (`ModificatorVT.cfi:754-793`) | **Portable** | Pure ALU: `frac`, `abs`, `sin`, `dot`, `mad`; vertex-color inputs already exist in the SA vertex format |
| Main bending (`:722-742`) | **Portable** | ALU only (`length`, `normalize`, `mad`); needs bend params as constants instead of wind-grid sample |
| Wind-grid sample (`:94-120`) | **Not portable as-is** | VS texture fetch (`GetTexture2DLod`, `:105`) needs `texldl` + VS sampler slot; this project's pipeline has no VS sampler binding. Substitute ALU noise (existing `WindHash.hlsl` pattern) |
| Leaf front/back shading (`shadeLib.cfi:649-677`) | **Portable** | ALU-only Blinn/wrap math |
| Parallel opacity falloff (`shadeLib.cfi:682-700`) | **Portable** | ALU-only; needs world position and normal interpolants |
| Alpha test + vertex AO (`Vegetation.cfx:458-475`, `:807-818`) | **Portable** | `clip`/texkill and existing color stream |
| Blend layer / detail mapping (`:65-97`, `:210-264`) | **Portable with budget** | Extra samplers fit in 16, but ps_3_0 has 512 slots and no dynamic indexing |
| Terrain color blend (`:489-498`, `:722-725`) | **Conditional** | Extra terrain samplers + distance math; fits but competes with PBR sampler budget |
| Instancing attributes / per-instance CB (`:13-41`, `:163-166`, `:493-512`) | **Not portable** | `SV_InstanceID`, instancing streams, structured buffers and cbuffers do not exist in vs_3_0 |
| Tessellation HS/DS (`VegetationTess.cfi`) | **Not portable** | SM5-only stage |
| Deferred G-buffer / motion blur / shadow-gen techniques (`Vegetation.cfx:35-36`, `:837-871`) | **Not portable** | Own D3D9 forward pipeline in this project |
| Sprite/dissolve LOD and spines/touch bending (`Vegetation.cpp:141-236`, `:461-466`; `StatObj.h:382-388`) | **Not portable** | Engine/C++ and physics side, not shader math |

## 3. Candidate matrix (5 rows)

RAGE column is reference-level (GTA SA is RenderWare; RAGE values are the GTA-V-style reference, not verified in this read). "Ours" is what exists in `skygfx_plus` today.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| V1 | Leaf translucency / back-lighting | Foliage uses translucency/SSS (ref.) | `Vegetation.cfx:707-710`; `shadeLib.cfi:649-677`; `CommonZPass.cfi:596-604` | `TreeAlpha.hlsl` exists; `vegetationEnhanceEnable`/`vegetationSSSStrength` flags have no shader consumer (`skygfx.h:480-485`, `main.cpp:4186-4194`) | **PORT** | M |
| V2 | Cap / parallel-view opacity falloff | n/a (ref.) | `Vegetation.cfx:502-509`; `shadeLib.cfi:682-700` | none | **PORT** | S |
| V3 | Vertex-color detail bending | Wind-bent foliage (ref.) | `ModificatorVT.cfi:749-804` | no per-vertex detail bending; grass wind is CPU-side (`PC_GrassRenderer.cpp:504`); ALU noise only for building VS (`WindHash.hlsl:26-45`) | **ADAPT** (SA grass vertex colors do not carry edge/branch weights; needs synthetic weights) | L |
| V4 | Main wind bending | Wind sway (ref.) | `ModificatorVT.cfi:94-120`, `:722-742` | CPU tree lean (`motion_fx.cpp:157-224`); `treeWind` hook (`main.cpp:4442-4443`, `:5658`) | **ADAPT** (replace VS wind-grid fetch with ALU noise + per-object bend params) | M |
| V5 | Instanced vegetation attributes | Instanced vegetation (ref.) | `ModificatorVT.cfi:13-41`, `:493-512`; `Vegetation.cpp:268-285` | `grassInstancing` is inert (`main.cpp:1473-1474`; `debugmenu_ui.cpp:2239`) | **SKIP** (vs_3_0 has no instancing streams; GTA draws are batch/atomic based) | XL |

Effort scale: S < 1 day, M 1-3 days, L 1-2 weeks, XL multi-week.

## 4. Takeaways

- The highest-value, lowest-risk imports are PS-side: leaf translucency (V1) and cap opacity falloff (V2), both pure ALU and independent of CE's renderer architecture.
- Detail bending (V3) is the visually strongest feature but depends on vertex-color authoring that SA grass assets do not provide; expect an asset/weight-generation step, not just a shader port.
- CE's wind is a VS texture fetch; this project's `WindHash.hlsl` ALU noise is the correct SM3.0 substitute (already proven in the building wind VS pair).
- Instancing, tessellation, sprite LOD and spines are engine-side features and should not be ported into an SM3.0 forward pipeline.
