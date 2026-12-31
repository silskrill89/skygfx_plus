# Leak / Backend Hardening Audit — Sprite / Corona

Lane: `src/render/coronaShield.cpp`, `corona_draw.cpp`, `corona_state.cpp`,
`corona_window.cpp`, `spriteFlushShield.cpp`, `spriteflush_consensus.cpp`,
`spriteflush_state.cpp`, `spriteflush_camera.cpp`, `spriteWindow.cpp`.

Date (UTC): 2026-12-24 06:45 → 06:54.

## Findings

| # | Severity | Location | Finding | Status |
|---|----------|----------|---------|--------|
| L1 | HIGH (provable leak) | `corona_window.cpp` `CoronaWindow_Close` + `spriteflush_state.cpp` | A `SPRITE_WIN_FLUSH` level still open at the frame boundary was treated as a "live capture" and the frame net was **skipped**. Both hook pairs (0x70CF20 sites, 0x701FE9) close synchronously in `__finally`; no capture can legitimately span RenderEffects exit. A leaked level left the snapshot's `GetStreamSource`/`GetIndices` AddRef pair unreachable, and every later Capture/Close pair balances around depth ≥ 1, so the FLUSH latch could never return to 0 (geometry refs leaked for process lifetime, `SpriteFlushShield_IsOpen()` latched forever). Contradicted the FLUSH frame-close policy in `docs/reports/sprite-windows-unified.md` (force-release + geometry Release). | FIXED |
| L2 | MEDIUM (SEH ref leak) | `spriteFlushShield.cpp` `spriteFlushAddSampleReceipt` | `IDirect3DBaseTexture9 *base` was declared and released *inside* the `__try`; a fault in `GetLevelDesc` (or the cast) jumped to the handler and leaked the `GetTexture` AddRef. | FIXED |
| L3 | LOW (SEH ref leak) | `coronaShield.cpp` `haloDepthBound`, `corona_draw.cpp` `coronaSourceReceipt` | `IDirect3DSurface9 *ds` from `GetDepthStencilSurface` was released inside the `__try`; hoisted the pointer so `Release()` runs after the handler on every path. | FIXED |
| L4 | LOW (fault hygiene) | `spriteflush_state.cpp` `spriteFlushShieldReplay` `__except` | Faulted replay released geometry but left `s_flushCapCurCam` / `s_flushCapSceneCam` armed; now cleared identically to the no-device path. | FIXED |
| L5 | LOW (defensive) | `spriteflush_state.cpp` `SpriteFlushShield_Capture` | Outermost capture overwrote `geom.stream0` / `geom.indices` without releasing any stale reference from an aborted prior capture; now calls `spriteFlushReleaseGeometry(&s)` before re-seeding. | FIXED |
| O1 | INFO (out of scope) | `src/render/particles_gpu.cpp:835` | Calls `SpriteFlushShield_Capture()` outside its `__try`; a Capture fault there would leak `savedVS`/`savedPS` and skip Close. With L1 the frame net now recovers the snapshot geometry, but the caller's own shader refs are not guarded. Not edited (outside write scope). | noted |
| O2 | INFO (out of scope) | `src/extras/texdb_detail.cpp` | Sibling lane's untracked file was mid-edit (`stochasticViews` undefined at line 111→fixed at 06:52); caused one transient compile failure during validation. Not edited. | noted |

## Fixes by file

### `src/render/spriteflush_state.cpp`
- Added `SpriteFlushShield_ReleaseLeakedCapture()` (SEH-guarded): releases the
  snapshot geometry AddRef pair (`stream0` + `indices`) via the existing
  `spriteFlushReleaseGeometry`, severs the pointers on a faulting `Release`, and
  drops `s_flushCapCurCam` / `s_flushCapSceneCam`. Called only from the frame
  boundary when `SPRITE_WIN_FLUSH` is still open.
- `SpriteFlushShield_Capture`: releases stale geometry refs before re-seeding.
- `spriteFlushShieldReplay`: clears the flush camera snapshot in the `__except`
  cleanup path.

