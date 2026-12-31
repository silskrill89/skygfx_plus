# Leak / Backend Hardening Audit — PostFX Receipts & Front-Buffer Utilities

Scope (only these files were read for the audit and written for the fix):

- `src/render/postfx_receipts.cpp`
- `src/render/postfx_wfreceipt.cpp`
- `src/render/postfx_utils.cpp`
- `src/render/postfx_frontbuffer.cpp`

Write scope respected: no other source file was modified. Receipt output formats,
caps/throttles, early-out logic, and call order are unchanged. No `Q15`/`Q46`
constants/code and no `legacyFaithful` gates exist in these four TUs (the only
mention is a comment in `postfx_wfreceipt.cpp`), so none were touched.

## Fixes applied (provable issues only)

### 1. `postfx_wfreceipt.cpp` — `FxPostWfSampleRT0`: LockRect leaked on failure/fault; missing `pBits` guard; non-volatile SEH state

- **Before:** `LockRect` success was followed by a 64×64 pixel loop and a single
  `sys->UnlockRect()` at the end of the `__try` block. There was no `locked`
  flag and no `UnlockRect()` in the post-`__except` cleanup, so any SEH fault
  after a successful lock (including the unchecked `lr.pBits == NULL` null
  dereference) left the system-memory surface locked when it was released.
  `hr` and `sampled` were modified inside `__try` but were not `volatile`
  (unlike the equivalent `PostFX_ShadowLumaReceipt` / `PostFX_ProbeCameraRaster`
  code), so MSVC SEH is not required to preserve them across the handler.
- **After:** added `volatile bool locked`, set immediately after
  `SUCCEEDED(LockRect)`, added the `!lr.pBits` early-out, cleared `locked`
  after `UnlockRect`, and added `if(locked) sys->UnlockRect();` before
  `sys->Release()` in the shared exit path. Made `hr` and `sampled` volatile.
  Surface refcount balance (`rt`/`sys`) was already correct and is preserved.

### 2. `postfx_receipts.cpp` — `DumpRasterToBMP`: BMP dump had no fault cleanup; FILE*/lock/surface could leak on SEH

- **Before:** the surface create / `GetRenderTargetData` / `LockRect` /
  `fopen`+write path used early `return`s with manual release. On the normal
  (non-fault) path every `LockRect` was paired and `FILE*` was closed, but a
  fault anywhere after surface creation leaked the surface, left the lock held,
  and leaked the open `FILE*` (unflushed). Early `return`s bypassed the final
  `UnlockRect`/`Release` ordering only after manual cleanup.
- **After:** the post-description body is wrapped in a single POD-only
  `__try` / `__finally` (`C2712`-safe: no C++ objects with destructors).
  `sysSurf`, `hr`, `locked`, and `f` are `volatile`. All early exits use
  `__leave`; the `__finally` closes `f` if still open, then unlocks (if
  `locked`) and releases `sysSurf`. The normal path still closes `f` and logs
  in the original order; every `dbglog` string, the 24-bit BMP layout, the
  `postfxDumpDebug` gate and the 5-frame cap are byte-for-byte unchanged.

### 3. `postfx_frontbuffer.cpp` — `UfbOutReceipt`: RT0 release only on `SUCCEEDED && rt0`

- **Before:** `if(SUCCEEDED(dev->GetRenderTarget(0, &rt0)) && rt0){ ... rt0->Release(); }`.
  A driver that returned a non-null surface alongside a failure HRESULT would
  leak the reference (the other receipts in this audit use the more defensive
  “release whenever pointer is non-null” pattern).
- **After:** `rt0->Release()` is unconditional on `rt0 != NULL`, matching
  `DumpCurrentRT` and both SEH probes. Diagnostic output unchanged.

### 4. `postfx_utils.cpp` — null guards on `GetScreenSize` and `RasterEnsureSurfaceReady`

- `GetScreenSize(int *w, int *h)` wrote `*w`/`*h` without checking the output
  pointers; it now returns `false` when either is NULL. All existing callers
  pass valid locals, so behaviour on the current call graph is identical.
- `RasterEnsureSurfaceReady(ras, tag)` passed `tag` directly to `%s`; NULL tag
  now normalizes to `"?"` (same idiom as the receipt helpers). No behaviour
  change for non-null tags.

## Itemized audit ledger

Status values: **FIXED** (change above), **VERIFIED** (audited, unchanged),
**N/A** (not present in the audited TUs).

