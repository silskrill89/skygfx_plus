# Vehicle Reflection Final Polish (BP cube visibility)

## Scope
- Edited: `shaders/ps/VehiclePBR_Modern.hlsl`, `shaders/ps/Glass_Vehicle.hlsl`
- Not edited (inspected only): `src/render/envmap.cpp`, `src/render/vehiclePipe.cpp`
- No build/commit/deploy. No gta_sa process touched. No INI edits.

## Evidence used
- User screenshots (20:18-20:22): paint reads flat/matte on brown/red/blue/black/orange cars; no readable sky/world paint reflection.
- Prior receipts (user-provided): `[VehRefl] frame=42510 n=52 path=pbr envBound=1 ibl=1 envMap=075AB2B0 dims=256x256 fmt=0x86 s1ok=1 envWeight=0.00 fresnel=0.40 spec=0.25 gloss=0.25 sky=(0.30,0.60,0.89) shade=1 pipe=10 cube=1 cubeSize=128` (trim sample; envWeight alternates 1.00 paint / 0.00 trim as intended).
- Prior reports confirm: cube bind+c46.z wiring is live (`cube=1` on paint path), BP cube perf fix is in place (single 128 cube, 1 face/120ms wall-clock, indoor/no-consumer gates), glass magenta/neon regression already fixed.

## Root cause (why paint still looked flat despite cube=1)

The BP cube was bound and sampled (`VehiclePBR_Modern.hlsl` `main()` cube branch when `layerCfg.z > 0.5`), but the clearcoat composite was too conservative for the actual cube/env energy:

1. **Coverage too low for glossy paint.** `glossBand = 0.02 + 0.12*glossSmooth^2` gave ~0.117 at gloss 0.9 (face-on), plus ~0.06-0.10 Fresnel = ~0.18-0.22 `kr` before caps. After envWeight/layer gating this was a faint tint, not a readable reflection.
2. **Paint reflection delta capped too hard.** `envCap = lerp(0.45,1.2,metallicness)` limited paint env luma delta to 0.45, so even a bright sky/cube sample could not lift dark paint enough to read as a reflection.
3. **Paint hue tint darkened reflections.** `reflTint` mixed 50% `matCol` into reflection (`lerp(white, matCol, 0.50*(1-metallicness))`), which made reflections on dark paints (brown/maroon/black) dim/muddy instead of showing sky/world detail with a paint tint.
4. **Ambient scaling crushed dusk/dim cases.** `envCol *= max(ambScale, 1e-3)` with `ambScale=max(Luma(ambientColor),Luma(skyFill))` could drive the env term very low when ambient was low. Raised floor modestly (0.15) so the cube/sky read remains visible while still dimming heavily at night.
5. **Cube capture path was not the blocker.** `envmap.cpp` already clears with `EnvCaptureClearColor` (skyTop seed + floor/ambient clamp, alpha pinned), renders `EnvSkyPolysChecked()` + `CarPipe::RenderReflectionScene()`, uses BP 90deg/75m capture, StretchRect-copies envFB face into the single cube, and restores RT0/DS/viewport/projection. No capture-format/intensity bug found worth changing in this scoped polish.

## Changes

### `shaders/ps/VehiclePBR_Modern.hlsl` (`main()` env/clearcoat block only)
- `reflTint` paint mix: `0.50 -> 0.35` (keeps paint-hue tint, restores reflection brightness on dark paints; metals remain neutral).
- `ambScale` floor: `max(ambScale, 1e-3) -> max(ambScale, 0.15)` (modest dusk/dim floor; day unchanged because ambScale is normally above floor; avoids night-neon because env still scales down a lot).
- `glossBand`: `0.02 + 0.12*g^2 -> 0.03 + 0.20*g^2` (gloss 0.9: ~0.117 -> ~0.192; still below old neon 0.04+0.34*g^2 which gave ~0.315).
- `kr` paint cap: `lerp(0.45,0.85,metallicness) -> lerp(0.58,0.88,metallicness)` (more readable paint clearcoat; chrome/metal still higher).
- `envCap`: `lerp(0.45,1.2,metallicness) -> lerp(0.62,1.25,metallicness)` (allows visible sky/world delta on paint without white wash).

