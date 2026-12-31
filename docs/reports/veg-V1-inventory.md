# V1 - GTA V vegetation shader inventory (Trees + Grass, 38 files)

Read-only inventory of every file under
`E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\Vegetation\`.
Scope: `Trees/` (24 files) + `Grass/` (14 files) = **38 files, 11,644 lines**.
Every file was read in full. No code was changed.

> **Key structural fact:** these are RAGE's cross-platform `.fx` sources, not a
> single-platform dump. `__SHADERMODEL` guards appear in 10 files, and
> `grass.fxh:28-30` explicitly says *"Deflated constant buffer size to keep the
> **win32_30** version compiling"* - i.e. RAGE itself shipped a D3D9/SM3.0
> compile of the grass shader. Features gated behind `__SHADERMODEL >= 40` are
> the ones that are *not* SM3.0; everything outside those guards was already
> built for D3D9.

---

## 1. File inventory

`L` = line count. "Kind" = entry `.fx`, shared `.fxh`/`.h`, or variant wrapper.

### 1.1 Trees (24 files)

| # | File | L | Kind | Entries / techniques | Features implemented |
|---|---|---|---|---|---|
| 1 | `trees_common.fxh` | 3499 | shared core | ~40 techniques (§2.1) + ~30 VS/PS entries | Everything: wind/bend apply, collisions, camera align/facing, LOD/LOD2, imposters, water reflection, alpha-clip/SSA/SSTAA, GBuffer packing, cascade+local shadows, entity select |
| 2 | `trees_windfuncs.fxh` | 502 | shared | functions only | Branch bend (pivot, length-preserving), 3 smoothed-triangle basis waves, stiffness `1-exp(-s)`, 4-corner temporal wind vector, SFX 3D wind field, soft clamp, underwater blend, debug colours |
| 3 | `trees_shared.h` | 22 | config header | - | `TREES_ENABLE_BRANCH_BEND_AND_TRI_WAVE_MICRO_MOVEMENTS`, `TREES_USE_ALPHA_CARD_ONLY_BENDING`, `TREES_USE_GLOBAL_STIFFNESS_RAW`, `TREES_NUMBER_OF_BASIS_WAVES 3`, `TREES_INCLUDE_SFX_WIND` |
| 4 | `trees.fx` | 23 | entry | inherits common | Base tree: `USE_ALPHACLIP_FADE` only |
| 5 | `trees_normal.fx` | 18 | entry | inherits common | + normal map |
| 6 | `trees_normal_spec.fx` | 18 | entry | inherits common | + normal map, specular |
| 7 | `trees_normal_diffspec.fx` | 20 | entry | inherits common | + normal map, specular, diffuse-as-spec |
| 8 | `trees_normal_spec_wind.fx` | 19 | entry | inherits common | + normal map, specular, `USE_WIND_DISPLACEMENT` (full branch bend + tri waves) |
| 9 | `trees_camera_aligned.fx` | 20 | entry | inherits common | camera-aligned (Z-up), normal, spec, double-sided shadow |
| 10 | `trees_camera_facing.fx` | 20 | entry | inherits common | camera-facing, normal, spec, double-sided shadow |
| 11 | `trees_normal_spec_camera_aligned.fx` | 22 | entry | inherits common | duplicate of #9 |
| 12 | `trees_normal_spec_camera_facing.fx` | 22 | entry | inherits common | duplicate of #10 |
| 13 | `trees_normal_spec_camera_aligned_tnt.fx` | 23 | entry | inherits common | #11 + palette tint |
| 14 | `trees_normal_spec_camera_facing_tnt.fx` | 23 | entry | inherits common | #12 + palette tint |
| 15 | `trees_normal_spec_tnt.fx` | 20 | entry | inherits common | normal, spec, palette tint |
| 16 | `trees_normal_diffspec_tnt.fx` | 21 | entry | inherits common | normal, diffspec, palette tint |
| 17 | `trees_tnt.fx` | 18 | entry | inherits common | palette tint + alpha-clip fade only |
| 18 | `trees_lod.fx` | 17 | entry | inherits common | `USE_INSTANCED` + `USE_TREE_LOD` (cross-poly) |
| 19 | `trees_lod_tnt.fx` | 23 | entry | inherits common | LOD + palette tint |
| 20 | `trees_lod2.fx` | 17 | entry | inherits common | `USE_TREE_LOD2` (billboard), double-sided shadow |
| 21 | `trees_lod2d.fx` | 24 | entry | inherits common | LOD2 for drawables + `MIPMAP_LOD_BIAS` (consoles -1.0, else 0) |
| 22 | `trees_shadow_proxy.fx` | 24 | entry | inherits common | `USE_SHADOW_PROXY_VS_INPUT`: position+texcoord only; `#error` if combined with spec/normal/camera/LOD/wind |
| 23 | `billboard_shared.fxh` | 180 | shared | `draw` | SpeedTree billboard: camera-vectors-as-normal/tangent, `PS_Textured_Billboard` with 0.392 alpha punch-through |
| 24 | `billboard_nobump.fx` | 800 | entry | `draw`, `deferred_draw`, `deferredalphaclip_draw`, `deferredsubsamplealpha_draw`, `blit_average` | Imposter billboards: 8-direction normal blend + 14-slice atlas decode, imposter shadow, blit-average normalisation |

