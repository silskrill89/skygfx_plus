# Perf: 2D env cadence + debug readback gating

## Lane objective + budget
- **Objective (this lane):** (1) Replace 2D sphere env capture cadence in `src/render/envmap.cpp` with a wall-clock ~100 ms / 10 Hz gate + stationary-camera reuse; skip expensive capture work on skipped frames while keeping the main-frame render list build; gate `EnvProbeCaptureLuma` to debug/10 s. (2) Gate debug white-frame/stage readbacks behind `postfxDumpDebug != 0` and gate `SkyRTProbe` to debug/10 s.
- **Budget:** no build, no game run, no INI/config/menu/preset edits, no `E:\games` writes. Syntax check only (`cl /Zs`, VS2022 x86). Scope limited to the 4 named source files + this report.

## Scope verified (idempotent pre-write grep)
- `envmap.cpp`: `ENVMAP_UPDATE_INTERVAL` frame-tick gate at cadence block; `EnvCadenceDecide` at `:818`; capture span calls `CRenderer__ConstructRenderList()` at `:1225`, `CarPipe::RenderReflectionScene()` at `:1265-1276`, `EnvProbeCaptureLuma("sphere.luma")` at `:1279`; main-frame `CRenderer__ConstructRenderList()` at `:1521`; `EnvCubeCapture` independent 120 ms/face gate unchanged.
- `env_probe.cpp`: `EnvProbeCaptureLuma` used `dbglog_throttle(site)` (~2 s) and did 256^2 `GetRenderTargetData` readback; `SkyRTProbe` used per-site 2 s throttle.
- `postfx_receipts.cpp`: `FxWhiteFrameDue()` already gates on `needReceipt (postfxDumpDebug!=0) || needClamp (bloomEnable && !IsGameInMenuOrPaused())` — entry sample/clamp path preserved.
- `postfx_wfreceipt.cpp`: `FxPostWfTonemapInputSample` (`:169-174`), `FxPostWfStageSample` (`:200-231`), `FxPostWfReceiptExit` (`:269-307`) performed full-res RT0 readbacks regardless of debug.

## Exact edits

### 1) `src/render/envmap.cpp` (2D env cadence)
- `src/render/envmap.cpp:134-165` — replaced frame-tick cadence constants/state with wall-clock + stationary state:
  - `ENVMAP_UPDATE_INTERVAL_MS = 100` (10 Hz), `ENVMAP_CAM_STILL_DIST_SQ = 0.25^2`, `ENVMAP_CAM_STILL_COS = cos(0.5deg)`.
  - Added `envUpdateLastWallMs` / `envUpdateHasWallMs`.
  - Kept renderFrame keys as diag-only (`envUpdateLastRenderFrame/HasRenderFrame`).
  - Added bounded counters `env2dCaptureCount`, `env2dSkipCount`.
- `src/render/envmap.cpp:811-893` (`EnvCadenceDecide`) — replaced renderFrame-tick gate with wall-clock gate:
  - Forces render on reset/raster/size/pipe change (caller `forceRender`) and teleport (`>30m`, existing threshold).
  - Stationary reuse when pos delta `<0.25m` and rotation `<0.5deg` (at/up dot >= cos(0.5deg)) when previous LTM exists; falls back to position-only stillness when no previous LTM.
  - Frozen-world + stationary + same FB still reuses (existing safety preserved).
  - Consumer-absent gate preserved (`gateConsumer`, capped by existing `ENVMAP_NO_CONSUMER_MAX_SKIPS`).
  - Wall-clock due: `!hasWallMs || (GetTickCount() - envUpdateLastWallMs) >= 100ms`.
  - On render: updates wall clock + diag frame keys, increments capture counter. On skip: increments skip counter.
  - Bounded receipt `[Env2D]` once per few seconds via `dbglog_throttle("Env2D_cadence")` (captures/skips/render/force/stationary/consumerAbsent/intervalDue/frozen/dtMs). Max 1 line per throttle window.
- `src/render/envmap.cpp:1465-1521` (call site) — **no structural change needed**: skipped frames already skip `RenderSphereReflectionsSwappedSpan` (which contains internal `CRenderer__ConstructRenderList()` at `:1225`, `CarPipe::RenderReflectionScene()`/`RenderReflectionScene()` at `:1265-1276`, and `EnvProbeCaptureLuma` at `:1279`); main-frame `CRenderer__ConstructRenderList()` at `:1521` still runs on all paths. `EnvCubeCapture` remains inside the doRender block (independent 120 ms/face gate inside `EnvCubeCapture` unchanged).
- Shared helper note: `EnvCadenceDecide/Commit` signature unchanged (`env_shared.h` untouched). The wall-clock/stationary policy now applies consistently to all 2D env cadence callers (`envmap.cpp` sphere, `env_capture.cpp` leeds, `neo_env.cpp` CarPipe path), which matches the "2D env capture cadence" intent and avoids mixed frame/wall semantics.

### 2) `src/render/env_probe.cpp` (EnvProbeCaptureLuma / SkyRTProbe gating)
- `src/render/env_probe.cpp:156-176` (`EnvProbeCaptureLuma`) — added debug/10s gate before readback:
  - Debug mode (`config->postfxDumpDebug != 0 || config->diagLevel <= 0`): keep existing per-site `dbglog_throttle(site)` behavior (2s).
  - Non-debug: allow at most once per 10,000 ms (global static `s_lastEnvProbeMs`), preventing 256^2 `GetRenderTargetData` on normal gameplay cadence.
