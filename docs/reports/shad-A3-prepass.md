# SH-A3 - quarter-res depth prepass: coverage, correctness, extension plan

Read-only lane (SH-A3). This file is the only write. Sources read:
`src/render/depthPrepass.cpp/.h`, `src/render/buildingPipe.cpp` (prepass draw site),
`src/render/vehiclePipe.cpp`, `src/core/main.cpp` (default/ped callback),
`shaders/ps/DepthPrepass.hlsl`, `shaders/ps/SSAO.hlsl(i)`,
`shaders/vs/buildingPBRVS.hlsl`, `shaders/vehiclePipeVS.hlsl`, `shaders/vs/pedPBRVS.hlsl`,
`docs/reports/sun-shadow-design.md`.

Tags: **[V]** verified in source at the cited line, **[U]** estimate / unverified.

---

## 1. What exists today

### 1.1 Target and lifecycle (`depthPrepass.cpp`)

- Quarter-res size `ceil(screen/4)` (`depthPrepass.cpp:133-136`), `R32F` colour RT
  (`:154-157`) with `A8R8G8B8` fallback (`:160-162`), paired with a **non-MSAA**
  `D24S8` DS (`D16` fallback) of the same size (`:170-176`) **[V]**.
- The RT is published as the borrowed SSAO depth alias `g_ssaoDepthTex/Surf`
  (`:90-93`, re-published every frame at `:224`); `postfx.cpp` owns the pointer
  (`postfx.cpp:5729`, publish at `:5750-5768`) and never Releases it **[V]**.
- `QuarterDepth_Begin` (`:206-319`) saves RT0/DS/viewport, 11 render states and
  PS c220-c222, binds the quarter-res pair, clears **once per frame**
  (`renderFrame` stamp, `:263-271`), and sets the depth-test states **[V]**.
  `QuarterDepth_End` (`:324-356`) restores exactly what was saved **[V]**.
- Fail-closed: any creation/bind fault logs once and leaves the alias NULL
  (`:183-192`), SSAO then bails on NULL **[V]**.
- Sole release site: `postfx.cpp:5869` (device reset) **[V]**.

### 1.2 The depth shader (`shaders/ps/DepthPrepass.hlsl`)

- Needs **one interpolator**: `worldPos : TEXCOORD2` (`:25-28`) **[V]**.
- `d = dot(worldPos - eyePos, camAt)` (view-space distance), then
  `z = A + B/d` with `A = f/(f-n)`, `B = -nf/(f-n)` from `c220-c222`
  (`:30-40`; uploaded at `depthPrepass.cpp:284-306`) **[V]**.
- This is the **exact inverse** of SSAO's `GetViewPos`:
  `viewZ = projInfo.z / (depth - projInfo.w)` with
  `projInfo = {rx, ry, -n*f/(f-n), f/(f-n)}` (`SSAO.hlsli:41-57`;
  upload at `postfx.cpp:6630-6638`, `:6876-6882`) **[V]**.

### 1.3 The only draw site (`buildingPipe.cpp:2947-2957`)

Inside the PBR building callback's per-mesh loop, immediately before the main
draw:

```cpp
if(config->depthPrepassEnable && pbrVsOk && !fallbackSelected
   && !gRenderingSpheremap
   && (RwCamera*)RWSRCGLOBAL(curCamera) == Scene.camera){
    void *depthPS = QuarterDepth_GetPS();
    if(depthPS && QuarterDepth_Begin()){
        buildingPipe_bindPS(depthPS, "depthprepass_ps");
        D3D9Render(resEntryHeader, instancedData);
        buildingPipe_bindPS(meshPS, "pbrbld_ps_after_prepass");
    }
    QuarterDepth_End();
}
```

The VS bound at that point is `buildingPBRVS` (`buildingPipe.cpp:2582`), whose
`TEXCOORD2 = WorldPos` and `c0-c3 = WVP` (`buildingPBRVS.hlsl:5-6,18,58,71,82`)
**[V]**. There is no other `QuarterDepth_Begin` caller anywhere in the tree
(grep: only `buildingPipe.cpp:2950-2956` + the release at `postfx.cpp:5869`)
**[V]**.

---

## 2. Current coverage table

`depthPrepassEnable` defaults off (`presets.cpp:206`) **[V]**.

