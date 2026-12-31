# Vehicle reflections polish (LA1992 gloss / envBound=0 root cause / glass)

Lane write scope: `src/render/vehiclePipe.cpp`, `shaders/ps/VehiclePBR_Modern.hlsl`, `shaders/ps/Glass_Vehicle.hlsl` (+ this report).
Build: `python tools/fast_build.py --fastest`, no `gta_sa.exe` running.

## 1. `envBound=0` root cause (proven from line refs + 23:24:35-23:27:04 log)

**Not a missing bind.** `reflectionTex` is alive and populated on the main pass:

- `vehicle_env.cpp:319` creates `reflectionTex`; `envmap.cpp:127 MakeEnvmapRasters` attaches the 256x256 `envFB` raster (`vehicle_env.cpp:359-365` `[VehEnv] init tex=07A0B2D8 raster=... 256x256`; log line 385).
- `envmap.cpp` sphere capture renders every ~2 s into `envFB`: log `1C4C3180 256x256 ... levels=9`, `sphere.luma capture luma avg=108-131 max=159-255` (real sky/world content, mips generated).
- Main-pass bind: `vehiclePipe.cpp:3682` `vehDedupeTexture(&vehDedupe, gRenderingSpheremap ? NULL : reflectionTex, 1)` → `vehicle_state.cpp:492-511` binds `reflectionTex` (or `gpWhiteTexture` fallback) on stage 1 via `RwD3D9SetTexture`; `[CopPaint]` on main pass logs `s1=256x256[f=2/2/2 a=1/1]` (log line 11937) and `[VehBlack]` main-pass lines log `s1=07A0B2D8` (e.g. `frame=53412`, `frame=54125`).
- The **sphere-map capture callback also runs this EnvPBR callback** (it renders the world into the env RT). Inside that capture `gRenderingSpheremap = true` (`envmap.cpp:967`, `env_capture.cpp:471`, `neo_env.cpp:380`) and the s1 bind is deliberately suppressed to avoid a D3D9 feedback loop (`vehiclePipe.cpp:3682`, same guard at `:3032/:3774`).
- Old receipt formula at (old) `vehiclePipe.cpp:3969`: `envBound = (!gRenderingSpheremap && reflectionTex != NULL)`. During capture draws that is **0**, and those capture draws consumed the entire first-8 budget: log lines 1910-2025 all at `frame=16630` (a single capture frame at 23:25:37.614, n=0..7, `envBound=0`) right next to `RenderReflectionScene enter` and `sphere.luma capture`.
- Proof it is a sampling artifact, not a constant 0: the same receipt alternates `envBound=1` on main-pass samples (n=22 frame=22046, n=24 frame=22672, n=26, ...) and `envBound=0` only on capture samples.

So the render path was already binding s1; the receipt misled diagnosis, and the remaining visual problem was the **strength of the reflection term** in the shaders (below).

## 2. Why the paint/glass still read flat (math, from current shader)

`VehiclePBR_Modern.hlsl main()` before this change:
- `clearcoatFresnel = Schlick(NdotV, F0=0.04)`; `kr = saturate(clearcoatFresnel * shineK + 0.03)`. At chase-cam angles (NdotV 0.6-0.85) kr ≈ 0.07-0.10 → only 7-10% of a 256² env capture (luma ~0.43, ×`ambScale`~0.77) reached a dark paint panel → ~0.03 linear, invisible against the sky-lit body.
- `reflTint = lerp(white, matCol, 0.5)` halved every saturated paint's reflection (clearcoat is colourless).
- `envCap = 0.55` luma clipped the bright half of the sky before the composite.
- `rx/ry` masking: none (mask OK).

`Glass_Vehicle.hlsl` before:
- `color = lerp(glassBase, refl, fresnel)`: F0 0.04 face-on, 0.07 at NdotV 0.5 → 93-96% dark window texture, no sky.
- `alpha = max(opacity, 1/3) * lerp(0.28, 0.72, fresnel)`: with material opacity 0.5-0.56 output alpha is 0.14-0.36, so the little reflection present was attenuated again by SRCALPHA blending.
- Lens cover gloss was `refl * tint * fresnel * 0.15` ≈ 0.6% face-on → no chrome glint.

## 3. Changes by file

### `src/render/vehiclePipe.cpp`
- `[VehRefl]` rewritten (opaque path):
  - **skips `gRenderingSpheremap` capture draws** so the first-8 budget is main-pass evidence only;
  - `envBound = (!spheremap && reflectionTex && reflectionTex->raster && dims>0)`;
  - adds `envMap=<ptr> dims=WxH fmt=0x%X s1ok=<device stage-1 GetTexture non-null> pipe=<config->vehiclePipe>` (`GetTexture` result Released — no leak);
  - time-keyed throttle (`GetTickCount`, 5 s change spacing; wrap-safe) because `renderFrame` advances ~1800/s in this build (old 300-frame gap printed every ~0.16 s; 378 lines/90 s).
