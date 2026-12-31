# Intro PBR Shading Analysis (screenshot lane)

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\` newest batch
(2026-12-20, 19:24:05–19:27:29, 33 × 1920x1080, intro sequence: airport → PD arrest → night drive → alley → East Los Santos).
All 33 read. Companion docs: `intro-lighting-analysis.md` (lighting/exposure), `intro-geometry-analysis.md`, `intro-alpha-analysis.md`.
Lane focus: PBR shading quality only — car paint, building specular, env reflections, chrome, wet roads, IBL tint.

## Reference bar (best-looking PBR surfaces in this batch)

These are the surfaces the rest should be judged against:

1. **Sunlit stone alley walls** — `gta_sa_UeEAjaV1bg`, `gta_sa_P1wIrtWbxS`, `gta_sa_d9pJB7ltsX`:
   warm tan albedo, soft vertical gradient, mortar detail survives, mortar gaps darken correctly,
   no banding. Reads like a correct diffuse+ambient composite (`main_building` lines 898 + `SkyHemisphereTint`).
2. **Road light pools** — `gta_sa_5GcgiqryX4`, `gta_sa_YpLpGmfsQ0`, `gta_sa_urgshCWK76`:
   warm pooled falloff on asphalt is smooth and not clipped; this is the only place the "light × surface"
   math visibly works.
3. **Chrome/roll-cage rim sheen** — `gta_sa_44kJZx4a69` (PD door frame + roll bar):
   pale cyan rim on the tubes is the only metal reading as reflective; nearest thing to a working env term.
4. **Airport interior** — `gta_sa_DSMC8ScNW3`: flat but clean, no black crush, no artifacts (though it has no visible specular at all).

Everything below is ranked by severity × confidence.

## Ranked defect list

| # | File(s) | Surface | Symptom | Suspect code path |
|---|---------|---------|---------|-------------------|
| 1 | `zYUWfgpIXr`, `B1RWFm8dIR`, `mCrYQfjH1E`, `jv71nty87b`, `urgshCWK76`, `BJI7cNgNy1`, `xOOFQYe56r`, `ZcRJDZYu44`, `5TwDYTpc2j`, `0ID0I4ITfl`, `OnR6R3j3dI` | Building masses, fences, props at night | Surfaces render **pitch black** while lamp glows still bloom. Fence (`B1RWFm8dIR`) is uniformly flat white with no falloff from the nearby lamp. Buildings stay black even directly under a streetlight (`BJI7cNgNy1`, `xOOFQYe56r`). | `main_building` composite `color = baseColor * ibl` (VehiclePBR_Modern.hlsl:898). `ibl` is multiplicative by design (:79-94) and **can never lift blacks**; `IN.color` already carries ambient (:818-823), so when night vertex prelight ≈ 0 the result is 0. Check `buildingPipe.cpp` `GetTimecycleAmbientPBR` → c24 and whether prelight is clamped to a floor. |
| 2 | `HYtWk3wZ2m`, `Gwqch56BPl`, `Z0bBO6IVaA`, `KtlpPmkCd3`, `FEKNTWIIDG`, `dt8kLCTZi7`, `7Y8h0v3CSz`, `44kJZx4a69`, `mCrYQfjH1E`, `YpLpGmfsQ0`, `7JlJLKHThS` | Car paint (LSPD cruiser, taxi, sedan) | Paint is **flat, opaque, plasticky**; no env reflection, no clearcoat lobe, no highlight roll-off. Doors/roofs read as unlit matte plastic. Black roof panels (`7JlJLKHThS`) look like missing diffuse, not paint. Plane wing (`HYtWk3wZ2m`) is a pure-black metal wedge. | Vehicle env path: `s1` env texture / `g_iblTex` (s3) likely unbound during cutscene; `CCustomCarEnvMapPipeline__PreRenderUpdate` (vehiclePipe.cpp:529-574) derives env frames from the camera and is skipped/stale in cutscene cameras. Also `main()` env block and `pipeUploadPBR()` c22/c23 values (glossiness too low → no lobe). |
| 3 | `HYtWk3wZ2m` (LSPD cruiser body, lower panels) | Car paint texture/mask | **Blocky rectangular artifacts** (tan/cyan squares, hard-edged patches) and pastel banding across doors and bumper; looks like a low-res mask blown up. | `vehiclePipe.cpp` env/mask binds (`RwD3D9SetTexture(envData->texture, 1)`, spec → 2) and texture stage state (`D3DTSS_TEXCOORDINDEX 1`, :1006); or `paintNoise` (c23) sampled with a wrong UV scale in `main()`. |
| 4 | `yrU0bwutGE` (right wall), `d9pJB7ltsX` (right wall), `qvtvBS82Vz` (blue cone) | Building walls | **Cone-shaped blown-out wedge**: white and fully clipped at the tip, soft falloff to nothing; the same shape appears **blue/violet** at night (`qvtvBS82Vz`) floating over the black facade. No texture detail survives inside the cone. | Either an additive light-cone mesh shaded through the PBR building path, or `specTotal` from a clustered light (VehiclePBR_Modern.hlsl:862-890) / the env-reflection block (c47, :902+) with near-zero roughness. Reproduce by toggling `bldEnvReflect` and the cluster light pass. |
| 5 | `KrbJVcdIFG` (windshield) | Glass | Env reflection is **present but wrong**: huge milky white band, stretched and smeared, no horizon shape, reads like a blurred white sheet rather than sky. | `CCustomCarEnvMapPipeline__Env1Xform/Env2Xform` (:578-688) UV matrix built from the cutscene camera; low-res env texture; glass material env weight. |
| 6 | `FEKNTWIIDG`, `dt8kLCTZi7` (police hood/fender) | Car paint | **Yellow-green sheen** across the hood instead of a sun glint; broad, colored, non-directional. Contaminated IBL tint. | `SkyHemisphereTint` hue ratio (:85-94) applied to a car, or the IBL cubemap (s3) being sampled with a green-yellow sky face; also `specularTint` c23. |
| 7 | `YpLpGmfsQ0`, `7JlJLKHThS`, `UeEAjaV1bg`, `P1wIrtWbxS`, `5PWzZT1cfo` | Awnings, building faces, car shadows | **Hard pure-black wedges** in daylight/dusk, adjacent to well-lit walls. No ambient fill, no bounce, edge is razor sharp. | Same ambient-collapse as #1 plus SSAO (`postfx.cpp`) over-darkening; shadow term has no ambient floor. |
| 8 | `DSMC8ScNW3`, `6p7uQLXiE2`, `9FPu8hsauJ`, `UeEAjaV1bg` | Full frame (day) | **Washed-out / hazy**: low saturation, milky contrast, grey-green cast; skin and jeans look desaturated; no sun direction. | `postfx.cpp` colour filter `COLORFILTER_MODERN` + tonemap + fog; sky-hemisphere tint multiplicative on already-flat albedo. |
| 9 | `DSMC8ScNW3` (airport walls/railings) | Interior building surfaces | Clean but **completely flat**: no specular, no shadow, no env; railings are grey tubes with no highlight. | Interior materials likely get low glossiness in `pbrParams` (c22) and no env map; `building_materials.h` defaults. |
| 10 | `6p7uQLXiE2`, `Gwqch56BPl`, `KtlpPmkCd3`, `5GcgiqryX4` (roads) | Asphalt | **Wet-road look absent**: no lamp specular streak on the road under streetlights, no sheen at all; only diffuse pools. Dry-weather path expected, but even dry asphalt should give a broad lamp highlight. | `main_building` wet path (:777-792) only engages when `CWeather__WetRoads > 0.01`; roughness of road material too high / `pbrParams.x` low, so `D_GGX` lobe vanishes. |

## Notes per screenshot (chronological, batch order)

| # | File | PBR note |
|---|------|----------|
| 1 | `DSMC8ScNW3` | Airport interior; flat clean grey, no specular/env. Reference for "clean but not PBR". |
| 2 | `HYtWk3wZ2m` | Worst car paint in the batch: blocky mask artifacts + pastel banding + black wing. |
| 3 | `Gwqch56BPl` | Cruiser paint flat dark; white car plasticky; no env. |
| 4 | `Z0bBO6IVaA` | Car door/frame flat; cyan window frame edges only hint of env. |
| 5 | `KrbJVcdIFG` | Windshield milky stretched reflection (see #5). Roof red flat. |
| 6 | `KtlpPmkCd3` | Top-down orange car: flat paint, no sheen; road matte. |
| 7 | `FEKNTWIIDG` | Yellow-green hood sheen (#6); PD door flat. |
| 8 | `dt8kLCTZi7` | Same hood sheen; trunk flat. |
| 9 | `6p7uQLXiE2` | CJ close-up; car hood dark teal flat; washed-out frame. |
| 10 | `7Y8h0v3CSz` | Cruiser side flat dark; no reflection. |
| 11 | `9FPu8hsauJ` | Tan roof flat; purple sparkle artifact at left edge. |
| 12 | `yrU0bwutGE` | White cone blowout on wall (#4); PD door flat. |
| 13 | `44kJZx4a69` | **Best chrome**: cyan rim on roll cage/frame. Body still flat. |
| 14 | `B1RWFm8dIR` | Fence flat white (#1); black world behind. |
| 15 | `jv71nty87b` | Near-black; taxi paint flat. |
| 16 | `zYUWfgpIXr` | Almost fully black; no PBR readable. |
| 17 | `mCrYQfjH1E` | Taxi flat; road pool OK; building lit warm on one face only. |
| 18 | `urgshCWK76` | Buildings black beside lit road (#1); no lamp specular on road. |
| 19 | `BJI7cNgNy1` | Buildings black under lamp; only bloom visible. |
| 20 | `xOOFQYe56r` | Road nearly black; repeated cone glows; no surface response. |
| 21 | `ZcRJDZYu44` | Black frame; road texture flat; car fragment floating. |
| 22 | `5TwDYTpc2j` | Black frame with light blobs; no PBR surface. |
| 23 | `0ID0I4ITfl` | Skyline: only light blobs; building faces unlit. |
| 24 | `YpLpGmfsQ0` | Sedan flat pale-blue paint, no env; harsh black shadow; road streak is the one nice gradient. |
| 25 | `OnR6R3j3dI` | Near-black; no PBR. |
| 26 | `41UxR6bPwn` | Black masses; road lit uniformly brown (inconsistent with black buildings). |
| 27 | `5GcgiqryX4` | Sidewalk/curb warm lit (good); walls black; car front flat white-cyan. |
| 28 | `7JlJLKHThS` | Sedan black roof blotch; body cyan/beige flat; fences flat. |
| 29 | `UeEAjaV1bg` | **Reference**: sunlit stone wall good; black awning wedge above. |
| 30 | `P1wIrtWbxS` | **Reference**: wall shading good; low contrast overall. |
| 31 | `d9pJB7ltsX` | **Reference**: wall good; white cone blowout (#4). |
| 32 | `qvtvBS82Vz` | Blue cone artifact (#4); brown square decals on wall; black facade. |
| 33 | `5PWzZT1cfo` | Black building face centre-left; tracks diffuse flat; HUD normal. |

## Suggested verification order

1. Night ambient floor (#1): log `IN.color` and `ibl` at night on a black facade; if `IN.color ≈ 0`, clamp prelight ambient rather than changing the multiplicative tint (comment at :818-823 warns against re-adding ambient).
2. Cutscene env availability (#2/#5): dump whether s1/s3 are bound and whether `PreRenderUpdate` ran during cutscene frames.
3. Blocky mask (#3): isolate `paintNoise` (c23) vs `maskTex` (s2) by forcing each to a constant.
4. Cone blowout (#4): toggle `bldEnvReflect` (c47.x) and clustered specular to attribute the wedge.
