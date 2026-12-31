# Leak / fault-cleanup audit — state core (`state_txn`, `state_sync`, `pipeline_state`, `statecontract`)

Date: 2026-12-25 (23:45–23:59 UTC)
Write scope: `src/render/state_txn.cpp`, `src/render/state_sync.cpp`,
`src/render/pipeline_state.cpp`, `src/render/statecontract.cpp`,
`src/render/statecontract.h` (none), this report.
No edits to shadowContract/shadows/state_profiles/sunShadow/postfx/sprite/water/
foliage/menu/buildingPipe/main_scene. Build green, first attempt, no retries.

Result: **3 provable in-scope hardening fixes in `state_txn.cpp` and 1 guard
fix + 3 null-out guards in `pipeline_state.cpp`; `state_sync.cpp`,
`statecontract.cpp` and `statecontract.h` unchanged.**

## 1. Fixes

### F1 — COM state-block reference could leak on a faulting Apply / Capture (`state_txn.cpp`)
`stateTxnEnd` cleared `txn.block`, unregistered it, then ran `block->Apply()` and
`block->Release()` with no fault fence. The caller (`shadowContract.cpp`) wraps
`stateTxnEnd` in `__try/__except`, so if `Apply()` raised, the pointer was already
gone from both `txn.block` and `s_liveBlock[]` and the DEFAULT-pool
`IDirect3DStateBlock9` reference leaked for the rest of the process (and stays
alive across a device Reset). Symmetrically, `stateTxnBeginBlock` called
`txn.block->Capture()` unguarded (fault between `CreateStateBlock` success and
registration lost the reference), and `StateContract_ReleaseDeviceBlocks`
released `txn->block` before clearing the owner field, so a faulting `Release`
left `txn->block` dangling for `stateTxnEnd` to double-release, and one fault
abandoned every remaining block before `Reset`.

Fix (`state_txn.cpp`, three small helpers + call sites):
- `scBlockApplyGuarded()` — `Apply()` inside `__try`, `Release()` in `__finally`
  so the reference is released on success, failed HRESULT **and** on a fault
  propagating to the caller's SEH fence. `stateTxnEnd` uses it.
- `scBlockCaptureGuarded()` — `Capture()` inside `__try/__except`; a fault is
  converted to a failed capture. `stateTxnBeginBlock` uses it, clears
  `txn.block` **before** the guarded `Release`, and also requires `txn.block`
  non-NULL after a successful `CreateStateBlock`.
- `scBlockReleaseGuarded()` — per-block `__try/__except` Release with one
  `dbglog_first` receipt. `StateContract_ReleaseDeviceBlocks` clears
  `s_liveBlock[i]` and `txn->block` before calling it, so a fault can never
  leave a double-release pointer and cannot abandon the remaining blocks.
Normal (non-fault) behaviour and all receipt text are unchanged.

### F2 — Stale extended side-table entry keyed on the txn's stack address (`state_txn.cpp`)
The Q52 extended save/restore table `s_extTxns[]` is keyed by `const StateTxn *`
(usually a stack address). `stateTxnBeginCapture`, `stateTxnBeginBlock` and every
base-only profile call `scCapture(..., SP_COUNT, ...)`, where `scExtCapture`
returned immediately on `owned == 0` **without** clearing an existing entry for
that address. If a previous `stateTxnEnd` faulted before its trailing
`scExtRelease(&txn)` (its caller SEH fence in `shadowContract.cpp` then continues),
a later txn at the same stack address would find the stale entry in
`scExtFind(&txn)` and restore the old span's extended stencil/bias values into
live state (and report extended restore ops for a txn that captured none).

Fix:
- `scCapture` now calls `scExtRelease(&txn)` unconditionally right after the
  struct is memset, so no stale entry for this address can be adopted by any
  Begin/BeginCapture/BeginBlock (including the mask-0 path).
- `stateTxnEnd` snapshots the entry into a local `ScExtBlock extBlk` and releases
  the side-table slot **before** any restore/flush/device call; the rest of the
  function reads the local snapshot. A fault mid-End can no longer leave a stale
  entry behind. `extBlk` is only used when `extMask != 0`, so the default-row
  path issues no extra API calls and no receipt text changes
  (`rollback=14 keys=14` preserved; extended columns still not counted).

