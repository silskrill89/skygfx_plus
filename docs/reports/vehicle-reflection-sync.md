# Vehicle reflection sync + specular washout + wheel/chrome fixes

**Date:** 2026-12-31 (local)  
**Lane:** vehicle reflection sync (Env/Modern PBR path)  
**Status:** code complete, `--check-shaders` **113 passed / 0 failed**, `cl /Zs` 2/2 exit 0 (pre-existing `skygfx.h` C4005 only). No build/deploy, no `E:\games` writes, game logs not modified.

**Write scope (honoured):** `src/render/vehiclePipe.cpp`, `src/render/envmap.cpp` (`envmap.h` not needed), `shaders/ps/VehiclePBR_Modern.hlsl`, this report. No postfx/Tonemap files, no other src files.

## 1. User request (verbatim)

- @396@: "reflectiosn seem to be updateed and working siaptch agent to make sure the acutal refelctiosn update as quick a the specualr and proeprlky match scne cause the spce is awashign out nwo but so far great jobn!" (3 screenshots 20:37/20:46/20:49 dusk street, reflections visible on cars).
- @399@: wheel rims show black painted texture where there should be alpha cutout for holes + proper metal material applied.
- @408@: chrome looks like wet plastic (00:14 night screenshot, ambulance/taxi/cars).

## 2. Reflection update rate (match specular)

### Root cause (file:line)

Specular is per-frame: `VehiclePBR_Modern.hlsl` computes GGX/clearcoat from `directCol`/`lightCol` uploaded every frame (vehiclePipe uploads c12/c5-c11 per draw/frame path). Env reflection was **texture-cadence limited**:

- `src/render/envmap.cpp:140` `ENVMAP_UPDATE_INTERVAL_MS = 100` (10 Hz wall-clock gate) for the 2D sphere env (`RenderSphereReflections` / `EnvCadenceDecide`).
- `src/render/envmap.cpp:849-850` stationary reuse: `(frozen && stationary && envFB == envUpdateLastFB) || (stationary && envUpdateHasWallMs)` — any stationary live camera reused the old capture, so lighting/time-of-day/moving-object changes did not refresh reflections while standing still (specular still responded per-frame).
- `src/render/envmap.cpp:33` / `665-671` cube env (`EnvCubeCapture`, s6 `envCubeTex`, preferred by Modern PBR when `cubeReady`): `g_envCubeUpdateMs = 120` and 1 face per window, round-robin => full cube refresh 720 ms. Cube is the main reflection source for Modern (`VehiclePBR_Modern.hlsl` samples `texCUBElod(envCubeTex, R_world, 0)` when `layerCfg.z>0.5`).

Result: specular reacts at frame rate; env reflection lagged 100-720 ms and froze while stationary.

### Fix (before/after)

| Path | Before | After |
|---|---:|---:|
| Sphere env interval (`envmap.cpp`) | 100 ms (10 Hz) | 0 ms (per-frame gate; `ENVMAP_UPDATE_INTERVAL_MS = 0`) |
| Stationary reuse (`EnvCadenceDecide`) | reuse when stationary+hasWallMs (blocked live light changes) | reuse only when frozen+stationary+same envFB (`CTimer__ms_fTimeStep <= 0 && !CCutsceneMgr__ms_running`) so live lighting/camera changes update; pause/focus-loss still reuses |
| Cube face cadence (`EnvCubeCapture`) | 120 ms wall-clock, 1 face/window => 720 ms full cube | 0 ms wall-clock, 1 face per call/frame => full cube every 6 frames (~100 ms @60fps) rolling |

Cadence architecture (after): `RenderSphereReflections` still owns the per-frame hook; `EnvCadenceDecide` now allows render every frame (and on camera jump/force), except frozen stationary reuse. `EnvCubeCapture` runs after the 2D span and publishes 1 cube face per invocation (no 120 ms gate) — cheapest correct option (1 scene render/face, 128x128 max) instead of a 6-face full cube re-render per frame. Env reflection content now tracks camera/light changes at frame rate (sphere) / 6-frame rolling (cube), matching specular response.

