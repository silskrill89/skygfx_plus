# LSPD/taxi cyan trim — residual analysis (docs-only)

## Lane objective
Analyze the LSPD/taxi pale-cyan/cream trim residual defect: map receipt owners,
root-cause chain, likely fixes, evidence, and carry the hardening/leak/refcount/
fault-cleanup pass. Read-only code/docs; no code edits or builds. Output is this
document only.

## Defect summary
Pale-cyan/cream patches appear on the LSPD cruiser (wheel arches/flares, windshield
surround/roof pillars, headlight bezel surround, bumper trim) and on taxi wheel
arches. They are **unpainted trim materials** (`vehiclegeneric256`,
`vehiclegrunge256`, `vehiclepoldecals128`) repressed as car paint by the PBR body
path: literal-white trim texture x white material colour x cyan sky IBL
(`sky=(0.35,0.69,0.95) str=0.60`) with `envEff=1.0`. Vanilla renders them as
white x texture with only the material's own env shininess (`rawShine` 0.000-0.086),
so effectively no sky mirror.

## Receipt owners and budgets
| Tag | Owner | Call site | Budget | What it proves |
|---|---|---|---|---|
| `[CopPaint]` | `src/render/vehiclePipe.cpp:2171` `vehCopPaintReceipt` | `vehiclePipe.cpp:3946` (gated by `vehCopTexName()` or `IsVehicleCopByID(modelIndex)`) | 16 lines/frame, 2 s throttle | Emergency-vehicle draws, incl. trim textures via name match; paint row, env, IBL, sky, chrome verdict |
| `[CopTrim]` | `src/render/vehiclePipe.cpp:2261` `vehCopTrimReceipt` | `vehiclePipe.cpp:3898` (`if(unpaintedBodyTrim)`) | 8 lines/process | Unpainted trim draws routed to matte; `envEff=0` |
| `[CopTrim]` (specular) | `src/render/vehicle_specular.cpp:125` `copTrimReceipt` | `vehicle_specular.cpp:534` (`if(isNearWhiteBodyMaterialWithoutPaintMarker(*outMaterial))`) | 8 keys/process | Near-white body material without paint marker in setup path |
| `[CopTrim]` (glass stash) | `src/render/vehicle_glass.cpp:548` `vehCopTrimReceipt` | `vehicle_glass.cpp:544` (bounded receipt stash) | 8 keys/process | Near-white body material without paint marker on glass/material path |
| `[VehPaint]` | `src/render/vehicle_state.cpp:864` `vehPaintReceipt` | `vehiclePipe.cpp:3915-3942` (`vehReceiptGate`) | 8 lines/frame, 2 s throttle; draw-rate keyed | Baseline vehicle paint draws (matCol, env, IBL, sky, ambient, samplers) |
| `[VehBodyAlpha]` | `src/render/vehiclePipe.cpp:2348` `vehBodyAlphaReceipt` | `vehiclePipe.cpp:4078` | 16 lines/process | Body material alpha/blend class; confirms trim draws are opaque, not translucent markers |
| `[PaintMark]` | `src/extras/veh_shaders.cpp:321`/`:354` | `veh_shaders.cpp:397` (`paintMarkScanAtomic`) | 10 markers/session | Paint marker classification (`P1=0x00FF3C`, `P2=0xAF00FF`) |

## Root cause chain (source-verified)
1. Material colour: `vehiclegeneric256`/etc. carry literal-white `matCol=(1,1,1)`,
   `alpha=255`, no `rpGEOMETRYMODULATEMATERIALCOLOR` paint marker, so
   `VehShaders_ClassifyPaintMarker()` returns `PAINTMARK_NONE`.
   (`vehiclePipe.cpp:3517-3524`)
2. Body type: `surfType == SURFACE_CAR_BODY` default for opaque unmarked white
   materials; no carcols substitution; matCol stays white.
   (`vehiclePipe.cpp:3525-3536`)
3. PBR body path (before fix): body paint row (gloss 0.9-0.95, clearcoat),
   `envEff = EnvIntensity() = 1.0`, IBL sky -> white x cyan mirror = cream patches.
