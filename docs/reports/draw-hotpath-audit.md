# Draw hot-path audit (Mini-Team C lane)

Read-only audit of per-draw CPU overhead and state/log churn in the main render
callbacks. No source files were modified.

Run evidence: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, 2026-12-26 02:14:04-02:15:39
(94.8 s, 6454 lines, 1,011,063 bytes; `[LogVol]` lines 4374 / 6456).
Config from log: `buildingPipe=3` (PBR), `vehiclePipe=10`? (PBR Env) and
`shadowContractEnable=0` (LegacySync hooks active).

## 1. Run-volume evidence (what the log proves)

`[LogVol]` final line: `linesPerSec=68 bytesPerSec=10660`, `top5=misc=946309B/6142L
SysDump=29051B/60L LegacySync=13320B/50L MirrorPass=8810B/71L PresetOwn=3283B/28L`.
Logging itself is ~10.6 KB/s (bounded), not the dominant cost. The hot-path cost
is per-draw COM/state work, and the dedupe counters prove the draw rate is huge:

`[VehPerf] EnvPBR dedupe skips` (vehiclePipe.cpp:4494 / vehicle_state.cpp:676-694):

| window (10 s unless noted) | vs skips | ps skips | tex skips | pbr skips |
|---|---|---|---|---|
| 02:14:53.818 | 477,754 | 336,972 | 914,940 | 173,992 |
| 02:15:03.817 | 785,915 | 526,864 | 1,502,722 | 326,030 |
| 02:15:13.814 | 717,088 | 486,822 | 1,360,736 | 281,394 |
| 02:15:33.815 (20 s) | 1,569,298 | 1,065,678 | 2,937,868 | 578,117 |

Every vehicle mesh calls `vehDedupeVS` once and `vehDedupePS` once, so VS/PS skip
rate ≈ vehicle mesh draw rate: **~50k-80k vehicle mesh draws/s** (~1,300-2,000
draws per 40-60 fps frame across the main + env-capture/mirror passes; ~150k
stage-texture bind attempts/s). At that rate every extra device query per mesh
is 50,000+ COM calls/s.

`[LegacySync]` run counter: #1 at 02:14:23.270, #1201 at 02:14:25.436,
#4521 at 02:14:31.456, #4693 at 02:14:32.107 → **~450-600 reconciles/s**.
Every logged line shows `drift=1..3 fixed=1..3` (the repair is really firing).

Receipt gates are working (bounded lines), e.g. only 53 `[IblSamp]`, 5 `[VehSamp]`,
12 `[BldMatSamp]`, 46 `[BldIblSamp]`, 120 `[BldPbrTex]` lines in the run. The
remaining problem is the **ungated work done before/around those gates**.

---

## 2. Hot-path cost inventory (source anchors)

### A. Vehicle EnvPBR callback (`src/render/vehiclePipe.cpp:2429-4553`)

Per-atomic (every vehicle atomic, ~1 per callback):
- `pbrConstLog("VehEnvPBR")` at :2801 → `perfNow()` (QPC) on **every atomic**
  before the 10 s window check (vehicle_state.cpp:920-926).
- Entry snapshots :2663-2704: 6 `RwRenderStateGet`, 3 `RwD3D9GetRenderState`,
  3×`vehSamplerGet` = 15 `GetSamplerState` COM calls.
- :2632-2650 `RwMatrixInvert` on atomic LTM + light upload; :2816 `GetScreenSize`.
- Exit :4503-4552: `vehiclePipe_cleanup()` (shader NULL, s1-s5 texture unbind,
  ~20 `SetSamplerState` resets: vehicle_state.cpp:431-473), 4 TSS writes, 3 raw
  `SetTexture(3/4/5,NULL)` :4518-4522, `vehSamplerSet(3,2,1)` = **15
  `SetSamplerState`** :4528-4532, 9×`pipeDeviceStateSet` (L1+L2+L3) :4544-4551,
  `vehiclePipe_logExitState` (DiagThrottle = GetTickCount + FNV per atomic,
  vehicle_state.cpp:323-326).

Per opaque mesh (the dominant path):
- **Sampler forcing**: `vehForceEnvSampler` at :3795 (s1), :3826 (s2), :3873
  (s3). Each call does `vehSamplerGet` = **5 `GetSamplerState` COM calls**
  (vehicle_glass.cpp:111-127, 152-171) even when the state is already
  LINEAR/CLAMP → **15 device COM queries per opaque mesh**.
- **BP cube s6 bind**: :3803-3814 `EnvCubeAvailable()` + `EnvCubeGetSnapshot()`
  + `dev->SetTexture(6, envCube)` + **6 `SetSamplerState(6,...)` when non-NULL**,
  and `SetTexture(6, NULL)` even when cube is absent. Not deduped; per mesh.
- **Raw s3 bind bypassing dedupe**: :3872 `dev->SetTexture(3, ...)` per mesh
  (also :3893 NULL), rubber :3391/:3409, glass :3084. `VehBindDedupe` does not
  track stage 3-6 raw binds (vehicle_state.cpp:615-634 tracks stages 0-2 only).
- **Forward+ per mesh**: :3986 `ForwardPlus_SetConstants()` on every opaque mesh
  (and :3414 every tire mesh). Constants are frame-cached (fp_upload.cpp:273)
  but each call still does `FpSaveStage5` (GetTexture once), **4
  `SetSamplerState(5)` + `SetTexture(5)`** (fp_upload.cpp:404-410) = 5 device
  calls per mesh.