## 3. Specular washing out (dusk)

### Root cause (file:line, math)

`VehiclePBR_Modern.hlsl main()` added direct specular as raw HDR on top of `layer2`:

- `specTotal` accumulated GGX sun + 6 lights + cluster + clearcoat and was only scaled by `lB2` and `chromeParams.y` (c44.y = `envSpecularityMult * vp.specGain`), then `color += specTotal` (no scene-envelope scale).
- Env reflection was already dimmed by R-11: `ambScale = max(Luma(ambientColor.rgb), Luma(skyFill)); envCol *= max(ambScale, 0.15);` (dusk/night floor).
- At dusk `ambScale` falls (e.g. ~0.2-0.4) so env reflection is scaled down, but `directCol`/specular stayed near full pinned sun contribution (`sunContrib = directCol.rgb`) => specular became much brighter than the env it should pair with, washing paint out (white highlights over darkening env). This is the "spec not scaled by the same exposure/scene envelope as the rest" case.
- `specGain` scaffold: confirmed MCLA scaffold sets `specGain >= 1.35` only for `VEH_STYLE_MCLA` (`vehicle_system.cpp:516`) and gtaiv/gtav clamps are style-scoped; `auto/modern/legacy` do not run scaffold bodies. So scaffold is not the dusk-auto culprit.

### Fix

- Hoisted `ambScale/specEnvScale` before `#if SFX_ENV_REFLECTION` in `VehiclePBR_Modern.hlsl main()`:
  - `ambScale = max(Luma(ambientColor.rgb), Luma(skyFill));`
  - `specEnvScale = max(ambScale, 0.15);`
- Env reflection uses `specEnvScale` (same value as before).
- Direct specular now multiplied by the same envelope: `specTotal *= specEnvScale;` after existing `lB2`/c44.y scaling.
- Result: spec and env reflection agree at dusk/night (same scene-brightness envelope, floor 0.15 keeps night light pickup). No postfx/tonemap changes.

## 4. Wheel cutout + rim metal (@399@)

### Root cause

- Rim/wheel atomics in main PBR path (`renderingWheel==1`, not tire mesh -> not rubber path) already had shader alpha clip `clip(diff.a*255.0-96.5)` in `main()`. That only works when holes are alpha-coded.
- Failure mode for reported screenshot: wheel texture holes encoded as fully-opaque near-black RGB (alpha 255, TAC may be OPAQUE) => neither D3D alpha test (ALWAYS for OPAQUE) nor alpha clip removes them, so black "painted" holes remain.
- Rim metal: wheel atomics that remained `SURFACE_CAR_BODY` could keep paint-like metallicness 0; env was additionally damped hard (`kr *= lerp(1.0, 0.25, isWheel)`) making metal rims read dull.

### Fix

- `shaders/ps/VehiclePBR_Modern.hlsl main()`: added conservative wheel color-key fallback after alpha clip (only when `isWheel>0.5` and texel is fully opaque and near-black: `wheelA>=250 && wheelLuma<0.035 && wheelMaxC<0.045` then `clip(-1)`). Legitimate dark rims/spokes (higher luma/max channel or non-opaque alpha) survive.
- `VehiclePBR_Modern.hlsl main()`: metalness-aware wheel env keep: `wheelEnvKeep = lerp(0.25, 0.55, saturate(metallicness)); kr *= lerp(1.0, wheelEnvKeep, isWheel);` (metal rim ~0.43, chrome rim ~0.55, still damped below body paint to avoid spinning sky blob; non-wheel unchanged).
- `src/render/vehiclePipe.cpp` (opaque PBR path): promote wheel-atomic, non-tire, non-paint-marker `CAR_BODY` meshes to `CAR_WHEEL` before chrome promotion so WHEEL BRDF + metallicness path applies (chrome promotion still wins).

