# Bulk Forward+ idea pass - every performance idea from the RAGE / CryEngine / Atom-O3DE / OpenEmber analyses, ranked for our D3D9 / SM3.0 stack

Lane: OE11 (read-only; this document is the only file written). Date: 2026-12-20.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

## Scope and sources

Read for this pass (all under `docs/reports/`):

- **RAGE:** `rage-renderer-integration.md`, `rage-source-shadows.md`, `rage-shadow-model.md`,
  `rage-source-lighting.md`, `rage-megashader-helpers.md`, `rage-source-tonemap.md`,
  `rage-sky-atmosphere.md`, `rage-source-vehicles.md`, `rage-source-water.md`,
  `rage-lighting-model.md`, `rage-parity-matrix.md`
- **CryEngine:** `cryengine-d3d9-renderer.md`, `cryengine-postfx.md`, `cryengine-lighting.md`,
  `cryengine-particles-vfx.md`, `cryengine-shadows.md`, `cryengine-shader-system.md`,
  `cryengine-materials.md`, `cryengine-antialiasing.md`, `cryengine-water.md`,
  `cryengine-vegetation-terrain.md`, `cryengine-characters.md`, `cryengine-version-deltas.md`,
  `cryengine-prior-knowledge.md`
- **OpenEmber:** `oe-fire-perf.md`, `oe-particles.md`, `oe-merge-design.md`, `oe-inventory.md`
- **Deep audits (our own tree):** `deep-audit-render-core.md`, `deep-audit-postfx-passes.md`,
  `deep-audit-world-pipes.md`, `deep-audit-shaders.md`, `deep-audit-core.md`,
  `deep-audit-extras-rw.md`, `deep-audit-entities.md`, `deep-audit-master-plan.md`

**Atom/O3DE caveat:** no `atom-*.md` source analysis exists in this tree. The only Atom material
on disk is the attribution already inside `src/render/forwardplus.cpp:285` ("O3DE Atom-style") and
the tile design it produced (`forwardplus.cpp:10-15`, `:286-438`: 16 px tiles, per-tile light
index list). Every Atom-derived idea is therefore already implemented; the remaining
Atom/O3DE structural ideas (compute cluster assignment, structured-buffer light lists) are
listed under "not portable". `docs/Credits.md:28` credits O3DE Foundation for the Atom PBR
pipeline.

## How to read the tables

- **Improves** is one of: *culling*, *state changes*, *fill rate*, *batching*, *bandwidth*,
  *ALU/slots*, *CPU* (per-frame CPU work).
- **Gain [EST]** is an estimate from the source docs' cost models, never measured on our hardware
  (GTX 1070 / DXVK per `oe-fire-perf.md:3-5`; whole scene ~7-24 ms when healthy). Treat as an
  order-of-magnitude rank, not a promise.
- **SM3.0/D3D9** = *Yes* (pure ps_3_0/vs_3_0 or D3D9 API), *Yes-limited* (see row), *No*.
- **Effort** (unified): **S** <= 1-2 days, **M** = 3-10 days, **L** = 2-4 weeks.
- Feature gates matter for gain: `forwardPlusEnable=1` and `smaaEnable=1` are on by default
  (`main.cpp:4257`, `:4091`); `ssaoEnable=0`, `motionBlurEnable=0`, `depthPrepassEnable=0`,
  `shadowContractEnable=0` are off by default (`main.cpp:4075`, `:4094`, `:4204`, `:4457`).

---

## 1. Master ranked table (top 40)

Ranked by expected gain x confidence / effort on *our* systems (forwardplus.cpp, postfx.cpp,
building/vehicle pipes, particles, state chokepoints). Ties broken toward always-on work.

