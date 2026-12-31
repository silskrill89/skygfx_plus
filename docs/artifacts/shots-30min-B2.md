# Shots 30-min batch — Lane B2 deep breakdown

Source image: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_rqkz5OKvdd.png`
(2nd newest of the last-30-min batch; capture stamp `00:45:56`).

## Image facts

| Field | Value |
|---|---|
| Resolution | 1920 x 1080 (16:9) |
| HUD debug stamp (top-left) | `B 12-21 00:37 \| T 00:45:55.252 \| 144 FPS \| F 0 \| C 0x0000` |
| HUD clock (top-right) | `07:13` (in-game dawn), `$00000419` |
| Feature flags | `F 0`, `C 0x0000` — no features toggled, no ImGui menu open |
| Scene | Daylight street; CJ in a jetpack on the sidewalk/road; two distant peds; beige mid-rise building on the left; blue sky top-right |
| Global mean luminance | 53.2 / 255 |
| Near-black (`max RGB < 24`) pixel fraction | 30.3 % of the whole frame |

Pixel statistics were measured directly on the PNG (PIL/numpy), regions given as `x0,y0,x1,y1`.

## Defect table

| # | Sev | Defect | Location | Measured evidence | Class / known match | Suspect code chain |
|---|-----|--------|----------|-------------------|---------------------|--------------------|
| D1 | 9 | **Giant pure-black triangular mass** filling the right side of the frame | Diagonal left edge from `(1572,100)` → `(1124,500)` → `(1083,700)`; apex near top, widening down | Interior pixels are `(2,2,2)` (essentially `#020202`), no gradient, fully opaque; covers **43 % of frame width** at y≈700 (vs 18 % at y≈100). Column bands: x1600-1760 = 75.8 % black, x1760-1920 = 89.2 % black. Sky, trees and a lit building render correctly to its left. | Geometry **class A** (oversized pure-black building mass), edges of **class E**. `intro-geometry-analysis.md` #1/#2. | Building PBR callback: `src/render/buildingPipe.cpp` `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR` (~2044) → `buildingPipe_uploadSurfProps` (257) ambient-only term, or `buildingPipe_selectPS` (1035); also check `[BldDedup] tex_skips` bind-dedupe leaving a null/stale texture. |
| D2 | 7 | **Player and ped models render untextured** (uniform grey "clay", shading only, no skin/cloth diffuse) | CJ head/arms/body and the two distant pedestrians | CJ head `(125,118,113)` sat 0.10; CJ hands sat 0.11-0.14; distant peds sat 0.16 with grey RGB `(114,104,95)`. A textured head/hand would be tan/pink (sat ≳ 0.3). Two *different* ped models both untextured ⇒ systemic, not one asset. (The jetpack is exempt: it has saturated orange handles `(185,134,52)` sat 0.63.) | Materials **MT-A / MT-I** (untextured world/ped material; null raster → default white material shaded by normals). | Ped/player texture bind: check texdb raster lookup returning no texture, or a texture-stage leak after PBR/vehicle passes (`pipelinecommon.cpp` stage restore; `[BldDedup]` dedupe skipping a bind whose cached state was invalidated). |
| D3 | 4 | **Radar disc blank** — only the black ring + white `N`/`S` compass letters, no minimap texture | Bottom-left radar circle `40,880,470,1080` | Interior mean RGB `(24,23,22)`, max 255 (the white letters only); the map area is flat near-black. In vanilla SA this should show the street map. | UI lane; `intro-ui-analysis.md`. Confidence medium — could be an intentional compass-only HUD mod. | Radar/minimap texture draw (HUD path). Not a world-material defect. |
| D4 | 2 | **Washed-out / flat sepia-olive lighting**, low dynamic range | Whole frame | Sky is teal-blue `(51,85,101)`; walls uniform `(127,115,106)` with block-std only 1.55 on the lower wall; global cast masks true material colour. | Materials **MT-K** (global tint). `intro-lighting-analysis.md`. | `src/render/postfx.cpp` `ColourFilter_switch` (hook `0x704D1E`) + `COLORFILTER_MODERN` tonemap + timecyc; not a texture bug. |

**Defect count: 4** (D1 world geometry sev 9, D2 ped/player material sev 7, D3 HUD sev 4, D4 lighting sev 2).

## Top 3 fixes

1. **D1 — kill the black building wedge (sev 9).** Largest single area of damage (up to 43 % of frame width, pure `#020202`, opaque). Discriminate by logging material name + `surfaceProps.ambient/specular/diffuse` for the atomic that draws black, and by forcing `BUILDING_PS2` at the same camera: if the mass disappears it is the PBR material path, not the world mesh. Check `buildingPipe.cpp` `buildingPipe_uploadSurfProps` (257) ambient term and the `[BldDedup] tex_skips` dedupe first.
2. **D2 — restore ped/player diffuse textures (sev 7).** CJ and both distant peds are grey clay; head sat 0.10 vs expected ≳ 0.3. Log the bound raster handle for ped draws and check for a texture-stage leak after the PBR/vehicle passes, plus texdb lookup misses.
3. **D3 — restore the radar minimap (sev 4, medium confidence).** The disc is flat `(24,23,22)` with only the compass letters. Confirm whether the HUD is meant to be compass-only; if not, the radar map texture is not being drawn.

(D4 washout is systemic and lower severity; it belongs to the lighting/colour-filter lane, not this fix list.)

## Known-class matches

- **D1** → geometry class **A/E** (`intro-geometry-analysis.md` #1 giant black wall, #2 black pyramids) and materials **MT-A** (`intro-materials-analysis.md` #1, "large pure-black polygons with clean straight edges").
- **D2** → materials **MT-A / MT-I** (`intro-materials-analysis.md` #8 "flat untextured polygon … untextured atoms with default material colour").
- **D3** → UI lane (`intro-ui-analysis.md`).
- **D4** → materials **MT-K** global tint + lighting lane (`intro-lighting-analysis.md`, `intro-pbr-analysis.md` #8 washed-out).

Every defect in this frame is a repeat of an already-documented class; no new class was introduced.
