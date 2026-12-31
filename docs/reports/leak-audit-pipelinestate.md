# Leak / backend hardening audit — `src/render/pipeline_state.cpp`

Date: 2026-12-24 (06:45–06:54 UTC)
Scope: `src/render/pipeline_state.cpp` only (no edits to state_txn/state_sync/statecontract/state_profiles).
Result: **2 provable stale-proof lifetime fixes + 1 shadow-key soundness fix; build green.**

## 1. Audit matrix

| Area | Verification | Verdict |
|------|--------------|---------|
| **L1 rw cache lifetime** | `RwRenderStateSet/Get` only; pre-seeded out-params on every failed-Get path (`pipeEnterAlphaMode`, `pipeEnterCullMode`, `pipeExitAlphaMode` reads). No heap, no stored pointers. | Clean |
| **L2 driver cache lifetime** | `RwD3D9SetRenderState` pending[] / `_rwD3D9RenderStateFlushCache` applied[]-gated. Every readback-verify (`pipeL3Set`) and every raw pin is preceded by `PipeRWFlushAt`; alpha exit uses L1/L2 restore → one flush → optional second commit → L3 pins. | Clean |
| **L3 device shadow slot lifetime** | `s_l3Shadow[256]` direct-indexed, guarded by `idx < PIPE_L3_SLOTS`; slot valid **at the current epoch** is required by `pipeL3Set` fast path and `StateBlockLive`. Reset path drops via `PipeL3ShadowInvalidate` (bump + clear + bounded `[StateCoh]` receipt). | Clean except **wrap** (finding F1) and **device-object swap** (finding F2) |
| **Raw pending/applied interaction** | `StateBlockLive` validates `desired[] == key` (read-only SEH slot reads); a pending desired equal to the key is a same-value flush (no device move), a differing desired fails the block toward re-pin. `pipeL3Set` slow path reads the device only after the flush, so a "live == value" verdict is settled. | Sound |
| **Q36 pending proof / `[StateCoh]` receipts** | `alphaexit` flush at `:1552`, post-flush `desired[]/applied[]` proof block (re-commit once when UNDRAINED), `[StateCoh] alpha-exit restore!=pin` and `[StateCoh] l3 shadow invalidated` unchanged. | Preserved byte-for-byte |
| **Epoch wrap** | `s_pipeRawEpoch` was a plain `unsigned` bump with no wrap handling; a slot/pin/entry recorded at the wrapped value would compare equal after 2^32 bumps. | **F1 (fixed)** |
| **Reset invalidation** | `PipelineState_DropStateBlockCache` clears block cache + L3 shadow + bumps epoch (also clears alpha pin epoch proof); `pipeApplyWorldBaseline` drops both every frame boundary. | Clean |
| **Device-object swap** | Only the block cache checked `s_blockDevice != d3d9device`; L3 shadow slots, `s_alphaPin` epoch proof and `s_cullShadow` were not device-bound. A recreated `IDirect3DDevice9*` (already anticipated by the old comment "Recreated device: nothing recorded against the old one holds") could vouch for the old device's state at the unchanged epoch. | **F2 (fixed)** |
| **Alpha enter/exit pin restore** | Enter fast path requires epoch unchanged + L1 tuple match + L2 raw-only block holds pin snapshot; full path snapshots pre-repair device values pre-seeded; exit compares restore vs pin, bumps epoch when raw-only restore leaves canonical, and re-pins when epoch lost or value differs. The restore-direction case where the flush pushes a value already equal to `applied[]` is covered by the explicit `diff*` pins + epoch bump. | Sound |
| **Probe/cache arrays** | `s_blockCache[64]` power-of-two masked, FNV-1a byte-wise, key compared with `memcmp`; probe arrays fixed size 11; `snprintf` into `desTxt/appTxt[128]` bounds-checked; `s_alphaPin.raw[]` sized from canonical table. | Clean |
| **Null / fault paths** | `pipeL3Set`, `pipeDeviceStateSet`, `pipeForceCullMode`, `pipeEnter/ExitAlphaMode`, `pipeProbeShadowState`, `pipeApplyWorldBaseline` all null-guard `d3d9device`; `PipeStateRawRead` SEH-guarded with sentinel out-value; failed `GetRenderState` falls through to unconditional safe write; failed `RwD3D9GetRenderState` sentinels (`0xFFFFFFFF`) cannot fake matches. | Clean |
| **Leak classes** | No `new`/`malloc`/D3D COM refs/creates in this TU; all state is file-static POD. `iniPath` sized with `MAX_PATH` and length-checked before 3-byte extension overwrite. | No leaks |

## 2. Findings and fixes

