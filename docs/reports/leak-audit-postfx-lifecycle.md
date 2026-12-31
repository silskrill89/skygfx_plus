# Leak / backend hardening audit — postfx lifecycle / guard backend

Scope (write): `src/render/postfx_reset.cpp`, `src/render/postfx_newfx.cpp`,
`src/render/postfx_state.cpp`, `src/render/postfx_guard.cpp`.
Read-only contract inspection: `postfx.cpp`, `postfx_fx_passes.cpp`,
`postfx_utils.cpp`, `zstate.cpp/h`, `statecontract.cpp`, `debugmenu_ui.cpp`.

## Findings and fixes

### 1. Fix — scissor restore clobbered the callers' own scissor restore (`postfx_newfx.cpp`)
`FxProfileFullscreenPass` saved the scissor enable/rect in a single static slot
and `FxRestoreDepthState` replayed it unconditionally. Both callers
(`FxPassToRT`, `FxFramePass`) already save/disable/restore the scissor
themselves around the profile call and restore their pre-pass enable/rect
*before* calling `FxRestoreDepthState`. The profile captured the already-
disabled state (`FALSE`) that the caller had just set, so the final
`FxRestoreScissor` turned a pre-pass **enabled** scissor back off for the rest
of the frame (unrestored device/render state).

Fix: `FxSaveAndDisableScissor` now snapshots/owns a restore only when it
actually finds `D3DRS_SCISSORTESTENABLE != FALSE` and disables it. When the
scissor is already off (the caller-owned case) it records nothing and
`FxRestoreScissor` is a no-op, so the caller's restore sticks. When the profile
does disable an enabled scissor it still restores rect + enable after the pass.

### 2. Fix — uninitialized `FxDepthState` read under `legacyFaithful` (`postfx_newfx.cpp`)
In the `zstate.h` build, `FxSaveDepthState` delegates to `ZState_Save`, which
returns immediately under `legacyFaithful` (zstate.cpp W13) without writing the
out struct. `FxRestoreDepthState` then read `d->zfunc` from the caller's
uninitialized stack `FxDepthState` for the live readback/drift receipt (UB and
garbage `[FxState]` drift logs), while `ZState_Restore` itself was a no-op.

Fix: `FxSaveDepthState` seeds the D3D9 defaults (`zen=TRUE, zfunc=LESSEQUAL,
zwrite=TRUE`) before `ZState_Save`; `FxRestoreDepthState` restores the scissor
and then returns early when `config->legacyFaithful != 0` (no Z write happens
under that gate, so no readback/receipt). `legacyFaithful=0` path is unchanged.

### 3. Fix — scratch RT create/get-surface failure-path leak hardening (`postfx_newfx.cpp`)
`FxCreateRT`:
- after a failed float `CreateTexture` before the A8R8G8B8 fallback, a stale
  non-NULL `*tex` (non-conforming output) could be overwritten by the retry and
  orphaned; it is now released/NULLed first.
- on final `CreateTexture` failure any non-NULL `*tex`/`*surf` is released
  before clearing.
- on `GetSurfaceLevel` failure a non-NULL `*surf` is now released before being
  cleared (previously only `*tex` was released and `*surf` was NULLed blindly).

Healthy-driver behavior is identical (all these outputs are NULL on success).

### 4. Fix — viewport/scissor capture failure replay (`postfx_guard.cpp`)
`guardedClearRTAndRestore` checked neither `GetViewport` nor
`GetRenderState(SCISSORTESTENABLE)`, then unconditionally replayed the
(possibly uninitialized / defaulted) stack values into `SetViewport` /
`SetRenderState`. `oldVP` is now tracked with `haveVP` and the scissor enable
with `haveScissorEnable`; each is restored only when captured successfully.
RT/DS references were already balanced on every path (including the
GetRenderTarget-skip path) — confirmed, unchanged.

### 5. Fix — early-reset-arm WM_TIMER could leak for process lifetime (`postfx_reset.cpp`)
If `d3d9device` exists but the vtable check keeps failing,
`DeviceResetArmTimerProc` never killed its 10 ms `SetTimer`, leaving a live
timer (and repeated VirtualQuery polls) forever. Added a bounded attempt cap
(3000 attempts ≈ 30 s) after which the timer is killed and a single
`[PostFX] Reset hook early-arm timer gave up...` receipt is emitted. Healthy
arming kills the timer on the first successful install exactly as before;
`ColourFilter_switch` still calls `EnsureDeviceResetHook` every frame as the
safety net.

