# Glass / Vehicle Reflection Regression Fix

## Scope (honored)
- Edited only: `shaders/ps/Glass_Vehicle.hlsl`, `shaders/ps/VehiclePBR_Modern.hlsl`
- Not touched: includes (`PBR_Common.hlsli`, `env.hlsli`), `vehiclePipe.cpp`, config files
- Report: `docs/reports/glass-reflection-regression-fix.md`

## Root cause (proof)

### A) Magenta/pink windows (all cars, all body colours)
- `Glass_Vehicle.hlsl` glass path built the base as:
  - `float3 glassBase = diff.rgb * IN.color.rgb * diffConservation;` (LAYER 1, glass path)
- `IN.color.rgb` is the SA vehicle vertex `COLOR0`. On vehicle glass meshes this is the **magenta paint-marker/prelight placeholder (255,0,255)** (not a real tint). Evidence from report context: all car windows log `tex='vehiclegeneric256', glass=1, opacity~0.40, sky=(0.35,0.69,0.95); envBound=1`.
- Multiplying diffuse by magenta vertex color forced `glassBase` to magenta regardless of body/texture, so the blended window output became pink/maroon on every vehicle (taxi, pickup, Caprice, sports car) and tinted the reflection composite.

### B) Garish blue/pink neon edge streaks + over-strong body reflections (23:36 "LA1992 polish")
- **Glass over-mirror / pink env amplification:**
  - `reflW = saturate(0.30 + 0.66 * fresnel);` gave ~30% env at face-on (NdotV~1 => fresnel~0.04 => ~0.326 weight) so windows mirrored sky/env (sunrise pink) instead of staying dark/tinted.
  - `alpha = clamp(max(opacity, 0.50) * lerp(0.55, 0.92, fresnel), 0.30, 0.95);` raised opacity floor and blocked interior, making reflection dominate.
  - `skyAmt = ... * 0.3` and sun highlight `+= sunContrib * 0.08` added flat sky/sun wash.
  - Light/lens gloss was overdriven: `refl * tint * (0.20 + 0.85*fresnel)` and `sunContrib * tint * (0.28 + 0.45*fresnel)`, washing lenses toward neon/pink.
- **Body clearcoat over-driven (VehiclePBR_Modern `main()`):**
  - `glossBand = 0.04 + 0.34 * glossSmooth * glossSmooth;` => gloss 0.9 gives ~0.315 env band face-on (before Fresnel/shininess scaling), making side/hood/trunk read mirror-like.
  - `reflTint = lerp(float3(1,1,1), matCol.rgb, 0.25 * (1-metallicness));` left paint reflections almost untinted (white), so env sky/capture colours (blue/pink) showed as neon on saturated paint.
  - `envCol *= lerp(white, SkyHemisphereTint(skyFill), lB5*saturate(skyParams.w));` scaled sky tie too strongly (tinted reflections toward flat saturated sky).
  - `envGlint` boost `1 + 0.45*envGlint*lB2` over-brightened sun-mirror lift.
  - `envCap = lerp(0.85, 1.6, metallicness)` allowed paint env delta to reach 0.85 luma, washing panels.
  - No paint-side `kr` cap after scaling; combined with glossBand/Fresnel/shininess/wet scaling this allowed very high reflection coverage.
- **Grazing UV saturation (neon edge streaks):**
  - `EnvReflUV` used `rz = max(abs(R_view.z), 1e-3);` (and glass had the same inline projection). At grazing angles `R_view.z -> 0`, UV = `x/(rz*tan)` clamps to the env texture edge, sampling saturated edge texels (blue/pink) and producing streaks on trunk/hood edges.

## Fix (minimal/provable)

### `shaders/ps/Glass_Vehicle.hlsl`
- **Magenta base removed:** glass base now uses neutral glass tint (c22 `glassParams.xyz` / vehLensGlassTint) + diffuse texture, not vertex COLOR0:
  - `glassTint = glassParams.xyz; tintLum = dot(...); safeTint = (tintLum > 1e-4) ? glassTint : white; glassBase = diff.rgb * safeTint * diffConservation;`
  - Fallback to white when tint is unset (tintLum <= 1e-4). No change to c22 upload / tint source.
- **Grazing UV softened:** projection floor `rz` 1e-3 -> 0.08 (back-face fold/abs kept, convention unchanged) to prevent edge UV saturation.
- **Sky tie tamed:** `skyAmt` 0.3 -> 0.15.
- **Glass reflection/alpha tamed (natural dark transparent window, mostly grazing reflection):**
  - `reflW`: `0.30 + 0.66*fresnel` -> `0.10 + 0.62*fresnel`
  - sun highlight: `0.08` -> `0.04`
  - alpha: `clamp(max(opacity,0.50)*lerp(0.55,0.92,fresnel),0.30,0.95)` -> `clamp(max(opacity,0.12)*lerp(0.48,0.86,fresnel),0.08,0.90)`
- **Lens/light gloss tamed (opaque alpha remains 1.0):**
  - gloss layer: `0.20 + 0.85*fresnel` -> `0.08 + 0.55*fresnel`
  - gloss spec: `0.28 + 0.45*fresnel` -> `0.15 + 0.30*fresnel`

