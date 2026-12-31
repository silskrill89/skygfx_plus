# CryEngine renderer → RW 3.6 D3D9 integration map

Lane: CE3 (read-only). Scope: analyze the CryEngine renderer sources requested for this lane and map
their architecture onto this project's RenderWare 3.6 / D3D9 integration.
Date: 2026-12-20. This document is the only file written.

Evidence tags:

- **[CE]** - CryEngine source, `E:/SDKs/CRYENGINE-1/Code/CryEngine/RenderDll/` (identical content to
  `E:/dev(dave)/releases/GTASource/CRYENGINE-release/Code/CryEngine/RenderDll/`, see §0).
- **[CE1-D3D9]** - supplement from the only *actual* D3D9 renderer on disk:
  `E:/SDKs/FarCry-CE1/RenderDll/XRenderD3D9/` (CryEngine 1). Used only where a real D3D9 mechanism
  matters; clearly marked, never attributed to the requested trees.
- **[V-PROJ]** - this project, `C:/Dev/shaisse_hub/skygfx_plus`.

Line numbers drift while other lanes edit the tree. Every anchor also quotes a symbol name; re-grep
the symbol if a line misses.

---

## 0. Source reality check (read before the map)

The brief asks for the "CryEngine D3D9 renderer path ... whichever the inventory says is CE 3.8-era".
The project inventory already settled what is on disk: **no CE 3.8.x source tree exists on this
machine** (`docs/reports/cryengine-source-inventory.md:7-12`). Both requested trees are the same
**CE 5-era snapshot (2016 fork)**:

- `E:/SDKs/CRYENGINE-1` = CE5-era subset, repo `AFCStudio/CRYENGINE-1`, `release` @ `63418e7`
  (inventory `:21`).
- `E:/dev(dave)/releases/GTASource/CRYENGINE-release` = byte-identical file set to the full CE5 tree
  `E:/SDKs/CRYENGINE-5` minus `.git` (inventory `:23`, `:38-40`). A recursive diff of the two
  `RenderDll` trees returns only line-ending differences.

The folder is still named `XRenderD3D9`, but it is **not** a D3D9 renderer: it contains
`CryRenderD3D11.rc`, D3D11 blend/raster/depth state objects, a DX12 backend and an OpenGL backend.
A search for `IDirect3DDevice9` under the whole requested `RenderDll` returns **zero files**.
The name is a legacy folder name carried forward from the CE 3.x layout.

Also worth flagging for the CE3 lane: CE 3.8 is the Crysis 3 / CryEngine 3 generation (2013);
Crysis 1 (2007) is CryEngine 2. So "CE 3.8-era D3D9" cannot be satisfied by any tree here.

**What this report does instead:** it reads the requested paths (`RenderDll/Common` and
`RenderDll/XRenderD3D9`) for the disciplines that survive the API change - state ownership,
render-pass ordering, resource lifetime, shader management - and maps them onto our pipeline.
Where a D3D9-specific mechanism is the real question (state blocks, device wrapper), it is
supplemented from `FarCry-CE1`'s genuine D3D9 driver and tagged **[CE1-D3D9]**.

---

## 1. Architecture map

### 1.1 How CE structures a frame

Two coexisting paths in the same renderer:

**A. Scene graph → render-item buckets → ordered list processing**

1. Scene traversal emits render items (`EF_AddEf`) into per-list buckets held by `CRenderView`:
   `RenderItems m_renderItems[EFSLIST_NUM]` and `m_BatchFlags[EFSLIST_NUM]`
   [CE] `Common/RenderView.h:191-193`.
2. The list IDs are a fixed enum: `EFSLIST_GENERAL`, `EFSLIST_ZPREPASS`, `EFSLIST_SHADOW_GEN`,
   `EFSLIST_TRANSP`, `EFSLIST_WATER`, `EFSLIST_HDRPOSTPROCESS`, `EFSLIST_POSTPROCESS`,
   `EFSLIST_AFTER_POSTPROCESS`, ... [CE] `CryCommon/CryRenderer/IShader.h:1958-1987`.
3. `EF_EndEf3D` [CE] `XRenderD3D9/D3DRendPipeline.cpp:6367` → `EF_Scene3D` (`:6416`) →
   `EF_RenderScene` (`:6327`) → `RT_RenderScene` (`:5703`).
4. `RT_RenderScene` processes lists in a fixed order (legacy path), e.g.:
   Z-prepass `:5977` → shadow maps `:5987` → deferred preprocess `:6013` → forward opaque
   `:6016` (`FX_RenderForwardOpaque`, defined `:1542`) → water volumes `:6052` →
   transparent below water `:6074` → water `:6082` (`FX_RenderWater`, defined `:2573`) →
   transparent above water `:6100` → half-res particles `:6112` →
   HDR postprocess `:6127` → after-HDR `:6128` → postprocess `:6129` → after-postprocess
   `:6142-6154`.
