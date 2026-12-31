# Vehicle reflections IV fix

## Screenshot diagnosis
- User report: "vehicles dont match reef fix the f4relfcxitons" (reflections) + gameplay screenshot (pasted-image-1.png, Grove 06:38, IV preset, build 2,730,496) and 2 LA 1992 reference photos.
- Game screenshot: yellow taxis / grey-blue sedan rendered flat matte mustard/plastic; no sky/specular highlight wrap on paint, chrome bumpers/grille flat, windows opaque/dark with no sky reflection. Environment/buildings look lit, so issue is vehicle shader path, not global lighting.
- Reference: glossy paint with bright sky/specular reflections on roof/hood/trunk curves, chrome glint, windows reflecting sky/street (fresnel/gloss), clear lit-vs-shadow contrast.
- Root cause (code): IV preset (`vehiclePipe=CAR_GTAIV`, dispatch case in `src/render/vehiclePipe.cpp`) routed to `CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2` and took the `ivPath` frozen branch. That branch bound `vehiclePBRVS` + frozen `gtaivVehiclePS` (diffuse-only PS; no constant reads, RGB doubled, env term `v2.w` killed by `c21=0`), never bound env map s1 / IBL s3 / c28 sky, never uploaded c22/c23 via `pipeUploadPBR`, halved matCol to compensate PS doubling, and did not use the `Glass_Vehicle` reflective glass path. Result: zero environment reflection/spec/IBL on paint and no reflective glass.

## Path chosen
- **Option A (implemented, per user clarification @4485):** route `CAR_GTAIV` to the modern PBR vehicle renderer `CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR` (same as `CAR_MODERN`), not the frozen GTAIV diffuse shader.
- Change is dispatch-only in `src/render/vehiclePipe.cpp` (`case CAR_GTAIV`): calls `CustomPipeRenderCB_EnvPBR` when `iCanHasNeoCar`, else falls back to PS2 with throttled `[VEHICLE] CAR_GTAIV ... PS2 fallback` log (mirrors CAR_MODERN guard/fallback). `!UG_mod`/skip guard preserved.
- Preset value remains `vehiclePipe=CAR_GTAIV` (9); buildingPipe/colorFilter/ivGrade/other IV preset config untouched. No INI/main_config/skygfx/presets_table edits.
- The frozen PS2 IV branch code remains in place as a fallback-only path (and keeps its existing SEH fences/receipts) but is no longer the normal IV preset path.

## What this gives (modern PBR path)
- Body paint: `VehiclePBR_Modern` PS `main` + `vehiclePBRVS`, real env map on s1 (`reflectionTex`), IBL cubemap on s3 (`g_iblTex`) gated by indoor/sphere-map, c28 sky params (`skyTop` + `refl.skyReflect`), c22/c23 via `pipeUploadPBR`, c24 ambient, c44 chrome params, c20 reflection-model toggles, matCol uploaded unhalved (linearized) per normal PBR contract.
- Glass: `Glass_Vehicle` shader with env s1, IBL s3, c28 sky tint, perspective env UVs (c1 tanHalfFov), glass/light params in c22/c23 glass layout, alpha/blend state fences/restores.
- Chrome/trim: BRDF/chrome promotion + `refl.chrome*` values through normal PBR path; `CopTrim`/unpainted-body-trim demotion remains active (sets `envEff=0` for literal-white non-marker trim) so cyan trim regression stays guarded.
- Carcols paint marker substitution, taxi/FBI/SWAT lens policy, legacyFaithful vanilla bypass, default PBR/non-IV paths unchanged.

## Shader/register contract (relevant)
- VS: `vehiclePBRVS` (main_vehiclePBR). c0-c3 WVP, c4 ambient, c5-c11/c12-c18 lights, c19 matCol, c20 surfProps, c21 fxParams, c24-c27 world, c28 lit/prelight fallback, c29-c35 as used, c30-c33 world, c34 eye.
- PS modern: c0 surfProps (per existing path), c1 fxParams, c2 eyePos, c3 iblParams/env, c4 cloud shadow, c5-c11/c12-c18 lights, c19 matCol, c20 ambient/ibl/reflection toggles, c22/c23 ONLY via `pipeUploadPBR`, c24 ambientColor, c25-c27 view rotation, c28 sky, c44 chrome/refl model, c46 layer mask/ibl availability.
- Glass PS: Glass_Vehicle uses s0/s1/s3 + c1/c12/c22/c23/c25-c28 (no PS c19/c0 dependency as noted in code).
- Textures: s0 diffuse, s1 env/reflection, s2 mask, s3 IBL cubemap (raw `g_iblTex`), s4 not used as normal blend for this path.

## Log values to look for (next run, IV preset)
- `[VehRefl] frame=... n=... path=pbr envBound=1 ibl=1 s3=<non-null> envWeight=<~0.4 scaled*boost> fresnel=<cfg> spec=<shine> gloss=<0..1> sky=(r,g,b) shade=1 vs=<ptr> ps=<ptr>`
  - `path=pbr` confirms modern PBR renderer is active (not frozen). `envBound=1` means reflectionTex present and not in spheremap pass. `ibl=1 s3!=0` means IBL cubemap bound (outdoors). `envWeight/spec/gloss > 0` means reflection contribution active. `sky` should be non-zero outdoors.
- `[VehiclePBR] === FRAME ... ===` / `shaders: VS=... PS=...` / `refTex=... raster=...` / `envFB=...` confirms EnvPBR callback is running and env sources exist.
- `[VehBlack]` should NOT report envTerm/maskTerm/iblTerm all near zero for normal painted bodies.
- `[CopTrim]` may appear for literal-white non-marker trim (expected guard; envEff should be 0 for those only).
- `[Glass]` receipts remain for glass/light alpha hand-back.
- Fallback-only indicators (bad): `[VEHICLE] CAR_GTAIV: neoCar=0 unavailable -> PS2 fallback` or `[VehIV] envPS=off ... c21=0` would mean frozen path was used.

## Hardening/leak/refcount/fault-cleanup pass
- No new allocations, no COM refcount changes, no new D3D object ownership; receipt uses static POD locals only.
- No new NaN sources: uses existing sanitized upload paths/values (`envEff`/`refl`/existing finite guards in EnvPBR). No manual c22/c23 upload.
- Existing state-restore fences kept: `[Glass]` alpha/Z/address hand-back, EnvPBR exit-state restore, PS2 IV SEH fences remain in fallback code.

## Risks / residuals
- If `iCanHasNeoCar==0` under IV preset, dispatch falls back to PS2 frozen path (flat) with explicit log; mirrors CAR_MODERN behavior. If this happens in practice, relax guard to allow EnvPBR when PBR shaders exist.
- EnvPBR (modern path) does not carry the PS2 IV-only SEH `[VehIVfault]` fence wrappers; it is the same proven path used by CAR_MODERN. PS2 fallback retains those fences.
- Reflection visibility still depends on runtime env-map/IBL being populated (`reflectionTex`/`g_iblTex`) and on INI reflection strength (`vehEnvIntensity` currently 0.4 in user INI, mapped by profile; `vehEnvFallback=0` means PS fallback term off but env/IBL still active). If reflections remain weak, tune `vehEnvIntensity`/`vehEnvGlint`/`envPower`/`envFresnel` (report only; no INI edit made).
- Not runtime-verified in-game here (build/deploy only; game was running during build). Requires one in-game check with skygfx_dbg.log.
