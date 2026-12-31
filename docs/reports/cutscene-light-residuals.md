# Cutscene light residuals audit + fixes (2026-12-25/26)

Scope audited/fixed: `src/entities/chars_contract.cpp`,
`src/entities/chars_render.cpp`, `src/render/pipeline_ambient.cpp`,
`src/render/interior_shadows.cpp`, `src/core/main_lights.cpp`,
`src/core/main_ped.cpp`. No files outside scope touched (`chars_ambient.cpp`,
shadow/water/foliage/menu/race untouched). legacyFaithful gates, default
PBR/Modern paths and existing receipts preserved.

## Residual checks requested

### 1. Default-pipeline CCutsceneObject atomics (clump-type 0 / -1) reach ambient owner?
Verified YES, with a path caveat:
- `chars_pedHookCb` (`chars_render.cpp:801-810`) forwards any atomic whose
  `atomic->pipeline != skinPipe` to `s_prevDefaultCb` (chained
  `myDefaultCallback` at `0x7491C0`).
- `myDefaultCallback` (`main_ped.cpp`) captures `isPedPipe = (pipe == skinPipe)`
  before the NULL-pipe default swap, then in the ambient block calls
  `chars_PedAmbientEnter()` for both `isPedPipe` and, while
  `CCutsceneMgr__ms_running`, default-pipe cutscene atomics (suitcase/props).
  `Leave` was paired via `ambOverridden`.
- `chars_clumpRenderSpan` wraps all 9 `RpClumpRender` call sites; atomics with
  `atomic->clump == NULL` use the atomic pointer as span key and close
  per-atomic (`perAtomic` in `chars_renderPedAtomic`).
- **Defect fixed**: `ambOverridden` was set AFTER `chars_PedAmbientEnter()`
  (and there was no SEH fence), so a fault inside Enter left the override
  stuck; and `chars_PedAmbientEnter` returns early without setting depth when
  `pAmbient` is null (Leave is a safe depth-0 no-op). Flag is now marked
  BEFORE Enter.

### 2. dualPassPed=1 / dualPassDefault=1 path
- `chars_renderPedAtomic` gates dual pass on `dualPassPed && !lf`,
  `hasAlpha` (material+prelit alpha) and live device ZWRITE. Span entry
  contract forces ZWRITE TRUE first, so the zwrite half is true by
  construction for the span path (same note already recorded for
  `main_ped.cpp` pre-force capture); this matches the state the atomic draws
  with, not a residual. `chars_lf()` skips both leg writers.
- `myDefaultCallback` gates dual on `dualPassPed` (skinPipe) or
  `dualPassDefault` (pipe==NULL); ped path uses pre-force `savedZWriteRw`
  and sanitized `alphatest/alpharef` (`zwriteThresholdPed` clamped <=254).
  `dualPassDefault` applies to default-pipe CCutsceneObject props; legs use
  `setAlphaTestTwoLayer`/`setZWriteTwoLayer` (three layers) and restore both
  before exit.
- No texture/alpha inconsistency defect found beyond the SEH/balance fixes
  below; `chars_render.cpp` needed no change.

### 3. Span ordering / `[PedOwnerOrder]` / pAmbient flicker
- `chars_contract.cpp` depth-counted `s_pedAmbDepth` (outermost Enter writes
  pAmbient, Leave restores only at depth 0) plus single-slot span
  (`chars_pedSpanEnsure` closes a key change before opening) balances
  open/close on normal, abort and clump-return paths. Nested opens cannot
  install `.360` then inner-restore `.098`; open receipt shows `.360`, close
  receipt shows `.103` because close logs AFTER Leave restored the game value
  (expected, not a flip).
- **Defect fixed (hardening)**: `s_pedZCap` was passed to `ZState_Save` with no
  seed; `ZState_Save` is a no-op under a live legacyFaithful toggle, which
  could leave stale/zero fields valid. Pre-seeded with the canonical D3D9
  defaults before Save.
- **Out-of-scope residual (report only, zstate.cpp not in scope)**:
  `ZState_Restore`/`ZState_Force*` early-return when `legacyFaithful` is on.
  If legacyFaithful is toggled on mid-span, `chars_PedExitContract` calls
  `ZState_Restore` expecting to hand Z back, but zstate skips it, stranding
  the forced ZWRITE/depth-test device state until the next non-lf force.
  `chars_contract.cpp` already removed its own lf gate for this case; the
  remaining gate is in `src/render/zstate.cpp`.

### 4. pipeline_ambient.cpp interior/exterior chain
Audited stages 1-5, frame-frozen game ambient latch, sanitizers, receipts.
No provable defect found: interior exemption is consistent (`currArea != 0`),
all stage inputs are finite-guarded (NaN ordered tests), `GameAmbientThisFrame`
excludes our own override (`chars_PedAmbientOverrideWritten`), and VanillaGuard
is a raise-only max. No change made.

