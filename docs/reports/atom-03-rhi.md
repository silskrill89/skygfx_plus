# Atom RHI (AT3) — Interface Map, Lifetime Model, and D3D9 Mapping

Read-only survey of the Atom RHI shipped with the oDerby dependency stack.
No code edits were made outside this report.

## 0. Source root and inventory

The `Atom-443702a9` directory under the oDerby build tree is only a CMake build
artifact directory. The real source root is the installed engine:

- **Atom RHI root:** `C:/O3DE/26.10/Gems/Atom/RHI`
- **Public/interface headers:** `Code/Include/Atom/RHI/*.h`
- **Reflect descriptors/enums:** `Code/Include/Atom/RHI.Reflect/*.h`
- **Other modules in the gem:** `RHI.Edit`, `RHI.Profiler`
- **Backends:** `DX12/`, `Metal/`, `Null/`, `Vulkan/`

Backends actually present:

| Backend | Directory | Public headers in this install | Notes |
|---|---|---|---|
| DX12 | `DX12/` | `RHI.Interface/DX12/RHIDX12Interface.h`, `RHI.Reflect/DX12/*` | Windows (and Android/Emscripten/iOS platform folders) |
| Vulkan | `Vulkan/` | `RHI.Interface/Vulkan`, `RHI.Loader/Glad`, `RHI.Reflect/Vulkan/*` | Desktop/mobile |
| Metal | `Metal/` | none (only CMake/platform permutations) | Apple platforms |
| Null | `Null/` | `RHI.Reflect/Null/*` | Headless/test stub |

**There is no D3D9 or D3D11 backend anywhere in the tree.** D3D12 is the only
Direct3D backend.

> Caveat: installed O3DE ships headers and CMake only. Backend `.cpp`
> implementations are not present under `C:/O3DE/26.10/Gems/Atom/RHI` (verified:
> no `Device.cpp` or any backend source). Statements about behavior below come
> from the public interfaces and their doc comments, not from backend code.

## 1. Interface map

### 1.1 Object model

`Object` is the intrusive-refcounted base (`Ptr<T>`). Two layers build on it:

- `DeviceObject` — an object owned by exactly one `Device`.
- `MultiDeviceObject` — a wrapper holding one device-specific object per device
  index. `AZ_RHI_MULTI_DEVICE_OBJECT_GETTER(Class)` generates
  `GetDevice<Class>(deviceIndex)`.

`Device` itself derives from `Object` (`Code/Include/Atom/RHI/Device.h:42`).
`PipelineState`, `ResourcePool` and `TransientAttachmentPool` are multi-device
wrappers; `DevicePipelineState`, `DeviceResourcePool`,
`DeviceTransientAttachmentPool` are their per-device halves.

### 1.2 Device / system

`Device` (`Device.h`):

- `Init(deviceIndex, PhysicalDevice&)`, `BeginFrame()`, `EndFrame()`,
  `WaitForIdle()`.
- Owns `ResourcePoolDatabase m_resourcePoolDatabase` and a
  `DeviceDescriptor m_descriptor` (frame count, platform limits).
- Exposes `DeviceFeatures`, `DeviceLimits`, `FormatCapabilities`,
  `GetNearestSupportedFormat`.
- Backend hooks: `InitInternal`, `ShutdownInternal`, `BeginFrameInternal`,
  `EndFrameInternal`, `WaitForIdleInternal`, `FillFormatsCapabilitiesInternal`,
  `InitInternalBindlessSrg`, etc.

`RHISystem` (`RHISystem.h`) creates one or more devices (`InitDevices`,
`Init`) and invokes the frame graph callback. `Factory`/`FactoryManagerBus`
(`Factory.h`) is how a backend registers itself (`Register`/`Unregister`,
`APIType`).

`PhysicalDevice` + `PhysicalDeviceDescriptor` abstract the adapter. In DX12 the
API name string is `"dx12"` (`DX12/Code/Include/Platform/Windows/.../Base_Windows.h`).

### 1.3 Command recording