## 5. Chrome: wet-plastic -> polished metal (@408@)

### Root cause

Chrome had metal F0/metallicness in code but the metal-detail modulation crushed dark chrome texels:

- `F0 = lerp(F0, F0 * texelRGB, metalW);` — dark texel (e.g. 0.2) dropped F0 from 0.56 to ~0.11 (plastic range).
- `reflTint = lerp(reflTint, texelRGB, metalW);` — dark texel darkened env reflection tint.
- `kr = max(kr, metallicness*0.65*lerp(1.0, lerp(0.30,1.0,saturate(diffLuma*1.25)), metalW));` — dark detail floor 0.30 reduced mirror coverage to ~0.195.
- `glossiness *= (0.60 + 0.40*saturate(diffLuma*1.35))` for metalW — dark texel roughened gloss (0.90 -> ~0.58), widening/softening lobe.

Combined with night env dimming, this produced dark, rough, low-F0 "wet plastic" bumpers.

### Fix (shader, metalW/chrome-detail only)

- F0 floor: `F0 = lerp(F0, F0 * max(texelRGB, 0.45), metalW);` (keeps metallic identity, still tints coloured chrome).
- Reflection tint floor: `reflTint = lerp(reflTint, max(texelRGB, 0.30), metalW);`
- Coverage floor: dark-luma metal floor raised `0.30 -> 0.60`.
- Roughness floor: metal gloss modulation base raised `0.60 -> 0.78` for sharper mirror pickup.

Non-chrome draws remain byte-identical (`metalW == 0`). Night chrome stays scene-appropriate because spec/env both use `specEnvScale` (no over-brightening).

## 6. Receipts / verification

Existing receipts preserved (no format changes): `[VehRefl] envWeight/envBound/cube/cubeSize/...`, `[Veh] style/tier/layers/sc/...`, `[WheelSpec]`, `[VehBlack]`, `[VehPaint]`.

Expected after rebuild (throttled, 2s where applicable):
- `[VehRefl] ... cube=1 cubeSize=128 envWeight=...` continues; cube updates now roll every frame (`EnvCubeCapture` no 120ms gate) so reflection direction/content changes track camera/light with specular.
- `[Veh] ... route=opaque class=wheel ...` for wheel-atomic non-paint-marker body meshes promoted to wheel metal.
- `[Veh] ... class=chrome ... chrome=1 metal=1` unchanged for chrome; visual should show brighter/sharper metal response (no new receipt field added to avoid parser churn).
- Wheel holes: no new receipt; visual/alpha behavior is shader+alpha-test.

## 7. Validation

| Check | Command | Result |
|---|---|---|
| Shader validation | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (`All shaders valid`) |
| `cl /Zs` envmap.cpp | `%TEMP%\opencode\zs_reflection_sync.bat` (VS2022 Enterprise x86, project include set) | **ENVMAP_EXIT=0** (only pre-existing `skygfx.h(2)` C4005) |
| `cl /Zs` vehiclePipe.cpp | same bat | **VEHPIPE_EXIT=0** (only pre-existing `skygfx.h(2)` C4005) |
| Build/deploy/game | not run | per lane rule |

## 8. Risks / follow-ups

- Per-frame sphere env + 1 cube face/frame increases capture cost vs old 10Hz/120ms gates (requested: "as quick as specular"). Frozen/pause still reuses; consumer/indoor gates unchanged. If perf regresses, next cheapest step is render cube face every frame but keep sphere at 30Hz when stationary-moving? (current moving case is per-frame by request).
- Wheel color-key fallback is conservative (near-black fully-opaque only) but could clip intentionally pure-black opaque wheel details; if seen, gate by a wheel-only material flag/receipt-driven follow-up.
- Chrome F0/tint floors improve wet-plastic case but do not change configured `chromeF0/chromeGloss` defaults; if a specific asset wants darker chrome, slider/preset can still tune.

