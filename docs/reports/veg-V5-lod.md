# RAGE vegetation LOD + impostor ladder (V5 lane)

Read-only lane. No engine code was modified; this report is the deliverable.

RAGE sources (real GTA V source on disk), base
`E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\`:

- `rage/framework/src/fwscene/lod/LodTypes.h` / `.cpp` - LOD levels, distances, alpha rules
- `rage/framework/src/fwscene/lod/LodAttach.cpp` - hierarchy attachment
- `game/scene/lod/LodMgr.h` / `.cpp`, `game/scene/lod/LodScale.h` / `.cpp` - visibility, scaling
- `game/renderer/PostScan.cpp` - per-entity LOD/alpha selection and tree pass routing
- `game/modelinfo/BaseModelInfo.h` - model LOD distance
- `rage/suite/src/tree/` - SpeedTree forest, instance, renderer
- `game/renderer/TreeImposters.cpp` / `.h`, `RenderPhases/RenderPhaseTreeImposters.cpp` - impostor cache/bake
- `game/shader_source/Vegetation/Trees/`, `.../Grass/` - tree/grass LOD shaders
- `game/shaders/ShaderLib.cpp`, `game/shader_source/common.fxh` - stipple/dither fade

CE source (CryEngine 5), base `E:\SDKs\CRYENGINE-5\Code\CryEngine\Cry3DEngine\`:
`Vegetation.cpp`, `Vegetation.h`, `ObjectsTree_Jobs.cpp`.

Ours: `src/rw/gta.h`, `src/render/envmap.cpp`, `src/render/PC_GrassRenderer.cpp`,
`src/render/treeWind.cpp`; GTA SA engine facts from the local RE vault
(`E:/dev(dave)/GTA SA Reverse Engineering Documentation/Structures/Model System.md`,
`.../Entity System.md`; `E:/dev(dave)/SKYGFXPLUS_DOCS/Reference/Other/Draw distance.md`).

Verification tags: **[V-RAGE]** read in the GTA V source, **[V-CE]** read in the CE
source, **[V-PROJ]** verified in this project, **[V-RE]** from the local SA RE docs,
**[EST]** estimate.

---

## 1. The LOD ladder

### 1.1 World entity hierarchy (all assets, vegetation included)

RAGE does not have a separate vegetation LOD hierarchy. Trees and grass are entities
with a normal `fwLodData`, flagged as trees so the renderer can route them to a
dedicated pass. The hierarchy has seven LOD types (`LodTypes.h:36-45` `[V-RAGE]`):

| depth | enum | sort val | child type (`ms_childDepths`) | streamed from |
|---|---|---|---|---|
| 0 | `LODTYPES_DEPTH_HD` | 5 | HD | high map data |
| 1 | `LODTYPES_DEPTH_LOD` | 4 | HD | medium map data |
| 2 | `LODTYPES_DEPTH_SLOD1` | 3 | LOD | medium map data |
| 3 | `LODTYPES_DEPTH_SLOD2` | 2 | SLOD1 | low map data |
| 4 | `LODTYPES_DEPTH_SLOD3` | 1 | SLOD2 | low map data |
| 5 | `LODTYPES_DEPTH_ORPHANHD` | 5 | ORPHANHD | high map data |
| 6 | `LODTYPES_DEPTH_SLOD4` | 0 | SLOD3 | low map data |

Sources: `LodTypes.cpp:12-34` (sort vals + child table), `LodMgr.cpp:31-40` (asset
masks). `ORPHANHD` is an HD model with no LOD parent; `SLOD2..4` are "container"
LODs (`LodTypes.h:113-116`). Note that `LODTYPES_MAX_NUM_LEVELS` is 6
(`LodTypes.h:19`) while the enum has 7 entries - the constant does not cover
every enum value in this source.

Per-entity distances are 16-bit metres in `fwLodData`
(`m_lodDistance`, `m_childLodDistance`, `LodTypes.h:168-169`, max 65535 m). HD
models get the model-info distance; LOD children inherit the parent's
`childLodDistance` when the parent knows it (`LodAttach.cpp:53-69` `[V-RAGE]`).
Orphan HD distances are multiplied by 1.5 in this build (`LodAttach.cpp:56-60`).

**Vegetation routing.** `CEntity::SetModelId` copies the model's tree flag into
`fwLodData::SetIsTree` (`game/scene/Entity.cpp:906`). `PostScan` checks
`pEntity->GetLodData().IsTree()` before the fading/opaque/LOD tests and sends the
entity to `RPASS_TREE`, then `continue`s - so trees are excluded from SSA and from
the normal LOD pass (`PostScan.cpp:1631-1637` `[V-RAGE]`). Fading entities go to
`RPASS_FADING`; entities with children go to `RPASS_LOD` (`PostScan.cpp:1639-1661`).
`CBuilding::InitEntityFromDefinition` sets `VIS_ENTITY_TREE` for tree archetypes
(`game/scene/Building.cpp:71-72`).

### 1.2 Per-tree SpeedTree ladder

Inside the tree pass a single tree has its own four-tier ladder
(`Trees/` shader set, `rage/suite/src/tree/` runtime) `[V-RAGE]`:

| tier | RAGE representation | evidence |
|---|---|---|
| 0 - full | branch/frond/leaf meshes at their highest per-part LOD | `instance.h:149-167`, `forest.h:509` |
| 1 - `TREE_LOD` | cross-poly tree, cheaper geometry | `trees_lod.fx`, `trees_common.fxh:36-40` (via `veg-V1-inventory.md`) |
| 2 - `TREE_LOD2` | camera-aligned or axis-aligned billboard quad, split texture, fake ground blend | `trees_common.fxh:1668-1749` |
| 3 - imposter | baked multi-view atlas with normal map and shadow atlas | `trees_common.fxh:1755-1786, 2399-2621`; `billboard_nobump.fx` |

The per-part LOD counts are packed into three 4-bit fields: branch and frond in
`m_uLodLevels`, leaf in the high nibble of `m_uFlags`
(`instance.h:155-163, 251-252`). `instanceTreeData::GetDiscreetLodLevels()` returns
them as `(branch, frond, leaf, 0)` (`treedata.h:144-149`); in this checkout the
SpeedTree runtime is partly stubbed and that accessor returns zero.

The tree renderer also has a `m_bBlendLeafLod` debug toggle
(`renderer.cpp:588`), i.e. leaf LOD can cross-fade rather than snap.

### 1.3 Grass ladder

Grass is instanced vegetation with three shader LODs `[V-RAGE]`:

| LOD | features | evidence |
|---|---|---|
| LOD0 | wind, player/vehicle collision, distance alpha fade, normal/AO | `grass.fx:647-798` |
| LOD1 | no wind/collision, near + far alpha fade only | `grass.fx:805-895` |
| LOD2 | camera-aligned billboard reconstructed from UVs, split texture, fake ground blend, distance fades | `grass.fx:902-1006` |

On modern platforms the LOD level, cross-fade value and frustum test are computed
per instance in a compute shader (`BatchCS.fxh:63-158, 226-240`), then appended to
an indirect draw. The non-compute batch path in `grass_batch.fx` evaluates the
same thresholds per instance.

### 1.4 Impostor / billboard inventory

- **SpeedTree runtime impostor**: `grmImposter` owns colour, shadow and normal
  render targets (`treedata.h:46, 156-160`). The billboard draw binds the colour and
  normal atlas, the tree centre + cull radius, and an alpha ref of
  `clamp(billboardLeafAlpha + 84, 0, 255)` (`renderer.cpp:522-583`).
- **Game-side impostor cache**: `CTreeImposters` keeps 16 cached tree impostors,
  each a 64x64 render target (`TreeImposters.cpp:68, 180`), baked from 8 view
  directions (`RenderPhaseTreeImposters.cpp:237-255`, directions at
  `TreeImposters.cpp:461-466`), plus a leaf-colour average pass
  (`RenderPhaseTreeImposters.cpp:257`).
- **Imposter shader**: `billboard_nobump.fx` selects the strongest normal slices
  out of eight octagon normals (`:367-435`) and decodes a base-16 angle atlas
  from the alpha channel (`:538-595`). Alpha refs: 84 for the SpeedTree
  billboard, 48 for the billboard shader's stipple path
  (`billboard_nobump.fx:161-181, 283-286`).
- The game-side system is compiled out in this checkout:
  `#define USE_TREE_IMPOSTERS (0)` (`UseTreeImposters.h:8`). The SpeedTree
  `grmImposter` path is still present.