`CommandList` (`CommandList.h:33`) is a pure-virtual recorder:

- `SetViewports` / `SetScissors`
- `SetShaderResourceGroupForDraw` / `...ForDispatch`
- `Submit(DeviceCopyItem)`, `Submit(DeviceDrawItem)`,
  `Submit(DeviceDispatchItem)`, `Submit(DeviceDispatchRaysItem)`
- `BeginPredication` / `EndPredication`
- Ray-tracing builds: `BuildBottomLevelAccelerationStructure`,
  `BuildTopLevelAccelerationStructure`, compaction queries, cluster BLAS
- `SetFragmentShadingRate`
- `SubmitRange` validation (`ValidateSubmitIndex`, `ValidateTotalSubmits`)

A command list is obtained per execute context; it is not a long-lived user
object.

### 1.4 Pipeline state

- `PipelineState` (`PipelineState.h:26`) — multi-device wrapper; `Init(deviceMask,
  descriptor, pipelineLibrary)`, `PreInitialize`, `GetType`.
- `DevicePipelineState` (`DevicePipelineState.h`) — opaque backend PSO:
  compiled shader byte code, compiled pipeline layout, fixed-function
  output-merger state (blend/raster/depth-stencil), and input-assembly stream
  buffers for graphics. `InitInternal` overloads for draw/dispatch/ray tracing.
- `PipelineLibrary` / `DevicePipelineLibrary` — optional cache of serialized
  platform pipeline data, mergeable and serializable.
- `PipelineStateCache` (`PipelineStateCache.h`) — three-phase cache:
  1. global read-only (warm fast path, zero locks),
  2. thread-local,
  3. global locked pending cache for de-duplicated compilation.

  This lets multiple threads compile permutations without serializing.

### 1.5 Resource pools

`ResourcePool` (`ResourcePool.h:27`) / `DeviceResourcePool`:

- Registry of live resources: `AZStd::unordered_set<Resource*> m_registry`
  guarded by `shared_mutex m_registryMutex`.
- `ForEach<ResourceType>` iterates under a shared lock; resource init/shutdown
  serializes.
- `InitResource(resource, platformMethod)` registers a resource after backend
  init.

Concrete pools: `BufferPool`, `ImagePool`, `StreamingImagePool`,
`ShaderResourceGroupPool`, plus `AliasedHeap` (transient memory).

- `ImagePool`: persistent color/depth/image attachments; not for intra-frame
  aliasing.
- `StreamingImagePool`: mip residency (`InitImage`, `ExpandImage`, `TrimImage`),
  out-of-memory callback.
- `ShaderResourceGroupPool`: creates/compiles SRGs in batches.

### 1.6 Frame graph

- `FrameGraph` (`FrameGraph.h:66`)
- `FrameGraphCompiler` (`FrameGraphCompiler.h:113`)
- `FrameGraphExecuter` (`FrameGraphExecuter.h:56`)
- `FrameGraphExecuteContext` / `FrameGraphExecuteGroup`
- `FrameScheduler` (`FrameScheduler.h`)
- `Scope` / `ScopeProducer`

### 1.7 Misc public interfaces

- `ShaderResourceGroup` + `ShaderResourceGroupData` (bindings).
- `DrawPacket` / `DrawPacketBuilder` / `DrawList` (pre-baked draw state).
- `SwapChain` / `DeviceSwapChain` (presentation).
- `Fence` / `DeviceFence`, `QueryPool`, `IndirectBuffer*`.
- Ray-tracing objects: `RayTracingAccelerationStructure`,
  `RayTracingPipelineState`, `RayTracingShaderTable`.
- Bindless: `BindlessSrgDescriptor`.

## 2. Resource lifetime and pooling model

### 2.1 Persistent resources

- Resources are intrusive-refcounted (`Ptr<Resource>`).
- A pool holds a registry reference; `ResourcePool::ShutdownResource` releases
  backing memory when the resource is released, but the resource object remains
  valid and can be re-initialized on another pool.