- **Ambient per mesh**: :3994 `GetTimecycleAmbientPBR()` on every opaque mesh
  (and :3418 every tire mesh) — full pipeline_ambient.cpp:699-818 chain
  (timecycle getters, ZeroGuard, sky clamp, vanilla guard, floor, ~10
  `AmbTraceCopy`, + `dbglog_throttle("pbr_ambient_src")` at :684 =
  GetTickCount + FNV in DiagThrottle, diagnostics.cpp:1551-1591). Building
  computes the same value once per frame; vehicle has no per-frame cache.
- **View rotation per mesh**: :4057-4066 `RwD3D9GetTransform(D3DTS_VIEW)` +
  `pbrConstReuse` runs per opaque mesh even though the identical block was
  already uploaded at callback entry :2618-2631 and `opaqueConstsDone` guards
  every other frame-constant block.
- **[VehRefl] gate does device work before arming**: :4118-4124
  `dev->GetTexture(1, &s1tex)` + `Release()` and :4138 `GetTickCount()` run on
  **every opaque mesh**; only the `dbglog` at :4142 is gated (:4140).
- Receipt gates per mesh: `s_meshGate.armed()` :4415 (GetTickCount inside
  `vehReceiptGate::armed`, :2076-2090) executed every opaque mesh; paint gate
  :4203; black gate :3937; body alpha :4352; cop paint :4220-4232
  (`vehCopTexName` = 2 `strstri` + `IsVehicleCopByID` per mesh).
- **TAC classifier per mesh**: :4247-4249 `vehClassifyTextureAlpha` →
  `TexAlpha_ClassifyEx` (texalpha.cpp:320-380). On a cache hit it STILL does
  `TexAlpha_RasterToD3DTex` + `d3d->GetLevelDesc(0, &desc)` (texalpha.cpp:339-342)
  = **1 device COM call per opaque mesh** before the 2-way lookup, plus a name
  FNV hash. Same in rubber path :3432-3434 and building path
  (bld_material.cpp:802-816 → bldMeshTACClassify buildingPipe.cpp:4062).
- String probes per mesh: `strstri(texName, "interior")` :3669; `vehCopTexName`
  `strstri`×2 :4220; `VehShaders_GetSurfaceType` name FNV hash
  (veh_shaders.cpp:625-642) called at least twice via `IsGlassTexture` inside
  `vehClassifyMesh`.
- Alpha-test three-layer bracket :4322-4347, hand-back :4465-4476 (3 states × 3
  layers + RwD3D9GetRenderState save each mesh) for TAC_OPAQUE/TAC_CUTOUT.
- `D3D9RenderDual` :4461 plus PipeChain classify extra `D3D9Render` :4487 when
  consumer ready.

Per glass/light mesh:
- **BP cube s6 bind** :3048-3059: same per-mesh `SetTexture(6)` + 6
  `SetSamplerState(6)` block; `EnvCubeAvailable()`/`EnvCubeGetSnapshot()` per mesh.
- **s3 raw bind + sampler force** :3084-3085: `dev->SetTexture(3,...)` per mesh
  + `vehForceEnvSampler` (5 `GetSamplerState`); c28 + c46 PS uploads per mesh
  :3095/:3098 (not deduped).
- **[VehGlassRefl] gate device work before arming**: :3116-3122
  `dev->GetTexture(1)` + `Release()` and :3124 `GetTickCount()` per glass mesh.
- **`vehClassifyMesh` per glass mesh** (vehicle_glass.cpp:600-785):
  `vehNameIsHardware` 6 `strstri` (veh_shaders.cpp:534-543) inside
  `IsGlassTexture` (:629), `lightName` 4 `strstri` (:712-713), `tailName` 3
  `strstri` (:715-716), `trimBlueName` 6 `strstri` (:775/284-286) → **~19
  case-insensitive substring scans per glass mesh**. Also :760-764 calls
  `vehClassifyTextureAlpha` (GetLevelDesc) on every glass/light mesh purely to
  feed the throttled `[LensPolicy]` receipt (`vehLensPolicyReceipt` gates itself
  at vehicle_glass.cpp:240, after the call).
- **State bracket per glass mesh** :3157-3319: `vehGlassAlphaSave`
  (vehicle_glass.cpp:820-854: 6 rw gets + 7 RwD3D9 gets + **7 device
  `GetRenderState`**), `ZState_Save` (:3164 → zstate.cpp:56-61 = 3 device
  `GetRenderState`), force block across 3 layers (:3170-3232), **unconditional**
  `vehGlassAlphaReadDevice` (:3308 → 7 more device `GetRenderState`) whose
  result is only used by the receipt inside `vehGlassHandBack`, and hand-back
  (:3317 → 7×`pipeDeviceStateSet` + 6 rw sets, vehicle_glass.cpp:880-895). All
  inside a per-mesh `__try/__finally` :3170-3319.
- `strstr(texName,"light")||strstr(texName,"Light")` :2999 per glass mesh.

Per tire (rubber) mesh (:3326-3502):
- c46 :3385-3386, cloud shadow :3390-3407, `ForwardPlus_SetConstants()` :3414,
  `GetTimecycleAmbientPBR()` :3417-3421 all run per tire mesh (the opaque path
  gates the equivalent blocks with `opaqueConstsDone`).
