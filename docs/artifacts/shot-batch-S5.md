# Shot Batch S5 — single-capture dissection

Lane: **S5** (screenshot dissection). Source folder:
`C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12` (`gta_sa_*` only), sorted
newest-first by mtime.

## Image

| Field | Value |
|---|---|
| File | `gta_sa_ut8HK1w39h.png` |
| Position in batch | **5th newest** (1. TFBi0pHUMw, 2. PTYanBlZra, 3. uVIKpvmjmV, 4. bxyZ7Dvgyu, **5. ut8HK1w39h**) |
| mtime | 2026-12-20 21:40 |
| In-frame stamp | `B 12-20 21:38 | T 21:40:41.800 | 37 FPS | F 0 | C 0x0000` |
| Scene | Dusk / low sun, suburban street. LSPD cruiser facing camera with driver door open, a large yellow vehicle in the near-right foreground, two pedestrians, a store front on the left. |

Coordinates below are approximate fractions of the frame (x from the left, y from
the top); the shot is a widescreen 16:9 capture.

Severity: 1 = cosmetic, 5 = scene unreadable.

## Defect table

| # | Location | What is visible | Sev | Likely code chain | Minimal fix | Known class? |
|---|---|---|---|---|---|---|
| 1 | Two peds: left ~x 0.05-0.11 / y 0.69-0.95; centre ~x 0.52-0.58 / y 0.70-0.84 | Both peds are flat, textureless light-grey/white silhouettes: no diffuse detail, no ambient/shadow shading, and no warm sunset tint while everything around them is tinted. The centre ped (arms out) is behind the cruiser's open rear door. | 4 | Ped lighting via `GetTimecycleAmbient` (`src/render/pipelinecommon.cpp:133-166`); ped material/draw (`src/entities/chars.cpp`); `dualPassPed` / `zwriteThresholdPed` (`src/core/main.cpp`) | Dump one frame of ped render state (diffuse raster, ambient colour, vertex colour, blend). If the texture is bound but the colour is white, clamp the ped ambient multiplier instead of forcing it to 1.0, and check that `dualPassPed` does not drop the modulate of the second pass. | Partial — "ped-vs-ped brightness mismatch" (shadow-brightness lane §1.1, bKzwHBjz3F) and the "mint-white untextured mesh" class (5GOJTA5YcM, bKzwHBjz3F). |
| 2 | Large mass left of centre: ~x 0.09-0.32 / y 0.57-0.87 | Near-solid black unlit mass with faceted straight edges; one small warm-lit brown patch near x 0.29 / y 0.72. Reads as geometry drawn with no ambient and (mostly) no texture response. | 3 | Building/object ambient (`src/render/buildingPipe.cpp:269`); `ClampAmbientToSky` (`src/render/pipelinecommon.cpp:84-131`); texture upload in the PBR building path | Floor the clamp factor (`if (k < 0.35f) k = 0.35f;`) and log the bound raster for this draw to confirm the texture is not NULL. | **Yes** — black untextured geometry / black wedge (16 rows in `screenshot-catalog-2026-12.md`; `alpha-defects.md` #8-9, #30). |
| 3 | Red emissive dot at the top-right corner of the mass in #2: ~x 0.307 / y 0.597 | A single saturated red dot floats on the edge of a black shape, with no visible fixture, lens or light cone. Either a corona sprite without geometry or a sprite drawn over an occluder. | 2 | Corona/light sprite (`src/render/coronaShield.cpp:405-430`); point-light colour wrapper (`src/core/main.cpp:1568-1581`) | Verify sprite depth/occlusion against the mass and that the source light still has visible geometry; log the sprite colour before the `0xFF` factor is applied. | **Yes** — black-rect+glow / missing-glow class (`light-defects.md` zJ634uJb3C, SGO64ERZjY, hqJQHXcUG2). |
| 4 | Cruiser body: ~x 0.10-0.65 / y 0.65-0.95 | Cruiser paint is crushed to pure black on the shadow side; the "LSPD" door text and grille "POLICE" are the only readable detail; lightbar is a black bar. No specular or ambient fill at all. | 3 | Vehicle material (`src/render/vehiclePipe.cpp`); ambient/timecycle directional intensity (`docs/Timecycle Fix.md:20`); `ClampAmbientToSky` (`pipelinecommon.cpp:84-131`) | Make sure the directional-light intensity column is parsed (it defaults to 0, which disables the directional light for peds and vehicles) and apply the same ambient floor as #2. | **Yes** — vehicle black body (`alpha-defects.md` #6-7) and dark/washed car paint (`screenshot-catalog-2026-12.md` dk7u8xK7Rx, ZPBen6RlEh). |
| 5 | Large yellow vehicle, right: ~x 0.60-1.00 / y 0.22-0.98 | Body is flat and unshaded except a saturated neon yellow-green rim along the roof / A-pillar. The door mirror is a pure-black hexagon. The rim is a grazing-angle (fresnel) state and therefore a flicker candidate. | 3 | `VehiclePBR_Modern` fresnel (`shaders/ps/VehiclePBR_Modern.hlsl`, fxParams c1.x); `pipeUploadPBR` (`src/render/pipelinecommon.cpp`); IBL binding (`src/render/vehiclePipe.cpp:2672-2673`, `:2960-2961`) | Clamp the fresnel term (e.g. `min(F, 0.5)`) and scale it by NdotL instead of pure grazing; check that the mirror polygon gets the same material as the body. | Partial — `reflections-analysis.md`; vehicle-parity delta #9 (IBL bound indoors, `docs/plans/vehicle-parity-deltas.md:16`); paint banding dk7u8xK7Rx. |
| 6 | Cruiser glass ~x 0.20-0.50 / y 0.70-0.85; yellow-vehicle window ~x 0.78-0.92 / y 0.35-0.55 | Cruiser windshield/door glass reads solid black (only an interior silhouette). The yellow vehicle's window is fully see-through with no tint, reflection or glint, while its frame is hard pure black. | 3 | Glass classification `VehShaders_IsGlassTexture` + ghost-car guard (`src/render/vehiclePipe.cpp:2822-2832`); alpha floor `Glass_Vehicle.hlsl:190` | Classify glass reliably per face; apply the alpha floor only under the ghost-car guard; bind the env map for glass so it gets a tint/glint. | **Yes** — vehicle material/glass class (`alpha-defects.md` #20-21; `screenshot-catalog-2026-12.md` 5GOJTA5YcM, bKzwHBjz3F). |
| 7 | Ground under both peds and both vehicles | No contact shadows or soft occlusion under anything; the ground reads uniformly lit even with the sun low. | 3 | `pedShadows` (`src/skygfx.h`, config); shadow/SSAO pass (`src/render/postfx.cpp`) | Verify `pedShadows` is on and that the shadow-blob draw is not skipped inside the ped callback; check that SSAO receives ped/vehicle depth. | Partial — the inverse of the "ground shadow blotches" class (shadow-brightness lane; qPjWMyuvol). |
| 8 | Sun disc: ~x 0.55-0.80 / y 0.28-0.55 | Oversized blown-out white-yellow disc with a green rim and visible concentric banding rings in the sky gradient around it. | 2 | Bloom/tonemap (`src/render/postfx.cpp`); exposure (`docs/PostFX Pipeline.md:60`) | Reduce bloom level/radius and dither the sky gradient to kill the banding. | **Yes** (analogue) — oversized glow blob (`light-defects.md` hqJQHXcUG2), though that one is a lamp. |
| 9 | Palm fronds: ~x 0.31-0.43 / y 0.40-0.59; ~x 0.72-0.78 / y 0.44-0.51 | Frond edges are speckled/dithered with isolated holes; the trunks are clean. Alpha-test noise, a flicker candidate when the camera moves. | 2 | Tree alpha PS `GetTreeAlphaPS` (`src/render/buildingPipe.cpp:44-46`); alpha ref (`src/render/pipelinecommon.cpp:1826-1831`) | Use a stable alpha reference and a mip-aware cutoff so distant fronds do not erode. | **Yes** — palm frond cutout erosion (`alpha-defects.md` #3, 51pNHyll7R). |
| 10 | Whole frame | Strong yellow-green global cast, yet the peds stay neutral white (#1): the colour treatment is not applied uniformly across pipelines. | 3 | Colour filter `ColourFilter_switch` (`src/render/postfx.cpp`, hook `0x704D1E`); `COLORFILTER_MODERN(8)` | Confirm the ped draw is inside the colour-filter pass and that the ped shader does not bypass the postfx tint. | Partial — car paint banding / washed-out lighting (`screenshot-catalog-2026-12.md` dk7u8xK7Rx, ZPBen6RlEh). |
| 11 | No HUD (radar, health, weapon icon) while the debug line still draws | HUD absent entirely. Low confidence: it may be a deliberate capture setting. | 2 | HUD/postfx | Only investigate if other captures in the same session also lack the HUD. | **Yes** — "HUD missing entirely" (10 rows in `screenshot-catalog-2026-12.md`). |

Flicker: **not observable in a still.** The flicker-prone states in this frame are
the grazing fresnel rim (#5), the dithered palm alpha (#9) and the emissive dot on
a black edge (#3).

## Top 3 fixes

1. **Peds flat white/unlit (#1, sev 4).** Highest visual impact and cheapest to
   diagnose: one-frame ped state dump (diffuse raster, ambient, vertex colour,
   blend), then fix the ped ambient multiplier or the `dualPassPed` modulate.
2. **Ambient clamp floor (#2, #4, #10, sev 3).** One change at
   `src/render/pipelinecommon.cpp:84-131` (`k = max(k, 0.35f)`) addresses the black
   mass, the black cruiser and part of the cast mismatch. Also re-check the
   timecycle directional-intensity column (`docs/Timecycle Fix.md:20`), which is 0
   by default and disables the directional light for peds and vehicles.
3. **Vehicle glass classification + fresnel clamp (#5, #6, sev 3).**
   `vehiclePipe.cpp:2822-2832` for glass and a fresnel clamp in
   `VehiclePBR_Modern.hlsl` fix both the solid-black cruiser glass and the
   neon rim on the yellow vehicle, and remove the strongest flicker candidate.

## Class coverage

| Class | This capture |
|---|---|
| Black untextured geometry / wedge | #2 (yes) |
| Vehicle material / glass / black body | #4, #5, #6 (yes) |
| Corona / glow artifact | #3 (yes) |
| Tree alpha erosion | #9 (yes) |
| Oversized glow | #8 (analogue) |
| HUD missing | #11 (yes, low confidence) |
| Ped brightness / unlit | #1 (partial — new variant: flat **white**, not dark) |
| Cast / colour-filter inconsistency | #10 (partial) |
| Shadow errors (incl. garage interiors) | #7 (partial); no garage interior in this frame |
| Water | not in frame |
| Flicker | not observable |