### F3 — Raw-slot read guard exceeds the RW desired[]/applied[] array (`pipeline_state.cpp`)
`PIPE_RS_STATES_MAX` was `256`, but RW 3.6's `applied[]` (`0xC98E88`, stride 4)
and `desired[]` (`0xC991D0`, stride 8) cover states `0..209`
(`0xC991D0 - 0xC98E88 == 210 * 4`; D3D9's last id is `D3DRS_BLENDOPALPHA=209`,
the same bound `state_txn.cpp` uses via `kScRsStatesMax`). An index `210..255`
would read past `applied[]` into `desired[]`/foreign `.data` through the SEH
reader. No current caller reaches it (tracked states top out at
`D3DRS_BLENDOP=171`), so this is a guard-correctness fix with zero behaviour
change: bound tightened to `210` with the array-range derivation in the comment.

### F4 — Null out-param guards (`pipeline_state.cpp`, `state_txn.cpp`)
- `pipeRwTwinValue()` (exported in `pipeline_state.h`, called from `state_sync.cpp`)
  dereferenced `rwState`/`rwValue` unconditionally; now returns `false` on a null
  out-param.
- `PipeStateRawRead()` / `PipeStateDesiredRead()` / `PipeStateAppliedRead()` and
  `scRawRead()` wrote `*out = 0xFFFFFFFFu` in their guard/handler paths, so a null
  `out` would fault inside the SEH handler; each now returns `false` on null.

## 2. Audited — no change required

