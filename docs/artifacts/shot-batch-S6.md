# Shot Batch S6 - single-capture dissection

Lane: S6. Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`.
Selection rule: `gta_sa_*` sorted newest-first by mtime, 6th entry.

Newest-first head (mtime):

| # | file |
|---|------|
| 1 | gta_sa_TFBi0pHUMw.png |
| 2 | gta_sa_PTYanBlZra.png |
| 3 | gta_sa_uVIKpvmjmV.jpg |
| 4 | gta_sa_bxyZ7Dvgyu.png |
| 5 | gta_sa_ut8HK1w39h.png |
| **6** | **gta_sa_4OsSDe943r.png** |

## Image

- **File:** `gta_sa_4OsSDe943r.png` (995,278 B, PNG)
- **File mtime:** 2026-12-20 21:40:40 (HUD overlay reads `B 12-20 21:48 | T 21:48:40.241 | 86 FPS | F 0 | C 0.0000`)
- **Scene:** dusk street/industrial corner. Sun low near centre-right, palms, police cruiser centre, a large black vehicle-scale mass left, a beige/tan vehicle in the right foreground.
- **Not already catalogued:** no hit for `4OsSDe943r` in `docs/artifacts/`.

## Defects

Severity 1-5 (5 = frame-destroying). Pixels are in the 1920x1080 frame. Chain entries are the
likely code path, not a bisected cause.

| # | Defect | Location | Sev | Likely code chain | Minimal fix | Known class? |
|---|--------|----------|-----|-------------------|-------------|--------------|
| D1 | **Black vehicle mass** - large silhouette with a straight slanted top edge, red beacon dot, pale "LS" lettering; zero lighting/texture response | left third, x~140-660, y~600-1080 | 5 | Vehicle PBR callback `src/render/vehiclePipe.cpp` (CAR_MODERN) -> `VehiclePBR_Modern.hlsl`, c22/c23 via `pipeUploadPBR()`; suspects: env/IBL term = 0 or stale texture bind ([BldDedup] bind-dedupe in `src/render/pipelinecommon.cpp` / `buildingPipe.cpp`) | Log texdef name + raster + `envIntensity` per [VehiclePBR] draw; force a texture re-bind whenever the dedupe cache was touched by a non-PBR draw | **Yes** - MT-C (`intro-materials-analysis.md:50`), "black car bodies" recurring x12 (`screenshot-catalog-diff.md:99,107`) |
| D2 | **Black building/awning wall** behind D1 and the left shop shadow face - pure black polygons, clean straight edges, no falloff | x~180-660, y~560-660; x~0-60, y~560-800 | 4 | Building PBR `src/render/buildingPipe.cpp` (`buildingPipe_selectPS` / `uploadSurfProps`), ambient clamp `src/render/pipelinecommon.cpp:84-131` | Same bind-dedupe guard as D1; raise ambient floor on dusk timecycle | **Yes** - MT-A (`intro-materials-analysis.md:48`), class A in `intro-geometry-analysis.md` |
| D3 | **Lamp glow blobs painted over vehicles** - four soft orange blobs sitting on vehicle bodies with no fixture and no occlusion (2 on the black mass at ~(300,945),(420,1035); 2 on the beige body at ~(1225,945),(1655,1000)) | lower half, over both foreground vehicles | 3 | `src/render/coronaShield.cpp:146-211` (per-draw shield), `:183` forces ZWRITE only and never ZTEST; `spriteFlushShield.cpp`; CPointLights window `:405-422` | Force `ZTEST=ENABLE`, `ZFUNC=LESS`, premultiplied `ONE/INVSRCALPHA` for sprite quads inside the corona window | **Yes** - B2 corona class (`lamp-forwardplus-findings.md:102-109`, `light-defects.md`) |
| D4 | **Untextured / flat-grey peds** - a grey humanoid behind the cruiser (x~975-1040, y~755-820) and two pale blobs as occupants in the windshield (x~630-730, y~775-805) | centre | 3 | Ped contract `src/render/transparency.cpp`, `src/render/texalpha.cpp/.h` (TAC classification), `pedAmbientFloor` | Check `[Ped] ped_amb_cmp pre/post`; confirm texalpha first-sight class is not UNKNOWN for the ped rasters | **Yes** - AMB-PED (ped transparency / ambient class, memory-bank activeContext) |
| D5 | **Flat grey untextured wedge** (roof/bed-cap scale, smooth highlight, no texture detail) | top-right, x~1250-1920, y~240-560 | 3 | Vehicle material path (`pipeUploadMatCol`, texdb lookup miss) or a building LOD behind; `src/render/texdefs.cpp` miss path | Log texdef + raster for the draw; if a texdb miss, fall back to a neutral textured material instead of flat grey | **Partial** - MT-C / TEX class |
| D6 | **Glass with no reflection** - the beige vehicle's window openings are fully transparent (planter and palm show through) with no sky/env tint at a sun-facing angle | right foreground, x~1530-1720, y~460-620 | 2 | Vehicle glass alpha fallback (`vehiclePipe.cpp`, `VehiclePBR_Modern.hlsl`, SURFACE_CAR_GLASS path), `src/render/envmap.cpp` | Give glass an env-cubemap term even when `normalBuf=0` (use geometric normal) | **Partial** - vehicle glass class (memory-bank: glass alpha fallback) |
| D7 | **No cast/contact shadows** for either vehicle or the palms at this backlit sun angle (ground is uniformly dark, no contact darkening) | whole ground plane | 2 (low confidence) | Shadow contract (`shadow_install`, stencil contract), `src/render/postfx.cpp` | Verify `[shadow_install] OK zeroarg=1` x3 in the log; check sun elevation vs shadow cull | **Yes** - SHADOW class (`shadow-brightness-defects.md`) |
| D8 | **Sky tone step / banding** - a faint horizontal tone edge around the cloud/sky transition plus mild gradient banding | x full width, y~380-420 | 1 | Cloud/colour filter `src/render/postfx.cpp`, CloudsPS | Add dither in the colour-filter stage | **Partial** - cloud/tone class |

Also seen (not defects): sun disc soft and plausible; cruiser body "POLICE" decal and lightbar geometry render correctly; palms are lit and textured.

## Top 3 fixes

1. **Vehicle texture-bind / env term (D1, D5).** One shared guard in the PBR draw path: never trust a
   cached texture bind after a non-PBR draw (shadow/vehicle/sprite), and log `envIntensity` +
   texdef per draw. Highest severity in the frame (5).
2. **Corona depth/premultiply (D3).** Force ZTEST on and premultiplied blend for sprite quads in the
   corona window. The glows currently sit on top of solid vehicle bodies - a cheap, contained change.
3. **Dusk ambient floor + building dedupe (D2).** Raise the ambient floor at dusk and apply the same
   bind-dedupe guard to building draws. Same root as #1 but a different pipeline.

## Known-class match summary

- D1, D2, D3, D4, D7 map directly to existing classes (MT-C, MT-A, B2 corona, AMB-PED, SHADOW).
- D5, D6, D8 are partial matches (TEX / glass / cloud-tone).
- Nothing in this capture is a new class.

## Limitations

- Read-only lane: no cropping or upscaling was possible, so sub-region analysis is at full-frame
  resolution. D6 and D7 carry lower confidence than the rest.
- The HUD shows capture wall-clock (21:48), not in-game time; the in-game state is dusk.
