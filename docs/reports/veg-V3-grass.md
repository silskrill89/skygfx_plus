# RAGE grass rendering - port notes (lane V3)

Read-only source survey. No code was modified for this report.

## Sources read

RAGE (GTA V source, `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng`):

- `game/shader_source/Vegetation/Grass/`: `grass.fx` (1967 L), `grass_batch.fx` (1505 L),
  `grass_fur.fx` (1263 L), `BatchCS.fxh` (368 L), `grass.fxh`, `grass_globals.fxh`, `grass_regs.h`
- `game/shader_source/Util/BatchInstancing.fxh` (142 L)
- `game/renderer/PlantsGrassRenderer.h` (1174 L), `PlantsGrassRenderer.cpp` (5760 L),
  `PlantsMgr.h`, `PlantsGrassRendererSwitches.h`
- `game/shaders/CustomShaderEffectGrass.h`
- `game/shader_source/Vegetation/Trees/trees_common.fxh` (only to confirm where tessellation lives)

Ours:

- `src/render/PC_GrassRenderer.cpp` (738 L), `src/render/PC_GrassRenderer.h`,
  `src/render/GrassSystem.h`, `src/render/PC_PlantsMgr.h`, `src/render/PC_PlantsMgr_overlay.cpp`
- `src/core/main.cpp:743` (`grassRenderCallback`), `:1444-1466` (grass PS + callback install)

Sequence of the RAGE grass stack: `CPlantMgr` places plant triangles, `CGrassRenderer`
turns them into per-plant instances, the grass shaders draw them. RAGE has two shader
families: `grass.fx` (procedural plants) and `grass_batch.fx` (grass batch entities).
They share the same instance layout and bend math.

---

## 1. What RAGE does

### 1.1 Instancing method

**SM4+ (PC D3D11 / Durango / Orbis): hardware instancing of one plant mesh.**

- Instance transport is a **constant buffer**, not a texture. `grass.fxh:10-35`:
  `GRASS_INSTANCING_TRANSPORT_TEXTURE` is hard-zero (`0 && ...`), the constant-buffer
  path is enabled for PC-D3D11/Durango/Orbis only. On `win32_30` (D3D9) neither is on,
  so `GRASS_INSTANCING` is 0 - **RAGE's own D3D9 path is not instanced**.
- Instance size is **5 vec4s** (`grass.fxh:8`): a 4x4 plant matrix plus one vec4 of
  params, carried in a paged CB of 256 instances (`grass.fx:297-302`, `grass.fxh:32`).
- `GetGrassInstanceData` (`grass.fx:501-534`) unpacks: `row0.w` = plant colour (packed
  RGBA8), `row1.w` = ground colour + ambient scale, `row2.w`/`row3.w` = collision
  params. So a single 4x4+1 block carries transform, tint, ground blend, ambient and
  collision data.
- The batch path (`grass_batch.fx`) adds a **second, shared stream**: raw instance data
  is 4 u32 (`BatchInstancing.fxh:18-24` - pos xy u16, pos z u16 + normal xy u8,
  colour rgb + scale u8, ao u8) and a shared `BatchGlobalData` of 3 float4 (rotation
  basis rows + random seed in `worldMatA.w`, shared by 8 instances,
  `BatchInstancing.fxh:2-3,42-47`).
- Draw: `DrawInstancedIndexedPrimitive`, one draw per geometry+texture bucket
  (`PlantsGrassRenderer.cpp:5255-5307`, `:5408-5446`). Bucket capacity is 256 instances
  (`grass.fxh:32`), or 16/24 per LOD bucket for LOD2 (`PlantsGrassRenderer.h:267-272`).

**D3D9 / SM3.0 (the relevant baseline for us): no instancing at all.**

- The plant matrix arrives as plain VS constants `c64-c67`, plant colour `c68`,
  ground colour `c69` (`grass_regs.h:15-20`), and each plant is a separate
  `DrawIndexedPrimitive` (`PlantsGrassRenderer.cpp:4205-4222`, `:4436-4453`;
  LOD2 billboards are 4-vertex quad draws, `:4682-4697`).
- The D3D9 comment in `grass.fxh:28-31` says the bucket size is "deflated to keep the
  win32_30 version compiling" - Rockstar kept SM3.0 as a fallback, not a target.

**Compute culling** (`BatchCS.fxh:241-360`) runs only on D3D11/Durango/Orbis
(`BatchInstancing.fxh:4`): frustum test against per-instance AABB, scale fade, LOD
selection and crossfade, optional instance skip mask, and appends into per-LOD visible
buffers feeding indirect draws. It does not exist on D3D9.

### 1.2 Per-vertex bend for grass

Two independent layers:

1. **Per-vertex micro-movement** (both shader families): `grass.fx:682-697`,
   `grass_batch.fx:963-982`. A sine displacement is added to the local vertex before
   the instance transform:
   - amplitude from **vertex colour**: `red0` = horizontal scale, `blue0` = inverse
     vertical scale, `green0` = phase (0-1 -> 0..2pi);
   - global scale/frequency from `uMovementParams` (c87, default 0.05/0.05/0.2125 Hz,
     `grass.fx:216-228`), time from `fadeAlphaDistUmTimer.z` (c84).
   This is per-vertex and artist-weighted, but not height-weighted - the weights are
   painted.

2. **Per-instance wind shear**: the Z row of the instance matrix is tilted.
   - CPU, non-batch path: `plantMatrix.c.x/y = bending * globalWind.xy * rand(-1,1)`,
     `bending = (1 + var*rand01) * bend_scale` (`PlantsGrassRenderer.cpp:2967-2973`).
   - GPU, batch path: `worldMtx[2].xy = gWindBendingGlobals.xy * bending`, per-instance
     seed from `cos(dot(translation,translation))` (`grass_batch.fx:984-995`).

Because it is a matrix row, the shear is proportional to local height (`x += at.x * z`),
i.e. a real bend, but the row is never renormalised - the plant stretches by
`sqrt(1 + bend^2)`. CryEngine's `_MainBending` does normalise
(`ModificatorVT.cfi:722-742` per the CE7 lane report: `vPos = normalize(vNewPos)*fLength`).

Also in the VS: terrain orientation (per-instance 2-byte normal, slerp from +Z by
`gOrientToTerrain`, `grass_batch.fx:910-918`), player-sphere and up-to-4-vehicle-capsule
collision (`grass.fx:583-635`, `:704-741`), and per-instance rotation from the shared
basis.

### 1.3 Density and fade

- Density is authored upstream: `CPlantMgr` generates plants per collision triangle
  (`PPTriPlant::num_plants`, `PlantsGrassRenderer.h:38-110`); the 2-bit per-triangle
  density weight lives in `CPlantLocTri` (`PlantsMgr.h:1145-1212`).
- Per-instance scale: `perInstScale` from `color_scale.w` mapped through `gScaleRange`,
  plus a random +/- from the shared seed, times a fade (`grass_batch.fx:899-906`).
- Fade is a noise-modulated per-instance function of camera distance
  (`BatchCS.fxh:141-158`): `sin(position.xy*tile)` hashed with the instance index,
  raised to `gLodFadePower`, preserving nearby instances and fading a random subset
  at the boundary - not a hard ring.
- Three LOD bands, values from `PlantsMgr.h:111-140`:
  LOD0 fade 22-32 (cull 32), LOD1 15-25 near / 40-55 far, LOD2 30-45 near / 65-85 far
  (+ `CPLANT_INCREASE_DIST` for the far variant).
- LOD crossfade: two-step crossfade across adjacent LOD buckets
  (`BatchCS.fxh:61,283-331`), alpha carried as 8 bits in `BatchCSInstanceData`.
- LOD2 is a camera-facing billboard rebuilt from UV in the VS
  (`grass.fx:920-948`), with its own width/height and far-fade flag (c82).

### 1.4 Shadow interaction

- **Receiving**: on in `grass.fx:56-62` (`SHADOW_RECEIVING 1`, cascade shadow includes).
  Grass is drawn into the deferred G-buffer with a world normal, plant AO and a
  self-shadow term (`grass.fx:1335-1404`); `OUT.col1.a = 1` marks the grass material bit
  for the foliage lighting pass (`:1374`). Shadow falloff is packed into `col3.a`
  (`:1401`).
- **Casting**: gated to SM4+ (`PLANTS_CAST_SHADOWS (1 && (__SHADERMODEL >= 40))`,
  `grass.fx:37`, `grass_batch.fx:53`), even though the PC renderer switch says yes
  (`PlantsGrassRendererSwitches.h:9-13`). The shadow VS (`grass.fx:1055-1150`)
  replays micro-movement + wind + collisions so the shadow matches the lit plant,
  shrinks the mesh with distance (`k = dSqr*bias.z + bias.w`, `:1072-1078`) and applies
  a depth bias (`:1147-1149`). Batch shadow VS: `grass_batch.fx:1162-1173`.

### 1.5 Tessellation usage

**None in grass.** No hull/domain shader exists anywhere under `Vegetation/Grass/`
(grep for `hull|domain|tessell` returns only `BatchCS.fxh` compute-shader text).
Grass density is achieved by many instances and LOD2 billboards, and the fur-grass
variant (`grass_fur.fx`) uses up to 8 shell layers extruded along the normal
(`:154-157`, `:259-263`), not tessellation. Tessellation in RAGE vegetation exists only
for trees (`trees_common.fxh:1549-1554`, `HS_PropFoliageDeferred_PNTri` at `:2940`).