### 1.5 CE ladder for comparison

CE vegetation is object-manager LOD, not a shader LOD chain `[V-CE]`:

- Mesh LODs `0..n` selected by AABB distance, clamped to the model's
  `minUsableLod` / `maxUsableLod`, snapped to the nearest loaded LOD
  (`Vegetation.cpp:141-162`).
- Sprite (billboard) tier switched by **2D** distance:
  `fSpriteSwitchDist = m_fSpriteSwitchDist * lerp(1, scale, e_VegetationSpritesScaleFactor)`
  (`Vegetation.cpp:461-466`). A sprite is used when
  `dist2D > (switchDist - switchRange)` with
  `switchRange = min(switchDist * e_DissolveSpriteDistRatio, e_DissolveSpriteMinDist)`
  (`Vegetation.cpp:174-175`).
- Transitions are dissolves between an old and a new LOD, driven by an 8-bit
  dissolve reference (`Vegetation.cpp:183-236`; `ObjectsTree_Jobs.cpp:1172-1245`).
- At the far end of the view distance a "dissolve out" band of
  `clamp(0.1 * maxViewDist, e_DissolveDistMin, e_DissolveDistMax)` fades the object
  (`Vegetation.cpp:236-253`).
- Rendering quality for the shader is a linear ramp:
  sprites `1 - dist2D/switchDist`, otherwise `1 - dist2D/(maxViewDist/3)`
  (`Vegetation.cpp:349-350`).

