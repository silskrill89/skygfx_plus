# veg-O4: our atomic draw framework as the vegetation reuse target

Lane O4 (read-only). Project: `C:\Dev\shaisse_hub\skygfx_plus`. No code modified;
this report is the only write.

Sources read: `src/core/main.cpp`, `src/render/buildingPipe.cpp`,
`src/render/vehiclePipe.cpp`, `src/render/pipelinecommon.cpp`,
`src/entities/chars.cpp`, `src/render/PC_GrassRenderer.cpp`,
`src/render/PC_PlantsMgr.cpp`, `src/render/GrassSystem.h`,
`src/render/treeWind.cpp`, plus the RAGE/CE lane reports
(`docs/reports/rage-vegetation-terrain.md`, `docs/reports/cryengine-vegetation-terrain.md`)
for the matrix columns, and the live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
for measured counters.

Note on the log: its header says `skygfx build DrawSMAA-hoist d0886dd+1`, i.e. an
older build than this checkout (HEAD `18f5303`), and that session ran
`pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7`. Counter values below are
real measurements of that session, not of this source tree; the `[PBRConst]`
counter in particular does not exist in that build.

---

## 1. Call graph of the atomic draw framework

Every model in the scene reaches the device through RW's atomic render:

```
RpClumpRender (0x749B20)                      [chars.cpp:1805-1808 wraps its 9 call sites]
 └─ per atomic: RpAtomicRender
     └─ atomic->renderCallBack (function pointer on the RpAtomic)
         ├─ DEFAULT pipeline   -> AtomicDefaultRenderCallBack (0x7491C0)
         │    └─ our hook: myDefaultCallback (main.cpp:891-1126)
         │         └─ chars chain over it: chars_pedHookCb (chars.cpp:1795-1802)
         │              ├─ skinPipe atomic -> chars_renderPedAtomic (chars.cpp:1711-1784)
         │              └─ everything else -> previous callback (myDefaultCallback)
         ├─ GRASS atomics     -> grassRenderCallback (main.cpp:743-811)
         ├─ BUILDING pipeline -> CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch (buildingPipe.cpp:3084)
         │                        ├─ ..._PS2 (buildingPipe.cpp:1423) / ..._Xbox (1747) / ..._Sphere (1914)
         │                        └─ ..._PBR (buildingPipe.cpp:2374-3081)
         └─ VEHICLE pipeline  -> CCustomCarEnvMapPipeline__CustomPipeRenderCB_Switch (vehiclePipe.cpp:4687)
                                  ├─ ..._PS2 (1527) / ..._Xbox (2056) / ..._leeds (2314) / ..._mobile (2500)
                                  ├─ ..._Env (4467)
                                  └─ ..._EnvPBR (vehiclePipe.cpp:3130-...)
```

Key facts that shape any vegetation pass:

- The default callback is the *only* path shared by atomics without a custom
  callback (peds, props, pickups, markers). `0x7491C0` is hooked once
  (main.cpp:5753) and `chars.cpp` chains over the installed E9 target instead of
  re-hooking (chars.cpp:1786-1802). That chain pattern is the safe way to add a
  second owner without fighting another mod.
- Custom-callback atomics never reach `myDefaultCallback`. Grass atomics are
  assigned `grassRenderCallback` directly on the 8 shared plant models
  (main.cpp:1462-1467, installed from `CPlantMgr_Initialise`, hooked at
  `0x5BF8EA`, main.cpp:5754). Tree atomics are ordinary world atomics, so they
  flow through the building Switch.
- All pipe groups implement the same three-layer state contract: L1 = RW
  render-state cache, L2 = RW D3D9 driver `pending[]`, L3 = raw `IDirect3DDevice9`.
  Enter/exit pairs live in `pipelinecommon.cpp` (`pipeEnterCullMode` :1664,
  `pipeExitCullMode` :1694, `pipeEnterAlphaMode` :1870, `pipeExitAlphaMode` :2047).
- The ped path adds a *span* on top: the 19-Get/~20-set entry contract runs once
  per clump (opened by the first ped atomic, closed when `RpClumpRender`
  returns), not once per atomic. `CharsPedSpan` is documented at
  chars.cpp:867-880; the RpClumpRender wrapper is chars.cpp:1819-1839, installed
  on 9 `E8 rel32 -> 0x749B20` sites (chars.cpp:1814-1817, 8/9 hooked in the live
  log because one site was already owned).

### Grass sub-graph (the vegetation analogue of the ped span)

