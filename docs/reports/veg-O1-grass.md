# veg-O1: the grass pipeline, end to end

Lane O1 (read-only). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
No code was modified; this report is the only write.

Files traced: `src/render/PC_GrassRenderer.cpp/.h`, `PC_PlantsMgr.cpp/.h`,
`PC_PlantsMgr_overlay.cpp`, `GrassSystem.h`, plus the live exe-side grass path in
`src/core/main.cpp` and the RW entry macro in `external/d3d9/rpworld.h`.

---

## 0. Bottom line

1. **The "plant island" is dormant in this checkout.** `PC_PlantsMgr.cpp` and
   `PC_PlantsMgr_overlay.cpp` have never been in a committed vcxproj
   (`.serena/agent-reports/w78-grass-instancer.md:72-75`); `PC_GrassRenderer.cpp`
   is in HEAD's project but was dropped by the working-tree project
   (`git diff build/skygfx.vcxproj`, `-` lines for `PC_GrassRenderer.cpp/.h`);
   and nothing in `src/` calls `CPlantMgr::Render` (grep; same finding in
   `w78-grass-instancer.md:108-111`). Only a stale
   `build/obj/Release/PC_GrassRenderer.obj` remains.
2. **The live grass path is the game exe's own plant manager** plus our patches
   (`0x5DADB7`, `0x5DAE61`, `0x5DAEC8`, `0x5DDB3D`) and
   `grassRenderCallback` installed on the 8 shared plant atomics
   (`main.cpp:1461-1467`).
3. **The hot spot is structural: one full `RpAtomicRender` per plant**, doubled
   by the dual-pass path, with no LOD and no batching (`PC_GrassRenderer.cpp:518`,
   `main.cpp:777-800`). There is **no measured millisecond cost for any grass or
   vegetation pass anywhere in the tree** (`docs/reports/veg-O5-perf.md:27`).

---

## 1. Pipeline diagram

Two paths share the bottom half. `[LIVE]` = what the shipped ASI does today.
`[ISLAND]` = the ported `CPlantMgr`/`CGrassRenderer` code, reachable only if the
staged `0x53E103` intercept is ever applied.

```
[LIVE]                                        [ISLAND - dormant]
game CPlantMgr::Update (0x5DCFA0)              CPlantMgr::Update            PC_PlantsMgr.cpp:225-277
  builds CPlantLocTri list from colmodels       _ColEntityCache_Update      :254-263, :696-856
                                                _UpdateLocTris (1/8/frame)  :269-273, :1542-1557
                                                  _ProcessEntryCollisionDataSections :940-1008
                                                    _AddLocTris             :1126-1272
                                                      CPlantLocTri::Add     :2012-2101
                                                        area x density -> m_nMaxNumPlants :2059-2082
                                                        3 random seeds      :2075-2077
                                                        move to slot list   :2084-2088
                                                (256-slot LocTri pool, 40-entry entity cache)
        │                                              │
game CPlantMgr::Render (0x5DBAE0)              CPlantMgr::Render            PC_PlantsMgr.cpp:397-635
  called from 0x53E103 (lane report)             for slot 0..3:
  game CGrassRenderer::DrawTriPlants               for each LocTri in close list :528-612
  (0x5DC0A0)                                        frustum test (per pdi!)    :539
    per plant: RpAtomicRender                        fill PPTriPlant           :546-598
        │                                            CGrassRenderer::AddTriPlant :599
        │                                              -> PPTriPlantBuffer[32] (auto-Flush)
        │                                            CGrassRenderer::FlushTriPlantBuffer :614
        │                                              CPPTriPlantBuffer::Flush :574-633
        │                                                save RNG seed        :624-625
        │                                                DrawTriPlants        :627
        │                                                restore RNG seed     :631
        │                                              CGrassRenderer::DrawTriPlants :273-532
        │                                                per TriPlant:
        │                                                  pAtomic = models[model_id] :328-336
        │                                                  frame/matrix fetch  :337-350
        │                                                  save 64B matrix     :354
        │                                                  seed = (uint32)seed :357-358
        │                                                  dist = |center-cam| :301-302
        │                                                  far-fade cull       :318-325
        │                                                  colour/alpha        :360-385
        │                                                  material upload     :387-401
        │                                                  per plant i < num_plants :411-520
        │                                                    s,t = RNG         :414-415
        │                                                    barycentric pos   :417
        │                                                    near-fade cull    :419-447
        │                                                    alpha==0 skip     :450-460
        │                                                    matrix write      :469-494
        │                                                    wind shear        :502-506
        │                                                    RwMatrixUpdate    :515
        │                                                    RpAtomicRender    :518
        │                                                  restore 64B matrix  :526
        ▼                                              ▼
   RpAtomicRender (macro) = atomic->renderCallBack(atomic)   external/d3d9/rpworld.h:2736
        │
        ▼
   grassRenderCallback                                  main.cpp:743-811
     ps2ModulateGrass -> grass PS + c0 colour            :749-753
     backfaceCull=0 -> CULLNONE, restore after           :760-763, :806-807
     dual pass (dualPassGrass && zwriteThresholdGrass)   :777-800
        leg 1: ZWRITE on  + ALWAYS/GREATEREQUAL@zt  -> RxPipelineExecute :795
        leg 2: ZWRITE off + LESS@zt                -> RxPipelineExecute :798
     single pass otherwise                              :802
        │
        ▼
   RW D3D9 atomic pipeline (game exe): instance node reads the frame LTM
   (RwFrameGetLTM, wrapper src/rw/gta.cpp:77 -> 0x7F0990), builds WVP, submits
   the mesh, draws. Our direct matrix write is what that node reads.
```