5. HDR-only setup happens on entry: `RT_RenderScene:5703` swaps the HDR target, computes the
   AA sub-pixel jitter, and prepares post processing before the list walk.

**B. Stage graph (the newer `r_GraphicsPipeline >= 1` path)**

`CStandardGraphicsPipeline::Execute` [CE]
`XRenderD3D9/GraphicsPipeline/StandardGraphicsPipeline.cpp:556` runs registered stages in a
declared order. Registration is explicit and readable at `:66-81`:
`CShadowMapStage`, `CSceneGBufferStage`, `CSceneForwardStage`, then
`CHeightMapAOStage`, `CScreenSpaceObscuranceStage`, `CScreenSpaceReflectionsStage`,
`CScreenSpaceSSSStage`, `CMotionBlurStage`, `CDepthOfFieldStage`, `CAutoExposureStage`,
`CBloomStage`, `CToneMappingStage`, `CSunShaftsStage`, `CPostAAStage`.

Executed order in `:556-783` is: GBuffer → shadow prepare/execute → linearize depth →
depth downsample → deferred decals → Z readback → GBuffer modifiers → cloud volume →
SVOGI → SSR → HeightMap AO → SSO → deferred lighting list → forward opaque → caustics →
volumetric fog → water volumes → transparent below water → water → transparent above water →
depth fixup → half-res particles → HDR postprocess → after-HDR → postprocess → after-postprocess
→ debug deferred.

A crucial detail for us: **CE itself keeps a legacy immediate-mode pipeline next to the stage
graph** and switches back and forth with `SwitchToLegacyPipeline()` /
`SwitchFromLegacyPipeline()` inside `Execute` (e.g. `:565-568`, `:642`, `:689`, `:701`).
Hybrid ownership is not unique to our mod.

**C. Pass objects**

- `CGraphicsPipelineStage` lifecycle: `Init`, `ReleaseBuffers`, `Prepare` [CE]
  `GraphicsPipeline/Common/GraphicsPipelineStage.h:63-79`.
- `CSceneRenderPass` owns depth/color targets, viewport, resource layout and per-pass
  resources; `BeginRenderPass` / `EndRenderPass` bracket it [CE]
  `GraphicsPipeline/Common/SceneRenderPass.h:5-52`.
- `CPrimitiveRenderPass` owns compiled primitives, PSO, resource sets and streams [CE]
  `GraphicsPipeline/Common/PrimitiveRenderPass.h:100-155`.

### 1.2 CE state-block discipline

- **One authoritative logical state**: `uint32 m_CurState` plus `m_StateOr`, `m_StateAnd`,
  `m_ForceStateOr`, `m_CurAlphaRef` [CE] `Common/RenderPipeline.h:682-689`.
- **Compare-and-set entry**: `CD3D9Renderer::FX_SetState` [CE] `XRenderD3D9/D3DFXPipeline.cpp:1028`
  computes `Changed = st ^ m_RP.m_CurState`, applies the OR/AND masks, and returns immediately
  when nothing changed and the alpha ref matches. It then translates the bitfield into full
  D3D11 state descriptions.
- **Immutable state objects, hash-deduped**: blend (`GetOrCreateBlendState` [CE]
  `DriverD3D.cpp:235`, `SetBlendState:256`), rasterizer (`:270`, `:300`), depth-stencil
  (`:315`, `:337`). Each setter early-outs when the cached index is unchanged.
- **Device-level shadow with dirty masks**: `CDeviceManager` tracks bound constant buffers,
  SRVs, UAVs, samplers, vertex/index buffers, topology, blend/depth/raster states
  [CE] `XRenderD3D9/DeviceManager/DeviceManager.h:64-200`; `CommitDeviceStates`
  [CE] `DeviceManager.cpp:913` binds only dirty slots; `SyncToGPU:969`.
- **Canonical reset**: `ResetToDefault` [CE] `DriverD3D.cpp:6473` re-authors the complete state
  (depth, raster, blend, shaders, streams) after device reset or pipeline switch.
- **Pipe reset between groups**: `FX_ResetPipe` [CE] `D3DRendPipeline.cpp:658` resets logical
  state, streams, shader flags and resource pointers, then calls `FX_SetState(GS_NODEPTHTEST)`.
- **State is a packed bitfield**: `GS_DEPTHWRITE` etc. [CE] `CryCommon/CryRenderer/IRenderer.h:1023`.

### 1.3 CE resource lifetime model

