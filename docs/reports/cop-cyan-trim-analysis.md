# Cop/taxi pale-cyan trim — root cause (04:55-05:00 run, build 2,862,592)

## Verdict

The pale-cyan/cream patches on the LSPD cruiser (wheel arches/flares, windshield
surround/roof pillars, headlight bezel surround, bumper trim) and the taxi wheel
arches are **unpainted trim materials repressed as car paint by the PBR body
path**. They are not body paint and not chrome.

## Evidence (asset + log, no guess)

- `docs/reports/cop-vs-taxi.md` (read-only parse of shipped `copcarla.dff` /
  `taxi.dff`):
  - Chassis / doors / bumpers carry trim on literal-white materials over
    `vehiclegeneric256`: `W:generic[ENS]`, `W:generic[E]`, `W:generic[ES]`
    (no carcols paint marker).
  - The painted panels are the sentinel paint-marker materials only: `P1`
    `0x00FF3C` (primary) and `P2` `0xAF00FF` (secondary). `copcarla` = 19 P1 +
    27 P2; `taxi` = 27 P1. `W` is never a carcols slot.
- `src/rw/defaultFuncs.cpp:548` / vanilla `CustomCarEnvMapPipeline.cpp`: marker
  colours are the only paint slots; literal white is rendered as the raw
  material colour x texture (no carcols colour).
- 04:55-05:00 log (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`):
  - `[CopPaint]` (0xF3/0xF2 copcarla meshes) shows the *interior* texture only
    (`copcarla92interior128`, already `surf=174 matte` from the previous lane's
    fix) — those are cabin materials, not the external trim. The cop receipt's
    `IsVehicleCopByID(modelIndex)` gate did not cover the
    `vehiclegeneric256`/`vehiclegrunge256`/`vehiclepoldecals128` draws, so the
    trim draws were never named by `[CopPaint]`.
  - Same-frame `[VehBlack]` shows `vehiclegrunge256 surf=172 c22=(0.150,...)`
    and `vehiclegeneric256` body draws with `matCol=(1,1,1)` (white P2 /
    literal-white trim) or `(0,0,0)` (black P1) — the trim is on
    `vehiclegeneric256` with white matCol.
- Code path before this fix:
  - `vehiclegeneric256` has no name rule in `brdfLibrary.h` -> default
    `SURFACE_CAR_BODY` (160).
  - A non-marker white material is not substituted by `vehPaintSubstitute`
    (only `idx >= 0` BODY markers substitute), so `matCol = (1,1,1)`.
  - The opaque PBR path then took the body paint row (gloss 0.9-0.95,
    clearcoat), `envEff = EnvIntensity()` (1.0) and the cyan sky IBL
    (`sky=(0.35,0.69,0.95) str=0.60`, `ibl w=0.50`). White texture x white
    matCol x cyan sky/env mirror = pale-cyan/cream patches.
  - Vanilla draws these materials with their own env shininess only
    (`rawShine` 0.000-0.086 on the cop receipts), i.e. effectively no env
    mirror; the model's `[ENS]` plugin flag is not a chrome/paint signal here.

## Fix (`src/render/vehiclePipe.cpp`)

- Classify the material's raw colour with `VehShaders_ClassifyPaintMarker`
  (same classifier `vehPaintSubstitute` uses). Only an `idx >= 0` BODY marker
  is carcols paint.
- In the opaque PBR path: `SURFACE_CAR_BODY` + not a BODY paint marker +
  opaque material (`alpha == 255`) + near-white literal colour
  (`min(r,g,b) >= 224`, or unmodulated white) is routed to `SURFACE_CAR_MATTE`
  and its `envEff` is forced to 0 (c3.x = 0 -> composite contributes nothing in
  both energy and legacy strength modes). P1/P2 paint panels, poldecals markers,
  carcols substitution, lens policy, `legacyFaithful` bypass and existing
  guards are untouched.
- Added bounded `[CopTrim]` receipt (static cap: first 8 draws per process) that
  logs texture, frame node, model, flags, raw/linear matCol, material
  surfaceProps, env/spec plugin bits + rawShine, final `surf=orig->final`,
  envEff/shine/IBL/sky and c22 so the next run names each caught trim draw.

## Files

- `src/render/vehiclePipe.cpp`

## Build

`python tools/fast_build.py --fastest` -> exit 0, `skygfx.asi` 2,866,688 bytes
deployed to `E:\games\gtasa_skygfx_plus\skygfx.asi`.