### F1 — 32-bit raw epoch wrap reused old proof epochs (provable, fixed)
`s_pipeRawEpoch` wrapped from `0xFFFFFFFF` to `0` with no invalidation, allowing a valid shadow slot / block entry / alpha pin / cull shadow recorded at the wrapped value to compare equal again.
Fix: `pipeRawEpochBump()` (`:108-112`) detects the wrap and calls `PipeEpochWrapReset()` (`:1189-1202`): clears every `s_l3Shadow[i].valid`, calls `StateBlockInvalidate()` (clears cache, bumps seq), retires `s_alphaPin.valid` and `s_cullShadow.valid`, re-bases `s_pipeRawEpoch = 1` (never reuses a pre-wrap epoch), emits one bounded `[StateCoh] raw epoch wrapped` receipt. Normal (non-wrap) path is one increment + one compare.

### F2 — recreated device object did not drop L3 shadow / alpha pin / cull shadow (provable, fixed)
`StateBlockConsult` dropped only `s_blockCache` when `S.blockDevice != d3d9device`. The L3 shadow slots (and the epoch-keyed alpha pin, which is only epoch-compared and not device-bound) survived a device pointer change at the same epoch, so a slot could vouch for the old device's value; the cull shadow fast path could also consult pre-swap recorded values.
Fix: `PipeStateSyncDevice()` (`:1207-1223`) tracks the device pointer in `s_stateDevice` (replacing `s_blockDevice`). First non-null adoption only records the pointer (startup unchanged); a later pointer change clears `s_l3Shadow[]`, invalidates the block cache, retires `s_alphaPin`/`s_cullShadow`, bumps the epoch, and emits one throttled `[StateCoh] device changed ... proofs cleared` receipt. Called at `pipeL3Set` (`:558`), `StateBlockConsult` (`:496`), `PipelineState_DropStateBlockCache` (`:535`), `pipeForceCullMode` (`:936`), `pipeEnterAlphaMode` (`:1270`), `pipeExitAlphaMode` (`:1498`), `pipeApplyWorldBaseline` (`:1791`). Same-device calls are a single pointer compare (normal path unchanged).

### F3 — `StateBlockKeyFromShadow` read a shadow value without checking its epoch (soundness hardening, fixed)
`StateBlockKeyFromShadow` (`:419-420`) used `s_l3Shadow[idx].valid` alone; a slot left `valid` at an older epoch (before any drop path that clears slots) fed its stale value into the key. It was masked downstream by `StateBlockLive`'s epoch check, but the key is also what the 64-entry cache hashes/compares, so the epoch check is now part of the read: `valid && epoch == s_pipeRawEpoch`, else the `0xFFFFFFFF` miss sentinel. Normal path (all slots current epoch) is identical.

### Residual note (out of write scope)
External epoch consumers (`buildingPipe.cpp` `s_alphaBlockPin`, `main_scene.cpp` `s_alphaBlockVerifiedEpoch`) store the same 32-bit `pipeRawEpoch()` value in their own TUs. After an F1 wrap they are re-based to 1 by the main-sequence bump, so a pre-wrap external pin that held exactly epoch 1 and was never refreshed could still collide; that requires a full 2^32-bump session and edits outside this lane's file scope. No action taken here.

## 3. Validation

Command (run after edits, retried through concurrent-lane lock contention):

```
python tools/fast_build.py --fastest
```

Transient attempts (other lanes building in the same tree concurrently):
- Attempt 1: `EXIT=1`
  `ERROR: LINK : fatal error LNK1104: cannot open file 'E:\games\gtasa_skygfx_plus\skygfx.dll' [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]`
- Attempt 2: `EXIT=1`, `WARNING: Output file not found (DLL or ASI)` (post-build/output race with concurrent link)
- Attempt 3: `EXIT=1`, concurrent tlog/obj lock plus another lane's in-flight `src/extras/texdb_detail.cpp` compile errors, e.g.
  `C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Microsoft\VC\v170\Microsoft.CppCommon.targets(787,5): warning MSB6008: Forcing a rebuild of all sources due to an error with the tracking logs. The process cannot access the file 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\skygfx.tlog\CL.read.1.tlog' because it is being used by another process.`
  `C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(111,6): error C2065: 'stochasticViews': undeclared identifier`
  `FileTracker : error FTK1011: could not create the new file tracking log file: C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\skygfx.tlog\CL.read.1.tlog. The file exists.`
  (none of these are in `pipeline_state.cpp`; `build/obj/Release/pipeline_state.obj` was rebuilt clean at 06:49:48Z from the edited source)
- Final attempt: **`EXIT=0`**
  - Shaders: `0 compiled, 98 up-to-date, 0 failed`
  - MSBuild: `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,889,728 bytes)`
  - Deploy: `ASI already deployed (2,889,728 bytes - post-build)`
  - ASI size: **2,889,728 bytes**
  - Errors: none on the final run.

Files changed: `src/render/pipeline_state.cpp`, `docs/reports/leak-audit-pipelinestate.md`.

Fix type: leak-hardening | Duration: 2026-12-24T06:45:39Z-2026-12-24T06:54:00Z | Files: src/render/pipeline_state.cpp, docs/reports/leak-audit-pipelinestate.md
