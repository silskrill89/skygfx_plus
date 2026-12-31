# Intro cutscene flashing-lights — vehicle c22/c23 (PBR paint vs Glass_Vehicle) contract fix

Lane: implementation (executor). Write scope honored: `src/render/vehiclePipe.cpp`,
shaders left untouched, this report only. No build/deploy, no `taskkill`, no game-dir
writes; `gta_sa.exe` untouched.

## Objective / budget
- Remove the PS `c22/c23` register-alias hazard between `Glass_Vehicle` (glassParams /
  lightParams) and `VehiclePBR_Modern` (`main` pbrParams/paintNoise, `main_rubber`
  tireParams/tireParams2), so a glass/light draw can never inherit a PBR paint tuple and
  PBR paint can never inherit a glass tuple.
- Preserve: BP cube wiring (`c46.z`, s6 bind), glass reflection fix (`Glass_Vehicle`
  safeTint etc.), `vehReceiptGate` / `[VehGlass2]` tuple gates, `vehDedupePBR` single
  upload contract, `legacyFaithful`, SEH/__finally hand-backs.

## Audit evidence (current-tree lines)

### Register alias (device-level shared state)
- `shaders/ps/VehiclePBR_Modern.hlsl:61-62`
  `pbrParams : register(c22)` / `paintNoise : register(c23)` (used by `main()` at
  :514-526 and by `main_rubber` at :1284-1286).
- `shaders/ps/Glass_Vehicle.hlsl:30-31`
  `glassParams : register(c22)` / `lightParams : register(c23)` (read :124-128, :175).
- `shaders/ps/Rubber_Vehicle.hlsl:32-33` (`tireParams`/`tireParams2`, the modern rubber
  entry compiles from `VehiclePBR_Modern.hlsl [main_rubber]` — `shader_variants.cpp:95`).
- Only writer of c22/c23 in the whole tree: `pipeUploadPBR()` —
  `src/render/pipelinecommon.cpp:60-67` (`RwD3D9SetPixelShaderConstant(22, c, 2)`).

### Vehicle draw-path audit (before this fix)
- `CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR` has a **per-callback** tracker:
  `VehBindDedupe vehDedupe; vehDedupeInit(&vehDedupe);` (pre-fix `vehiclePipe.cpp:2831-2832`,
  now `:2868-2869`); struct/cache in `src/render/vehicle_state.h:72-79` and
  `src/render/vehicle_state.cpp:662-670` (`vehDedupePBR` skips only on a byte-identical
  7-float tuple while `pbrValid`).
- Every draw branch in the EnvPBR callback called `vehDedupePBR` before its draw:
  glass/light (pre-fix `:2928` and `:2976`), rubber (`:3371`), opaque PBR paint (`:3779`).
  No path reached `D3D9Render`/`D3D9RenderDual` with `Glass_Vehicle`,
  `Rubber_Vehicle_Modern` or `VehiclePBR_Modern` without a preceding `vehDedupePBR`.
- Other `VehiclePBR_Modern.hlsl` entries bound by legacy callbacks were checked and do
  **not** read c22/c23: `main_specCarFx` (:955), `main_mobileVehicle` (:972),
  `main_normMapVehicle` (:1003), `main_ps2EnvSpecFx` (:924); the legacy callbacks bind
  `envCarPS`/`simplePS`/`specCarFxPS`/`mobileVehiclePipePS`/`ps2EnvSpecFxPS`, none of
  which declare c22/c23. (`main_building` reads c22/c23 but is driven by `buildingPipe.cpp`,
  outside this lane.)
- **Finding:** the S-7 "glass follows paint without re-upload" path is not reachable in the
  current EnvPBR callback only because (a) the tracker is fresh per callback and (b) every
  branch happens to call `vehDedupePBR`. That guarantee was **implicit**: the cache key
  carried no shader-family identity and nothing invalidated the cache at branch
  boundaries. In addition the glass/light branch had **two** `vehDedupePBR` call sites
  (light vs glass sub-branch), not one.
- **Out-of-scope finding (flagged, NOT edited):** `buildingPipe.cpp` keeps a *static*
  cross-callback c22/c23 cache `s_bldLastPBRValid` (`buildingPipe.cpp:146`, checked at
  `:4217-4223`, reset only at `:171`/`:5341`). If a building PBR BRDF repeats across a
  vehicle EnvPBR callback (which overwrites c22/c23 with paint/glass/rubber tuples), the
  building draw skips `pipeUploadPBR` and inherits the vehicle tuple. That belongs to the
  building/PBR lane; it is the one true cross-callback stale-c22/c23 path found in this
  audit.