### 1.2 Grass (14 files)

| # | File | L | Kind | Entries / techniques | Features |
|---|---|---|---|---|---|
| 25 | `grass.fx` | 1967 | entry/core | 18 techniques (§2.2) | Per-plant wind, ped+4-vehicle collision, LOD0/1/2, distance alpha fades, LOD2 billboard, shadow pass, GBuffer pack, fake-GBuffer blit |
| 26 | `grass_batch.fx` | 1505 | entry/core | 11 techniques + CS include | Batch instancing (SM4), CS cull output, terrain orient (slerp), wind bending, trail-map flatten, LOD fade/crossfade, collisions |
| 27 | `BatchCS.fxh` | 368 | compute | `BatchCull` (`cs_5_0`) | Per-instance frustum cull, LOD select, crossfade, compressed instance stream append, indirect args |
| 28 | `grass_fur.fx` | 1263 | entry/core | 3 techniques x 8 shell passes | 8-layer fur shells, per-layer height-map clip, stipple/dither alpha, feet collision, normal map, wetness |
| 29 | `grass_fur_lod.fx` | 911 | entry/core | 4 techniques | Fur LOD (LocTri planes), 8 shell passes, dithered pre-pass, ground/fur-param capture pass |
| 30 | `grass_fur_mask.fx` | 17 | variant | includes `grass_fur.fx` | `USE_GRASS_FUR_MASK` + `USE_GRASS_FUR_HF_DIFFUSE` (area diffuse) |
| 31 | `grass_fur_tnt.fx` | 14 | variant | includes `grass_fur.fx` | `USE_PALETTE_TINT` |
| 32 | `grass_camera_facing.fx` | 9 | variant | includes `grass.fx` | `USE_CAMERA_FACING` (binormal = centre) |
| 33 | `grass_camera_aligned.fx` | 10 | variant | includes `grass.fx` | `USE_CAMERA_ALIGNED` |
| 34 | `grass_batch_camera_facing.fx` | 9 | variant | includes `grass_batch.fx` | camera-facing batch |
| 35 | `grass_batch_camera_aligned.fx` | 9 | variant | includes `grass_batch.fx` | camera-aligned batch |
| 36 | `grass.fxh` | 40 | config | - | Instancing transport (texture vs constant buffer), `GRASS_INSTANCING_INSTANCE_SIZE 5`, `GRASS_INSTANCING_BUCKET_SIZE 256`, **explicit `RSG_PC && __D3D9` path** |
| 37 | `grass_globals.fxh` | 30 | shared cb | - | `bVehColl0..3Enabled`, `depthValueBias`, `gInstancingParams` |
| 38 | `grass_regs.h` | 97 | register map | - | VS c64-c102: transform, plant/ground colour, camera/player pos, LOD dims, collision, fade distances, um params, faked normal, terrain normal |