- `vehForceEnvSampler(dev, 3, true)` :3392 (5 `GetSamplerState`).
- `vehWheelSpecReceipt` :3476 (gate inside, GetTickCount per call).
- TAC classify :3434 (GetLevelDesc per tire mesh).

### B. Legacy Env callback (`vehiclePipe.cpp:4556-4853`)

Still used for `CAR_ENV` (and fallback routes):
- `vehSamplerGet(1)`/`(2)` per atomic :4675-4676 (10 `GetSamplerState`), plus
  `vehSamplerSet` restore at exit :4826-4827 (10 `SetSamplerState`).
- `pipeSetTexture(reflectionTex, 1)` / `pipeSetTexture(CarPipe::reflectionMask,
  2)` :4704-4705 **every atomic, no dedupe** (only s0 is deduped).
- Per mesh: 4 constant uploads (c20, c21, PS c0, PS c1) :4807-4810; 3-layer
  blend force :4749-4752; `GUID`-free light uploads per callback :4711-4727
  (no pbrConstReuse).

### C. Building PBR callback (`src/render/buildingPipe.cpp:3657-4725`)

Per-atomic:
- `pipeEnsureIBLBuffer()` :3698, `bldIblReassertState` :3703 (`pipeForceCullMode`
  + `pipeForceAlphaBlock`), `bldClusterUpload` :3987 (Forward+), light uploads
  :3794-3828 (VS light block is re-sent per atomic with 12 zeroed extras).
- `bldEnvelopeEnter` :3995/:1705-1729: `buildingPipe_saveRenderState` (7 rw
  gets + **6 device `GetSamplerState`**, :933-952), `TreeAlpha_ApplyAlphaRef`
  (:1715/:1729), `buildingPipe_saveVertexAlpha`.
- `bldEnvelopeExit` :4722/:1740-1828: `buildingPipe_restoreVertexAlpha` (:1361-1372
  = L1+L2+`_rwD3D9RenderStateFlushCache`+L3), `TreeAlpha_RestoreAlphaRef`,
  `buildingPipe_restoreRenderState` (7 rw sets + 6 device `SetSamplerState`),
  `bldSamplerSet(0)` if captured, then for PBR: `buildingPipe_cleanup` + 4 rw
  texture NULLs + **3 raw `SetTexture(3/4/5)` + 15 device `SetSamplerState`**
  (:1786-1808) + `bldSamplerSet(3)` + 4 TSS + VS/PS NULL.
- `CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch` :4777-4801 entry:
  `pipeEnterCullMode` → `pipeForceCullMode` (device `GetRenderState(CULLMODE)`
  fast-path check :960), `pipeEnterAlphaMode` (5 rw gets fast path
  :1278-1310), ZWRITE 3-layer snapshot/set, `pipeForceAlphaBlock`
  (buildingPipe.cpp:1514-1567: 5 rw gets + raw cleanliness check).
  Exit :4825-4851: `pipeExitAlphaMode`, ZWRITE 3-layer + flush, `pipeExitCullMode`.
- `bldShadowCapture` gated by dbglog_throttle :4765/:4846 (23 device
  `GetRenderState` only when due, fine).

Per building mesh (:4002-4719):
- `bldSamplerGuardS3("pbr_mesh", NULL)` :4024 → `bldSamplerGet` (**6 device
  `GetSamplerState`**) + 16-entry seen-set scan + `GetTickCount` on **every
  mesh** (bld_material.cpp:312-373). This is the largest per-mesh building cost.
- `bldSetTexture(material->texture, 0, ...)` :4028. On a dedupe **hit** it still
  calls `dev->GetTexture(stage, &bound)` + `Release()` (bld_material.cpp:472-492)
  — 1 device COM call per stage per mesh. Stage 1 bind at :4150/:4173 goes
  through `bldSetTexture(...,1)` and on a miss runs `bldSamplerForceLinear`
  (bld_material.cpp:133-216: 6 `GetSamplerState` + `GetTexture` + `Release` +
  `GetLevelCount` + **linear scan of up to 64 seen entries** + `GetTickCount`).
- Stage-0 miss runs `bldSamplerGuardStage0Mip` (bld_material.cpp:234-295: 6
  `GetSamplerState` + `GetLevelCount` + scan of up to 32 keys).
- `bldMeshTACClassify` :4062 → `TexAlpha_ClassifyEx` = GetLevelDesc per mesh
  (texalpha.cpp:339-342) even on cache hit.
- `bldPbrTexReceipt` :4284 → bld_receipts.cpp:1844-1882: `bldRollWindow`
  (GetTickCount), linear scan of 8 slots with 3 `_stricmp` each, then
  `bldRollPbrAdd` scans the same 8 slots again → **up to 48 `_stricmp` per
  mesh**; runs before the cap check.
- `bldTexDesc` :4294 (memoised 32-slot, cheap hash).
- `bldLogPbrTex` :4302 → bld_receipts.cpp:1785-1841: fills key with 4
  `_snprintf` + FNV hash, then **linear scan of up to 64 keys with 4 `strcmp`
  each** on every mesh once the 64-entry cap is filled (then overflow branch +
  `GetTickCount` per mesh).
- `buildingPipe_logEntityState("pbr_mesh", ...)` :4324 → dbglog_throttle
  first (DiagThrottle = GetTickCount + FNV) every mesh (bld_receipts.cpp:283-296).
- `buildingPipe_logTreeState` :4318 for tree/WIND atomics (throttle first).
- `bldDoorWallReceipt` :4487 (interior only; per mesh computes
  `bldVSFloorNeeded` + `bldBlackReason`, then returns unless probe/risk).