| Area | Verification | Verdict |
|------|--------------|---------|
| **Extended columns / SC_COUNT** | `SC_COUNT==32`, `SC_BASE_COUNT==14`; `scExtOwnedMask` mirrors `kScExtendedOwned` (15..28) + `kScRuntimeOwned` (30/31) exactly; `1u<<31` legal unsigned; `s_extL3FallbackLogged` DWORD; `ScTxnBaseArraysStayBase` typedef keeps `l1/l2/l3/l3Valid` base-sized; loops bounded `SC_BASE_COUNT..SC_COUNT`. | Clean |
| **Masked extended save/restore** | `scExtCapture` sets a mask bit only after all layers of that column are captured; restore loops skip non-mask columns; L1 written only where `kScL1` has a twin (bias 30/31 no twin); `kScD3D[29]`/`[14]` `FORCE_DWORD` cannot be masked; `stateTxnEnd` ext writes are not counted in `restored` (receipt `rollback=14 keys=14` preserved). | Clean (F2 fixed) |
| **`stateTxnEnd` block-apply desired resync** | `scResyncDesiredFromDevice` loops D3D states 0..209, reads `desired[]` via SEH (`0xC991D0 + s*8`), queues device value via `RwD3D9SetRenderState` when differing/unreadable and commits with one flush; state where `desired == device` is already `applied == desired` because End flushes before Apply. | Sound |
| **L1 stencil twins 16–23, 28 after block Apply** | `stateContractSyncExtendedCacheFromDevice` only writes L1 where `pipeRwTwinValue` has a confirmed mapping (today `STENCILENABLE` only). The remaining rw stencil enum domain is unverified (state-sync-extended-audit §4.2) and adding them to `s_rwTwins` would change live `SP_ShadowVolume` profile-apply L1 writes; moreover the whole CE-01 block leg is unreachable (`stateTxnBeginBlock` has 0 callers, `txn.block` always NULL). | Residual, not changed |
| **`stateContractSyncDeviceFromCache` / `CacheFromDevice`** | Both base-only (`SC_BASE_COUNT`); `DeviceFromCache` has 0 callers and stays unextended by design (§6 of the extended audit). Its `DWORD v = 0` seed before the void `RwD3D9GetRenderState` is dead-path (base D3D states all valid; no HRESULT to test). | Dead by design, not changed |
| **External epoch pins** | `buildingPipe.cpp` `s_alphaBlockPin` and `main_scene.cpp` `s_alphaBlockVerifiedEpoch` share `pipeRawEpoch()`. Wrap reset re-bases to 1; a collision needs 2^32 bumps and an external pin that happened to hold 1. Both TUs are out of write scope. **Follow-up outside this lane:** `buildingPipe.cpp` `pipeForceAlphaBlock`'s 12-state raw `dev->SetRenderState` loop neither bumps the epoch nor updates the L3 shadow slots (a foreign raw write invisible to the pin proofs). | Residual (out of scope) |
| **L3 shadow invalidation** | Dropped via `PipelineState_DropStateBlockCache` (Reset hook + block apply), `pipeApplyWorldBaseline` (frame boundary), `PipeStateSyncDevice` (device-object swap) and `PipeEpochWrapReset` (wrap); all bump the epoch and clear slots; block cache is additionally bound to epoch, seq and device pointer. | Clean |
| **StateBlock desired[] validation** | `StateBlockLive` validates `desired[idx]` (`0xC991D0 + idx*8`, 8-byte stride) against the key for every tracked state (all ids <= 171) and fails toward re-pin on mismatch/unreadable; `KeyFromShadow` requires `valid && epoch == s_pipeRawEpoch`; keys memcmp'd byte-exact; direct-mapped index masked by power-of-two 64. | Clean (F3/F4 hardened) |
| **Receipt caps / flood** | `s_syncReceiptFn/key` cap 64 (base 14+14 + ext 16 <= 64); `StateBlock` hit/miss/skip throttled; `PipeRWReceipt` lifetime cap 8; `StateBlockDesiredReceipt` first 8 lines then throttled; block registry 8 and ext registry 8 overflow logged one-shot; every per-frame log routed through `dbglog_throttle`. No new per-frame logs added (only one `dbglog_first` on the inert block-Release fault). | Clean |
| **Alpha enter/exit balance & Q36 receipts** | All `RwRenderStateGet` out-params pre-seeded; null-device paths skip every device access; L1/L2 restore -> one flush -> pending[] desired/applied proof -> L3 pins order intact; exit re-pins on epoch loss or restored!=pin; pin retired (epoch bump) on non-canonical raw-only hand-back; receipt text unchanged. | Clean |
| **Cull guard / probe / baseline** | 3-slot cull shadow fast path pre-seeded sentinels; probe arrays fixed 11; `snprintf` bounds-checked in both `desTxt/appTxt`; baseline drops both caches before re-pinning; `SkygfxQualityTier` `MAX_PATH` length checked before the 3-byte `.asi`->`.ini` overwrite. | Clean |
| **`statecontract.cpp` / `.h`** | `kScD3D`/`kScL1` size asserts == `SC_COUNT`; `stateD3D`/`stateL1` bounds-checked; `StateContract_CanonicalReset` null-device guarded, base-only; no COM. Header unchanged. | Clean |
| **COM / surface handles** | No `GetTexture`/`GetRenderTarget`/`GetDepthStencilSurface`/Create* surface calls in these 4 TUs; the only COM reference is the `IDirect3DStateBlock9` (F1). No heap allocation; all state file-static POD. | Clean after F1 |

## 3. Validation

Pre-check: `tasklist | grep -i gta_sa` -> `NO_GTA_SA` (game not running).

```
python tools/fast_build.py --fastest
```
- Exit: **0** (first attempt, 0 retries needed)
- Shaders: `0 compiled, 96 up-to-date, 0 failed`
- MSBuild: `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,760,704 bytes)` (3.49s)
- Deploy: `ASI already deployed (2,760,704 bytes - post-build)`
- ASI bytes: **2,760,704**; mtime: **2026-12-25T23:57:38Z**
- Rebuilt objects: `build/obj/Release/state_txn.obj` and
  `build/obj/Release/pipeline_state.obj` both at 2026-12-25T23:57:28Z
  (`state_sync.obj`/`statecontract.obj` unchanged — those TUs were not edited)
- Errors/warnings: none in the edited TUs.

Fix type: leak-hardening | Duration: 2026-12-25T23:45:14Z-2026-12-25T23:58:30Z | Files: src/render/state_txn.cpp, src/render/pipeline_state.cpp, docs/reports/leak-audit-state-core.md