### `src/render/corona_window.cpp`
- `CoronaWindow_Close`: replaced the `frameNetRuns = Depth(FLUSH)==0` gate. If
  `SpriteWindow_Depth(SPRITE_WIN_FLUSH) > 0` at the frame boundary, logs one
  bounded first-latch receipt (`corona_frameclose_flush`), calls
  `SpriteFlushShield_ReleaseLeakedCapture()`, then ALWAYS runs
  `SpriteWindow_FrameClose()` so every manager counter (incl. FLUSH) is zeroed
  and the latch cannot stay pinned across frames. Stuck point-light window
  receipt now always reports "force-released by the frame net".
- Local `extern void SpriteFlushShield_ReleaseLeakedCapture(void);` (no header
  change; headers were outside write scope).

### `src/render/spriteFlushShield.cpp`
- `spriteFlushAddSampleReceipt`: moved `IDirect3DBaseTexture9 *base` outside the
  `__try`; `Release()` now runs after the SEH handler so `GetLevelDesc` faults
  cannot leak the texture reference.

### `src/render/coronaShield.cpp`
- `haloDepthBound`: hoisted `ds`; `Release()` after the SEH handler.

### `src/render/corona_draw.cpp`
- `coronaSourceReceipt`: hoisted`ds`; `Release()` after the SEH handler.

## Preserved invariants (not modified)

- Q22 bounded receipts (`[CoronaFlush]` per-site throttle + 16-line/5 s window,
  `[CoronaFlushSum]`, tf histogram cap) untouched.
- Cloud caller `0x715EFB` `SP_Faded` authored alpha state / quiet-window
  exception untouched; additive re-assert (`[SfFlushAdd]`) untouched.
- Consensus device-authority / `deferred-additive-hold` rules
  (`spriteConsensusHoldAdditive`, `0xC6A158` SEH read, failed-read validity mask,
  `[SfConsensus]`/`[SfConsensusSum]` receipt window) untouched.
- `spriteWindowCloseResync` ordering contract (non-empty batch only, CORONA
  level consumption, CLOUDS-open canonical-push skip) untouched.
- Per-draw shield, depth contract, window-state family table, camera nets,
  legacyFaithful gates, install byte-verification and one-shot latches untouched.

## Validation

Command: `python tools/fast_build.py --fastest` (run 2026-12-24 ~06:52 UTC).

- Attempt 1 (06:46 UTC): FAIL, exit 1, `main_config.obj: Permission denied`
  (transient lock). Retried per instructions.
- Attempt 2 (06:49 UTC): FAIL, exit 1 — unrelated sibling file
  `src/extras/texdb_detail.cpp(111,6): error C2065: 'stochasticViews' undeclared
  identifier` (being edited concurrently by another lane; fixed by that lane at
  06:52). Our 9 scoped TUs compiled clean in this run
  (`build/obj/Release/{coronaShield,corona_draw,corona_state,corona_window,`
  `spriteFlushShield,spriteWindow,spriteflush_camera,spriteflush_consensus,`
  `spriteflush_state}.obj` rebuilt 06:48 UTC, zero diagnostics from them).
- Attempt 3 (06:52 UTC): SUCCESS, exit code 0.
  - Shaders: 0 compiled, 98 up-to-date, 0 failed.
  - MSBuild: incremental Release|Win32, 3.78 s.
  - Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **2,889,728 bytes**.
  - Deploy: already deployed (2,889,728 bytes, post-build).
- Errors verbatim (resolved attempts):
  - `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_config.cpp(1,1): error C1083: Cannot open compiler generated file: 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\main_config.obj': Permission denied`
  - `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(111,6): error C2065: 'stochasticViews': undeclared identifier` (also lines 112–116)
- Skips: no shader recompiles needed; no broad validation run beyond the
  assigned build command.

## Fix type: leak-hardening | Duration: 2026-12-24 06:45 UTC → 2026-12-24 06:54 UTC | Files: src/render/corona_window.cpp, src/render/spriteflush_state.cpp, src/render/spriteFlushShield.cpp, src/render/coronaShield.cpp, src/render/corona_draw.cpp, docs/reports/leak-audit-sprite-corona.md
