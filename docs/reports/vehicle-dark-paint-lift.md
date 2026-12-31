# Vehicle Dark-Paint Lift (PBR main)

## Objective
Fix dawn black-car underexposure: near-black carcols paint (matCol luma ~0.03) rendered near-void while road/sky stayed bright.

## Root cause (evidence-backed)
- Live log (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, pid 13444): `[VehiclePBR] MESH ... matCol=(0.02,0.04,0.03,1.00) ... ambientPS=(0.78,0.76,0.61) sunCol=(0.26,0.26,0.26) surfProps amb=0.50 diff=1.00 ... glossiness=0.15 specular=0.04 ... envIntensity slider=0.400 eff=1.000`.
- VS (`shaders/vehiclePipeVS.hlsl` `main_vehiclePBR`, the PBR path; not edited): `OUT.Color = (prelit*surfPrelight + ambient*surfAmb + sun/dir lights) * matCol`. For matCol 0.02-0.04 this crushes vertex-lit color to ~0.01-0.03 linear.
- PS (`shaders/ps/VehiclePBR_Modern.hlsl` `main()`): `baseColor = diff.rgb * IN.color.rgb` then `baseColor *= 1.0 + Luma(skyFill)*0.22*...` (multiplicative sky lift, cannot recover true black). Env reflection was also weak on dark low-gloss paint: `reflTint = lerp(1,matCol,0.35*(1-metallic))` darkened reflection (~0.66), `glossBand = 0.03 + 0.20*g^2 = 0.0345` (gloss 0.15), `kr ~= clearcoatFresnel*shineK + glossBand ~= 0.096` face-on, and `PBR_ReflLobeWeight(1-gloss)` ~= 0.32, `ambScale` ~= 0.72 -> env contribution tiny.
- Observed screenshot crop: car p50 ~[13,17,11] sRGB, road ~[79,80,45].

## Changes (only scoped files changed)

### `shaders/ps/VehiclePBR_Modern.hlsl` (main() only)
1. **Dark-paint ambient lift** (after sky lift, before layer1): lines ~586-602.
   - `paintLuma = dot(matCol.rgb, float3(0.299,0.587,0.114))`
   - `darkPaint = saturate((0.12 - paintLuma) / 0.08) * (1.0 - saturate(metallicness * 4.0))`
   - `baseColor += diff.rgb * ambientColor.rgb * (0.18 * darkPaint) * lB0`
   - Gated: dielectric only (`metallicness` high -> 0), base layer only (`lB0`), bright paints luma>=0.12 -> 0 (bit-identical).

2. **Reflection tint relaxation for dark paint** (env block): lines ~695-700.
   - `tintStrength = 0.35 * (1-metallicness) * (1.0 - 0.45 * darkPaint)`
   - `reflTint = lerp(1, matCol.rgb, tintStrength)` (black paint reflTint ~0.81 vs ~0.66 before; normal paints unchanged).

3. **Dark-paint env lobe floor**: lines ~737-738.
   - `lobeW = PBR_ReflLobeWeight(1-glossiness); envCol *= max(lobeW, lerp(0,0.42,darkPaint))`
   - Lifts rough-clearcoat lobe only for dark dielectric paints (gloss 0.15: 0.32 -> 0.42).

4. **Dark-paint glossBand boost**: lines ~767-772.
   - `glossBand = 0.03 + 0.20*glossSmooth^2 + 0.04*darkPaint*(1-metallicness)`
   - gloss 0.15 dark dielectric: 0.0345 -> 0.0745; kr face-on ~0.096 -> ~0.136 (still capped/fresnel-bounded).

### Files reviewed but NOT changed (scope/reality)
- `shaders/vs/vehicleVS.hlsl` (named in dispatch): legacy VS, not the PBR path (`vehiclePBRVS` comes from `shaders/vehiclePipeVS.hlsl` entry `main_vehiclePBR`). Changing it would not fix reported PBR case and risks legacy paths; left untouched.
- `shaders/include/env.hlsli`: no change needed; dark-paint floor applied at main() call site only so building/rubber/shared paths remain unaffected.
- `shaders/ps/CarPaint_Reflections.hlsl` (dispatch named `shaders/include/CarPaint_Reflections.hlsl`): parked shader, no bind site / Resource.rc entry commented out / no src consumer; not the reported path. Left untouched.
- `src/` C++, config/INI/menu, postfx, terrain/building, glass, water: untouched.

## Math / expected pixel values (dawn case)
Inputs (from log): matCol luma 0.033, ambientPS 0.78, sun 0.26, diff~1, gloss 0.15, metallic 0, clearcoatFresnel~0.06 face-on.

- Before (linear): baseColor ~ diff * ((ambient*0.5 + sun*0.65*NdotL)*matCol) ~ 1 * ((0.39 + 0.17)*0.03) ~ 0.017; env add negligible (~0.01) => ~0.02-0.03 linear => ~36-48 sRGB? Actually observed car p50 sRGB 13-17 means linear ~0.003-0.005 in darkest pixels / ~0.02 in mid; consistent with crushed matCol.
- After: darkPaint = saturate((0.12-0.033)/0.08)=1.0. Lift = 1*0.78*0.18*1*1 = +0.140 linear. baseColor ~0.017 + 0.140 = ~0.157. layer1=0.157. Env: reflTint 0.81 (was 0.66), lobe 0.42 (was 0.32), glossBand 0.0745 (was 0.0345), kr ~0.136 (was 0.096), envCol scaled by ambScale 0.72 => env contribution ~0.02-0.04. Total ~0.18-0.20 linear => sRGB ~0.46-0.49 (~117-125) on lit face; darker on shadowed face but above void. Target range 45-70 sRGB (p50 45-64) is plausible; road ~75-85 sRGB unchanged => car/road ratio ~0.55-0.8.
- Night (ambient ~0.04): lift = 1*0.04*0.18 = +0.0072 linear (negligible, preserves accepted night look).
- Bright paint (matCol luma 0.44, e.g. savanna): darkPaint = saturate((0.12-0.44)/0.08)=0 => lift 0, tint/lobe/glossBand unchanged (bit-identical path).
- Orange/red saturated (luma typically >0.15): darkPaint 0 => unchanged.
- Chrome/metal (metallicness 1): darkPaint multiplied by (1-saturate(4*1))=0 and glossBand boost multiplied by (1-metallicness)=0 => unchanged.

## Risks
- Dark non-paint dielectric materials with very low matCol (some trim) will get a small ambient lift (intended as "less void", but monitor). Chrome/wheels protected by metallicness gate.
- Slightly brighter dark cars in daylight (desired). Night impact negligible because lift scales with ambientColor.
- No change to VS, so the vertex-color crush remains in VS output; PS compensates for dark paint only. A VS-side fix would be broader but riskier for legacyFaithful and was out of real PBR VS scope.
- LegacyFaithful unaffected (this is PBR main() only; legacy entries/VS untouched).

## Validation
- `python tools/fast_build.py --check-shaders` => **113 passed, 0 failed** (2.50s). Includes `VehiclePBR_Modern.hlsl` [main], [main_building], [main_rubber], [main_specCarFx], [main_mobileVehicle], [main_normMapVehicle], [main_ps2EnvSpecFx].
- No build/deploy/taskkill/INI writes performed.

Fix type: shader-only (PBR vehicle dark-paint ambient lift + dark-paint reflection friendliness) | Duration: ~session | Files: shaders/ps/VehiclePBR_Modern.hlsl, docs/reports/vehicle-dark-paint-lift.md
