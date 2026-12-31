# Cutscene Vehicle Flicker Fix

## Objective
Fix residual vehicle-only 1-frame sun flicker during cutscene (yellow TAXI top-down) where taxi body alternated ~2x brighter on sporadic frames while road/sky/ambient stayed unchanged.

## Mechanism (code-proven)
- `src/render/vehicle_specular.cpp::uploadLights()` uploaded sun via `pipeUploadLightColor(pDirect, REG_directCol)` (gated on `RpLightGetFlags(pDirect) & rpLIGHTLIGHTATOMICS` in `pipeline_lights.cpp::pipeUploadLightCore`). When flag off, core zero-uploaded sun (`pipeUploadZeroCore`) -> vehicle went ~2x darker for that draw. Direction upload used same gated path.
- `vehGuardUploadedLightColor()` only clamped when flag was ON; it did not restore a zeroed sun.
- `src/render/envmap.cpp::CRenderer::RenderFadingInBuildings()` called `DeActivateDirectional(); SetAmbientColours(); CVisibilityPlugins::RenderFadingBuildings();` and never restored the directional atomics flag. This left `rpLIGHTLIGHTATOMICS` off after the fading-building pass, so subsequent vehicle draws in the same frame/window saw a cleared flag and uploaded zero sun. This matches the cutscene log (`[wx_skip] special colour state active ... weather override skipped`, `[InteriorSun] active=1 reason=interior`, `[PipeLights] col0` alternating real values / gated drops, `[VehParity] amb=(0.360) sun=(0.523) atest=1/1` only on logged draws).
- The game legitimately toggles the flag around entity renders (paired Activate/Deactivate per gta-reversed refs in task). The 1-frame alternation comes from a pass that deactivates but does not reactivate (fading buildings) plus cutscene entity-render pair timing.

## Fix
1. **envmap.cpp `RenderFadingInBuildings`**: save `rpLIGHTLIGHTATOMICS` state before `DeActivateDirectional()` and restore it after `CVisibilityPlugins::RenderFadingBuildings()` only when it was active before. Null-guards on `pDirect`/frame. Does not force flag on when it was intentionally off.
2. **vehicle_specular.cpp `uploadLights()`**: non-legacyFaithful flicker-immune hold. If sun flag is off but was active on the previous frame, temporarily set `rpLIGHTLIGHTATOMICS` for the duration of the existing gated sun color+direction upload (same code path/values as live), then restore flag and decrement a 1-frame hold counter. A sustained intentional off (>1 frame) still uploads zero. `legacyFaithful` keeps the vanilla gated path unchanged. Normal flag-on frames identical (no force).
3. **Receipt**: `[VehSun] flag=%d used=%s col=(%.3f,%.3f,%.3f)` (`used=live|hold|zero`), change-only or 1s throttled. Also existing `[VehParity]` still reports actual uploaded sun.

## Hardening / leak / fault pass
- Null guards: `pDirect` checked before all flag reads/writes; `RpLightGetFrame(pDirect)` checked in envmap save. Extra-light slot/count/null guards unchanged.
- No NaN: sun color still sanitized via existing `vehSpecRangeSanitize` / `vehGuardUploadedLightColor` path.
- No heap allocs, no refcount changes, no new globals beyond file-static scalars.
- Flag is restored immediately after upload (single-threaded render; no early return between set/restore).
- Legacy path preserved.

## Diff (this lane's edits only)
- `src/render/envmap.cpp`: `CRenderer::RenderFadingInBuildings` save/restore directional atomics flag.
- `src/render/vehicle_specular.cpp`: added `[VehSun]` receipt + 1-frame hold logic around sun upload.

## Next-run verification receipts
Greps (in `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`):
- `grep "\[VehSun\]" skygfx_dbg.log | tail -n 80`  (expect no alternating `flag=0 used=zero`/`flag=1 used=live` per-frame during taxi cutscene; may see `flag=0 used=hold col=(...)` for a single dropped frame, then stable `live`)
- `grep "\[PipeLights\]" skygfx_dbg.log | tail -n 80` (col0 should remain stable, no zero-sun drops)
- `grep "\[VehParity\]" skygfx_dbg.log | tail -n 40` (sun should remain non-zero during cutscene)
- `grep "wx_skip\|InteriorSun" skygfx_dbg.log | tail -n 40` (context unchanged)

## Build
- Command: `python tools/fast_build.py --fastest` (run from repo root; retried 3x after fixing own compile error)
- Result: **BUILD FAILED (blocked by unrelated out-of-scope tree errors, not by this lane's files)**
- My files compiled OK (objs present):
  - `build/obj/Release/vehicle_specular.obj` 82946 bytes, 2025-12-25 21:47 (local)
  - `build/obj/Release/envmap.obj` 139601 bytes, 2025-12-25 21:45 (local)
- Errors (verbatim, unrelated/out-of-scope):
  1. `ERROR: LINK : fatal error LNK1181: cannot open input file 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\postfx_atmos.obj' [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]` (transient incremental obj missing; exit 1)
  2. `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\render\postfx_atmos.cpp(274,4): error C2660: 'atmosRestorePSConsts': function does not take 1 arguments ... (also 306,665)` (postfx_atmos.cpp, outside scope)
  3. `ERROR: \src\render\postfx_atmos.cpp(1,1): error C1083: Cannot open source file: '..\src\render\postfx_atmos.cpp': No such file or directory` (postfx_atmos.cpp missing/renamed in dirty tree; outside scope)
- Existing deployed ASI (NOT rebuilt by this run): `E:\games\gtasa_skygfx_plus\skygfx.asi` 2729984 bytes, Dec 25 21:46 (+07)
- Exit code (last run): 1

## Notes
- `envmap.cpp` has pre-existing unrelated uncommitted changes in the worktree; this lane only touched `CRenderer::RenderFadingInBuildings`.
- `pipeline_lights.cpp` not modified (no change needed; gate/receipt already correct).