---

## 2. What is SM3.0 portable

| RAGE feature | Portable to vs_3_0/ps_3_0? | How it maps | Constraint |
|---|---|---|---|
| Per-instance 4x4 + params (5 vec4) | Yes, as constants | We already upload a frame matrix per plant; pack params in unused rows or in c registers | vs_3_0 has 256 float constants total; RW reserves most of the low bank (our PBR shaders use c112+) |
| `SV_InstanceID` / instanced buckets | No as written | D3D9 instancing exists on vs_3_0 via `SetStreamSourceFreq`, but needs a custom draw path, not `RpAtomicRender` | RW 3.6 pipeline has no instance stream; bucket transport (paged CB) has no D3D9 equivalent |
| Vertex-colour weighted micro-movement | Yes | `sin()` + vertex colour inputs in a vs_3_0 grass VS | Requires plant geometry to carry COLOR0/COLOR1; must be checked on the 8 SA plant atomics before planning |
| Per-instance wind shear + phase | Yes | Already CPU-side in our matrix write; add per-instance phase from position hash | Matrix row must be renormalised to avoid stretch |
| Terrain-normal orientation | Yes | Build the 3x3 basis from `cross(V2-V1, V3-V1)` before scaling | Degenerate triangles need an epsilon guard (project rule) |
| Player/vehicle collision | Yes | Pure dot/saturate math; either CPU per plant or VS constants | 4 capsules + sphere = ~20 constants if done in VS |
| Alpha fade by distance | Yes | We already do it CPU-side; could move to PS with camera pos | ps_3_0 has enough constants; keep squared-distance test |
| LOD crossfade / noise fade | Yes | CPU-side model-set selection + alpha; no CS needed | The 3-LOD split needs 3 model sets per texture, which SA does not have (SA's 4 models per set are variants, not LODs) |
| Compute culling | No | CPU culling already exists in `CPlantMgr` / `CGrassRenderer` | vs_3_0/ps_3_0 only |
| Deferred G-buffer output | No | We are forward-rendered (RW 3.6) | Different architecture |
| Cascade shadow receive | No | No sun shadow map in our grass path (see `docs/reports/rage-shadow-model.md`) | Requires the shadow-map project first |
| Shadow cast (grass VS replay) | Moot | RAGE itself disables it below SM4 (`grass.fx:37`) | - |
| Alpha-to-coverage MSAA | No | SA device/context does not run MSAA | - |
| Fur shells | Technically yes | Multi-pass shells with per-layer alpha clip | Fill-rate and pass count; out of scope for grass |
| Tessellation | Nothing to port | RAGE does not tessellate grass | - |

Also portable for free: RAGE packs plant colour and ground colour into matrix `.w`
components (`grass.fx:523-533`) - the same trick lets us carry tint/ambient through one
matrix write without extra constants.

---

## 3. How it could ride our existing atomic framework

### What the framework does today (`PC_GrassRenderer.cpp:273-532`)

Per TriPlant: pick the `RpAtomic` by `model_id` (`:328-336`), update the material
colour/texture only when it changed (`:390-401`), then per plant:

- sample a point in the triangle (`:414-417`),
- near/far cull with squared distance (`:419-447`, `:454-460`),
- write the frame matrix directly: identity basis + plant position (`:462-479`),
- scale XY/Z with per-plant random variation (`:486-495`),
- wind shear `at.x/at.y = bending` (`:498-513`),
- `RwMatrixUpdate` + `RpAtomicRender` (`:515-518`),
- one matrix restore per TriPlant (`:522-526`).

`GrassSystem.h:17-39` documents the deliberate decision not to bypass
`RpAtomicRender`, because the grass render callback in `main.cpp:743` does the shader
and render-state setup. `main.cpp:1444-1454` already binds a custom **pixel** shader
(`IDR_GRASSPS`, `resources/resource.h:4`), and `main.cpp:1464-1466` installs the
callback on the 8 plant atomics.

### Where RAGE can attach without new architecture

1. **Matrix stage (cheap, no new shader).** `DrawTriPlants` is the exact analogue of
   RAGE's D3D9 per-plant path (`PlantsGrassRenderer.cpp:4205-4222`): matrix + colour +
   one indexed draw. Porting RAGE's matrix-space features here is a pure local change:
   - terrain basis from the TriPlant triangle (RAGE: `grass_batch.fx:910-918`);
   - renormalise the sheared Z row (RAGE/CE both bend, CE renormalises);
   - per-instance wind phase from `(posPlant.x, posPlant.y)` hash instead of the shared
     `m_windBending` only;
   - player-sphere / vehicle-capsule displacement of the matrix position or basis
     (RAGE: `grass.fx:583-635` geometry; we can do the same on the CPU with the
     already-available `m_vecCameraPos` and the game's player/vehicle positions).
   All of this keeps `RpAtomicRender` and its state setup intact.

2. **Vertex stage (medium, one new vs_3_0).** Add a grass VS next to the existing grass
   PS (same callback bind pattern as `main.cpp:749-752`). The VS would read the world
   matrix RW already uploads, plus our own constants (camera pos, um params, fade
   params, collision capsules) and implement RAGE's `grass.fx:682-697`
   micro-movement and `:704-741` collision per vertex. Blocker to check first: whether
   the plant atomics have vertex colours (`red0/green0/blue0` are the bend weights in
   RAGE). If they do not, the weights can only come from local height/UV, a weaker
   approximation.

3. **Draw stage (large, optional).** True batching - group plants by model+texture,
   one dynamic VB, one draw per bucket. Two implementations exist on vs_3_0:
   (a) `SetStreamSourceFreq` instancing with per-instance matrix/params in stream 1,
   (b) CPU-transform into a big dynamic VB. Both require leaving `RpAtomicRender` for
   the batched portion and re-creating its state setup; `GrassSystem.h:31-39` explains
   why that was avoided. Note RAGE itself does not do this on D3D9 either, so this is
   an *ahead of RAGE-D3D9* move, not a parity move. The project already does raw
   `RwD3D9DrawIndexedPrimitive` draws elsewhere (e.g. `src/render/neoWaterdrops.cpp:740`),
   so it is technically possible.

4. **Data plumbing.** Our `PPTriPlant` (`PC_PlantsMgr.h:119`) carries no ground colour,
   loctri normal, um params or collision params, while RAGE's carries all of them
   (`PlantsGrassRenderer.h:38-110`). Terrain normal can be recomputed from V1/V2/V3;
   ground colour has no source in our `CPlantLocTri` (only `m_nLighting`,
   `PC_PlantsMgr.h:208-245`), so RAGE's ground-colour blend cannot be ported without
   new game data.

5. **Density/fade.** Our near/far fade (`PC_GrassRenderer.cpp:300-372`) is the same
   linear-distance idea as RAGE's LOD0 band, just single-band. A second band with a
   per-plant noise offset would mimic RAGE's `ComputeLodFade` without any LOD model
   sets; real LOD needs extra model sets that SA does not ship.

---

## 4. Candidate matrix rows

`id | feature | RAGE | CE | ours | verdict | effort`

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| V3-1 | Terrain-normal orientation | Per-instance 2-byte normal, z-up slerp by `gOrientToTerrain` (`grass_batch.fx:910-918`) | n/v (CE7 lane did not cover) | Identity basis, no orientation (`PC_GrassRenderer.cpp:469-479`) | PORT | S - compute triangle normal, build basis, epsilon guard |
| V3-2 | Wind bend quality (phase, length) | Per-instance seed/phase, matrix-row shear (`grass_batch.fx:984-995`, CPU `PlantsGrassRenderer.cpp:2967-2973`) | `_MainBending` renormalises length (`ModificatorVT.cfi:722-742`, per CE7) | `at.xy` shear, no phase, row not renormalised (`PC_GrassRenderer.cpp:498-513`) | PARTIAL - cheap wins now | S - hash phase + normalise row |
| V3-3 | Per-vertex micro-movement | Vertex-colour weighted sine, painted amp/phase (`grass.fx:682-697`) | Per-vertex detail bending, 4 triangle waves, painted masks (`ModificatorVT.cfi:754-793`, per CE7) | Rigid matrix shear only (`:498-513`) | PORT via new vs_3_0 | M - needs grass VS + vertex-colour check |
| V3-4 | Player/vehicle collision deformation | Sphere + 4 vehicle capsules in VS (`grass.fx:583-635`, `:704-741`) | n/v | None | PORT (CPU first) | S - pure dot/saturate per plant |
| V3-5 | Instanced batch draw | SM4+: 256-instance CB buckets + CS cull (`BatchCS.fxh:241-360`); D3D9: per-plant draw (`PlantsGrassRenderer.cpp:4205-4222`) | n/v (instancing not covered by CE7 lane) | Per-plant `RpAtomicRender` (`PC_GrassRenderer.cpp:412-520`) | DEFER - parity with RAGE-D3D9 already | L - dynamic VB + stream freq or CPU transform, bypasses `RpAtomicRender` |

Free extras not in the table: renormalising the wind row is a one-line fix (fold into
V3-2); shadow cast/receive is **SKIP** until a sun shadow map exists (RAGE itself gates
grass shadows to SM4+, `grass.fx:37`); tessellation is a **no-op** - RAGE does not
tessellate grass (PN-tri hull only in `trees_common.fxh:1549-1554`).
