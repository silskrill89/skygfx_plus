# Intro Materials & Textures Analysis (screenshot lane)

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\` newest batch
(2026-12-20 19:24:05–19:27:29, 33 `gta_sa_*` PNGs, 1920x1080, HUD clock 06:48–07:01,
HUD debug overlay active). Every image in the batch was read directly; ambiguous
regions were cropped 2–3× and re-inspected. Lane focus: materials and textures only
(wrong/missing textures, black untextured geometry, UV stretching, mint/yellow tint,
streaked trees, garbled text/decals, texture bleeding). Geometry/occlusion is covered
in `docs/artifacts/intro-geometry-analysis.md`, lighting in
`docs/artifacts/intro-lighting-analysis.md`.

Runtime config at capture time (`E:\games\gtasa_skygfx_plus\skygfx.ini`):
`pipeline = PBR`, `buildingPipe = PBR`, `vehiclePipe = Modern`,
`colorFilter = Modern`, `pipelineOverride = -1`, `diagLevel = 1`,
`debugOverlay = 1`, `cloud*Fix = 1`, `coronaBlendShield = 1`, `coronaZtest = 1`.

Runtime log around the batch (`skygfx_dbg.log`, 19:24–19:27): no `WARN`/`ERROR`
lines. Relevant INFO counters: `[BldDedup] … tex_skips=50…64` per frame (texture-bind
dedupe is skipping binds continuously), `[PBRConst] BldPBR … blocks_reused≈1190`,
`[VehiclePBR] … normalBuf=00000000 … iblTex=0CD1AA90 … envIntensity eff=1.000`,
`[ShadowState] … drift=0x400/0x200` (driver z/stencil state drift), `[CoronaShield]
additive drift (forced)`.

Severity is 1–10 (10 = worst). "Black wedge" = flat, pure-black, straight-edged
polygon where a building/overpass/awning should render. Counts are the number of
batch images showing the symptom; each symptom is grouped once.

## Material symptom classes

| Class | Meaning |
|---|---|
| MT-A | Black / untextured world material (no diffuse detail, no shading gradient) |
| MT-B | Sprite quads drawn opaque with the wrong texture (coronas, window lights, particles) |
| MT-C | Vehicle material split: painted panels correct, hood/roof/glass black |
| MT-D | Vegetation texture streaked / smeared (no leaf detail) |
| MT-E | Environment crushed to near-black (material contribution invisible; may be lighting lane) |
| MT-F | Garbled glass / windshield texture |
| MT-G | Garbled or truncated text / decal |
| MT-H | UV stretch on large surfaces (low-res texel over big area) |
| MT-I | Flat untextured polygon (solid colour, no texture at all) |
| MT-J | Wheel / hub texture corruption |
| MT-K | Global tint (sepia / olive / mint cast on everything) |

## Ranked table (frequency × severity)

| # | Sev | Class | Files (count) | Object | Symptom | Suspect code path |
|---|-----|-------|--------------|--------|---------|-------------------|
| 1 | 10 | MT-A | 12: `5PWzZT1cfo`, `41UxR6bPwn`, `qvtvBS82Vz`, `d9pJB7ltsX`, `P1wIrtWbxS`, `UeEAjaV1bg`, `YpLpGmfsQ0`, `BJI7cNgNy1`, `urgshCWK76`, `mCrYQfjH1E`, `jv71nty87b`, `HYtWk3wZ2m` | Building blocks, overpasses, awnings, tunnel mouths | Large pure-black polygons with clean straight edges; no texture, no lighting falloff (crop of `5PWzZT1cfo`: uniform #0a0a0a, only distant sign pixels visible through/in front). Occurs daytime, dusk and night, repeatable at the same corners (`urgshCWK76` ≡ `BJI7cNgNy1`) | `buildingPipe.cpp` PBR callback (`buildingPipe_selectPS` / `buildingPipe_uploadSurfProps`): material renders ambient-only or with a null/stale texture. Primary suspect: `[BldDedup] tex_skips` bind-dedupe in `pipelinecommon.cpp`/`buildingPipe.cpp` skipping a texture bind whose cached state was invalidated by a non-PBR draw (shadow/vehicle/sprite). Secondary: texdb lookup miss returning no raster → black stage |
| 2 | 7 | MT-B | 10: `41UxR6bPwn`, `5TwDYTpc2j`, `0ID0I4ITfl`, `qvtvBS82Vz`, `BJI7cNgNy1`, `HYtWk3wZ2m`, `B1RWFm8dIR`, `ZcRJDZYu44`, `OnR6R3j3dI`, `xOOFQYe56r` | Window lights, street-lamp coronas, particles, dust | Light sprites render as opaque brown/tan squares (crops 09/10/12: squares exactly at lamp/window positions, no glow, no falloff; rows of them across the skyline). In `HYtWk3wZ2m` a band of dark-brown cubes runs across the car body and road | Corona/sprite draw: texture stage bound to a wrong texture (or alpha-test + blend left in wrong state). ini has `coronaBlendShield=1`, `coronaZtest=1`; log shows `[CoronaShield] additive drift (forced)`. Check sprite texture binding and the stage-0/1 sampler restore after PBR passes (texture stage state leak) |
| 3 | 7 | MT-C | 7: `7JlJLKHThS`, `5GcgiqryX4`, `YpLpGmfsQ0`, `mCrYQfjH1E`, `jv71nty87b`, `BJI7cNgNy1`, `ZcRJDZYu44` | Cars (police, sedan, sports car) | Body paint shows mint/tan two-tone but the hood, roof and glass are pure black (crop 13: black hood + black windshield with only the small “V” emblem lit). `[VehiclePBR]` logs `normalBuf=00000000`, `envIntensity eff=1.000`, glossiness 0.15–0.37, specular 0.04–0.11 | `vehiclePipe.cpp` Modern/PBR vehicle callback: env/IBL term returning 0 on flat-up faces (env cubemap sample or `iblTex` stage 3), or paint material with missing texture → black. Also suspicious: the glass uses the same black material as the hood |
| 4 | 6 | MT-E | 9: `OnR6R3j3dI`, `zYUWfgpIXr`, `0ID0I4ITfl`, `5TwDYTpc2j`, `ZcRJDZYu44`, `xOOFQYe56r`, `jv71nty87b`, `mCrYQfjH1E`, `B1RWFm8dIR` | Whole world at dusk/dawn | Frames nearly black; only lamp blobs and tiny specks survive; buildings that are clearly lit in adjacent frames are invisible. HUD clock 06:48–07:01 (dawn) yet streetlights on and scene at night levels | Material side: everything reaching the PBR path with ambient≈0. Could be lighting/timecyc (`ambientClampEnable`, `ambientNightClamp`) or the black-material bug (#1) covering most of the frame. Cross-check `intro-lighting-analysis.md` |
| 5 | 5 | MT-D | 5: `dt8kLCTZi7`, `7Y8h0v3CSz`, `6p7uQLXiE2`, `UeEAjaV1bg`, `5GcgiqryX4` | Palm/foliage canopies | Foliage reads as a brown-olive smear with diagonal streaks and holes (crop 11); no leaf detail at close range. Palms further away look like flat olive cut-outs | Vegetation/foliage rendering: wrong mip level or broken mip chain, or texdb raster with wrong format/pitch (UV stretch). Check texture filtering/mip bias and the foliage texture stage |
| 6 | 5 | MT-F | 3: `KrbJVcdIFG`, `44kJZx4a69`, `HYtWk3wZ2m` | Windshields / car glass | Windshield covered by a huge cream/white decal-like pattern with orange trim (crop 04) that looks like an unrelated texture (palm/building poster), and white text-like smears on the PD car glass (crop 08) | `vehiclePipe.cpp` glass material: wrong texture bound to the glass stage (env map s1 receiving a 2D texture), or env-map UV generation garbage. Compare `[VehiclePBR] tex=` pointers across meshes |
| 7 | 4 | MT-G | 4: `Z0bBO6IVaA`, `Gwqch56BPl`, `xOOFQYe56r`, `mCrYQfjH1E` | “POLICE”/“PD” decals, rooftop text, shop sign | “POLICE” on the hood is blocky/partly illegible; rooftop text stretched across a tilted plane (crop 06); shop sign truncated to “AUR” | Vehicle/building texture: low-res source raster or wrong mip; UV stretch. `Z0bBO6IVaA`/`Gwqch56BPl` door “PD” is legible → the door decal is fine, hood decal is not |
| 8 | 4 | MT-I | 2: `qvtvBS82Vz`, `B1RWFm8dIR` | Wall corner; night street | Flat royal-blue triangle floating over a wall (crop 02, solid colour, no texture, no shading); flat white/cream polygon plane at night (crop 07) | Untextured polygons with default material colour: check for atoms drawn without a texture bound (null raster → white/vertex colour) in the building/sprite path |
| 9 | 3 | MT-H | 3: `xOOFQYe56r`, `KtlpPmkCd3`, `ZcRJDZYu44` | Roof plane, car hood, road foreground | Texture stretched so far that texels are many pixels wide (roof text unreadable, car hood a flat smear, road grain elongated) | UV or texdb: wrong texture assigned to a bigger surface, or texcoords not scaled per surface |
| 10 | 2 | MT-J | 2: `YpLpGmfsQ0`, `7JlJLKHThS` | Rear wheel / hub | White-grey jagged blob inside the tyre (crop 05) where the hub should be; tyre reads black | Wheel material texture stage: hub texture bleeding / wrong UV; low priority |
| 11 | 2 | MT-K | all 33 | Every surface | Global sepia/olive cast; mint-cyan and tan dominate car paint; sky teal; walls salmon/yellow uniformly | `postfx.cpp` Modern colour filter + timecyc, not a texture defect. Note only, since it masks true material colour when comparing screenshots |

## Per-file merged view

| File (time) | Classes | One-line material verdict |
|---|---|---|
| gta_sa_DSMC8ScNW3 (19:24:05) | – | Correct (airport interior) |
| gta_sa_HYtWk3wZ2m (19:24:28) | MT-A, MT-B, MT-F | Car OK-ish, brown cube band across it, black wedges both sides |
| gta_sa_Gwqch56BPl (19:24:29) | MT-G | PD door OK, “POLICE” hood garbled |
| gta_sa_Z0bBO6IVaA (19:24:34) | MT-G | PD door OK, hood text blocky |
| gta_sa_KrbJVcdIFG (19:24:37) | MT-F | Windshield = cream/orange garbled decal |
| gta_sa_KtlpPmkCd3 (19:24:42) | MT-H | Car hood smeared flat; ground OK |
| gta_sa_FEKNTWIIDG (19:24:45) | – | Correct |
| gta_sa_dt8kLCTZi7 (19:24:47) | MT-D | Characters/car correct; tree streaked |
| gta_sa_6p7uQLXiE2 (19:24:53) | MT-D | Palm olive/smeared; shop facade OK |
| gta_sa_7Y8h0v3CSz (19:24:56) | MT-D | Arrest pose correct; tree streaked |
| gta_sa_9FPu8hsauJ (19:25:18) | – | Correct (Tenpenny face, uniform, badge) |
| gta_sa_yrU0bwutGE (19:25:26) | MT-G | “LS” door OK, front decal mirrored/garbled |
| gta_sa_44kJZx4a69 (19:25:30) | MT-F | “PD” legible; white text smear on glass |
| gta_sa_B1RWFm8dIR (19:25:49) | MT-B, MT-E, MT-I | White polygon plane, brown blobs, mostly black |
| gta_sa_jv71nty87b (19:25:53) | MT-A, MT-B, MT-C | Black masses; car trunk black |
| gta_sa_zYUWfgpIXr (19:25:56) | MT-B, MT-E | Almost totally black |
| gta_sa_mCrYQfjH1E (19:25:58) | MT-A, MT-B, MT-C, MT-G | Right half black; car hood blotches; sign truncated |
| gta_sa_urgshCWK76 (19:26:02) | MT-A | Black masses over buildings; road/palm/lamp correct |
| gta_sa_BJI7cNgNy1 (19:26:05) | MT-A, MT-B, MT-C | Two giant black wedges; car hood black |
| gta_sa_xOOFQYe56r (19:26:08) | MT-B, MT-E, MT-G, MT-H | Rooftop text stretched; near-black |
| gta_sa_ZcRJDZYu44 (19:26:20) | MT-B, MT-C, MT-E, MT-H | Near-black; car fragment; road grain stretched |
| gta_sa_5TwDYTpc2j (19:26:23) | MT-B, MT-E | Skyline = rows of brown squares |
| gta_sa_0ID0I4ITfl (19:26:24) | MT-B, MT-E | Same, darker |
| gta_sa_YpLpGmfsQ0 (19:26:28) | MT-A, MT-C, MT-J | Black building masses; black glass; wheel hub garble |
| gta_sa_OnR6R3j3dI (19:26:31) | MT-B, MT-E | Near-total black |
| gta_sa_41UxR6bPwn (19:26:35) | MT-A, MT-B | Black plane over sky; square cluster at lights |
| gta_sa_5GcgiqryX4 (19:26:46) | MT-C, MT-D | Night; car glass black; tree brown |
| gta_sa_7JlJLKHThS (19:26:50) | MT-C, MT-J | Houses fine; car hood/roof/glass black; wheel speckle |
| gta_sa_UeEAjaV1bg (19:26:54) | MT-A, MT-D | Black wedge upper-left; canopy brown smears |
| gta_sa_P1wIrtWbxS (19:27:00) | MT-A | Black overhead slab; walls correct |
| gta_sa_d9pJB7ltsX (19:27:09) | MT-A | Black tunnel/overpass; stone wall correct |
| gta_sa_qvtvBS82Vz (19:27:15) | MT-A, MT-B, MT-I | Blue triangle, black band, wall squares |
| gta_sa_5PWzZT1cfo (19:27:29) | MT-A | Huge black wall behind rails/peds |

## Looks correct (materials-wise)

- `gta_sa_DSMC8ScNW3` — airport interior: “JUANK AIR” sign text crisp, pedestrian skin/clothing, wall, railing, stairs all correct.
- `gta_sa_9FPu8hsauJ` — Tenpenny face, cop shirt, badge, car frame; no material defect.
- `gta_sa_7Y8h0v3CSz` / `gta_sa_dt8kLCTZi7` / `gta_sa_FEKNTWIIDG` — character skins, uniforms, badges, PD car body and door decals correct (trees excepted).
- `gta_sa_d9pJB7ltsX` / `gta_sa_P1wIrtWbxS` / `gta_sa_qvtvBS82Vz` — brick/stone wall textures and their tiling are correct.
- `gta_sa_5PWzZT1cfo` — rail gravel, rails, sleepers, pedestrian skins, HUD/map correct.
- `gta_sa_urgshCWK76` / `gta_sa_BJI7cNgNy1` / `gta_sa_41UxR6bPwn` — road surface, lane markings, palm billboard (mid-distance), lamp post, traffic-light lens, sky gradient correct.
- `gta_sa_7JlJLKHThS` — house walls, roof shingles, picket/chain fence, sidewalk, kerb correct.
- `gta_sa_Gwqch56BPl` / `gta_sa_Z0bBO6IVaA` / `gta_sa_44kJZx4a69` — “PD” door decal correct.
- HUD/map/clock/fonts in all 33 frames render correctly → UI/material path is not implicated; the defects are in world/vehicle material binding.

## Notes and limits

- Attribution here is inference from the code paths named in `AGENTS.md`, the ini
  options active at capture, and the INFO counters in `skygfx_dbg.log`; the
  screenshots alone cannot identify which texture handle was bound per draw. No
  `WARN`/`ERROR` was logged, so failures are silent (wrong state, not an error).
- The strongest material-specific leads, in order: (1) texture-bind dedupe
  (`tex_skips`) leaving a stale/null texture on building draws → MT-A; (2) sprite
  texture/blend state after PBR passes → MT-B; (3) vehicle glass/env stage →
  MT-C/MT-F.
- MT-E overlaps the lighting lane and MT-A; it is listed to avoid double-counting
  darkness as a texture bug.
- The `[ShadowState] drift=0x400/0x200` entries show driver z/stencil state
  diverging from the wrapper's shadow state every frame; that is a state-leak
  signal consistent with MT-B (wrong texture/blend on sprite draws) and worth
  checking in the same pass.