---

## 2. Formulas

### 2.1 Entity LOD visibility (the global distance gate)

`CLodMgr::WithinVisibleRange` (`LodMgr.cpp:137-151` `[V-RAGE]`):

```
lodDist = entityTypeScale * entityLodDistance * perLodLevelScale[lodType]
limit   = lodDist + LODTYPES_FADE_DIST(20) * fadeDistMod + preStreamDist
visible = distSquared <= limit * limit
```

`entityLodDistance` is the model-info distance already scaled globally
(`BaseModelInfo.h:325`): `GetLodDistance() = GetLodDistanceUnscaled() * g_LodScale.GetGlobalScale()`.
The global scale combines the camera-FOV scale, platform root scale, timecycle
global multiplier and script/override handling (`LodScale.cpp:156-330`), and is
hardened into each level as
`perLevelOut[i] = globalScale * perLevelIn[i]` (`LodScale.cpp:392-400`).
`GetEntityTypeScale` applies the separate grass scale
(`LodScale.h:33-35`, `LodMgr.cpp:145`). `preStreamDist` is 0 unless pre-streaming
is requested (IMAP pre-stream is 30 m, `mapdatastore.cpp:43`).

Note: `GetLodDistance()` already multiplies by the global scale, and
`WithinVisibleRange` multiplies by `perLevelOut` (which contains the global scale
again), so the visibility test as written applies the global scale twice. This
is a property of the shipped code, not of our summary.

### 2.2 Parent fade-down cross-fade (HD <-> LOD)

When all children are attached, the parent is hidden and cross-faded near the
child's range (`LodMgr.h:173-190` `[V-RAGE]`):

```
childDist  = childLodDistance * perLodLevelScale[childLodType]
start      = childDist + LODTYPES_FADE_DISTF(20) - fadeDists[childLodType]
if (distToCam <= start):
    parentVisible = false
    alpha = 255 * clamp((distToCam - (start - 20)) / 20, 0, 1)
```

`CalcCrossFadeAlpha` (`LodMgr.h:127-134`) is the helper:
`alpha = (start - clamp(dist,end,start)) / (start - end)`, inverted when fading
down. The fade band per LOD type comes from `g_visualSettings`
(`lod.fadedist.*`, default 20 m; `LodMgr.cpp:80-86`).

Alpha does not snap. It steps over time (`LodMgr.h:136-171`):

```
fade up     : alpha += LODTYPES_ALPHA_STEP(32)      * dtMs / LODTYPES_TARGET_MILLIS(33)
fade to zero: alpha -= LODTYPES_FADETOZERO_ALPHA_STEP(16) * dtMs / 33
```

So a full 0->255 fade takes about 8 * 33 ms = 264 ms, and a fade-to-zero about
0.5 s. Only HD/ORPHANHD (and root LODs) are allowed time-based fading on foot;
all levels may fade when flying above the height map (`LodMgr.cpp:157-174`).

### 2.3 SpeedTree discrete per-part LOD