- **Registry + refcount**: every GPU-visible object derives from `CBaseResource` [CE]
  `Common/CommonRender.h:97`, refcounted, stored in per-class `SResourceContainer`
  (`:71-87`, list + map + free-ID list). `CBaseResource::Release` [CE]
  `Common/CommonRender.cpp:153-173` decrements, unregisters at zero, and **posts destruction to
  the render thread** (`RC_ReleaseBaseResource`) instead of deleting inline.
- **Textures**: `CTexture : public ITexture, public CBaseResource` [CE]
  `Common/Textures/Texture.h:1385`; `m_nAccessFrameID` tracks last use for streaming/GC
  (`:1467`, `GetAccessFrameId:1775`); `FT_DONT_RELEASE` pinning in `Release` (`:1625`).
- **Device objects**: PSOs, resource layouts and resource sets are cached by
  `CDeviceObjectFactory` [CE] `XRenderD3D9/DeviceManager/DeviceWrapper12.h:635`, with a global
  `ReleaseResources` (`:674`) for device loss and `UpdatePipelineStates` (`:678`) per frame.
- **Buffer pools**: `CDeviceBufferManager::ReleaseEmptyBanks(uint32 frameId)` [CE]
  `Common/DevBuffer.h:202`; `FencedBuffer` (`Common/FencedBuffer.h:20-42`) waits on a GPU fence
  before reusing a dynamic buffer.
- **Device loss**: `m_bDeviceLost` gates rendering; `RT_Reset` [CE] `DriverD3D.cpp:567` handles
  reset/recreate, and many call sites bail on the flag (e.g. `:583`, `:3310`, `:4026`).

### 1.4 CE shader management

- `CShaderMan` [CE] `Common/Shaders/CShader.h:208` owns compilation and the shader cache
  (`mfCompile:247`, `mfPrecacheShaders:562`, `m_ShaderCacheCombinations:365-374`).
- `CShader` is itself a `CBaseResource` [CE] `Common/Shaders/Shader.h:1173`; `Release:1236`
  honours `EF_SYSTEM` before delegating to the registry.
- `SShaderItem` [CE] `CryCommon/CryRenderer/IShader.h:2125` = shader + shader-resources +
  technique + preprocess flags. `CShaderResources` is a separate refcounted resource set
  [CE] `Common/Shaders/ShaderResources.h:17` (`m_nRefCounter:41`, `Release:186`).
- Variant selection is by `rtFlags` / `mdFlags` / `mdvFlags`; constants are bound per object /
  frame / camera through `CHWShader_D3D::mfSetGlobalParams` and `mfSetCameraParams` [CE]
  `XRenderD3D9/D3DHWShader.h:1471-1472`, committed by `FX_Commit`
  [CE] `D3DFXPipeline.cpp:766`.

### 1.5 Our integration (summary with anchors)

**Frame entry points** [V-PROJ]

- `InjectHook(0x704D1E, CPostEffects::ColourFilter_switch)` `src/core/main.cpp:5695`
- `InjectHook(0x53EBE9, CPostEffects::DrawFinalEffects)` `src/core/main.cpp:5711`

**The postfx chain is one 486-line function**: `CPostEffects::ColourFilter_switch`
`src/render/postfx.cpp:4865-5351`. Order:

1. normal buffer `:4924-4927` → velocity buffer `:4931-4934`
2. SSAO (quarter-res, temporal, bilateral) `:4937-4951` → copy depth history `:4955-4958` →
   copy normal history `:4961-4964`
3. pipe chain `:4967-4970`
4. pre-tonemap FX group: sun shafts → DOF → bloom `:5124-5139`
5. colour filter switch `:5216-5264` (Modern = `UpdateFrontBuffer` + `ColourFilter_Modern`)
6. post-tonemap lens group: CA → film grain `:5279-5293`
7. IV grade `:5303-5306` → motion blur `:5309-5312` → height fog `:5315-5318` →
   god rays `:5320-5322`
8. front-buffer sync `:5324` → SSS blur `:5327-5328`

`DrawFinalEffects` `src/render/postfx.cpp:5368` then does SMAA `:5380-5385` → FXAA3
`:5390-5395` → debug menu `:5398-5402` → YCbCr.

**Front-buffer copy discipline**: `CPostEffects::UpdateFrontBuffer` `postfx.cpp:1246` blits the
camera raster into the padded front buffer and flips camera End/Begin. It is coalesced by a
generation counter (`s_ufbCamGen` `:1208-1218`, `UFB_MarkCameraDirty:1219`) inside explicit
tracking windows (`UFB_BeginWindow:1221`, `UFB_EndWindow:1232`), and the camera flip is
SEH-paired (`:1300-1310`).