- `bldWallDepthReceipt` :4623: per mesh `GetTickCount` + 3 `RwRenderStateGet`
  (buildingPipe.cpp:1081-1118); device reads only on probe/suspect.
- **Per-mesh alpha-test restore flush**: for TAC_OPAQUE/TAC_CUTOUT :4525-4605
  forces alpha test through 3 layers, and after the draw :4655-4673 performs
  `RwRenderStateSet`×2 + `RwD3D9SetRenderState`×3 + **`_rwD3D9RenderStateFlushCache()`**
  (:4667) + 3 raw device `SetRenderState` — a full driver-cache flush **per
  opaque/cutout building mesh**.
- `bldSetVSConst`/`bldSetPSConst` (buildingPipe.cpp:187-251): each call scans up
  to 16 slots (`bldConstHit`) and `bldConstStore` scans 16 again; ~6 const
  uploads per mesh (colorScale VS+PS, c20 amb, matCol, surfProps, c47, c22/c23).
- `buildingPipe_setUVTransform` :4042 per mesh (identity matrix upload, deduped
  by bldConstHit).
- `bldTexDbMissReceipt` :4236: `TexAlpha_RasterToD3DTex` + texinfo compare per mesh.
- `TreeAlpha` per tree mesh: `buildingPipe_bindTreeAlpha` :1415-1431 →
  `TreeAlpha_ApplyAlphaRef` (per atomic via envelope: treeAlpha_bindReceipt
  scans `TREEALPHA_BIND_SLOTS` with `_stricmp`, treeAlpha_receiptDraw →
  treeAlpha_rollAdd: `GetTickCount` + 8-slot `_stricmp` scan, treeWind.cpp:518-588,
  686-737) and `TreeAlpha_Upload` (2 raw `RwD3D9SetPixelShaderConstant` c1/c24 +
  mipReceipt/cfgReceipt `GetTickCount` + hist scans per tree bind,
  treeWind.cpp:1045, 953, 1088-1134).

### D. Sprite flush shield (`src/render/spriteFlushShield.cpp` + `spriteflush_state.cpp`)

`SpriteFlushIndexedDraw_hook` :1339-1531 runs on every buffered sprite flush
(`spriteBatch > 0`, shield default on):
- `spriteFlushScanCaller` :1356-1363 → :519-543 walks up to **58 stack dwords**
  with `spriteFlushLooksCall` per candidate on every flush.
- `dbglog_throttle("flush_draw")` :1371 (DiagThrottle GetTickCount + FNV) every flush.
- `spriteQuadFlushReceipt` :1476 → `spriteQuadStage0` (:287-...: `GetTexture(0)`
  + `GetLevelDesc` + `Release`) and `spriteQuadFlushMeasure` (bounded 512 quad /
  2048 vert scan) + caller-table linear scan on **every flush**.
- `spriteFlushReapplyConsensus` :1487 (spriteflush_consensus.cpp:600-679): 5 rw
  gets + 5 `RwD3D9GetRenderState` + **5 device `GetRenderState`** every flush,
  and the log confirms repairs firing (`[FlushShieldReapply] state=blend
  layer=rw 1->0 why=dev authority`, 80 lines).
- `spriteFlushEntryDepthContract` :1491.
- `__try/__finally` :1496-1525 around every flush.
- `SpriteFlushShield_Capture` :1500 → spriteflush_state.cpp:85-236: **8 rw
  gets + 11 RwD3D9 gets + 12 device `GetRenderState` + 12 device
  `GetTextureStageState` + 48 device `GetTextureStageState` (8 stages × 6)
  + `GetFVF` + `GetStreamSource` + `GetIndices`** ≈ **82 COM/layer reads per
  flush**.
- `spriteFlushAdditiveReassert` :1506 → :1107-1332: in a producer window reads
  7 device `GetRenderState` pre-force + 7 post-force + `pipeDeviceStateSet`×6 +
  `ZState_ForceZWrite` per flush.
- `SpriteFlushShield_Close` :1524 → `spriteFlushShieldReplay`
  (spriteflush_state.cpp:464-646): `SpriteBlendContract` (:319-460) restores
  each state with park+set L1/L2 + **`_rwD3D9RenderStateFlushCache()` per
  state** (:341/:350/:359/:267...) + raw L3 pin; then ZENABLE/ZFUNC with their
  own flushes (:532/:538); then **48 texture-stage states replayed as 2
  `RwD3D9SetTextureStageState` + 1 `dev->SetTextureStageState` = 144 calls**
  (:597-606, spriteReplayTextureStage :277-291); plus stream/FVF/indices
  replay (:608-620) and camera restore.
- `spriteWindowCloseResync` :141-248 on window close: multi-state L1/L2 park-set
  + one flush + 6 L3 pins.

### E. Legacy shadow state sync (`src/render/shadowContract.cpp`)

`ShadowLegacySync_hook` :2983-3001 (called at stencil / decal_static /
decal_stored pass entry; ~450-600 calls/s in run) → `LegacySync_Reconcile` :2677-2978:
- Pre-pass :2687-2691: 16 columns × `LegacySync_ReadLeg` (:2235-2264: L1
  `RwRenderStateGet` + L2 `RwD3D9GetRenderState` + **device `GetRenderState`**)
  = **16 device COM reads**.
