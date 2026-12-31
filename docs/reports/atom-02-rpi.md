# Atom RPI (Render Pipeline Interface) — architecture map

Report lane: AT2 (read-only). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Date: 2026-12-21.

## 0. Source root and what is actually on disk

The oDerby build tree only holds generated build files. Its install script points at
the real SDK:

- `C:/Dev/shaisse_hub/oDerby/build/windows/External/Atom-443702a9/cmake_install.cmake:1`
  → `# Install script for directory: C:/O3DE/26.10/Gems/Atom`

Real source root: **`C:/O3DE/26.10/Gems/Atom`**.

Important limitation: this SDK install ships **headers and data assets only** (0 `.cpp`
under `Gems/Atom`, 853 `.h`). So every anchor below is a header line or a JSON asset
line, never an implementation line. Where a behaviour lives only in `.cpp` (not
installed), the header's doc comment is quoted instead of guessed at.

Key roots used in this report:

| Layer | Root |
|---|---|
| RPI.Public (Scene, View, RenderPipeline, Pass) | `C:/O3DE/26.10/Gems/Atom/RPI/Code/Include/Atom/RPI.Public` |
| RPI.Reflect (pass/pipeline descriptors) | `C:/O3DE/26.10/Gems/Atom/RPI/Code/Include/Atom/RPI.Reflect` |
| RHI (frame graph, scopes, draw lists) | `C:/O3DE/26.10/Gems/Atom/RHI/Code/Include/Atom/RHI` |
| Data-driven passes / pipelines | `C:/O3DE/26.10/Gems/Atom/Feature/Common/Assets/Passes` |
| Feature processors | `C:/O3DE/26.10/Gems/Atom/Feature/Common/Code/Include/Atom/Feature` |

---

## 1. Architecture map: scene → views → pipeline → passes → feature processors → RHI draw

### 1.1 Scene = feature processors + render pipelines

`RPI.Public/Scene.h`:

- `Scene.h:59` `class Scene final : public SceneRequestBus::Handler`
- `Scene.h:91-101` `EnableFeatureProcessor()`; only one instance per type per scene;
  enable order is update order (`:93-94`).
- `Scene.h:198-201` `Simulate(jobPolicy, simulationTime)` runs all active feature
  processor `Simulate()`.
- `Scene.h:203-207` `PrepareRender(...)` collects DrawPackets from feature processors.
- `Scene.h:212-214` `UpdateSrgs()` after PassSystem `FramePrepare`, so passes can still
  edit view SRGs before submission.
- `Scene.h:158-166` `ConfigurePipelineState(DrawListTag, PipelineStateDescriptorForDraw&)`
  derives pipeline state (output layout, MSAA) from the passes that use a draw-list tag.
- `Scene.h:247-251` members: `m_featureProcessors`, `m_pipelines`.
- `Scene.h:285-286` `m_pipelineStatesLookup` maps `DrawListTag` → list of pipeline states.

So the Scene is the owner, not the renderer: it owns processors and pipelines and
ticks them. Rendering itself is delegated to `RenderPipeline` + `PassSystem` + RHI.

### 1.2 View = camera + per-view draw lists

`RPI.Public/View.h`:

- `View.h:40-47` "Represents a view into a scene, and is the primary interface for
  adding DrawPackets to the draw queues. It encapsulates the world<->view<->clip
  transforms and the per-view shader constants."
- `View.h:53-60` usage flags: `UsageCamera`, `UsageShadow`, `UsageReflectiveCubeMap`, `UsageXR`.
- `View.h:77-82` `AddDrawPacket(packet, depth)` and `(packet, worldPosition)`; thread safe.
- `View.h:92-93` `AddDrawItem(drawListTag, DrawItemProperties)`.
- `View.h:110-137` matrix setters/getters (`SetWorldToViewMatrix`, `SetCameraTransform`,
  `SetViewToClipMatrix`, `GetWorldToClipMatrix`, ...).
- `View.h:159-166` `FinalizeDrawLists*` and `GetDrawList(tag)`.
- `View.h:179` `SetPassesByDrawList(PassesByDrawList*)`; `View.h:181-182` `UpdateSrg()`.
- `View.h:242-244` per-view `DrawListContext` + `DrawListMask`.

`RPI.Public/ViewGroup.h:21-24` manages stereoscopic/non-stereoscopic views;
`ViewGroup.h:57-58` `CreateMainView`, `ViewGroup.h:69-70` `SetView`,
`ViewGroup.h:117-118` `GetView(ViewType)`.

### 1.3 RenderPipeline = views + pass tree + render settings

`RPI.Public/RenderPipeline.h`:

- `RenderPipeline.h:82-84` "describes how to render a scene. It has all the passes and
  views for rendering. A scene may have several pipelines. Each pipeline have its own
  render frequency."
- `RenderPipeline.h:51-67` `PipelineViews`: `m_viewTag`, `m_type` (Persistent/Transient,
  `:44-49`), `m_passesByDrawList`, `m_views`, combined `m_drawListMask` (`:65-66`).
- `RenderPipeline.h:94-112` creation from `RenderPipelineDescriptor` or asset, or for a
  window/image.
- `RenderPipeline.h:122-129` `SetPersistentView` / `AddTransientView`;
  `:156-163` `GetViews`, `GetDrawListMask`.
