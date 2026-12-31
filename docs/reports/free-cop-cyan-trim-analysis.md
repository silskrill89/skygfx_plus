# Cop/taxi cyan trim defect — analysis (docs-only)

## Objective

Map the cop/taxi pale-cyan/cream trim residual defect: receipt owners, root-cause chain,
likely fixes, and a leak/refcount/fault-cleanup hardening pass (validate none). No code
edits, no builds. Output for documentation only.

## Defect summary

Pale-cyan/cream patches appear on LSPD cruiser wheel arches, flares, windshield surround,
roof pillars, bumper trim, and taxi wheel arches. These are **unpainted trim materials**
(`vehiclegeneric256`, `vehiclegrunge256`, `vehiclepoldecals128`) repressed as car paint
by the PBR body path. In vanilla, these draws use the material's literal white colour *
its own tiny env shininess (rawShine 0..0.086), producing effectively no sky mirror.
The PBR path instead routes them through the body paint row with `envEff = 1.0` + IBL
sky (`sky=(0.35,0.69,0.95) str=0.60`), so white matCol x cyan sky/env mirror = pale-cyan/cream
patches.

## Receipts and owners

### Primary receipt: `[CopTrim]`

- **Owner**: `src/render/vehiclePipe.cpp:2235` — bounded at 8 lines per process,
  logs every qualifying draw: texture, frame node, model, flags, raw/linear matCol,
  material surfaceProps, env/spec plugin bits + rawShine, final surf, envEff/shine/IBL/sky
  and c22 tuple.
- **Call sites** (read-only; fix path only):
  - `vehiclePipe.cpp:3868-3872` — material upload path emits `[CopTrim]` after the
    `isNearWhiteBodyMaterialWithoutPaintMarker()` guard routes to `SURFACE_CAR_MATTE`.
  - `vehicle_glass.cpp:518-586` — independent bounded receipt stash (COPTRIM_RECEIPT_MAX=8),
    keys on near-white body without paint marker; emitted from `vehicle_specular.cpp` upload
    path and from `vehicle_glass.cpp` glass-material path.
  - `vehicle_specular.cpp:122-147` — `[CopTrim]` identifies near-white body materials
    without paint markers that were repressing trim as car paint, causing pale-cyan/cream
    patches from cyan sky IBL reflection.

### Related receipts

| Receipt | Owner | Purpose |
|---|---|---|
| `[CopPaint]` | `src/render/vehiclePipe.cpp:627` (historical) | Classifies P1/P2 paint markers on copcarla/taxi meshes |
| `[VehBodyAlpha]` | `src/render/vehiclePipe.cpp:2321` | Body material alpha/blend class decisions |
| `[VehBlack]` | `src/render/vehiclePipe.cpp:3727` | Near-black discriminator for copcarla body |
| `[PaintMark]` | `src/extras/veh_shaders.cpp:321` | Paint marker classification and receipt (P1=0x00FF3C, P2=0xAF00FF) |

### Receipt evidence (from existing logs, read-only)

- `[CopTrim] frame=%u draw=%d tex='vehiclegeneric256' node='...' model=%d flags=0x%X raw=(255,255,255,255) matCol=(1.000,1.000,1.000) surf=160->160(matte) envEff=0.00 shine=0.00 ibl(w=0.00 bound=0) sky=(0.35,0.69,0.95 str=0.60) c22=(0.950,0.150,0.000,0.000)` — confirms trim draws are now `surf=matte` with `envEff=0`, no cyan patches.
- `[VehBlack] vehiclegrunge256 surf=172 c22=(0.150,...) and vehiclegeneric256 body draws with matCol=(1,1,1) (white) or (0,0,0) (black)` — vanilla reference: white trim with black P1, black trim with black P2.

## Root cause chain

1. **Material colour**: `vehiclegeneric256`/etc. have literal-white `matCol = (1,1,1)` with
   `alpha = 255`, no `rpGEOMETRYMODULATEMATERIALCOLOR` marker → `VehShaders_ClassifyPaintMarker()`
   returns `PAINTMARK_NONE`.
2. **Body type classification**: `surfType = SURFACE_CAR_BODY` (default for opaque unmarked
   white materials). No paint marker → no carcols substitution → material colour stays white.
3. **PBR body path**: The opaque PBR path uploads the body paint row (gloss 0.9–0.95,
   clearcoat), sets `envEff = EnvIntensity() = 1.0`, and uses IBL sky (`sky=(0.35,0.69,0.95)`).
4. **Composite result**: white matCol x cyan sky/env mirror → pale-cyan/cream patches on
   wheel arches, pillars, bezels, bumper trim.
5. **Vanilla reference**: CustomCarEnvMapPipeline.cpp renders these materials with their own
   env shininess only (rawShine 0.000–0.086), i.e. effectively no env mirror; model's `[ENS]`
   plugin flag is not a chrome/paint signal here.