| Draw path | Callback / site | Contributes depth today | Why |
|---|---|---|---|
| World geometry through the building PBR path: buildings, roads, terrain, trees, objects | `buildingPipe` PBR cb, `buildingPipe.cpp:2947-2957` | **YES** | the only prepass site |
| - of which alpha-cutout (trees, cutout textures) | same | **YES, as solid quads** | alpha test forced off (`depthPrepass.cpp:276`); depth PS ignores texture alpha |
| - of which alpha-blended (glass, fences, decals) | same | **YES, as opaque** | gate checks no alpha/blend class; blend forced off (`:277`) |
| - Xbox/fallback VS meshes | same | NO | `!fallbackSelected` gate (`:2947`) |
| - Tag-rendered atomics | same | NO | `continue` before the prepass (`:2887-2894`) |
| Vehicles - opaque paint | `EnvPBR` cb, `vehiclePipe.cpp:4409-4434` | **NO** | no `QuarterDepth_*` call |
| Vehicles - glass | `vehiclePipe.cpp:3766-3772` | **NO** | " |
| Vehicles - tyres | `vehiclePipe.cpp:3908-3910` | **NO** | " |
| Peds (`skinPipe`) | `myDefaultCallback`, `main.cpp:891`, draw `RxPipelineExecute` `:1089/1092/1096` | **NO** | no hook; pipeline owns VS/PS |
| Props / pickups / markers (default pipe) | same callback | **NO** | " |
| Grass | `grassRenderCallback`, `main.cpp:743` | **NO** | own callback |
| Water | `waterPipe` | **NO** | own pipe |
| Sky, particles, effects, HUD | - | NO | correctly excluded |

So: **building-PBR-callback meshes only** - and that includes blended and cutout
materials, not just opaque ones.

---

## 3. Is the prepass depth correct for shadow receivers?

Verdict: **the maths is exact, the buffer is not receiver-complete.** Where a
pixel is written, the value is the correct window depth for the main camera
(F1). But several receivers are missing or misrepresented (F2-F6). The sun
shadow design already flags this: "the prepass is buildings-only today, so
receivers (peds, vehicles) are holes until it is extended"
(`sun-shadow-design.md:190-191`) **[V]**.

**F1 [V] Exact where drawn.** Same `A/B` as SSAO (`depthPrepass.cpp:291-306`
vs `postfx.cpp:6630-6638`), same WVP as the main draw, main camera only
(`buildingPipe.cpp:2947-2949`). No bias, no MSAA mismatch.

**F2 [V] Holes: vehicles, peds, props, grass, water, fallback-VS world meshes**
(§2). For the shadow composite, a pixel on a car/ped reads the depth of the
world *behind* it: `GetViewPos` reconstructs a wrong world position, so the
shadow test runs at the wrong place - worse than no shadow. SSAO shows the same
as halos around cars/peds.

**F3 [V] Cutouts are solid.** Trees and cutout building textures write depth for
the whole quad (alpha test off at `depthPrepass.cpp:276`; the tree-alpha clip
lives in the tree PS, which is only bound for the main draw,
`buildingPipe.cpp:2927-2929`, not the prepass draw at `:2952`). Receivers behind
foliage get the foliage quad's depth.

**F4 [V] Blended materials are opaque.** The prepass gate never checks the
alpha class or the blend state, and `ALPHABLENDENABLE` is forced off
(`depthPrepass.cpp:277`). Glass/fence/decal quads occlude the surface behind
them.

**F5 [V] Projection assumption.** `A/B` and `camAt` come from
`cam->nearPlane/farPlane` and the camera LTM (`depthPrepass.cpp:288-298`). If
the game ever renders the main camera with a different projection than the RW
camera fields describe (cutscene/widescreen/far-clip tweaks), every depth is
wrong. Cheap fix: derive `A = m[10]`, `B = m[14]` from the device's actual
`D3DTS_PROJECTION` instead of near/far.

**F6 [V] Precision.** `R32F` is full float; the `A8R8G8B8` fallback is 8-bit
depth (`depthPrepass.cpp:160-162`) - 1/256 quantisation, metres of error at
distance. Nothing disables SSAO on the fallback; only a log line records the
format (`:198-199`).

**F7 [V] Quarter-res is coarse at silhouettes.** 1/16 of the pixels; a 4x4 full-res
block shares one depth. Acceptable for SSAO (it runs at quarter res); for the
shadow composite it means shadow edges wobble at object silhouettes.

**F8 [V] c220-c222 leak on a pure device.** `GetPixelShaderConstantF` fails on
`D3DCREATE_PUREDEVICE`, `constSaved` stays false, and the prepass constants are
not restored (`depthPrepass.cpp:299-305`, `:343-347`). No shader in the tree
reads c220-c222 today, so it is harmless now - it is a trap for any future
shader that does.