## Fix (`src/render/vehiclePipe.cpp` only)
1. **Explicit branch-family invalidation helper** (`:2448-2463`):
   `vehPBRConstFamilyEnter(VehBindDedupe *d, int *curFamily, int newFamily)` —
   families `GLASS(1)` / `RUBBER(2)` / `PBR(3)`; on any family change it sets
   `d->pbrValid = false` (forces the next `vehDedupePBR` to upload) and returns true
   when an already-uploaded family was invalidated.
2. **Per-callback family state** (`:2871-2872`): `int vehConstFamily = VEH_CONST_FAMILY_NONE;`
   next to `vehDedupeInit`.
3. **Glass/light single upload site** (`:2958-3059`): both sub-branches now only fill
   `glassC22[3]` / `glassC23[3]` locals; the one `vehDedupePBR` call (`:3058-3059`) runs
   after `vehPBRConstFamilyEnter(..., VEH_CONST_FAMILY_GLASS)` (`:3056-3057`) so a
   glass/light mesh following a paint or rubber mesh in the same atomic always re-uploads
   its glass/light tuple. Existing receipts (`[VehLight]`, `[LensFinal]`, `[VehGlass]`)
   formats unchanged.
4. **Rubber** (`:3450-3452`): family enter `VEH_CONST_FAMILY_RUBBER` before its
   `vehDedupePBR`.
5. **Opaque PBR paint** (`:3862-3864`): family enter `VEH_CONST_FAMILY_PBR` before its
   `vehDedupePBR`, so paint following glass/lens in the same atomic never reuses the
   glass cache entry.
6. **New bounded receipt** `[VehPBRConst]` (`:3060-3082`), same `vehReceiptGate` policy
   (first 8, change after >=5 s, 60 s summary), change-only signature
   `tex/light/forced`; logs the glass/light tuple actually uploaded and whether a family
   switch forced it.
7. `vehDedupePBR`/`pipeUploadPBR` remains the only c22/c23 writer; dedupe still skips
   identical tuples within a same-family run (perf contract preserved). No shader edits
   needed (ps_3_0 registers unchanged, cso identity unchanged).

## Expected receipts (next run)
- New: `[VehPBRConst] frame=... path=glass|light tex='...' forced=0|1 c22=(r,g,b,opacity) c23=(isLight,lightBoost,tintStrength,0)`
  - `forced=0` on the first glass/light mesh of a callback (fresh tracker),
    `forced=1` when a glass/light mesh follows a paint/rubber mesh of the same atomic.
  - `c22/c23` must match `[LensFinal]`/`[VehLight]` inputs for that model/tex.
- Existing formats unchanged: `[VehGlass2]`, `[Glass]`, `[VehGlassRefl]`, `[VehRefl]`,
  `[LensFinal]`, `[VehLight]`, `[VehPerf] EnvPBR dedupe skips: ... pbr=...`.
- No `[VehLight]`/`[LensFinal]` value changes expected; `legacyFaithful=1` still forwards
  to the vanilla callback before this code (`vehiclePipe.cpp` EnvPBR head).

## Validation
- `cl /Zs` (syntax-only, VS2022 x86 vcvars32, project include dirs/defines from
  `build/skygfx.vcxproj`) on `src/render/vehiclePipe.cpp`: **exit 0** (only harmless
  C4005 `_CRT_SECURE_NO_WARNINGS` redefinition from `src/skygfx.h:2` vs the command-line
  define; no errors).
- `python tools/fast_build.py --check-shaders`: **113 passed, 0 failed** (3.51 s) —
  shader sources untouched, run as read-only confirmation.
- NOT run: `tools/fast_build.py` build/deploy, `--fastest`, taskkill, game-dir writes
  (orchestrator owns builds; user may relaunch).

Fix type: bugfix+hardening (CPU c22/c23 family-boundary invalidation + single glass upload site + bounded receipt) | Duration: 2026-12-26 04:50–05:03 UTC | Files: src/render/vehiclePipe.cpp, docs/reports/intro-flash-exec-veh-contract.md
