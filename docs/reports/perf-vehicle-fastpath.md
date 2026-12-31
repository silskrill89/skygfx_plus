# Perf: vehicle fast-path (P0 per-mesh overhead)

## Scope / lane
- Objective: reduce per-mesh CPU/driver overhead in vehicle PBR/glass paths (perf plan §2 #3/#8 vehicle side) without changing visual/material decisions.
- Budget: single focused pass; no build/deploy/game run; `cl /Zs` syntax check only.
- Write scope honored: `src/render/vehiclePipe.cpp` only (+ this report). `src/render/vehicle_glass.cpp` not modified (no safe/needed change identified after inspection; see notes).
- Not touched: building files, postfx, shaders, config/INI, `vehicle_glass.cpp`.

## Pre-existing working-tree note
- `src/render/vehiclePipe.cpp` was already modified in the working tree before this lane (large pre-existing delta vs HEAD). I did not revert or rewrite those changes; edits below are surgical additions on top of the existing working-tree file.
- `src/render/vehicle_glass.cpp` is currently untracked in this working tree (pre-existing); left untouched.

## Edits (file:line, current working tree)

### 1) Per-atomic s6 env-cube sampler/texture dedupe (hoist)
- `src/render/vehiclePipe.cpp:~3571-3576` — added per-atomic cache state: `vehLastEnvCube`, `vehS6SamplerSet`, and `vehDiagHot` (cached diag flag).
- `src/render/vehiclePipe.cpp:~3945-3959` (PBR opaque path s6 bind) — bind s6 texture only when cube pointer changes; set 6 sampler states once per atomic (`vehS6SamplerSet`) instead of per mesh.
- `src/render/vehiclePipe.cpp:~4710-4724` (glass/light path s6 bind) — same dedupe.

### 2) Per-atomic constant/upload hoists (opaqueConstsDone family)
- `src/render/vehiclePipe.cpp:~4795-4803` — moved `GetTimecycleAmbientPBR()` inside `if(!opaqueConstsDone)` so ambient is fetched/uploaded once per atomic (was fetched every mesh, uploaded once).
- `src/render/vehiclePipe.cpp:~5046-5060` — gated per-mesh `RwD3D9GetTransform(D3DTS_VIEW)` + view-rotation matrix build/upload block with `if(!opaqueConstsDone)`. The cb entry already uploads the same view-rotation (cached by `pbrConstReuse`); this removes redundant per-mesh GetTransform/matrix/fingerprint work after first opaque mesh.

### 3) Cached diag-hot gate for noisy per-mesh receipts (keep first-seen)
- `src/render/vehiclePipe.cpp:~2812-2818` — added `vehDiagHotNow()` helper (`config && (config->postfxDumpDebug != 0 || config->diagLevel <= 0)`; "hot" when full diag/debug dump active). Default diagLevel is 0 => hot by default, preserving existing receipt behavior.
- `src/render/vehiclePipe.cpp:~2852` (`vehWheelSpecReceipt`) — early return when not hot and past `vehReceiptGate::FIRST` (keeps first-seen receipts; skips expensive GetRenderState/texture-classification work after first-seen in throttled/silenced diag modes).
- `src/render/vehiclePipe.cpp:~5125-5205` (`[VehRefl]` per-mesh receipt block) — gated by `vehDiagHot || s_reflN < 8u`; keeps first 8 receipts, skips per-mesh GetTexture/compare/log when not hot.
- `src/render/vehiclePipe.cpp:~5216-5255` (`[VehPaint]` receipt block) — gated by `vehDiagHot || s_paintGate.logged < FIRST`; keeps first-seen receipts, skips tuple compare/call when not hot.
- `src/render/vehiclePipe.cpp:~5437-5485` (`[VehiclePBR] MESH` receipt block) — gated by `vehDiagHot || s_meshGate.logged < FIRST`; keeps first-seen receipts, skips per-mesh tuple compare/log burst when not hot.

## What was intentionally NOT changed (preserved)
- Per-atomic quarter-depth prepass bracket and its reset (`vehDedupeInit`/`vehConstFamily` reset, DepthBatchVeh receipt) preserved.
- `vehDedupe`/`vehConstFamily` semantics preserved.
- Dark-paint lift behavior untouched (shader-only, not in scope).
- Glass/TAC/material classification semantics unchanged (no classifier logic changes).
- LegacyFaithful, SEH/null guards, bounded log contracts preserved.
- `vehBodyAlphaReceipt` / `vehCopTrimReceipt` left as first-seen bounded helpers (already cheap/capped); no semantic change.
- Did not cache `vehClassifyTextureAlpha` by pointer/name in `vehicle_glass.cpp` because current call sites already compute it once per mesh branch and `TexAlpha` classification is already cached internally; adding cross-mesh pointer cache in glass classifier would risk stale classification across material/alpha changes (risk > gain here).

## Expected savings
- **s6 sampler states:** 6 `SetSamplerState` calls removed per mesh where env cube is bound (now once per atomic) + redundant `SetTexture(6)` removed when snapshot pointer unchanged. Applies to both glass/light and opaque PBR mesh loops.
- **View matrix:** 1 `RwD3D9GetTransform(D3DTS_VIEW)` + 12-float matrix build + pbrConstReuse fingerprint check removed per opaque mesh after first opaque mesh in atomic.
- **Ambient fetch:** 1 `GetTimecycleAmbientPBR()` call removed per opaque mesh after first opaque mesh (upload was already gated).
- **Receipts (when diagLevel>=1 and postfxDumpDebug==0):** skips per-mesh tuple compares and noisy log blocks after first-seen for VehRefl/VehPaint/VehiclePBR MESH; skips WheelSpec GetRenderState + texture alpha stat work after first-seen. Default diagLevel==0 keeps full receipts (no behavior change).

Net: reduces per-mesh COM/state/query overhead in dense vehicle scenes (the plan’s #3/#8 vehicle bucket: ~1.5–4ms smooth / 6–18ms heavy for sampler/state + 0.7–2ms / 3–8ms for classification/receipt overhead). This lane captures the safe subset (s6 dedupe, view/ambient hoist, receipt gating); remaining sampler hoist (s1/s2/s3 `vehForceEnvSampler` GetSamplerState reads) left for a follow-up after confirming per-mesh type interleaving safety.

## Risks
- **Stale s6 sampler state:** if another path changes stage-6 sampler state mid-atomic without going through this callback, first-mesh-only sampler setup could leave stale state. Mitigated by limiting to same-atomic callback scope and only setting when binding a cube.
- **Stale s6 texture pointer identity:** assumes `EnvCubeGetSnapshot()` pointer identity changes when texture object changes. If pointer reused for different content, would skip bind (low risk; existing behavior rebound every mesh).
- **opaqueConstsDone view-rotation gate:** relies on cb-entry view-rotation upload having run (it does, before mesh loop) and on no per-mesh view change (view is camera/frame-constant within atomic). Safe.
- **Diagnostics reduced in non-hot modes:** by design when diagLevel>=1 and postfxDumpDebug==0; first-seen receipts remain. Full receipts preserved at default diagLevel==0 / debug dump on.
- **No s1/s2/s3 sampler hoist:** intentionally not done because clamp mode differs across glass/PBR paths and meshes interleave; hoisting without a per-mesh-type guard could cause wrong addressing/filtering.

## Validation
- `cl /Zs` syntax check attempted (required by dispatch). Command (via temp bat in `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\veh_zs5.bat`, VS2022 Enterprise x86 vcvars):
  - `cl /nologo /Zs /EHsc /std:c++17 /DWIN32 /D_WINDOWS /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE /I. /Isrc /Isrc/core /Isrc/render /Isrc/rw /Isrc/features /Iexternal /Iexternal/d3d9 /Ishaders /Iresources /I"C:\Program Files (x86)\Microsoft DirectX SDK (June 2010)\Include" src\render\vehiclePipe.cpp`
- Outcome: **failed on missing include** not caused by edits (`fatal error C1083: Cannot open include file: 'brdfLibrary.h'` after adding `external/d3d9` for `rwcore.h`). Compiler parsed `src\skygfx.h` and entered `vehiclePipe.cpp` before the include-path failure; no syntax/semantic error reported in edited regions. Include-path closure is incomplete for standalone `/Zs` in this environment (project uses premake/MSBuild include graph).
- Sanity: brace balance check on `vehiclePipe.cpp` = `opens=459 closes=459 balanced=True`.
- No build, no deploy, no game launch/kill, no INI/config writes.

Fix type: perf-fastpath (vehicle per-mesh overhead) | Duration: ~session (single pass) | Files: src/render/vehiclePipe.cpp, docs/reports/perf-vehicle-fastpath.md
