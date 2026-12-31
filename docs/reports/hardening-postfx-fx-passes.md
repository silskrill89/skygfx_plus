# Hardening — postfx FX passes (`postfx_fx_passes.cpp`)

Scope (write): `src/render/postfx_fx_passes.cpp` only. Follow-up to the
out-of-scope note in `docs/reports/leak-audit-postfx-lifecycle.md` (unchecked
`GetViewport` in `FxPassToRT`/`FxFramePass`). All scissor fixes from that audit
(the caller-owned scissor save/disable/restore around `FxProfileFullscreenPass`,
and the profile's `FxSaveAndDisableScissor` ownership rule in
`postfx_newfx.cpp`) are untouched; this file only adds capture flags and keeps
the same save/disable/restore order.

## Fixes

### 1. `FxPassToRT` — capture-flagged viewport/DS/scissor save-restore
- `dev->GetViewport(&oldVP)` was unchecked and `oldVP` was replayed
  unconditionally. Now tracked with `haveVP`; replayed only when
  `GetViewport` succeeded. Failed capture logs a throttled
  `[FxPass] pass->RT %s: GetViewport failed...` receipt and leaves the slot
  unrestored instead of writing an undefined stack value.
- `GetDepthStencilSurface` was unchecked. Now read into a NULL-initialised
  temp; the temp is released if the call failed (never `Release()` a slot the
  runtime may not have written). `oldDS` is replayed (`SetDepthStencilSurface`,
  NULL is a legal value) only when captured (`haveDS`); the failure logs a
  throttled `GetDepthStencilSurface failed` receipt.
- Scissor enable was read unchecked and replayed unconditionally. Now tracked
  with `haveScissorEnable` (rect already had `haveScissorRect`); each slot is
  replayed only when captured. The entry disable (`SCISSORTESTENABLE=FALSE`)
  is unchanged.
- `SetViewport` bind failure now logs a throttled receipt (pass still draws
  with the same call order as before).

### 2. `FxPassToRT` — SEH-fenced pass body and restore phase
- The pass setup + draw body and the cleanup restore block are each wrapped in
  `__try/__except(EXCEPTION_EXECUTE_HANDLER)` with a bounded `[FxPass]` fault
  receipt. On a fault the shared cleanup still runs and the `oldRT`/`oldDS`
  releases after it are unconditional, so no refcount is skipped on the fault
  path. `guardedIm2DRender` keeps its own inner SEH (nested SEH, unchanged).
- `FxDepthState depth` is pre-seeded with `FxSaveDepthState(&depth)` before the
  guarded body, so the post-pass `FxRestoreDepthState(&depth)` never reads an
  uninitialised stack slot if a fault fires before
  `FxProfileFullscreenPass`'s own save call (matters under `legacyFaithful`,
  where the zstate writers are gated off).

### 3. `FxFramePass` — same capture-flag + SEH hardening
- Scissor enable: `GetRenderState(D3DRS_SCISSORTESTENABLE)` was unchecked;
  now `haveScissorEnable`, replayed only when captured (rect still
  `haveScissorRect`).
- Viewport: added a checked `GetViewport` capture (`haveVP`) and a
  conditional same-value replay at cleanup. The pass never swaps RT/DS (it
  draws onto the bound camera target), so there is no RT/DS save-restore to
  change; the viewport replay only fires when the capture succeeded.
- Added a checked RT0 probe (`GetRenderTarget(0)` into a temp, released
  immediately, target left bound): the pass is skipped with a throttled
  receipt if no render target can be read (drawing with RT0 unbound is invalid
  in D3D9). Probe only — no bind, no refcount retained.
- Pass body + restore phase are SEH-fenced with a shared cleanup, same as
  `FxPassToRT`; `FxDepthState` pre-seeded before the body.

### 4. Finite clamps (`DrawSunShafts`, `DrawDOF`)
- `DrawSunShafts`: non-finite (`NaN`) sun screen pos now skips the pass with a
  throttled receipt. `exposure`: `<=0`/NaN -> `kSunShaftsExposureDefault`,
  `>1` capped to `1`. `density`: `<=0`/NaN -> `0.84f`, `>1` capped to `1`
  (documented 0..1). `decay`: unchanged rule (`(0,1]` else `1.0`, NaN-safe).
- `DrawDOF`: `dofFocusDistance`, `dofFocusRange`, `dofBokehRadius`,
  `dofMaxBlur` — negative/NaN falls back to the shipped default, absurdly
  large values capped (`1e4`, `1e4`, `1e2`, `1.0`). Valid in-range config
  values pass through unchanged (including `0` for focus distance/range).
  Camera `nearPlane`/`farPlane` are finite-guarded before upload to the CoC
  shader (`max()` does not filter NaN on SM3.0).
- Logs now print the clamped values; no other values/order changed.

### 5. legacyFaithful gates (verified, unchanged)
- `DrawSunShafts` and `DrawDOF` already start with `postfx_lf()` gates; left
  as-is.
- `FxPassToRT`/`FxFramePass` are not gated internally: every caller (bloom,
  CA, grain, FXAA3 in `postfx_fx_post.cpp`) gates with `postfx_lf()` itself.
  Adding a second gate here would be redundant and could not be exercised
  independently.

## Behaviour preservation
- `FxPassToRT`: identical call order (RT bind -> DS NULL -> scissor off ->
  viewport -> sampler/stage binds -> ImmediateMode store/set ->
  FxProfileFullscreenPass -> blend block -> quad/draw -> cleanup blend ->
  ReStore -> RestoreRawGeomStates -> sampler restore -> texture/raster clear ->
  RT restore -> DS -> scissor rect -> scissor enable -> viewport ->
  FxRestoreDepthState). Difference only on failed captures/failed binds, which
  previously replayed undefined values.
- `FxFramePass`: call order unchanged; additions are the RT0 probe (skip only
  when unreadable), conditional scissor-enable/viewport replay, SEH fencing,
  and the throttled receipt lines.
- No change to `FxProfileFullscreenPass`/`FxRestoreDepthState` scissor
  contract or to any shader constant layout.

## Validation
Command: `python tools/fast_build.py --fastest`
- Run 1 (06:59:56Z): exit code 1 — concurrent-lane lock race, not a compile
  error in this file:
  - `chars_render.cpp(1,1): error C1033: cannot open program database
    '...\build\obj\Release\vc143.pdb'`
  - `MSB6003: ... 'CL.read.1.tlog' because it is being used by another process`
- Run 2 (07:00:26Z, after 25 s settle): exit code 0; 96 shaders up-to-date,
  0 failed; MSBuild incremental 5.50 s; deployed
  `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,893,312 bytes** (verified on
  disk with `stat`).

Fix type: hardening | Duration: 2026-12-24T06:57:00Z-2026-12-24T07:00:35Z | Files: src/render/postfx_fx_passes.cpp, docs/reports/hardening-postfx-fx-passes.md