---

## 2. Technique / entry index

### 2.1 `trees_common.fxh` techniques (the whole tree family inherits these)

Deferred / cutout variants are emitted per `TREE_LOD` / `TREE_LOD2` / `SKINNED_TREES` /
`USE_PN_TRIANGLES` and per platform:

- `tool_draw` (`__MAX` only)
- `deferred_draw`, `deferred_drawskinned`, `deferred_draw_sm50`
- `deferredalphaclip_draw`, `deferredalphaclip_draw_SSTA` (macro `SSTA_TECHNIQUE`),
  `deferredalphaclip_drawskinned`, `deferredalphaclip_drawskinned_SSTA`,
  `deferredalphaclip_draw_sm50`
- `deferredsubsamplealpha_draw`, `deferredsubsamplealpha_drawskinned`,
  `deferredsubsamplealpha_draw_sm50`
- `deferredsubsamplealphaclip_draw`, `deferredsubsamplealphaclip_drawskinned`,
  `deferredsubsamplealphaclip_draw_sm50`
- `deferredsubsamplewritealpha_draw`, `deferredsubsamplewritealpha_drawskinned_SSTA`,
  `deferredsubsamplewritealpha_draw_sm50`
- Forward: `lightweight0_draw`, `lightweight4_draw`, `lightweight8_draw`, `draw`,
  `lightweightHighQuality0/4/8_draw`
- Water reflection: `waterreflection_draw`, `waterreflectionalphaclip_draw`
- Billboards: `imposter_draw`, `imposterdeferred_draw`, `impostershadow_draw`
- `SHADERTECHNIQUE_CASCADE_SHADOWS_TREE(VS_Cascade_PropFoliageLod2)` /
  `(VS_Cascade_Micromovments)`
- `SHADERTECHNIQUE_LOCAL_SHADOWS(VS_LinearDepth, VS_LinearDepth, PS_LinearDepth)`
- `SHADERTECHNIQUE_ENTITY_SELECT(...)` + `entityselect_draw_sm50`
- `#include "../../Debug/debug_overlay_tree.fxh"`

**Tree VS entries:** `VS_PropFoliageDeferred{,Internal,Simple}`, `VS_PropFoliageSkinDeferred`,
`VS_PropFoliageDeferredLod`, `VS_PropFoliageDeferredLod2`, `VS_PropFoliageDeferredImposter`,
`VS_PropFoliageImposter`, `VS_PropFoliage`, `VS_PropFoliageWaterReflection`,
`VS_PropFoliageWaterReflectionLod2`, `VS_Cascade_PropFoliageLod2`, `VS_Cascade_Micromovments`,
`VS_PropFoliageDeferred_PNTri` + `HS_*_PatchFunc` + `HS_*` + `DS_*`.

**Tree PS entries:** `PS_PropFoliageDeferred{N C}`, `PS_PropFoliageDeferred_AlphaClip{C,NC}`,
`PS_PropFoliageDeferredLod`, `PS_PropFoliageDeferredLod_AlphaClip`, `PS_PropFoliageDeferredLod_AlphaOnly`,
`PS_PropFoliageDeferredLod_SubSampleAlpha`, `PS_PropFoliageDeferredLod2{, _AlphaClip, _AlphaOnly, _SubSampleAlpha}`,
`PS_PropFoliageDeferredAlphaOnly{, _SSTA}`, `PS_PropFoliageDeferredSubSampleAlpha`,
`PS_PropFoliageImposter`, `PS_PropFoliageDeferredImposter`, `PS_PropFoliageImposterShadow`,
`PS_PropFoliageWaterReflection`, `PS_PropFoliage0`, `PS_MaxPropFoliage`.

### 2.2 `grass.fx` techniques (18)

`tool_draw`; `deferred_draw`; `deferredLOD0_draw` (+`_dbgdraw`);
`deferredLOD1_draw` (+`_dbgdraw`); `deferredLOD2_draw` (+`_dbgdraw`);
`deferredLOD0_drawshadow`, `deferredLOD1_drawshadow`, `deferredLOD2_drawshadow`;
`deferred_drawskinned`; `deferredalphaclip_draw`, `deferredalphaclip_drawskinned` (PS3);
forward `draw`; `unlit_draw`; `blitFakedGBuf`; `dummy`.