`DiscreetLodFast` (`instance.h:283-296` `[V-RAGE]`):

```
level = floor((1 - lod) * numLevels)
if (level == numLevels) level = numLevels - 1
```

`lod` is 1 at full detail and 0 at minimum. `SetLodInline` applies it to the
branch, frond and leaf counts independently (`instance.h:298-306`).

### 2.4 SpeedTree distance-based LOD and billboard state

`CalculateImposterDistBasedFade` (`forest.h:394-418` `[V-RAGE]`). The instance
distance is view-space Z against the near plane, clamped at 0
(`forest.h:494-496`):

```
d    = max(dot(nearPlane, position), 0)
d    = min(d, farDistance)
lod  = 1 - d / farDistance

billboardOnly   = d > farDistance
billboardActive = billboardOnly || d > nearDistance
fade = billboardOnly ? 1.0 : (billboardActive ? 0.5 : 0.0)
```

The high-detail fade is then (`renderer.cpp:447-456`):

```
hdFade = 1 - max(2 * fade - 1, 0)
```

So HD geometry is full strength until the billboard becomes active (`fade=0.5`),
then ramps linearly to zero at `fade=1`. Billboards receive `fade` as their
per-instance W (`renderer.cpp:547, 684`).

### 2.5 Screen-size-based LOD selection

`CalculateImposterSizeBasedFade` (`forest.h:442-453`; standalone equivalent in
`forest.cpp:771-784` `[V-RAGE]`):

```
texRes = (screenWidth * width) / (dist * 2 * tanHFOV) + texRange * 0.5
fade   = clamp((texSize - texRes + texRange * 0.5) / texRange, 0, 1)
lod    = clamp((texRes - texSize - texRange) / (screenWidth*0.5 - texSize), 0, 1)
```

`width` is twice the tree cull-sphere radius (`forest.h:499`), `texSize` is the
billboard texture width. This is a projected-pixel-size metric, not a distance
threshold.

The game-side impostor cache uses the same idea (`TreeImposters.cpp:508-543`):

```
fov   = max(tanHFOV, tanVFOV)            // RenderPhaseTreeImposters.cpp:169-174
size  = cacheEntry.radius / dist
start = fov * FadeStart * 0.01           // defaults 15 -> 0.15*fov
end   = fov * FadeEnd   * 0.01           // defaults 10 -> 0.10*fov
fade  = clamp((size - start) / (end - start), 0, 1)
fade  = min(fade, cacheEntry.fade)

cacheEntry.fade = min(cacheEntry.fade + TREE_FADE_UP_STEP(0.2), 1)   // per frame
```

Because `start > end`, `fade` rises from 0 to 1 as the tree's screen size shrinks:
the imposter takes over with distance. The cache ramp stops a newly baked imposter
from popping in at full opacity (`TreeImposters.cpp:276-301`). Shadow impostors
use separate start/end values (40/40 by default, equal values return 1.0,
`TreeImposters.cpp:86-89, 510-513`).

### 2.6 Dithered / stochastic transitions

**Tree/prop stipple dither.** `FadeDiscardOptional` (`common.fxh:3324-3341`
`[V-RAGE]`) discards by screen-pixel parity:

```
iPos = (int(x) mod 2) + 2 * (int(y) mod 2)
discard if fadeParams[iPos] < 1
```

`fadeParams` is `globalFade`, filled from a 16-bit MSAA mask LUT indexed by
`stippleAlpha >> 3`; each nibble is divided by 15
(`ShaderLib.cpp:844-891, 1025-1049`):

```
fadeMask = ms_aaMaskFadeLut[stippleAlpha >> 3]
fadeParams[n] = ((fadeMask >> (4*n)) & 0xF) / 15
LUT = { 0x0000 x2, 0x000F x9, 0xF00F x9, 0xF0FF x9, 0xFFFF x3 }
```

The dither only compiles on SM4+ (`__SHADERMODEL >= 40`). On PC the 2x2 stipple
LUT is used while `MSAA <= maxStipplingAA` (default 2); above that, and on
consoles, the path is an MSAA sample mask (`ShaderLib.cpp:844-896`). Tree shaders
call it only when `ALLOW_TREE_DISCARD` is true
(`trees_common.fxh:546-550, 2083, 2288-2325`).

