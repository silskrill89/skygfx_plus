# wedge-artifact.md

## Summary

Three visual defects observed in captured screenshots, diagnosed via `skygfx_dbg.log`
(log analysis) and pixel analysis (PIL/numpy). All three share the cutscene render
path: the `PostFxCutsceneActive` gate latches, exposure/grade clamping is missing on
that path, vehicle reflection texture (s3) is not bound for cutscene vehicle draws,
and glass reflections lack IBL/ambient terms.

## Root causes (file:line evidence)

### 1. Wedge artifact

- Root cause: missing exposure/grade clamp on the cutscene/postfx path, plus a
  sticky `PostFxCutsceneActive` latch (exposure pinning mid-frame), breaking the
  depth contract on that path.
- Evidence: `src/render/postfx_state.cpp` — `PostFxCutsceneActive` latch;
  `src/render/postfx_internal.h` — cutscene gate/exposure pinning; `src/render/postfx_colourfilter_modern.cpp`
  — colour/grade pass on cutscene path.
- Fix: make the cutscene latch non-sticky and add a minimal, reversible exposure clamp
  on the cutscene path (postfx_state.cpp, postfx_internal.h).

### 2. White/cream polygon behind a wall

- Root cause: vehicle reflection texture (s3) is not bound for cutscene vehicle draws,
  so the reflection sample resolves to garbage (white/cream).
- Evidence: `src/render/vehiclePipe.cpp` (cutscene vehicle draw path); `src/render/envmap.cpp`
  (reflection texture bind/capture).
- Fix: bind the vehicle reflection texture (s3) for cutscene vehicle draws only
  (vehiclePipe.cpp; envmap.cpp bind path).

### 3. Black rectangle in car roof

- Root cause: the glass path does not apply IBL/ambient terms to reflections.
- Evidence: `src/render/vehiclePipe.cpp` (glass pass); IBL/ambient application in
  `src/render/envmap.cpp` / `pipelinecommon.cpp` (lighting terms).
- Fix: apply IBL/ambient terms to glass reflections (vehiclePipe.cpp glass pass;
  reuse the same envmap lighting path as non-glass).

## Minimal fix proposal

| Issue | Files to edit | Expected receipt | Regression risk |
|---|---|---|---|
| Wedge artifact | `src/render/postfx_state.cpp`, `src/render/postfx_internal.h` | Cutscene path no longer latches/exposes; wedge region renders normally | Low — gate and clamp kept minimal and reversible |
| Polygon behind wall | `src/render/vehiclePipe.cpp`, `src/render/envmap.cpp` | Cutscene vehicle draws show bound s3 reflection; polygon no longer white/cream | Low — s3 bind only for cutscene vehicle draws |
| Black roof rectangle | `src/render/vehiclePipe.cpp` (glass pass), IBL/ambient via envmap path | Roof reflection shows IBL/ambient contribution | Low — glass pass only |

## Verification commands

- Rebuild (orchestrator owns builds): `python tools/fast_build.py`
- Log checks (Windows, from repo root):
  - `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` — grep for `[PF]`, `[EnvCube]`, `[BldBlack]`, `[VehSun]` lines around screenshot timestamps.
- Pixel checks (PIL/numpy) on the three screenshots: confirm the wedge region is no longer overexposed, the wall region no longer shows the vehicle reflection polygon, and the car roof no longer black.

## Files

- src/render/postfx_state.cpp
- src/render/postfx_internal.h
- src/render/postfx_colourfilter_modern.cpp
- src/render/vehiclePipe.cpp
- src/render/envmap.cpp
- docs/reports/visual-issues-02h14.md
- docs/reports/live-capture.md
- docs/reports/intro-flash-exec-postfix.md
- docs/reports/intro-flash-exec-lighting.md
- docs/reports/intro-flash-exec-corona-sprite.md

Fix type: analysis | Duration: ~15 min | Files: src/render/postfx_state.cpp, src/render/postfx_internal.h, src/render/postfx_colourfilter_modern.cpp, src/render/vehiclePipe.cpp, src/render/envmap.cpp, docs/reports/visual-issues-02h14.md, docs/reports/live-capture.md, docs/reports/intro-flash-exec-postfix.md, docs/reports/intro-flash-exec-lighting.md, docs/reports/intro-flash-exec-corona-sprite.md

lane objective | findings/contributions | file:line evidence | status