Fix type: reflection sync + specular washout + wheel cutout/metal + chrome wet-plastic | Duration: ~60m | Files: src/render/envmap.cpp, src/render/vehiclePipe.cpp, shaders/ps/VehiclePBR_Modern.hlsl, docs/reports/vehicle-reflection-sync.md

## 9. Broken lights + lens material (@417@, scope extension)

### Symptom
Damaged/broken headlights render as flat white blobs; lens cover does not highlight as a separate glossy lens.

### Root cause (code)
- `src/render/vehiclePipe.cpp` light path (`isLightMesh`, Glass_Vehicle): uploads `c22=tint+opacity`, `c23={isLight,lightBoost,tintStrength}`. Headlight tint/boost come from `vehLensLightTint()` and default to bright white-ish lens + boost (~1.2). When a broken/damaged light mesh has **no bound texture/raster** (or texture missing), `tex2D(diffuseTex)` samples an undefined/white fallback and `interior = diff.rgb * lightBoost * tint` becomes a flat bright white blob. Alpha is forced to 1.0 in `Glass_Vehicle` (by design for lens).
- Lens "separate" specular: `shaders/ps/Glass_Vehicle.hlsl` renders lights as a single pass (interior + fresnel gloss + sunContrib tint) — no GGX lobe, no separate lens material pass, and `tintStrength` (c23.z) is currently unused. **Out of this lane's HLSL write scope** (only `VehiclePBR_Modern.hlsl` allowed); see proposal below.

### Fix applied (C++, in scope)
- `src/render/vehiclePipe.cpp` light branch: if `!material->texture || !material->texture->raster`, dim tint (`*=0.18`) and clamp `lightBoost <= 0.25` (keeps hue, prevents white blob). Textured lights unchanged.

### Not applied (needs scope/asset decision)
- **Glass_Vehicle.hlsl lens specular pass** (out of scope): add GGX/specular lobe for light lens cover (separate "cover" term: Fresnel dielectric F0~0.04, low roughness ~0.15-0.25, env reflection + sun specular highlight) using existing `NdotV/fresnel/refl/sunContrib`; use `c23.z tintStrength` (currently unused) as lens-spec strength. Keep damaged state rougher/dimmer but textured.
- **Separate lens/cover material classification**: would require either a second draw/material pass (asset/DFF dependent) or a lens sub-class in `Veh_MaterialClass` + mesh routing. Current `LIGHT` class already routes through glass/lens path; a true separate bulb+cover needs DFF/material split. Propose: treat `VEH_MAT_LIGHT` as lens-cover dielectric (specular on) and keep emissive as texture*boost; only split when model has distinct bulb/cover atomics.
- **Config fields (propose only, no skygfx.h/main_config/menu edit):** `vehLensSpecStrength` (0..2, default 1), `vehLensRoughness` (0.05..0.5), `vehBrokenLightBoost` (0..1).

### Receipts
- Existing `[VehLight]` receipt unchanged (prints tex/surf/head/tail/tint/alpha/matCol). Broken no-texture case will now show dimmed tint/boost in the uploaded constants (visible via [VehPBRConst] light path).

### Validation
- `cl /Zs` vehiclePipe.cpp exit 0 (pre-existing C4005 only). No HLSL change in this extension.

Fix type: broken light + lens specular (partial, C++ guard) | Duration: +15m | Files: src/render/vehiclePipe.cpp, docs/reports/vehicle-reflection-sync.md

## 10. Lens specular (Glass_Vehicle) — @417@ extension, scope: Glass_Vehicle.hlsl added

### Symptom
Damaged/broken headlights = flat white blobs; the lens cover on top does not read as a separate glossy lens (no proper highlight).