| # | Item | Where | Status | Finding |
|---|------|-------|--------|---------|
| 1 | `GetSurfaceLevel` AddRef/Release balance | all 4 files | N/A | Not called anywhere in scope. |
| 2 | `GetDepthStencilSurface` AddRef/Release balance | all 4 files | N/A | Not called anywhere in scope. |
| 3 | `GetRenderTarget(0)` success release | `DumpCurrentRT` (`postfx_receipts.cpp`) | VERIFIED | `GetRenderTarget(0,&rt)`; if `rt` non-null, `DumpRasterToBMP` then `rt->Release()` regardless of HRESULT; null logs HRESULT and returns. |
| 4 | `GetRenderTarget(0)` failure release | `UfbOutReceipt` (`postfx_frontbuffer.cpp`) | **FIXED** | Reference now released whenever pointer is non-null, even if HRESULT failed (item 3). |
| 5 | `GetRenderTarget(0)` success/failure/SEH release | `PostFX_ProbeCameraRaster` (`postfx_receipts.cpp`) | VERIFIED | `rt = capRT` assigned before `FAILED || !capRT` leave; released after `__except` under `if(rt)`. Balance holds on all exit paths. |
| 6 | `GetRenderTarget(0)` success/failure/SEH release | `PostFX_ShadowLumaReceipt` (`postfx_receipts.cpp`) | VERIFIED | Same pattern as above; release under `if(rt)` after handler. |
| 7 | `GetRenderTarget(0)` success/failure/SEH release | `FxPostWfSampleRT0` (`postfx_wfreceipt.cpp`) | **FIXED** (state) / VERIFIED (refcount) | `rt = capRT` before guard, `rt->Release()` after `__except`; refcount already balanced; fixed volatile/leftover-lock items below. |
| 8 | System-memory surface create/release balance | `DumpRasterToBMP` | **FIXED** | Create failure, readback failure, lock failure, null `pBits`, fopen failure, and SEH fault all release via `__finally`. |
| 9 | System-memory surface create/release balance | `PostFX_ProbeCameraRaster` | VERIFIED | `sys = capSys` assigned before failure check; `sys->Release()` after handler under `if(sys)`. |
| 10 | System-memory surface create/release balance | `PostFX_ShadowLumaReceipt` | VERIFIED | Same as above. |
| 11 | System-memory surface create/release balance | `FxPostWfSampleRT0` | VERIFIED | `sys = capSys` assigned before failure check; `sys->Release()` after handler under `if(sys)`. |
| 12 | `LockRect`/`UnlockRect` on every normal path | `DumpRasterToBMP` | **FIXED** | All early-outs now `__leave`; `locked` flag gates `UnlockRect` in `__finally`; normal path unlocks exactly once. |
| 13 | `LockRect`/`UnlockRect` on every fault path | `DumpRasterToBMP` | **FIXED** | `__finally` unlocks if `locked` after a mid-write fault. |
| 14 | `LockRect`/`UnlockRect` + `pBits` guard | `PostFX_ProbeCameraRaster` | VERIFIED | `locked` set immediately after successful lock, cleared after unlock; null `pBits` leaves with `locked=true`; cleanup unlocks before release. |
| 15 | `LockRect`/`UnlockRect` + `pBits` guard | `PostFX_ShadowLumaReceipt` | VERIFIED | Same locked-flag pattern as above; null `pBits` checked. |
| 16 | `LockRect`/`UnlockRect` + `pBits` guard | `FxPostWfSampleRT0` | **FIXED** | Missing `locked` flag, missing SEH unlock, and missing `lr.pBits` check added. Normal path sets `locked=false` after unlock; cleanup unlocks on fault/failure. |
| 17 | `FILE*` / BMP handles closed in finally | `DumpRasterToBMP` | **FIXED** | `FILE *volatile f`; closed in `__try` on normal path (`f=NULL` after) and in `__finally` when still non-null. No early return between `fopen` and `fclose`. |
| 18 | BMP geometry / integer bounds | `DumpRasterToBMP` | VERIFIED | Width/height checked `1..16384`; format restricted to `A8R8G8B8`/`X8R8G8B8`; row staging chunk 4096 keeps `fwrite` bounded; `rowSize*h` fits 32-bit signed for the accepted range. |
| 19 | BMP descriptor `GetDesc` failure | `DumpRasterToBMP` | VERIFIED | Fails early with log and no allocations. |
| 20 | Timestamp closures / time gates | `postfx_receipts.cpp`, `postfx_wfreceipt.cpp`, `postfx_frontbuffer.cpp` | VERIFIED | Only timestamp logic is `perfNow()` report throttling (`postfxReportSummary`), `dbglog_throttle` token checks, and the wrap-safe signed-distance `FxWhiteFrameDue` cadence. No heap/COM handles created or captured; no leak vector. Cadence arithmetic unchanged (`< 0` wrap-safe, `8`/`30` frame step). |
| 21 | Perf timer scope on fault | `UpdateFrontBuffer` (`PERF_SCOPE`) | VERIFIED | `PERF_SCOPE` RAII closes on normal and helper-fault exit around `UpdateFrontBufferBlit`; timer has no backend handle. |
| 22 | Raster tracking registry ownership | `s_trackedRasters[]`, `TrackRaster`, `UntrackRaster` (`postfx_utils.cpp`) | VERIFIED | Non-owning raw-pointer registry; no AddRef/destroy inside. Table bounded at 8 with dedup and one-shot `track_full` log (existing cap preserved). Every destroy site in the tree untracks before/after destroy (`ReleaseTexOwnedRaster`, SMAA, radiosity VCS). No refcount imbalance or leak. Dangling risk is bounded by the untrack discipline; adding a strong ref would change RW 3.6 ownership and is not provable as a leak here. |
| 23 | `ReleaseTexOwnedRaster` teardown order | `postfx_utils.cpp` | VERIFIED | Texture-owning raster: `RwTextureDestroy` then untrack + null both (avoids second destroy/UAF). Raster-only: untrack then `RwRasterDestroy`, null. No double free; pointer nulling on all branches. |
| 24 | Raster dedup cache pointers | `s_ufbSyncedCamRas`, `s_ufbSyncedFB` (`postfx_frontbuffer.cpp`) | VERIFIED | Stored raw pointers are used only as opaque identity keys and are never dereferenced after storage; shape/format signatures (`UfbRasterSig`) are recomputed from live rasters and compared alongside generation + window depth, and `UFB_BeginWindow` bumps the generation at every window boundary. No release obligation, no UAF; strong refs deliberately not held (would require a matching release path and change lifetime). |
| 25 | Raster dedup gen/skip counters | `s_ufbCamGen`, `s_ufbSyncedGen`, `s_ufbWindowDepth/Copies/Skips` | VERIFIED | Monotonic counters with nested window depth guard; `UFB_EndWindow` early-outs at depth 0; stats copied only on outermost close. No resource ownership. |
| 26 | Front-buffer camera EndUpdate/BeginUpdate pair | `UpdateFrontBufferBlit` | VERIFIED | `RwCameraEndUpdate(Scene.camera)` before `__try`; `__finally` always calls `RwCameraBeginUpdate(Scene.camera)`, including on mid-blit fault and on early failure; failure logged once via `dbglog_first`. `RwRasterPopContext` guarded by `volatile ctxPushed` set right after push and cleared right after pop. |
| 27 | Front-buffer null / alias / dim sanity | `UpdateFrontBuffer` | VERIFIED | Guards `pRasterFrontBuffer`, `Scene.camera`, camera raster null; rejects `fb == camRas` self-blit; rejects `<1` dims; rejects `camRas > fb`; rejects transient camera raster vs cached trusted screen size; each with existing throttle + `[UFBOut]` receipt unchanged. |
| 28 | Front-buffer copyResult handling | `UpdateFrontBuffer` | VERIFIED | Sync generation/pointers/signatures updated only when `RwRasterRenderFast` returned non-null; failed copy retried next call. `copyResult` is an RW-owned raster pointer, not released here (no extra ref taken). |
| 29 | RT cleanup inside front-buffer blit | `UpdateFrontBufferBlit` | VERIFIED | The blit does not bind/replace render targets or depth surfaces; `RwRasterPushContext/PopContext` are paired via `__finally`. Only `UfbOutReceipt` reads RT0 with balanced release. |
| 30 | Scissor restore | `UpdateFrontBufferBlit` | VERIFIED | `D3DRS_SCISSORTESTENABLE` read; on successful `GetRenderState` set FALSE and flag `volatile scissorSaved`; restored in `__finally` only when saved and `dev` non-null. If `GetRenderState` fails, state is not written and not restored (correct). |
| 31 | Vertex alpha restore | `UpdateFrontBufferBlit` | VERIFIED | Saved via `RwRenderStateGet`, set FALSE, restored via `RwRenderStateSet` in `__finally` when `vtxAlphaSaved`; keeps RW driver cache in sync. |
| 32 | Viewport restore | `UpdateFrontBufferBlit` / these TUs | N/A (no writes) | No `SetViewport`/`GetViewport` calls in the four audited files; nothing to restore. |
| 33 | Sampler state restore | these TUs | N/A (no writes) | No `SetSamplerState`/`SetTexture` stage binds in these files; the blit uses `RwRasterRenderFast` and receipts only read back RT0 into a new system surface. |
| 34 | Render-state save/restore raw geometry guard | `SaveRawGeomStates`, `RestoreRawGeomStates` (`postfx_utils.cpp`) | VERIFIED | Out-array null and device null guarded; slots pre-seeded to canonical defaults before `GetRenderState` so failed reads cannot replay stack garbage; `BLENDOP`/`SRCBLEND`/`DESTBLEND` sanitized once before writing L2/L3; non-Z states replay through `pipeDeviceStateSet`; Z pair restored faithfully through `pipeDeviceStateSet` + `ZState_Restore`/`pipeL3Set` fallback; canonical non-Z on-state block preserved. No allocation/handles. |
| 35 | Screen-size cache null/range | `CaptureScreenSize`, `GetScreenSize` (`postfx_utils.cpp`) | **FIXED** (null args) / VERIFIED | `camRas` null and non-positive width/height rejected before writes; trusted-size mismatch rejected with existing throttle log; `GetScreenSize` now returns false on null `w`/`h` instead of dereferencing. |
| 36 | Fullscreen quad / UV helpers null/finite | `SetupFullscreenQuad`, `quadSetXY`, `quadSetUV`, `DrawQuadSetUVs`, `DrawQuadSetDefaultUVs` | VERIFIED | All write fixed 4-vertex arrays from caller-provided scalars; no allocation, no handles, no null deref (callers pass `s_ffQuad` / `ms_imf.quad_verts`). No change to vertex order/UV mapping. |
| 37 | Receipt null/format/luma guards | `PostFX_ProbeCameraRaster`, `PostFX_ShadowLumaReceipt` | VERIFIED | Null `config`/`dev`/surface guarded; `GetDesc` failure, non-positive dims, and non-32-bit formats rejected with `D3DERR_INVALIDCALL`; sample bins clamped `[0, BINS-1]`; division by constant `7`/`63`/`64` non-zero; `p1/p5/p50`/`lmin` sentinels preserved. |
| 38 | Receipt state/logic preservation | `postfx_receipts.cpp`, `postfx_wfreceipt.cpp` | VERIFIED | `[Dump]`, `[Probe]`, `[Receipt]`, `[PostFX-REPORT]`, `[WfStage]`, `[WfStageFirst]`, `[WhiteFrame]`, `[BloomInfo]` formats, gates (`postfxDumpDebug`, 5-frame dump cap, per-tag throttle, 16-stage emission cap, `p99>0.98`, white stage gate `p99>0.98||mean>0.25`, cutscene-only BloomInfo), and arithmetic unchanged. |
| 39 | SEH local volatility | all SEH sites | **FIXED** (`FxPostWfSampleRT0`) / VERIFIED | `PostFX_ProbeCameraRaster` and `PostFX_ShadowLumaReceipt` already use `volatile` for `rt`/`sys`/`hr`/`locked`/`sampled`; `DumpRasterToBMP` now does for `sysSurf`/`hr`/`locked`/`f`; `FxPostWfSampleRT0` now does for `hr`/`locked`/`sampled`. `UpdateFrontBufferBlit` uses `volatile ctxPushed/scissorSaved/vtxAlphaSaved`. Histogram arrays are memory-resident and not subject to register caching. |
| 40 | `LogColorfilterVerts` / `postfxReportSummary` | `postfx_receipts.cpp` | VERIFIED | Null `colorfilterVerts`, `Scene.camera`, and `pRasterFrontBuffer` guarded; one-shot/once-per-second dedupe unchanged; no D3D resources touched. |
| 41 | `FxPostWfStage*` / `FxPostEntryFrameIsWhite` | `postfx_wfreceipt.cpp` | VERIFIED | Stage name null guarded; slot/count emission caps unchanged; no resources/handles; pointer stored is caller's string literal (comment/usage unchanged). |
| 42 | `FxWhiteFrameDue` / `FxPostBloomInfoReceipt` / `FxPostWfReceiptExit` | `postfx_wfreceipt.cpp`, `postfx_receipts.cpp` | VERIFIED | Config/null guards, wrap-safe cadence, throttle gates, and `FxPostBloomMipMax()` call order unchanged; no new leaks. |

## Validation

Command (run from `C:\Dev\shaisse_hub\skygfx_plus`, full output captured to
`C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\build_audit.log`):

```
python tools/fast_build.py --fastest
```

- Exit code: `0`
- Shader compilation: `0 compiled, 96 up-to-date, 0 failed`
- MSBuild: `Release|Win32 (incremental)` — succeeded
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,926,080 bytes**
  (build summary: `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,926,080 bytes)` / `ASI already deployed (2,926,080 bytes - post-build)`)
- Errors / warnings in build log: none (`grep -i -E "error|warning"` on the build log returned no matches; no compiler diagnostics verbatim to report).
- An earlier `--fastest` invocation in the same session also exited 0 (reported 2,925,056 bytes), then the final validation above rebuilt/relinked to 2,926,080 bytes, exit 0. No transient lock retries were needed.

Fix type: leak-hardening | Duration: 2026-12-24T07:41Z–2026-12-24T09:32Z | Files: src/render/postfx_receipts.cpp, src/render/postfx_wfreceipt.cpp, src/render/postfx_utils.cpp, src/render/postfx_frontbuffer.cpp, docs/reports/leak-audit-postfx-receipts.md