- GPU-side release is deferred: `Device::WaitForIdle()` is documented as the
  point where memory released on a pool is actually reclaimed
  (`Device.h:76-85`).
- Frame-to-frame CPU/GPU synchronization is handled by `Device::BeginFrame`,
  which waits according to `DeviceDescriptor::m_frameCountMax`
  (`Limits::Device::FrameCountMax`).

### 2.2 Transient render targets (the important model)

Transient attachments are declared through the frame graph and live only for
the frame:

1. `FrameGraphAttachmentDatabase::CreateTransientImage` / `CreateTransientBuffer`
   (`FrameGraphAttachmentDatabase.h:53-57`) takes a `TransientImageDescriptor`
   `{ attachmentId, imageDescriptor, supportedQueueMask, optimizedClearValue,
   GetHash() }` (or the buffer equivalent).
2. Each attachment records a doubly linked chain of `ScopeAttachment`s, one per
   scope that uses it. The head/tail of that chain defines the attachment's
   lifetime in scope order (`FrameGraph.h:33-65`).
3. `FrameGraphCompiler::CompileTransientAttachments` walks scopes
   topologically. `TransientAttachmentPool::Begin/BeginScope/ActivateImage/
   ActivateBuffer/DeactivateImage/DeactivateBuffer/EndScope/End`
   (`TransientAttachmentPool.h:38-99`) allocates on first use and marks
   reusable on last use.
4. Deactivation does **not** destroy the resource; it only tells the pool the
   memory can be reused by a later scope. The pool is reset every frame
   (`TransientAttachmentPool.h:30-37`).

Allocation is handled by `AliasedHeap` (`AliasedHeap.h:47`):

- A descriptor-driven placed heap (`AliasedHeapDescriptor : ResourcePoolDescriptor`,
  cache size default 256, alignment 256, resource-type mask).
- `FreeListAllocator` first-fit placement.
- `ObjectCache<DeviceResource>` bounded LRU for attachments.
- `AliasingBarrierTracker` derives barriers when two resources alias the same
  memory.
- `m_activeAttachmentLookup` + statistics block track heap offsets per
  attachment.
- Aliased resources must not be used simultaneously.

The pool can be configured with `TransientAttachmentPoolCompileFlags`
(`DeviceTransientAttachmentPool.h:45`):

- `GatherStatistics`
- `CalculateOnly` (no allocation; used to size memory)
- plus frame-scheduler flags `DisableAttachmentAliasing`,
  `DisableAttachmentAliasingAsyncQueue`, `IntraGroupAliasing`,
  `DisableLoadStoreActionOptimization`, `DisableAsyncQueues`
  (`RHI.Reflect/FrameSchedulerEnums.h`).

Cross-queue lifetimes are extended to the next join when async compute/copy
overlap, and the compiler picks the queue with the larger aliasing gain
(`FrameGraphCompiler.h` comments).

Statistics: `TransientAttachmentStatistics`
(`RHI.Reflect/TransientAttachmentStatistics.h`):

- `AllocationPolicy { HeapPlacement, ObjectPooling }`
- per-heap `{ name, heapSize, watermarkSize, attachments[], resourceTypeFlags }`
- per-attachment `{ id, heapOffsetMin/Max, scopeOffsetMin/Max, sizeInBytes, type }`
- per-scope `{ scopeId, hardwareQueueClass }`
- reserved memory totals for buffers/images/render targets.

`ObjectCache` (`ObjectCache.h:27-34`) is a fixed-capacity LRU map with an
eviction callback; it holds a reference on cached objects. The compiler also
keeps a bounded cache of image/buffer views so views are not recreated every
frame (`FrameGraphCompiler.h` comments).

### 2.3 Resource registry summary

- Persistent pool registry: `unordered_set<Resource*>` + `shared_mutex`.
- Transient registry: `FrameGraphAttachmentDatabase` (attachment id → frame
  attachment → scope attachment chain) plus `AliasedHeap`'s
  `m_activeAttachmentLookup`.
- Deferred GPU release: per-device release queue drained by `WaitForIdle` and
  frame pacing.