**Camera/RT scoping**: `CameraScope` POD guard `postfx.cpp:140-260`, `guardedCameraSwap:76`,
`guardedClearRTAndRestore:263`, `guardedSetRT` `pipelinecommon.cpp:1184`.

**State ownership - three layers** [V-PROJ] `src/render/statecontract.h:14-28`:
L1 RenderWare cache (`RwRenderStateSet/Get`), L2 RW D3D9 driver cache
(`RwD3D9SetRenderState/Get`), L3 raw device (`IDirect3DDevice9::Set/GetRenderState`).

- Single chokepoint: `pipeDeviceStateSet` `pipelinecommon.cpp:1428`.
- Park-and-set idiom to defeat cache-hit skips: `pipeRwParkSet:1335`, `pipeL2ParkSet:1342`.
- Raw-write epoch: `pipeRawEpoch:1372`, `pipeRawEpochBump:1378`, `pipeL3Set:1384`.
- Alpha pin: `pipeEnterAlphaMode:1806`, `pipeExitAlphaMode:1983`.
- World baseline at frame boundary: `pipeApplyWorldBaseline:2132`.
- Shadow-state probe: `pipeProbeShadowState:2071`.
- Contract/profiles: `StateProfile` `statecontract.h:31-47`, `ScState:49-91`,
  `StateTxn:93-107`; profile table `statecontract.cpp:128-206`; `stateProfileApply:246`;
  capture `:261`; restore `:309`; receipts `:423`. Consumers: `shadowContract.cpp:191` and
  `:241` (`stateTxnBeginCapture`), `coronaShield.cpp`.
- Raw geometry snapshot (9 states): `s_rawGeomStateIds` `postfx.cpp:3496-3510`,
  `SaveRawGeomStates` / `RestoreRawGeomStates`, used at `:1541/:1609/:1690/:1749` and SMAA
  `:544/:554`.

**Resource handling**: raw `RwRaster*` with manual `RwRasterDestroy`; a partial tracked list
(`TrackRaster` `postfx.cpp:571`, `UntrackRaster:578`, `ReleaseTexOwnedRaster:595`), SMAA static
release (`ReleaseSMAAStaticResources:671`), and a release-only device Reset vtable hook
(`EnsureDeviceResetHook:4778` → `PostFX_DeviceResetHook:4763` → `OnDeviceReset` `:5781`).

**Shader handling**: `makePS` `pipelinecommon.cpp:855`, `makeVS:907`, `CreateShaders:992`,
manual constant uploads (`pipeUploadPBR:1163`).

---

## 2. Term-by-term comparison

Verdict legend: **CE-BETTER** = CE's model is structurally stronger and worth porting;
**MATCH** = equivalent intent; **OURS-BETTER** = our mechanism solves a problem CE does not have
to solve; **DIFFERENT CONSTRAINT** = not comparable because we do not own the host renderer.

