# Atom 08 - Performance Architecture (AT8 lane, read-only)

Root actually read: **`C:/O3DE/26.10/Gems/Atom`** (`engine.json`: o3de-sdk 26.10, `version: 2.7.0`, which matches oDerby's `project.json` `engine_version`). The `.../oDerby/build/windows/External/Atom-443702a9` directory is a CMake build stub only; the SDK install ships headers (and the RHI/RPI core headers with full doc comments) but strips most `.cpp` and platform backends, so anchors below are header-level design docs plus the generic RHI interfaces.

## 1. Technique inventory

### A. Frame graph, transient/aliased render targets, attachment pool

- **Frame graph as attachment/scope grid, with derived lifetimes.** `RHI/Code/Include/Atom/RHI/FrameGraph.h:33-64` - attachments are the rows, dependency-sorted scopes the columns; each attachment is a linked list of scope attachments, so first/last use gives lifetime and usage chain. Saves: exact last-use tracking, so memory can be recycled the instant a target dies instead of at pass-tree exit.
- **Transient attachment pool.** `RHI/Code/Include/Atom/RHI/TransientAttachmentPool.h:30-38` - during compile, scopes are walked topologically; activate = acquire, deactivate = only mark reusable (no destroy). Result: images/buffers are guaranteed valid only for the scope they are attached to. Saves: no per-pass RT creation/destruction; working set shrinks to peak live set.
- **Aliased heap + attachment allocator.** `RHI/Code/Include/Atom/RHI/AliasedHeap.h:45-55`, `AliasedAttachmentAllocator.h:58-65` - two resources alias the same memory when lifetimes don't overlap; heaps are paged and grow/shrink/compact. `AliasedHeapEnums.h:39-86` defines Paging vs MemoryHint strategies (page size, budget %, frames before empty page release, compaction thresholds). Saves: large VRAM reduction for multi-pass chains (G-buffer, shadow maps, post stack) by overlapping their memory.
- **Aliasing barriers.** `RHI/Code/Include/Atom/RHI/AliasingBarrierTracker.h:22-71` - records each aliased resource's begin/end scope and byte range, detects overlap, injects barriers between the resource that ends and the one that begins in the same memory. Saves: correctness without flushing the whole heap.
- **Memory-estimate first pass.** `AliasedAttachmentAllocator.h:90-99` - `Begin(compileFlags, memoryUsageHint)`; run the frame once with `DontAllocateResources` to compute the hint, then allocate. Saves: avoids heap over-allocation / mid-frame growth.
- **Stats / profiling.** `RHI/Code/Include/Atom/RHI.Reflect/TransientAttachmentStatistics.h:74-101` (reserved memory used by transient pool), `Utils/Code/Include/Atom/Utils/ImGuiTransientAttachmentProfiler.h`.

### B. Pipeline state caching (PSO-like)

- **Three-phase PSO cache.** `RHI/Code/Include/Atom/RHI/PipelineStateCache.h:26-90` - requirement: cache miss must not serialize threads, cache hit must be lock-free. Phases: (1) global read-only cache (fast path), (2) thread-local cache (no locks), (3) global locked pending cache (de-dupes allocation). Compilation runs on the requesting thread with its thread-local library, so other threads are never blocked. `:90-160` gives the race scenarios. Saves: thousands of state resolves per frame at near-zero contention, and no duplicate compiles of the same descriptor.
- **PSO key = descriptor hash with collision handling.** `PipelineStateCache.h:26-58` - `PipelineStateEntry` stores the descriptor hash plus the variant (draw/dispatch/ray-tracing); the state set is an unordered set that keeps the descriptor to resolve hash collisions.
- **On-disk pipeline library.** `RHI/Code/Include/Atom/RHI/PipelineLibrary.h:67-92`, `RHI.Reflect/PipelineLibraryData.h:32-41` - opaque, platform/driver-specific blob serialized to disk; lets the driver de-duplicate identical bytecode across states and avoid recompiling on startup. Saves: warm-start compile time and memory.
- **Redundant-state filtering in command lists.** `RHI/Code/Include/Atom/RHI/CommandListStates.h:17-56` - per-RT attachment state and shading-rate state tracked with an "already applied" bit so repeats are skipped.
- **Object pooling / deferred release.** `ObjectCache.h:27-33` (LRU map with capacity and eviction callback), `ObjectCollector.h:39-41` (release at N frames latency, after GPU sync). Saves: allocation churn and use-while-in-flight bugs.

### C. Shader variant keying and precompilation

- **128-bit variant key.** `RPI/Code/Include/Atom/RPI.Reflect/Shader/ShaderVariantKey.h:20-45` - `ShaderVariantKey = bitset<128>`; values are packed as uint4 registers (32-bit elements, 128-bit register), so static options become shader constants too.
- **Stable IDs for incremental rebuild.** `ShaderVariantKey.h:67-95` - `ShaderVariantStableId` is assigned by the tool/`.shadervariantlist`; asset SubIds are derived from it, so changing one variant recompiles only that variant, not the 10K in the list.
- **Best-fit variant tree.** `RPI/Code/Include/Atom/RPI.Reflect/Shader/ShaderVariantTreeAsset.h:26-36` - lookup returns the variant with the fewest dynamic branches for a requested key (`0?10?` style wildcards); unmatched bits go to the fallback constant buffer. `Shader.h:37-54` describes the runtime flow: option group -> `ShaderVariantId` -> stable ID -> `ShaderVariant` -> configure pipeline state -> acquire `RHI::PipelineState`.
- **Option layout / bit packing.** `RPI/Code/Include/Atom/RPI.Reflect/Shader/ShaderOptionGroupLayout.h` - per-option descriptors with bit masks, `GetBitMask`/`GetBitMaskNot`, `IsValidShaderVariantKey`; `ShaderOptionGroup.h:95-123` exposes the runtime key and mask.
- **Async variant streaming.** `RPI/Code/Include/Atom/RPI.Public/Shader/ShaderVariantAsyncLoader.h:99-149` - a service thread loads variant assets/trees; key maps variant AssetId -> tree AssetId for fast resolution.
- **Material shader set.** `RPI/Code/Include/Atom/RPI.Reflect/Material/ShaderCollection.h:26-104` - per-material list of shader items each with its own option set and variant ID, render-state overlay and draw-list override.
- **Offline variant baking.** `Asset/Shader/Code/Source/Editor/ShaderVariantListBuilder.h`, `ShaderVariantAssetBuilder.h`, `ShaderVariantTreeAssetCreator.h` - the `.shadervariantlist` drives which permutations are compiled ahead of time.

### D. Pass merging / command-list batching

- **Subpass merging of passes.** `RPI/Code/Include/Atom/RPI.Public/Pass/Pass.h:528-542` (`m_mergeChildrenAsSubpasses`, `m_canBecomeASubpass`, `m_hasSubpassInput`), `ParentPass.h:136-149`, `RenderPass.h:172-...` (`m_renderAttachmentConfiguration`, `m_subpassGroupId`). Saves: keeping dependent passes on-tile (no VRAM round-trip, no resolve between them).
- **Scope merging / splitting by load.** `RHI/Code/Include/Atom/RHI/FrameGraphInterface.h:273-283` - `SetEstimatedItemCount`: a small scope is merged onto one command list, a large one split across several for parallel submission. `FrameGraphExecuteGroup.h:86-111` (`InitMergedRequest`) merges multiple scopes into a single context group (serial, since command lists aren't thread-safe).
- **Execute groups/contexts + job policy.** `FrameGraphExecuteGroup.h:18-60`, `FrameGraphExecuter.h:25-55` - groups can run in parallel when the platform allows multi-threaded command-list recording; contexts map scope->command list.

### E. Draw submission: draw lists, packets, indirect

- **Draw-list tags as a bitmask.** `RHI/Code/Include/Atom/RHI/DrawList.h:20-30` - one tag per draw class (shadow, forward-opaque, transparent, depth...), stored as a bit mask for very fast filtering when building lists.
- **Draw packet with per-device payload + sort key.** `RHI/Code/Include/Atom/RHI/DrawPacket.h:24-108` - packed draw items, sort keys, tags, filter masks, shared root constants, instance count.
- **Draw packet builder.** `RHI/Code/Include/Atom/RHI/DeviceDrawPacketBuilder.h:28-88` - each item carries stream-buffer indices, its own SRG, pipeline state, sort key, filter mask; `SetDrawInstanceArguments` for instancing (`DeviceDrawArguments.h:15` `DrawInstanceArguments`).
- **Indirect arguments.** `RHI/Code/Include/Atom/RHI/IndirectBufferWriter.h:22-71` - API-independent writer for indirect commands into a buffer or raw memory (signature-checked, bounds-checked); `IndirectArguments.h`, `IndirectBufferSignature.h`, `DrawArguments.h:18-20`.

### F. GPU scene buffers / instance data / stream buffers

- **Sparse vector with stable indices.** `Feature/Common/Code/Include/Atom/Feature/Utils/SparseVector.h:15-21` - elements keep their index on remove (free-list linked through empty slots), so GPU-side indices stay valid. `MultiSparseVector.h:15-20` does this for several parallel arrays at once. This is the CPU foundation of a GPU scene/instance table.
- **Structured-buffer handler.** `Feature/Common/Code/Include/Atom/Feature/Utils/GpuBufferHandler.h:22-33` - resizable structured/typed buffer used as a shader SRV, with `UpdateBuffer` and `UpdateSrg`; one per shader-visible array.
- **Vertex stream views.** `Feature/Common/Code/Include/Atom/Feature/Mesh/StreamBufferViewsBuilderInterface.h:28-60` - exposes index buffer and per-semantic vertex streams as `BufferView`/`StreamBufferView`, optionally through a bindless SRG.
- **Mesh feature processor instance data.** `Feature/Common/Code/Include/Atom/Feature/Mesh/MeshFeatureProcessorInterface.h:117-118` (`PostCullingInstanceData` -> instanced draws), `:202-204` (compute `DispatchItem` built on demand from a draw item's pipeline state), `:246-252` (per-instance ObjectSrgs).

### G. Queries, occlusion, timing

- **GPU query system.** `RPI/Code/Include/Atom/RPI.Public/GpuQuery/Query.h:32-113` - one RPI query references several RHI queries (ring across buffered frames); SubQueries per frame; readback is non-stalling when possible and falls back to a poll/stall path. `GpuQueryTypes.h:29-37`: `Timestamp`, `PipelineStatistics`.
- **Timestamp/pipeline-stat pools.** `.../GpuQuery/TimestampQueryPool.h`, `QueryPool.h`.
- **Per-pass GPU profiler.** `.../GpuQuery/GpuPassProfiler.h:23-29` - measures GPU time from first to last pass, builds a pass tree from FrameGraph structure; warns that measuring itself costs FPS (300 -> 265 in the quoted case).
- **View culling.** `RPI/Code/Include/Atom/RPI.Public/Culling.h:12, 60-75, 124-129, 152-164` - bounding sphere/OBB per cullable, draw-list-mask and hide-flag tests, per-view `Frustum`, culling debug context, `m_lastFrameVisible` retention; culling is jobified (`Job`, `TaskGraph`). Software occlusion culling is vendored at `RPI/Code/External/MaskedOcclusionCulling/MaskedOcclusionCulling.h`.

## 2. Ranked for D3D9 / SM3.0 in skygfx_plus

Ranking criteria: does the technique reduce CPU driver overhead or VRAM on a D3D9 device, and does it need features SM3.0/D3D9 lacks (compute, UAV, indirect, subpasses, memory aliasing, bindless, multi-threaded device)?

### Tier 1 - directly meaningful on D3D9/SM3.0

1. **State hashing + redundant-state filtering + draw sorting (PSO-like cache).** `CommandListStates.h:17-56`, `PipelineStateCache.h:26-58`, `DrawList.h:20-30`. D3D9 has no monolithic PSO, but it has an expensive discrete state machine (render/sampler states, FVF/vertex declaration, VS/PS, texture binds). A hash of the full state vector per draw, with dirty-bit dedupe and sorting draws by state hash, removes most `SetRenderState`/`SetTexture`/`SetVertexShaderConstantF` calls. This also directly helps the c22/c23 constant-upload rule: constant-block hashing can skip redundant `pipeUploadPBR` uploads. Highest payoff.
2. **Render-target/depth pool + lifetime-based reuse (attachment pool without aliasing).** `TransientAttachmentPool.h:30-38`, `ObjectCache.h:27-33`, `ObjectCollector.h:39-41`. D3D9 can't alias memory, but it can match-and-reuse surfaces by descriptor and recycle after last use. Saves VRAM and surface create/release churn across the PostFX chain (SSAO, blur, SMAA, radiosity) and shadow passes.
3. **Shader variant keying + offline precompilation.** `ShaderVariantKey.h:20-95`, `ShaderVariantTreeAsset.h:26-36`, `ShaderVariantListBuilder.h`. Already the model we use (HLSL `#define`/techniques compiled by FXC, one CSO per entry). Adopting the *key/mask + fallback* discipline formalizes which permutations are static (`#define` at compile) vs dynamic (uniform branch), and keeps the variant count bounded. SM3.0-compatible and high value for avoiding runtime branches and CSO bloat.
4. **Draw packet / sort key batching.** `DrawPacket.h:24-108`, `DeviceDrawPacketBuilder.h:28-88`. Even without bindless or roots, per-item sort keys + shared constant payload let the D3D9 backend sort by material/shader/texture and cut state changes. Pair with the state hash above.

### Tier 2 - partially applicable (worth a simplified version)

5. **Occlusion queries and timestamp profiling.** `Query.h:32-113`, `GpuQueryTypes.h:29-37`, `GpuPassProfiler.h:23-29`. D3D9 supports `D3DQUERYTYPE_OCCLUSION` and event/timestamp queries (caps-checked). A one-frame-latent occlusion test for large occluders plus per-pass timestamps is feasible; the RPI ring-buffer/subquery design is the useful part (avoid stalls).
6. **CPU-side sparse instance table.** `SparseVector.h:15-21`, `MultiSparseVector.h:15-20`. Stable handles for vehicles/buildings/instances are pure CPU and fit D3D9 immediately; it also makes any future GPU table migration cheap.
7. **Simplified frame graph for pass ordering and resource lifetime (CPU-only).** `FrameGraph.h:33-64`, `FrameGraphExecuteGroup.h:18-60`. Without a threaded device, the win is not parallelism but automatic dependency/lifetime tracking and dead-pass elimination; scope merging onto one "command list" is just one device call stream.
8. **Dynamic GPU buffer handler, D3D9 flavor.** `GpuBufferHandler.h:22-33`. Structured buffers need SM5; on SM3.0 the closest equivalents are `D3DUSAGE_DYNAMIC` vertex buffers with stream frequency (instancing) or a float texture read via vertex texture fetch (not universal on SM3.0). Useful only for large per-instance tables; otherwise upload constants.
9. **Subpass-style pass merging.** `Pass.h:528-542`, `ParentPass.h:136-149`. Real subpasses/input attachments don't exist in D3D9. What transfers: merge consecutive fullscreen passes that share the same RT and avoid redundant SetRenderTarget/resolves, i.e., "merge by target" rather than by tile.

### Tier 3 - needs SM4+/SM5/compute/D3D11+ (not portable to our pipeline)

10. **True transient memory aliasing and aliasing barriers.** `AliasedHeap.h:45-55`, `AliasingBarrierTracker.h:22-71`, `AliasedHeapEnums.h:39-86`. Requires explicit heap/resource binding (D3D12/Vulkan). D3D9 only supports pooling/reuse (Tier 1 item 2).
11. **On-disk PSO pipeline library.** `PipelineLibrary.h:67-92`, `PipelineLibraryData.h:32-41`. Driver-specific PSO blobs need a PSO-capable API; D3D9 equivalent is just cached shader bytecode/state blocks.
12. **Indirect draws / GPU-driven submission.** `IndirectBufferWriter.h:22-71`, `IndirectArguments.h`. No `ExecuteIndirect` in D3D9; submission is CPU-recorded. (D3D9 instancing via stream frequency is the only GPU-side amplification.)
13. **GPU scene buffers in the SM5 sense.** `GpuBufferHandler.h:22-33`, `MeshFeatureProcessorInterface.h:117-118, 202-204`. Structured buffers + compute dispatch + bindless SRGs. On SM3.0 this collapses to Tier 2 item 8.
14. **Bindless SRGs / stream views through a bindless SRG.** `StreamBufferViewsBuilderInterface.h:28-60`. Needs SM5.1/bindless or descriptor-indexed resources.
15. **Subpass input attachments and multi-threaded command-list recording.** `RenderPass.h:172-...`, `FrameGraphExecuter.h:25-55`. D3D9 device is single-threaded and has no subpasses; parallel recording gains don't apply.
16. **GPU compute passes generally.** `ComputePass.h`, `DispatchItem`, `DeviceDispatchItem.h`. No compute in D3D9/SM3.0 - rules out GPU culling, light culling, GPU-driven pipelines, compute-based post effects.

## Notes / gotchas for the D3D9 mapping

- D3D9's runtime already does internal surface pooling; an explicit pool mainly helps when we create surfaces with unusual formats/sizes or churn them per frame (PostFX chain).
- State sorting must respect the "render state is persistent/shared across pipelines" rule in AGENTS.md: any state cache has to be invalidated when a non-skygfx code path touches the device.
- Occlusion and timestamp queries are optional caps in D3D9; check `D3DQUERYTYPE_*` support before enabling.
- The Atom SDK we have only ships headers; implementation behavior above (e.g. exact heap compaction policy) is documented in the header comments, not verified in code.