## 3. Pipeline state object model

`PipelineStateDescriptor` (`PipelineStateDescriptor.h`) is the RHI-level PSO
key:

```
PipelineStateDescriptor
  m_pipelineLayoutDescriptor
  m_specializationData
  type: Draw | Dispatch | RayTracing
  GetHash()
```

Variants:

- `PipelineStateDescriptorForDraw`: `m_vertexFunction`, `m_geometryFunction`,
  `m_fragmentFunction`, `m_inputStreamLayout`,
  `m_renderAttachmentConfiguration`, `m_renderStates`.
- `PipelineStateDescriptorForDispatch`: `m_computeFunction`.
- `PipelineStateDescriptorForRayTracing`: `m_rayTracingFunction`.

`RenderStates` (`RHI.Reflect/RenderStates.h`) is the fixed-function block:

- `RasterState`: fill, cull, depth bias/clamp/slope, multisample enable, depth
  clip, conservative raster, forced sample count.
- `DepthStencilState`: `DepthState { enable, writeMask, func }`,
  `StencilState { enable, readMask, writeMask, front/back StencilOpState }`.
- `BlendState`: alpha-to-coverage, independent blend, per-target
  `TargetBlendState { enable, writeMask, src/dst/op + alpha variants }`.
- `MultisampleState`.

Backend realization (from interface naming/docs):

- DX12: `ID3D12PipelineState` + root signature; descriptor heaps
  CBV/SRV/UAV, Sampler, RTV, DSV (`DX12/.../PlatformLimitsDescriptor.h`).
- Vulkan: `VkPipeline` + pipeline layout.
- Metal: `MTLRenderPipelineState`.
- Null: stub.

`PipelineStateCache` de-duplicates by descriptor hash; `PipelineLibrary`
persists compiled platform data across runs (DX12 pipeline library, Vulkan
pipeline cache, Metal binary archive). `DevicePipelineState` is immutable once
initialized.

## 4. Frame graph

### 4.1 Build

`FrameGraph` is a sparse 2D grid: attachments on one axis, dependency-sorted
scopes on the other (`FrameGraph.h:33-65`). API:

- `Begin()`
- `BeginScope(Scope&)`
- `UseAttachment(...)` for image/buffer with `ScopeAttachmentAccess`
  (`Read`/`Write`/`ReadWrite`), `ScopeAttachmentUsage`
  (`RenderTarget`, `DepthStencil`, `Shader`, `Copy`, `Resolve`, `Predication`,
  `Indirect`, `SubpassInput`, `InputAssembly`, `ShadingRate`) and
  `ScopeAttachmentStage`.
- Convenience: `UseColorAttachments`, `UseDepthStencilAttachment`,
  `UseShaderAttachment`, `UseCopyAttachment`, `UseResolveAttachment`,
  `UseSubpassInputAttachments`, `UseQueryPool`.
- Dependencies: `ExecuteAfter(scopeId)`, `ExecuteBefore(scopeId)`.
- Synchronization: `SignalFence`, `WaitFence`.
- Scheduling: `SetHardwareQueueClass`, `SetGroupId`,
  `SetEstimatedItemCount`.
- `EndScope()`, `End()` (validates + topological sort).

Attachments are either **imported** (a `Ptr<Image>`, `Ptr<Buffer>`,
`Ptr<SwapChain>` owned elsewhere) or **transient** (created by the graph and
served by the transient pool).

### 4.2 Compile

`FrameGraphCompiler::Compile(FrameGraphCompileRequest)`:

```
{ FrameGraph* m_frameGraph;
  TransientAttachmentPool* m_transientAttachmentPool;
  FrameSchedulerLogVerbosity m_logVerbosity;
  FrameSchedulerCompileFlags m_compileFlags;
  FrameSchedulerStatisticsFlags m_statisticsFlags; }
```

Phases (documented in `FrameGraphCompiler.h`):

1. Queue-centric scope graph: flatten topologically sorted scopes into
   Graphics/Compute/Copy lists, then build producer/consumer links across
   queues for fence derivation.