| # | Term | CryEngine [CE] | Ours [V-PROJ] | Verdict |
|---|------|----------------|---------------|---------|
| 1 | State authority | One logical `m_CurState` bitfield + masks (`RenderPipeline.h:682-689`), consumed by `FX_SetState` (`D3DFXPipeline.cpp:1028`) | Three caches (L1/L2/L3) reconciled by repair code (`statecontract.h:14-28`, `pipelinecommon.cpp:1428`) | **CE-BETTER by construction.** Ours is forced by a foreign renderer's cache; CE owns the device and can have a single truth. |
| 2 | State transition | Compare-and-set with early-out (`D3DFXPipeline.cpp:1028`) | Park-and-set to force a real transition (`pipelinecommon.cpp:1335`, `:1342`) | **CE-BETTER.** The park idiom is a workaround for cache-hit skips we cannot remove. |
| 3 | State object granularity | Hash-deduped immutable blend/raster/depth objects, rebound only on index change (`DriverD3D.cpp:235/256/270/300/315/337`) | Flat `DWORD` rows in `kScProfile[SP_COUNT][SC_BASE_COUNT]` (`statecontract.cpp:128-206`) | **CE-BETTER.** Grouping interdependent states into one object makes inconsistent combinations unrepresentable. Ours can express an illegal blend/depth pair in one row. |
| 4 | Generic state capture/restore | None; CE re-authors state per pass and uses `ResetToDefault` (`DriverD3D.cpp:6473`) for full reset | `StateTxn` captures/restores all three layers (`statecontract.h:93-107`, `statecontract.cpp:261`, `:309`) | **OURS-BETTER for restore.** CE has no scoped txn. But CE's re-author model is safer than restore-and-hope; port the *re-author* half too. |
| 5 | Texture / sampler binding | Shadowed SRVs/samplers with dirty bitmasks, committed at draw (`DeviceManager.h:64-200`, `DeviceManager.cpp:913`) | RW texture cache + direct `RwD3D9SetTexture` / stage states; no unified shadow | **CE-BETTER.** This is our largest unbounded state surface after render states. |
| 6 | Render-target ownership | Explicit RT stack `m_RTStack[RT_STACK_WIDTH][MAX_RT_STACK]` (`DriverD3D.h:1437-1438`), push/pop with asserts (`D3DFXPipeline.cpp:1647`, `:1764`, `:1833`) | Manual `GetRenderTarget`/`SetRenderTarget` pairs (`postfx.cpp:271-288`, `:958-1000`, `:4203-4316`) plus `CameraScope` and `guardedSetRT` (`pipelinecommon.cpp:1184`) | **CE-BETTER.** Manual save/restore is correct only where every exit path is reviewed; a stack makes imbalance detectable. |
| 7 | Pass ordering | Declared stage list (`StandardGraphicsPipeline.cpp:66-81`) and fixed list order (`D3DRendPipeline.cpp:5977-6154`) | Hard-coded sequence inside `ColourFilter_switch` (`postfx.cpp:4865-5351`) | **CE-BETTER structurally.** Our ordering is correct but implicit; dependencies (velocity before SSAO, depth history after SSAO) live only in comments. |
| 8 | Pass declaration | `CSceneRenderPass` owns targets/viewport/resources (`SceneRenderPass.h:5-52`); `CPrimitiveRenderPass` owns PSO/resources/geometry (`PrimitiveRenderPass.h:100-155`) | Plain function calls; `PostFXPipeline.h` exists with pass methods but has no `.cpp` and no users | **CE-BETTER.** Ours has competing partial abstractions (`PostFXPipeline`, `StateProfile`, ad-hoc guards) and no single pass object. |
| 9 | Render-item batching | Per-list buckets with batch flags and sort keys (`RenderView.h:191-193`) | Direct calls, no batching | **CE-BETTER in general, N/A for postfx.** Relevant only if we ever batch world geometry. |
| 10 | Resource lifetime | Refcounted registry + IDs (`CommonRender.h:71-97`), release deferred to render thread (`CommonRender.cpp:153-173`) | Raw pointers, manual destroy, partial tracked list (`postfx.cpp:571`, `:595`) | **CE-BETTER.** A missed destroy leaks; a premature one crashes. The registry removes the class of bug. |
| 11 | GPU-safe release | Fenced buffers (`FencedBuffer.h:20-42`), pool bank release by frame ID (`DevBuffer.h:202`) | Immediate `RwRasterDestroy` / texture `Release` in teardown | **CE-BETTER.** D3D9 has no fences, but a one-frame deferred queue is feasible and removes use-after-free risk with the driver. |
| 12 | Device reset / loss | `m_bDeviceLost` + `RT_Reset` + invalidate/restore of device objects (`DriverD3D.cpp:567`, `:583`; `DeviceWrapper12.h:674`) | Release-only Reset vtable hook (`postfx.cpp:4778`) + `OnDeviceReset` (`:5781`) | **DIFFERENT CONSTRAINT.** We cannot own the game's Present/Reset path, so a vtable hook is the only shape. CE's *invalidation registry* is portable; its *control flow* is not. |
| 13 | Shader management | `CShaderMan` cache + `SShaderItem` + `CShaderResources` (`CShader.h:208`, `IShader.h:2125`, `ShaderResources.h:17`) | `makePS`/`makeVS` + hardcoded registers (`pipelinecommon.cpp:855`, `:907`, `:992`) | **CE-BETTER for variants**, ours simpler. Our manual c22/c23 rule (AGENTS.md) is exactly the class of bug CE's resource sets prevent. |
| 14 | Shader constants | Reflection-driven per-frame/object/camera constant buffers (`D3DHWShader.h:1471-1472`) | Manual `pipeUploadPBR` (`pipelinecommon.cpp:1163`) | **CE-BETTER.** SM3.0 has no CBs, but a single upload function per shader stage is portable. |
| 15 | Postprocess resolution strategy | Stable half → quarter downsample chain for exposure/bloom (`StandardGraphicsPipeline.cpp:499-513`) | Bloom mip pyramid, mip0 half-res, up to 6 levels (`postfx.cpp:3982-4136`) | **MATCH.** Ours is the D3D9-appropriate equivalent. |
| 16 | Postprocess ordering | DOF → motion blur → downsample → auto exposure → bloom → lens optics → sun shafts → tonemap (`StandardGraphicsPipeline.cpp:431-553`) | FX group → colour filter/tonemap → lens → IV grade → **motion blur** → fog → god rays → SSS (`postfx.cpp:5124-5328`) | **MIXED / CE-BETTER.** CE motion-blurs the HDR frame *before* exposure/tonemap; ours runs after tonemap. CE also exposes before bloom. Ours has velocity + SSAO before the filter, which CE also does earlier. |
| 17 | Postprocess AA | `CPostAAStage` after postprocess (`StandardGraphicsPipeline.cpp:81`, `:427`) | SMAA/FXAA3 in `DrawFinalEffects` after the filter (`postfx.cpp:5380-5395`) | **MATCH.** |
| 18 | Fullscreen-pass helper | `CFullscreenPass` with `InputChanged` dirty tracking (`FullscreenPass.h:20-37`) | `FxPassToRT` (`postfx.cpp:4174`) / `FxFramePass` (`:4330`), no input-dirty tracking | **CE-BETTER.** Cheap bandwidth win: skip passes whose inputs did not change. |
| 19 | Threading model | Render-thread command buffer (`RenderThread.cpp:1887` `RC_RenderScene`) | Synchronous hooks on the game/render thread | **DIFFERENT CONSTRAINT.** |
| 20 | Validation / profiling | `PROFILE_LABEL_SCOPE`, pass labels, statoscope | `PERF_SCOPE` + dbglog receipts (`statecontract.cpp:423`) | **MIXED.** CE has better tooling; our divergence receipts (`[state_restore] ... divergence=N`) are better state-drift evidence than CE emits. |
| 21 | Device wrapper | `CCryDeviceWrapper` + hooks (`CryDeviceWrapper.h:886-897`) | RW 3.6 driver + our own chokepoints | **DIFFERENT CONSTRAINT.** CE owns the device; we wrap someone else's. |
| 22 | State-block API use (D3D9-specific) | [CE1-D3D9] CE1's D3D9 device wrapper exposes `CreateStateBlock`/`BeginStateBlock`/`EndStateBlock` (`FarCry-CE1/RenderDll/XRenderD3D9/DriverD3D9.h:129-131`) but only logs pass-through (`D3DLog.cpp:1058-1071`); the renderer drives a logical `m_CurState` instead (`DriverD3D9.cpp:1423`, `:3519`) | We use neither `IDirect3DStateBlock9` nor a logical state; we reconcile caches ad hoc | **CE-BETTER.** `IDirect3DStateBlock9` is available in D3D9 and is the closest native analogue of CE's state objects - see port P1. |