```
CPlantMgr::Render                      (PC_PlantsMgr.cpp:397-635; saves 4 states at 491-494, restores 628-632)
 └─ per plant slot / LocTri: AddTriPlant (PC_PlantsMgr.cpp:599)
     └─ CGrassRenderer::FlushTriPlantBuffer (PC_PlantsMgr.cpp:614 -> PC_GrassRenderer.cpp:150)
         └─ CPPTriPlantBuffer::Flush         (PC_GrassRenderer.cpp:574-633)
             └─ CGrassRenderer::DrawTriPlants(PC_GrassRenderer.cpp:273-532)
                 └─ per TriPlant: matrix save (354), material dedupe (390-401),
                    per plant: RpAtomicRender(pAtomic) (518)
                     └─ grassRenderCallback (main.cpp:743-811)
```

---

## 2. Per-atomic cost table

Cost classes: **rw** = RW cache get/set, **drv** = RW D3D9 driver get/set,
**dev** = raw device get/set, **draw** = pipeline execute.

### Ped path (span-based)

| # | Stage | Work per invocation | file:line |
|---|-------|---------------------|-----------|
| P1 | chain dispatch | 2 pointer tests + indirect call | chars.cpp:1795-1802 |
| P2 | span ensure | key compare (clump ptr or atomic ptr) | chars.cpp:1696-1704 |
| P3 | dual gate | 1 rw get + `atomicHasAlpha` (memoised per geometry, 64 slots) | chars.cpp:1739-1745, 906-928 |
| P4 | stage-0 resync | park/set texture resync (lever `pedTexResync`) | chars.cpp:1748 |
| P5 | cull re-assert | `pipeForceCullMode`: 2 rw set + 1 drv get + 1 dev set | chars.cpp:1751 -> pipelinecommon.cpp:1635-1661 |
| P6 | draw, dual | 2x (rw/raw alpha writes) + 2 draw | chars.cpp:1753-1771 |
| P7 | draw, single | 1 draw | chars.cpp:1772-1773 |
| P8 | SEH fence | `__try/__finally`, abort closes span on fault | chars.cpp:1735-1781 |

Span-level cost (amortised over ~10-15 atomics per ped, chars.cpp:868-871):
`chars_opaqueCapture` (1343), `pipeEnterCullMode` (1349), `pipeEnterAlphaMode`
(1363: 5 rw gets, then fast-path pin check; slow path adds 5 drv gets, ~10 rw/drv
writes and device get/sets, pipelinecommon.cpp:1888-2026), ZWRITE three-layer
guard (1365-1395), `pipeForceAlphaBlock` (1402 -> buildingPipe.cpp:1127, with its
own epoch fast path at 1166-1169), exit contract (1431-1470).

### Building path (per atomic, per mesh inside)

| # | Stage | Work per invocation | file:line |
|---|-------|---------------------|-----------|
| B1 | Switch contract | enter cull + enter alpha + force alpha + exits | buildingPipe.cpp:3106-3163 |
| B2 | PBR entry | dedupe reset, 1 rw cull get, IBL ensure, alpha re-assert (~10 sets + 2 gets), force cull, force alpha | buildingPipe.cpp:2376-2455 |
| B3 | WVP compose | 2 bitwise matrix compares (memcmp 64B each) + 2 mat4 mul on miss | buildingPipe.cpp:2478 -> pipelinecommon.cpp:581-618 |
| B4 | world matrix | `pipeGetWorldMatrix` + 4-reg VS upload | buildingPipe.cpp:2492-2493 |
| B5 | eye VS const | cached (`BLDC_EYE_VS`); PS c2 always uploaded | buildingPipe.cpp:2515-2526 |
| B6 | VS lights | 2 light uploads + 12 zero-register uploads | buildingPipe.cpp:2532-2542 |
| B7 | PS lights | cached (`BLDC_LIGHTS`) or 2 uploads + 12 zeros | buildingPipe.cpp:2549-2566 |
| B8 | env map | SetupEnv + 3-reg VS upload | buildingPipe.cpp:2570-2571 |
| B9 | per mesh | texture dedupe (tex+raster+d3d+sampler key), VS/PS const dedupe (16-slot table), PBR c22/c23 dedupe | buildingPipe.cpp:110-198, 2867-2885 |
| B10 | exit | ~20 raw unbind/sampler calls, shader unbinds, throttled log | buildingPipe.cpp:3040-3080 |

### Vehicle path (per atomic, per mesh inside)