- `[VehGlassRefl]` new bounded receipt (glass/light branch, main pass only, first 8 + change/5 s): `tex glass light opacity envBound s1ok dims fmt ibl s3 sky(4) pipe`. No per-draw flood.
- s1 env sampler `vehForceEnvSampler(dev, 1, true)` and s2 mask `vehForceEnvSampler(dev, 2, true)` (CLAMP, LINEAR min/mag/mip) so a leftover WRAP/POINT from another pass cannot fold/block the capture or mask edges. `[VehBlack] envTexOn` now also requires a non-NULL raster.
- Untouched: CopTrim unpainted-trim rule (`envEff=0`), carcols paint-marker substitution, taxi/FBI/SWAT lens policy, legacyFaithful bypass, legacy Env/PS2/Xbox/Mobile callbacks.

### `shaders/ps/VehiclePBR_Modern.hlsl` (`main()` only)
- Clearcoat Fresnel F0 `0.04 → 0.06` for dielectric paint (`lerp(0.06, max(specularF0,0.06), metallicness)`).
- Gloss-driven clearcoat reflection band: `glossBand = 0.04 + 0.34 * glossiness²`; `kr = saturate(clearcoatFresnel*shineK + glossBand*(1-0.45*metallicness))`; metallic floor `metallicness*0.65` (chrome mirror).
  - gloss 0.90-0.95 paint → kr ≈ 0.36-0.42 face-on (was ~0.07), grazing higher via Fresnel;
  - matte/trim gloss 0.25 → band ~0.06 and CPU envEff×glossiness keeps it flat;
  - c22.x gloss still comes from `VehShaders_GetPaintPBR` paintRow (unchanged).
- `reflTint` paint mix `0.5 → 0.25` (clearcoat reflects nearly untinted sky).
- Sun glint boost `0.25 → 0.45` (gated lB2, `vehEnvGlint` extra term unchanged).
- `envCap` paint `0.55 → 0.85` (metals stay 1.6).
- All NaN/zero guards, layer bits (c46 = 255), fallback chain (s1 → s3 → sky via c20.y) and c28 sky tie unchanged; MSVC/FXC SM3.0 compile clean.

### `shaders/ps/Glass_Vehicle.hlsl`
- Window reflection weight `lerp(glassBase, refl, saturate(0.30 + 0.66*fresnel))` (was `fresnel` only).
- Window alpha `clamp(max(opacity,0.50) * lerp(0.55,0.92,fresnel), 0.30, 0.95)` (was `max(opacity,1/3)*lerp(0.28,0.72,fresnel)`), so the reflection survives SRCALPHA blending while windows stay see-through.
- Glass sun highlight `0.04 → 0.08`.
- Lens cover gloss `refl*tint*(0.20 + 0.85*fresnel)`, sun glint `sunContrib*tint*(0.28 + 0.45*fresnel)` (chrome-like glint on the cover, lens-tinted).

## 4. Expected next-run receipts / visual look

- `[VehRefl] ... path=pbr envBound=1 ibl=1 s3=<ptr> envMap=<ptr> dims=256x256 fmt=0x86 s1ok=1 envWeight=1.00 ... gloss=<0.9x> pipe=10|9` within the first 8 lines after entering the world (capture-pass `envBound=0` lines are gone). If a real failure occurs `envBound=0` / `s1ok=0` now means a genuinely missing/detached reflectionTex or dropped device bind.
- `[VehGlassRefl] ... glass=1 opacity=0.5x envBound=1 s1ok=1 dims=256x256 ibl=1 sky=(0.35,0.7x,1.00,0.60)`.
- Visual: glossy paint carries a visible sky/cloud/sun sheen across hood/roof/trunk (kr ~0.36-0.42 + Fresnel rise at grazing, sky not clipped at 0.55), warm saturated paint keeps near-white sky reflection instead of tinted-down mud; chrome/wheel trim mirrors (kr ≥ 0.65 + F0 0.56); windows show sky/street reflection with Fresnel rise while still showing interior at face-on; lens covers glint. Matte interiors/trim and `SURFACE_CAR_MATTE` literal-white non-marker trim stay flat (envEff=0 / ×0.25).

## 5. Hardening / leak / fault-cleanup
- No new allocations or COM ownership: `dev->GetTexture(1, &t)` results are `Release()`d in both receipts; receipts use POD statics only.
- No manual c22/c23 upload added; body still goes through `vehDedupePBR` → `pipeUploadPBR`; glass keeps its single `vehDedupePBR` site.
- No new state writers; sampler changes are through the existing save/restore-aware `vehForceEnvSampler`; glass SEH/`__finally`/`[Glass]` hand-back untouched.
- Shader: all divisions/normalize/pow already guarded; new terms use saturate() and existing finite constants; no new samplers/registers.

## 6. Validation
- `python tools/fast_build.py --check-shaders` → **exit 0**, `113 passed, 0 failed` (`All shaders valid`), 2.74 s.
- `python tools/fast_build.py --fastest` (2 attempts, first RC 0, no gta_sa.exe; second after `[VehBlack]` one-line edit) → **exit 0**:
  - shaders: `7 compiled (VehiclePBR_Modern x6 entries + Glass_Vehicle), 89 up-to-date, 0 failed`;
  - MSBuild: incremental Release|Win32, 0 errors;
  - output `E:\games\gtasa_skygfx_plus\skygfx.asi` 2,738,688 bytes, deployed, mtime 2026-12-25 23:36:50 UTC.
- Runtime not verified here (no in-game run in this lane); requires one launch to confirm the receipts above.