---

## 2. Per-plant loop (the core)

`CGrassRenderer::DrawTriPlants` (`PC_GrassRenderer.cpp:273-532`):

| Step | Evidence | Notes |
|---|---|---|
| Far-distance setup | `:308-318` | `farDist = m_farDist` (60 at init, `PC_PlantsMgr_overlay.cpp:555`) or half at lower FX quality; `farFadeLimit = farDist + 20`. |
| Per-TriPlant distance | `:301-302` | `Magnitude()` = one `sqrt` per TriPlant, centre only. |
| Far cull | `:320-325` | Whole TriPlant skipped when `dist > farFadeLimit`; no per-plant far test. |
| Model/frame/matrix | `:328-350` | `plantModelsTab[model_id]` (4 models/set, `PC_GrassRenderer.h:28`), NULL-guarded. |
| Matrix save | `:354` | `RwMatrix origMatrix = *pRwMatrix` - 64 B per TriPlant. |
| Seed | `:357-358` | `CGeneral_SetRandomSeed((uint32)seedValue)` - see finding F2. |
| Alpha | `:360-372` | Linear far fade over `FAR_FADE_OUT = 20` (`:304`); `MAX_PLANT_ALPHA` is unused (`:305`). |
| Intensity | `:375-385` | Computed once per TriPlant; `intensityVar` is read into an unused local at `:377` and the per-plant additive term is commented out at `:378`. |
| Material upload | `:387-401` -> `:245-257` | Deduped on (atomic, texture, RGBA). A miss runs `RpGeometryForAllMaterials` -> `RpMaterialSetColor` + `RpMaterialSetTexture`. |
| Per-plant loop | `:411-520` | `count = num_plants`. |
| Placement | `:414-417` | 2 RNG draws (s,t), then `GenPointInTriangle` (`PC_GrassRenderer.h:147-163`). |
| Near fade | `:419-447` | `nearFadeLimit = m_closeDist - 2` (`m_closeDist = 3`, overlay `:555`). Squared compare when the limit is > 0 (`:430-438`), else `sqrt`. Skip path consumes 3 dummy RNG draws (`:443-445`) to keep the stream aligned. |
| Zero-alpha skip | `:450-460` | Consumes 3 dummy RNG draws, skips matrix + draw. |
| Matrix write | `:469-479` | Identity basis + `posPlant`, `rwMATRIXTYPENORMAL`. Comment at `:480` is stale ("this doesn't work"). |
| Scale | `:486-494` | `right.x *= scaleXY`, `up.y *= scaleXY`, `at.z *= scaleZ`; per-plant RNG variation. |
| Wind | `:502-506` | `at.x = at.y = (1 + var*rand) * m_windBending * wind_bend_scale` (absolute assignment). |
| Matrix commit | `:515` | `RwMatrixUpdate` (wrapper `src/rw/gta.cpp:183`). |
| Draw | `:518` | `RpAtomicRender(pAtomic)`. |
| Restore | `:526` | One 64 B restore per TriPlant. |