---

## 3. Ranked ports

Ranked by value / effort. "SM3.0" is assessed for every item even where it is API-level.

### P1 - Use `IDirect3DStateBlock9` as the pass-state primitive

- **Port:** CE's immutable state-object idea to D3D9's native `IDirect3DStateBlock9`
  (`Capture`/`Apply` of the D3D9 device's full state). Our `StateTxn` currently hand-captures 14
  base columns across three layers (`statecontract.cpp:261-309`); a state block captures
  *everything* the device owns (render, texture-stage, sampler, streams, shaders) in one opaque
  object, and is exactly the D3D9 mechanism CE1's wrapper exposed
  ([CE1-D3D9] `DriverD3D9.h:129-131`). Keep the three-layer ledger for *diagnosis*, use the state
  block for *restore*.
- **Effort:** M. **Target:** `src/render/statecontract.{h,cpp}` (extend `StateTxn` with an
  optional `IDirect3DStateBlock9*` member), consumers `shadowContract.cpp`, `coronaShield.cpp`.
- **SM3.0:** N/A - API-level, fully feasible on D3D9. Caveat: RW 3.6's cache will be stale after
  `Apply()`, so pair with `stateContractSyncCacheFromDevice` (`statecontract.cpp:399`).

### P2 - Explicit render-target stack

- **Port:** CE's `FX_PushRenderTarget` / `FX_PopRenderTarget` with a fixed-depth stack and
  asserts ([CE] `DriverD3D.h:1437-1438`, `D3DFXPipeline.cpp:1647/1764/1833`). Replace the manual
  `GetRenderTarget`/`SetRenderTarget(old)` pairs in `postfx.cpp` (`:271-288`, `:958-1000`,
  `:4203-4316`) with `pipePushRT(ras[, depth])` / `pipePopRT()` that also restores the viewport
  and the RW raster context. Add an imbalance assert at frame end (CE has
  `assert(m_nRTStackLevel[0] == 0)` [CE] `DriverD3D.cpp:750`).
- **Effort:** M. **Target:** `src/render/pipelinecommon.cpp` (new helpers) + all `postfx.cpp` RT
  sites; `src/render/postfx.h` declarations.
- **SM3.0:** N/A - API-level, fully feasible.

### P3 - Ordered pass table for the postfx chain

- **Port:** CE's stage registration ([CE] `StandardGraphicsPipeline.cpp:66-81`) as a static table
  of `{name, fn, inputs_mask, outputs_mask, required_shaders}` driving `ColourFilter_switch`
  instead of 486 lines of inline sequence (`postfx.cpp:4865-5351`). This makes the implicit
  dependencies explicit (velocity before SSAO, depth copy after SSAO, tonemap before lens, MB
  before/after tonemap as a declared flag).
- **Effort:** M. **Target:** new `src/render/postfx_passes.h` + `postfx.cpp` (rewrite the body of
  `ColourFilter_switch` as a table walk). `PostFXPipeline.h` is dead (`:7-102`, no `.cpp`, no
  users) and should be retired or become the table's home.
- **SM3.0:** N/A - CPU-side ordering.

### P4 - Move motion blur before tone mapping

- **Port:** CE copies the HDR target immediately before the MB pass and runs MB before
  downsample/exposure/bloom/tonemap ([CE] `StandardGraphicsPipeline.cpp:469-482`). Ours runs MB
  after the colour filter/tonemap (`postfx.cpp:5309-5312`). Blurring post-tonemap compresses
  highlights differently and is why our MB can look like a smear on bright areas. Keep the
  velocity buffer where it is (`:4931-4934`) - velocity is a scene-space input.
- **Effort:** S (move one call + retune strength). **Target:** `src/render/postfx.cpp:5309-5312`.
- **SM3.0:** Feasible - the velocity reconstruction and blur are already `ps_3_0`.

### P5 - Resource registry with deferred release

- **Port:** CE's `CBaseResource` registry + render-thread deferred release ([CE]
  `CommonRender.h:71-97`, `CommonRender.cpp:153-173`) and frame-ID access tracking
  ([CE] `Texture.h:1467`). Minimum viable version: register every `RwRaster`/`RwTexture`/`IDirect3DTexture9` we create in `postfx.cpp`
  (seed: `TrackRaster:571`), tag it with the creating frame, and release through one queue at
  frame end (or in `OnDeviceReset:5781`) instead of scattered `RwRasterDestroy` calls.