**F9 [V] Alpha policy ordering.** The prepass draw happens before the main
draw's alpha-test/dual-pass policy block (`buildingPipe.cpp:2958-3017`), so it
can never match the main pass's cutout behaviour without extra work.

---

## 4. Extension plan (3 steps)

Scope rule: this extends the **receiver depth** only. The prepass must never
become the shadow map (`sun-shadow-design.md:355-356`) and the INTZ hook stays
gone (`:351-352`).

### Step 1 - Vehicles (low risk, highest value)

**Hook points** - `CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR`
(`vehiclePipe.cpp:3132`); WVP is already in c0-c3 for this callback
(`:3254`), and `main_vehiclePBR` writes `WorldPos : TEXCOORD2`
(`vehiclePipeVS.hlsl:74`), so `DepthPrepass.hlsl` works unchanged:

| Draw | Site | Include? |
|---|---|---|
| opaque paint | `vehiclePipe.cpp:4409-4434` | yes |
| tyres | `:3908-3910` | yes |
| glass | `:3766-3772` | only if the mesh is not blended (F4 policy) |

**Gate** (mirror of `buildingPipe.cpp:2947-2949`):
`config->depthPrepassEnable && vehiclePBRVS && !gRenderingSpheremap &&
(RwCamera*)RWSRCGLOBAL(curCamera) == Scene.camera`.
The spheremap/camera gate matters here: the same callback runs for the
reflection pass (`vehiclePipe.cpp:3190-3202`, `:3639-3653`) **[V]**.

**Per-mesh sequence**: `QuarterDepth_GetPS()`, `QuarterDepth_Begin()`, bind the
depth PS raw, `D3D9Render(resEntryHeader, instancedData)`, then force the
vehicle PS dedupe cache (`vehDedupeForcePS(&vehDedupe, meshPS)`) and
`QuarterDepth_End()` - the same "raw bind behind the cache" pattern the
PipeChain classify draw already uses (`vehiclePipe.cpp:4460-4463`) **[V]**.
c22/c23 are constants and are not touched.

**Cost [U]**: per mesh = the Step-1 overhead in §5 (~53 D3D calls) + one extra draw
re-running the full `main_vehiclePBR`. ~10-40 visible vehicles x ~5-15 meshes
= ~100-400 prepass draws. At 1080p the fill is 480x270 = 129,600 px, negligible;
the vertex cost is a second full VS per vehicle vertex.

### Step 2 - Peds and default-pipe props (high risk, defer)

**Hook point**: `myDefaultCallback` (`main.cpp:891`, hooked at `0x7491C0`),
around `RxPipelineExecute(pipe, atomic, 1)` (`:1089`, `:1092`, `:1096`).

**Problem**: the game pipeline owns both VS and PS in that execute, so a depth
PS cannot simply be interposed. Options:

1. **Clone the default pipeline** (`RxPipelineClone`) with depth-only VS/PS and
   execute the atomic through the clone. Requires a depth VS matching the ped
   vertex layout (RpSkin: POSITION/NORMAL/TEXCOORD0/BLENDWEIGHT/BLENDINDICES,
   `pedPBRVS.hlsl:42-48`).
2. **Reuse `pedPBRVS.hlsl`** - it exists, compiles, and is referenced by no C++
   code today (grep: only docs). `WorldPos : TEXCOORD2` (`:54`), WVP c0-c3
   (`:24`), world c24-c27 (`:31`). Its bone palette is a deliberate no-op
   because the game CPU-skins before the draw (`:84-99`) - so a depth VS must
   use the already-skinned world-space position with the view-proj only, not a
   WVP, or it double-transforms.
3. **Defer**: accept the ped hole, mask the composite by the normal buffer.

**Cost [U]**: peds are the most atomics-heavy group (several atomics per ped), so
the per-atomic overhead dominates; expect the worst CPU cost of the three steps.
**Risk: high** (pipeline ownership, vertex declaration, skinning space).

### Step 3 - Harden and amortise existing coverage (no new pipes)

All inside `buildingPipe.cpp:2947-2957` / `depthPrepass.cpp`:

1. **Cutout-aware depth**: add `DepthPrepassCutout.hlsl` that samples s0 and
   clips at the same ref the main draw uses (`TAC_CUTOUT` -> `GREATER@0x60`,
   `buildingPipe.cpp:2983-2993`); or keep the tree PS's `c1` ref contract. Alpha
   test alone is not enough - the depth PS outputs alpha 1, so a fixed-function
   test always passes.
