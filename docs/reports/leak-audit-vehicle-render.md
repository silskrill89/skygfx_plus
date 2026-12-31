# Leak / Backend Hardening Audit — vehicle render path

Date: 2026-12-24 (UTC)
Scope: `src/render/vehiclePipe.cpp`, `src/render/vehicle_glass.cpp`,
`src/render/vehicle_glass.h`, `src/render/vehicle_specular.cpp`,
`src/render/vehicle_env.cpp` (out-of-scope files read-only:
`vehicle_state.cpp`, `envmap.cpp`, `postfx_reset.cpp`, `pipeline_lights.cpp`).

## Findings and fixes

### FIXED

1. **vehiclePipe.cpp — IV fence fault exits leaked the callback's bound state**
   `CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2` returned immediately from
   the three `vehIvFence*` failure branches (`where=pre|draw|fx`) without
   calling `vehiclePipe_cleanup()`, leaving the VS/PS and s0-s5 textures bound
   after a caught fault. Added `vehiclePipe_cleanup()` on all three fault exits
   (normal path unchanged; `[VehIVpre/draw/fx/fault]` receipts and
   `[FrameTail]` order preserved).

2. **vehiclePipe.cpp — `[VehIVstate]` receipt AddRef leak on driver fault**
   `GetVertexShader` / `GetPixelShader` / four `GetTexture` calls AddRef their
   results and were released only after the receipt log. A fault in a later
   query or in `dbglog` stranded those COM references. Fenced acquisition +
   log in a POD `__try/__finally`; every acquired pointer is released in the
   `__finally` on the normal path and on unwind.

3. **vehicle_glass.cpp — receipt `GetTexture` AddRef leak on fault**
   `trimBlueReceipt` and `taxiGlassFinalReceipt` acquired s1/s3 with `GetTexture`
   and released after the log with no fence (a fault in the second
   `GetTexture`/`GetPixelShaderConstantF` leaked the first AddRef). Added
   `vehGlassStageBound()`: SEH-fenced probe, AddRef released after the fence on
   every path (success, HRESULT failure, swallowed fault), throttled fault
   log. Both receipts now use it; output fields unchanged.

4. **vehiclePipe.cpp — glass/light forced state was outside the `__try` fence**
   `vehGlassAlphaSave` / `ZState_Save` ran before the fence, but all forced
   alpha/blend/alpha-test/address states (and constants/binds/device probe)
   ran before `__try`, so a fault during the force block skipped
   `vehGlassHandBack` and `ZState_Restore`. Moved the fence start to directly
   after `ZState_Save`; the whole force + probe + draw block is fenced and the
   `[Glass]` saved bundle is handed back on every exit (exception keeps
   unwinding). `glassDuring` pre-zeroed so a fault before the probe never logs
   stack garbage. Normal path and `[Glass]`/`[TaxiGlass]`/`[TrimBlue]`
   receipts preserved.

5. **vehiclePipe.cpp — Leeds FX state restore skipped on fault**
   The leeds FX pass restored ZWRITE in `__finally` but restored
   ALPHABLENDENABLE / ONE-ONE blend / VERTEXALPHA / FOGENABLE / ALPHAFUNC only
   after the fence, so a fault inside `D3D9Render` left all of them forced.
   Moved the complete hand-back into the `__finally`; normal sequence
   unchanged.

6. **vehiclePipe.cpp — unguarded plugin-offset reads (`*GETENVMAP` / `*GETSPECMAP`)**
   The Specular, Xbox, leeds, mobile, legacy Env and EnvPBR-opaque paths
   dereferenced the material plugin macros without the
   `ms_envMapPluginOffset > 0` / `ms_specularMapPluginOffset > 0` guard the PS2
   cb already had (a zero/negative offset reads outside the material). Added
   the guard to every remaining site in scope.