**Grass LOD cross-fade.** The compute path uses a per-instance pseudo-random
reference instead of a fixed Bayer pattern (`BatchCS.fxh:77-158`):

```
threshold = (distToCam - startFadeDist) / endFadeDist
s   = sin(position.xy * tileScale)
ref = (cos(s.x + s.y + instanceIndex) + 1) * 0.5
ref = pow(ref, fadePower) * (1 - fadeRange)
alphaFade = saturate(((ref + fadeRange) - threshold) / fadeRange)
```

This is a stochastic dissolve: each instance crosses the threshold at a different
distance, so the LOD band dissolves instead of popping.

**CE dissolve.** Old and new LOD both draw while an 8-bit dissolve reference
ramps (`ObjectsTree_Jobs.cpp:1172-1245` `[V-CE]`):

```
band      = min(e_DissolveDistband, curDist * 0.4) + 0.001
near-side : dissolve = saturate((curDist - startDist) / band)
far-side  : dissolve = saturate((startDist - curDist) / band)
```

The transition direction flips when moving to a nearer or farther LOD; a
transition can fail back to the old LOD if the camera reverses.

### 2.7 Grass distance alpha fades

LOD0 (`grass.fx:743-763` `[V-RAGE]`) and LOD1/2 (`:852-861, :993-1002`) use
**squared XY** distance with linear coefficients uploaded per batch:

```
dist2      = dot(vertpos.xy - camPos.xy, vertpos.xy - camPos.xy)
alphaLOD0  = saturate(dist2 * fadeAlphaLOD0Dist1 + fadeAlphaLOD0Dist0)

alphaNear  = saturate(dist2 * fadeAlpha0Dist1 + fadeAlpha0Dist0)
alphaFar   = saturate(dist2 * fadeAlpha1Dist1 + fadeAlpha1Dist0)
alphaLOD12 = (1 - alphaNear) * alphaFar
```

The near term fades the billboard in as the mesh fades out; the far term fades
the billboard out at the view limit.

---

## 3. What our engine does (GTA SA LOD model system)

### 3.1 The SA architecture

GTA SA uses a two-tier HD/LOD entity system, not RAGE's multi-level hierarchy
`[V-RE]`:

- Model draw distance comes from the IDE definition. Normal objects render up to
  299 units; LOD objects render from 300 to 3000 units
  (`SKYGFXPLUS_DOCS/Reference/Other/Draw distance.md:15`).
- `CBaseModelInfo` carries `fLodDistanceUnscaled` and a `GetIsLod()` flag
  (bit 5 of `m_flags`) in our own header (`src/rw/gta.h:80, 85` `[V-PROJ]`).
- Model-info type 9 is `MODEL_INFO_LOD` -> `CLODAtomicModelInfo`, which stores
  `m_nRelatedModel` (the high-detail model ID). `CAtomicModelInfo` also has a
  related-model field (`GTA SA RE .../Structures/Model System.md:51, 62, 94-104` `[V-RE]`).
- `CEntity` stores the LOD link and child counters: `CEntity *m_pLod`,
  `numLodChildren`, `numLodChildrenRendered` (`src/rw/gta.h:122-124` `[V-PROJ]`).
  Entity flags include `bUseLowLOD` (bit 28) and `bDistanceFade` (bit 25)
  (`GTA SA RE .../Structures/Entity System.md:83-89` `[V-RE]`).
- IPL entries link HD and LOD by index: for a non-LOD object the LOD index names
  the instance entry used as its LOD object
  (`SKYGFXPLUS_DOCS/Archive/Stubs/LOD.md:24`).
- The renderer keeps a separate visible-LOD list: `CRenderer::ms_aVisibleLodPtrs`
  and `ms_nNoOfVisibleLods` (`src/render/envmap.cpp:481-500` `[V-PROJ]`), rendered
  after normal entities by `RenderRoadsAndBuildings`.
- Two global scales multiply LOD distances: `ms_lodDistScale` (0x8CD800) and
  `ms_lowLodDistScale` (0x8CD804) (`src/render/envmap.cpp:1258-1259`), plus the
  timecycle `lodDistMult` (`src/rw/gta.h:325`).
- Transitions are a binary HD/LOD swap plus an alpha-sorted fading list
  (`CVisibilityPlugins::m_alphaEntityList`, `m_alphaList`, ...,
  `CRenderer::RenderFadingInEntities`; declared at `src/render/envmap.cpp:520-552`).
  There is no per-LOD-level cross-fade or ordered dither as in RAGE.

