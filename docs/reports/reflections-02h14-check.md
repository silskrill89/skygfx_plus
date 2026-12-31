# Reflections check — run 2026-12-26 02:14:04-02:15:39

Read-only audit. Evidence: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (6457 lines, `[SESSION] skygfx run 2026-12-26 02:14:04 pid=10216`), screenshots in `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\` (actual filenames have `gta_sa_` prefix), old ref `2026-06/gta_sa_xCjDBiQF9g.jpg` (2026-06-30), current source lines in `src/render/vehiclePipe.cpp` / `shaders/ps/*.hlsl`, reports `glass-reflection-regression-fix.md`, `bp-cube-vehicle-reflections.md`, `vehicle-reflections-polish.md`.

## Verdict (short)

1. **`cube=0` is NOT the state during any vehicle screenshot, and is not the reflection blocker.** In the log `cube=0` appears only in the interior airport-cutscene receipts (02:14:35 n=0..7, 02:14:41 n=8, `ibl=0 s3=00000000`, `interior=1 cut=1`). From 02:14:46 onward (exterior, all 4 vehicle shots 02:15:02-02:15:31) every `[VehRefl]`/`[VehGlassRefl]` line has **`cube=1 cubeSize=256 ibl=1 s3=1FE8B020`**, and `[EnvCube]` captured **37 ok / 0 partial, faces=6/6** every ~2 s. The 6 PNG screenshots 02:14:29-02:14:38 are **airport cutscene frames with no vehicles in view**; the "cube=0" evidence window has no vehicle rendering at all. (`fallback=2D` on every `[EnvCube] capture ok` line is a literal suffix, `envmap.cpp:784`, not a failure.)
2. **The real cube blocker is `c46.z` (layerCfg.z) hardcoded to 0 in the opaque PBR body-paint upload** (`vehiclePipe.cpp:3868`). The log field `cube=` is computed from `envCube != NULL` (`vehiclePipe.cpp:4125`), i.e. pointer/bind only; it does not prove c46.z. Only the glass branch sets `.z = (envCube != NULL)` (`vehiclePipe.cpp:3097`). Rubber (`:3386`) and body paint (`:3868`) write `.z = 0`. Therefore `VehiclePBR_Modern.hlsl:623` `if(layerCfg.z > 0.5)` is dead code for body paint: **the BP cube work cannot affect any body panel**; body paint keeps using the 2D perspective env path (`EnvReflUV`/`tex2Dlod`).
3. **Body paint reflections read flat/too weak vs the old ref.** Black sedan: near-black with only a faint gray sky sheen (trunk pixel ~ (9,5,6), roof ~ (36,32,29), left door ~ (3,3,3) at 07:17; side reads gray ~ (60,55,49) at wider 06:51 angle). No palm/cloud/scene detail visible on hood/roof/trunk. Foreground yellow car at 02:15:02 is completely flat dark ochre (body pixels (68,44,4)-(76,52,18), uniform) — zero env gradient/reflection. No neon/magenta/edge-streak artifacts on any body.
4. **Windows are dark neutral, semi-transparent, NOT magenta, NOT mirrored, no neon stripes.** Interior/passenger is visible through the rear glass of the black sedan; the faint pink/purple blob in the distant shots is the interior/ped seen through transparent `vehiclegeneric256` glass, not a magenta window tint. Glass reflection is almost invisible (glass gets the cube, `c46.z=1`, but current `reflW = 0.10+0.62*F` and `alpha = max(opacity,0.12)*lerp(0.48,0.86,F)` at opacity 0.40-0.63 yield ~0.20-0.32 output alpha and ~0.13 reflect weight face-on).
5. **Tail lights are flat, dim red-orange strips with no glow/bloom halo.** At 07:17: left/right strip pixels ~ (107-121, 3-5, 1-5), amber corner ~ (150,43,35); pixels above the strip are black (3,3,3) → no halo. Slightly brighter amber corner only; no rich glow as in the target note.
6. **Target "night/dusk rich paint hue / tail-light glow" is not testable from this run**: the exterior shots are dawn/morning (HUD 06:48, 06:51, 06:53, 07:17; `SysDump wx=14/14` / `wx=14/2`, `clk 06:37-07:17`). Old ref is 2026-06-30 (older build). No night shot exists in this set.

## Log facts (exact)

| Item | Count / value |
|---|---|
| `[EnvCube] created` | 1 (02:14:23.241, size=256 fmt=21, live+snap) |
| `[EnvCube] capture ok` / `partial` | 37 / 0, all `faces=6/6` (e.g. 02:15:27.500, 02:15:29.602, 02:15:31.608) |
| `[VehRefl]` lines cube=0 | 9 — n=0..8, 02:14:35.026-02:14:41.874, `ibl=0 s3=00000000 envWeight=1.00 spec=0.30/0.75`, cutscene/interior |
| `[VehRefl]` lines cube=1 | 11 — n=9..19, 02:14:46.879-02:15:37.528, `ibl=1 s3=1FE8B020 cubeSize=256 envBound=1 s1ok=1`, `pipe=10` |
| `[VehGlassRefl]` cube=0 / cube=1 | 9 / 11 (same frames as above); `cube=1` lines e.g. 02:15:02.019 glass=1 opacity=0.50, 02:15:27.349, 02:15:32.529 glass=1 opacity=0.63 |
| `glass=1` lines in log | 13 (VehGlass2/VehGlassRefl; `vehiclegeneric256` surf=160, matA 102/128/160 → opacity 0.40/0.50/0.63, blend src=5 dst=6) |
| `[VehRefl]` envWeight=0.00 entries | n=9..16, 18, 19 (spec=gloss=0.25, the 5 s first-draw receipts; match matte/trim/demoted/interior draws, e.g. `[VehPaint]` tex='vehiclepoldecals128' eff=0.00, 'cabbie92interior128' eff=0.25). Not the paint body. |
| Black sedan body receipt | `[VehBlack] frame=35778` 02:15:28.238: tex='vehiclegeneric256' surf=160 c22=(0.950,0.129,1.000,0.000) c23=(0.000,0.150,1.500) envEff=1.000 shine=0.690 layers=255 ibl=1 base=0.000 matCol=(0.00,0.00,0.00) |
| `[VehBlack]` matCol=(0,0,0) | also 02:14:53.089 frame=17778, 02:14:58.101 frame=19433, 02:15:03.106 frame=20937 (c22=(0.95,0.80,0.90) c23=(0,0.25,1.2) shine=1.0) |
| Env capture content | `[EnvMap] sphere.luma capture luma avg=102-117 max=162-230` (real 256² content; not black/empty) |
| Weather/time | WxHour 06:38-06:46 `slot=2->3`, `tcSkyTop=(90,193,249) tcSkyBot=(189,145,109)`; 07:17 `wx=14/2@0.29`, skyTop (89,202,254), skyBot (159,147,136) |

## Source proof of cube wiring gap (current working tree = built at 02:11:15)

- `vehiclePipe.cpp:3803-3814` opaque branch: `envCube = (... && EnvCubeAvailable()) ? EnvCubeGetSnapshot() : NULL; dev->SetTexture(6, envCube)` — s6 is bound. Comment at 3799 says "shader selects cube when c46.z==1".
- `vehiclePipe.cpp:3867-3870` opaque branch:
  `float layerCfg[4] = { (float)config->vehPBRLayers, (!isIndoor && g_iblTex) ? 1.0f : 0.0f, 0.0f, 0.0f };` → **`.z` is 0.0f**. Guarded `if(!opaqueConstsDone)`, `opaqueConstsDone` is a per-callback local (`:2805`), so every opaque PBR callback rewrites `.z = 0`.
- `vehiclePipe.cpp:3096-3098` glass branch:
  `float layerCfg[4] = { 0.0f, (samp.bindIbl && g_iblTex) ? 1.0f : 0.0f, (envCube != NULL) ? 1.0f : 0.0f, 0.0f };` → glass gets `.z = 1` when cube snapshot is bound. So glass **does** sample the cube (`Glass_Vehicle.hlsl:53-60`, `SampleVehicleReflection`).
- `vehiclePipe.cpp:3385` rubber branch `.z = 0` (expected, documented).
- `VehiclePBR_Modern.hlsl:623-627`: `if(layerCfg.z > 0.5){ envRefl = texCUBElod(envCubeTex, float4(R_world, 0.0)).rgb; ... } else { EnvReflUV / tex2Dlod(envMapTex...) }` → unreachable for body paint as built.
- `vehiclePipe.cpp:4125` receipt: `const int cubeBound = (envCube != NULL) ? 1 : 0;` → `cube=1` only means snapshot pointer non-null (and s6 bound); it is not c46.z. There is no receipt field for `layerCfg.z`.
- Latent hazard for any future fix: because the opaque c46 upload is inside `if(!opaqueConstsDone)`, a per-draw conditional `layerCfg.z` (envCube can be NULL in capture/indoor) must be uploaded whenever it changes, not only once per atomic.

## Why paint reflections look flat even on the 2D fallback path

For the black sedan (gloss 0.95, shine 0.69, matCol 0, envEff 1.0):
- `glossBand = 0.02 + 0.12*g²` (was 0.04+0.34*g² in polish; `VehiclePBR_Modern.hlsl:741`).
- `kr = saturate(clearcoatFresnel*shineK + glossBand)` ≈ 0.06-0.10 (F0 0.06, face/mid) + 0.11-0.13 → ~0.17-0.23, then `kr = min(kr, 0.45)` (`:756`).
- `envCol = envSrc * reflTint * (1 + 0.20*glint*lB2)` with `reflTint = lerp(white, matCol, 0.50)` (`:677`) → for black paint ~0.5 gray, halving reflection.
- `envCol *= max(Luma(ambientColor), Luma(skyFill))` (`:708-709`) — ambient at dawn ~ (0.38-0.42) → ~0.4; `*= PBR_ReflLobeWeight(1-gloss)` (`:710`); `EnvComposite(..., kr, envCap=0.45)` (`:761-762`, cap was 0.85 in polish, 1.6 before).
- Net ~0.02-0.04 linear env coverage on a black body → faint gray sheen only; no recognizable sky/palm/cloud detail. The glass-fix report tamed these values to remove neon mirror-ball/streaks; current screenshots show the over-correction side: paint is now close to matte.

Yellow foreground car: log at 02:15:01.869 `[VehiclePBR] MESH glossiness=0.25 specular=0.04 carcolsShine=0.25 ... tex=07EFDAF8 matCol=(1,1,1) flags=0x37` (low-gloss/matte row or interior first-mesh receipt; not conclusive which mesh), and pixel sample is uniform (68,44,4)-(76,52,18) across fender/door → no visible env gradient. Flag as "flat paint" even if the color is a low-shine paint row.

## Screenshot-by-screenshot

All 1920x1080, 2026-12-26:

| Time | File | Content | Reflection read |
|---|---|---|---|
| 02:14:29 | gta_sa_2y4hvlFEY1.png | Airport cutscene, baggage case on conveyor (interior, cube=0) | No vehicle; not a reflection sample. White/gray interior normal; no magenta. |
| 02:14:31 | gta_sa_euySc6QqoD.png | Cutscene, "Baggage" sign, case | No vehicle. |
| 02:14:36 | gta_sa_wOmMAicAXJ.png | Cutscene, CJ + case, arrivals board | No vehicle. |
| 02:14:37 | gta_sa_4CWo2SUbcM.png | Cutscene, CJ + case, plane model | No vehicle. |
| 02:14:38 | gta_sa_7Q4IsWlTlb.png | Cutscene, CJ + case | No vehicle. |
| 02:14:38 | gta_sa_tRZ3k0Nwpk.png | Cutscene fade-out (dark) | No vehicle. |
| 02:15:02 | gta_sa_Pu6Y2Nks7k.jpg | Gameplay 06:48: CJ at yellow car left foreground; yellow car, black sedan + 2 cars ahead | Yellow car paint flat dark ochre, no reflection; windshield milky gray see-through (neutral, no magenta); black sedan distance: red-orange tail strips flat, body dark with gray side. |
| 02:15:05 | gta_sa_ZApcLrbcws.jpg | 06:51: CJ running; black sedan right-of-center; taxi far left | Black sedan side panel mid-gray sky sheen (~(60,55,49)), trunk/roof highlights soft; tail strips flat red-orange + amber corner, no halo. Rear window shows interior/faint purple blob (ped/interior through glass), glass neutral, not mirrored. |
| 02:15:07 | gta_sa_p6ClmXLbih.jpg | 06:53: same framing | Same as 06:51; black paint gray side sheen present but no scene/palm detail; tail lights flat. |
| 02:15:31 | gta_sa_VpFVQ1fXpq.jpg | 07:17: chase view behind black sedan (plate RS21 1FN), close | Paint near-black: trunk (9,5,6), door (3,3,3), roof (36,32,29) — only faint gray sheen edges, no palm/cloud/cube reflection. Rear window transparent dark neutral, interior/passenger visible, no magenta/mirror/neon. Tail strips (107-121, 3-5, 1-5), amber corner (150,43,35), above strip (3,3,3) → flat, no glow. |

Old ref `gta_sa_xCjDBiQF9g.jpg` (2026-06-30): silver-green car top-down, palm tree + cloud sky reflections clearly visible in hood/roof paint, roof/hood high contrast reflection band. Current: none of the body panels show a recognizable reflection of palm/cloud/scene; closest is a soft gray sky gradient on the black sedan side/roof at 06:51. No neon magenta stripes or purple windows anywhere in the current set (glass fix holds).

## Answer to the specific questions

- **Windows tint/transparency/reflections:** dark neutral, semi-transparent (interior/ped visible), no magenta, no mirror, no neon/edge artifacts. Reflection contribution visually negligible at current `reflW`/alpha (0.40-0.63 material opacity).
- **Body paint reflections:** sky/cube visible? Only a weak gray sky gradient on the black sedan (angle-dependent); **cube not sampled by paint at all** (c46.z=0); no palm/cloud/scene detail; yellow foreground car flat; no neon. Too weak/flat vs old ref.
- **cube=0 impact:** none in the vehicle shots; cube=0 exists only in interior cutscene receipts where no cars are on screen. The actual gap is c46.z=0 in the opaque PBR upload, so all BP cube work is invisible on body paint; only glass consumes the cube (and glass reflection weight is too low to judge cube orientation/quality from these frames).
- **Glass reflection artifacts:** none visible (magenta/neon/streaks gone). Glass looks under-reflective, not over-reflective.
- **Tail lights:** dark saturated red-orange flat strips with amber outer corner; no bloom/glow halo, no specular glint; reads flat vs "tail-light glow" target.
- **Main blocker:** not `cube=0`; it is (a) `layerCfg.z` hardcoded 0 for body paint (`vehiclePipe.cpp:3868`), (b) over-tamed 2D fallback reflection math (`glossBand`, `reflTint` 0.5, `ambScale`, `envCap` 0.45) making paint read matte, (c) glass `reflW`/alpha low enough to hide cube/2D reflection, (d) no tail-lens glow/bloom.

## Gaps / suggested next captures (no code changed here)

- Night/dusk dark-scene shots (for rich paint hue + tail-light glow) — none in this run.
- Low grazing-angle shot of window glass (to see whether cube sample on glass shows mirrored scene, and to test cube face orientation/mirroring) and a bright midday shot.
- A shot with a car parked near palms/light poles at high gloss to compare hood/roof scene reflection against `gta_sa_xCjDBiQF9g.jpg`.
- If fixing: set opaque `layerCfg.z` from `envCube != NULL` (same as glass at `:3097`), but upload it outside the `opaqueConstsDone` one-shot (or key it on cube availability change) since envCube is NULL during capture/indoor; add `c46z=` to the `[VehRefl]` receipt so the log cannot be misread again; then retune paint/glass reflection strength and add lens glow.

---
Fix type: audit | Duration: 2026-12-26 02:30:46 UTC | Files: docs/reports/reflections-02h14-check.md