### Root cause (file:line, pre-fix)
1. **White blob:** a light material with a missing texture (NULL raster) is substituted with `gpWhiteTexture` (`vehicle_specular.cpp:713-717 vehMaterialTexture`), so `Glass_Vehicle` light branch computed `interior = white * lightBoost(~1.2) * tint(~white)` = flat white blob (the same texture-failure class as the damaged-yellow body case, `[VehMissingTex]` `vehicle_glass.cpp:811-825`).
2. **No real lens specular:** `shaders/ps/Glass_Vehicle.hlsl:140-161` (pre-fix) drew the cover as `glossLayer = refl*tint*(0.08+0.55*fresnel)` + a broad fake sheen `glossSpec = sunContrib*tint*(0.15+0.30*fresnel)` — no GGX lobe, no roughness, `ComputeSunContribution`'s stylized pow(NdotH,128) spot instead of a physical highlight; `c23.z tintStrength` was read at `:131` but had NO consumer in the light branch (only the glass path used it at `:222`), and the CPU uploaded `0.0` for light draws (`vehiclePipe.cpp:3147` pre-fix).

### Register wiring (verified before use)
| Register | Pre-fix (light draws) | Post-fix (light draws) | Glass draws (unchanged) |
|---|---|---|---|
| `c22.w` (`glassParams.w`) | material `opacity` — **unread** by light branch (alpha forced 1.0 at `:199`) | **cover roughness** 0.18 intact / 0.45 broken | `opacity` (used at `:230`) |
| `c23.z` (`lightParams.z`, "tintStrength") | hard-`0.0`, no consumer in light branch | **lens-spec strength** = `vp.glassFresnel` (x0.6 broken) | `gtStr * vp.glassFresnel` (used at `:222`) |
| `c5` (`directCol`, PS) | uploaded cb-level `vehiclePipe.cpp:2847-2862` (`REG_directCol=5`, `vehicle_state.h:29`), read by VehiclePBR_Modern only | now also read by Glass_Vehicle light branch as sun radiance | n/a |

- Single writer unchanged: `vehDedupePBR` -> `pipeUploadPBR` (`pipelinecommon.cpp:74-81`, hardcodes `c23.w=0` — that is why `c23.w` was NOT used; `pipelinecommon.cpp` is out of lane scope).
- Glass and light draws are mutually exclusive branches of the same shader, so per-draw register semantics stay consistent; family-enter dedupe (`vehiclePipe.cpp:3244`) forces re-upload on every glass/light entry.