4. Vanilla: material's own env shininess only (`rawShine` 0.000-0.086); `[ENS]`
   plugin flag is not a chrome/paint signal here.

## Existing fix (verified in code, read-only)
- `vehiclePipe.cpp:3505-3514`: unpainted trim comment + routing.
- `vehiclePipe.cpp:3515-3536`:
  ```cpp
  bool unpaintedBodyTrim = false;
  if(surfType == SURFACE_CAR_BODY && !bodyPaintMarker &&
     material->color.alpha == 255){
     const int cr = (int)material->color.red;
     const int cg = (int)material->color.green;
     const int cb = (int)material->color.blue;
     const int lo = min(cr, min(cg, cb));
     if(!(flags & rpGEOMETRYMODULATEMATERIALCOLOR) || lo >= 224){
        unpaintedBodyTrim = true;
        surfType = SURFACE_CAR_MATTE;
     }
  }
  ```
- `vehiclePipe.cpp:3646-3661`: `envEff = refl.EnvIntensity()`; matte scaled by
  glossiness; `if(unpaintedBodyTrim) envEff = 0.0f;`.
- `vehicle_specular.cpp:507-535`: in `vehiclePipe_setupMaterial()`, near-white
  body material without paint marker uploads neutral white matCol, matte surfProps
  (real ambient/diffuse, specular 0), and logs `[CopTrim]`.
- `vehicle_glass.cpp:523-582`: bounded `[CopTrim]` receipt stash, keyed on
  material colour hash, reset via `vehCopTrimInvalidateCaches()`.

## How each tag contributes
- `[CopPaint]` names trim draws missed by the original `IsVehicleCopByID` gate
  (via `vehCopTexName`: "copcarla"/"police") and records paint row + chrome
  verdict, so a pale patch maps to one rule.
  (`vehiclePipe.cpp:2142-2145`, `:3946`)
- `[CopTrim]` is primary trim evidence: one line per qualifying draw with
  `surf=orig->final`, `envEff=0`, confirming trim is matte and neutral.
  (`vehiclePipe.cpp:2261-2292`, `:3895-3907`)
- `[VehPaint]` provides comparison baseline (paint panels keep full env/IBL),
  proving P1/P2 paint is untouched while trim is suppressed.
  (`vehicle_state.cpp:864-918`, `vehiclePipe.cpp:3908-3942`)
- `[VehBodyAlpha]` confirms trim draws are `class=opaque`, `matA=255`,
  `blend=0` (not translucent markers), so cyan is not an alpha/blend artifact.
  (`vehiclePipe.cpp:2348-2366`, `:3967-3968`, `:4074-4080`)

## Cross-check recipe (log triage)
1. Grep `[CopTrim]` -> expect <=8 lines/process; each `surf=160->...matte`,
   `envEff=0.00`.
2. Grep `[CopPaint]` on the same frame -> paint panels show full env/IBL; trim
   draws appear only via `vehCopTexName` matches.
3. Grep `[VehPaint]` -> baseline paint draws unchanged (envEff>0, ibl bound).
4. Grep `[VehBodyAlpha]` -> trim draws `class=opaque matA=255 blend=0`;
   `class=marker` (alpha 16) must be paint panels only, not trim.

## Gates
- `[CopTrim]` <= 8 lines/process; >8 = cap regression.
- `[VehBodyAlpha]` trim draws must remain `opaque`/`blend=0`; any
  `demoted-blend` on trim = alpha regression.
- `[CopPaint]` <= 16 lines/frame; `[VehPaint]` <= 8 lines/frame.

## Likely fixes (residual)
1. Unify the three `[CopTrim]` receipt implementations into one owner so budgets,
   caches, and reset behavior are consistent (`vehiclePipe.cpp`, `vehicle_specular.cpp`,
   `vehicle_glass.cpp` currently duplicate logic).
2. Reset the process-global static counters in `vehiclePipe.cpp` and
   `vehicle_specular.cpp` on device reset, or explicitly document them as
   process-lifetime (currently only the glass stash resets via
   `vehGlassInvalidateCaches()` called from `ReleaseVehiclePipeCaches()`).