## Audited, no change required
- **Reset hook refcounts (`postfx_reset.cpp`)** — stillbound probe takes
  `GetTexture`/`GetRenderTarget(0)`/`GetDepthStencilSurface` refs and releases
  each immediately (probe-only, no unbind). `EnsureDeviceResetHook` patches the
  vtable slot under SEH + VirtualQuery(exec) check and restores page protection.
  `OnDeviceReset` receipt counts + guard-state drain (zeroed only when
  `g_inGuardedIm2DPass == 0`) are balanced.
- **FX shader latches (`postfx_newfx.cpp`)** — `FxResetShaderLatches` Releases
  all 13 cached `IDirect3DPixelShader9` handles before NULLing and resets the
  one-shot latch; `FxLoadShaders` is the only loader and is latch-guarded.
- **DOF / bloom RT pairs (`postfx_newfx.cpp`)** — `FxEnsureDofRTs` and
  `FxEnsureBloomRTs` release the whole set on any partial-create failure and on
  mip/size change; `ReleaseFxScratchResources` (called from
  `ReleaseDefaultPoolResources`) releases both DOF and bloom texture+surface
  pairs (matching the ref counts from `CreateTexture` + `GetSurfaceLevel`) and
  zeroes sizes/mip count. No double-release path found.
- **SEH guard depth (`postfx_guard.cpp`)** — every `g_inGuardedIm2DPass`
  increment/`g_guardDepth` increment has matching restore/decrement after the
  `__try/__except` (no early `return` inside a guarded frame); `guardedCreateRTTexture`,
  `guardedCreateCameraTexture`, `guardedCameraSwap`, `cameraScope*` balanced.
  `guardedClearRTAndRestore` restores RT/DS/scissor/viewport on both the normal
  and fault paths and releases `oldRT`/`oldDS` after the restore.
- **CameraScope (`postfx_guard.cpp`)** — `cameraScopeEnd` idempotent (`active`
  cleared before guarded block); failed `cameraScopeBind` retries once on the
  previous raster and disables the scope so callers skip dependent draws.
- **State hooks (`postfx_state.cpp`)** — no device resource owned; the
  `Im2dSetPixelShader_hook` pass-through (override NULL -> game's requested PS)
  and color/alpha modulation hooks are intact. No changes made.
- **ImGui recreate (`postfx_reset.cpp`)** — `UI_ImGuiInvalidateDeviceObjects`
  before reset (inside `OnDeviceReset`) and `UI_ImGuiCreateDeviceObjects`
  after a successful Reset under `UI_ImGuiIsInitialized()`; both SEH-contained
  in the hook.

## Out-of-scope observation (not changed)
- `postfx_fx_passes.cpp` `FxPassToRT`/`FxFramePass` also call
  `dev->GetViewport(&oldVP)` unchecked and replay `oldVP` unconditionally;
  same capture-flag hardening as finding 4 would apply, but the file is
  outside this lane's write scope.
- `postfx_fx_helpers.cpp` `FxPostSurfaceMax` acquires `CreateOffscreenPlainSurface`
  and releases `sys` after the SEH catch (balanced), and on `__leave` after
  `LockRect` does not unlock the rect before `sys->Release()` (Release destroys
  the surface, so no lasting leak) — outside write scope.

## Validation
Command: `python tools/fast_build.py --fastest`
- Run 1 (06:49:26Z): exit code 1 — concurrent-lane build/lock race. Errors verbatim (selected):
  - `texdb_detail.cpp(111,6): error C2065: 'stochasticViews': undeclared identifier` (and 112-116) — another lane's in-progress file, out of scope.
  - `btSubSimplexConvexCast.cpp(1,1): error C1083: Cannot open compiler generated file: '...\build\obj\Release\btSubSimplexConvexCast.obj': Permission denied`
  - `error FTK1011: could not create the new file tracking log file: ...\build\obj\Release\skygfx.tlog\CL.read.1.tlog. The file exists.`
  - `error MSB6003: The specified task executable "CL.exe" could not be run. ... used by another process.`
  No errors in any of the four in-scope files.
- Run 2 (06:52:31Z, retry after concurrent lane settled): exit code 0;
  98 shaders up-to-date, 0 failed; MSBuild 4.06s; deployed
  `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,889,728 bytes** (verified on disk).

Fix type: leak-hardening | Duration: 2026-12-24T06:48:30Z-2026-12-24T06:52:31Z | Files: src/render/postfx_newfx.cpp, src/render/postfx_guard.cpp, src/render/postfx_reset.cpp, docs/reports/leak-audit-postfx-lifecycle.md
