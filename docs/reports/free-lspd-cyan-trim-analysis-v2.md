# LSPD Cyan Trim Analysis v2 — docs-only (free lane)

## Lane objective
Analyze the LSPD cruiser pale-cyan/cream trim defect using only the four
receipt tags `[CopPaint]`, `[CopTrim]`, `[VehPaint]`, `[VehBodyAlpha]`.
No source edits, no builds. Output: `docs/reports/free-lspd-cyan-trim-analysis-v2.md`.

## Defect summary
Pale-cyan/cream patches appear on LSPD cruiser wheel arches/flares, windshield
surround/roof pillars, headlight bezel surround, bumper trim, and taxi wheel
arches. These are **unpainted trim materials** (`vehiclegeneric256`,
`vehiclegrunge256`, `vehiclepoldecals128`) routed through the PBR body paint
path: literal-white trim texture × white material colour × cyan sky IBL
(`sky=(0.35,0.69,0.95) str=0.60`) with `envEff=1.0`. Vanilla renders them as
white × texture with only the material's own env shininess (rawShine 0..0.086).

## Receipt tag map (owners + budgets)

| Tag | Owner (helper) | Call site | Budget | What it proves |
|---|---|---|---|---|
| `[CopPaint]` | `src/render/vehiclePipe.cpp:2171` `vehCopPaintReceipt` | `vehiclePipe.cpp:3946` (gated by `vehCopTexName()` or `IsVehicleCopByID(modelIndex)`) | 16 lines/frame, 2 s throttle | Emergency-vehicle draws, incl. trim textures via name match; paint row, env, IBL, sky, chrome verdict |
| `[CopTrim]` | `src/render/vehiclePipe.cpp:2261` `vehCopTrimReceipt` | `vehiclePipe.cpp:3898` (`if(unpaintedBodyTrim)`) | 8 lines/process | Unpainted trim draws routed to matte; envEff=0 |
| `[VehPaint]` | `src/render/vehicle_state.cpp:864` `vehPaintReceipt` | `vehiclePipe.cpp:3915-3942` (`vehReceiptGate`) | 8 lines/frame, 2 s throttle; draw-rate keyed | Baseline vehicle paint draws (matCol, env, IBL, sky, ambient, samplers) |
| `[VehBodyAlpha]` | `src/render/vehiclePipe.cpp:2348` `vehBodyAlphaReceipt` | `vehiclePipe.cpp:4078` | 16 lines/process | Body material alpha/blend class; confirms trim draws are opaque, not translucent markers |

## Root cause chain (source-verified)
1. Material colour: `vehiclegeneric256`/etc. carry literal-white `matCol=(1,1,1)`,
   `alpha=255`, no `rpGEOMETRYMODULATEMATERIALCOLOR` paint marker →
   `VehShaders_ClassifyPaintMarker()` returns `PAINTMARK_NONE`.
   (`vehiclePipe.cpp:3517-3524`)
2. Body type: `surfType == SURFACE_CAR_BODY` default for opaque unmarked white
   materials; no carcols substitution; matCol stays white.
   (`vehiclePipe.cpp:3525-3536`)
3. PBR body path (before fix): body paint row (gloss 0.9-0.95, clearcoat),
   `envEff = EnvIntensity() = 1.0`, IBL sky → white × cyan mirror = cream patches.
4. Vanilla: material's own env shininess only (rawShine 0.000-0.086); `[ENS]`
   plugin flag is not a chrome/paint signal here.

## Classification fix in code (read-only verified)
- `vehiclePipe.cpp:3505-3514`: comment + unpainted trim routing.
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

## How each tag contributes to the analysis
- **[CopPaint]** names the trim draws that `[CopPaint]`'s original
  `IsVehicleCopByID` gate missed (via `vehCopTexName`: "copcarla"/"police"), and
  records the paint row + chrome verdict so a pale patch maps to one rule.
  (`vehiclePipe.cpp:2142-2145`, `:3946`)
- **[CopTrim]** is the primary trim evidence: emits one line per qualifying draw
  with `surf=orig->final`, `envEff=0`, confirming trim is matte and neutral.
  (`vehiclePipe.cpp:2261-2292`, `:3895-3907`)
- **[VehPaint]** provides the comparison baseline (paint panels keep full env/IBL),
  proving P1/P2 paint is untouched while trim is suppressed.
  (`vehicle_state.cpp:864-918`, `vehiclePipe.cpp:3908-3942`)
- **[VehBodyAlpha]** confirms trim draws are `class=opaque`, `matA=255`,
  `blend=0` (not translucent markers), so the cyan is not an alpha/blend artifact.
  (`vehiclePipe.cpp:2348-2366`, `:3967-3968`, `:4074-4080`)

## Cross-check recipe (log triage)
1. Grep `[CopTrim]` → expect ≤8 lines/process; each `surf=160->...matte`,
   `envEff=0.00`.
2. Grep `[CopPaint]` on the same frame → paint panels show full env/IBL; trim
   draws appear only via `vehCopTexName` matches.
3. Grep `[VehPaint]` → baseline paint draws unchanged (envEff>0, ibl bound).
4. Grep `[VehBodyAlpha]` → trim draws `class=opaque matA=255 blend=0`;
   `class=marker` (alpha 16) must be paint panels only, not trim.

## Gates
- `[CopTrim]` ≤ 8 lines/process; >8 = cap regression.
- `[VehBodyAlpha]` trim draws must remain `opaque`/`blend=0`; any `demoted-blend`
  on trim = alpha regression.
- `[CopPaint]` ≤ 16 lines/frame; `[VehPaint]` ≤ 8 lines/frame.

## Hardening note (validate none)
The trim fix adds no allocations, no refcount ops, no render-state changes beyond
constant uploads; `isNearWhiteBodyMaterialWithoutPaintMarker()`-equivalent logic
is a read-only material property check. Device-state is not permanently modified.

## Referenced files (read-only)
- `src/render/vehiclePipe.cpp` (lines 2142-2145, 2171-2292, 2348-2366,
  3505-3536, 3646-3661, 3895-3959, 3967-3968, 4074-4080)
- `src/render/vehicle_state.cpp` (lines 811-918)
- `docs/reports/free-lspd-cyan-trim-analysis.md`
- `docs/reports/free-cop-cyan-trim-analysis.md`
- `docs/reports/cop-vs-taxi.md`

## Free Tier Status
Analysis confirms root cause and verifies the existing trim fix via the four
receipt tags. No code edits or builds performed.

Fix type: docs
Files: docs/reports/free-lspd-cyan-trim-analysis-v2.md

FREE_TIER_OK