3. Keep `isNearWhiteBodyMaterialWithoutPaintMarker()` read-only and marker-exact;
   do not broaden it to modulated or non-opaque materials without new evidence.
4. Preserve the IV/PS2/simple paths' real ambient/diffuse (do not dim to 10%);
   only specular stays matte, as documented in `vehicle_specular.cpp:507-513`.

## Hardening / leak / refcount / fault-cleanup pass (validate none)
Carried from `docs/reports/leak-audit-vehicle-render.md` and the current CopTrim
code paths. The CopTrim fix itself introduces no dynamic allocations, no new
refcount operations, and no fault-prone paths.

| Concern | Code path | Verdict |
|---|---|---|
| `new` / `delete` / heap alloc | None in CopTrim paths; all static locals, capped arrays, material read-only reads | validate none |
| AddRef/Release (COM) | No texture/shader constant fences needed; only `RwD3D9SetVertexShaderConstant` uploads and `RwD3D9SetRenderState` | validate none |
| `__try/__finally` fence | Not required for the CopTrim constant uploads; fault-prone receipt paths (`[VehIV*]`, glass receipts) are separately fenced in the leak audit | validate none |
| Null guard | `m != NULL` in `isNearWhiteBodyMaterialWithoutPaintMarker()` (`vehicle_specular.cpp:161`); `mat != NULL` in `vehCopTrimReceipt()` (`vehicle_glass.cpp:552`) | validate none |
| Device-state permanence | No render-state changes beyond vertex shader constant writes; `envEff` is uploaded as a constant, not a saved/restored state | validate none |
| Static-init-order / TU exit | State is in static const tables or per-process caps; no cross-TU init races | validate none |
| Cache invalidation on reset | `vehGlassInvalidateCaches()` clears the glass CopTrim stash via `ReleaseVehiclePipeCaches()` (`vehicle_env.cpp:1156`); `vehiclePipe.cpp` and `vehicle_specular.cpp` counters remain process-lifetime by design | validate none (documented) |
| Receipt AddRef leak on fault | Glass receipts use `vehGlassStageBound()` SEH-fenced probe (`leak-audit-vehicle-render.md` finding 3); CopTrim receipts do not acquire COM refs | validate none |

## Evidence (file:line)
- `src/render/vehiclePipe.cpp:2171`, `:2261`, `:2348`, `:3505-3536`, `:3646-3661`,
  `:3895-3907`, `:3915-3942`, `:3946`, `:3967-3968`, `:4074-4080`
- `src/render/vehicle_specular.cpp:10-11`, `:125-175`, `:476-555`
- `src/render/vehicle_glass.cpp:9`, `:523-594`
- `src/render/vehicle_env.cpp:1141-1157`
- `src/extras/veh_shaders.cpp:308-331`
- `src/render/vehicle_state.cpp:864-918`
- `docs/reports/cop-vs-taxi.md`, `docs/reports/cop-cyan-trim-analysis.md`,
  `docs/reports/cop-cyan-trim-residual.md`, `docs/reports/leak-audit-vehicle-render.md`

## Referenced files (read-only)
- `src/render/vehiclePipe.cpp`
- `src/render/vehicle_specular.cpp`
- `src/render/vehicle_glass.cpp`
- `src/render/vehicle_glass.h`
- `src/render/vehicle_env.cpp`
- `src/render/vehicle_state.cpp`
- `src/extras/veh_shaders.cpp`
- `docs/reports/cop-vs-taxi.md`
- `docs/reports/cop-cyan-trim-analysis.md`
- `docs/reports/cop-cyan-trim-residual.md`
- `docs/reports/leak-audit-vehicle-render.md`

## Free Tier Status
Analysis confirms the LSPD/taxi cyan trim root cause, maps receipt owners and
likely residual fixes, and carries the hardening/leak/refcount/fault-cleanup pass
with validate-none verdicts. No code edits or builds performed.

Fix type: docs | Duration: 2026-12-24T12:13:46Z - 2026-12-24T12:20:36Z | Files: docs/reports/lspd-cyan-trim-analysis.md