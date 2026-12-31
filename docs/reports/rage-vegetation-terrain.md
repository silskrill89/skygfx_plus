# RAGE vegetation + terrain model - port notes (lane RGV7)

Sources read (real GTA V shader source, on disk):

- `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\Vegetation\Trees\` (38 files: `trees_common.fxh` 3499 L, `trees_windfuncs.fxh` 502 L, `trees_shared.h`, `trees.fx`, LOD/2D/normal/spec variants)
- `...\Vegetation\Grass\` (14 files: `grass.fx` 1967 L, `grass.fxh`, `grass_globals.fxh`, `grass_regs.h`, `BatchCS.fxh` 368 L, fur/batch/camera variants)
- `...\Terrain\` (37 files: `Terrain.fxh` 791 L, `terrain_cb_common.fxh` 3956 L, `terrain_cb_switches.fxh`, `terrain_cb_tessellation_funcs.fxh` 279 L, 33 `terrain_cb_*` entry variants)

Ours (compared against):

- `src/render/treeWind.cpp` (242 L) / `treeWind.h`, `src/render/motion_fx.cpp` / `motion_fx.h`
- `shaders/ps/TreeAlpha.hlsl` (139 L)
- `shaders/vs/ps2BuildingWindVS.hlsl`, `shaders/vs/xboxBuildingWindVS.hlsl`, `shaders/include/WindHash.hlsl`
- `src/render/PC_GrassRenderer.cpp` (738 L) / `.h`, `src/render/GrassSystem.h`, `src/render/PC_PlantsMgr.cpp`, `src/core/main.cpp:742 grassRenderCallback`
- `shaders/buildingPipePS.hlsl:197 main_terrainSplat`

Note on "motionOfx": there is no file by that name in this checkout. The motion
family is `motion_fx.cpp/.h` (parent) with the wind child folded in - the wind
field/lean math lives in `motion_fx.cpp:166-205` (`treeWind_computeLean`), and
`treeWind.cpp` only holds the alpha/profile half.

---

## 1. RAGE model summary

### 1.1 Tree wind - two generations coexisting in one file

`trees_common.fxh:106-110` picks the modern path (`WIND_DISPLACEMENT`) when
`TREES_ENABLE_BRANCH_BEND_AND_TRI_WAVE_MICRO_MOVEMENTS` (`trees_shared.h:8`).
The old path is kept for low-quality/platform variants.

**Vertex-painted wind data (the core idea).** Every tree vertex carries its wind
parameters in the vertex colour (legacy `Diffuse`, modern `IN_Color0`):

| channel | meaning |
|---|---|
| r | horizontal movement amplitude (0..1) |
| g | per-vertex phase 0..1 |
| b | vertical movement amplitude (0..1) |
| a | branch stiffness 0..1 (modern path only) |

`ComputeMicromovement` (`trees_windfuncs.fxh:154-180`):
`umScaleH=color0.r`, `umScaleV=color0.b`,
`umArgPhase = abs(color0.g + triuMovement_GlobalPhaseShift)`, and the phase is
shared through `triuMovement_GlobalPhaseShift` = `branchBendEtc_WindVector[3].w`
(`:46`), fed from `umGlobalPhaseShift` = `c218.w` (`trees_common.fxh:202-204`).
The displacement is applied along the model-space normal
(`normalToUse = sign(n.z)*n`), horizontal in xy and vertical in z.

**Three basis waves.** `TREES_NUMBER_OF_BASIS_WAVES = 3` (`trees_shared.h:16`).
Each is a *smoothed triangle wave* (`SmoothedTriangleWave`,
`trees_windfuncs.fxh:127-151` - triangle folded through `t*t*(3-2t)` into
[-1,1]), summed as
`freq*time + phase`, amplitude per wave (`:167-172`), then low/high wind-speed
blend by `triuMovement_umHighLowBlend` (`:174-177`). Default wave params:
`trees_common.fxh:341-366` (`umTriWave1..3Params`, freq/amp low + freq/amp high
per wave, e.g. wave1 = 0.053/0.020/0.043/0.110).

**Branch bend (trunk/limb physics).** `ComputePhaseStiffness` /
`ComputeTrunkStiffness` (`:205-223`) map vertex alpha through
`1 - exp(-(s*adjustHigh + (1-s)*adjustLow))`. `ComputeBranchBend`
(`:381-404`) bends around `PivotHeight` and re-normalizes the offset length so
the branch cannot stretch. Foliage (`:407-440`) blends branch wind and
alpha-card wind by `k = min(color0.r, color0.b)` and shares the branch
stiffness. Alpha-card-only bending (`:467-498`) is the cheap variant.

**Global wind vector.** `CalculateWindVector` (`:294-306`): two smoothed
triangle waves at `branchBend_Freq1/Freq2` (c185.w/c186.w) plus phase and
global phase, used as bilinear weights over 4 wind vectors
(`branchBendEtc_WindVector[0..3]`, c185-c188). Defaults live in
`trees_common.fxh:339-414`, constants in shared CB `b11` c185-c199
(`trees_windfuncs.fxh:36-114`).

**Gust field (SFX wind).** `CalculateSfxWindVector` (`:309-322`) samples a 3D
wind texture (`SfxWindTexture3D`, CLAMP, linear) at
`(pos - AABBMin) * OneOverAABBDiagonal`; `CalculatePhaseBasedSfxWind`
(`:325-338`) displaces the sample coordinate by phase-driven triangle waves
and modulates the value. Tree AABB + "has SFX wind" come from
`branchBendEtc_AABBInfo` (c191/c192). `TREES_SFX_WIND_FIELD_TEXTURE_SIZE = 4`
(`trees_shared.h:19`).

**Soft clamp.** `ApplySoftClamp` (`:346-360`): above
`WindSpeedUnrestricted*stiffness`, magnitude compresses exponentially into
`WindSpeedSoftClampZone` - a saturating spring instead of a hard cap.

**Underwater blend.** `ComputeWindUnderWaterBlend` (`:284-288`) =
`saturate(dot(plane.xyz, pos) + plane.w)`; `trees_common.fxh:1185-1213` lerps
between the modern and legacy displacement by that factor.

**Application point.** `VS_PropFoliageDeferredInternal`
(`trees_common.fxh:1351-1439`) calls
`TreesApplyMicromovementsInternal` (`:1185-1213`) before
`ApplyCompositeWorldTransform`, then player/vehicle collision
(`TreesApplyCollisionInternal`, `:1273-1343`). Per-instance phase also uses the
tree instance world matrix.

### 1.2 Grass - per-plant instanced wind, collision, 3 LODs, compute batching

**Instance data.** `GRASS_INSTANCING_INSTANCE_SIZE = 5` vec4s
(`grass.fxh:7`): transform matrix (4) + one vec4 of per-plant parameters.
`GetGrassInstanceData` (`grass.fx:501-520`) unpacks matrix, plant colour,
ground colour, **um params**, collision params and ambient scale.

**Wind math (LOD0).** `grass.fx:682-697`:

```hlsl
umScaleH  = IN_Color0.r * umGlobalScaleH;            // red  = horizontal amp
umScaleV  = (1-IN_Color0.b) * umGlobalScaleV;        // blue = vertical amp (inverted)
umArgPhase= IN_Color0.g * 2*PI;                      // green = phase
arg       = umGlobalTimer * (umGlobalArgFreqH, .., umGlobalArgFreqV) + phase;
uMovementAdd = sin(arg) * (umScaleH, umScaleH, umScaleV);
vertpos.xyz += uMovementAdd;                          // BEFORE world transform
```

Unlike trees this is a plain `sin`, not a triangle wave. `umGlobalTimer` is
`c84.z` (`grass_regs.h:33-34`), `uMovementParams` is `c87`
(`grass.fx:216-227`, default `(0.05, 0.05, 0.2125, 0.2125)`) and can be
overridden per instance (`:219-222`). Global registers are in
`grass_regs.h:15-46`.

**Collision.** Player sphere push (`grass.fx:704-719`) and up to 4 vehicle
capsule/segment pushes (`VS_ApplyVehicleCollision`, `:570-635`, called at
`:722-741`); enabled by `bVehColl0..3Enabled` (`grass_globals.fxh:12-15`).

**Alpha fade.** `grass.fx:743-763`: squared XY distance to camera, linear
coefficients in `c84.xy` (`fadeAlphaLOD0Dist0/1`), `alpha = plantAlpha * fade`,
then `ConvertToCoverage` (`:402-407`, MSAA coverage scale).

**LOD tiers.**
- LOD0 (`:647-798`): wind + collisions + fade + normal/AO.
- LOD1 (`:805-895`): no umovement, collision or fade - only near/far alpha
  (`c85.xy/zw`, `:852-861`).
- LOD2 (`:902-1006`): camera-aligned billboard reconstructed in VS from UV
  (`:920-948`), fake ground blend at 50%, split texture lower half, no wind.
  Distance fades from `c86` and `c89` (`:993-1002`).

**GPU batching.** `BatchCS.fxh` is a compute shader: per-instance LOD selection
with crossfade (`:77-138`), frustum test (`:226-240`), append to
`AppendStructuredBuffer` + `InterlockedAdd` into indirect args (`:35-46`),
dispatch `CS_GrassBatchCull` (`:242-...`). This is what makes thousands of
plants one draw.

### 1.3 Vegetation alpha / cutout handling

`trees_common.fxh`:

- `AlphaScale` (default 1.0) and `AlphaTest` (default 0.0) material sliders
  (`:478-494`).
- `convertAlphaToCoverage` (`:558-582`): on SM4+ alpha is doubled before the
  test so MSAA resolve leaves a denser canopy.
- **SSTAA 4x supersampling** (`:1806-1853`): 4 taps offset by
  `ddx/ddy(uv)`, each alpha tested against `AlphaTest`, a 4-bit coverage
  mask built from `step()` results, `rageDiscard` when empty. Console path
  (`:1855-1893`) uses `EvaluateAttributeAtSample` per MSAA sample.
- Plain path `GetDiffuseColour` (`:1905-1929`): `discard(a <= AlphaTest)`
  (`+0.07` on low quality).
- **Translucency from alpha** (`:1911-1914`, `:1962-1967`):
  `translucency = saturate(a*2 - 1)` after `a = saturate(a*2)` - dense texels
  are treated as thin leaves for light transmission.
- Soft-SSA alpha range `treeAlphaRange = (0.1, 0.75)` (`:609-613`), optional
  randomized dither (`:587-605`).
- Alpha-clip fade via `USE_ALPHACLIP_FADE` (`trees.fx:21`).
- LOD2 billboard is fully camera aligned/axis aligned with `TREE_LOD2`
  (`:1668-1749`), imposter path at `:1755`.

### 1.4 Terrain - multi-layer splat with height, normals, parallax, tint

Entry: `terrain_cb_4lyr.fx` = `SPECULAR 1`, `NORMAL_MAP 1`,
`USE_ALPHACLIP_FADE`, `LAYER_COUNT 4` -> includes `terrain_cb_common.fxh`.
`terrain_uber_4lyr.fx` additionally enables parallax, tint texture (diffuse +
normal + distance blend) and RDR-style blending.

**Layer weights (the splat core).** `GetBlendWeights`
(`terrain_cb_common.fxh:2263-2268`):

```hlsl
mapBlendWeights = tex2D(lookupSampler, uv);          // megatexture blend map
mapBlendWeights.w = saturate(1 - (x+y+z));           // implicit 4th layer
cpvBlendWeights = float4(cpv.rgb, saturate(1 - (r+g+b))); // vertex-colour override
blendWeights = lerp(mapBlendWeights, cpvBlendWeights, cpv.a);
```

So the painted blend-map texture and the CPV both carry 4 layer weights, and
CPV alpha lerps between them - artists can hand-paint a road/sidewalk layer
over the megatexture weights. `GetBlendWeightsFromTexture` is `:2257-2261`.

**Height-based blend (the anti-mush trick).** `:2280-2289`:

```hlsl
bw = blendWeights * pow(blendWeights * float4(n1.a, n2.a, n3.a, n4.a), 10);
if (dot(bw, bw) > 0) blendWeights = normalize(bw);
```

Normal-map alpha is the layer height; the `^10` makes the tallest layer win
sharply, and renormalization keeps the sum at 1 (no dark spots).

**Per-channel colour composition.** `GetAlpha` (`:1703-1714`) multiplies a
3-channel selection: `alphaR = mask.r*c1.r + (1-mask.r)*c2.r` etc., then
`alphaR*alphaG*alphaB`. `BlendTerrainColor` (`:1735-1781`) evaluates 8
`GetAlpha` combinations (one per layer) and weights 8 layer textures:
`layer0*(0,0,0)... layer7*(1,1,1)` - i.e. the 3 blend channels are a
crossfade cube, not independent weights.

**Normal maps.** `BlendTerrainNormal` (`:1871-1915`) uses the same 8 weights,
then `CalculateWorldNormal` with tangent/binormal; partial-derivative normal
mode at `:766-784`.

**Parallax + self-shadow.** `CalculateParallaxOffset` (`:2122-2225`): stepped
ray-march against blended height, optional light-direction self-shadow trace
(`CalculateSelfShadowTraceHeight`, `:2102-2121`).

**Macro tint.** `:2294-2299`: tint texture (diffuse + normal) blended by
`TintIntensity/TintBlendAmount`, then distance-blended to the tint colour
between `TerrainTintNear/Far` - kills tiling repetition at range.

**Wetness.** `BlendWetnessMultiplier` (`:2212-2253`) weights a per-layer
material wetness vector.

**Edge / open-edge.** `edgeWeight` (`:1257-1265`, `:2815`, `:2874-2875`)
blends at terrain chunk borders; `openEdgeFactor`
(`:2914-2927`, `TERRAIN_OPEN_EDGE_INFO_COMMON_FLOOR = -2000`) handles open
terrain edges (VS biases z by the sign of position).

**Tessellation.** `terrain_cb_tessellation_funcs.fxh` (PN triangles, 279 L)
only on SM5 platforms (`terrain_cb_switches.fxh:8-24`).

**Legacy megatexture path.** `Terrain.fxh:707-787`: 6 diffuse + 6 normal
layers, two blend maps, six weights normalized by their sum (`:726-728`,
"or we get dark spots"), normals renormalized (`:775`).

**Road blending.** There is no road shader in the Terrain folder - in GTA V
roads are separate meshes/decals; the terrain-side mechanism relevant to
roads is exactly the blend-weight normalization + CPV override above (a road
layer painted into the blend map must not darken the terrain). Our
`main_terrainSplat` is the analogue of this mechanism, not of a road shader.

### 1.5 LOD / dithering inventory

- Grass: 3 LODs, VS-computed distance alpha fades, LOD2 billboards,
  CS-driven LOD selection + crossfade + frustum cull + indirect draw.
- Trees: full / `TREE_LOD` (crosspoly) / `TREE_LOD2` (billboard) / imposter,
  optional randomized dither, alpha-clip fade, SSTAA.
- Terrain: LOD variants as separate entry fx (`terrain_cb_*_lod.fx`),
  tessellation on SM5.

---

## 2. Comparison table (ours vs RAGE)

| Dimension | Ours | RAGE (GTA V) | Gap |
|---|---|---|---|
| Tree sway driver | Rigid tilt of whole object: CPU lean from `CWeather::Wind/WindDir` (`motion_fx.cpp:166-205`) applied to WVP (`treeWind.cpp`/`TreeWind_ApplyToTransform`), or per-vertex noise translate in the old PS2/Xbox VS (`ps2BuildingWindVS.hlsl:40-49`) | Per-vertex branch bend around a pivot, stiffness from vertex alpha, plus 3 smoothed-triangle basis waves (`trees_windfuncs.fxh:154-180, 381-440`) | No bend, no stiffness, no multi-wave model |
| Phase | Per-atomic seed from pointer (`motion_fx.cpp:179`); noise input is `windPos + vertex.xy` in the VS - no per-vertex phase | Per-vertex phase from colour g + per-tree global phase shift c218.w (`trees_common.fxh:202-204`) | No per-vertex phase / no painted wind mask |
| Gust field | None (single global wind scalar) | SFX 3D wind-texture field over the tree AABB, phase-displaced (`trees_windfuncs.fxh:309-338`) | No spatial gust variation |
| Branch physics | None | Pivot bend, length-preserving, exponential stiffness, soft clamp (`:205-223, 346-360, 381-404`) | None |
| Underwater | None | Plane-based blend between two wind generations (`:284-288`) | None |
| Grass sway | Per-plant matrix bend: `at.x/at.y = (1 + var*rand) * windBending*bendScale` on CPU (`PC_GrassRenderer.cpp:498-513`), one rigid bend per plant | Per-vertex `sin` with per-plant phase/amp from vertex colour and per-instance params (`grass.fx:682-697`) | Rigid vs per-vertex, no phase, no per-plant freq |
| Grass collision | None (only wind bending) | Player sphere + 4 vehicle capsules in VS (`grass.fx:704-741`) | No interaction |
| Grass LOD | None - one model per plant, near/far alpha fade on CPU (`PC_GrassRenderer.cpp:299-371, 422-460`) | LOD0/1/2, billboards, VS distance fades (`grass.fx:805-1006`) | No LOD chain / no billboard |
| Grass batching | CPU loop, one `RpAtomicRender` per plant; "instancing" is state-churn reduction only (`GrassSystem.h:17-39`) | GPU instancing + compute cull/LOD/indirect (`BatchCS.fxh`) | Architectural (not SM3.0 portable) |
| Tree cutout | ALPHAREF scaled by profile (`treeWind.cpp:186-212`) + optional console PS clip/lighting (`TreeAlpha.hlsl:111-139`) | AlphaScale/AlphaTest, SSTAA 4x supersample coverage, translucency from alpha (`trees_common.fxh:1806-1929`) | No supersampled cutout, no translucency term |
| Terrain layers | 1 base + 1 detail texture reused at two frequencies, mask from s2.a * vertex luma (`buildingPipePS.hlsl:197-230`) | 4-8 layers from blend map + CPV, 8-way channel-cube weights (`terrain_cb_common.fxh:1703-1781, 2263-2268`) | 2 vs 8 layers, no per-layer palette |
| Terrain blend weights | Heuristic `mask*slope*elevation` (hand-tuned c1/c2) | Lookup texture xyz + CPV override (alpha lerp), normalized | No artist-painted weights |
| Terrain height blend | None | Normal-map alpha as height, `^10`, renormalized (`:2280-2289`) | None |
| Terrain normals | World normal from VS used only for slope; no per-layer normal maps | 4-8 blended normal maps, world-space TBN (`:1871-1915, 2303-2315`) | No detail normals |
| Terrain parallax | None | POM + self-shadow trace (`:2102-2225`) | None |
| Terrain macro variation | None | Tint texture with distance blend (`:2294-2299`) | None |
| Terrain alpha clip | Material cutout via mask alpha in the splat (s2.a) | `USE_ALPHACLIP_FADE` + dedicated alpha-clip techniques (`:3677`) | Comparable, simpler |

---

## 3. Ranked port list (effort S < 1 day, M 1-3 days, L > 3 days)

1. **Height-blended splat weights in `main_terrainSplat` (S-M).**
   Target: `shaders/buildingPipePS.hlsl:197-230`, `src/render/buildingPipe.cpp`
   (splat param upload), optional `Config` field. Port the RAGE rule
   `bw *= pow(bw * height, k); normalize(bw)` using a cheap height proxy per
   detail sample (luminance of the detail texel, as `Terrain.fxh:737-739`
   already fakes height from diffuse). Gives sharp, non-mushy transitions for
   free and is pure ps_3_0.

2. **Per-vertex grass sway with per-plant phase (M).**
   Target: `src/render/PC_GrassRenderer.cpp` (stop baking bend into the matrix),
   `src/core/main.cpp:742 grassRenderCallback`, a grass wind VS (pattern:
   `shaders/vs/ps2BuildingWindVS.hlsl` + `WindHash.hlsl`).
   Port `grass.fx:682-697`: `phase = vcol.g*2pi`, `amp = vcol.r` horizontal /
   `(1-vcol.b)` vertical, `sin(timer*freq + phase)`. One extra VS constant block
   (`c21-c23` is already the wind convention in our treeWind.h contract).

3. **Tree branch bend with painted stiffness (M-L).**
   Target: `shaders/vs/ps2BuildingWindVS.hlsl`, `shaders/vs/xboxBuildingWindVS.hlsl`,
   new `shaders/include/TreeWindRage.hlsl`, `src/render/treeWind.cpp`
   (`TreeWind_UploadWindExt`), `src/render/buildingPipe.cpp setWindParams`.
   Port `ComputeBranchBend` + `SmoothedTriangleWave` sum (3 waves) with vertex
   alpha as stiffness (`trees_windfuncs.fxh:127-151, 205-223, 381-440`).
   Skip SFX field (needs a 3D texture + VTF).

4. **Per-tree global phase shift for the VS sway path (S).**
   Target: `src/render/treeWind.cpp` (`TreeWind_UploadWindExt`, c23.y gustPhase
   already reserved), `src/render/motion_fx.cpp` (reuse the atomic-seeded phase).
   RAGE feeds `c218.w` into every vertex (`trees_common.fxh:202-204`); we have
   the seed but do not add it to the VS noise input, so neighbouring trees sway
   in lockstep in the old pipe.

5. **Detail normal perturbation for the terrain splat (S-M).**
   Target: `shaders/buildingPipePS.hlsl:197-230`.
   Derive a tangent-space normal from the detail texture's luminance gradient
   (ddx/ddy - legal in ps_3_0) or a second bound normal map, rotate by the
   VS world normal, feed the existing 7-light loop. Analogous in spirit to
   `BlendTerrainNormal` (`terrain_cb_common.fxh:1871-1915`) without the 4-8
   sampler cost.

6. **Macro tint variation on terrain (S).**
   Target: `shaders/buildingPipePS.hlsl:197-230`.
   Low-frequency colour modulation (vertex colour or a re-used noise tile) to
   break tiling, like `terrain_cb_common.fxh:2294-2299`.

7. **Tree cutout supersampling in `TreeAlpha.hlsl` (M).**
   Target: `shaders/ps/TreeAlpha.hlsl:111-139`.
   RAGE's SSTAA (`trees_common.fxh:1806-1853`) 4-taps along ddx/ddy and averages.
   ps_3_0 can do 4 `tex2D` + step; without alpha-to-coverage we can only average
   into a soft alpha or dither, not a real coverage mask. Also port
   `translucency = saturate(a*2-1)` for the lighting term.

8. **Grass LOD2 billboard + VS distance fades (M-L).**
   Target: `src/render/PC_GrassRenderer.cpp`, a grass billboard VS.
   Port `grass.fx:902-1006` (camera-aligned quad, split texture, fake ground
   blend). Worth it only if draw-call count is the actual bottleneck.

9. **Do NOT port: compute-shader grass batching (`BatchCS.fxh`).**
   No compute shaders / UAV / indirect args in SM3.0 (see section 4). The
   existing CPU path (`GrassSystem.h:17-39`) is the ceiling without a
   pipeline rewrite.

---

## 4. SM3.0 downgrades needed

| RAGE feature | SM3.0 reality | Downgrade |
|---|---|---|
| Compute-shader batch cull, UAV append, indirect args (`BatchCS.fxh`) | No CS, no UAV, no indirect draw in D3D9/SM3.0 | Keep CPU per-plant loop; optional CPU frustum/LOD sort |
| PN-triangle tessellation (terrain, trees) | SM5 only (D3D11 hull/domain) | No tessellation |
| Alpha-to-coverage / SSTAA MSAA coverage bitmask | D3D9 alpha-to-mask exists but needs MSAA enabled; GTA SA runs without MSAA by default; no uint bit ops in SM3.0 | 4-tap supersample averaged into alpha, or ordered dither; keep `discard` |
| `tex3Dlod` SFX wind field in VS | vs_3_0 VTF is device-capability-limited (`D3DUSAGE_QUERY_VERTEXTEXTURE`), 3D textures in VS are rare on old HW; RW constant/sampler layout is fixed | Procedural value noise (`WindHash.hlsl:27-45`) or a 2D atlas sampled in VS; or move the field to the CPU (per-atomic gust already exists as a scalar) |
| Per-instance `SV_InstanceID`, structured buffers, instanced attribute streams | D3D9 instancing via `SetStreamSourceFreq`, not exposed by the RW `RpAtomicRender` path | Per-plant CPU loop with per-plant constants |
| 8-layer terrain with 8 diffuse + 8 normal + height + tint samplers | ps_3_0 has 16 samplers but our pipe already binds s0-s4 and RW stage usage is shared; texture budget and fill rate are the real limits | 3-4 layers max; reuse one detail map at 2 frequencies; single blend mask |
| Height blend from normal-map alpha | We have no per-layer normal maps in SA materials | Height proxy from detail luminance (as `Terrain.fxh:737-739` already does) |
| Parallax occlusion + self-shadow ray-march | Legal in ps_3_0 (dynamic loop with `[loop]`, ddx/ddy present) but expensive on 2004-era targets and needs a height map + TBN | Skip, or 1-2 fixed steps behind a config flag |
| `[predicate]` texture fetches (Xbox 360) | No predicate in ps_3_0 | Plain fetches / static branches |
| half-precision assumptions (`half` = 16-bit on console) | ps_3_0 `half` is effectively float on PC | Keep float, watch register count |
| Tessellation edge/water depth tricks | SM5 only | N/A |
| Dynamic `#if LAYER_COUNT > n` compile-time layer selection | Our shaders are precompiled CSOs via FXC - fine, but every variant is a separate CSO + resource ID | Keep one fixed variant |

Constants budget note: vs_3_0 guarantees 256 float4 constants; RAGE trees use
c185-c199 for wind, ours currently uses c0-c36 (`AGENTS.md` register map), so
the branch-bend port fits in c37+ without touching the PBR contract - but
ps_3_0 samplers are the scarce resource, not constants.

---

Fix type: rage-veg | Duration: 2026-12-20 20:45-20:49 UTC | Files: docs/reports/rage-vegetation-terrain.md