- **Effort:** M. **Target:** `src/render/postfx.cpp` (`TrackRaster`, `ReleaseTexOwnedRaster:595`,
  `ReleaseSMAAStaticResources:671`, `OnDeviceReset:5781`).
- **SM3.0:** N/A - API-level, fully feasible. D3D9 has no GPU fence; a one-frame delay plus
  `IDirect3DQuery9` (`D3DQUERYTYPE_EVENT`) is the D3D9 equivalent of CE's `FencedBuffer`
  ([CE] `FencedBuffer.h:20-42`).

### P6 - One state chokepoint for *all* raw writes

- **Port:** CE's `CommitDeviceStates` dirty-mask discipline ([CE] `DeviceManager.cpp:913`) as an
  invariant, not a new cache: forbid direct `dev->SetRenderState` outside `pipeDeviceStateSet`
  (`pipelinecommon.cpp:1428`) and `pipeL3Set` (`:1384`), and extend the chokepoint to
  `SetTexture`/`SetSamplerState` (CE shadows SRVs/samplers too, `DeviceManager.h:64-200`).
  Current raw-write sites are guarded only locally (e.g. `s_rawGeomStateIds`,
  `postfx.cpp:3496-3510`).
- **Effort:** M. **Target:** `src/render/pipelinecommon.cpp` (add `pipeDeviceTextureSet`),
  `src/render/postfx.h`; mechanical sweep of `postfx.cpp` raw writes.
- **SM3.0:** N/A - API-level, fully feasible.

### P7 - Fullscreen-pass input-dirty tracking

- **Port:** `CFullscreenPass::InputChanged` ([CE] `FullscreenPass.h:20-37`): keep the last four
  input identities (source textures + params) and skip the pass when unchanged. Applies to
  `FxPassToRT` (`postfx.cpp:4174`) and `FxFramePass` (`:4330`).
- **Effort:** S. **Target:** `src/render/postfx.cpp:4174-4340`.
- **SM3.0:** N/A - CPU-side gate; saves bandwidth on a 1920x1080 full-screen pass.

### P8 - Shader variant key + single constant-upload path

- **Port:** CE's variant selection by `rtFlags`/`mdFlags`/`mdvFlags` and `SShaderItem` resource
  sets ([CE] `IShader.h:2125`, `ShaderResources.h:17`). Ours is `makePS`/`makeVS`
  (`pipelinecommon.cpp:855/907`) plus per-pipe manual uploads. Minimum: a variant key struct
  (pipeline, PBR flags, normal-map, mobile) used to pick the PS/VS pair, and one
  `pipeUploadShaderParams(stage)` replacing scattered register writes - `pipeUploadPBR:1163` is
  the existing seed.