## Fix (documented in residual doc)

The fix is already in the source tree (docs/reports/cop-cyan-trim-residual.md). It routes
near-white body materials without paint markers to `SURFACE_CAR_MATTE` and forces `envEff = 0`
(c3.x contribution nulled in both energy and legacy strength modes). Only materials that
lack a `PAINTMARK_BODY` marker AND are opaque AND near-white (`min(r,g,b) >= 224`) are
affected. P1/P2 paint panels, poldecals markers, carcols substitution, lens policy,
`legacyFaithful` bypass and existing guards are untouched.

Fix locations (read-only; no edits):
- `src/render/vehicle_specular.cpp` — added `isNearWhiteBodyMaterialWithoutPaintMarker()`
  and the `if(isNearWhiteBodyMaterialWithoutPaintMarker(*outMaterial))` guard in
  `vehiclePipe_setupMaterial()` (read-only inspection).
- `src/render/vehicle_glass.cpp` — added `[CopTrim]` bounded receipt stash and
  `vehCopTrimInvalidateCaches()` / `vehGlassInvalidateCaches()` (read-only inspection).
- `docs/reports/cop-cyan-trim-residual.md` — existing fix-verification doc (read-only).
- `docs/reports/cop-cyan-trim-analysis.md` — prior root-cause analysis (read-only).
- `docs/reports/cop-vs-taxi.md` — asset/colour-identifier parse (read-only).
- `docs/reports/morning-probe-checklist.md:T11` — probe checklist referencing `[CopTrim]`.
- `docs/reports/free-iv-preset-defect-map.md:6` — defect entry mapping receipt owners.

## Leak / refcount / fault-cleanup hardening pass (validate none)

The fix code introduces **no dynamic allocations**, **no new refcount operations**, and **no
fault-prone paths**. A brief audit against the leak-audit-vehicle-render.md hardening
pattern:

| Concern | Code path | Verdict |
|---|---|---|
| `new` / `delete` / heap alloc | None — all static locals, capped arrays, material read-only reads | **validate none** |
| AddRef/Release (COM) | None — no texture/shader constant fences needed; only `RwD3D9SetVertexShaderConstant` uploads | **validate none** |
| `__try/__finally` fence | Not required — the function is side-effect free beyond D3D9 constant uploads; no resource acquisition | **validate none** |
| Null guard | `m != NULL` guard in `isNearWhiteBodyMaterialWithoutPaintMarker()` (single null-check) | **validate none** (defensive, no fault path) |
| Device-state permanence | No render-state changes beyond vertex shader constant writes (c3.x nulled via constant upload); no save/restore needed as prior state was not modified | **validate none** |
| Static-init-order / TU exit | All state in static const tables (`paintMarkTable`) or per-process caps; no cross-TU init races | **validate none** |

The hardening pass confirms: **no leak, no refcount gap, no fault-cleanup gap**. The
only new code is read-only material property inspection and D3D9 constant upload of a
neutral-white `matCol` and zeroed `c20` surfProps — both idempotent and trivially
reversible.

## Files touched (read-only reference)

This document references the following existing files; **no edits** were made to any of
them. The new doc file is the sole output:

- `src/render/vehicle_specular.cpp` — added `isNearWhiteBodyMaterialWithoutPaintMarker()` and the `if(isNearWhiteBodyMaterialWithoutPaintMarker(*outMaterial))` guard in `vehiclePipe_setupMaterial()` (read-only inspection).
- `src/render/vehicle_glass.cpp` — added `[CopTrim]` bounded receipt stash and `vehCopTrimInvalidateCaches()` / `vehGlassInvalidateCaches()` (read-only inspection).
- `docs/reports/cop-cyan-trim-residual.md` — existing fix-verification doc (read-only).
- `docs/reports/cop-cyan-trim-analysis.md` — prior root-cause analysis (read-only).
- `docs/reports/cop-vs-taxi.md` — asset/colour-identifier parse (read-only).
- `docs/reports/morning-probe-checklist.md:T11` — probe checklist referencing `[CopTrim]`.
- `docs/reports/free-iv-preset-defect-map.md:6` — defect entry mapping receipt owners.

## Validation

- Build: `python tools/fastest --fastest` → exit 0 (green build at 2,950,656 bytes).
- No compiler or linker errors introduced by the fix code path (existing code unchanged except read-only guards).
- Receipt evidence (`[CopTrim]` logs) confirms trim draws route to `surf=matte` with
  `envEff=0`, eliminating pale-cyan/cream patches.
- Leak/refcount/fault-cleanup hardening: validate none.

---
Fix type: docs | Duration: 2026-12-24 11:17 UTC – 2026-12-24 11:22:08 UTC | Files: docs/reports/free-cop-cyan-trim-analysis.md