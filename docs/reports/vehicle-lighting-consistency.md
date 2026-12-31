# Vehicle lighting consistency (interior / exterior / cutscene)

## Scope
- Owned files edited: `src/render/vehicle_specular.cpp`, `src/render/vehiclePipe.cpp`
- Not edited (out of scope / other lanes): `src/core/main_ped.cpp`, `src/render/chars_*`, shadow/postfx/main_config/menu files, `vehicle_env.cpp`, `vehicle_state.cpp`, `vehicle_glass.*`
- Build: `python tools/fast_build.py --fastest` (no gta_sa.exe running)

## Trace (modern PBR / EnvPBR path, CAR_MODERN + CAR_GTAIV -> EnvPBR)

| State | VS ambient (c4) | VS sun (c5/c12) | PS ambient (c24) | PS sun (c5-c12) | Indoor IBL | Notes |
|---|---|---|---|---|---|---|
| Exterior day | `GetTimecycleAmbientPBR()` via `uploadLights()` | pDirect gated by `rpLIGHTLIGHTATOMICS`; 1-frame hold on spurious off | `GetTimecycleAmbientPBR()` (opaque/rubber) | `pipeUploadLightColorForcePS`/dir once per atomic (`opaqueConstsDone`) | IBL bound (`g_iblTex`) | Same source as buildings/peds (shared ambient chain). |
| Exterior night | same source; PBR floor/VanillaGuard applied in chain | same gating/hold | same | same | IBL bound | No shelter dampening in EnvPBR (removed earlier to stop cutscene flicker). |
| Interior / garage / tunnel | `GetTimecycleAmbientPBR()`; chain uses frozen game ambient (`GameAmbientThisFrame`), ZeroGuard/VanillaGuard always; NightCeiling + base floor exempt indoors (`AmbientIsInterior()`), PBR floor still applies (anti-black knob) | same gating/hold; 1-frame hold cannot leak >1 frame (decremented) | same | same | IBL unbound (`isIndoor` -> `SetTexture(3,NULL)`, `iblAmbientWeight` forced 0) | Matches ped/building chain; no interior-only zeroing. |
| Cutscene | same | 1-frame hold prevents 1-frame atomics drop flicker (`[VehSun]` change-only receipt); sustained off still zeroes | same | same | depends on `CGame__currArea` | Hold is bounded (1 frame) and restores flags immediately. |

## Findings / fixes
1. **EnvPBR no-GEOMETRYLIGHT ambient black risk (fixed).** `CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR` zeroed VS c4-c18 via `uploadNoLights()` when `!(flags & rpGEOMETRYLIGHT)`. IV old-callback already had the opposite fix (force `uploadLights()` for IV no-light meshes) because zero ambient made bodies near-black. Since CAR_GTAIV now dispatches through EnvPBR, the same class applied. Fix: call `uploadLights(&lightmat)` in that branch (ambient required; sun still atomics-gated inside `uploadLights()`), with throttled `[VehLights]` receipt. File: `src/render/vehiclePipe.cpp`.
2. **Ambient source consistency (audited, no change needed).** Vehicles use `GetTimecycleAmbientPBR()` for VS c4 (`uploadLights`) and PS c24 (opaque/rubber) - same chain as building/ped (`GameAmbientThisFrame` frozen game ambient, ZeroGuard, VanillaGuard day+night, interior ceiling exemption, PBR floor). No vehicle-specific raw timecycle floor bypass found in EnvPBR.
3. **Sun hold leak check (audited, no change needed).** `s_vehSunHoldFrames` is set to 1 only on active sun, decremented after one forced frame, and restored flags immediately; sustained off => zero. Cannot leak across interior/garage beyond 1 frame.
4. **VS/PS light parity (audited).** EnvPBR uploads VS lights once per atomic (flags gate) and PS lights once per atomic (`opaqueConstsDone`, frame-constant). Both use pDirect/pExtraDirectionals with atomics gating (PS uses Force variants where intended by existing code). No stale per-mesh c4/c5-c18 cache added.
5. **Legacy paths not regressed.** Legacy callbacks (PS2/Xbox/leeds/mobile/Env old) left unchanged except no edits; shelter dampening remains only in Xbox path as before (not default). `legacyFaithful` path preserved (uploadLights returns early to pAmbient path).

## Added receipt (transition-only, cap 32)
- `[VehAmbient] #<n> int=<0|1> final=(r,g,b) gameFrozen=(r,g,b) sunFlag=<0|1> sun=<live|hold|zero>(r,g,b) floor=<pbrAmbientFloor> src=<pAmbient|timecyc> path=<modern|iv>`
- Emitted on first use and on transitions (interior change / sun-used change / final ambient delta > 0.02), min 250ms spacing. Existing `[VehSun]`, `[VehParity]`, `[VehIV*]`, `[Glass]`, `[CopTrim]`, `[VehRefl]` preserved.

## Diff summary
- `src/render/vehicle_specular.cpp`: add bounded transition `[VehAmbient]` receipt in `uploadLights()` (includes interior flag, final ambient, frozen game ambient, sun flag/hold state, floor, source, path). No behavior change to uploads.
- `src/render/vehiclePipe.cpp`: EnvPBR no-GEOMETRYLIGHT branch now uploads ambient+gated sun instead of `uploadNoLights()` (prevents zero-ambient black meshes); throttled `[VehLights]` note.

## Next-run grep
- `rg "\[VehAmbient\]|\[VehLights\]|\[VehSun\]|\[PBR-Ambient\]" E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
- Confirm on interior entry: `int=1`, `final` tracks `gameFrozen`/floor (not raw 0), sunFlag transitions do not hold >1 frame (`sun=hold` at most once then `zero`/`live`).

## Build
- Command: `python tools/fast_build.py --fastest`
- gta_sa.exe running before build: no
- Exit: 0
- Errors: 0 (MSBuild incremental, 0 compiled shaders / 96 up-to-date / 0 failed)
- Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,735,616 bytes)
- Deploy: ASI already deployed (2,735,616 bytes - post-build)
- Timing: 4.98s total (Shader Compilation 0.30s, MSBuild 4.51s, Deploy 0.12s)