2. **Skip blended surfaces**: read the blend/vertex-alpha state at the gate and
   skip `TAC_FADED` / blended meshes (F4).
3. **Fallback VS meshes**: needs a depth VS for `xboxBuildingVS`'s space
   (`buildingPipe.cpp:2587-2589`) - or a VPOS-based PS (see §7 item 1).
4. **Amortise**: WVP is per-atomic, so hoist `QuarterDepth_Begin/End` to the
   atomic level and draw all its meshes inside one window (or run a prepass-only
   mesh loop at callback entry). Cuts the §5 bookkeeping by the meshes-per-atomic
   factor.
5. **Dedicated depth VS**: the prepass currently re-runs `buildingPBRVS`'s full
   7-light loop (`buildingPBRVS.hlsl:111-117`) for a shader that only needs WVP
   and world pos. A 3-register `DepthPrepassVS` (c0-c3 WVP, c24-c27 world,
   output world pos) removes that cost, and can also output clip `z/w` to make
   the PS projection-independent (F5).

---

## 5. Per-atomic cost model

Exact counts from the current code **[V]**:

| Phase | D3D9 calls |
|---|---|
| `Begin` | `TestCooperativeLevel` 1, `GetRenderTarget` 1 (+AddRef), `GetDepthStencilSurface` 1 (+AddRef), `GetViewport` 1, `GetRenderState` x11, `SetRenderTarget` 1, `SetDepthStencilSurface` 1, `SetViewport` 1, `SetRenderState` x11, `GetPixelShaderConstantF` x3, `SetPixelShaderConstantF` x3, `Clear` once per frame |
| `End` | `SetRenderTarget` 1, `SetDepthStencilSurface` 1, `SetViewport` 1, `SetRenderState` x11, `SetPixelShaderConstantF` x3, Release x2 |
| **Total per mesh** | **~53 D3D9 calls + 2 AddRef/Release + 1 extra draw** |

The extra draw itself costs a **full VS per vertex** (currently the PBR VS with
its 7-light loop) and **1/16 of the screen** of fill (129,600 px at 1080p)
**[U]**.

Per-call D3D9 cost is unmeasured: at ~50-300 ns per call, 1000 prepass meshes
is ~2.6-16 ms of CPU in bookkeeping alone - the per-mesh RT/DS switch is the
item to measure first **[U]**. This is why Step 3.4 (hoist to atomic) is a
prerequisite for broad enablement, not a nicety.

---

## 6. Risks

| Risk | Detail | Mitigation |
|---|---|---|
| State desync | Every new hook must save/restore through all three layers (rw cache / driver / device), the doctrine in `main.cpp:919-983` | reuse `QuarterDepth_Begin/End`; A/B frame diff per pipe |
| Pure-device constant leak | c220-c222 not restored (F8) | read the projection matrix instead of writing private registers (F5 fix removes them) |
| c22/c23 contract | Vehicle mesh PS is swapped raw for the prepass | restore via `vehDedupeForcePS`, never touch c22/c23 constants |
| Reflection cameras | Vehicle cb runs for the spheremap/reflection pass | same `!gRenderingSpheremap && curCamera == Scene.camera` gate as buildings |
| VS contract drift | Depth PS reads `TEXCOORD2` as world pos; any VS swapped into the path that writes something else silently corrupts depth | pin the contract per hook; the `!fallbackSelected` gate is the current guard |
| Blended/cutout surfaces | F3/F4 - wrong receiver depth | Step 3.1/3.2 |
| Ped pipeline ownership | Step 2 cannot interpose PS/VS around `RxPipelineExecute` | pipeline clone or defer |
| 8-bit fallback | `A8R8G8B8` depth (F6) | log once and disable SSAO/prepass on the fallback |
| Quarter-res edges | F7 | composite at the same quarter res; don't upsample the depth |
| CPU overhead | §5 | hoist Begin/End, dedicated depth VS |

---

## 7. Open verification items

1. **VPOS re-test.** `DepthPrepass.hlsl:11` records "vPos is NOT available in
   ps_3_0 (fxc X5631)", but D3D9 documents VPOS as a ps_3_0 input. If a 5-minute
   re-test accepts `float4 vPos : VPOS`, the depth PS becomes projection-
   independent and needs no `TEXCOORD2` contract at all - which would also make
   peds (Step 2) much cheaper. Low effort, high leverage.
2. Measure the per-mesh bookkeeping cost (§5) with the prepass on/off in a dense
   city scene.
3. Confirm whether SA ever renders the main camera with a projection that
   differs from `cam->nearPlane/farPlane` (F5).