**RNG model.** The island uses a private 32-bit LCG (`PC_GrassRenderer.cpp:47-60`)
rather than the game's `CGeneral`. RNG is consumed 5x per plant on every path
(2 placement + 3 variation), and `Flush` saves/restores the global stream around
the draw (`:624-631`). `PC_PlantsMgr.cpp` uses the game `CGeneral` for the seed
(`:2075-2077`, `:339`) - two streams.

**Buffer.** `PPTriPlantBuffer` holds 32 `PPTriPlant` (`PC_GrassRenderer.h:21`),
auto-flushes on overflow (`PC_GrassRenderer.cpp:640-657`) and on model-set change
(`:665-677`). `AddTriPlant` is a struct copy (`:129-142`).

---

## 3. Matrix handling

- The plant frame is parentless (`RwFrameCreate` at `PC_PlantsMgr_overlay.cpp:443-450`),
  so the frame LTM that the RW instance node reads is derived from `modelling`.
- The loop writes `modelling` directly and never calls `RwFrameUpdateObjects`
  (wrapper `src/rw/gta.cpp:201`). `RwMatrixUpdate` only refreshes matrix flags -
  the optimization is documented at `PC_GrassRenderer.cpp:462-468` and in
  `GrassSystem.h:21-25`.
- Final basis is diagonal-plus-shear: `right=(sXY,0,0)`, `up=(0,sXY,0)`,
  `at=(bending,bending,sZ)`. The `at` row is **not renormalised**, so the model
  stretches by roughly `sqrt(2*bend^2 + sZ^2)`. CE renormalises
  (`docs/reports/veg-V3-grass.md:89-92`); RAGE does not either.
- There is no terrain orientation, no rotation, and no per-plant phase
  (rows V3-1/V3-2 in `veg-V3-grass.md:243-244`).
- `pLTM` in the signature is never read (`PC_GrassRenderer.h:52`,
  `PC_GrassRenderer.cpp:273`).

---

## 4. Culling

| Level | Where | Behaviour |
|---|---|---|
| LocTri sphere vs camera frustum | `PC_PlantsMgr.cpp:377-387`, called `:539` | Radius inflated 1.75x at `:2040`. **The call is inside the per-pdi loop (`:536-541`), so it repeats up to `CPLANT_SURF_PROP_PLANTDATA_NUM` times per triangle.** |
| LocTri distance | `PC_PlantsMgr.cpp:742`, `:1218-1225` | LocTris farther than `CPLANT_TRILOC_FAR_DIST = 100` are released. |
| TriPlant far fade | `PC_GrassRenderer.cpp:318-325` | Centre distance > `farDist + 20` (~80) skips the whole TriPlant. |
| Plant near fade | `PC_GrassRenderer.cpp:419-447` | < 1 m from camera is skipped. |
| Per-plant far / frustum | none | Every surviving plant executes the full atomic pipeline; no atomic bounding-sphere early-out before `:518`. |

The RW pipeline still clips triangles later, but the per-atomic instance/submit work
is paid for every plant.

---

## 5. Riding `RpAtomicRender`

`RpAtomicRender` is a macro: `atomic->renderCallBack(atomic)`
(`external/d3d9/rpworld.h:2736`). The chain is:

```
DrawTriPlants (PC_GrassRenderer.cpp:518)
  -> grassRenderCallback (main.cpp:743-811)        [renderCallBack of the 8 plant atomics]
     -> RxPipelineExecute(pipe, atomic, 1)          :795 / :798 / :802
        -> RW D3D9 atomic pipeline in the exe
           -> instance node reads RwFrameGetLTM -> WVP -> draw
```