- `src/render/env_probe.cpp:201-217` (`SkyRTProbe`) — same policy:
  - Debug mode: existing per-site `dbglog_throttle(site)`.
  - Non-debug: global 10,000 ms gate (`s_lastSkyRTProbeMs`). No readback here, but avoids per-frame COM state queries / log spam on hot paths.

### 3) `src/render/postfx_wfreceipt.cpp` (debug readback gating)
- `src/render/postfx_wfreceipt.cpp:169-176` (`FxPostWfTonemapInputSample`) — returns before `FxPostWfSampleRT0` unless `postfxDumpDebug != 0` (entry sample for bloom white clamp remains separate/active).
- `src/render/postfx_wfreceipt.cpp:217-240` (`FxPostWfStageSample`) — returns before full-res RT0 readback unless `postfxDumpDebug != 0`.
- `src/render/postfx_wfreceipt.cpp:273-284` (`FxPostWfReceiptExit`) — returns before exit RT0 readback / `[WfStage]` emit / `[WhiteFrame]` text path unless `postfxDumpDebug != 0`. Keeps white-frame receipt text behind DumpDebug as requested.

### 4) `src/render/postfx_receipts.cpp` (verified, no change)
- `src/render/postfx_receipts.cpp:471-488` (`FxWhiteFrameDue`) unchanged. It already samples when either debug receipt is needed OR bloom clamp needs it (`needClamp = bloomEnable && !IsGameInMenuOrPaused()`), so the entry `FxPostWfSampleRT0(&s_pfWfEntry)` clamp path remains intact while debug is off.

## Expected ms savings (est., GTX 1070 / DXVK / 1080p; no profiler run)
- **2D env cadence (main win):** from every display frame capture to <=10 captures/sec, and 0 captures while camera stationary (pos <0.25m, rot <0.5deg). Skips avoid internal `CRenderer__ConstructRenderList()` + world reflection render pass (`CarPipe::RenderReflectionScene` / `RenderReflectionScene`) + sky clear/draw in span. Expected **~1.5-3.5 ms smooth, ~6-15 ms heavy** when previously rendering every frame (matches plan #1). Stationary scenes can save the full capture cost continuously.
- **EnvProbeCaptureLuma gating:** removes 256x256 `GetRenderTargetData` readback from ~0.5/s (2s throttle) to once/10s in non-debug (or 2s only in debug). Expected **~0.05-0.2 ms avg**, small hitch reduction under DXVK.
- **SkyRTProbe gating:** removes COM GetRenderTarget/GetViewport/GetRenderState/log work from 2s cadence to 10s in non-debug. Small CPU/driver saving (**<0.05 ms avg**) but removes avoidable render-thread COM calls.
- **Wf tonemap/stage/exit readback gating:** when `postfxDumpDebug==0` (default path), removes up to 2 full-res 1920x1080 `GetRenderTargetData` readbacks per due frame (tonemap input + exit) plus up to 16 stage readbacks over early due frames. Due cadence remains 30 frames normal / 8 cutscene. Expected **~0.1-0.5 ms avg, avoids 5-20 ms sync spikes** on due frames (matches plan #9). Entry sample remains for bloom white clamp only.

## Risks / parity notes
- **Reflection staleness:** 10 Hz update can lag reflections by up to ~100 ms during motion; stationary reuse freezes reflection updates while camera is still (animated vehicles/peds/lights in reflection may update only after camera moves or next forced/rendered interval). Accepted tradeoff per task; force-render on reset/raster/size/pipe change and teleport limits wrong-content risk.
- **Stationary threshold:** 0.25m/0.5deg is small; fast-but-smooth camera pans will leave stationary=false and still follow 10 Hz wall clock. Rotation check uses LTM at/up dot; if LTM unavailable, only position threshold applies.
- **Shared cadence:** leeds/neo env paths now also use wall-clock/stationary policy (same helper). This is consistent and reduces duplicate cost but is a behavior change for those paths too (no signature/API change).
- **Debug visibility:** with `postfxDumpDebug==0`, `[WhiteFrame]`/`[WfStage]`/tonemap-input debug readbacks are suppressed; `EnvMap sphere.luma` and `SkyRTProbe` receipts drop to 10s cadence. Entry clamp sample (`s_pfWfEntry`) still runs when bloom clamp needs it, preserving white-fade/cutscene clamp behavior.
- **No INI/preset/menu/config changes made.**

## Validation
- **Syntax check (`cl /Zs`, VS2022 Enterprise x86 via `vcvars32.bat`):** PASS for all 4 edited files.
  - `src/render/envmap.cpp` -> `cl /Zs` OK (filename-only output, no errors)
  - `src/render/env_probe.cpp` -> `cl /Zs` OK
  - `src/render/postfx_receipts.cpp` -> `cl /Zs` OK (unchanged file, sanity-checked in scope)
  - `src/render/postfx_wfreceipt.cpp` -> `cl /Zs` OK
- Commands/logs were run under temp bat: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\skygfx_syntax_check2.bat`; outputs captured to `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\cl_*.txt`.
- **Not run:** `tools/fast_build.py`, MSBuild, game launch, runtime perf capture (not requested/forbidden by lane).

Fix type: perf (env capture cadence + debug readback gating) | Duration: ~session (no build) | Files: src/render/envmap.cpp, src/render/env_probe.cpp, src/render/postfx_receipts.cpp, src/render/postfx_wfreceipt.cpp, docs/reports/perf-env-cadence-readbacks.md