| # | Stage | Work per invocation | file:line |
|---|-------|---------------------|-----------|
| V1 | Switch contract | enter cull + enter alpha + force alpha + exits | vehiclePipe.cpp:4707-4797 |
| V2 | EnvPBR entry | 1 rw cull get, IBL ensure, force cull, force alpha | vehiclePipe.cpp:3196-3224 |
| V3 | WVP + world | compose + 4-reg upload + 4-reg world | vehiclePipe.cpp:3251-3254 |
| V4 | eye / view rot | `pbrConstReuse` for VS c34 and PS c25-c27; PS c2 uncached | vehiclePipe.cpp:3270-3294 |
| V5 | lights | `RwMatrixInvert` per atomic + `uploadLights` | vehiclePipe.cpp:3295-3303 |
| V6 | state snapshot | 6 rw gets + 2 rw/drv gets | vehiclePipe.cpp:3321-3338 |
| V7 | profile | `ResolveReflectionProfile` once per draw | vehiclePipe.cpp:3343 |
| V8 | constants | c44, c28, PS light block (`pbrConstReuse`), throttled log | vehiclePipe.cpp:3354-3417 |

### Grass path (per plant, inside one TriPlant)

| # | Stage | Work per invocation | file:line |
|---|-------|---------------------|-----------|
| G1 | per TriPlant | center distance (1 sqrt) + far cull; model select; matrix save (64B); seed set | PC_GrassRenderer.cpp:301-358 |
| G2 | per TriPlant | material dedupe (atomic + texture + RGBA) | PC_GrassRenderer.cpp:390-401 |
| G3 | per plant | 2 rand + point-in-triangle + near-fade cull (squared distance) | PC_GrassRenderer.cpp:414-447 |
| G4 | per plant | matrix basis write + XY/Z scale + wind bend + `RwMatrixUpdate` | PC_GrassRenderer.cpp:462-515 |
| G5 | per plant | `RpAtomicRender` -> callback | PC_GrassRenderer.cpp:518 |
| G6 | callback | optional PS c0, cull patch, dual/single draw, restore | main.cpp:743-811 |
| G7 | per TriPlant | matrix restore (64B) | PC_GrassRenderer.cpp:526 |

---

## 3. Measured per-atomic overhead (live log)

`skygfx_dbg.log`, 22:08-22:10, build `d0886dd+1`:

| Counter | Emission site | Samples | Measured |
|---|---|---|---|
| `[BldDedup] bind_skips / const_skips / tex_skips` | buildingPipe.cpp:160-168, logged at :1742/:1909/:2016/:3080 every 600 callbacks | 11,172 lines | avg per 600 callbacks: bind 2060.5, const 4121.1, tex 56.3 -> **per callback: 3.43 VS/PS binds, 6.87 constant regs (= 3.43 c22/c23 blocks, counted +2 at buildingPipe.cpp:2878), 0.094 texture binds elided** |
| `[WVPCache] hits / misses` | pipelinecommon.cpp:611-615, global 2 s throttle | 12 lines | 13,812,074 hits / 23,928 misses = **99.827 % hit rate**; 2 lookups per atomic (view + proj, pipelinecommon.cpp:590-610) -> ~6.9 M atomic transforms over the sampled window |
| `[PBRConst] blocks_uploaded / blocks_reused` | buildingPipe.cpp:2094-2102, vehiclePipe.cpp:2747-2755 | **0 lines in this log** (not in that build) | source only: per-600-callback upload vs reuse for VS eye / PS lights; the reuse path is `bldConstReuse` (buildingPipe.cpp:2049-2067) / `pbrConstReuse` (vehiclePipe.cpp:2700-2718) |

Reading: the WVP transpose cache already absorbs essentially all per-atomic
matrix work (misses are camera changes), while the constant/bind dedupe saves
~3.4 binds and ~3.4 PBR blocks per PBR-style callback. Those are the two
mechanisms a vegetation pass should reuse rather than reinvent. `[PedContract]`
in the same log: `span wrapper on 8/9 call sites`, `0x7491C0 chained
(prev=...)`.

---

## 4. Recommended hook points for grass/tree passes

Ranked by state churn (least new save/restore first):

