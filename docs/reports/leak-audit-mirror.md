# Leak / backend hardening audit — mirror composite path

Scope: `src/render/mirrorPass.cpp`, `mirror_state.cpp`, `mirror_spans.cpp`,
`mirror_gate.cpp`. Read-only audit of the surrounding contracts
(`mirror_internal.h`, `mirrorPass.h`, `pipeline_state.cpp`,
`postfx_utils.cpp`) — not edited.

## Findings and fixes

### 1. Fix — COM reference leak on the orig-call fault path (`mirrorPass.cpp`, `mirror_spans.cpp`)
The one-shot blit receipt calls `GetVertexShader`/`GetPixelShader`/`GetTexture(0)`,
each of which AddRefs the returned handle. The orig-call `__finally` balanced the
depth and cull spans on `AbnormalTermination()` but deliberately skipped the
release ("leak once on a fault path by design"). Because `s_blitReceiptDone` is
already latched, the three COM references leaked for the rest of the process —
and the state-receipt slot keyed on the per-invocation stack `MirrorDepthSnap`
was left open (`MirrorState_ReceiptEnd` was not called on that path).

Fix: new `MirrorPass_FaultExit()` (`mirror_spans.cpp`, local declaration in
`mirrorPass.cpp` — `mirror_internal.h` is outside write scope). It:
- releases `staleVS`/`stalePS`/`staleS0` first through
  `MirrorPass_ReleaseCaptureGuarded()` (slot cleared before `Release`, own SEH
  so a faulting `Release` neither double-releases nor terminates unwind),
- then runs the same balance as `MirrorPass_SpanExit` (leave-FFP force, depth
  End, cull re-assert, receipt End) inside its own `__try/__except`.

Normal (non-fault) paths still run `MirrorPass_SpanExit` unchanged.

### 2. Fix — surface leak on the probe SEH fence (`mirror_gate.cpp`)
`MirrorProbeBufferContentImpl` retained `IDirect3DSurface9 *rt` (from
`GetSurfaceLevel`) and `*sys` (from `CreateOffscreenPlainSurface`) as locals
owned inside the guarded frame. The SEH wrapper caught a fault and returned
`UNKNOWN` but the already-acquired surfaces were leaked (D3DPOOL_SYSTEMMEM
surface + texture surface reference per fault; the fence exists precisely for a
fault during the driver-owned ext-offset / locked-rect steps).

Fix: core split into `MirrorProbeBufferContentCore(..., rtIO, sysIO)`; the
wrapper owns `rt`/`sys` and its `__except` releases both through
`MirrorProbeReleaseGuarded()` (per-slot SEH, slot cleared first). Normal path
clears each slot when releasing, so no double-release. Probe logic, budget and
black-latch behaviour unchanged.

### 3. Fix — null-output deref in exported gate (`mirror_gate.cpp`)
`MirrorBufferGate` dereferenced `maxLuma`/`probed` unconditionally. Added
dummy-local substitution so null out-params no longer fault; valid callers see
identical outputs.

### 4. Fix — stale state-receipt slot when device vanishes (`mirror_state.cpp`)
`MirrorState_ReceiptEnd` returned early on `!d3d9device` before clearing the
slot, leaving `slot->valid = true` keyed on a dead stack address. Slot is now
closed (valid/haveSnap cleared) before the device check; snapshot compare is
skipped without a device.

### 5. Fix — null snapshot guards (`mirror_state.cpp`)
`MirrorPass_DepthScopeBegin` and `MirrorPass_DepthScopeEnd` now reject a null
`MirrorDepthSnap *` instead of dereferencing it.

## Audited, no change required
- **RT / DS binds**: the composite is state-only — it binds `CMirrors::pBuffer`
  as texture stage 0 (restored via `rwRENDERSTATETEXTURERASTER`), never writes
  RT/DS view, viewport or scissor; no RT/DS restore is owed.
- **Depth snapshots**: snapshot is a per-invocation POD (`MirrorDepthSnap`);
  Begin/End paired on every normal return path and (after fix 1) on the fault
  path; device-first skip when the device holds the pre-span trio.
- **Composite state restore**: `MirrorCompositeSaved` restores raw geom block,
  filter/texture raster, vtx-alpha/fog/ztest/zwrite/src/dst blends (3-layer
  park-and-set + flush + L3 pin), clears the Im2D-override PS, and restores
  c0/c1 from the device-keyed snapshot-once shadow in an SEH-guarded function.
  `overrideIm2dPixelShader` is restored to the caller's captured value in
  `__finally` on every exit.
- **Sampler**: filter + stage-0 raster restored; no other sampler state is
  written by the path.
- **Shader latch / device Reset**: `MirrorResetShaderLatches` Releases the
  cached PS before dropping the pointer; `s_psConstShadow` is device-keyed and
  self-heals (device change or lost/reset via `TestCooperativeLevel`).
- **Gate recursion**: no reentrant call path (hook is on the `CMain::Render`
  call site; the probe generation key resets on raster/texture/dim change);
  receipt ring has 4 distinct per-invocation keys; ring overwrite degrades to a
  silent skip, not corruption.
- **Residual (documented, not changed)**: if `GetPixelShaderConstantF` fails,
  `savedPSConstsValid` stays false and the composite's c0/c1 writes are not
  restored (no baseline exists to restore); the flag-guarded consumer stays
  as designed and the shadow retries next frame.

## Validation

Command: `python tools/fast_build.py --fastest`
- Run 1: exit code 1 — MSBuild post-build `copy /y ... skygfx.dll -> skygfx.asi && del` raced a transient lock/output race ("WARNING: Output file not found"); no compile errors.
- Direct MSBuild retry: compile+link succeeded; same MSB3073 post-build copy transient.
- Run 2 (final): exit code 0, ASI deployed `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,886,144 bytes**, shaders 98 up-to-date, 0 failed, 0 compile errors.

Fix type: leak-hardening | Duration: 2026-12-24T06:46:30Z-2026-12-24T06:47:10Z | Files: src/render/mirrorPass.cpp, src/render/mirror_state.cpp, src/render/mirror_spans.cpp, src/render/mirror_gate.cpp, docs/reports/leak-audit-mirror.md