2. Transient attachment lifetime construction, then per-scope allocation from
   the transient pool.
3. Extend lifetimes across async-queue overlap and across graph groups.
4. Optimize first/last load-store actions.
5. Platform `CompileInternal`: derive transition barriers and queue fence
   values, build platform scope data.

### 4.3 Execute

`FrameGraphExecuter` partitions the compiled graph into **execute groups**, each
containing **execute contexts**. A context maps one scope (or a partition of a
scope) to one `CommandList` (`FrameGraphExecuteContext.h`): scope id, device
index, command-list index/count, command list, and submit range.

`JobPolicy` (`RHI.Reflect/FrameSchedulerEnums.h`) is `Serial` or `Parallel`;
the backend chooses. DX12 tunes partitioning with `FrameGraphExecuterData`
(item cost, attachment cost, swap chains per command list, command-list cost
threshold, max command lists per scope).

### 4.4 FrameScheduler

Usage contract (`FrameScheduler.h`):

1. `BeginFrame()`
2. Import `ScopeProducer`s (and/or create/import attachments)
3. `Compile(...)`
4. `Execute(...)`
5. `EndFrame()`

A single root Graphics scope is always first; all others depend on it. Pool
resolves (DMA uploads) are queued on the root scope. Statistics can be gathered
for transient attachment usage, GPU timings, and GPU memory.

## 5. What maps to D3D9 / RenderWare 3.6

Our renderer is an immediate-mode D3D9 device wrapped around RW 3.6. D3D9 has
no command lists, no explicit barriers, no compute, and no memory aliasing, so
only a subset of Atom is expressible.

| Atom concept | D3D9 / RW 3.6 equivalent in our project | Fidelity |
|---|---|---|
| `Device` + `DeviceFeatures/Limits` | `IDirect3DDevice9` (`d3d9device`, `src/rw/gta.h`) + `D3DCAPS9` / adapter info | High |
| `SwapChain` | `IDirect3DSwapChain9`, `D3DPRESENT_PARAMETERS`, `pRasterFrontBuffer` | High |
| `CommandList` | Immediate `IDirect3DDevice9` calls inside building/vehicle callbacks (`src/render/buildingPipe.cpp`, `vehiclePipe.cpp`) | Partial — no deferred recording |
| `PipelineState` (draw) | `IDirect3DVertexDeclaration9` + VS/PS pair + render-state block | Medium |
| `RenderStates` | `D3DRS_*` render states (`ZENABLE`, `ZWRITEENABLE`, `ZFUNC`, `CULLMODE`, `SRCBLEND`/`DESTBLEND`, `BLENDOP`, stencil states), sampler states | High |
| `PipelineStateCache` / `PipelineLibrary` | Our CSO shader cache loaded by resource ID (`resources/resource.h`); no serialized PSO library | Low |
| `ShaderResourceGroup` | Vertex/pixel constant registers (`SetVertexShaderConstantF` / `SetPixelShaderConstantF`) + texture stages `s0..s4`; `pipeUploadPBR()` owns `c22/c23` | High conceptually |
| `ResourcePool` + registry | `D3DPOOL_DEFAULT`/`MANAGED` textures and surfaces + our own RW raster / COM object ownership | Medium |
| `StreamingImagePool` | RW texture streaming / managed pool mip eviction | Partial |
| `TransientAttachmentPool` | A render-target/surface reuse pool keyed by descriptor hash | Partial — object pooling only |
| `AliasedHeap` (memory aliasing) | Not expressible in D3D9; driver owns memory. Only the *lifetime tracking* idea transfers | None/low |
| Aliasing barriers | D3D9 runtime/driver hazard tracking; we must save/restore RT + state manually (see `postfx.cpp`, `envmap.cpp` `EnvSwapRestoreRT0`, `neoCarpipe.cpp`) | Low |
| `FrameGraph` attachments/scope | Our RT stack save/restore + pass boundaries in `postfx.cpp` (SSAO, colour filter, SSS blur, SMAA, radiosity), `depthPrepass.cpp`, `mirrorPass.cpp` | Medium as a design model |
| `ScopeAttachmentAccess` (read/write) | RT read vs write hazards we currently track ad hoc | Medium as validation |
| Cross-queue graph / fences | Single immediate queue; D3D9Ex has no compute. Not applicable | None |
| `FrameGraphExecuter` groups/job policy | Immediate single-threaded execution | None |
| `MultiDeviceObject` | One device only | None |
| Ray tracing, VRS, bindless | Not available in D3D9 | None |