| Hook | file:line | Scope | Why minimal churn |
|---|---|---|---|
| H1 `CPlantMgr::Render` | PC_PlantsMgr.cpp:397-635 | whole grass pass | Already brackets 4 states (save 491-494, restore 628-632) and sets the plant render mode (497-506). Pass-level shader bind + one-time constants go here, like the building Switch does at buildingPipe.cpp:3106-3163. No new save/restore needed. |
| H2 `DrawTriPlants` per TriPlant | PC_GrassRenderer.cpp:273-532 (save 354, restore 526) | one TriPlant = many plants | The natural "span": one matrix save/restore and one material dedupe already bracket it. Per-instance wind phase / VS constants belong here, once per TriPlant, not per plant. This is the grass analogue of `CharsPedSpan` (chars.cpp:867-880). |
| H3 `grassRenderCallback` | main.cpp:743-811 | one plant atomic | Already the per-atomic state owner (cull patch, dual pass, restore). Keep it unchanged except for genuinely per-atomic uniforms (the `ps2ModulateGrass` c0 upload at 749-753 is the template). |
| H4 building PBR callback | buildingPipe.cpp:2476-2493 (transform), 2514-2526 (eye const), 2578-2582 (WIND VS param branch) | one tree atomic | Reuses the existing `BLDC_*` `bldConstReuse` cache instead of adding new state; `TreeWind_ApplyToTransform` at :2486-2487 is already the per-atomic tree hook on the PBR-VS path. |
| H5 default-callback chain | main.cpp:5753 + chars.cpp:1795-1802 | any atomic on the default pipeline | Chain-over-the-installed-target pattern; no ownership conflict, no second hook of 0x7491C0. |
| H6 `RpClumpRender` span | chars.cpp:1814-1859 | clump | Only if vegetation becomes clump-based; 9 call sites are already enumerated and guarded by an `E8`/target check. |

Rule of thumb from the ped lane: the entry/exit contract is expensive
(19 gets + ~20 sets, chars.cpp:867-871), so it must be amortised at span level
(H1/H2/H6), never paid per plant or per tree atomic. Per-atomic hooks (H3/H4)
should only write uniforms that change per atomic.

---

## 5. Candidate matrix rows

Columns: RAGE / CE summarize the two lane reports; "ours" is this tree as it
exists today. Effort: S < 1 day, M 1-3 days, L 1-2 weeks, XL > 2 weeks.

| id | feature | RAGE | CE | ours | verdict | effort |
|----|---------|------|----|------|---------|--------|
| V1 | Per-instance grass wind in VS | Vertex-painted wind params (color0 rgba), 3 smoothed triangle basis waves + SFX gust field, soft clamp (`trees_windfuncs.fxh`, `grass.fx:682-697`) | Painted masks, 4 triangle waves, quadratic main bend, length-preserving (`ModificatorVT.cfi _DetailBending/_MainBending`) | CPU matrix bend per plant (`PC_GrassRenderer.cpp:499-513`); tree CPU tilt (`buildingPipe.cpp:2486-2487`) + WIND VS only on PS2/Xbox pipes (`buildingPipe.cpp:2578-2582`) | ADOPT - highest visual payoff, per-TriPlant span already exists | M |
| V2 | Tree branch-bend wind in PBR VS | Branch bend around pivot, stiffness from vertex alpha, soft clamp (`trees_windfuncs.fxh:381-440`) | Detail + main bending, edge motion along normal xy (`Vegetation.cfx`) | PBR VS has no wind; CPU tilt is the substitute; `treeWind.cpp` is alpha-profile only (`treeWind.cpp:1-16`) | ADOPT - closes the one WIND gap the doc already flags at `buildingPipe.cpp:2479-2487` | M |
| V3 | Vegetation translucency / backlight | Subsurface and backlight terms in tree shading | Leaf translucency, normal-view dependency, back shading (`Vegetation.cfx:118-151,654-718`) | `TreeAlpha` profile (`treeWind.cpp:119-286`) + one grass PS; no backlight term | ADOPT - cheap PS term, fits H3/H4 without new state | S |
| V4 | Grass LOD tiers | LOD0/1/2 + compute batch cull (`grass.fx:647-1006`) | Engine-side vegetation LOD | Single mesh; near/far alpha fade only (`PC_GrassRenderer.cpp:318-324,362-372`) | DEFER - needs model variants and a per-set model table first | L |
| V5 | GPU batching / instancing | Compute batch + indirect args (`BatchCS.fxh:77-242`) | Per-instance buffers / instanced draws | Per-plant `RpAtomicRender` (`PC_GrassRenderer.cpp:518`); `grassInstancing` is inert (`main.cpp:1469-1474`, `GrassSystem.h:17-39`) | SKIP for D3D9/SM3 - the callback chain is per-atomic by construction and the plant pipeline is fixed-function-level | XL |

---

## 6. One-paragraph verdict

Our atomic framework already contains everything a vegetation pass needs:
a per-atomic choke point with a chainable owner (`0x7491C0`), a span pattern
that amortises the expensive three-layer contract (`CharsPedSpan`), and two
working dedupe caches (`[BldDedup]`, `[WVPCache]` at 99.83 % hit) that make
per-atomic state writes nearly free. The cheapest vegetation win is to mirror
the ped span on the grass side - pass scope at `CPlantMgr::Render`, TriPlant
span in `DrawTriPlants` - and to reuse `bldConstReuse` for tree wind constants
in the PBR building callback. Instancing (V5) is the one feature the framework
actively works against and should not be attempted in this renderer generation.