**Grass entries:** `VS_Transform_REC`, `VS_TransformLOD1_REC`, `VS_TransformLOD2_REC`,
`VS_Transform_REC_Shadow`, `VS_TransformLOD1_REC_Shadow`, `VS_TransformLOD2_REC_Shadow`,
`VS_Dummy`, `VS_MaxTransformUnlit`, `VS_blit`; `PS_TexturedUnlit`,
`PS_GrassDeferredTextured0`, `PS_DeferredTextured{,_Dbg}`, `PS_DeferredTexturedLOD{,_Dbg}`,
`PS_DeferredTextured_Shadow`, `PS_DeferredTexturedStd`, `PS_BlitFakedGbuf`.

### 2.3 `grass_batch.fx` techniques (11 + CS)

`tool_draw`; `deferred_draw`; `deferred_drawskinned`; `deferred2gbuff_draw`,
`deferred2gbuff_drawskinned`; `deferredalphaclip_draw`, `deferredalphaclip_drawskinned` (PS3);
`draw`; `unlit_draw`; `BatchCull` (from `BatchCS.fxh`); `SHADERTECHNIQUE_ENTITY_SELECT`,
`SHADERTECHNIQUE_CASCADE_SHADOWS_GRASS`.
Entries: `VS_Transform` / `VS_TransformInternal(bPlayerColl, bVehicleColl)`,
`VS_MaxTransformUnlit`, `VS_Cascade_Transform`; `PS_TexturedUnlit`,
`PS_GrassDeferredTextured0`, `PS_DeferredTextured{,Std,LOD}`.

### 2.4 Fur techniques

`grass_fur.fx`: `deferred_draw`, `deferredalphaclip_draw`, `deferredsubsamplealpha_draw` -
each 8 passes (p0-p7, one shell layer per pass) or 1 pass with GS.
`grass_fur_lod.fx`: `deferred_furgrasstriCombo` (8 passes), `furgrasstri_dithered`,
`deferred_draw` (ground), `deferredalphaclip_draw` (PS3).

### 2.5 Billboards

`billboard_shared.fxh`: `draw`. `billboard_nobump.fx`: `draw`, `deferred_draw`,
`deferredalphaclip_draw`, `deferredsubsamplealpha_draw`, `blit_average`.

---

## 3. Feature catalog and SM3.0 portability

Legend for **SM3.0**:
**YES** = plain ALU/tex, compiles to vs_3_0/ps_3_0 unchanged ·
**PARTIAL** = portable with a documented substitution ·
**NO** = needs SM4+/CS/GS/HS/DS or D3D10 semantics ·
**N/A** = deferred-GBuffer / platform plumbing with no meaning in our forward renderer.

### 3.1 Wind and bending