- **Effort:** L. **Target:** `src/render/pipelinecommon.cpp` (`CreateShaders:992` and the upload
  helpers), `src/skygfx.h` (key struct).
- **SM3.0:** Feasible in the constant-layout sense (`vs_3_0`/`ps_3_0` have fixed register banks;
  the AGENTS.md c22/c23 rule is exactly the layout contract). Not feasible: D3D11-style
  reflection or constant buffers - D3D9 SM3.0 has only register sets.

### P9 - Canonical full-state reset after device reset

- **Port:** `ResetToDefault` ([CE] `DriverD3D.cpp:6473`): after `OnDeviceReset` (`postfx.cpp:5781`)
  re-apply the complete canonical state, not only the resources. We already have
  `pipeApplyWorldBaseline` (`pipelinecommon.cpp:2132`) - call it (and the alpha pin) from the
  reset path.
- **Effort:** S. **Target:** `src/render/postfx.cpp:5781` + `src/render/pipelinecommon.cpp:2132`.
- **SM3.0:** N/A - API-level.

### P10 - Divergence receipts at every pass boundary

- **Port:** our own `stateContractReceipt` ([V-PROJ] `statecontract.cpp:423`) is already better
  than anything CE emits; extend it with CE's pass labels ([CE] `PROFILE_LABEL_SCOPE`) so a
  `[state_restore]` line carries the pass name, and emit one receipt at each pass boundary in the
  P3 table.
- **Effort:** S. **Target:** `src/render/statecontract.cpp:423`, `src/render/postfx.cpp`.
- **SM3.0:** N/A.

### Do not port

- D3D11/DX12 PSO and resource-set architecture (`DeviceWrapper12.h:635`, `PrimitiveRenderPass.h`):
  requires a device we do not own and an API D3D9 does not have.
- Render-thread command buffer (`RenderThread.cpp:1887`): we run inside the game's thread.
- `CShaderMan` / remote shader compiler / shader reflection (`CShader.h:208`,
  `D3DHWShader.h:1471`): our shaders are precompiled CSOs embedded in the DLL.
- Texture streaming (`PlanningTextureStreamer`, `m_nAccessFrameID` GC): we allocate a handful of
  screen-sized rasters, not a streaming world.
- Stereo, SVOGI, MSAA resolve path, volumetric clouds/fog: orthogonal to the postfx integration.

---

## 4. What CE does better - one paragraph version

CE makes illegal states unrepresentable at three levels: a single logical state word
(`RenderPipeline.h:682-689`), immutable hash-deduped state objects (`DriverD3D.cpp:235/270/315`),
and a dirty-mask device shadow (`DeviceManager.h:64-200`). Passes own their render targets through
a stack (`D3DFXPipeline.cpp:1647/1764/1833`) and their resources through a refcounted registry with
deferred release (`CommonRender.cpp:153`). Ordering is declared, not implied
(`StandardGraphicsPipeline.cpp:66-81`). We cannot copy the ownership model because we do not own
the device or the game loop, but the *invariants* are portable: use D3D9 state blocks for restore
(P1), a real RT stack (P2), a declared pass table (P3), a resource registry (P5), and one write
chokepoint (P6).

---

## 5. Method / sources

- Read: `RenderDll/Common/{Renderer,RenderPipeline,RenderView,CommonRender,CryDeviceWrapper,DevBuffer,FencedBuffer}.{h,cpp}`,
  `Common/Textures/Texture.h`, `Common/Shaders/{CShader,Shader,ShaderResources}.h`,
  `Common/PostProcess/*`, `XRenderD3D9/{D3DRendPipeline,D3DFXPipeline,DriverD3D}.cpp`,
  `XRenderD3D9/DriverD3D.h`, `XRenderD3D9/DeviceManager/{DeviceManager.h,DeviceManager.cpp}`,
  `XRenderD3D9/GraphicsPipeline/StandardGraphicsPipeline.cpp`,
  `XRenderD3D9/GraphicsPipeline/Common/*.h`, `CryCommon/CryRenderer/{IRenderer,IShader}.h`.
- `RenderDll` in the two requested trees is line-ending-identical; anchors are given against
  `E:/SDKs/CRYENGINE-1`.
- Project-side anchors re-greppable by symbol: `pipeDeviceStateSet`, `pipeApplyWorldBaseline`,
  `pipeEnterAlphaMode`, `ColourFilter_switch`, `UpdateFrontBuffer`, `EnsureDeviceResetHook`,
  `StateTxn`, `kScProfile`.
- Version determination: `docs/reports/cryengine-source-inventory.md:7-12,21-23,38-42`.