### 5. interior_shadows.cpp SunBasis consistency
- Bracketing/restore math matches `docs/reports/sun-shadow-basis.md`
  (`verticalShadowBasis` == CalcPedShadowValues on `kVerticalSun`); tables
  readable-checked, self-heal restores before re-saving, leave restores even
  when legacyFaithful flips on mid-bracket.
- **Defect fixed**: `InteriorShadows_SetEnabled(false)` (called by config reload
  when legacyFaithful is on) latched `s_enabled=false` permanently, so a live
  legacyFaithful on->off toggle left the bracket disabled for the session.
  Now lf only gates `IsEnabled()`; a `SetEnabled(false)` arriving under
  legacyFaithful does not erase the requested enable state. FrameEnter still
  skips under lf via `lf_win()`.

### 6. main_lights.cpp SetLightsWithTimeOfDayColour
- **Verified dead/safe**: zero callers and no `InterceptCall`; the upstream
  hook (`0x53E997`) is still commented out. The 184-byte `memset` of the
  CTimeCycle ambient-column tables (0xB7C258/0xB7C310/0xB7C3C8) therefore
  never runs at runtime and cannot flicker cutscene lighting. Left intact
  (don't break upstream parity) with a comment documenting the dead wiring.
- **Defects fixed (hardening in scope)**:
  - `RpLightSetColor(pDirect, ...)` in the mobile branch had no null guard on
    `pDirect`; now guarded.
  - `spriteQuadStage0Device` cast any stage-0 base texture to
    `IDirect3DTexture9*` and called `GetLevelDesc` without checking type (a
    cube/volume base would dispatch through the wrong vtable slot); now only
    calls it when `GetType() == D3DRTYPE_TEXTURE`.

### 7. main_ped.cpp default callback lighting/ambient + SEH
- **Defect fixed**: no SEH fence around the ped entry contract / ambient
  override / dual pass. A fault left `pAmbient` overridden (all peds/cutscene
  actors inherit it), ZWRITE/alpha/cull forced across following pipe groups.
  Wrapped the post-receipt body in `__try/__finally` with balance bits:
  `ambOverridden`, `alphaTouched`, `cullTouched`, `zwriteTouched`, plus
  pre-seeded `savedAlpha`/`savedCull`/`savedZWrite*`. `__finally` releases
  ambient then alpha then ZWRITE (only when opaque forced it) then cull.
  `contractTouched` is captured at entry, so a live legacyFaithful toggle
  mid-call no longer skips the hand-back (old exit re-tested `chars_lf()`).
- **Defect fixed**: ambient debt marked before `chars_PedAmbientEnter()` in both
  ped and cutscene-default branches.
- **Defect fixed**: `if(!atomic) return NULL;` null guard added (old code
  dereferenced `atomic->pipeline` directly; the chained 0x7491C0 callback can
  now receive NULL safely).
- Normal-path behavior/order preserved (ambient leave before exit contract
  now in `__finally`, same sequence).

## Validation
- `tasklist | grep -i gta_sa`: running at first attempt; first
  `python tools/fast_build.py --fastest` failed `C1083 ... main_config.obj:
  Permission denied` because another lane's build (`fast_build.py` PID 6704 /
  MSBuild PID 17032) was running concurrently in the same tree. Waited for
  that build to finish rather than killing it.
- Retry: `python tools/fast_build.py --fastest` (gta_sa not running)
  - exit code `0`
  - shaders: `0 compiled, 96 up-to-date, 0 failed`
  - MSBuild Release|Win32 incremental OK, compiled objects refreshed for
    `main_ped.cpp`, `main_lights.cpp`, `interior_shadows.cpp`,
    `chars_contract.cpp`
  - deploy: `E:\games\gtasa_skygfx_plus\skygfx.asi`
    - bytes: `2,761,216`
    - mtime: `2026-12-26 00:01:14 UTC` (post-build deploy "ASI already deployed")
  - no errors/warnings in captured build log (`/tmp/fixer_build.log`).

## Files changed
- `src/core/main_ped.cpp` — SEH fence + touched-bit cleanups, ambient debt before Enter, null atomic guard, lf-independent exit gate.
- `src/render/interior_shadows.cpp` — legacyFaithful no longer latches enabled state off after a live toggle.
- `src/core/main_lights.cpp` — dead-function documentation, pDirect null guard, stage-0 texture GetType guard.
- `src/entities/chars_contract.cpp` — canonical seed for `s_pedZCap` before `ZState_Save`.
- `docs/reports/cutscene-light-residuals.md` — this report.

## Files audited, no change
- `src/entities/chars_render.cpp` — hook routing, clump span, dual-pass gate/legs consistent; no provable defect.
- `src/render/pipeline_ambient.cpp` — interior/exterior chain consistent; no provable defect.

Fix type: lighting | Duration: 2026-12-25 23:45 - 2026-12-26 00:02 UTC | Files: src/core/main_ped.cpp, src/render/interior_shadows.cpp, src/core/main_lights.cpp, src/entities/chars_contract.cpp, docs/reports/cutscene-light-residuals.md