| Feature | Where | What it does | SM3.0 |
|---|---|---|---|
| Branch bend (pivot) | `trees_windfuncs.fxh:381-404`, `407-440` | Bends around `PivotHeight`, renormalises to keep original distance from pivot | **YES** - ALU only, ~30 instr |
| Stiffness curves | `trees_windfuncs.fxh:205-223` | `1-exp(-s)` trunk and phase stiffness from painted vcol.a | **YES** |
| 3 basis tri-waves | `trees_windfuncs.fxh:127-180` | `1-2|frac(x)-.5|` smoothed `t*t*(3-2t)`, summed over 3 waves, H/V amplitudes, phase from vcol.g | **YES** |
| Temporal wind vector | `trees_windfuncs.fxh:294-306` | Bilinear blend of 4 wind vectors from two smoothed triangle waves | **YES** |
| Soft clamp | `trees_windfuncs.fxh:346-360` | Saturating spring `zone*(1-exp(-k))+unrestricted`, `fselect_gt` | **YES** |
| SFX 3D wind field | `trees_windfuncs.fxh:309-338`, `24-33`, `55-68` | `tex3Dlod` of a 4^3 noise field over the entity AABB, phase-modulated | **PARTIAL** - `vs_3_0` VTF is capability-limited and 3D textures in VS are rare on D3D9 HW; procedural value noise or a 2D atlas is the fallback |
| Phase-based SFX modulation | `trees_windfuncs.fxh:325-338` | 3 triangle waves offset the field lookup + scale result | **YES** (same 3D caveat) |
| Underwater blend | `trees_windfuncs.fxh:284-288`, `trees_common.fxh:1194-1207` | Plane-distance blend between old micro-movements and new branch bend | **YES** |
| Alpha-card-only bending | `trees_windfuncs.fxh:467-498`, `trees_common.fxh:1131-1146` | Cheap variant: global stiffness, no pivot, only alpha cards move | **YES** |
| Grass per-plant sway | `grass.fx:682-697`, `grass_batch.fx:963-982` | `sin(timer*freq + phase)`, H/V amp from vcol.r / (1-vcol.b), phase vcol.g | **YES** |
| Grass wind bending (batch) | `grass_batch.fx:984-995` | Adds `gWindBendingGlobals.xy * bending` to the matrix row, seeded by instance position | **YES** |
| Trail-map flatten | `grass_batch.fx:786-814`, `930-961`, `1069-1071` | Samples a world-space trail map, flattens/kills wind inside tracks | **YES** (2D tex2Dlod) |
| Collision (ped + 4 vehicles) | `trees_common.fxh:1219-1343`; `grass.fx:583-741`; `grass_batch.fx:732-784`, `1014-1067` | Capsule/segment push-out, inner radius flattens grass, per-vertex `IN_Color1.b` scale | **YES** - pure ALU, 22-25 instr on 360 |

### 3.2 Alpha, cutout and transparency

| Feature | Where | What it does | SM3.0 |
|---|---|---|---|
| Alpha clip + fade discard | `trees_common.fxh:2079-2111`, `grass.fx:1466-1490` | `FadeDiscardOptional` (global fade), then `a <= AlphaTest` discard | **YES** (`discard` exists in ps_3_0) |
| Alpha-clip fade | every entry via `USE_ALPHACLIP_FADE` | Enables `ALPHA_CLIP` unless Orbis/Durango | **YES** |
| SSTAA 4x coverage | `trees_common.fxh:1802-1899` | 4 sub-samples along ddx/ddy -> 4-bit coverage; `convertAlphaToCoverage(a)=a*2` on SM4 | **PARTIAL** - ddx/ddy and tex2D are SM3.0, but the coverage output needs alpha-to-coverage (a D3D10+ blend state; D3D9 only has FFP alpha test + MSAA) and `EvaluateAttributeAtSample` is SM4 |
| SSA (sub-sample alpha) | `trees_common.fxh:2220-2241`, `2321-2335`; `grass.fx` | Discards by `SSAIsOpaquePixelFrac`, rescales alpha into `treeAlphaRange (0.1,0.75)` | **PARTIAL** - depends on `SSAIsOpaquePixelFrac` (depth-buffer read / MSAA sample position); a stipple texture is the D3D9 substitute |
| Stipple / AlphaToMask | `grass.fx:359-396`, `1442-1490`; `grass_fur.fx:751-779` | 64x64 (or 128x128) stipple atlas indexed by alpha + screen pos - PS3 has no alpha test in MRT mode | **YES** - plain tex2D |
| Randomized dither | `trees_common.fxh:2071-2078` | `treeAlphaRange` + SSA check | **PARTIAL** (same SSA dependency) |
| Distance alpha fades (grass LOD0/1/2) | `grass.fx:743-763`, `841-861`, `982-1006` | Squared XY distance, linear coefficients from c84/c85/c86/c89, near*far product | **YES** |
| Alpha-only prepass | `trees_common.fxh:2206-2219`, `2285-2288`; `grass.fx` `blitFakedGBuf` | Writes alpha to a buffer for the later SSA resolve | **YES** |
| Deferred alpha packing | `trees_common.fxh:1947-2040` | Packs albedo/alpha, normal, spec, AO, shadow into 4 MRT targets | **N/A** (D3D9 can do 4 MRT, but SA is forward) |