- `DecalState_Capture` :2699-2700 for decal sites (reads the same states again).
- `LegacySync_ApplyTexture` :2716 → :2479-2524: `RwRenderStateGet` +
  `dev->GetTexture(0)` + `Release()`, and **unconditionally** parks stage-0
  raster: `RwRenderStateSet(TEXTURERASTER, white)` then `NULL` (or NULL then
  re-bind) on every call, setting `wroteL12` → forces a
  `LegacySync_Flush()` (:2722-2723) on every call.
- Phase 2 :2744-2745: 16 × `LegacySync_ApplyL3` (raw pins on drift).
- Decal semantic loop :2797-2834: 9 columns × `LegacySync_ReadLeg` = **9 more
  device `GetRenderState`** per decal-site call, plus a post-write device
  verify loop :2838-2848 (up to 9 more device `GetRenderState` when forced).
- Post-pass reads :2873-2875: 16 × `LegacySync_ReadLeg` = **16 more device
  `GetRenderState`**, executed unconditionally even when `preDrift==0 &&
  fixed==0` and the result is only used by the receipt/signature (:2896-2922).
- `GetTickCount` :2924 + signature hash every call.

Net per decal pass call: **~41 device `GetRenderState` + 1 `GetTexture` +
~2-4 `RwRenderStateSet(TEXTURERASTER)` + 1 `_rwD3D9RenderStateFlushCache`**.
The log's `drift=1..3 fixed=1..3` on nearly every line means the L3 pins also
fire often.

### F. Transform / state / ambient helpers

- `pipeGetComposedTransformMatrix` (`pipeline_transform.cpp:531-750`) runs per
  atomic for every building + vehicle draw: camera-swap gate :567-601 (cheap
  compare), `pipeSyncDriverProjection` :624/:297-461 (float compares + optional
  camera projection repair), two `dbglog_throttle` calls per call —
  `"wvp_tcache"` :639 and `"wvp_transform"` :711 = 2×(GetTickCount + FNV +
  lock-free check) per atomic; WVP sanity math :686-700 runs
  `pipeXfFinite` + `pipeXfSingular` (determinant) + `pipeXfMaxAbs` on 16 floats
  on every call (not gated by diag level).
- `pipeForceCullMode` (`pipeline_state.cpp:941-995`): fast path still issues a
  device `GetRenderState(D3DRS_CULLMODE)` (`:960`) per call; called from both
  building and vehicle Switch (`buildingPipe.cpp:4777/4841`,
  `vehiclePipe.cpp:4954+` `modernWrap`).
- `pipeForceAlphaBlock` (`buildingPipe.cpp:1514-1666`): 5 rw gets + `pipeRawEpoch`
  + `pipeAlphaRawBlockClean` per call; on any raw-writer epoch bump does 12 L2
  sets + 12 raw device `SetRenderState` (with optional 13 device reads when the
  2 s `dbglog_throttle("bld_alpha")` check is due).
- `stateTxnBegin/End` (`state_txn.cpp:279-319`, `419-561`): capture = 14 columns
  × (L1 get + L2 get + **device `GetRenderState`** = 14 COM reads); End =
  14 L1 sets + 14 L2 sets + one flush + **14 raw `pipeL3Set`**, every pass.
  Not active in this run (`shadowContractEnable=0` → LegacySync path instead),
  but active on the contract path.
- `GetTimecycleAmbientPBR` (`pipeline_ambient.cpp:699-818`): see vehicle A above
  (called per vehicle mesh). Per frame called once by
  `CustomBuildingPipeline__Update` (`buildingPipe.cpp:545-574`), which is fine.
- `DiagThrottle` (`diagnostics.cpp:1551-1591`): every `dbglog_throttle` call
  pays `GetTickCount()` + FNV-1a over the tag bytes even on the lock-free
  reject path. Called from every per-atomic/per-mesh log gate above.
- `dbglog` itself (`diagnostics.cpp:170-228`): critical section + file write +
  `FlushFileBuffers` on cadence; ~68 lines/s / 10.6 KB/s in this run — bounded,
  not the primary cost.

### G. Texture-alpha classifier (`texalpha.cpp:320-...`)

`TexAlpha_ClassifyEx` is documented as memoised, but the descriptor read is
**before** the cache lookup (`texalpha.cpp:339-342`: `d3d->GetLevelDesc(0,
&desc)` every call). Callers on hot paths: vehicle opaque :4249, rubber :3434,
glass/light :763, building :4062, tree :251 (via `treeAlpha_tacClassTex`), plus
receipt paths. So every classified mesh pays one device COM call plus a
name FNV hash. Miss path locks and decodes the top mip (cached afterwards, fine).

### H. Redundant work already handled well (do not re-fix)

- `vehDedupePBR/VS/PS/Texture` (vehicle_state.cpp:615-670) skip exact repeats;
  the counters show they elide millions of writes.
- `vehPaintSamplerGuard` (vehicle_state.cpp:557-610) is frame-gated per stage
  after the first verify — good template for `vehForceEnvSampler`.
- `pbrConstReuse` / `bldConstReuse` frame caches for light/eye/view blocks.
- `ForwardPlus` light constants frame cache (fp_upload.cpp:273) — the remaining
  per-call cost is only the s5 bind/sampler assert.
- `bldPbrProbe`, `bldPSProbe`, `bldBisectProbe`, `vehWheelSpecReceipt` inner
  device reads are behind probe budgets (the outer call overhead remains).
- `bldShadowCapture` behind throttle (23 device reads only when due).