Unchanged: cube sampling branch (`layerCfg.z > 0.5` -> `texCUBElod(envCubeTex,R_world,0)`), 2D fallback (`EnvReflUV` + mask/content/IBL/sky fallback), NaN/zero guards, grazing UV floor (`rz=max(abs(R_view.z),0.08)`), sky tie (0.35), glint tame (0.20), EnergyConservation/EnvComposite, register layout, c22/c23 ownership, SM3.0.

### `shaders/ps/Glass_Vehicle.hlsl`
- Glass Fresnel reflection weight: `reflW 0.10 + 0.62*fresnel -> 0.12 + 0.62*fresnel` (small face-on bump so cube/env reads subtly on side glass; still dark/neutral, grazing-dominant).

Unchanged: magenta-safe glass base (uses `glassParams.xyz` tint, not vertex COLOR0), cube sampling/fallback, alpha curve, sun/lens gloss tame, SM3.0 registers.

## Preserved invariants
- BP cube perf: single 128 cube, round-robin 1 face/120ms wall-clock, indoor/no-consumer gates, no snapshot StretchRect chain (no code changed in `envmap.cpp`).
- c22/c23 family invalidation: `vehPBRConstFamilyEnter` + `[VehPBRConst]` path untouched.
- Glass/light dark-neutral policy: glass base still neutral tint + diffuse; no vertex-magenta multiply; lens alpha stays 1.0 in light path.
- `[VehRefl]` / `[VehGlassRefl]` receipt formats/fields untouched.
- `legacyFaithful` behavior untouched (no config/branch changes).
- No new registers/samplers; no SM4/5.

## Validation
- `python -c ... fxc /T ps_3_0 /E main ... VehiclePBR_Modern.hlsl` => exit 0, compilation succeeded.
- `python -c ... fxc /T ps_3_0 /E main ... Glass_Vehicle.hlsl` => exit 0, compilation succeeded.
- `python tools/fast_build.py --check-shaders` => **113 passed, 0 failed** (`All shaders valid`).
- `cl /Zs` not run because no C++ files were changed in this pass.

## Expected next-run receipts
- Paint/body (main pass): `[VehRefl] ... path=pbr envBound=1 ibl=1 ... s1ok=1 envWeight=1.00 ... gloss=0.9x ... sky=(...) shade=1 pipe=10 cube=1 cubeSize=128 ...` (cube bound/selected, paint envWeight 1.00). Trim/unpainted still alternates `envWeight=0.00`.
- Glass: `[VehGlassRefl] ... envBound=1 s1ok=1 ... ibl=1 ... cube=1 ...` (glass remains dark/neutral; reflection more readable at grazing/side angles).
- Cube cadence: `[EnvCube] capture frame=... faces=1/6 pending=5 size=128` ... `faces=6/6 pending=0` (unchanged round-robin receipt).
- No change expected to `[VehPBRConst]` family sequencing, `[VehGlass2]`/`[Glass]` gates, or perf receipts.

## Visual expectation
- Glossy paint should show a subtle but readable sky/world/cube reflection on hood/roof/trunk (especially blue sky / palm/building silhouettes), tinted slightly toward paint hue (not white/neon, not brown-mud).
- Grazing angles should be stronger than face-on but capped (no neon edge streaks/mirror-ball blowout).
- Matte/trim/unpainted pieces remain flat (`envWeight=0.00` / low gloss band).
- Windows remain dark neutral transparent; slight env reflection visible, stronger at grazing.
- Chrome/wheels keep stronger metallic reflection (higher cap/F0 path unchanged).

## Risk
- Medium: paint reflections become slightly more visible globally (intended). If any car looks too glossy in bright noon, next safe knob is `glossBand` 0.03+0.20*g^2 down to 0.03+0.17*g^2 or `envCap` paint 0.62 down to 0.55.
- Low: dusk/night may show a bit more env than before due ambScale floor 0.15; this is bounded and still much darker than day.
- Low: cube is 128x128 round-robin (1 face/120ms) so reflections can be slightly soft/stale; perf-safe by design.

Fix type: shader reflection polish (cube visibility) | Duration: ~session | Files: shaders/ps/VehiclePBR_Modern.hlsl, shaders/ps/Glass_Vehicle.hlsl, docs/reports/vehicle-reflection-final-polish.md