### 3.3 Lighting

| Feature | Where | What it does | SM3.0 |
|---|---|---|---|
| GBuffer material bits | `trees_common.fxh:2018-2037`, `grass.fx:1371-1401` | col1.a tree material bit, col3 ambient scales, `sqrt(x*0.5)` AO encode | **N/A** |
| Specular packing | `trees_common.fxh:1984-2008`, `2145-2151` | `spI = intensity*4`, `spE = sqrt(exponent/512)`, Fresnel | **YES** as plain math (we already upload spec) |
| Palette tint | `trees_common.fxh:1393-1411`, `1642-1650` | `UnpackTintPalette(IN.Specular)` per tree | **YES** |
| UseTreeNormals | `trees_common.fxh:456-467`, `1376-1379` | `lerp((0,0,1), normal, slider)` | **YES** |
| Self-shadow term | `trees_common.fxh:469-476` | Per-vertex shadow scalar into GBuffer | **YES** as scalar |
| Water-reflection lighting | `trees_common.fxh:2746-2806` | Full forward lighting path `calculateForwardLighting_WaterReflection`, fog lerp | **N/A** (RAGE forward path; heavy) |
| Imposter lighting | `trees_common.fxh:2399-2621` | 14-direction normal LUT selection by dominant normal, atlas decode | **YES** (pure ALU + tex2D, ~200 instr - see §4) |

### 3.3b Billboarding / orientation

| Feature | Where | What it does | SM3.0 |
|---|---|---|---|
| Camera-facing | `trees_common.fxh:84-95`, `1358-1360`; `grass.fx:67-79`, `674-677`; variants #9/#10/#32/#33 | `ApplyCameraAlignment(pos, normal, RelativeCentre)` - TANGENT1 carries the centre | **YES** |
| Camera-aligned (Z-up) | same | Aligns to view but keeps world Z up | **YES** |
| LOD2 split-texture billboard | `trees_common.fxh:1668-1749` | Reconstructs the quad from UVs, `treeLod2Width/Height`, camera-aligned vs axis-aligned lerp by `TexCoord3.x`, lower half of the texture | **YES** |
| SpeedTree billboard | `billboard_shared.fxh:120-168` | normal/tangent := camera basis, alpha punch at 0.392 | **YES** |
| Imposter atlas | `billboard_nobump.fx:367-435`, `538-595` | 8 octagon normals blended, 16-slice atlas, normalisation of the 3 strongest slices | **YES** |

### 3.4 LOD

| Feature | Where | What it does | SM3.0 |
|---|---|---|---|
| `TREE_LOD` cross-poly | `trees_common.fxh:36-40`, `trees_lod.fx`, `trees_lod_tnt.fx` | Cheaper cross-poly trees, AO in vcol.rg | **YES** |
| `TREE_LOD2` billboard | `trees_common.fxh:42-52`, `1668-1749`, `2249-2303`; `trees_lod2.fx`, `trees_lod2d.fx` | Billboard tree, `TREE_LOD2_DRAWABLE` for drawable LODs, mip bias | **YES** |
| Imposter | `trees_common.fxh:1755-1786`, `2399-2621`; `billboard_nobump.fx` | Baked 14-view imposter + normal atlas | **YES** (needs an offline baker) |
| Grass LOD0/1/2 | `grass.fx:647-1006` | LOD0 full wind+coll+fade; LOD1 no wind/coll, near/far fade; LOD2 camera-aligned billboard with split texture + fake ground blend | **YES** |
| Instanced tree LOD | `trees_common.fxh:13-15`, `147-158`, `996-1022` | Per-instance matrix + alpha + ambient in a paged CB (`NUM_CONSTS_PER_INSTANCE 5`) | **NO** as written (`SV_InstanceID`, paged DX10 CB) / **PARTIAL** via D3D9 `SetStreamSourceFreq` |
| Grass batch LOD crossfade | `grass_batch.fx:816-833`; `BatchCS.fxh:63-158` | Per-instance LOD level, two-step crossfade, dither fade | **NO** (CS) / the fade math itself is **YES** |