7. **vehiclePipe.cpp — NULL `CGame__currArea` deref in Xbox cb**
   `bool isInterior = (*CGame__currArea != 0);` dereferenced a game global
   without the guard already present in `uploadLights()` / EnvPBR. Now
   `CGame__currArea && *CGame__currArea != 0`.

8. **vehiclePipe.cpp — missing entry null guards in legacy callbacks**
   PS2, Specular, Xbox, leeds, mobile, legacy Env and EnvPBR callbacks now
   bail on `!repEntry || !object || !config` (EnvPBR keeps its legacyFaithful
   forward first). Xbox's guard now runs before
   `_rwD3D9EnableClippingIfNeeded(object, ...)`.

9. **vehiclePipe.cpp — null LTM guard before `RwMatrixInvert`**
   PS2, Specular, Xbox, leeds, mobile, EnvPBR and legacy Env callbacks now
   null-check `RwFrameGetLTM()` before inverting (identity fallback + throttled
   log, same message class as the singular fallback).

10. **vehiclePipe.cpp — finite constant clamps (NaN/±Inf → defined value)**
    Added `vehFinite` / `vehFiniteOr0` / `vehSanitizeFloats` /
    `vehSanitizeMatrix16` / `vehSanitizeMatrix12` (same idiom as
    `buildingPipe.cpp` `bldFinite*` and `pipeline_lights.cpp`; valid finite
    inputs pass through bit-identical):
    - Composed WVP transforms and world matrices (PS2, Specular, leeds, mobile,
      EnvPBR, legacy Env, IV world): non-finite → zero matrix, throttled
      `veh_mat_nan` receipt; world/view/proj sanitized in Xbox cb;
      `pipeGetLeedsEnvMapMatrix` and EnvPBR `viewRot` sanitized;
    - camera eye positions (Specular, Xbox, leeds, mobile, EnvPBR, legacy Env,
      IV): non-finite channel → 0;
    - Xbox `sunDir` / `sunDiff` now sanitized copies (null `pDirect` keeps the
      exact `black4f` bytes), `ambColor.alpha = 0` (matches `uploadLights()`,
      no stack garbage in c25.w);
    - mobile `directCol` and shininess clamps made NaN-safe (ordered tests);
      leeds / Specular / PS2 `fxParams` and envXform finite;
    - EnvPBR `surfProps` ambient/diffuse (glass/rubber/opaque), leeds
      `surfProps`, legacy Env `surfProps`/`fxParams`/shininess,
      `vehPrelightFallback`, `cloudAnimTimer` c4.y, wetness c20.z
      (`vehWetClamp`: finite + [0,1], same policy as building), view-window
      tanHalfFov fallbacks (glass + opaque);
    - `setupMaterial` c20 / Xbox c26 already use `vehSpecRangeFix3`; left
      unchanged.

11. **vehicle_env.cpp — env transforms / matrices / profile NaN & null guards**
    - `Env1Xform`, `Env2Xform`, `Env1Xform_PC`, `Env2Xform_PC`: null guards for
      `envData`/`envmat`/`atmEnvData`/`envXform`/`atomic` (zero xform
      fallback), non-finite LTM falls back to identity, `scaledfract()` guards
      zero/non-finite scale and non-finite pos, outputs sanitized
      (`vehEnvFiniteOr0`), `trans`/`lastTransY` finite;
    - `SetupEnv`: atomic/envmat null guards; non-finite product → identity
      (same fallback buildingPipe uses) with throttled receipt;
    - `SetupSpec`: null guards, non-finite LTM/product → zero matrix (its
      existing fallback), `specdir` finite;
    - `PreRenderUpdate`: null `RwFrameGetMatrix` guard, non-finite inverse
      matrices → identity, non-finite light direction → {0,1,0};
    - `ResolveReflectionProfile`: every profile field finite-clamped; a
      non-finite field falls back to the shipped FULL preset value (finite
      values unchanged); `EnvIntensity()` product checked too;
    - `vehScaleIfNot1`: non-finite scale/value → 0;
    - `AllocEnvMapPipeAtomicData`: null atomic + `ms_envMapAtmPluginOffset <= 0`
      guard; `operator new` returns NULL when the game pool global is NULL
      (callers already handle NULL as pool full);
    - `CCustomCarEnvMapPipeline__Init`: `GetModuleFileNameA` result checked
      (never scans an uninitialised `gameDir`); `CustomEnvMatDtorGuard`: null
      material guard in the pool-gone branch.