### `shaders/ps/VehiclePBR_Modern.hlsl` (`main()` env/reflection path)
- **Grazing UV softened:** `EnvReflUV` `rz` floor 1e-3 -> 0.08 (abs back-face fold kept; perspective convention unchanged; footer fix unaffected).
- **Reflection tint carries paint hue:** `reflTint` paint mix 0.25 -> 0.50 (metals remain neutral).
- **Sun glint tamed:** env glint boost `1 + 0.45*envGlint*lB2` -> `1 + 0.20*envGlint*lB2`.
- **Sky tie tamed:** multiplied sky-tie lerp factor by `0.35` (`lB5 * saturate(skyParams.w) * 0.35`) to avoid flat cyan/neon saturation while keeping the existing multiplicative SkyHemisphereTint mechanism.
- **Clearcoat band tamed:** `glossBand` `0.04 + 0.34*glossSmooth^2` -> `0.02 + 0.12*glossSmooth^2`.
- **Reflection coverage capped:** after existing scaling/metal floor, `kr = min(kr, lerp(0.45, 0.85, metallicness));` (caps paint; preserves chrome/metal readability).
- **Env cap tamed:** `envCap` `lerp(0.85, 1.6, metallicness)` -> `lerp(0.45, 1.2, metallicness)`.

## Before / after (key params)

| Location | Param | Before | After |
|---|---:|---:|---:|
| Glass LAYER 1 | glass base | `diff * IN.color(magenta) * diffConservation` | `diff * safeTint(glassParams.xyz, white fallback) * diffConservation` |
| Glass projection | `rz` floor | `1e-3` | `0.08` |
| Glass sky add | `skyAmt` scale | `0.30` | `0.15` |
| Glass refl weight | `reflW` | `0.30 + 0.66*fresnel` (~0.326 face-on) | `0.10 + 0.62*fresnel` (~0.125 face-on) |
| Glass sun | sun contrib | `0.08` | `0.04` |
| Glass alpha | opacity floor / curve / clamp | `max(opacity,0.50)*lerp(0.55,0.92,F)` clamp `0.30..0.95` | `max(opacity,0.12)*lerp(0.48,0.86,F)` clamp `0.08..0.90` |
| Lens gloss | gloss layer / spec | `0.20+0.85*F` / `0.28+0.45*F` | `0.08+0.55*F` / `0.15+0.30*F` |
| Body EnvReflUV | `rz` floor | `1e-3` | `0.08` |
| Body refl tint | paint mix | `0.25` | `0.50` |
| Body env glint | boost | `1 + 0.45*envGlint*lB2` | `1 + 0.20*envGlint*lB2` |
| Body sky tie | strength factor | `lB5*saturate(skyParams.w)` | `lB5*saturate(skyParams.w)*0.35` |
| Body glossBand | band | `0.04 + 0.34*g^2` (gloss0.9 => ~0.315) | `0.02 + 0.12*g^2` (gloss0.9 => ~0.117) |
| Body kr | cap | none (only saturate) | `min(kr, lerp(0.45,0.85,metallicness))` |
| Body envCap | cap | `lerp(0.85,1.6,metal)` | `lerp(0.45,1.2,metal)` |

## Expected next-run receipts / visual checks
- `[VehGlassRefl] ... glass=1` windows: dark/neutral tinted panes (no magenta/pink cast), interior visible through side/rear glass; reflections mostly at grazing angles, not a face-on sky mirror. envBound=1 remains valid.
- `[VehRefl] envBound=1`: body reflections present but subdued; paint hue visible in reflections (no untinted white/cyan neon), no blue/pink edge streaks on trunk/hood/edges.
- Taillight/headlight lenses: retain tint/hue, no pink neon wash; alpha still opaque (1.0) for light path.
- Desert/noon sky/contrast/road-noise issues are outside this shader-only scope (config/content), unchanged here.

## Validation
- `python tools/fast_build.py --check-shaders` (exit 0): **113 passed, 0 failed** (2.98s). Confirmed includes `PASS: Glass_Vehicle.hlsl` and all `VehiclePBR_Modern.hlsl` entries (`main`, `main_specCarFx`, `main_mobileVehicle`, `main_building`, `main_rubber`, `main_normMapVehicle`, `main_ps2EnvSpecFx`).
- `python tools/fast_build.py --fastest` (exit 0): compiled 7 shaders, 89 up-to-date, 0 failed (1.57s); MSBuild Release|Win32 incremental OK (4.49s); deploy OK.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` **2,716,672 bytes**, mtime **2026-12-26 00:41:12** (local).
- `gta_sa.exe` not running before `--fastest` (checked via PowerShell). No C1041/transient lock retries needed.

## Notes / safety
- Preserved ps_3_0 register usage and c22/c23 contracts (no CPU-side changes). `pipeUploadPBR()` ownership unchanged (not touched).
- Preserved EnergyConservation/EnvComposite helpers, NaN guards (`SafeNormalize`, `FiniteSample`, `ContentW`), quality gates (`SFX_ENV_REFLECTION`), and back-face fold perspective convention (only softened `rz` floor).
- Legacy-faithful paths unaffected (these shaders are PBR/glass paths); receipt formats untouched.
- Did not touch `PBR_Common.hlsli` / `env.hlsli` / `vehiclePipe.cpp` / config (owned/out of scope).