- `RenderPipeline.h:283-287` `CollectDrawListMaskForViews` + `BuildPipelineViews`
  ("Build pipeline views from the pipeline pass tree. It's usually called when pass
  tree changed.").
- `RenderPipeline.h:329` owns `PassTree m_passTree`.
- `RenderPipeline.h:332` pipeline-global attachment connections.
- `RenderPipeline.h:359` `m_activeRenderSettings`; `:361-368` draw filter tags/mask;
  `:371` descriptor; `:373` AA method; `:383` subpass merging.
- `RenderPipeline.h:218-226` `RenderMode`: `RenderEveryTick`, `RenderOnce`, `NoRender`.
- `RenderPipeline.h:201-214` `AddToRenderTickOnce`, `AddToRenderTick`, `RemoveFromRenderTick`.

### 1.4 Pass tree = hierarchical passes

`RPI.Public/Pass/Pass.h`:

- `Pass.h:85-99` class doc: passes form a tree through `ParentPass`; the root is owned
  by `PassSystem`; derived classes override `*Internal` virtuals; these are called
  recursively in **preorder traversal**; only `FrameBegin`/`FrameEnd` are guaranteed per
  frame, the rest are scheduled (`QueueForBuildAndInitialization`, `QueueForRemoval`,
  `QueueForInitialization`).
- `Pass.h:100-101` `class Pass : public AZStd::intrusive_base`.
- `Pass.h:130-164` name/path/tree depth/child index/enabled.
- `Pass.h:195-202` queue functions.
- `Pass.h:208-211` `DeclareAttachmentsToFrameGraph(...)`.
- `Pass.h:232-245` view/draw-list interface: `GetPipelineViewTags`,
  `GetViewDrawListInfo`, `GetDrawListTag`, `SortDrawList`, `GetPipelineViewTag`.
- `Pass.h:384-424` paired behaviour functions: `Reset`, `Build`, `Initialize`,
  `OnInitializationFinished`, `OnBuildFinished`, `FrameBegin`, `FrameEnd`.
- `Pass.h:450-465` attachment bindings and explicit `m_executeBeforePasses` /
  `m_executeAfterPasses`; the comment at `:457-459` is central: "most pass ordering is
  determined by attachments. This is only to be used for dependencies between passes
  that don't have any attachments/connections in common."

`Pass/ParentPass.h:25-27` "A parent pass doesn't do any rendering itself, but instead
contains child passes that it delegates functionality to... This creates a pass tree
hierarchy that defines the order in which passes and their logic are executed."
`ParentPass.h:113` `m_children`.

`Pass/PassTree.h:29-33` "Helper class used by the PassSystem and RenderPipeline to
contain and update passes... queues for pass building, initialization and removal...
so logic modifying or removing passes isn't triggered while the passes are rendering,
but instead at the start of the frame when it is safe to do so." Members `:58-70`.

### 1.5 Feature processors = per-feature simulation + render preparation

`RPI.Public/FeatureProcessor.h`:

- `:36-45` "FeatureProcceors will record simulation state from the simulation job graph
  into a buffer that is isolated from the asynchronous rendering graph. Simulate() is
  called from the simulation graph... Render() is called from the render graph,
  converting state data to GPU/rendering state and submitting to the pipeline
  coordinator."
- `:88` `Activate`, `:91` `Deactivate`.
- `:96` deprecated `ApplyRenderPipelineChange`, `:98-101` `AddRenderPasses(RenderPipeline*)`
  ("before it's finalized", requires `m_allowModification`).
- `:103-110` `PrepareViews(...)`: persistent (must render) vs transient (support) views.
- `:112-118` `Simulate(const SimulatePacket&)`.
- `:120-125` `Render(const RenderPacket&)` → "enqueue draw packets to relevant draw lists".
- `:127-130` `OnEndCulling`, `:132-134` `OnRenderEnd`.

PostFX-specific processor interface:
`Feature/PostProcess/PostProcessFeatureProcessorInterface.h:19-41`:
settings per entity (`GetSettingsInterface`, `GetOrCreateSettingsInterface`), change
notification (`:34-35`), and view aliasing (`:37-41`).

### 1.6 Passes → RHI scopes → command lists → draws

A rendering pass **is** an RHI scope producer:

- `Pass/RenderPass.h:36-41` `class RenderPass : public Pass, public RHI::ScopeProducer`.
- `RenderPass.h:84` `SetupFrameGraphDependencies(FrameGraphInterface)`;
  `:86` `BuildCommandList` is `final`; derived passes override
  `BuildCommandListInternal` (`:88`).
- `RenderPass.h:95-96` `BindPassSrg(context, shaderResourceGroup)`;
  `:112-113` `SetSrgsForDraw` / `SetSrgsForDispatch`.
- `RHI/ScopeProducer.h:59-118`: the three user overrides are
  `SetupFrameGraphDependencies` (`:99`), `CompileResources` (`:104`), and
  `BuildCommandList` (`:109`). Doc at `:17-24` states the contract.
- `Pass/RasterPass.h:23-24` "A RasterPass is a leaf pass ... used for rasterization and
  it is required to have a valid m_drawListTag at runtime."
  `RasterPass.h:59-61` frame-graph + command-list overrides; `:63-64` `UpdateDrawList`;
  `:67` `SubmitDrawItems`; `:73` draw list tag; `:77` pipeline state index;
  `:80` `DrawListView`.

The RHI frame graph:

- `RHI/FrameGraph.h:33-66` "The frame graph is a graph of scopes, where edges are
  derived from attachment usage... sparse 2D grid", with a worked lifetime example.
- `FrameGraph.h:88-158` build API: `Begin`, `BeginScope`, `UseAttachment`,
  `UseColorAttachments`, `UseDepthStencilAttachment`, `UseShaderAttachment`,
  `ExecuteAfter`, `ExecuteBefore`, `EndScope`, `End`.
- `FrameGraph.h:131-132` explicit `ExecuteAfter(ScopeId)` / `ExecuteBefore(ScopeId)`.
- `FrameGraph.h:176` `GetScopes()` ("topologically sorted"), `:179-182` consumers/producers.
- `FrameGraph.h:227-229` `TopologicalSort()`, `InsertEdge(producer, consumer)`.
- `RHI/FrameScheduler.h:62-83` overview: "The graph is constructed from ScopeProducers...
  Because the graph is known up front, hazard tracking, memory aliasing, and
  cross-queue synchronization become much simpler problems. The frame becomes fully
  deterministic."
- `FrameScheduler.h:145-166` frame API: `BeginFrame`, `Compile`, `Execute`, `EndFrame`.
- `FrameScheduler.h:114-120` the root Graphics scope and why it exists.
- `FrameGraphExecuteContext.h:18-22` one context = one scope + one command list (a scope
  may map to N command lists); `:50-51` `GetCommandList()`.

Full chain:

```
Scene
 ├─ FeatureProcessors [Simulate → Render: enqueue DrawPackets/DrawItems into Views]
 ├─ RenderPipelines   [PipelineViews: ViewTag → View(s) + PassesByDrawList + DrawListMask]
 │   └─ PassTree (root ParentPass)
 │       ├─ ParentPass (no draw, recursion/ordering)
 │       └─ RenderPass/RasterPass (is-a RHI::ScopeProducer)
 │            └─ FrameGraph scope
 │                 ├─ SetupFrameGraphDependencies: declare attachment uses
 │                 ├─ CompileResources: bind SRGs from attachment views
 │                 └─ BuildCommandList: record draws from View draw lists
 └─ RHI FrameScheduler: BeginFrame → ImportScopeProducer → Compile
    (topological sort) → Execute (command lists) → EndFrame
```

---

## 2. Pass scheduling / ordering model

### 2.1 Two state machines

Per-pass (`Pass/PassDefines.h`):

- `PassDefines.h:26-50` documented progression:
  `Uninitialized → Queued → Resetting → Reset → Building → Built → Initializing →
  Initialized → Idle → Rendering → Idle`, plus `Orphaned` from any state.
- `PassDefines.h:51-103` `PassState` enum.
- `PassDefines.h:105-121` `PassQueueState`: `QueuedForRemoval` (highest priority),
  `QueuedForBuildAndInitialization`, `QueuedForInitialization` (lowest).

Per-pass-system (`Pass/PassSystemInterface.h:41-53`):

```
Uninitialized → InitializingPassSystem → Idle
Idle → RemovingPasses → Idle
Idle → BuildingPasses → Idle
Idle → InitializingPasses → Idle
Idle → ValidatingPasses → Idle
Idle → Rendering → FrameEnd → Idle
```

### 2.2 Per-frame order of operations

1. `PassSystem::FrameUpdate(FrameGraphBuilder&)` (`PassSystem.h:63-64`) is the system
   "OnTick". It processes queued pass changes (`PassSystem.h:70`,
   `PassTree.h:50-55`) before anything renders.
2. `RenderPipeline::OnStartFrame` (`RenderPipeline.h:301-302`) +
   `PassSystemFrameBegin` (`:289-290`). `ProcessQueuedPassChanges` (`:175-176`),
   `UpdatePasses` (`:181-182`).
3. Passes recursively execute `FrameBegin` in preorder (`Pass.h:90-94`,
   `ParentPass.h:127` `FrameBeginInternal`). Each pass declares its attachments to the
   frame graph.
4. RHI compiles the graph: topological sort over attachment-derived edges plus explicit
   `ExecuteAfter/ExecuteBefore` (`FrameGraph.h:227-229`, `RenderPass.h:90-93`).
5. RHI executes scopes as command lists (`FrameScheduler.h:161-166`).
6. `PassSystem::FrameEnd` (`PassSystem.h:66-67`) → `RenderPipeline::OnFrameEnd`
   (`RenderPipeline.h:304-305`) → `FrameEnd` on passes (`Pass.h:421-424`).

Passes can be disabled at runtime: `Pass.h:161-164`; when a pass is disabled, fallback
connections keep downstream inputs valid (`RPI.Reflect/Pass/PassAttachmentReflect.h:163-175`).

### 2.3 What determines order

Ordering is primarily **data flow**, not an ordered list:

- Attachment connections create producer→consumer edges in the frame graph
  (`Pass.h:457-465`; `FrameGraph.h:33-38`).
- Explicit order is only used where no attachment connects two passes
  (`PassRequest::m_executeAfterPasses` / `m_executeBeforePasses`,
  `RPI.Reflect/Pass/PassRequest.h:48-52`; `FrameGraph.h:131-132`).
- Children live in an ordered vector (`ParentPass.h:113`, appended by `AddChild`
  `:68`), so child order is a stable baseline for passes with no dependencies.
- Draw-list routing is separate from execution order: a pass advertises draw-list tags
  per pipeline view (`Pass.h:232-245`), the view keeps `PassesByDrawList`
  (`View.h:179`), and `RasterPass::UpdateDrawList` pulls the matching list
  (`RasterPass.h:63-64`).
- Multi-queue: scopes request a hardware queue (`Scope.h:87-91`, `:226-227`;
  `FrameGraph.h:136` `SetHardwareQueueClass`), and cross-queue producer/consumer links
  are maintained per queue (`Scope.h:98-108`, `:238-241`).
- Pipeline-level frequency: `RenderPipeline::RenderMode` (`RenderPipeline.h:218-226`)
  and `AddToRenderTickOnce` (`:201-206`) allow pipelines to run once or every tick.

### 2.4 Subpass merging (a separate ordering layer)

`ParentPass.h:136-149` can merge children as subpasses when the pass data flag
`m_mergeChildrenAsSubpasses` is set (`RPI.Reflect/Pass/PassData.h:60-66`). This requires
all children to be `RenderPass` and `CanBecomeSubpass()` (`ParentPass.h:144-145`,
`RenderPass.h:74-79`). It is a GPU render-pass optimization (TBDR/mobile), not the
general scheduling model.

---

## 3. How a frame is described declaratively

There are four nested descriptor layers, all data:

### 3.1 Render pipeline descriptor (`.RenderPipeline.azasset`)

`RPI.Reflect/System/RenderPipelineDescriptor.h:32-69`:

- `:40-41` `m_rootPassTemplate` — root pass template name.
- `:43-46` `m_mainViewTagName` (default `"MainCamera"`).
- `:48-50` `m_name`; `:52-53` `m_materialPipelineTag`.
- `:55-56` `m_renderSettings` (`PipelineRenderSettings`).
- `:58-59` `m_executeOnce`; `:61-62` `m_allowModification`; `:64-65` `m_allowSubpassMerging`.
- `:67-68` `m_defaultAAMethod` (MSAA/TAA/SMAA, `:23-29`).
- `:38` asset extension `"RenderPipeline.azasset"`.

Example `Feature/Common/Assets/Passes/MainRenderPipeline.azasset`:
`Name: MainPipeline`, `MainViewTag: MainCamera`, `RootPassTemplate: MainPipeline`,
`MaterialPipelineTag: MainPipeline`, `AllowModification: true`, `samples: 2`,
`DefaultAAMethod: MSAA`.

### 3.2 Pass asset (`.pass`)

`RPI.Reflect/Pass/PassAsset.h:29-30` "An asset that describes the root of a pass by
having a PassTemplate. By adding PassRequests to the template you can describe an
entire tree of passes." Extension `"pass"` at `:44`.

`RPI.Reflect/Pass/PassTemplate.h:25-26` + members `:65-96`:

- `m_name` (`:65`), `m_passClass` (`:68`).
- `m_slots` (`:71`): inputs/outputs/input-outputs.
- `m_connections` (`:77`): mostly outputs pointing at owned attachments.
- `m_fallbackConnections` (`:81`).
- `m_imageAttachments` (`:84`), `m_bufferAttachments` (`:87`).
- `m_passRequests` (`:90`): child passes.
- `m_passData` (`:93`), `m_defaultShaderAttachmentStage` (`:96`).

### 3.3 Pass request = instantiate template + override

`RPI.Reflect/Pass/PassRequest.h:43-74`:

- `m_passName` (`:43`), `m_templateName` (`:46`).
- `m_executeAfterPasses` / `m_executeBeforePasses` (`:49`, `:52`).
- `m_connections` (`:58`).
- `m_imageAttachmentOverrides` / `m_bufferAttachmentOverrides` (`:63`, `:68`).
- `m_passData` (`:71`), `m_passEnabled` (`:74`).

### 3.4 Attachments, slots, connections

`RPI.Reflect/Pass/PassAttachmentReflect.h`:

- `PassSlotType` (`:39-45`) maps directly onto RHI access:
  `Input = Read`, `Output = Write`, `InputOutput = ReadWrite`.
- `PassSlot` (`:65-122`): `m_name`, `m_shaderInputName` with `AutoBind`/`NoBind`
  keywords (`:79-83`), optional `m_shaderImageDimensionsName` (`:85-90`),
  `m_slotType` (`:97`), `m_scopeAttachmentUsage` (`:100`),
  `m_scopeAttachmentStage` (`:103`), view descriptors (`:109-115`),
  `m_loadStoreAction` (`:118`), format fallbacks (`:121`).
- `PassAttachmentRef` (`:133-143`): `m_pass` + `m_attachment`; special pass names
  `This`, `Parent`, `Pipeline` (`:129-132`).
- `PassConnection` (`:148-158`): `m_localSlot` → `m_attachmentRef`.
- `PassFallbackConnection` (`:165-175`): input slot provides output attachment when a
  pass is disabled.
- Attachment descriptors (`:182-281`): size source + multipliers (`:183-211`),
  format source, multisample source, array-size source, lifetime
  (transient/imported), optional asset reference (`:216-243`), image/buffer variants.

`PassDescriptor` (`RPI.Reflect/Pass/PassDescriptor.h:28-60`) is the constructor input:
pass name + optional template + optional request (+ pass data). `PassData`
(`PassData.h:42-70`) adds `m_pipelineGlobalConnections`, `m_pipelineViewTag`,
`m_deviceIndex`, subpass flags.

### 3.5 Runtime assembly

- `PassLibrary` keeps templates by name and tracks every instantiated pass:
  `PassLibrary.h:29-39` (role list), `:47-62` `TemplateEntry`, `:71-99` add/retrieve/load.
  Templates can come from assets or C++ (`:110-118`).
- `PassFactory` creates passes from class name, template, template name, or request:
  `PassFactory.h:35-72`.
- `PassSystem::InitPassTemplates` (`PassSystem.h:56-58`) loads the mapping asset;
  `Feature/Common/Assets/Passes/PassTemplates.azasset` is an `AssetAliasesSourceData`
  mapping 162 template names to `.pass` paths (first entry lines 7-10).
- Hot reload: `PassLibrary.h:118-124` `LoadPassAsset(..., hotReloading)` +
  `OnAssetReloaded`; `Pass.h:195-202` queue for rebuild.

### 3.6 Worked example

`Feature/Common/Assets/Passes/MainPipeline.pass`:

- Root template `MainPipeline`, `PassClass: ParentPass`, one `PipelineOutput`
  InputOutput slot, `PipelineGlobalConnections` exposing it globally (lines 6-23).
- Children in `PassRequests`: `MorphTargetPass` → `SkinningPass` (connected to
  MorphTarget output, lines 29-41) → `RayTracingAccelerationStructurePass` →
  `DepthPrePass` → `MotionVectorPass` → `LightCullingPass` → `Shadows` →
  `OpaquePass` → `TransparentPass` → `DeferredFogPass` → `PostProcessPass` →
  `CopyToSwapChain` (names at `:335`, `:449`).
- Each connection is `AttachmentRef {Pass, Attachment}`; no explicit order list.
  The graph is the order.

`PostProcessParent.pass` shows the same mechanism for post effects, chained by
attachment references:

`DepthOfFieldPass` (`:139-158`) → `MotionBlurPass` (`:159-179`) → `BloomPass`
(`:180-193`) → `LightAdaptation` (`:194-213`) → `ContrastAdaptiveSharpeningPass`
(`:214-227`, disabled) → `ChromaticAberrationPass` (`:228-240`) →
`PaniniProjectionPass` (`:241-253`) → `FilmGrainPass` (`:254-266`) →
`WhiteBalancePass` (`:267-279`) → `VignettePass` (`:280-292`).

Note the pattern: `Enabled` is a data field (`:69`, `:91`, `:141`, `:162`, `:183`,
`:217`), and each pass reads the previous pass's attachment. Reordering is editing
JSON, not code.

---

## 4. Mapping to our postfx chain (`src/render/postfx.cpp`)

### 4.1 Concept map

| Atom concept | Our equivalent | Anchor(s) |
|---|---|---|
| `Scene` | Game frame + `Scene.camera`/camera raster + global `config` | `postfx.cpp:964` `CaptureScreenSize`, `:5324`, `:8398` |
| `View` | Main camera raster (`RwCameraGetRaster(Scene.camera)`); no View object, no per-view draw lists | `postfx.cpp:8390`, `:8426-8429` |
| `ViewGroup` | None (single main view; stereo handled by game rasters) | — |
| `RenderPipeline` | Fixed imperative chain inside `CPostEffects::ColourFilter_switch` + `DrawFinalEffects` | `postfx.cpp:5271-5758`, `:5774-5921` |
| `PassTree` / `ParentPass` | Nested `if`-gated function calls; no tree object, no names, no path | `postfx.cpp:5331-5735`, `:5787-5920` |
| `RenderPass`/`RasterPass` | Fullscreen-quad dispatch with manual `SetRenderTarget`, `SetTexture`, `SetPixelShaderConstant`, `RwIm2DRenderIndexedPrimitive` | `postfx.cpp:8491-8583` (PipeChain passes 1–3) |
| `PassAttachment` | Global/static `IDirect3DTexture9*` + `IDirect3DSurface9*` and `RwRaster*` | `g_normalBufferTex` `:6023`, `g_ssaoDepthTex` `:5923`, ping-pong `:8382-8384`, classify `:8219` |
| `PassRequest` overrides / `Enabled` | `config->*Enable` flags checked inside each draw function | e.g. `DrawDOF` `:4868-4873`, `DrawPipeChain` `:8365-8380` |
| `PassTree` build/init/remove queues | No queue: RTs are lazily created/recreated mid-frame | `GetPipeChainTexture` `:7895-7933`, `GetPipeChainClassifySurf` `:8219-8266`, `SMAATryInitRasters` `:8667` |
| Frame-graph hazard tracking | Manual: suspend depth hook, unbind INTZ before restoring DS, save/restore raw state | `postfx.cpp:8477`, `:8585-8591`, `:8459-8471`, `:8616-8626` |
| Attachment lifetime/aliasing | Hand-rolled ping-pong A/B + per-resource release functions | `:8382-8384`, `ReleaseDefaultPoolResources` `:6056`, `ReleaseFxScratchResources` `:4482`, `OnDeviceReset` `:6195` |
| FeatureProcessor | Per-feature init/draw function + config block | `DrawSSAO_Overhaul` `:6950`, `DrawBloom` `:4945`, `DrawDOF` `:4865`, `DrawPipeChain` `:8356` |
| FeatureProcessor `Render()` enqueueing draw packets | Geometry pipes call `PipeChain_ClassifyBegin/End` during scene rendering; postfx consumes the pack | `:8275` consumer-ready, `:8291-8336` begin, `:8338-8355` end |
| `DrawListTag` / `PassesByDrawList` | Classify producer/consumer handshake + `s_classifyBegins` counter | `:8197-8202`, `:8362-8363` |
| Pipeline view tag | None; pipeline identity is `config->pipeline` re-derived every frame | `:5288`, `:5304-5307` |
| RenderPipeline render frequency | Every frame, unconditionally (postfx runs for every camera frame) | `:5272` hook entry |
| Pipeline state from passes (`Scene::ConfigurePipelineState`) | Ad hoc per-pass state setup; no central derivation | `:8451-8457`, `:8493-8524` |

### 4.2 Our actual per-frame order (as executed)

`CPostEffects::ColourFilter_switch` (`postfx.cpp:5272`):

1. Arm device-reset hook `:5278` (`EnsureDeviceResetHook`, `:5185`).
2. Re-derive pipeline from pipes `:5288` (`derivePipelineFromPipes`).
3. Trusted screen-size capture `:5324` (`CaptureScreenSize`, `:964`).
4. Normal buffer `:5331-5334` (`DrawNormalBufferToTexture`, `:7988`).
5. Velocity buffer `:5338-5341`.
6. SSAO `:5344-5358` (`DrawSSAO_Overhaul`, `:6950`; quarter-res + temporal + bilateral).
7. Copy depth to history `:5362-5365`; copy normal to history `:5368-5371`.
8. PipeChain `:5373-5377` (`DrawPipeChain`, `:8356`).
9. Pre-tonemap FX group `:5531-5546`: SunShafts (`:4798`) → DOF (`:4865`) → Bloom
   (`:4945`), with `UpdateFrontBuffer` around the group.
10. Colour filter `:5623-5671`; PBR force to Modern `:5605-5607`; Modern branch
    `:5647-5652` (front-buffer copy then `ColourFilter_Modern`).
11. Lens group `:5686-5700`: ChromaticAberration (`:5029`) → FilmGrain (`:5064`).
12. IV grade `:5710-5713` (`DrawIVGrade`, `:4007`).
13. Motion blur `:5716-5719`.
14. Height fog `:5722-5724` (`DrawHeightFog`, `:9843`).
15. God rays `:5726-5729` (`DrawGodRays`, `:10091`).
16. Front-buffer sync `:5731`; SSS blur `:5734-5735`.

Then `CPostEffects::DrawFinalEffects` (`postfx.cpp:5774`):

1. SMAA `:5787-5799` (`DrawSMAA`, `:9007`).
2. FXAA3 `:5804-5809` (`DrawFXAA3`, `:5102`; suppressed if SMAA wins).
3. ImGui debug menu `:5811-5816`.
4. Optional YCbCr grade `:5819-5899`.
5. Debug overlay `:5905`; Forward+ cluster debug `:5910-5911`.
6. World state baseline restore `:5919-5920`.

Inside `DrawPipeChain` (`:8356`) the "pass list" is literal code:

- gates `:8365-8404`; front-buffer sync `:8411`; classify RT forced `:8420-8421`;
  fullscreen quad sized to camera `:8426`; constants `:8479-8481`.
- Pass 1 Mid-A → texB `:8491-8507`.
- Pass 2 Mid-B → texA (ping-pong) `:8509-8529`.
- Pass 3 Output → back buffer `:8531-8583`.
- Depth-hook suspend for the whole chain `:8477`; unbind INTZ before restore
  `:8585-8588`; restore `:8591`; SEH containment `:8473-8600`; classify buffer cleared
  for next frame `:8608-8614`; state cleanup `:8616-8626`.

### 4.3 What the mapping shows

- Our chain already has the same **semantic stages** as Atom's post-process parent
  (depth/normal prep, SSAO, DOF, bloom, colour grading/tonemap, motion blur, fog,
  AA, lens effects). The difference is representation: Atom encodes them as data
  (templates/requests/connections); we encode them as control flow.
- Our **dependency information exists but is implicit** in code order and comments
  (e.g. "SSAO must run before color filter to read original scene" `:5343`,
  "Copy current depth ... AFTER SSAO" `:5360-5361`, "Keep the depth hook suspended
  for the WHOLE chain" `:8475-8476`). A frame graph would make those explicit and
  checkable.
- Our **hazard handling is manual and carefully documented** (`:8585-8591`
  feedback-lock guard). This is exactly what Atom's scope-attachment read/write model
  (`PassSlotType` → `ScopeAttachmentAccess`, `PassAttachmentReflect.h:39-45`)
  formalizes.
- Our **resource lifecycle is scattered** across per-feature `Release*` functions and
  device-reset hooks (`:6056`, `:6195`, `:4482`, `:6555`, `:887`). Atom centralizes
  this in the frame graph attachment database and transient pool
  (`FrameGraph.h:33-38`, `:169-170`; `PassAttachment.h:70-103`).

---

## 5. What we could adopt in C++ without SM4

Everything below is **CPU-side orchestration** and does not require shader model 4,
render passes, subpasses, compute, or a new RHI. All of it can sit on top of D3D9 +
SM3.0.

### 5.1 High value, low risk

**A. Declarative postfx pass graph (PassTemplate/PassRequest analog).**
- Atom: `PassTemplate.h:65-96`, `PassRequest.h:43-74`, `PassAttachmentReflect.h:62-175`.
- Idea: describe each postfx effect as `{name, enabled, inputs[], outputs[],
  sizeSource, formatSource, shaderKey, constants}` in a small JSON/INI section
  (we already parse INI). Instantiate a `PostFxPass` from that data instead of
  hardcoded call order.
- Buys: reorder/enable effects per preset without recompiling; presets become data;
  the chain can be printed.
- SM4 dependency: none.

**B. Lightweight CPU frame graph with attachment-derived ordering.**
- Atom: `FrameGraph.h:33-38` (edges from attachment usage), `:227-229`
  (topological sort), `RenderPass.h:90-93` (explicit dependencies only when no
  attachment connects).
- Idea: each pass declares `reads[]`/`writes[]` of named textures. Build producer→
  consumer edges, topologically sort, and execute. Explicit
  `executeBefore/After` for the rare pairs with no shared attachment
  (our `UpdateFrontBuffer` ordering is such a case).
- Buys: removes hidden ordering assumptions; makes "SSAO before colour filter" a
  graph edge, not a comment; detects cycles.
- SM4 dependency: none.

**C. Model D3D9 hazards explicitly (RT vs sampler, depth vs INTZ).**
- Atom: `PassSlotType` ↔ `ScopeAttachmentAccess`
  (`PassAttachmentReflect.h:39-45`), scope attachments (`FrameGraph.h:96-130`).
- Idea: mark each attachment use `Read`, `Write`, `ReadWrite`. Before a pass, the
  executor auto-unbinds any texture still bound as a sampler if it is now a render
  target, and unbinds INTZ from sampler stages before depth-stencil re-bind.
- Buys: turns our manual `dev->SetTexture(2, NULL)` / `DepthHook_Restore`
  choreography (`postfx.cpp:8585-8591`, `:8477`) into a reusable rule; prevents
  feedback-lock regressions.
- SM4 dependency: none (D3D9 has the same hazard rules implicitly).

**D. Transient render-target pool keyed by (w, h, format, usage).**
- Atom: `PassAttachment` descriptors with size/format/multisample sources
  (`PassAttachmentReflect.h:182-243`), attachment database
  (`FrameGraph.h:169-170`), transient pool (`FrameScheduler.h:180-181`).
- Idea: one `D3d9RtPool` owns `IDirect3DTexture9/Surface` pairs; passes request by
  descriptor; resources return to the pool at frame end. Hook device reset to flush
  it (we already have the reset hook `postfx.cpp:5185`, `:6195`).
- Buys: removes the many bespoke `Ensure*`/`Release*` pairs
  (`:4488`, `:4502`, `:6056`, `:6555`, `:887`), avoids mid-frame recreate churn
  (`:7895-7933`), reduces VRAM and leaks. Note: D3D9 cannot alias memory across
  textures, so this is pooling/reuse, not Atom's aliased heap.
- SM4 dependency: none.

**E. Deferred build/initialize/remove at frame start (pass state machine).**
- Atom: `PassDefines.h:26-50`, `PassTree.h:29-33` and `:50-70`,
  `PassSystemInterface.h:41-53`.
- Idea: passes may request rebuild/reinit during the frame, but the actual RT
  create/release happens at the next frame boundary. Mirror the existing
  `PassQueueState` priority rules.
- Buys: no RT creation mid-frame; device-reset and resize handling become
  deterministic; easier to reason about with SEH-guarded draws.
- SM4 dependency: none.

**F. Attachment size/format/multisample inheritance.**
- Atom: `PassAttachmentReflect.h:199-243`.
- Idea: declare e.g. "SSAO quarter-res of camera", "bloom mip chain half of input",
  "SMAA edge RT same format as back buffer". Derive once per resize instead of
  recomputing from `camRas` in each pass.
- Buys: removes repeated size math and the "trusted screen size" special cases
  (`postfx.cpp:964`, `:5324`, `:8398`, `:861` `SmaaGetTrustedScreenSize`).
- SM4 dependency: none.

**G. Fallback connections for disabled passes.**
- Atom: `PassAttachmentReflect.h:163-175`; `Pass.h` disable semantics `:161-164`.
- Idea: when a pass is disabled, wire its output slot to a declared fallback input
  (e.g. previous frame or a clear color) instead of leaving a stale texture.
- Buys: generalizes our ad-hoc dummy (`GetPipeChainNoPackTex`,
  `postfx.cpp:7942-7962`) and prevents stale-frame reads.
- SM4 dependency: none.

### 5.2 Medium value

**H. View objects (even without multiple render pipelines).**
- Atom: `View.h:40-60`, `:110-137`, `:159-166`; `ViewGroup.h:21-24`.
- Idea: a `PostFxView` holding camera/world/clip matrices, viewport, draw-list mask,
  and a per-view SRG-like constant block. Support transient views for reflection/
  shadow cameras later.
- Buys: decouples passes from `Scene.camera` globals; makes passes testable with a
  synthetic view. Our code already caches screen size per frame, a minimal version of
  this.
- SM4 dependency: none.

**I. Draw-list tags + per-pass sorting.**
- Atom: `Pass.h:232-245`, `:559` (`DrawListSortType::KeyThenDepth`), `View.h:92-93`,
  `RasterPass.h:63-67`.
- Idea: tag postfx draws by list (`opaque`, `transparent`, `postfx`, `overlay`) and
  sort once. This matters more if we unify geometry and postfx draw submission.
- Buys: consistent sort keys; the PipeChain classify pack becomes one list among
  others instead of a special handshake.
- SM4 dependency: none.

**J. Hot-reload of the pass graph.**
- Atom: `PassLibrary.h:118-124`, `Pass.h:195-202`.
- Idea: reuse our INI reload hotkey (`postfx.cpp:5394-5403`) to rebuild the postfx
  graph without restarting the game.
- SM4 dependency: none.

**K. Pass query/debug API.**
- Atom: `PassSystemInterface.h:205-213` (`ForEachPass`, `FindFirstPass` with
  `PassFilter`), `PassSystem.h:73-75` `DebugPrintPassHierarchy`.
- Idea: `PostFxGraph::Find("Bloom")`, dump the chain with enabled state, inputs, and
  last-run timing. Good with the existing `PERF_SCOPE`/`postfxReportSummary`
  (`:1049`, `:5703-5704`).
- SM4 dependency: none.

### 5.3 What is NOT applicable

| Atom feature | Anchor | Why not |
|---|---|---|
| Subpass merging / subpass inputs | `PassData.h:60-66`, `ParentPass.h:136-149`, `RenderPass.h:74-79`, `FrameGraph.h:117-119`, `:145-152` | D3D9 has no render-pass/subpass model; input attachments are SM4+ (and mostly a TBDR/mobile optimization). |
| Compute passes (e.g. `GtaoCompute.pass`) | `Feature/Common/Assets/Passes/GtaoCompute.pass` | SM3.0 has no compute shaders; our SSAO is pixel-shader based (`postfx.cpp:6950`). |
| Async compute / multi-queue scheduling | `Scope.h:87-108`, `:238-241`; `FrameScheduler.h:114-120` | D3D9 exposes only one immediate device/queue; no compute/copy queues. |
| Shader Resource Groups (SRG) binding model | `View.h:181-182`, `RenderPass.h:95-96`, `:112-113` | D3D9 has no descriptor tables/SRG; we can only borrow the slot→sampler-stage mapping idea (`PassAttachmentReflect.h:79-83`). |
| Multi-device / multi-GPU scopes | `Scope.h:61-68`, `:235-236` | Single D3D9 device. |
| Transient attachment memory aliasing | `FrameGraph.h:169-170`, `PassAttachment.h:74` | D3D9 surfaces cannot be aliased across resources; pooling is the realistic subset. |
| XR/multi-view pipeline | `ViewGroup.h:126-130`, `RenderPipeline.h:135-137` | Out of scope for GTA SA; no stereo view abstraction in our code. |
| Parallel command-list recording | `FrameGraphExecuteContext.h:18-22` | D3D9 immediate context; command lists are not free-threaded. |

---

## 6. Suggested adoption order (for a future lane)

1. **F** attachment descriptors (size/format inheritance) + **D** RT pool. These two
   remove the most duplicated code and the most failure modes (resize/reset) with no
   behavioral change to the rendered image.
2. **E** deferred build/init/remove queues, because it makes (1) safe under
   device reset and resize.
3. **A** declarative pass list, then **B** auto-ordering. Start by describing the
   existing `ColourFilter_switch` order as data and asserting that the generated order
   is identical (golden-order test), before enabling reordering.
4. **C** hazard rules and **G** fallback connections, driven by the graph.
5. **H**, **I**, **J**, **K** as quality-of-life once the graph exists.

The invariant to preserve: the SM3.0 shaders and the D3D9 draw calls stay exactly as
they are; only the CPU-side description, ordering, and resource lifetime change.

---

## 7. Anchor index

Atom headers:
- `RPI.Public/Scene.h`: 59, 91-101, 158-166, 198-214, 247-251, 285-286
- `RPI.Public/View.h`: 40-60, 77-93, 110-137, 159-166, 179-182, 242-244
- `RPI.Public/ViewGroup.h`: 21-24, 57-70, 117-118, 126-130
- `RPI.Public/RenderPipeline.h`: 44-67, 82-84, 94-112, 122-129, 156-163, 175-182,
  201-226, 283-293, 301-305, 329-383
- `RPI.Public/FeatureProcessor.h`: 36-45, 88-134
- `RPI.Public/RPISystemInterface.h`: 77-92, 100-101
- `RPI.Public/Pass/Pass.h`: 85-99, 130-164, 195-211, 232-245, 384-424, 450-465, 559
- `RPI.Public/Pass/ParentPass.h`: 25-27, 113, 136-149
- `RPI.Public/Pass/RenderPass.h`: 36-41, 74-96, 112-113
- `RPI.Public/Pass/RasterPass.h`: 23-24, 59-80
- `RPI.Public/Pass/PassTree.h`: 29-33, 50-70
- `RPI.Public/Pass/PassSystem.h`: 56-75, 121-134
- `RPI.Public/Pass/PassSystemInterface.h`: 41-53, 98-107, 205-213
- `RPI.Public/Pass/PassLibrary.h`: 29-39, 47-62, 71-99, 110-124
- `RPI.Public/Pass/PassFactory.h`: 35-72
- `RPI.Public/Pass/PassAttachment.h`: 27-129, 131-216, 218-250
- `RPI.Public/Pass/PassDefines.h`: 26-121
- `RPI.Reflect/System/RenderPipelineDescriptor.h`: 23-69
- `RPI.Reflect/Pass/PassAsset.h`: 29-44
- `RPI.Reflect/Pass/PassTemplate.h`: 25-96
- `RPI.Reflect/Pass/PassRequest.h`: 43-74
- `RPI.Reflect/Pass/PassData.h`: 23-70
- `RPI.Reflect/Pass/PassDescriptor.h`: 28-60
- `RPI.Reflect/Pass/PassAttachmentReflect.h`: 39-45, 62-122, 127-175, 182-281
- `RHI/FrameGraph.h`: 33-66, 88-182, 227-229
- `RHI/FrameScheduler.h`: 62-83, 114-120, 145-166, 180-181
- `RHI/Scope.h`: 34-38, 87-108, 226-241
- `RHI/ScopeProducer.h`: 17-24, 59-118
- `RHI/FrameGraphBuilder.h`: 23-29
- `RHI/FrameGraphExecuteContext.h`: 18-22, 50-51

Atom data assets:
- `Feature/Common/Assets/Passes/MainRenderPipeline.azasset` (pipeline descriptor)
- `Feature/Common/Assets/Passes/PassTemplates.azasset` (template name → `.pass`)
- `Feature/Common/Assets/Passes/MainPipeline.pass` (root pass tree)
- `Feature/Common/Assets/Passes/CameraPipeline.pass` (camera pass chain)
- `Feature/Common/Assets/Passes/PostProcessParent.pass` (postfx pass chain)

Our code:
- `src/render/postfx.cpp`: 861, 964, 1049, 1461-1509, 4007, 4482, 4798, 4865,
  4945, 5029, 5064, 5102, 5185, 5271-5758, 5774-5921, 5923, 6023, 6056, 6195,
  6555, 6950, 7895-7933, 7942-7962, 7988, 8197-8202, 8219-8266, 8275, 8291-8355,
  8356-8639, 8667, 887, 9007, 9843, 10091