### 3.5 Tessellation and geometry amplification

| Feature | Where | What it does | SM3.0 |
|---|---|---|---|
| PN-triangle tessellation | `trees_common.fxh:1496-1599`, `deferred_*_sm50` techniques | VS->HS patch info->DS evaluate, frustum+backface cull in HS, `maxtessfactor 15` | **NO** - hull/domain shaders are SM5/D3D11 only |
| Fur geometry shader | `grass_fur.fx:15`, `572-625`, `988-1087` | GS expands one triangle into 8 shells (24 verts) | **NO** - no geometry shader in D3D9; the **multi-pass** path (8 passes) is **YES** |

### 3.6 Async / compute

| Feature | Where | What it does | SM3.0 |
|---|---|---|---|
| Grass batch cull CS | `BatchCS.fxh:241-368` | Frustum cull, LOD select, crossfade, append to UAV, indirect args | **NO** - no CS/UAV/indirect draw in D3D9 |
| Instance data packing | `BatchCS.fxh:161-224` | Bit-packed positions/normals/colours (`<<`, `&`, `|`) | **NO** in ps_3_0/vs_3_0 (no integer bit ops); **YES** via float math |
| `UnpackColour` | `grass.fx:469-499` | `asuint` + shifts (branch 1) or `modf` (branch 0) | **PARTIAL** - only the `modf` branch compiles on SM3.0 |

### 3.7 Shadows, skinning, misc

| Feature | Where | What it does | SM3.0 |
|---|---|---|---|
| Cascade shadows for foliage | `trees_common.fxh:3391-3463`; `SHADERTECHNIQUE_CASCADE_SHADOWS_*` | LOD2 billboard or branch-bent shadow VS | **YES** (VS only) |
| Local shadows | `trees_common.fxh:3466-3468` | `VS_LinearDepth`/`PS_LinearDepth` on PC/Orbis | **YES** |
| Skinned trees | `trees_common.fxh:54-57`, `1454-1481` | `#include Util/skin.fxh`, `NO_SKINNING` when LOD | **NO** - vs_3_0 has 0 bones; D3D9 skinning needs vs_3_0 only if palettes fit c0..c255 (feasible but heavy) |
| Shadow proxy | `trees_shadow_proxy.fx`, `trees_common.fxh:128-137` | Position+UV-only VS for distant tree shadows | **YES** |
| Grass shadow pass | `grass.fx:1055-1252` | Depth-bias by camera distance, wind, collisions | **YES** |
| Feet collision (fur) | `grass_fur.fx:806-826`; `grass_fur_lod.fx:528-546` | Player foot spheres displace the fur UVs | **YES** |
| Terrain orientation | `grass_batch.fx:890-918` | Unpack DXT normal, `rageSlerp` from up, rotation matrix | **YES** |
| Entity select / debug overlay | `trees_common.fxh:3470-3494`; `grass_batch.fx:1497-1500` | Picking IDs | **PARTIAL** (needs our own ID buffer) |

---

## 4. What is genuinely SM3.0 portable, ranked

1. **Camera-facing / camera-aligned quads** - pure VS math, already used by RAGE on
   win32_30. Cheapest real win.
2. **Grass LOD chain + VS distance fades** - all scalar math; the only hard part is
   authoring the LOD1/LOD2 meshes and the split-texture billboard atlas.
3. **Per-vertex branch bend + 3 smoothed triangle waves** - ALU only (already
   VEG-01 in the O6 consolidation). Instruction budget: RAGE ran it on 360/PS3.
4. **Soft clamp / stiffness curves** - a few instructions.
5. **Fur shells, multi-pass variant** - RAGE shipped the 8-pass version on 360/PS3.
   Cost is fill-rate x8, but each pass is a simple normal-mapped cutout.
