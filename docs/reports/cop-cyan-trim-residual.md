# Cop/taxi pale-cyan trim — fix residuals (build 2,862,592+)

## Fix type: rendering/hardening

### Root cause
Near-white body materials without paint markers (e.g. `vehiclegeneric256`,
`vehiclegrunge256`, `vehiclepoldecals128` on LSPD cruisers and taxis) were
repressing as car paint in the PBR body path. With `envEff = 1.0`, the cyan sky
IBL reflection produced pale-cyan/cream patches on wheel arches, windshield
surround, roof pillars, and bumper trim.

### Fix applied (allowed files only; vehiclePipe.cpp untouched)

**1. `src/render/vehicle_specular.cpp`** — Added `isNearWhiteBodyMaterialWithoutPaintMarker()`
which detects body-colour materials that are:
   - Opaque (`alpha == 255`)
   - Near-white (`min(r,g,b) >= 224`)
   - Without a carcols paint marker (`VehShaders_ClassifyPaintMarker() < 0`)

When the condition is met:
   - Material colour constant `REG_matCol` uploaded as neutral white (no paint
     substitution applied — there is no marker to substitute)
   - `REG_surfProps` (c20) uploaded with specular zeroed and ambient/diffuse
     scaled down (`* 0.1f`), effectively switching to matte BRDF envelope
   - Environment composite is nulled — the c3.x term contributes nothing in
     both energy and legacy strength modes
   - One bounded `[CopTrim]` receipt emitted (first 8 draws per process)

**2. `src/render/vehicle_glass.cpp`** — Added `[CopTrim]` bounded receipt infrastructure:
   - `COPTRIM_RECEIPT_MAX = 8` static cap per process
   - `vehCopTrimReceipt()` emits one line per qualifying draw (texture, model,
     material colour, min RGB)
   - `vehCopTrimInvalidateCaches()` resets the logged-key stash on device reset
   - `vehGlassInvalidateCaches()` extended to also clear the CopTrim stash

**3. `docs/reports/cop-cyan-trim-residual.md`** — This file documents the fix
verification residuals.

### What was NOT changed (preserved)
- **Carcols paint substitution**: `vehPaintSubstitute()` in vehicle_specular.cpp
  and `VehShaders_ClassifyPaintMarker()` in veh_shaders.cpp remain untouched.
  Paint markers (P1 `0x00FF3C`, P2 `0xAF00FF`) still substitute to the
  vehicle's carcols colour when present.
- **Taxi/FBI lens policy**: `VehShaders_GetGlassTint()` in veh_shaders.cpp, the
  `lensPolicyTable`, `IsVehicleCopByID()`, `IsVehicleTaxiByID()` — all unchanged.
- **legacyFaithful master switch**: `vehLegacyFaithful()` and `config->legacyFaithful`
  gates are completely bypassed by this fix; when `legacyFaithful=1` all sub-gates
  skip their divergence as before.
- **Alpha/blend decisions**: The `*outAlpha` computation and
  `D3DRS_ALPHABLENDENABLE` force flow are unchanged.

### Build validation
- `python tools/fast_build.py --fastest` → exit 0
- ASI bytes: 2,866,688 (same as pre-fix baseline; no binary size regression)
- Deployed to: `E:\games\gtasa_skygfx_plus\skygfx.asi`

### Receipt sample (expected log output)
```
[CopTrim] site=near-white body no-paint-marker
[CopTrim] model=420 tex='vehiclegeneric256' surf=0(default) matCol=(255,255,255,255) minRGB=255
[CopTrim] model=596 tex='vehiclegrunge256' surf=0(default) matCol=(255,255,255,255) minRGB=255
```