`grassRenderCallback` is installed once per plant atomic in `CPlantMgr_Initialise`
(hooked at `0x5BF8EA`, `main.cpp:5754`), over the two game tables
`plantTab0 = 0xC039F0`, `plantTab1 = 0xC03A00` (`main.cpp:739-740, 1461-1467`).
This callback is the *only* part of the grass stack that is live in both worlds.
It is also why the island deliberately keeps `RpAtomicRender` instead of building
its own vertex buffer (`GrassSystem.h:31-39`).

---

## 6. Hot spots (ranked)

| # | Hot spot | file:line | Why it costs |
|---|---|---|---|
| H1 | One full atomic draw per plant | `PC_GrassRenderer.cpp:518` inside `:411-520` | `RpAtomicRender` = callback + pipeline execute + instance + submit per plant. Minimum `num_plants = 8` (`PC_PlantsMgr.cpp:555-558`), so >= 8 full draws per pdi per TriPlant. No LOD, no batch. |
| H2 | Dual-pass doubles H1 | `main.cpp:777-800` | Two `RxPipelineExecute` per atomic when `dualPassGrass && zwriteThresholdGrass > 0` (default threshold 128, `main.cpp:4005-4007`). |
| H3 | Material churn | `PC_GrassRenderer.cpp:390-401` -> `:245-257` | On every colour/alpha change: `RpGeometryForAllMaterials`, `RpMaterialSetColor`, possibly `RpMaterialSetTexture` (which can invalidate pipeline instance data). Alpha varies per TriPlant, so dedupe often misses. |
| H4 | Matrix write + commit | `PC_GrassRenderer.cpp:469-515` | ~15 scalar writes + `RwMatrixUpdate` (game RW call) per plant. |
| H5 | RNG per plant | `:414-415, :487, :493, :503` | 5 LCG calls per plant, plus dummy draws on skipped plants. |
| H6 | Per-TriPlant sqrt | `:301-302` | One `Magnitude()` per TriPlant; not hoistable without a squared far test. |
| H7 | LocTri walk + repeated frustum test | `PC_PlantsMgr.cpp:528-541` | Sphere test repeated per pdi instead of once per triangle; per-pdi `PPTriPlant` fill (`:546-598`). |
| H8 | Buffer flush churn | `PC_GrassRenderer.cpp:574-633`, `:640-657` | Flushes every 32 TriPlants; each flush saves/restores the RNG. |
| H9 | Update-side collision processing | `PC_PlantsMgr.cpp:940-1008`, `:1152-1272`, `:2034-2088` | Per candidate triangle: 3 world-space transforms, 7 `MagnitudeSqr` (`:1191-1225`), area cross+sqrt, 3 RNG seeds, density multiply. 1/8 of LocTris per frame (`:272`), entity cache every 32 frames (`:254`). |
| H10 | State save/restore | `PC_PlantsMgr.cpp:485-506`, `:621-632` | ~4 gets + ~10 sets per `Render`, negligible versus H1. |

---

## 7. Measured costs from past lane reports

Classes as in `veg-O5-perf.md`: **[M]** measured, **[E]** documented estimate,
**[S]** structural fact.

| Class | Claim | Number | Source |
|---|---|---|---|
| M | Grass/vegetation pass cost | **none measured** - no ms figure exists for any vegetation, grass, tree or SSS pass | `docs/reports/veg-O5-perf.md:27` |
| M | Whole-scene HUD FPS in frames containing vegetation (not vegetation cost) | 80 / 78 / 48 / 60 FPS | `veg-O5-perf.md:16`; `docs/artifacts/screenshot-catalog-diff.md:92-97` |
| M | Normal-map + experimental-postfx regression family (not vegetation-specific) | ~7.7 vs 23.8 FPS | `veg-O5-perf.md:13`; `docs/MASTER-TODO.md:32` |
| M | Framework per-atomic overhead, building path (live log) | 3.43 VS/PS binds, 6.87 constant regs and 0.094 texture binds elided per callback; WVP cache 99.827 % hit (~6.9 M transforms) | `docs/reports/veg-O4-atomics.md:151-166` |
| S | Grass draw path | CPU loop, one `RpAtomicRender` per plant; no LOD | `veg-O5-perf.md:21`; `docs/reports/rage-vegetation-terrain.md:259-260` |
| S | Dual pass | doubles draw calls for transparent geometry | `veg-O5-perf.md:20`; `docs/Performance Tuning.md:36` |
| S | `grassInstancing` | inert: no render reader | `veg-O5-perf.md:22`; `main.cpp:1469-1474`; `debugmenu_ui.cpp:2239-2243` |
| E | Feature costs (no measurement method) | Dual pass +5-15 %, PS2 colour modulation +2-3 % | `veg-O5-perf.md:25`; `Performance Tuning.md:27-39` |
| E | Draw-call arithmetic derived from code (not measured) | >= 8 plants per pdi per TriPlant; x2 on dual pass. 100 visible LocTris x 1 pdi x 8 x 2 = 1600 atomic draws/frame | `PC_PlantsMgr.cpp:555-558`, `main.cpp:777-800` |

