# Hardening / Leak Pass — particles_gpu.cpp

Lane: `src/render/particles_gpu.cpp` (write scope) + this report.
Date (UTC): 2026-12-24 06:57 → 07:00.
Follow-up to `docs/reports/leak-audit-sprite-corona.md` finding O1.

## Findings

| # | Severity | Location | Finding | Status |
|---|----------|----------|---------|--------|
| O1 | MEDIUM (SEH ref leak / skipped Close) | `RenderBatches` | `SpriteFlushShield_Capture()` sat outside the `__try`; state acquisition (`GetVertexShader`/`GetPixelShader` AddRef into `savedVS`/`savedPS`, stage-0 reads) was also unfenced before the try. A fault in acquisition leaked the acquired shader ref; a fault in `Capture` leaked both shader refs and skipped `SpriteFlushShield_Close()` (leaving the flush level for the frame net). | FIXED |
| P1 | LOW (VB unlock on fault) | `FillVB` | `s_spriteVB->Lock()` was followed by an unfenced quad-write loop and `Unlock()`; a fault in the loop left the managed VB locked. | FIXED |
| P2 | LOW (VB create/release) | `EnsureVB`, `GPUParticles_Shutdown` | `Release()` was unfenced and the handle cleared only after it; failed/partial `CreateVertexBuffer` output pointer was dropped without a release check; no detection of a replaced device object (stale VB on a new device). | FIXED |
| P3 | LOW (camera acquisition) | `FxCamBuild` / `GPUParticles_Render` | Camera/frame/raster game pointers were dereferenced unfenced; `viewWindow` NaN bypassed the `<= 1e-7` guard; LTM/scale outputs were not finite-checked. | FIXED |
| P4 | LOW (finite guards) | `FxProject`, `FrameFlush` | Pooled instances and projection outputs were not finite-checked before reaching the depth sort key and VB (NaN cast/garbage vertices). `poolCapacity` loop bound was trusted unclamped in `FrameFlush`. | FIXED |
| P5 | LOW (caps probe) | `GPUParticles_ProbeCaps` | `GetDeviceCaps` was unfenced on a potentially torn-down device. | FIXED |
| — | INFO | whole file | No render targets, depth-stencil surfaces, textures, index buffers or vertex declarations are created or owned by this module. Only `s_spriteVB` (managed VB) is module-owned; `gpWhiteTexture` is borrowed (never released). Shader objects are read via `GetShader` and are now always released. | verified |

## Fixes by area (`src/render/particles_gpu.cpp`)

- Added `#include <excpt.h>`; added `FiniteF`/`VecFinite` helpers
  (`x == x` rejects NaN, band rejects ±inf).
- `RenderBatches`: state acquisition + `SpriteFlushShield_Capture()` + draw are
  now inside one `__try`; `__finally` only calls SEH-contained helpers
  (C2702: no lexical `__except` in a `__finally`):
  - `FxSavedPipeAcquire` (fenced `GetVertexShader` / `GetPixelShader` /
    `GetTextureStageState`; a fault leaves already-AddRef'd handles for release);
  - `FxSavedPipeRestoreSafe` (fenced restore of only the successfully-read TSS
    values and shader pair);
  - `FxSavedPipeReleaseSafe` (one `__try/__except` per Release, handles severed
    first so a faulted Release can never double-release);
  - `SpriteFlushShield_Close()` guarded by `shieldCaptured`. `Capture` arms the
    window depth before its reads (verified in `spriteflush_state.cpp:78-79`),
    so a Capture fault still pairs the level. `s_spriteVB` null-checked before
    the fence.
- `FillVB`: `LockVBSafe` (fenced Lock; balance-Unlock when Lock returns no
  pointer) + quad-write loop in `__try` with `UnlockVBSafe(vb)` in `__finally`.
- `EnsureVB`: clamps before reuse; severs + `ReleaseVBSafe` the old VB;
  `CreateVertexBuffer` fenced, releases any partial output on failure.
- `ReleaseVBSafe`: fenced `Release()` used by `EnsureVB` and `GPUParticles_Shutdown`;
  added `s_spriteVBDev` tracking so a replaced `d3d9device` pointer drops the
  previous device's VB before recreating (D3D reset still keeps the managed VB).
- `GPUParticles_Shutdown`: clears `s_spriteVB`/`s_spriteVBQuads`/`s_spriteVBDev`
  before the fenced release. Stale "no device objects owned yet" comment fixed.
- `GPUParticles_ProbeCaps`: `GetDeviceCaps` inside `__try/__except`; failed
  probe leaves `capsOk=false` and never reads the partial `D3DCAPS9`.
- `FxCamBuild`: NaN-safe view-window guard (`!(vw.x > eps)`), finite check on
  LTM axes/position and on near/far/scale/half-extents; wrapped by
  `FxCamBuildSafe` (SEH) at the `GPUParticles_Render` call site.
- `FxProject`: finite guard on pooled instance (pos/size) and on all outputs
  (`x, y, d, z, 1/w, hw, hh`) so a degraded camera fails the quad closed.
- `FrameFlush`: loop bound clamped to `GPUPART_MAX_POOL`; non-finite age/life/
  pos/vel slots are expired instead of drawn.
- Default-off inert preserved: `GPUParticles_Init` still returns before any
  device call when `gpuParticlesEnable=0`; `Active()` still gates every entry
  point; `Shutdown` on a never-enabled module has a NULL VB (no device traffic).
- Receipts preserved: activation-edge `[gpu_part] activation=` and init receipt
  untouched. New diagnostics are bounded 2 s `dbglog_throttle` lines only on
  SEH fault paths (`gpu_part_vbrel_fault`, `gpu_part_vbunlock_fault`,
  `gpu_part_cam_fault`, `gpu_part_pipeacq_fault`, `gpu_part_pipeclear_fault`,
  `gpu_part_vsrel_fault`, `gpu_part_psrel_fault`). No per-frame logging added.
- Not changed: pool/sort/draw algorithm, bucket profiles, sort order, state
  shield call order, `GPUParticles_ProbeCaps` public behaviour, header.

## Validation

Command: `python tools/fast_build.py --fastest` (run 2026-12-24 06:59:51 UTC).

- Exit code: 0 (first attempt; no lock retry needed).
- Shaders: 0 compiled, 96 up-to-date, 0 failed.
- MSBuild: Release|Win32 incremental, 7.50 s; `build/obj/Release/particles_gpu.obj`
  rebuilt 06:59:56 UTC.
- Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **2,893,824 bytes**
  (deployed, post-build).
- Errors: none.
- Skips: no shader recompiles; no broader validation run beyond the assigned
  build command (no runtime/game launch).

Fix type: hardening | Duration: 2026-12-24 06:57 UTC → 2026-12-24 07:00 UTC | Files: src/render/particles_gpu.cpp
