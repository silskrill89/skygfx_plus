# motion_fx / tree-sway analysis (T12 lane, 2026-12-20)

`src/render/motion_fx.cpp` was simplified with behaviour preserved; the notes below
are the durable part of that report (the lane's summary was folded into context and
this file keeps the findings retrievable).

## Simplifications landed
- Sanity band deduplicated: the identical ±0.25 clamp chains in
  `TreeWind_ApplyToTransform` and `TreeWind_OnEntity` became one `motionFx_clampLean()`.
- WIND-ownership test deduplicated into `motionFx_windOwned()` (was open-coded in both consumers).
- NaN guard added in `treeWind_computeLean` (was absent): outputs pass through
  `motionFx_nanToZero()` (ordered `v == v` test), so NaN from `CWeather::Wind`/`WindDir`
  can never reach a frame matrix.
- Redundant mask removed: `((ticks & 0xFFFF) >> 12) & 0x0F` → `(ticks >> 12) & 0x0F`.
- Hook body: two early-outs merged; clump/pause/`0x72C950` findings documented inline.

## Reviewed as "dead" but deliberately kept
- `motionFx_noiseAmp` identity seam (documented one-function restore).
- `treeWind_modelInfoPtrs` null guard (audit guard).
- `Wind_ClockMs` / `Wind_ComputeLean` seams (live).

## Stock-vs-ours (from capstone disassembly of stock `0x534E90`)
- Stock does **not** test the rw object type: it leans `rwObject->parent`'s frame for
  any type, so clump trees sway in stock. Our atomic-only bail (kept per spec) **drops
  clump sway**; a follow-up needs `TreeWind_OnEntity` to accept clump/RwObject
  (header change, was outside the lane's scope).
- Stock bails on pause/menu flags `0xB7CB48`/`0xB7CB49` (`0xB7CB49` = "Game freeze /
  Menu show") and calls `0x72C950` with the entity position + at vector before
  `RwFrameUpdateObjects`. Neither is reproduced in ours; `0x72C950` is unidentified
  and needs an RE pass.
- Palm test differs slightly: stock `(m_flags & 0x7800) == 0x1000` vs ours
  `(m_flags & 0x1000) != 0` - equivalent for exclusive nSpecialType values.

## Move suggestion (reported, not performed)
- Wind field math (`s_windTable`, `treeWind_computeLean`, `treeWind_modelInfo*`,
  `IsTreeAtomic`, `TreeWind_UploadWindExt`) is tree-sway-specific → fits `treeWind.cpp`.
- The motion clock (`treeWind_clock`, `Wind_ClockMs`, `MotionFxClockSeconds`) is family
  infrastructure → stays in `motion_fx.cpp`.
- Optional; the header documents the fold as deliberate.

## Build
- Assigned `fast_build` exited 1 at shader validation (VehiclePBR_Modern X3017 - another
  lane's file), not caused by `motion_fx.cpp`.
- Compile-only MSBuild produced `motion_fx.obj` (20:01:18 from source 20:01:10) with no
  error; the run then hit a `main.obj` permission lock from a concurrent build.
- No full DLL link/deploy was performed by the lane.