Caveat: `PERF [pass]` lines are CPU-side QPC timers only; under DXVK a 0.00 ms line
does not mean the pass is free (`veg-O5-perf.md:23`; `docs/DEBUG_PROTOCOL.md:47`).

---

## 8. The L27 / L73 findings

**Neither reference resolves in this checkout.** I did not fabricate content for them.

- `grep -rI "\bL27\b"` / `"\bL73\b"` over `docs/`, `.serena/`, `memory-bank/` and
  `src/` returns nothing except O6's own note.
- O6 already searched for L27 and concluded it lives outside the tree
  (`docs/reports/veg-O6-prior.md:7-10`).
- The lane ledger (`docs/MASTER-TODO.md:147-156`) records only `L1-L21`, `L10`
  and `L16`. L-series IDs appear elsewhere (L36, L39, L40, L45, L51, L54, L64,
  L65, L66, L74, L76) but never L27 or L73.
- I also checked git history and the local session store; no lane report text for
  L27/L73 is present here.

If L27/L73 are lanes from the live orchestration, their reports were never written
into the repo. The parent session should paste the two findings into this file (or
a follow-up) - the grass facts that are documented are in sections 2-7 above.

---

## 9. Other findings from this trace

| Id | Finding | Evidence |
|---|---|---|
| F1 | **Build dormancy.** Plants TUs absent from vcxproj; `PC_GrassRenderer.cpp` removed from the working-tree project (present at HEAD). | `git diff build/skygfx.vcxproj`; `w78-grass-instancer.md:72-75`; `docs/reports/deep-audit-build-docs.md:73` |
| F2 | **Seed cast collapses to 0.** `m_Seed[]` is a float in [0,1) (`PC_PlantsMgr.cpp:2075-2077`), cast with `(uint32)` at `PC_GrassRenderer.cpp:357-358`, so almost every TriPlant restarts the same LCG sequence and repeats the same placement pattern. | `PC_GrassRenderer.cpp:357-358` |
| F3 | **Per-plant intensity variance is not in the tree** even though W8-1's checkpoint describes it as implemented; `intensity_var` is an unused local. | `PC_GrassRenderer.cpp:375-385` vs `.serena/agent-reports/w78-veg-intensity.md:17-30` |
| F4 | **`m_AmbientColor` is computed but unused in the multiply**: the macro body ignores its `AMBIENTCOLOR` argument. | `PC_PlantsMgr.cpp:284-321`, `:582-586` |
| F5 | **`GrassSystem.h` is dead and un-includable** (duplicate `PPTriPlant`/`CGrassRenderer`); no TU includes it. Its `grassInstancing` claim is contradicted by the implementation and by `debugmenu_ui.cpp:2239-2243`. | `GrassSystem.h:12-41`; `w78-grass-instancer.md:186-204` |
| F6 | **Header conflict blocks the island build**: the stub `PlantSurfPropMgr.h` declares `ms_props[178]` only, while the island uses `CPlantSurfProp`, `m_SurfPropTab`, `GetSurfProperties`, `LoadPlantsDat`. | `src/entities/PlantSurfPropMgr.h:7-30`; `PC_PlantsMgr_overlay.cpp:748-1109`; `w78-grass-instancer.md:180` |
| F7 | **Two RNG streams**: game `CGeneral` for LocTri seeds, private LCG for placement. | `PC_PlantsMgr.cpp:2075-2077`; `PC_GrassRenderer.cpp:47-60` |
| F8 | **`WindTabel[]` has no definition in the tree** (extern "defined in Entity.cpp"). | `PC_PlantsMgr.cpp:329`; `MASTER-TODO.md:78` |