---

## 3. Ranked fixes

Estimates are per-call device/COM call counts from source × logged call rates;
they are not profiler-measured. Ranked by expected CPU recovered per unit risk.

1. **Collapse `spriteFlushShield` per-flush Capture/Replay to a lazily-written
   snapshot (or diff-only capture).**
   Anchors: `spriteflush_state.cpp:85-236` (capture), `:464-646` (replay),
   `:319-460` (per-state flush), `:597-606` + `:277-291` (48 stage states × 3
   writes), `:133-138`, `:250-269`; `spriteFlushShield.cpp:1487-1508`.
   Why: every buffered sprite flush currently pays ~82 COM reads at capture,
   ~10 `_rwD3D9RenderStateFlushCache` calls and ~144 TSS writes at replay, plus
   per-flush consensus reads and flush.
   Savings: eliminate the 48-stage restore loop (only stage 0 is touched by
   sprite batches); replace per-state park-set+flush with one batch flush
   (MirrorRestoreState3L already supports a single flush before L3 pins); skip
   Capture on flushes that never force state (shield's force only applies in
   producer windows/quiet-atlas classes, so a plain flush without a force needs
   no snapshot at all — capture/close can be armed lazily on first write).
   Expected: cut ~70-90% of the COM/state writes per flush.
   Risk: medium-high — this module is the state-leak guard; must keep the
   "Close replays on every exit path" contract for flushes that actually force.

2. **Stop `LegacySync_Reconcile` from reading/repairing unconditionally per pass.**
   Anchors: `shadowContract.cpp:2687-2691` (pre reads), `:2479-2524` +
   `:2716-2723` (unconditional stage-0 park + flush), `:2744-2745` (L3 pins),
   `:2797-2848` (decal loop), `:2873-2875` (post reads), `:2896-2977` (receipt
   only).
   Fix: (a) compute the pre/post signature from the pre-read legs only; run the
   16-column post `ReadLeg` loop only inside `if(log)` (it is receipt-only);
   (b) drop L3 readback in `ReadLeg` when L1==L2 already agree and the column's
   L3 shadow is valid; (c) skip `LegacySync_ApplyTexture` park when the latch
   is already 0 (raw read) and device stage-0 matches L1; (d) in the decal
   semantic loop, only force columns whose cheap L1/L2 compare differs instead
   of reading L3 for all 9 first.
   Savings: ~41 device `GetRenderState` → ~16 per decal call (and ~16 for
   non-decal), plus removes the unconditional stage-0 park + flush (~2-4
   `RwRenderStateSet` + 1 flush) → at 450-600 calls/s this removes roughly
   10k+ device queries/s and 450-600 flushes/s.
   Risk: medium — the per-column L3 truth is what makes drift repairs exact;
   keep L3 reads for columns where L1/L2 disagree and keep the decal semantic
   force semantics intact.

3. **Vehicle EnvPBR per-mesh sampler/cube/IBL/Forward+ churn.**
   Anchors: `vehiclePipe.cpp:3795`, `:3826`, `:3873` (15 `GetSamplerState`/mesh),
   `:3803-3814` and `:3048-3059` (s6 `SetTexture` + 6 `SetSamplerState`/mesh,
   even when cube==NULL), `:3872`/`:3084`/`:3391` (raw s3 bind per mesh),
   `:3986`/`:3414` (Forward+), `:3384-3421` (rubber repeats frame-constant
   blocks that opaque path gates with `opaqueConstsDone`),
   `vehicle_glass.cpp:111-171` (`vehSamplerGet`/`vehForceEnvSampler`).
   Fix: (a) give `vehForceEnvSampler` the same per-frame/per-callback verified
   stamp `vehPaintSamplerGuard` uses, or move the verify into `VehBindDedupe`
   (verify first call per stage per callback, then trust until a raw writer
   marks the dedupe dirty); (b) bind s6 only when the cube pointer changed
   (cache last s6 handle in `VehBindDedupe`, and skip `SetTexture(6,NULL)` when
   already NULL), and set the 6 sampler states once per callback rather than
   per mesh; (c) route s3 binds through `vehDedupeTexture`-equivalent tracking
   and only call `vehForceEnvSampler(3)` when the bind changed or the frame
   stamp is new; (d) move rubber c46/cloud/ambient into the same once-per-atomic
   block as opaque (use a `bool constsDone` independent of material).
   Savings: ~15-22 device calls per opaque mesh, ~10-15 per glass mesh, ~8-12
   per tire mesh → at ~50-80k mesh draws/s that is hundreds of thousands of
   device calls/s.
   Risk: medium — sampler state is shared device-wide; the per-callback guard
   must reset its "verified" stamp at callback entry (same rule as
   `vehDedupeInit`).