In short: SA has **HD -> LOD -> nothing**, with separate low-poly LOD entities in
LOD IPLs. RAGE has **HD -> LOD -> SLOD1 -> SLOD2 -> SLOD3 -> SLOD4**, and a
separate per-tree mesh ladder ending in an impostor.

### 3.2 What this repository actually touches

A `lod` grep over `src/` gives 52 matches, but almost all are config plumbing or
read-only declarations. The real LOD touchpoints are:

| file:line | what it does |
|---|---|
| `src/rw/gta.h:80, 85` | Declares `CBaseModelInfo::GetIsLod()` and `fLodDistanceUnscaled`; read-only layout. |
| `src/rw/gta.h:122-124` | Declares `CEntity::m_pLod`, `numLodChildren`, `numLodChildrenRendered`; read-only layout. |
| `src/rw/gta.h:325` | Declares timecycle `CColourSet::lodDistMult`; read-only layout. |
| `src/render/envmap.cpp:481-500` | Declares the SA visible-LOD list and count; used to render LOD entities into the reflection capture. |
| `src/render/envmap.cpp:1258-1259` | Declares `ms_lowLodDistScale` / `ms_lodDistScale`. |
| `src/render/envmap.cpp:1542-1558` | During the env-map capture, saves both scales and forces `0.1` / `0.12`; `Disarm()` restores them. The `envMapUseLODs` INI key is inert for this capture (see `docs/reports/deep-audit-world-pipes.md:149`). |
| `src/render/PC_GrassRenderer.cpp:69-70, 304-324, 362-372, 422-447` | Grass has no LOD chain: a near-distance cull (`closeDist - 2`) and a linear far alpha fade over 20 m (`FAR_FADE_OUT`), with `farDist` halved at lower FX quality. |
| `src/render/treeWind.cpp:119-160, 226-252` | Tree alpha-cutout profile (`TreeAlpha`): scales ALPHAREF by a profile multiplier (PC 0.625, PC+ 1.0, Console 4.0). This is a cutout threshold, not a LOD transition. |

Everything else matching "lod" is a model-name substring, an env-map config
field, or a comment. **This repo implements no vegetation LOD selection, no
impostor, and no dithered LOD transition.** The only LOD state it writes is the
temporary scale shrink for reflection capture.

### 3.3 Three-way summary

| dimension | RAGE (GTA V) | CE (CryEngine 5) | ours (GTA SA + SkyGfx) |
|---|---|---|---|
| LOD ladder | 7 world levels + per-tree full/LOD/LOD2/imposter + grass LOD0/1/2 | mesh LODs + sprite tier | HD -> LOD only; grass has one mesh; no impostor |
| Selection metric | distance, projected screen size, per-level scale | AABB distance, 2D distance for sprites | IDE draw distance, global `ms_lodDistScale`, timecycle `lodDistMult` |
| Transition | alpha step + 2x2 stipple dither + stochastic grass dissolve | 8-bit dissolve between old/new LOD | binary swap + alpha-list fade-in |
| Impostor | baked 8-view atlas, 16-entry cache, normal atlas | sprite tier | none |
| Vegetation pass | dedicated `RPASS_TREE`, excluded from SSA | normal object manager | tree atomics in the building/object pipes |
| Our code's role | - | - | declares layouts; shrinks LOD scales during env-map capture; grass near/far fade; tree alpha profile |

---

## 4. Candidate matrix rows

