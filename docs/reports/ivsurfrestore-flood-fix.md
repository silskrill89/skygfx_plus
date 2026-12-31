# [IVSurfRestore] log flood fix

Date: 2026-12-25 (UTC)
Scope: `src/render/vehiclePipe.cpp` only.

## Problem

The 2026-12-25 13:49-13:55 run (build 2,954,240) logged 40,050 `[IVSurfRestore]`
lines in ~7 minutes (~100/s), 14.6 MB, hitting the 16 MB log cap.

Cause: the receipt gate was

```cpp
if(dbglog_throttle("IVSurfRestore") || s_ivSurfRestoreLastFrame != ivFrameNow)
```

and `RWSRCGLOBAL(renderFrame)` increments every rendered frame (and can advance
several times between two draws), so the "frame changed" branch fired on
essentially every IV mesh draw. `dbglog_throttle` has a 2 s window but was
completely bypassed by the OR.

Location: `CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2`, IV-surfProps
restore block (originally lines 689-697).

## Fix (logging only)

The `c`-surfProps restore upload (`RwD3D9SetVertexShaderConstant(REG_surfProps,
ivSurf, 1)`) and its finite/domain guards are byte-identical to before. Only
the receipt gate changed:

- First 8 receipts per process always emitted, exact old line format and fields
  (`[IVSurfRestore] frame=%u tex='%s' amb=%.3f diff=%.3f prelit=%d`).
- After that, a receipt only when the logged tuple (`tex`, `amb`, `diff`,
  `prelit`) changed AND >= 1800 frames (~30 s @60 fps) since the last receipt.
- Otherwise a summary line every >= 3600 frames (~60 s @60 fps):
  `[IVSurfRestoreSum] frame=.. n=<draws seen> changed=<tuple changes> logged=<receipts so far> tex=... amb=... diff=... prelit=...`.
- All state is POD statics with constant initializers (no dynamic init, no
  guard, per `/Zc:threadSafeInit-`). No allocations, no COM refs. The last tex
  name is stored in an owned 64-byte buffer with bounded `strncpy` + explicit
  NUL, so no pointer into game texture memory is retained between frames.
- `legacyFaithful` and the restore logic untouched.

## Receipt budget

| | lines / 7 min run |
|---|---|
| before | ~40,050 (~95/s) |
| after (worst case: change every 30 s) | 8 + ~14 = ~22 |
| after (no change) | 8 + ~7 summaries = ~15 |

## Validation

- `python tools/fast_build.py --fastest` -> exit 0, 96 shaders up-to-date,
  0 failed; MSBuild + deploy OK, `E:\games\gtasa_skygfx_plus\skygfx.asi`
  2,954,752 bytes (post-build deploy verified).
- `grep -c "IVSurfRestore" skygfx.asi` -> 2 (both `[IVSurfRestore]` and
  `[IVSurfRestoreSum]` present in deployed ASI).

Fix type: logging | Duration: 2026-12-25T14:00Z-2026-12-25T14:00Z | Files: src/render/vehiclePipe.cpp