6. **Imposter atlas** - the runtime is plain ALU/tex2D; the cost is the offline baker.
7. **SFX 3D wind field** - only the `tex3Dlod` in VS is questionable; the rest is ALU.
8. **Palette tint, UseTreeNormals, self-shadow scalar, stipple alpha** - trivial.

Not portable at all: **PN triangles (HS/DS)**, **fur GS**, **batch compute cull**,
**DX10 paged constant buffers**, **SV_InstanceID instancing as written**,
**integer bit packing**, **SSTAA coverage output**, **skinned trees**.

---

## 5. Candidate matrix rows (5)

Format: `id | feature | RAGE | CE | ours | verdict | effort`
(effort S < 1 day, M 1-3 days, L > 3 days). Continues the `VEG-nn` numbering from
`docs/reports/veg-O6-prior.md` (VEG-01..05) so the rows are distinct.
CE column is sourced from `docs/reports/cryengine-vegetation-terrain.md`;
"none documented" = no analogue in that report.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| VEG-06 | Camera-facing / camera-aligned foliage quads | `ApplyCameraAlignment(pos, normal, centre)`; centre in TANGENT1; separate facing and Z-up-aligned variants for trees and grass (`trees_common.fxh:84-95, 1358-1360`; `grass.fx:67-79, 674-677`; variants `trees_camera_facing.fx`, `grass_camera_aligned.fx`) | none documented at shader level (CE vegetation is object-space) | Static authored quads; no billboard VS. Grass only bends its matrix (`PC_GrassRenderer.cpp:498-513`) | **PORT** - pure vs_3_0 ALU, RAGE itself compiled it for win32_30; needs a per-vertex centre channel (we have spare vertex data) | S |
| VEG-07 | Grass LOD0/1/2 chain + VS distance alpha fades + LOD2 split-texture billboard | 3 LOD tiers with linear near/far fade coefficients in c84-c89; LOD2 reconstructs a camera-aligned quad from UVs and samples the lower half of a split texture with a fake ground-blend (`grass.fx:743-763, 841-861, 902-1006`) | object-manager LOD only, no shader LOD chain (`Vegetation.cpp:777-789`) | No LOD chain, no billboard: one model per plant, `RpAtomicRender` per plant (`rage-vegetation-terrain.md:259`) | **PORT** - all scalar math, SM3.0-safe; the work is content (LOD meshes + atlas), not shader complexity | M |
| VEG-08 | Fur-shell grass (8 shell layers, per-layer height clip) | 8-pass shells, each pushed along the normal by `furStep*layer`, alpha from a combo height map, per-layer clip + stipple dither, feet collision, normal map (`grass_fur.fx:153-234, 259-343, 401-529, 786-985`; `grass_fur_lod.fx:144-349`) | none documented | None - grass is a single quad layer | **PORT (multi-pass only)** - the GS variant is SM5; the 8-pass variant shipped on 360/PS3, so each pass is SM3.0. Fill-rate heavy: gate behind a quality setting | M-L |
| VEG-09 | Baked tree imposter with normal atlas | 8 octagon normals -> 16-slice atlas decode -> weighted normal, plus imposter shadow and a blit-average pass to normalise the atlas (`billboard_nobump.fx:367-435, 538-595, 635-716`; `trees_common.fxh:2399-2621`) | none documented | None; distant trees are full models or plain LOD | **PORT** - runtime is ALU + tex2D only; the real cost is an offline imposter baker for SA's tree models | M-L |
| VEG-10 | 3D SFX wind field with phase modulation | `tex3Dlod` of a 4^3 noise field over the entity AABB, offset by 3 smoothed triangle waves, scaled by a value-modulation term (`trees_windfuncs.fxh:309-338, 55-68`) | per-object `GetWind(bbox)` (`3dEngine.cpp:3386`) | Single global wind scalar + per-atomic seed | **PARTIAL** - vs_3_0 VTF with 3D textures is not dependable on D3D9 HW; substitute procedural value noise (`WindHash.hlsl:27-45` already exists) or a 2D atlas, or evaluate the field on the CPU | M |

---

Fix type: veg-inventory | Lane V1 | Read-only | Files: docs/reports/veg-V1-inventory.md