4. **Move receipt-probe reads inside the armed branch and remove per-mesh
   linear scans.**
   Anchors: `vehiclePipe.cpp:4118-4140` (`GetTexture(1)`+`Release`+`GetTickCount`
   before gate), `:3116-3127` (same for glass), `:4378-4390`, `:3935-3937`,
   `:4415`; `vehicle_glass.cpp:760-764` (TAC classify per glass mesh only for
   receipt); `bld_material.cpp:472-492` (`GetTexture` on dedupe hit);
   `bld_material.cpp:312-373` (`bldSamplerGuardS3` per mesh, 6 `GetSamplerState`
   + `GetTickCount`); `bld_receipts.cpp:1785-1882` (`bldLogPbrTex` 64-key
   `strcmp` scan + `bldPbrTexReceipt` 2×8-slot `_stricmp` scan per mesh);
   `texalpha.cpp:339-342` (GetLevelDesc before cache).
   Fix: (a) compute s1ok / cube flag only inside the `if(first8 || changed&&gap)`
   branch; keep the cheap tuple compare using cached values; (b) remove the
   `vehClassifyTextureAlpha` call at vehicle_glass.cpp:763 and compute TAC only
   inside `vehLensPolicyReceipt` when its throttle is due; (c) `bldSetTexture`:
   only verify the device binding on the first stage-0 bind per callback (the
   existing `firstStage0` pin) and trust the dedupe key otherwise (re-verify on
   frame change or after raw writers invalidate); (d) call
   `bldSamplerGuardS3` once per callback after the IBL bind, not per mesh (the
   only in-loop raw writers are `TagRenderCB` and PipeChain, both already call
   `bldInvalidateTextures`/`bldDrawSortReset`); (e) cache the TAC level desc
   inside a 32-slot identity memo like `bldTexDesc`, keyed on
   `tex/raster/d3d` pointers, so `TexAlpha_ClassifyEx` hits cost no COM call;
   (f) replace the 64-key and 8-slot linear scans with a small open-addressed
   hash (or return immediately once each receipt's process cap is reached, as
   `bldPbrTexReceipt` already does for its one-shot list).
   Savings: opaque mesh 1 GetTexture + 1 GetLevelDesc + 1 GetTickCount removed;
   glass mesh 1 GetTexture + 1 GetLevelDesc; every building mesh 1 GetTexture
   (×2 stages) + 1 GetLevelDesc + 6 GetSamplerState + up to 48 `_stricmp` +
   up to 256 `strcmp` removed.
   Risk: low — logging only, plus a dedupe trust change that should keep the
   first-bind pin and the raw-writer invalidation hooks.

5. **Vehicle glass branch bracket cost (`__try/__finally`, device readbacks,
   three-layer restore).**
   Anchors: `vehiclePipe.cpp:3157-3170`, `:3308`, `:3312-3319`;
   `vehicle_glass.cpp:820-854`, `:856-869`, `:872-895`, `:900-948`.
   Fix: (a) call `vehGlassAlphaReadDevice` only when the `[Glass]` receipt
   budget is not exhausted (move the `s_glassDraw < 16` check before the read
   or make the hand-back take the bundle lazily); (b) `vehGlassAlphaSave` only
   needs the L2/L3 values it will restore, and the L3 save is evidence-only
   (comment says restore target is L2 authority) — drop the 7 device
   `GetRenderState` from the save; (c) hand-back can restore L1/L2 from the
   saved struct and skip `pipeDeviceStateSet`'s third layer when the device
   already matches (the chokepoint already has L3 shadow tracking —
   `pipeDeviceStateSet` consults it, verify/ensure the glass write path uses
   the shadow-hit skip); (d) evaluate replacing the per-mesh `__try/__finally`
   with a single fence at callback scope if the SEH cost shows up in profiles
   (lower priority; correctness fence is deliberate).
   Savings: ~14-20 device COM calls per glass mesh + 14 three-layer writes
   reduced to the layers that actually changed.
   Risk: medium-low — the glass hand-back is parity-critical; keep the L1
   restore exact.

6. **Building per-mesh TAC alpha-test restore flush + per-change sampler
   guards.**
   Anchors: `buildingPipe.cpp:4525-4605`, `:4655-4673` (flush at :4667);
   `bld_material.cpp:234-295`, `:133-216`, `:539-546`.
   Fix: (a) the per-mesh `_rwD3D9RenderStateFlushCache()` at :4667 exists to
   commit the L2 restore before the raw L3 pins; instead of a full cache flush,
   restore through `pipeDeviceStateSet` (or write L1/L2 without raw pins when
   the L3 shadow shows the device already holds that value — the shadow is
   invalidated only by raw writes, and this bracket itself is what changed the
   device, so the L3 pin is only needed when the forced value disagreed);
   (b) run the stage-0 mip guard and stage-1 sampler force once per callback
   per stage (or per stage-texture identity) rather than on every texture
   change; cache the seen-set lookup with the same hash used for the sampler
   key instead of scanning 64 entries.
   Savings: removes one driver-cache flush + 5 raw L3 sets per opaque/cutout
   building mesh; removes 6 `GetSamplerState` + `GetLevelCount` + up to 64-entry
   scan per material texture change; removes `GetTickCount` per guard call.
   Risk: medium — the flush was added for a reason (stale pending[] over a raw
   pin); any shortcut must preserve L1→L2→flush→L3 ordering for values that
   actually changed.

7. **Cache `GetTimecycleAmbientPBR()` per frame for vehicles.**
   Anchors: `vehiclePipe.cpp:3994` (opaque per mesh), `:3418` (rubber per mesh),
   `pipeline_ambient.cpp:699-818`.
   Fix: compute once per `renderFrame` (or per game tick) and reuse for all
   vehicle meshes; the building path already computes `buildingAmbient` once
   per frame, and the value is frame-constant (the [PBR-Ambient] receipt itself
   is already a time-based change gate).
   Savings: removes the full ambient chain (timecycle getters, 3 guards,
   ~10 trace copies, `DiagThrottle` GetTickCount + FNV, receipt `GetTickCount`)
   from every opaque and tire mesh.
   Risk: low.