12. **vehicle_env.cpp — cache invalidation on reset/device swap**
    `ReleaseVehiclePipeCaches()` now also calls `vehGlassInvalidateCaches()`
    (new `vehicle_glass.h/.cpp`) to drop the per-mesh `[TrimBlue]` / `[TaxiGlass]`
    stashes whose texture-name pointers can be invalidated by a Reset/device
    swap. Existing env xform / SetupEnv / PBR-constant / texture-alpha cache
    resets kept unchanged; receipt budgets remain process-lifetime by design.

13. **vehicle_glass.cpp — classifier null guards**
    `vehClassifyMesh` null `material` (returns `skip=true`) and null `texName`
    (normalized to `""`) before dereferencing; existing receipts and decisions
    unchanged.

14. **vehicle_specular.cpp — material setup pointer guards**
    `vehiclePipe_setupMaterial` now guards `outMaterial`/`outAlpha` and a NULL
    `inst` (previously `inst->material` faulted); material path unchanged.

### Reviewed, already balanced / kept unchanged

- `[CopPaint]`, `[CopTrim]`, `[Glass]`, `[TaxiGlass]`, `[TrimBlue]`,
  `[VehParity]`, `[VehBodyAlpha]`, `[VehIV*]` receipt formats, budgets and
  fields; `legacyFaithful` gates; all draw/state-forcing behavior at defaults.
- `vehicle_env.cpp` `ReleaseVehiclePipeCaches` env2/env2pc/SetupEnv cache
  resets, PBR constant cache reset, `carfx_env*Frame` keep-across-reset design.
- `vehicle_glass.cpp` `vehGlassAlphaSave` / `vehGlassHandBack` three-layer
  restore, `vehPlanGlassSamplers` s1/s3/spheremap rules.
- `vehicle_specular.cpp` `uploadLights` ambient/light domain guards,
  `vehSpecRangeFix3`, `VehLiftAmbientToFloor`, paint-marker substitution.
- Out of scope (`vehicle_state.cpp` `vehiclePipe_fxAdditiveBlend` only restores
  Z in its `__finally`, other forced states after the fence; `envmap.cpp`
  release/recreate path already audited in `leak-audit-env-ibl.md`; PS2/leeds
  callbacks do not have an outer draw fence in any cb by design — Switch
  `__finally` restores alpha/cull/zwrite). Not modified per lane scope.

## Validation

Command: `python tools/fast_build.py --fastest`
Exit code: 0
Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,934,784 bytes)
`ASI already deployed (2,934,784 bytes - post-build)`
Shaders: 96 unique CSO checks, 0 compiled, 96 up-to-date, 0 failed.
No compiler/linker errors in the in-scope files.

First attempt exited 1 on an out-of-scope concurrent-lane edit (not touched by
this lane); verbatim errors:
- `error C2065: 'vertexShaderPass1': undeclared identifier` (neoCarpipe.cpp:117,43 and :120,5)
- `error C2065: 'vertexShaderPass2': undeclared identifier` (neoCarpipe.cpp:136,41 and :139,3)
After the concurrent lane settled, the same command rebuilt clean (exit 0).

Fix type: hardening | Duration: 2026-12-24T07:37:14Z - 2026-12-24T09:33:59Z | Files: src/render/vehiclePipe.cpp, src/render/vehicle_glass.cpp, src/render/vehicle_glass.h, src/render/vehicle_specular.cpp, src/render/vehicle_env.cpp, docs/reports/leak-audit-vehicle-render.md