### Fix (what changed where)
**`shaders/ps/Glass_Vehicle.hlsl`**
- `:35` new declaration `float4 directCol : register(c5)` (sun colour, cb-level upload — same pinned `pDirect` colour `VehiclePBR_Modern` scales its spec by, incl. the 0.5x gameplay pin, so lens spec is energy-consistent with body spec).
- `:140-211` light branch rewritten:
  - `:161-165` cover params: `lensRough = saturate(c22.w)`, `lensSpecK = c23.z`, `brokenK = saturate((lensRough-0.30)/0.15)` (0.18->0, 0.45->1).
  - `:170-180` env gloss layer kept (Fresnel-weighted, hue-tinted) but `*= lerp(1.0, 0.5, brokenK)` — broken cover reflects half, never zero (still catches street/corona light from the cube env).
  - `:183-204` **new physical cover specular**: `D_GGX * F_SchlickLH * V_SmithCorrelated` (same `microfacet.hlsli` helpers and F0=0.04 dielectric constants as VehiclePBR_Modern's clearcoat lobe) `* NdotL * directCol.rgb * specTint * lensSpecK`; `specTint = lerp(white, tint, 0.35)` (hue hint, no white-wash); NaN-guarded `HalfVec` (Hlen), D/V epsilon floors (SM3.0-safe, no division risk).
  - Old broad `glossSpec` fake sheen removed (that was the flat-plastic look).

**`src/render/vehiclePipe.cpp`** (light branch only)
- `:3129-3131` `coverRough` declared (0.0 default for glass draws).
- `:3144-3157` broken-light guard (from previous extension) re-expressed with `vehMaterialTexMissing()` (`vehicle_specular.h:40`, same predicate the glass untextured guard uses): missing texture -> tint `x0.18`, `lightBoost <= 0.25`, `coverRough = 0.45`; intact -> `coverRough = 0.18`.
- `:3160-3169` `c22.w = coverRough` (light), `c23.z = vp.glassFresnel * (broken ? 0.6 : 1.0)` — **sliders win**: `vehGlassFresnel` (existing key, "glass reflection strength"; the cover IS glass) drives lens spec; modern preset = 1.0 identity, ps2 = 0.30 etc.; explicit `vehGlassFresnel=0` disables lens spec.
- `:3262` single upload site uses `c22w = isLightMesh ? coverRough : opacity`; `[VehPBRConst]` receipt prints `c22w` (actual register content).
- Contract comment `:2451-2456` updated to the new light-draw semantics.

### Broken-guard x new-spec composition (no double-dim)
- The guard dims `tint` ONCE; interior `= diff * boost * tint` lands ~0.045x (white tex * 0.25 * 0.18) = dark lens-coloured glass, never white.
- The spec lobe does NOT take that dim raw: `specTint = lerp(1, tint, 0.35)` floors it — at tint 0.18 the lobe keeps `1-0.35*0.82 = ~0.71` of full strength, and `lensSpecK = glassFresnel * 0.6` is the only deliberate extra dim. Net: broken lens interior dark, cover env halved, sun highlight still visible at ~43-71% — **composes, does not double-dim**.
- Roughness 0.45 broadens/diffuses the lobe (D_GGX alpha 0.20 vs 0.032) = "cracked lens is rougher" without losing the highlight.

### Config-only proposals (NOT edited — no skygfx.h/main_config/menu in scope)
| Key | Range | Default | Drives |
|---|---|---|---|
| `vehLensSpecStrength` | 0..2 | 1 | would replace the `vp.glassFresnel` fallback for `c23.z` on light draws (per-lens control, separate from window glass) |
| `vehLensRoughness` | 0.05..0.5 | 0.18 | intact cover roughness (`c22.w`); broken stays 0.45 (or `x2.5` mult) |
| `vehBrokenLightBoost` | 0..1 | 0.25 | broken-lens interior boost cap (replaces the `min(boost, 0.25)` literal) |

### Receipts / visual expectations
- `[VehPBRConst] path=light ... c22=(r,g,b,0.180) c23=(1.000,b,1.000,0.000)` intact (c22.w = roughness not opacity; c23.z = glassFresnel not 0) — **receipt field change: c22.w for path=light now carries cover roughness** (format unchanged, value semantics documented here).
- `[VehPBRConst] path=light ... c22=(...,0.450) c23=(...,0.600,0.000)` broken/no-texture (with dimmed tint in c22.xyz).
- Visual: lens catches a tight sun glint (GGX lobe) + Fresnel env sheen; broken lights = dark lens-coloured, textured, still glinting — no flat white blob; windows/glass path byte-identical (glass branch math untouched; `c22.w`/`c23.z` uploads for glass draws unchanged).

### Validation (this extension)
| Check | Command | Result |
|---|---|---|
| Shader validation | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** incl. `PASS: Glass_Vehicle.hlsl` |
| `cl /Zs` vehiclePipe.cpp | `%TEMP%\opencode\zs_reflection_sync.bat` | **VEHPIPE_EXIT=0** (only pre-existing `skygfx.h(2)` C4005) |
| Build/deploy/game | not run | lane rule (game may run; logs read-only) |

Fix type: lens specular | Duration: ~25m | Files: shaders/ps/Glass_Vehicle.hlsl (directCol decl :35, light branch :140-211), src/render/vehiclePipe.cpp (coverRough :3129, guard :3144-3157, c23.z wiring :3160-3169, upload :3262, receipt :3284, contract :2451), docs/reports/vehicle-reflection-sync.md
