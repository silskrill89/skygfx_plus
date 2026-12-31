# 30-min batch, lane B8 - `gta_sa_bo59G882o6.png`

Lane: screenshot dissection (visual defects). Source:
`C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_bo59G882o6.png`.
Cross-reference: `intro-geometry-analysis.md`, `intro-materials-analysis.md`,
`intro-alpha-analysis.md`, `intro-pbr-analysis.md`, `intro-lighting-analysis.md`,
`intro-shadows-analysis.md`, `intro-ui-analysis.md`, `intro-water-analysis.md`
(all from the 2026-12-20 19:24-19:27 intro batch).

## 1. Image facts

| Fact | Value |
|---|---|
| File | `gta_sa_bo59G882o6.png`, 1920x1080 RGBA |
| Capture | `T 00:46:28.016`, 8th newest in the last-30-min batch |
| Build stamp (OSD) | `B 12-21 00:37` - newer than the intro batch build `B 12-20 19:21` |
| OSD | `B 12-21 00:37 | T 00:46:28.016 | 130 FPS | F 0 | C 0x0000` (no ImGui, no feature flags) |
| HUD | Clock `07:46`, weapon = baseball bat, `$00000419`, red health bar, radar present |
| Location | Subtitle `Las Colinas` (Los Santos, street level next to an elevated freeway wall) |
| Scene | Parked blue sedan (driver inside), yellow classic car ("taxi" shape), dark car behind, lamp post, red-brown sidewalk |
| ini at capture | Not verified for this shot. The intro batch (same project) ran `pipeline=PBR, buildingPipe=PBR, vehiclePipe=Modern, colorFilter=Modern, debugOverlay=1` (`intro-materials-analysis.md` line 12-15) |

## 2. Defect table

Severity 1-10 (10 worst). Pixel values are 8-bit RGB sampled from the PNG;
areas are counts over the stated regions.