RW-specific notes:

- `RwD3D9SetRenderTarget` is the RW path used in `pipelinecommon.cpp`; it has
  the same RT-stack semantics as `SetRenderTarget`, including null-surface
  hazards.
- D3D9 state is sticky across draws, so any Atom-style "scope declares state"
  model maps to explicit save/restore around a pass. Our code already does this
  in places (`debugmenu_ui.cpp` uses `CreateStateBlock(D3DSBT_ALL)`/`Apply`;
  `postfx.cpp`/`envmap.cpp` save and restore RT0).
- D3D9Ex supports a device-owned managed pool and some memory reuse, but no
  API-level aliasing or placed resources.

## 6. Ranked adoption list for our pipeline

Ranked by value to the SkyGFX D3D9 renderer divided by implementation cost.
"Design-only" means adopt the model, not the code.

1. **Frame-graph-style pass/scope declarations for post-FX RT lifetimes**
   (design-only). Declare each pass with explicit color/depth attachments and
   read/write access, then derive RT save/restore and lifetime ends
   automatically. Highest value: our `postfx.cpp`/`depthPrepass.cpp`/
   `mirrorPass.cpp` currently save and restore RT0 by hand, which is the main
   source of state-leak bugs.
2. **Deferred-release resource registry with frame latency.** Track every
   surface/texture with a frame index and release after N frames instead of
   immediately. Low cost, high value in D3D9 where the driver may still read a
   surface while the CPU reuses it.
3. **PSO-like immutable state blocks for D3D9 render state.** Build
   `IDirect3DStateBlock9` objects keyed by an Atom-like `RenderStates` hash
   (raster/depth-stencil/blend), and apply them per pass instead of issuing
   individual `SetRenderState` calls. Removes redundant state and makes restore
   exact. The debug menu already demonstrates the pattern.
4. **Transient render-target object pooling by descriptor hash.** Port the
   `TransientAttachmentPool` idea with `AllocationPolicy::ObjectPooling`: reuse
   `IDirect3DSurface9`/texture objects by `{format, width, height, mips,
   multisample}` instead of create/destroy per pass. D3D9 cannot alias memory,
   so do not port `AliasedHeap`.
5. **Attachment usage validation (read vs write overlap).** Lightweight checks
   that a RT is not read and written in the same pass without an explicit
   resolve/copy. Catches the class of bugs Atom's `ScopeAttachmentAccess`
   validation prevents.
6. **Pipeline-state descriptor + hash dedupe for shader permutations.** Medium
   value: we already key CSOs by resource ID, but a descriptor hash could
   de-duplicate vertex-declaration + VS/PS + state combinations.
7. **Aliased heap / memory aliasing.** Low priority for D3D9; not expressible.
   Revisit only if we add a D3D12/Vulkan path, where the Atom model maps well.
8. **Not applicable / do not adopt:** multi-device wrappers, execute groups and
   job policies, cross-queue fences, pipeline library serialization, ray
   tracing, variable-rate shading, bindless SRG. These add abstraction without
   any D3D9 payoff.

### Bottom line

Atom's valuable ideas for us are the **frame graph's attachment lifetime model**
and the **PSO/state-block descriptor model**; its memory-aliasing and
multi-queue machinery has no D3D9 equivalent. The Null backend is useful only
as a reference for a stub RHI, and the Metal backend ships no headers in this
install, so DX12 and Vulkan are the only instructive backend interfaces.