---

## 10. Candidate matrix rows (5)

Format: `id | feature | RAGE | CE | ours | verdict | effort` (S < 1 day,
M 1-3 days, L > 3 days).

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| GR-01 | Per-plant intensity variance | Per-instance params + vertex-colour amp/phase (`grass.fx:682-697`, per `veg-V3-grass.md:73-81`) | Per-vertex detail bend, speed x height (`ModificatorVT.cfi:761-763`) | Once per TriPlant only; `intensity_var` unused and the per-plant term commented (`PC_GrassRenderer.cpp:375-385`) | **PORT** - restores W8-1's documented intent; RNG stream must grow by one draw per plant | S |
| GR-02 | Per-TriPlant seed determinism | Shared seed + position hash for per-instance phase (`BatchInstancing.fxh:42-47`, `grass_batch.fx:984-995`) | Per-object phase from world position (`ModificatorVT.cfi:774-776`) | `(uint32)` of a [0,1) float -> 0 for nearly every TriPlant; every triangle replays one sequence (`PC_GrassRenderer.cpp:357-358`) | **FIX** - hash seed to 32 bits (e.g. `seed * 2^32`) and keep the save/restore | S |
| GR-03 | Frustum-cull granularity | Per-instance AABB in compute cull (`BatchCS.fxh:241-360`) | Object-manager cull/batch (`Vegetation.cpp:777-789`) | Per-LocTri sphere test repeated inside the pdi loop (`PC_PlantsMgr.cpp:536-541`), radius x1.75 (`:2040`); no per-plant or per-atomic test | **FIX** - hoist the sphere test out of the pdi loop; optionally reject per plant with a squared test | S |
| GR-04 | Grass draw batching | SM4+: 256-instance CB buckets + CS cull + indirect (`grass.fx:297-302`, `BatchCS.fxh`); its own D3D9 path is per-plant (`PlantsGrassRenderer.cpp:4205-4222`) | Object-manager vegetation batching (`Vegetation.cpp:777-789`) | One `RpAtomicRender` per plant (`PC_GrassRenderer.cpp:518`), x2 on dual pass (`main.cpp:777-800`); W8-3 CPU Im3D pool staged but unwired (`w78-grass-instancer.md:302-326`) | **PORT (CPU Im3D only)** - parity with RAGE-D3D9 today, ahead only via the staged pool | M (CPU batch) / L (full) |
| GR-05 | Grass LOD / billboard chain | LOD0/1/2 + billboards + VS fades (`grass.fx:805-1006`) | Object-manager LOD (`Vegetation.cpp:777-789`) | None; one mesh + CPU near/far alpha fade (`PC_GrassRenderer.cpp:299-372`) | **PORT** - only worth it if draw calls are the bottleneck (H1/H2) | M-L |

---

## 11. Sources read

- Code: the six grass/plant files, `src/core/main.cpp` (grass callback, init,
  hooks), `src/rw/gta.cpp`/`gta.h`, `external/d3d9/rpworld.h`, `external/d3d9/rwcore.h`.
- Lane reports: `.serena/agent-reports/w78-grass-instancer.md`,
  `w78-veg-intensity.md`, `docs/reports/veg-O4-atomics.md`, `veg-O5-perf.md`,
  `veg-O6-prior.md`, `veg-V3-grass.md`, `rage-vegetation-terrain.md`,
  `cryengine-vegetation-terrain.md`.
- Artifacts: `docs/artifacts/parity-off-evidence.md`, `alpha-defects.md`,
  `screenshot-catalog-diff.md`, `docs/Performance Tuning.md`, `docs/MASTER-TODO.md`.
- Live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`: no grass counters present
  (only tree/texdb lines) - reinforces the "unmeasured" verdict.