Format: `id | feature | RAGE | CE | ours | verdict | effort`.
Effort: S < 1 day, M 1-3 days, L > 3 days. Verdict vocabulary: GAP / PARTIAL /
PORT / DEFER / SKIP. Rows are new ids (`V5-nn`), distinct from `VEG-nn` in
`veg-V1-inventory.md`.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| V5-01 | Per-level / per-category LOD distance scale stack | `g_LodScale` global (camera FOV, root, timecycle) x per-level scale in the visibility test; separate grass scale (`LodScale.cpp:156-194, 392-400`; `LodMgr.cpp:137-151`) | Per-entity `1/(lodRatio*targetSize)` applied to every LOD distance `lodDistance*(i+1)` (`Vegetation.cpp:945-960`) | Engine has global `ms_lodDistScale` 0x8CD800 and `ms_lowLodDistScale` 0x8CD804 plus timecycle `lodDistMult`; no per-category scale in this repo; env-map capture temporarily forces 0.1/0.12 (`envmap.cpp:1542-1558`) | PARTIAL | M |
| V5-02 | Screen-size-driven LOD / impostor switch | `texRes = screenW*width/(dist*2*tanHFOV)`; fade from billboard tex size (`forest.h:442-453`); imposter `size = radius/dist` vs FOV-scaled thresholds (`TreeImposters.cpp:508-543`) | Sprite switch by 2D distance with configurable range (`Vegetation.cpp:174-175, 461-466`); mesh LOD by AABB distance | No projected-size metric. Grass uses Euclidean distance thresholds (`PC_GrassRenderer.cpp:304-324`); SA LOD uses fixed model draw distance | GAP | S-M |
| V5-03 | Dithered / stochastic LOD cross-fade | 2x2 stipple discard from a 16-bit mask LUT (`common.fxh:3324-3341`; `ShaderLib.cpp:844-891, 1025-1049`); alpha steps 32/16 per 33 ms (`LodMgr.h:136-171`); grass stochastic dissolve (`BatchCS.fxh:77-158`) | 8-bit dissolve ref between old and new LOD, distance-banded (`ObjectsTree_Jobs.cpp:1172-1245`) | Alpha-sorted fading list with plain blending (`envmap.cpp:520-552`); tree cutout is an alpha-test threshold (`treeWind.cpp:226-252`); no ordered/stochastic dither | PORT | M |
| V5-04 | Multi-level LOD hierarchy (HD -> LOD -> SLOD containers) | 7 LOD types, child-depth table, 16-bit per-level distances, parent fade-down (`LodTypes.h:36-45, 168-169`; `LodMgr.h:127-190`; `LodAttach.cpp:26-94`) | Object-manager LOD chain per object plus sprite tier; no SLOD container levels in `Vegetation.cpp` | Single HD/LOD parent link (`m_pLod`, child counters, `gta.h:122-124`), `CLODAtomicModelInfo` related model, 299/3000 draw-distance split | PARTIAL | L |
| V5-05 | Baked billboard / impostor for distant trees | `grmImposter` colour/shadow/normal targets; 8-view bake; 16-entry 64x64 cache; 8-normal base-16 angle atlas (`treedata.h:156-160`; `RenderPhaseTreeImposters.cpp:197-255`; `billboard_nobump.fx:367-435, 538-595`) | Sprite info per vegetation instance (`Vegetation.cpp:183-236, 461-466`) | None. Distant trees are LOD models or full models; no billboard/impostor path | DEFER | M-L |

---

## 5. Notes on the five rows

- **V5-01** is mostly data plumbing on our side: the two global SA scalars already
  exist and are already written by the env-map path. A per-category multiplier
  (buildings / roads / vegetation) requires locating the SA visibility code that
  consumes `ms_lodDistScale`, which is engine-side and not in this repo. The
  `Plan - Streaming and LOD Loading Improvements` notes in the RE vault list the
  same idea ("Per-category lodDistance scaling ... RAGE GetEntityTypeScale
  pattern") as unshipped and blocked on address verification. Effort M is for the
  verification, not the arithmetic.
- **V5-02** can be split. The *metric* is pure CPU math and could improve grass
  fades immediately (S). Turning it into an actual LOD/impostor *switch* needs
  multiple models per plant/tree, which is content work (M).
- **V5-03** has a cheap, self-contained half: a 2x2 ordered dither can be written
  in ps_3_0 (`VPOS` is available) for grass/foliage cutout and fading, without
  touching LOD selection. Applying it to HD/LOD transitions needs an engine hook
  into the fading list. M.
- **V5-04** is the architectural row. SA's single HD/LOD link cannot express
  SLOD containers without engine-level changes to streaming and visibility.
  Keep it as a reference row; do not start it without a concrete budget.
- **V5-05** overlaps `VEG-09` in `veg-V1-inventory.md` (baked tree imposter with
  normal atlas). The runtime is ALU + `tex2D`; the real cost is an offline
  imposter baker for SA tree models. Treat it as the LOD-side duplicate of
  VEG-09 and implement once.

---

Fix type: veg-lod | Lane V5 | Read-only | Files: docs/reports/veg-V5-lod.md
