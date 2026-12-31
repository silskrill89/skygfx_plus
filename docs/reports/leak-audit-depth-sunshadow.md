# Leak / backend hardening audit — depth prepass, depthhook stub, sun shadow

Lane: leak-audit depth+sunsShadow (write scope: `src/render/depthPrepass.cpp`,
`src/render/depthhook.cpp`, `src/render/sunShadow.cpp`, `src/render/sunShadow.h`,
this report).

## Outcome

- `sunShadow.cpp`: fixed two SEH ownership/cleanup leaks and two state-restore
  gaps (details below). Q39 `ShadowBias` helper left semantically untouched.
- `depthPrepass.cpp`: hardened SEH failure cleanup and clear-stamp ordering;
  RT/DS/texture/PS creation-release pairs already balanced on every path.
- `depthhook.cpp`: inert stub only (no hooks, no D3D resources, no device
  calls); no changes. `g_intzTex`/`g_intzSurf` stay NULL, one-shot
  `[DepthHook] inert` receipt preserved.
- `sunShadow.h`: public contract unchanged (default-off still zero device
  work; no config read, no device call before `s_enabled`).
- No VB/IB/vertex-declaration objects are created in any of these TUs: depth
  prepass and sun caster reuse the caller's bound PBR VS / render entry; the
  composite uses stack `RwIm2DVertex[4]` through `guardedIm2DRender`.
- Receipts preserved verbatim: `[DepthSrc]`, `[PrepassDS]`,
  `[PrepassConst]`, `[SunShadow]` (including skip receipts).

## Findings

### Fixed

1. **`sunShadow.cpp` Begin — AddRef leak on SEH before ownership transfer.**
   `rt`/`ds` from `GetRenderTarget`/`GetDepthStencilSurface` were declared
   inside the `__try` block. An exception raised before they were transferred
   to `s_saved` (or after `GetRenderTarget` succeeded but before the
   `GetDepthStencilSurface` result was tested) abandoned the AddRef'd
   surface(s) because SEH does not run C++ local cleanup. Moved `rt`/`ds`
   outside `__try` (same pattern depthPrepass already used) and release them
   in the `!ok` cleanup.

2. **`sunShadow.cpp` Begin — ownership-transfer vs `s_saved.active` window.**
   After `s_saved.rt/ds` were assigned, `s_saved.active` was only armed after
   all state saves. A fault in that window left `SunShadow_End()` a no-op
   (early return on `!active`) and leaked both AddRefs. `!ok` now releases
   `s_saved.rt/ds` when `!s_saved.active`, then calls `SunShadow_End()`
   (which handles the active case).

3. **`depthPrepass.cpp` Begin — same ownership-window hardening.** Added the
   matching `if(!s_saved.active)` release of transferred `s_saved.rt/ds` in
   `!ok` (defensive; transfer previously had no calls between assignments).

4. **`sunShadow.cpp` Begin — device-loss gate only rejected `DEVICELOST`.**
   `TestCooperativeLevel() == D3DERR_DEVICELOST` let `DEVICENOTRESET` proceed
   into target creation / device calls. Changed to `!= D3D_OK` (same contract
   as depthPrepass). Receipt reason token `device-lost` untouched.

5. **`sunShadow.cpp` End — RT/DS restore was conditional on saved pointer.**
   `if(s_saved.rt) SetRenderTarget(...)` / `if(s_saved.ds || s_saved.rt)
   SetDepthStencilSurface(...)` would leave the sun map bound if a saved
   pointer was unexpectedly NULL. Restores are now unconditional, matching
   depthPrepass's exact-restore contract.

6. **`sunShadow.cpp` Composite — single restore `__try` could skip shader /
   RW-cache restore on a device fault.** Split restore into two isolated
   `__try` legs: (a) device texture/sampler/render-state/PS-constant restore,
   (b) `overrideIm2dPixelShader` restore + RW cache factor restore. A fault
   in a device call can no longer leave the Im2D override unset or the RW
   cache desynced. Also fixed the `(void*)s_comp.filter` cast to
   `(void*)(uintptr_t)` for consistency.

7. **Clear-stamp ordering (`depthPrepass.cpp`, `sunShadow.cpp`).** Frame
   clear stamp (`s_clearedFrame` / `s_mapFrame`) was set before `dev->Clear`.
   If `Clear` raised SEH, the stamp said "cleared" although the surface was
   not, so subsequent meshes skipped the clear (and the sun composite could
   treat a garbage map as fresh). Stamps (and `s_dsStencilDirty`) now update
   only after `Clear` returns. Behaviour on normal path unchanged.

8. **`sunShadow.cpp` ReleaseResources — per-device one-shot flag.** Reset
   `s_failLogged = false` on device release (same as depthPrepass) so a
   target-create failure on the recreated device is logged again.

### Observed, intentionally not changed

- `sunShadow.cpp` `SunShadow_TargetCreate` has no per-frame failure backoff
  (depthPrepass has `s_createFailed`/frame/size). A persistent create failure
  currently retries per mesh, bounded by mesh count; not a leak/unbalanced
  ref. Left as-is to keep this lane bounded.
- `sunShadow.cpp` `GetDepthStencilSurface` requires `SUCCEEDED` (a
  `D3DERR_NOTFOUND` no-DS state is treated as bind failure → fail-closed).
  Same as existing behaviour; depthPrepass treats NULL-DS as legitimate.
  Conservative fail-closed path kept.
- `sunShadow.cpp` target failure path does not reset `s_mapFrame`/
  `s_lightValid`; no pointers held and stale composite is already rejected by
  frame/valid gates.
- `ShadowBias_Save/Apply/Restore` semantics preserved exactly (Q39):
  captured flag, isolated double-write restore, second guarded restore in
  `SunShadow_End`. No signature/behaviour change.

## Validation

- Command: `python tools/fast_build.py --fastest`
- Exit code: `0`
- Shaders: 0 compiled / 98 up-to-date / 0 failed
- MSBuild Release|Win32 incremental: OK (3.54s)
- ASI bytes: **2,889,728** (`E:\games\gtasa_skygfx_plus\skygfx.asi`, deployed)
- Transient retries (shared build dir contended by parallel lanes):
  - `error C1083: Cannot open compiler generated file: '...\build\obj\Release\main_config.obj': Permission denied`
  - `error C1083: Cannot open compiler generated file: '...\build\obj\Release\pipeline_transform.obj': Permission denied`
  - unrelated concurrent-lane error `src\extras\texdb_detail.cpp`: `error C2065: 'stochasticViews': undeclared identifier` (resolved by that lane before the final build)
  - `LINK : fatal error LNK1104: cannot open file 'E:\games\gtasa_skygfx_plus\skygfx.dll'`
  - `error C1083: Cannot open compiler generated file: '...\build\obj\Release\imgui*.obj': Permission denied`
  Final invocation succeeded clean; no errors.
- Targeted syntax check (both TUs compiled clean, only pre-existing
  `_CRT_SECURE_NO_WARNINGS` redefinition warning): direct `cl /c` of
  `sunShadow.cpp` and `depthPrepass.cpp`, both exit 0.
- Skipped: no runtime/game launch test (not assigned).

Fix type: leak-hardening | Duration: 2026-12-24T06:47:55Z - 2026-12-24T06:54:07Z | Files: src/render/depthPrepass.cpp, src/render/sunShadow.cpp, docs/reports/leak-audit-depth-sunshadow.md