| # | Sev | Location (full-image px) | Symptom | Measured evidence | Class | Suspect code chain |
|---|---|---|---|---|---|---|
| D1 | 8 | Backdrop behind the overpass wall, roughly y 200-530, x 500-1919 | Giant **flat untextured polygons** (backdrop quads) occluding the hillside. Straight axis-aligned edges, no texture, no shading detail | Three distinct flat fills: grey `(100,107,115)` (x 506-862, y 240-380), bright blue `(96,128,150)` (x 500-1306, y 380-530, 79 255 px), dark blue `(82,110,128)` (x 1315-1919, y 380-530, 48 180 px = 52% of that region). Hard vertical boundary at x~1310, hard horizon step at y~380. Sky reference is `(67,120,163)` - clearly more saturated, so these are not the sky gradient. Hill texture is cut by a straight vertical edge at x~1030 | B / MT-I (flat untextured polygon) | World-space LOD/backdrop atomics through the building PBR path: `src/render/buildingPipe.cpp` `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR` (~2044), `buildingPipe_selectPS` (~1035), `buildingPipe_uploadSurfProps` (~257). Known lead from the intro batch: `[BldDedup] tex_skips` bind dedupe leaving a stale/null raster (`intro-materials-analysis.md` #1) -> flat material colour. Secondary: LOD selection. Alt hypothesis (lower confidence): 2D sky/Im2D layer at wrong depth (`RenderIBLBuffer` Im2D pass, comment at buildingPipe.cpp ~2056) |
| D2 | 7 | Top-right, x 1372-1919, y 190-377 | **Opaque pure-black polygon mass** over the sky, tree canopy renders above it. Diagonal upper edge, stepped lower edge | Fill exactly `(2,2,2)`. 56 073 px below the HUD (y 240-390, x 1300-1920 = 60.3% of that region). Left silhouette: x 1530 at y 240 -> x 1372 at y 330 (diagonal), then a hard step back to x 1586 for y 340-377, right edge pinned at the screen border x 1919 | A / MT-A (black untextured world material) | Building PBR material path as above. `intro-geometry-analysis.md` #1/#2/#3 (class A) and `intro-materials-analysis.md` #1 (MT-A): ambient-only term when `diffuse==0` (comment `buildingPipe.cpp` 248-255), envmap cache `CustomBuildingEnvMapPipeline__SetupEnv` (~315), or ZWRITE/cull snapshot around the IBL pass (~2056) |
| D3 | 7 | Blue car greenhouse + pavement around it, x 985-1343, y 551-833 | **Shard family floating off the vehicle**: solid white triangles, dark-blue slivers, orange needles. Not decals - detached from the mesh | White: 6 solid components, 48-492 px each, bboxes (985,554)-(1009,569), (1107,581)-(1129,606), (1134,581)-(1158,609), (1193,667)-(1214,700), (1225,565)-(1260,591), (1232,551)-(1241,558), colour `(161,171,172)`, zero gradient (flat fill). Blue sliver 66 px at (1334,645)-(1343,658), mean `(36,56,91)`, ~80 px right of the body silhouette (on the sidewalk). Orange needles: 9 components, 21-143 px, 2-6 px wide, up to 32 px long, mean `(102,68,38)`, max `(132,89,57)`, bboxes from (1031,777) under the rear wheel to (1301,782)-(1333,802) on the pavement | B (stray polygon) + C (stretched vertices) | Vehicle render path: dual-pass gate `src/render/vehiclePipe.cpp:1469`, per-mesh vertex alpha `:1261-1271`, glass classification `:2822` (`VehShaders_IsGlassTexture`). Shards with correct material colours scattered around the parent = wrong/stale per-atomic world matrix or a second pass with a bad matrix. Cross-ref `intro-alpha-analysis.md` #2/#13/#27/#28 and `intro-geometry-analysis.md` class B/C |
| D4 | 6 | Blue sedan body + rear glass, x 720-1260, y 520-900 | Paint **near-black** in full daylight; rear glass is a **flat opaque teal pane** with no reflection or tint falloff | Body panels `(9,12,24)`, `(9,10,21)`, `(10,13,24)`; glass `(55,74,73)` flat. No environment/highlight lobe anywhere on the car | MT-C / MT-F | `vehiclePipe.cpp` env/IBL binds (`s1` env, `s3` `g_iblTex`), `CCustomCarEnvMapPipeline__PreRenderUpdate` (:529-574), `pipeUploadPBR()` c22/c23. Same class as `intro-materials-analysis.md` #3 and `intro-pbr-analysis.md` #2 |
| D5 | 4 | Foreground concrete wall, x 20-150, y 280-540 | Concrete texture **smeared vertically** (UV stretch / low texel density), fine detail only along x | Horizontal autocorrelation peak at lag 13 px (r=0.27); vertical autocorrelation 0.77 @ 5 px, 0.48 @ 20, 0.26 @ 50, ~0 by 150 -> detail dies along y. Mean abs gradient `|d/dx|=1.73` vs `|d/dy|=1.13`; row-wise std 6.95 vs column-wise 11.27. Horizontal repeat ~13 px is the only periodic structure | MT-H (UV stretch) | Texcoord scale for the building material, or a low-res raster on a big surface. `intro-materials-analysis.md` #9 (MT-H) |
| D6 | 2 | Under the blue car, x 750-1050, y 780-860 | Car blob shadow is almost solid black with a hard edge | Shadow core `(2,2,2)`, outer `(24,24,26)`, road outside `(70,69,63)` | Shadows lane | `intro-shadows-analysis.md` - listed only for completeness, could be the normal SA blob shadow |

### Checked and correct (not defects)

- HUD: bat icon, `07:46`, `$00000419`, health bar, radar and streets all render correctly (`intro-ui-analysis.md` says HUD is clean across the batch).
- OSD debug line: legible, correct.
- Tree canopies top-right, palm trees on the hill, street lamp, road asphalt, sidewalk, yellow parking line: correct.
- Yellow classic car and the dark car behind: correct silhouette and lighting.
- 130 FPS in the OSD - no perf flag from this frame.

## 3. Top 3 fixes

1. **D1 - flat untextured backdrop quads (sev 8, biggest area).** They cover ~127k px of background and hide the hillside. First check the texture-bind dedupe (`[BldDedup] tex_skips`) leaving a null raster on LOD/backdrop draws, then the LOD selection. Discriminator: force `buildingPipe = PS2` and re-shoot the same spot - if the flat quads disappear it is the PBR building material path, not the world mesh (`intro-geometry-analysis.md` "Suggested discriminators" #1).
2. **D2 - pure-black mass over the sky (sev 7).** Same path as D1; the black fill `(2,2,2)` matches the ambient-collapse class A. Log material name + `surfaceProps.ambient/specular/diffuse` for the atomic; ambient=0 confirms the material path. Check ZWRITE/cull state around the IBL capture.
3. **D3 - vehicle shard family (sev 7).** White glass shards, blue paint slivers and orange needles detached from the car. Dump the world matrix per pass and compare the two dual-pass draws (`vehiclePipe.cpp:1469`); verify that `:1261-1271` does not route glass and paint through the wrong pass. If the shards share the parent matrix, it is broken vertices; if they sit near the world origin, it is bad atomic/instance data (`intro-geometry-analysis.md` discriminator #4).

## 4. Known-class matches

| This shot | Known class | Doc |
|---|---|---|
| D2 black mass | Geometry class **A** (oversized pure-black building mass); Materials **MT-A** | `intro-geometry-analysis.md` #1-#3; `intro-materials-analysis.md` #1 |
| D1 flat quads | Geometry class **B** (stray/untextured polygon); Materials **MT-I** (flat untextured) | `intro-geometry-analysis.md` #21; `intro-materials-analysis.md` #8 |
| D3 white/blue shards | Geometry class **B**; Alpha lane vehicle-glass rows | `intro-geometry-analysis.md` #4/#13; `intro-alpha-analysis.md` #27/#28 |
| D3 orange needles | Geometry class **C** (broken/stretched vertices) | `intro-geometry-analysis.md` #22 |
| D4 car paint/glass | Materials **MT-C/MT-F**; PBR #2/#3 | `intro-materials-analysis.md` #3/#6; `intro-pbr-analysis.md` #2 |
| D5 wall smear | Materials **MT-H** (UV stretch) | `intro-materials-analysis.md` #9 |

The build stamp here (`B 12-21 00:37`) is newer than the intro batch build
(`B 12-20 19:21`), and classes A/B/C + MT-A/MT-C/MT-H/MT-I still appear - so these
defect classes survive the rebuild and are not a one-off.

## 5. Limits

- One still, no depth buffer, no ini or log for this exact capture. The D1 attribution
  (LOD/backdrop atomic vs 2D sky layer) cannot be settled from the image alone; both
  are listed with confidence.
- Shard classes (D3) are measured geometrically (position, colour, flatness), but
  which pass produced them needs a per-draw matrix dump.
- Flicker/temporal behaviour cannot be judged from a still.