8. **Memoise full vehicle material classification per texture.**
   Anchors: `vehicle_glass.cpp:628-632`, `:712-723`, `:760-781`, `:775`;
   `veh_shaders.cpp:534-543`, `:625-642`; `vehiclePipe.cpp:2999`, `:3669`,
   `:4220`.
   Fix: extend the existing surface memo (veh_shaders.cpp:583-642) into a
   per-texture verdict struct (surfaceType, isGlass, isLight/tail/head, isTire,
   isTrimTrimBlue, interior, copName, glassDemoted candidate) computed once per
   texture pointer/name hash; `vehClassifyMesh` and the opaque loop consume the
   bits instead of running ~19-22 `strstri`/`strstr` scans per mesh.
   Savings: removes ~20 case-insensitive substring scans and repeated name
   hashing per vehicle mesh; at 50k+ mesh/s this is meaningful pure-CPU work.
   Risk: low — keyed on the same (pointer + name hash + length) identity the
   existing memo already trusts; keep the `generation` stamp for release.

9. **Remove the per-mesh `GetLevelDesc` inside `TexAlpha_ClassifyEx`.**
   Anchors: `texalpha.cpp:339-342`.
   Fix: the cache key already includes `d3dTex`, `w`, `h`, `fmt`; maintain a
   small identity memo `(raster, d3d) -> (enumWidth, enumHeight, enumFormat)`
   so a repeat lookup needs no COM call and only the `tex/ras/d3d` pointers are
   compared (re-read desc only when the identity is new or a generation bump
   occurs).
   Savings: 1 device `GetLevelDesc` per classified mesh (vehicle opaque, tire,
   glass, building, tree).
   Risk: low.

10. **Cheaper logging gates (one clock read per callback, not per mesh).**
    Anchors: `vehiclePipe.cpp:4408-4415` (`s_meshGate.armed` per opaque mesh),
    `:4190-4203`, `:3924-3937`, `:4368-4378`, `:2546-2554`, `:2744-2745`;
    `buildingPipe.cpp:4024`/`bld_material.cpp:356`, `:4324`,
    `:4318`, `:4487`, `:4623`; `vehicle_state.cpp:323-326`; `treeWind.cpp:520`,
    `:686`, `:953`, `:1045`; `diagnostics.cpp:1551-1591`.
    Fix: hoist a single `GetTickCount` per callback entry and pass it to the
    gates (or only call the gate when `g_diagLevel < 2` and the process
    FIRST-receipt budget is not yet exhausted for that class; after the first
    8 receipts a per-class gate only needs the tick when `changed` is true).
    Also skip the `dbglog_throttle` calls for `bld_entity`/`tree_state`/
    `wvp_*`/`pbr_ambient_src` when the diagnostic level is 2.
    Savings: removes several `GetTickCount` + FNV hashes per opaque mesh and
    per building/tree mesh.
    Risk: low.

11. **`pipeForceCullMode` fast path device read** (`pipeline_state.cpp:954-964`):
    the 3-slot shadow fast path validates L3 with a device `GetRenderState`
    per call. The shadow is only invalidated by our own raw writers (epoch bump)
    and device reset (`PipeStateSyncDevice`), so a shadow hit at a live epoch
    can skip the device read, or hoist the check to once per frame/atomic.
    Savings: 1 device COM call per building/vehicle atomic. Risk: medium
    (foreign raw writers outside our tracked epoch exist — the read is the
    safety net; verify before removing).

12. **`pipeline_transform` per-atomic sanity math** (`pipeline_transform.cpp:686-700`,
    `:639`, `:711`): the WVP singular/max-abs check and both `dbglog_throttle`
    calls run per atomic. Gate the sanity matrix cost behind `g_diagLevel < 2`
    or only run the full singular check when `pipeXfFinite` fails or on a
    sampled interval; remove the duplicate `wvp_tcache`/`wvp_transform` gate
    hashing by hoisting one tick per callback. Savings: modest per-atomic CPU.
    Risk: low (the non-finite guard at :667 stays).

13. **Legacy Env callback (`vehiclePipe.cpp:4650-4853`)** if `CAR_ENV` is used:
    route s1/s2 through a per-callback texture dedupe (currently `pipeSetTexture`
    every atomic at :4704-4705), restore samplers once per atomic, and add the
    `pbrConstReuse` light block. Savings: 10 `GetSamplerState` + 10
    `SetSamplerState` + 2 texture binds + 3 constant uploads per atomic.
    Risk: low.

---

## 4. Skipped / not exercised in this run

- `stateTxnBegin/End` / `ShadowContract_RunEx` (`state_txn.cpp`,
  `shadowContract.cpp:701-789`): the run log says `shadowContractEnable=0`, so
  the LegacySync hooks are the active path. The StateTxn path's cost is still
  quantified above for when the contract is enabled.
- `bld_shadow` capture: gated behind `dbglog_throttle` (23 device reads only
  when due) — no action needed beyond the gate cost noted in item 10.
- `pipeline_ambient` per-frame building update (`buildingPipe.cpp:545-574`):
  once per frame, not a hot path.
- PostFX / mirror passes were out of this lane's read scope; log shows
  `MirrorPass` 71 lines / 8.8 KB (bounded).
- No profiler/ETW measurement was run; all savings are call-count based.

Fix type: audit | Duration: 2026-12-26T02:16Z-2026-12-26T02:24Z | Files: docs/reports/draw-hotpath-audit.md
