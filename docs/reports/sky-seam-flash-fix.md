# Sky seam/flash fix - SkyRT sphere capture depth-state restore

## Root cause (corrected vs audit)

The audit's headline mechanism ("d3d9device pointer NULL after sphere exit,
DrawHeightFog skips on capture frames") is **not** what the log shows:

- `SkyRTProbe` (`src/render/env_probe.cpp:186-232`) logs `dev=N` as the RAW
  DEVICE **render-state value** from `IDirect3DDevice9::GetRenderState`, not
  the device pointer. `ZW dev=1` and `FOG dev=1` on every `sphere.exit` prove
  `d3d9device` is valid and non-NULL; only `D3DRS_ZENABLE` reads `dev=0` while
  `rw=1 drv=1`.
- Live log confirms the device-state leak, not a pointer leak:
  - `[SkyRT] sphere.exit ... ZT rw=1 drv=1 dev=0 ZW rw=1 drv=1 dev=1 FOG rw=1 drv=1 dev=1`
    (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log:1653` and every ~2 s capture)
  - `[CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0 → canonical`
    (`skygfx_dbg.log:2138` every 10 s) - `D3DRS_ZFUNC=8` (ALWAYS) + ZENABLE=0
    also leaked by the capture window.
- `DrawHeightFog` (`src/render/postfx_atmos.cpp:114-145`) is NOT skipping on
  capture frames: live receipts show it drawing (`n=1/64`, `n=2/64`); the only
  skips are `interior=1`. Its null-device guard is a correct defensive guard,
  not a branch being taken.

Actual leak: the reflection/sky capture span leaves the RAW DEVICE at
`D3DRS_ZENABLE=0` / `D3DRS_ZFUNC=ALWAYS` while the RW cache and RW D3D9 driver
cache report the canonical enabled/LESSEQUAL state. `SkyDrawStateRestore`
(`env_capture.cpp`) restored ZTEST/VTXALPHA through the rw layer only; because
the rw/driver caches already held `1`, that setter no-ops and never re-syncs
the device. Downstream passes (main scene geometry between the capture and the
clouds pass) inherited Z-test disabled for the leak window, producing the
periodic horizon-band seam/flash that correlates with the ~2 s capture cadence.

## Changes made

### `src/render/env_capture.cpp`
- Line 4: `#include "zstate.h"` - use the sanctioned depth-state owner
  (`zstate.h` contract).
- Lines 150-174: capture the live device `ZState` triple
  (`ZENABLE/ZFUNC/ZWRITEENABLE`) at `SkyDrawStateSave` into a small fixed stack
  (`kSkyZStateDepthMax = 4`; leeds capture can nest `EnvCubeCapture`). Under
  `legacyFaithful` `ZState_Save` is a no-op (W13), preserving legacyFaithful.
- Lines 231-239: in `SkyDrawStateRestore`, after the existing rw/drv/device
  restores, pop and call `ZState_Restore(..., "skydrawstate_restore")` LAST so
  it is the final word on the raw device. `ZState_Restore` pins through
  `pipeL3Set` (device-authoritative, writes only on real mismatch, bumps raw
  epoch) and emits a bounded change-only receipt `[ZState] restore
  why=skydrawstate_restore ...` when the device had drifted.
- This one restore point covers all three sky-draw guard users:
  `RenderSphereReflectionsSwappedSpan` (envmap.cpp:1329),
  `RenderReflectionMap_leeds` (env_capture.cpp:538) and `EnvCubeCapture`
  (envmap.cpp:774). SEH fence and `SkyDrawStateRestoreChecked` wrapper are
  unchanged; capture rendering, BP cube capture, perf receipts and
  legacyFaithful paths are preserved.

### `src/render/env_probe.cpp`
- Lines 180-190: documented that `ZT/ZW/FOG ... dev=N` are raw device
  render-state VALUES, not the device pointer (prevents the audit misread).
- Lines 221-239: probe now also logs `ZF drv=%u dev=%u` (appended after the
  existing fields, existing prefix unchanged) so the next run can prove
  `D3DRS_ZFUNC` is canonical after sphere.exit.

### Not changed
- `src/render/postfx_atmos.cpp`: no change needed. `DrawHeightFog` already
  draws consistently on capture frames (device valid; receipts at log lines
  2045/2198). The null-device guard at `:143-145` stays as defence.
- `src/render/envmap.cpp`: no change needed; its span tail already calls
  `SkyDrawStateRestoreChecked` before `sphere.exit`.
- Out-of-scope `src/core/main_scene.cpp:1440-1460` (CloudShield ZFUNC guard):
  source is already correct - it detects the non-canonical device legs and
  restores canonical `ZTEST=TRUE / ZENABLE=TRUE / ZFUNC=LESSEQUAL` on all three
  layers. With the sphere-capture leak fixed it should stop firing (or drop to
  rare). If it still fires, that points to another raw ZENABLE/ZFUNC writer
  outside the env capture; the guard itself needs no edit.
- Out-of-scope stale comment `src/render/env_shared.h:81-86` still says ZTEST
  is "rw-only"; the new `ZState` hand-back in `env_capture.cpp` makes that
  comment obsolete (safe to update in a later header-allowed lane).

## Before / after

| Signal | Before | Expected after |
|---|---|---|
| `[SkyRT] sphere.exit` | `ZT rw=1 drv=1 dev=0` every ~2 s | `ZT rw=1 drv=1 dev=1`, `ZF drv=4 dev=4` |
| `[CloudShield] ZFUNC guard` | every ~10 s `zfunc=8 zen=0` | absent / rare |
| `[ZState] restore why=skydrawstate_restore` | n/a | fires once when drift repaired (throttled, change-only) |
| HeightFog | draws; unchanged | draws steady, receipts unchanged (`n=1/64`) |
| Horizon seam / ~2 s flash | present | gone (device Z-test matches caches across capture) |

## Validation

- `cl /Zs` syntax-only on the two edited TUs (live game pid untouched; no
  build/deploy, no E:\games writes):
  `env_capture.cpp` + `env_probe.cpp` -> only pre-existing
  `C4005 '_CRT_SECURE_NO_WARNINGS'` macro redefinition warning, exit 0.
- Not run (out of lane): full build, runtime log capture.

Fix type: fix | Duration: 12min | Files: src/render/env_capture.cpp, src/render/env_probe.cpp, docs/reports/sky-seam-flash-fix.md