| # | Idea | Source (engine, anchor) | Improves | Our system | Gain [EST] | SM3.0/D3D9 | Effort |
|---|------|------------------------|----------|-----------|-----------|-----------|--------|
| 1 | Hoist the depth-prepass RT/state bracket out of the per-mesh callback: one span per building pass, per mesh only the PS bind + draw | RAGE single camera-span pattern (`postfx.cpp:6631-6637`) via DA3 #6 / E1 | state changes, CPU | `buildingPipe.cpp:2728-2733`; `depthPrepass.cpp:219-348` | ~50 device calls/mesh removed; ~25k calls per 500-mesh frame; zero when `depthPrepassEnable=0` | Yes | M |
| 2 | Hoist raw-geom save/restore from each pass helper to the chain boundary (one save/restore per bloom/DOF/shaft chain) | DA2 E1 (`deep-audit-render-core.md:218-223`) | state changes, CPU | `postfx.cpp` `FxPassToRT:4188/4292`, `FxFramePass:4337/4388` | ~12 passes x ~27 state calls saved per 6-mip bloom chain | Yes | S |
| 3 | Collapse the front-buffer copies around the FX and lens groups; fix the missing `UFB_MarkCameraDirty` first | DA2 E2 + #1 (`deep-audit-render-core.md:30-44`, `:167-171`, `:224-229`) | bandwidth | `postfx.cpp:5127/5137/5242/5283/5291`; `FxFramePass:4371` | ~4 x 8 MP blit + camera End/Begin pairs per frame | Yes | S |
| 4 | One RW driver-cache flush per state span instead of one per restored state | DA2 #8 (`deep-audit-render-core.md:115-121`) | CPU | `statecontract.cpp:313-327` | up to 14 dirty-list walks -> 1 per span | Yes | S |
| 5 | Draw particles/sprites into a camera-sized or half-res target, never the 2048^2 front buffer, then composite | OE8 §1.3, §5.2 (`oe-fire-perf.md:44-54`, `:296-301`); CE half-res additive (`CREParticle.cpp:378-381`) | fill rate | particles (T0 path), corona/sprite batches | 2.02x (front buffer) to 8x (quarter-res) fill headroom; 0.1-2 ms in heavy FX | Yes | M |
| 6 | Screen-fill opacity budget: estimate projected sprite area, fade alpha once a per-frame pixel budget is exceeded | CE `ParticleRender.cpp:840-942` | fill rate | `main.cpp:1591-1639` (CSprite wrapper) | bounds worst-case overdraw (T1 worst 0.5 ms, T2 heavy 2-3.5 ms are the uncapped figures) | Yes | S |
| 7 | Importance-sort and compact the Forward+ light list; upload only lights with tileCount > 0 | RAGE `LightsVisibilitySort.cpp:61-79`, `lights.cpp:676-722`; stats `LightClassification.inl:343-396` | culling, CPU | `forwardplus.cpp:245-283`, `:403-419`, `:480-498` | fewer c48-c111 uploads, better light choice at the 4-slot cap; CPU < 0.05 ms | Yes | S |
| 8 | Depth-bounded tile culling: per-tile [min,max] view Z from the quarter-res depth instead of the full near..far slab | RAGE `TiledLightingSettings.h:13-19`, `tiled_lighting.fx:230-280`, `LightClassification.inl:590-650` | culling | `forwardplus.cpp:394-395` (+ depth readback) | fewer false-positive tile hits and cap drops at night; quality > raw ms | Yes-limited (depth readback via `GetRenderTargetData`, one-frame delay) | M |
| 9 | Vehicle pipe per-atomic hoists: model index, stage-5 bind, state save trim, hashed dedupe table, powf LUT, classifier memo | DA4 E1-E8 (`deep-audit-world-pipes.md:229-258`) | state changes, CPU | `vehiclePipe.cpp:3174`, `:3822`, `:3513`, `:877-911`, `:3275-3277`, `:3434-3436`, `:269`; `buildingPipe.cpp:142-152` | 0.1-0.5 ms CPU on vehicle-heavy frames | Yes | M (each S) |
| 10 | `CloudsPS`: uniform branch on `drive > 0` (or don't bind when knobs are zero); delete the dead `drive` | DA7 #3 (`deep-audit-shaders.md:64-78`) | ALU/slots, fill | `CloudsPS.hlsl:246`, field block `:203-301`; bound `main.cpp:2727` | ~6 s9 taps + fBm/Worley/hash per sprite pixel removed when knobs are zero | Yes | S |
| 11 | SSAO kernel: branchless mask form + precomputed rotation constants instead of 16x sincos | DA7 #9 (`deep-audit-shaders.md:163-173`) | ALU | `SSAO.hlsl:177-232` | removes 16 sincos/pixel at full res | Yes | S |
| 12 | SMAA: collapse 2-4 camera End/Begin pairs into one span | DA3 E5 / R12 (`deep-audit-postfx-passes.md:127`, `:196`) | state changes | `postfx.cpp:8549-8560`, `:8897-8902`, `:9099-9107`, `:9082-9088` | 2-4 camera flips -> 1; 0.02-0.1 ms | Yes | S |
| 13 | SMAA: skip the history blit when the temporal pass did not run | DA3 E2 / R3 (`deep-audit-postfx-passes.md:124`, `:187`) | bandwidth | `postfx.cpp:9099-9120`, `:9113` | one full-screen blit/frame when temporal is skipped | Yes | S |
| 14 | Shadow contract: stop the `GetTexture`/AddRef round-trip and release the saved texture | DA3 #5 / E7 (`deep-audit-postfx-passes.md:61-67`, `:129`) | CPU, memory | `shadowContract.cpp:89-109` | removes a per-stencil-pass refcount leak and COM round-trip | Yes | S |
| 15 | Height fog: stop reading back 8 PS constant registers; re-upload known values or save only c0-c5 | DA2 E3 (`deep-audit-render-core.md:230-233`) | CPU stall | `postfx.cpp:9258` | removes a driver read per frame | Yes | S |
| 16 | `pipeBindNoise`: per-frame stamp so repeat calls skip re-bind + 4 constant uploads | DA2 E4 (`deep-audit-render-core.md:234-237`) | CPU | `pipelinecommon.cpp:951-983` (cf. IBL stamp `:1286-1290`) | duplicate work removed when called >1/frame | Yes | S |
| 17 | Store material class / surface type on `TexInfo` at load; read a byte instead of the per-mesh strstr chain + 256-slot hash | CE `cryengine-materials.md:160-193`, `Material.cpp:323-330`, `SurfaceTypeManager.cpp:233` | batching, CPU | `building_materials.h:334`, `brdfLibrary.h:658`, `texdb.cpp:474-486` (unused `materialType` at `skygfx.h:1143`) | 0.1-0.5 ms in dense city; kills cache thrash + reset invalidation | Yes | M |
| 18 | Compile static variants for the water tiers instead of one union shader | DA7 #1 (`deep-audit-shaders.md:28-51`); CE permutation model `cryengine-shader-system.md:87-136` | ALU/slots | `Water_Parallax.hlsl:152` tier uniform; `fast_build.py:443-471` multi-entry | drops dead tier code; `Water_V` is 568 slots vs a 512 guarantee | Yes | M |
| 19 | Shrink the cluster-light constant block: 32 lights (64 regs) for at most 2 resolved lights, or move light data to an s6 float texture | DA7 #1 / E3 (`deep-audit-shaders.md:46-51`, `:224-225`) | ALU/slots | `VehiclePBR_Modern.hlsl:69-70`, `:233-322`; `forwardplus.cpp:480-503` | frees up to 56 of 224 constants; cuts the 32-way constant-index cascade | Yes (float texture via `tex2Dlod`) | M |
| 20 | Per-tile capacity 4 -> 8 with an explicit count channel, resolver ranks 8 for top-2 | RAGE §3.4 (`rage-renderer-integration.md:246-258`) | culling (quality) | `forwardplus.cpp:14`, `:49`; `VehiclePBR_Modern.hlsl:251-322` | fewer dropped lights in dense night tiles (`FP_STAT_INST_OVER` measures it) | Yes-limited (ps_3_0 constant-index cascade grows; check fxc slots) | M |
| 21 | Precache every style CSO at init; never call `makePS` from a draw path | CE `cryengine-shader-system.md:321-327` | CPU hitch | `pipelinecommon.cpp:992-1063`; `waterPipe.cpp:76-93` | removes first-use compile/lookup hitches | Yes | S |
| 22 | One named register map header shared by HLSL and C++ | CE `cryengine-shader-system.md:262-269` | correctness (avoids wasted uploads) | `shaders/include/Registers.h` (new), `waterPipe.cpp`, `pipelinecommon.cpp` | kills upload/read drift (DA7 #6 class) | Yes | S |
| 23 | Technique table instead of if/else chains for pass selection | CE `cryengine-shader-system.md:304-311` | batching, CPU branches | water/vehicle switch sites (`vehiclePipe.cpp:4347-4405`, `waterPipe.cpp:60-110`) | table row per pass; removes branch chains | Yes | M |
| 24 | Quality tiers as data + a build-time FXC instruction/constant budget that fails the build | CE `cryengine-shader-system.md:313-319` | ALU/slots (prevention) | `tools/fast_build.py`, `resources/resource.rc` | prevents another 996-slot `VehiclePBR_Modern` shipping silently | Yes | M |
| 25 | Declarative parameter schema per shader (one table drives INI, menu, resolve, upload) | CE `cryengine-shader-system.md:271-280` | CPU maintenance | `waterPipe.h:233-327`, `waterPipe.cpp:1515-1560`, `main.cpp:4188-4210` | removes four hand-maintained lists | Yes | M |
| 26 | Use `IDirect3DStateBlock9` as the pass-state restore primitive (keep the 3-layer ledger for diagnosis) | CE P1 (`cryengine-d3d9-renderer.md:260-273`) | state changes | `statecontract.cpp:261-309`; consumers `shadowContract.cpp`, `coronaShield.cpp` | captures everything in one object; 0.05-0.2 ms per span | Yes (pair with cache resync `statecontract.cpp:399`) | M |
| 27 | Explicit render-target stack (`pipePushRT`/`pipePopRT`) with imbalance assert | CE P2 (`cryengine-d3d9-renderer.md:274-284`) | state changes, correctness | `pipelinecommon.cpp` (new); `postfx.cpp:271-288`, `:958-1000`, `:4203-4316` | removes manual Get/Set pairs and RT leaks | Yes | M |
| 28 | Extend the single state chokepoint to `SetTexture`/`SetSamplerState` | CE P6 (`cryengine-d3d9-renderer.md:321-331`) | state changes | `pipelinecommon.cpp:1428`; raw writes in `postfx.cpp` | closes the largest unbounded state surface after render states | Yes | M |
| 29 | Fullscreen-pass input-dirty tracking: keep last input identities and skip unchanged passes | CE P7 (`cryengine-d3d9-renderer.md:333-339`) | bandwidth | `postfx.cpp` `FxPassToRT:4174`, `FxFramePass:4330` | skips a 1920x1080 pass when inputs are static (menus/paused) | Yes | S |
| 30 | Resource registry with frame-tagged deferred release (D3D9: `IDirect3DQuery9` EVENT + one-frame delay) | CE P5 (`cryengine-d3d9-renderer.md:308-319`) | memory | `postfx.cpp` `TrackRaster:571`, `:595`, `:671`, `OnDeviceReset:5781` | removes use-after-free with the driver and leak class | Yes | M |
| 31 | Static shadow-map cache + incremental update for the building cascade | CE `cryengine-shadows.md:228`, `ShadowCache.cpp:10-129`; RAGE local-light cache `rage-source-shadows.md:218-220` | fill rate, CPU | future `csm.cpp`; after rank 34 | turns per-frame caster cost into amortised cost; buildings are static | Yes | M (after CSM) |
| 32 | Extend the quarter-res depth prepass to all opaque pipes (vehicle at minimum) | RAGE `rage-shadow-model.md:297-313`; CE `cryengine-shadows.md:297` | culling (enables contact shadows / SMAA / MB depth) | `depthPrepass.cpp`; `vehiclePipe.cpp` PBR callback | removes holes in depth for peds/vehicles/non-PBR; adds draw calls | Yes | M |
| 33 | Screen-space contact shadows from the prepass depth (6-8 steps along sun dir, half res) | RAGE `rage-shadow-model.md:314-332`; CE `ShadowCommon.cfi:452-493` | fill rate, quality | `postfx.cpp` (next to `DrawSSAO_Overhaul:6522-6934`) | 0.2-0.5 ms GPU at half res; attacks missing ground shadows | Yes (ps_3_0, `texldl`) | M |
| 34 | Single-cascade sun shadow map rendered to our own `R32F` + `D24S8`, evaluated in a separate full-screen composite (never in the PBR shader) | RAGE `rage-source-shadows.md:236-269`, `rage-renderer-integration.md:196-215` | fill rate, quality | new `csm.cpp` modelled on `depthPrepass.cpp:128-201`; sample in composite | ~8.5-10 d; one 1024^2 caster pass + 4-tap PCF | Yes (R32F colour RT, manual compare) | L |
| 35 | Caster-pass bias + filtering kit: texel snapping, 4-tap rotated Poisson PCF, hardware slope-scaled depth bias, per-cascade bias ratio | CE `ShadowUtils.cpp:465-503`, `ShadowCommon.cfi:193-327`, `D3DShadows.cpp:1098-1111`, `LightEntity.cpp:691-726` | quality | same as 34; stencil path can take the runtime bias now | free on CPU; 4 taps = 8 texldl slots in a composite | Yes | S |
| 36 | Half-res SSS blur rasters and skip the whole pass when `strength == 0 || sssWidth == 0` | DA6 entities E1/E2 (`deep-audit-entities.md:130-131`) | fill rate | `chars.cpp:545`, `:437-458`; `SSS_Blur.hlsl` | 4x fill on a full-screen blur; removes 4 no-op draws | Yes | S |
| 37 | Gloss-driven env mip: `tex2Dlod(env, uv, (1-gloss)*maxMip)` so one knob drives GGX and env sharpness | RAGE vehicles #1 (`rage-source-vehicles.md:302`, `common.fxh:2516-2550`) | bandwidth (mip locality), quality | `VehiclePBR_Modern.hlsl:510`; env raster mip chain | better cache locality on rough surfaces; removes "plastic mirror" | Yes (`texldl` is ps_3_0) | S |
| 38 | Premultiply additive sprite RGB by opacity + enforce ZTEST on / ZWRITE off in the corona window | CE particles ports 1-2 (`cryengine-particles-vfx.md:292-297`); RAGE `ptfx_sprite.fx:1583-1587` | fill rate (overdraw saturation) | `coronaShield.cpp:177-192`, `main.cpp:1617-1622` | removes repeated-add saturation; no extra cost | Yes | S |
| 39 | Debug/profiler hot-path hygiene: drop per-second `fsync`, cache throttle lookups, hash the profiler slot table | DA1 E1/E2/E10 (`deep-audit-core.md:380-411`) | CPU | `diagnostics.cpp:66-78`, `:1053-1069`, `:1182-1222`; `skygfx.h:129-141` | removes a kernel round-trip per second and lock per log | Yes | S |
| 40 | Ragdoll CPU cleanups: merge 4 bone passes, index tag->slot directly, cache hierarchy per clump, share ground/capsule shapes | DA6 ragdoll items 5-15 (`deep-audit-entities.md:134-144`) | CPU | `ragdoll.cpp`, `ragdoll_death.cpp`, `dismember.cpp` | linear 32-bone scans and per-instance shapes removed | Yes | M |

---

## 1b. Rank rationale (why the order looks like this)

- Ranks 1-4 are unconditional per-frame CPU/state wins in code that already runs; none needs a
  new feature to be enabled (rank 1 needs `depthPrepassEnable`, rank 4 needs the shadow contract).
- Ranks 5-6 are the only fill-rate levers that apply to every particle/sprite already drawn.
- Ranks 7-8 are the forward+ culling ladder: sort first (cheap), then depth bounds.
- Ranks 9-16 are per-atomic/per-pass CPU and shader waste in always-bound paths.
- Ranks 17-30 are structural (data-driven classification, variant/slot budget, state primitives).
- Ranks 31-40 are the shadow ladder and other quality/cost trades that need a prerequisite or a
  new pass.

---

## 2. Top 10, with a concrete implementation sketch

### 1. Depth-prepass state bracket hoisted out of the per-mesh loop (M)

- **Source:** RAGE's single camera span for its whole SSAO pass (`postfx.cpp:6631-6637`) applied
  to our prepass, as found by DA3 #6/E1 (`deep-audit-postfx-passes.md:69-75`, `:123`).
- **Today:** `buildingPipe.cpp:2728-2733` calls `QuarterDepth_Begin`/`End` inside the per-mesh
  callback. Each pair does 3 gets + 10 `GetRenderState` + 3 binds + 10 `SetRenderState` +
  constant save/restore + 2 releases (`depthPrepass.cpp:219-348`), plus a second `D3D9Render` of
  the same mesh.
- **Sketch:**
  1. Split `depthPrepass.cpp` into `QuarterDepth_BeginSpan()` / `QuarterDepth_DrawMesh(...)` /
     `QuarterDepth_EndSpan()`; move RT/DS/viewport/state/constant save to the span.
  2. Open the span at the first PBR building callback of the frame and close it after the last
     mesh (entry/exit of the building span, or one atomic), keeping the existing
     `gRenderingSpheremap` and main-camera gates.
  3. Keep the per-frame clear stamp (`s_clearedFrame`, `depthPrepass.cpp:50`) exactly where it
     is; the span must not change clear semantics.
  4. Guard the SEH/early-return paths so the span closes on every exit (the DA3 #3 pattern:
     counted Restore, or `__try/__finally` with a volatile flag).
- **Gain [EST]:** ~25k device calls removed on a 500-mesh frame; the extra depth draw itself
  stays (it is the point of the prepass).
- **Feasibility:** pure D3D9; no shader change.
- **Verify:** count `QuarterDepth` entries in a frame log before/after; assert state balance at
  frame end.

### 2. Raw-geom save/restore hoisted to chain boundaries (S)

- **Source:** DA2 E1 (`deep-audit-render-core.md:218-223`).
- **Today:** `FxPassToRT` saves 9 states at `:4188-4189` and restores at `:4292-4293`;
  `FxFramePass` at `:4337-4338` / `:4388-4389`. A 6-mip bloom chain is ~12 passes, each paying
  9 `GetRenderState` + RW-driver sets + raw device sets + the forced on-state block
  (`:3594-3616`).
- **Sketch:** add an enum/flag `FxStateScope { Auto, External }` to both helpers. In
  `DrawBloom`, `DrawDOF`, `DrawSunShafts` call one `SaveRawGeomStates()` before the chain and one
  `RestoreRawGeomStates()` after; helpers in `External` mode skip their own save/restore. No
  world draw runs between the passes, so the intermediate restore has no observer. Keep the
  canonical on-state restore semantics (documented L5 caveat, `:269-273`).
- **Gain [EST]:** ~11 x (9 gets + ~27 sets) per bloom chain.
- **Feasibility:** pure D3D9.
- **Verify:** state divergence receipts (`statecontract.cpp:423`) empty before/after.

### 3. Front-buffer copy collapse around the FX and lens groups (S, do #1 of DA2 first)

- **Source:** DA2 #1 + E2 (`deep-audit-render-core.md:30-44`, `:167-171`, `:224-229`).
- **Today:** the FX group copies at `:5127` and `:5137`, the lens group at `:5283` and `:5291`,
  plus `:5242`. Each is an ~8 MP blit + camera End/Begin. Every pass already syncs internally
  (`:4426`, `:4491`, `:4582`, `:4638`, `:4679`). The copies currently *silently skip* anyway
  because `FxFramePass` never marks the camera dirty (`:4371`), so sun shafts/DOF/bloom output is
  discarded - the copies are simultaneously wasted and load-bearing for later FB consumers.
- **Sketch:**
  1. Add `UFB_MarkCameraDirty()` right after `guardedIm2DRender` in `FxFramePass` (one place,
     six consumers).
  2. Keep exactly one copy before and one after each group; delete the inner pairs; let passes
     assume the caller synced (document in `postfx.h`).
  3. Re-check the `UFB_BeginWindow`/`UFB_MarkCameraDirty` bookkeeping at `:5115-5117`, `:5350`.
- **Gain [EST]:** 2-4 full-screen blits + camera flips per frame.
- **Feasibility:** D3D9 only.
- **Verify:** frame capture (RenderDoc) shows the same final image with fewer blits.

### 4. One driver-cache flush per state span (S)

- **Source:** DA2 #8 (`deep-audit-render-core.md:115-121`).
- **Today:** `stateTxnEnd` (`statecontract.cpp:313-327`) calls `_rwD3D9RenderStateFlushCache()`
  inside the `for (i < SC_BASE_COUNT)` loop - up to 14 walks of the driver dirty list.
- **Sketch:** loop 1 restores L1/L2 for all columns; one flush; loop 2 applies the L3 pins. This
  preserves the documented invariant "L2 committed before the L3 pin" (`statecontract.cpp:28-35`)
  exactly. Optional with it: `scCapture` does 3 driver reads per column (`:270-290`, DA2 R8) -
  read once into a local and reuse.
- **Gain [EST]:** up to 13 flushes removed per span; spans today are the shadow/stencil contract.
- **Feasibility:** pure D3D9.
- **Verify:** divergence receipt unchanged; `shadowContractEnable=1` frame time.

### 5. Particle target sizing: camera-sized or half-res, never the 2048^2 front buffer (M)

- **Source:** OE8 §1.3/§5.2 (`oe-fire-perf.md:44-54`, `:296-301`); CE routes additive
  after-water particles to a half-res pass (`CREParticle.cpp:378-381`).
- **Today:** the sprite/corona batches rasterise into `pRasterFrontBuffer` (2048^2 = 2.02x the
  1920x1080 camera, `oe-fire-perf.md:47-52`); `particles_gpu.cpp` has no draw path yet
  (`:349-351` BACKPORT-TODO).
- **Sketch:**
  1. When the T0 particle draw lands (`oe-merge-design.md:297-305`), render into a camera-sized
     A8R8G8B8 (or A16B16G16R16F for additive) scratch raster.
  2. Add `fxHalfRes=1` default: draw at 960x540 and composite with a single bilinear full-screen
     pass before `DrawPipeChain`.
  3. Never bind the front buffer as the particle target; composite once.
  4. Depth-fade later needs `g_ssaoDepthTex`; fail open when missing (`oe-merge-design.md:343-345`).
- **Gain [EST]:** 2.02x from the front-buffer fix alone; 8x at quarter-res. OE8's default T2
  config (1.2 ms) fits the strict 1.05 ms budget only with half-res.
- **Feasibility:** yes; D3D9 RTs, no new shader model features.
- **Verify:** `PerfTimer` around the particle pass; screenshot compare for softness.

### 6. Screen-fill opacity budget for sprites (S)

- **Source:** CE `ComputeRenderAlpha` (`ParticleRender.cpp:840-942`): `fFillPix = size^2 *
  fillFactor / dist^2`, distance/view-angle fades, then a running fill-rate fade
  (`alpha *= 2 - pixelsRendered*fillFade`).
- **Today:** the CSprite wrapper (`main.cpp:1591-1639`) passes size and colour straight through;
  nothing bounds total coverage.
- **Sketch:** in the wrapper, estimate projected area from the sprite size and camera distance
  (the wrapper already has both), accumulate a per-frame pixel counter, and scale vertex alpha
  once the counter exceeds `spriteFillBudget` (new INI, default = ~2 screens). Clamp to [0,1]
  before the existing saturating byte conversion. Reset the counter at frame start.
- **Gain [EST]:** bounds the OE8 worst cases (T1 0.5 ms, T2 heavy 2-3.5 ms) without a shader.
- **Feasibility:** CPU-only, D3D9-independent.
- **Verify:** log budget hits; visual check of the grove lamp cone.

### 7. Forward+ importance sort + upload compaction (S)

- **Source:** RAGE `LightsVisibilitySort.cpp:61-79`, `lights.cpp:676-722`; per-light stats
  `LightClassification.inl:343-396`.
- **Today:** `CollectLights` (`forwardplus.cpp:245-283`) keeps array order; tiles fill the first
  4 indices in order (`:403-419`); the first 32 collected lights are uploaded whether or not any
  tile uses them (`:480-498`). The tile bytes are 1-based indices into `g_fpLights` in the same
  order (`:54-58`, `:471-479`).
- **Sketch:**
  1. After `CullLightsToTiles`, count per-light tile hits and coverage.
  2. Sort descending by `tileCount * intensity` (stable insertion sort over <=32 entries).
  3. Build a `oldIndex -> newIndex` remap, rewrite the 1-based bytes in `g_fpTileData`
     (skip zero), reorder `g_fpLights`.
  4. Set `g_fpGpuLightCount` to the number of lights with `tileCount > 0`; upload only those.
  5. Keep the "tile bytes are 1:1 with g_fpLights order" invariant documented at `:54-58`.
- **Gain [EST]:** up to 65 constant uploads/frame saved, plus better light selection when a tile
  is over capacity; CPU cost negligible vs the 128x128x32 AABB sweep.
- **Feasibility:** pure CPU + existing upload path.
- **Verify:** `FP_STAT_INST_OVER` and `g_fpGpuLightCount` before/after; night-scene screenshot.

### 8. Depth-bounded tile culling (M)

- **Source:** RAGE per-tile `[min,max]` linear depth in the classification texel
  (`TiledLightingSettings.h:13-19`, `tiled_lighting.fx:230-280`), consumed when building tile
  planes (`LightClassification.inl:590-650`).
- **Today:** every tile is the full frustum slab from near to far (`forwardplus.cpp:394-395`:
  `tileMinZ = -camFar`, `tileMaxZ = -camNear`), so a light 5 m behind a wall still takes slots in
  every tile it projects over.
- **Sketch:**
  1. Read the existing quarter-res depth (`depthPrepass.cpp`) once per frame: D3D9 default-pool
     readback is `GetRenderTargetData` -> sysmem surface -> `LockRect`. Do it with a one-frame
     delay so the GPU is never stalled on the same frame's depth.
  2. Reduce to per-tile min/max view Z on the CPU (128x128 tiles worst case = 16k entries).
  3. Feed `[min,max]` into the AABB test; mark tiles whose min==near && max==far as sky/empty and
     skip them.
  4. Guard: when no depth is available, fall back to today's full slab.
- **Gain [EST]:** fewer false positives -> fewer cap drops; can keep `FP_LIGHTS_PER_TILE=4`
  instead of growing it. Quality mostly, small CPU gain from the sky-tile skip.
- **Feasibility:** yes-limited by the readback; the M cost is the lockable copy.
- **Verify:** `FP_STAT_INST_OVER` and `FP_STAT_TILES_LIT`; compare night lighting.

### 9. Vehicle pipe per-atomic hoist bundle (M for the bundle, S each)

- **Source:** DA4 E1-E8 (`deep-audit-world-pipes.md:229-258`).
- **Today / sketch:**
  1. `VehShaders_GetModelIndex(object)` runs per mesh (`:3174`) though the model is per atomic:
     hoist to the atomic entry and pass down.
  2. `ForwardPlus_SetConstants()` runs per mesh on the paint (`:3822`) and rubber (`:3513`)
     paths; the constants are cached (`forwardplus.cpp:486-490`) but the 4 `SetSamplerState`
     calls + `SetTexture` (`:831-837`) re-run. Gate the bind with the existing
     `opaqueConstsDone` flag.
  3. `vehiclePipe_saveRenderState` (`:877-911`) does ~15 driver queries per atomic, three of
     them sampler-address pairs no callback touches here: split into a base save + optional
     extensions requested by the callback.
  4. `bldConstHit` linearly scans 16 slots per upload (`buildingPipe.cpp:142-152`): index by
     `(stage, reg)` in a small open-addressed table.
  5. `powf(x, 2.2f)` per mesh for glass (`:3275-3277`) and rubber (`:3434-3436`): replace with a
     256-entry LUT or `sqrt`-based approximation.
  6. Memoise `vehClassifyTextureAlpha` (`:269`) with a last-texture memo like
     `bldClassifyTextureAlphaMemo` (`buildingPipe.cpp:2077-2092`).
  7. Delete the dead c0-c3 upload in the Sphere cb (`buildingPipe.cpp:1672-1673`, overwritten
     at `:1704`).
- **Gain [EST]:** 0.1-0.5 ms CPU on vehicle-heavy frames; each item independently bisectable.
- **Feasibility:** pure CPU/D3D9.
- **Verify:** per-frame `PERF_SCOPE` around the vehicle span; draw-call/state counters.

### 10. `CloudsPS`: uniform branch on `drive` (S)

- **Source:** DA7 #3 (`deep-audit-shaders.md:64-78`).
- **Today:** `CloudsPS.hlsl:246` computes `drive = CloudKnobDrive()` and never reads it again.
  At `drive == 0` the whole field algebraically cancels to the vanilla MODULATE result
  (`densityK == 0 -> fieldCov == 1`, `grainErosion == 0 -> grainCov == 1`, `:279-301`), but every
  pixel still pays `CloudMask` -> `NoiseFbm3` (3 s9 taps) + Worley (1 tap), `NoiseDither`
  (1 tap), `NoiseLegacyGrain` (hash ALU) and the `NoiseTileLive()` probe (`:300`).
- **Sketch:** wrap the field block in `if (drive > 0.0) { ... }` - a branch on a uniform constant,
  so no gradient hazard and no divergence (the file already uses this pattern in `CloudTileOK`,
  `:171-179`). Or better: do not bind `CloudsPS` when the knobs are zero (`main.cpp:2727`).
  Delete the dead `drive` local if the branch is not added.
- **Gain [EST]:** ~6 s9 fetches + fBm/Worley ALU per cloud-sprite pixel whenever `cloudNoiseFix`
  is on but the knobs are neutral.
- **Feasibility:** ps_3_0; branch on constant is legal.
- **Verify:** FXC slot count unchanged; screenshot with knobs at 0.

---

## 3. Not portable (with reasons)

### RAGE / GTA V

| Idea | Anchor | Why not |
|---|---|---|
| Full deferred G-buffer (4 MRT + depth + stencil) lighting pipeline | `rage-renderer-integration.md:282` (`DeferredConfig.h:23-40`, `GBuffer.cpp:472-502`) | We hook SA's forward RW draw calls, not scene traversal; a G-buffer requires replacing every drawable's shader, and D3D9 cannot sample a stencil surface as a texture (the lighting and shadow-reveal passes rely on it). |
| Compute-shader tile classification, UAV writes, groupshared reduction | `TiledLighting.cpp:785`, `:822`, `tiled_lighting.fx:230-280` | D3D9 has no compute, UAVs, atomics or groupshared memory. Our equivalent is the CPU cull (`forwardplus.cpp:286`). |
| Reading MSAA G-buffer/depth samples (`Load`, sample index) | `tiled_lighting.fx` | D3D9 cannot read an MSAA surface as a texture and has no sample-index loads; MSAA resolves only. |
| 4-cascade texture array + stencil-reveal edge pass | `RenderPhaseCascadeShadows.cpp:9159` | No texture arrays in D3D9 (an atlas + 4 samplers would be needed), and no stencil-as-texture for edge detection. |
| 1024 stored lights, arbitrary per-tile counts, per-pixel light loops | `TiledLightingSettings.h:22` | ps_3_0 has 224 float4 constants; our 32-light bank already uses c48-c111. No light-list buffer exists. |
| Deferred light volumes with ~70 permutations + stencil marking | `DeferredConfig.h:148-228`, `DeferredLighting.cpp:1538` | Requires the G-buffer above; also a compile-time shader explosion. |
| Hi-Z / Hi-Stencil depth restore, fast depth clears | `GBuffer.h:86-103` | No HiZ API in D3D9; the fast-restore trick is Xenon-specific. |
| MSAA edge pass / EQAA fragment masks | `DeferredConfig.h:11-12` | No fragment-mask exposure in D3D9; our passes own non-MSAA targets by design. |
| PCSS / Nvidia / AMD shadow libraries, `gather4` | `RenderPhaseCascadeShadows.cpp:8968`, `:9043` | SM3.0 has no gather and no compute; the vendor libraries are DX11-only. |
| Compute bokeh DOF with depth sort + UAV accumulation | `PostProcessFX.cpp:9605` | No UAV/compute; a point-sprite approximation is a different algorithm. |
| Tiled PostFX (`pcTiledPostFx`) | `PostProcessFX.cpp:202` | Tile dispatch/classification is compute-driven; D3D9 does full-screen passes well. |
| Deferred decals into the G-buffer, MSAA resolve | `DeferredLighting.cpp:2170-2197` | Same G-buffer ownership problem. |
| 4-cascade CSM inside the PBR shaders | `rage-shadow-model.md:355-357` | Our PBR shaders are already 1110-1247 slots near the 224-constant budget; CSM must be a separate composite pass. |
| Capsule shadows | `rage-shadow-model.md:259`, `:350-354` | Needs skeleton CPU work + dynamic constant indexing (forbidden); ped-only payoff. |
| Re-introducing the INTZ depth hook | `depthhook.h:1-13` (removed by decision) | Requires IHV FourCC depth texture support; self-rendered `R32F` avoids it entirely. |

### CryEngine

| Idea | Anchor | Why not |
|---|---|---|
| D3D11/DX12 PSO + resource-set architecture, per-material constant buffers | `cryengine-d3d9-renderer.md:375-376`; `cryengine-shader-system.md:342-354` | We do not own the device; SM3.0 has only register sets, no constant buffers. |
| Render-thread command buffer | `cryengine-d3d9-renderer.md:377` | We run synchronously inside the game's render thread hooks. |
| `CShaderMan` / remote shader compiler / reflection | `cryengine-d3d9-renderer.md:378` | Our shaders are precompiled CSOs embedded in the DLL. |
| Texture streaming + frame-ID GC | `cryengine-d3d9-renderer.md:380-381` | We allocate a handful of screen-sized rasters, not a streaming world. |
| Stereo, SVOGI, MSAA resolve path, volumetric clouds/fog | `cryengine-d3d9-renderer.md:382` | Orthogonal to the postfx integration or requires D3D11-class features. |
| Tiled deferred shading with structured-buffer light lists | `cryengine-lighting.md:287-292`, `:336`, `TiledShading.cfi:19-71` | No structured buffers; 224 PS constants cap the light array. The 2D tile + constant-array design is the SM3.0 ceiling. |
| LPV / SVO GI | `cryengine-lighting.md:298-301`, `:343` | Compute, SH volume bandwidth, 3D MRT - not viable at playable cost. |
| 3D-texture volumetric fog | `cryengine-postfx.md:394-395` | SM3.0/D3D9 has no 3D render targets. |
| MSAA sample-frequency tone mapping | `cryengine-postfx.md:390-392` | `Texture2DMS` / `Load(sample)` is D3D11-only. |
| Hardware PCF compare sampler | `cryengine-shadows.md:222`, `:267-269` | `SampleCmpLevelZero` is SM4+/D3D11; D3D9 compare exists only on depth/INTZ formats and the INTZ hook was removed. |
| Pool/atlas local shadows, omni cube shadows, 16-cascade HQ | `cryengine-shadows.md:229`, `:328-334` | D3D11-class machinery; D3D9 has one viewport per pass, no arrays. |
| Hardware-tessellated water/terrain (HS/DS) | `cryengine-water.md:270-271`; `cryengine-vegetation-terrain.md:301-303` | SM3.0 has no hull/domain stages and SA water/terrain is fixed geometry. |
| Hair SSDO (bent-normal buffer + screen-space occlusion) | `cryengine-characters.md:154` | We have no bent-normal target; would need a new full-screen pass. |
| GPU dual-quaternion skinning with per-instance bone CB | `cryengine-characters.md:155` | SM3.0 cannot dynamically index constants; the game already skins on CPU. |
| Full `.mtl` XML material system | `cryengine-shader-system.md:342-344` | No editor, fixed game; INI + C++ tables are cheaper. |
| 64-bit gen-mask permutation cache with per-combination `CShader` objects | `cryengine-shader-system.md:345-347` | Our combinations are known at build time. |
| Unbounded permutation explosion | `cryengine-shader-system.md:300-302` | Each variant is a full ps_3_0 program under a 256-constant budget; must be capped and pruned. |
| CryFX string preprocessor | `cryengine-shader-system.md:355-356` | Native HLSL + FXC is simpler and better diagnosed. |

### OpenEmber

| Idea | Anchor | Why not |
|---|---|---|
| GPU fluid solver (advection, projection, CFL reduction, atomics) | `oe-inventory.md:151-159` | Compute/storage-bound; D3D9 has neither. The CPU solver exists but competes with SA's single render thread. |
| Volume field -> texture handoff through the device | `oe-inventory.md:159` | Requires writable/compute targets. |
| Full-quality raymarch (shadow march + rim march + multiple scattering + 8+ samples) in one pass | `oe-inventory.md:204-206` | ps_3_0 slot budget; must be split across passes/MRT and half-res, which changes the algorithm. |
| Mesh colliders / mesh-surface spawning | `oe-particles.md:148-149` | Needs mesh sampling infrastructure we do not have. |
| VDB/EXR/GIF/MP4 export, wgpu window app | `oe-inventory.md:191-193` | Offline tooling or DX12/Vulkan/Metal platform code, not runtime render features. |

### Atom / O3DE

| Idea | Anchor | Why not |
|---|---|---|
| Cluster AABB build + light assignment in compute, per-cluster light lists in a structured buffer | `forwardplus.cpp:285` (only Atom material on disk) | No atom-*.md analysis exists here; the mechanism is the same compute/UAV/structured-buffer limitation as RAGE §1.3. |
| Atom PBR pipeline wholesale | `docs/Credits.md:28` | D3D11-class renderer; only the BRDF ideas transfer, and those are already in `PBR_Common.hlsl`. |

---

## 4. Tail - ideas gathered but outside the top 40

Compressed; same source families. Effort as above.

| # | Idea | Source | Improves | Effort |
|---|------|--------|----------|--------|
| 41 | Specular occlusion from AO in the env/spec block | CE `cryengine-lighting.md:334` (`shadeLib.cfi:636-642`) | ALU (cheaper than extra taps), quality | S |
| 42 | EnvBRDF LUT (split-sum) for env shading | CE `cryengine-lighting.md:335` | ALU, quality | M |
| 43 | Analytic area-light sun (sphere representative point) | CE `cryengine-lighting.md:336` | ALU (~30) | M |
| 44 | Box-projected parallax env probe | CE `cryengine-lighting.md:337` | ALU, quality | M |
| 45 | Oren-Nayar diffuse option for rough materials | CE `cryengine-lighting.md:338` | ALU (~15) | S |
| 46 | Atmospheric sky phase (single scatter) | CE `cryengine-lighting.md:339` | ALU | M |
| 47 | HDR scene target + EV100 exposure | CE `cryengine-lighting.md:340` | bandwidth (float target), quality | L |
| 48 | Analytic height-fog integral + sun in-scatter lobe | CE `cryengine-postfx.md:343` | ALU (~25-40), quality | S-M |
| 49 | Sun-shaft depth mask + two-pass radial blur | CE `cryengine-postfx.md:345` | fill rate (masked), quality | S-M |
| 50 | One-owner grading stage (chart or parametric) | CE `cryengine-postfx.md:346` | ALU (removes double grading) | M |
| 51 | DOF near/far layers + min-CoC tile pyramid | CE `cryengine-postfx.md:347` | fill rate, quality | M |
| 52 | Motion-blur velocity tiles + neighbourhood max | CE `cryengine-postfx.md:348` | fill rate, quality | L |
| 53 | Bloom dual-Gaussian energy mix | CE `cryengine-postfx.md:349` | ALU | XS |
| 54 | dt-correct two-speed exposure | CE `cryengine-postfx.md:350` | ALU | XS |
| 55 | Triangular output dither | CE `cryengine-postfx.md:341` | ALU (3-4 slots), quality | XS |
| 56 | Log-luminance measure + NaN/Inf guards | CE `cryengine-postfx.md:342` | ALU, stability | XS |
| 57 | Fused final composite (read HDR once, write LDR once) | CE `cryengine-postfx.md:293`, `:319-320` | bandwidth | M |
| 58 | Motion blur before tone mapping (HDR blur) | CE P4 `cryengine-d3d9-renderer.md:298-306` | bandwidth (blur HDR once), quality | S |
| 59 | Per-vertex tree detail bend with painted stiffness | CE `cryengine-vegetation-terrain.md:256-263` | ALU (VS), quality | M |
| 60 | Per-vertex grass sway (VS instead of CPU matrix bend) | CE `cryengine-vegetation-terrain.md:269-274` | CPU, ALU | M |
| 61 | Leaf translucency + view-facing normal flip | CE `cryengine-vegetation-terrain.md:275-277` | ALU (1 vs branch), quality | S-M |
| 62 | Terrain detail normal from derivatives | CE `cryengine-vegetation-terrain.md:278-282` | ALU, quality | S |
| 63 | Height-blended splat weights | CE `cryengine-vegetation-terrain.md:264-268` | ALU, quality | S |
| 64 | Wind soft clamp + distance attenuation (CPU) | CE `cryengine-vegetation-terrain.md:283-285` | CPU | S |
| 65 | Macro tint variation on terrain | CE `cryengine-vegetation-terrain.md:286-289` | ALU | S |
| 66 | Water foam cohesion + crest terms | CE `cryengine-water.md:239` | ALU | S |
| 67 | Water gloss-map breakup | CE `cryengine-water.md:240` | ALU (kills specular sheet) | S |
| 68 | Dielectric Fresnel (IOR 1.33) model | CE `cryengine-water.md:241` | ALU, quality | S |
| 69 | Chromatic refraction at tier 3 | CE `cryengine-water.md:242` | 1 extra tap, quality | S-M |
| 70 | Parallax-corrected detail normals | CE `cryengine-water.md:243` | 2 taps, quality | M |
| 71 | Underwater fog in-scatter (wire the parsed-but-unused key) | CE `cryengine-water.md:245` | ALU | S-M |
| 72 | Caustics through the refracted scene sample | CE `cryengine-water.md:246` | ALU (reuses s4) | M |
| 73 | SSR-lite ray march on the scene copy | CE `cryengine-water.md:247` | fill rate (6 steps), quality | L |
| 74 | SMAA subpixel-change history rejection | CE `cryengine-antialiasing.md:350-358` | ALU (~6) + 4 taps, quality | XS |
| 75 | Hi/lo-frequency adaptive history length | CE `cryengine-antialiasing.md:360-368` | ALU (1 lerp), quality | S |
| 76 | Post-TAA unsharp mask | CE `cryengine-antialiasing.md:370-378` | 4 taps, quality | XS |
| 77 | Ray/AABB history colour clipping | CE `cryengine-antialiasing.md:380-386` | ALU (~15), quality | M |
| 78 | Stencil culling for the SMAA blend-weight pass | CE `cryengine-antialiasing.md:388-397` | fill rate (search only on edges) | M |
| 79 | Optional FXAA 3.9-quality search variant | CE `cryengine-antialiasing.md:399-406` | ALU, quality | M |
| 80 | Three-channel two-Gaussian SSS profile | CE `cryengine-characters.md:145` | ALU (few regs), quality | S |
| 81 | Depth-scaled perspective-correct SSS radius | CE `cryengine-characters.md:146` | ALU, quality | S-M |
| 82 | Per-pixel skin mask (stencil or per-draw constant) | CE `cryengine-characters.md:147` | ALU (skips non-skin), quality | M |
| 83 | Hair soft intersection + coverage alpha | CE `cryengine-characters.md:151` | 1 depth fetch, quality | S |
| 84 | Tight per-frustum caster lists | CE `cryengine-version-deltas.md:245` | culling | M |
| 85 | Preprocessed sprite alpha clip (per-vertex alpha) | CE `cryengine-particles-vfx.md:299` | ALU, quality | M |
| 86 | Glow-map / emissive term for sprites | CE `cryengine-particles-vfx.md:301` | ALU | S-M |
| 87 | Sorted translucent sprite batch (additive needs no sort) | OE `oe-particles.md:203-205` | batching | S |
| 88 | Emission rate accumulator + sub-frame carry | OE `oe-particles.md:111-113` | CPU | S |
| 89 | Bounds box Bounce/Kill + bounciness/friction | OE `oe-particles.md:120-122` | CPU | S |
| 90 | Force box/falloff (turbulence reusing a position hash) | OE `oe-particles.md:135-137` | CPU | M |
| 91 | Blue-noise jitter + temporal accumulation via ping-pong MRT | OE `oe-inventory.md:186` | fill rate (fewer steps for same quality) | M |
| 92 | Ground/contact shadow projected under a volume | OE `oe-inventory.md:184` | fill rate (short march), quality | S |
| 93 | Six-point lighting for volume shading | OE `oe-inventory.md:183` | ALU (fits budget) | S |
| 94 | Half-resolution blur rasters for a screen-space blur (SSS pattern) | DA6 `deep-audit-entities.md:131` | fill rate | S |
| 95 | Alpha probe 64-entry direct-mapped -> 2-way/256 | DA6 `deep-audit-entities.md:133` | CPU | S |
| 96 | Stage-0 resync per atomic caching | DA6 `deep-audit-entities.md:132` | CPU | S |
| 97 | `atomicHasAlpha` cache per geometry | DA1 E6 `deep-audit-core.md:398-400` | CPU | S |
| 98 | Cloud hygiene: flush RW state cache only when a sub-fix writes | DA1 E7 `deep-audit-core.md:401-402` | CPU | S |
| 99 | `D3D9RenderDefault_DUAL`: skip 8 stage writes when `dualPassVehicle` off | DA1 E8 `deep-audit-core.md:403-404` | CPU | S |
| 100 | `resetValues()` patch only on change | DA1 E9 `deep-audit-core.md:405-407` | CPU | S |
| 101 | INI saved twice -> once (atomic writer only) | DA1 E11 `deep-audit-core.md:413-415` | CPU (I/O) | S |
| 102 | `Weather_Init`: lazy `timecyc.dat` parse | DA1 E12 `deep-audit-core.md:416-418` | CPU (startup) | S |
| 103 | First INI parsed twice at startup | DA1 E13 `deep-audit-core.md:419-420` | CPU (startup) | S |
| 104 | Profiler defaults OFF; profiler slot hash; `PfBindPS/VS` hash table | DA1 E10/E14 `deep-audit-core.md:408-423` | CPU | S |
| 105 | Explicit per-object particle state (no global corona window) | CE `cryengine-particles-vfx.md:234-237` | state changes | L |
| 106 | One BRDF table in a `.cpp` instead of per-TU header copies | DA8 `deep-audit-extras-rw.md:231-234` | memory | S |
| 107 | Drop the never-queried `wheels.cpp` init | DA8 `deep-audit-extras-rw.md:235-237` | CPU (startup) | S |
| 108 | Share the ragdoll ground plane and capsule shapes | DA8 `deep-audit-extras-rw.md:238-240`; DA6 `:139` | CPU, memory | S |
| 109 | Ped-pool scan -> death hook / entity list | DA8 `deep-audit-extras-rw.md:241-243` | CPU | M |
| 110 | `texdb` 65,500-entry BSS array -> vector/map | DA8 `deep-audit-extras-rw.md:247-249` | memory | S |
| 111 | `HalfVecSafe` in the vehicle PBR sun/6-light lobes | DA7 #2 `deep-audit-shaders.md:53-62` | ALU (avoids NaN black) | S |
| 112 | SSAO_Temporal double-remap fix | DA7 #4 `deep-audit-shaders.md:79-89` | ALU, quality | S |
| 113 | MotionBlur 24 chromatic taps -> 8 + channel offset | DA7 #10 `deep-audit-shaders.md:175-189` | fill rate | S |
| 114 | SSS_Blur: pack depth into the colour target (36 -> 18 fetches) | DA7 #10 `deep-audit-shaders.md:181-182` | fill rate | S |
| 115 | SMAA search steps as a compile-time literal | DA7 #10 `deep-audit-shaders.md:183-186` | ALU/slots | S |
| 116 | Water: move `LayerAmpRestore` inside the tier>=1 branch | DA7 E2 `deep-audit-shaders.md:221-223` | ALU | XS |
| 117 | `smaaBroken`/`fxFloatRT`/`ivGradePSFailed` latches reset on toggle | DA2 G1-G4 `deep-audit-render-core.md:296-305` | CPU (avoids restart) | S |
| 118 | Canonical full-state reset after device reset (re-apply world baseline + alpha pin) | CE P9 `cryengine-d3d9-renderer.md:355-362` | state changes | S |
| 119 | Divergence receipts at every pass boundary with pass labels | CE P10 `cryengine-d3d9-renderer.md:364-371` | diagnostics | S |
| 120 | Unify the two throttle implementations (2 s/64 vs level-aware/1024) | DA1 E3 `deep-audit-core.md:389-392` | CPU | S |
| 121 | O(n^2) INI-keys pane dedupe -> `unordered_set` | DA1 E4 `deep-audit-core.md:393-395` | CPU (menu) | S |
| 122 | `kKeyDefaults` linear scan -> `unordered_map` | DA1 E5 `deep-audit-core.md:396-397` | CPU (menu) | S |
| 123 | Precache the FX shader table; `FxResetShaderLatches` symmetry | DA2 G2/G5 `deep-audit-render-core.md:298-309` | CPU (hitch) | S |
| 124 | `CreateShaders` lazily instead of loading ~60 shaders at init | DA2 L6 `deep-audit-render-core.md:274-277` | CPU (startup), memory | M |

---

## 5. Cross-cutting themes (what the four engines agree on)

1. **Per-pass ownership beats per-draw churn.** CE's pass objects + RT stack, RAGE's
   per-phase state entry/exit, Atom's per-pass pipeline state - all reduce to "save once, draw
   many". Our biggest measured-offender is the per-mesh prepass bracket (rank 1), then per-pass
   raw-geom saves (rank 2).
2. **Fill rate is the binding term, not slots.** OE8 shows every particle tier is under 512
   slots and still fill-bound; the levers are target size (rank 5), coverage budget (rank 6)
   and half-res. CE's overdraw budget and half-res additive pass say the same.
3. **State restore needs a primitive, not a ledger.** `IDirect3DStateBlock9` (rank 26) and an RT
   stack (rank 27) are the D3D9-native forms of CE's state objects; our three-layer ledger stays
   for diagnosis.
4. **Shader budget must be a build gate.** Six live shaders exceed the guaranteed 512 slots
   (`deep-audit-shaders.md:28-39`). CE's quality-tier + permutation model with a build-time
   budget (rank 24) is the portable half; the runtime mask cache is not.
5. **Classify once, store on the object.** CE resolves material ids at load
   (`Material.cpp:323-330`); our `TexInfo` already has the unused field (`skygfx.h:1143`).
   Rank 17 is the highest-confidence CPU win in the batching class.
6. **Culling quality comes from depth bounds and importance, not capacity.** RAGE's tile record
   carries min/max depth + flags; ours carries 4 index bytes. Ranks 7, 8 and 20 in that order:
   sort/compact first (S), bounds second (M), capacity last (M, slot-limited).
