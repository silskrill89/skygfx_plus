# Dissection B9 - gta_sa_v8PXsLriEq.png

Lane B9 of the last-30-min screenshot batch. One frame, read in full at native
resolution, then cropped and pixel-measured (PIL/numpy).

## Image facts

| Field | Value |
|---|---|
| File | `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_v8PXsLriEq.png` |
| Size / mode | 1920x1080, RGBA PNG |
| Capture | 2026-12-21 00:46:30 (wall clock of the session) |
| Build stamp (overlay) | `B 12-21 00:37` - **newer** than the `B 12-20 19:21` batch the intro-*.md docs were cut from |
| Overlay | `T 00:46:29.815 | 26 FPS | F 0 | C 0x0000` (F/C are the known `return 0;` stubs, intro-ui-analysis finding 2) |
| Game state | Gameplay (not cutscene): full HUD - clock `07:48`, money `$00000419`, near-empty health bar, radar, zone name `Las Colinas` |
| Scene | Morning street, LS, CJ-area road with parked cars, a ped, a utility pole |
| Not present | No brown square sprites, no floating hand icon, no menu/ImGui leftovers, no white glass streaks |

Overall exposure is dim for 07:48: road asphalt luminance ~39 (near) / ~65 (right),
sky ~97, hill ~59, while the ped is ~89 and the pale mid-band is ~115.

## Defect table

Severity 1 = cosmetic, 5 = scene unreadable. "Measured" = pixel values from this frame.

| # | Defect | Location | Sev | Measured evidence | Code chain it points to |
|---|--------|----------|-----|-------------------|------------------------|
| D1 | Two oversized **pure-black opaque masses** (class A "black wedge") | A: x1364-1919, y0-174 (555x175). B: x968-1750, y203-360, slanted left edge (x1080@y220 -> x968@y320, ~-1.1 px/row), vertical right edge x~1750 | 4 | Constant RGB **(2,2,2), std 0.0** inside; crisp straight edges; the palm silhouette and the HUD text draw in front of them; together they occlude ~10% of the frame (51% of the top-right 1020x380 region) | Building PBR material path: `src/render/buildingPipe.cpp:239-301` (`GetTimecycleAmbientPBR` -> VS c4 / PS c24), `buildingPipe_uploadSurfProps` (`buildingPipe.cpp:257`, SA ships `diffuse=0`, so `prelight*surfDiff` collapses to 0 and only ambient is left), `src/render/pipelinecommon.cpp:133-176`. Cross-ref intro-geometry-analysis class A and intro-lighting-analysis finding 1 |
| D2 | **Vehicle body renders near-black with no specular/env response** | Rear car x760-1150 y560-860; second car x400-590 y480-560 | 3 | Rear body mean lum **5.5** (p99 33), roof **8.4** (p99 54), second car **20.4**. The same car's **license plate is bright white** and readable, and tail lights are dark red - so the model/texture draws, only the body shading is dead. Road next to it is 39-65, ped 89 | Vehicle PBR material/mask/spec + env path: `src/render/vehiclePipe.cpp:1261-1271` (`vehiclePipe_setupMaterial` vertex-alpha decision), dual-pass gate `:1469`, glass classify `:2822`. Cross-ref intro-lighting-analysis finding 3 (vehicle paint corruption) |
| D3 | **Distant world is a uniform pale-blue plane** with the terrain cut in hard rectangular steps | Band y370-520 full width; terrain silhouette edge y~290-370 (hill x0-365, notch x365-950) | 2 | Band mean RGB (90,120,140), lum **115** - *brighter than the sky above* (64,104,133, lum 97); std ~15 (almost featureless). No building silhouettes at all in a city view | Fog / draw distance / flatness: `postfx.cpp` colour filter + fog, or the distant-water far blend (`Water_Parallax.hlsl` `FarBlendWater()` 294-299, `SkyReflection()` 490-498). Cross-ref intro-water-analysis finding 4 (horizon seam / structureless distant water) and intro-lighting-analysis finding 7 (daytime flatness). **Uncertain**: cannot tell water vs fogged ground vs sky from one still |
| D4 | **Opaque black wedge beside the car** (shadow or stray polygon) | x430-900, y680-1010, hard straight diagonal edge, corner near (620,760) | 2 | Pure black core with a razor edge; the pole draws in front of it; no soft falloff (SA blob shadows are semi-transparent) | If shadow: vehicle shadow mesh blend/Z state (`vehiclePipe.cpp:1185-1238` save/restore). If geometry: class A building path as D1. **Uncertain** |
| D5 | **Distant foliage reads near-black** against the pale band | Tree row x950-1150, y240-330 | 1 | Tree pixels ~(20,26,13) lum 23; region mean 7.6 (includes the D1 mass). At that distance they are not fog-blended toward (90,120,140) | Tree alpha path (`TreeAlpha_Upload`), fog application to foliage. Cross-ref intro-lighting-analysis finding 5. **Uncertain** - may be a nearer hill, not fog |
| D6 | **Ped is a flat gray mannequin** | x1290-1340, y450-600 | 1 | Mean (86,90,93), std 24, no clothing colour, smooth shading | Ped pipeline ambient / LOD texture. Cross-ref intro-lighting-analysis finding 8 (opposite sign: here too *bright/flat*, there too dark). **Uncertain** |
| D7 | **Radar is an ellipse** (HUD stretched by display aspect) | bottom-left | 1 | Map content bbox **272x200**; ring ~301 wide at y922 -> ratio ~1.4-1.5, not circular | Not skygfx: no HUD/radar code in `src/`; vanilla widescreen behaviour per intro-ui-analysis finding 1 |

## Top 3 fixes

1. **Kill the pure-black building masses (D1).** They are constant (2,2,2) opaque
   geometry, so this is a material output of zero, not a missing draw.
   Instrument `buildingPipe_uploadSurfProps` (`buildingPipe.cpp:257`) to log the
   material name and `surfaceProps.ambient/specular/diffuse` for the atomics that
   render black; if `ambient == 0`, fall back to vertex prelight or a minimum
   ambient instead of writing 0 to VS c4 / PS c24. Discriminator from the geometry
   doc: force `BUILDING_PS2` and re-shoot - if the masses vanish it is the PBR
   material path, not the world mesh.
2. **Restore vehicle body shading (D2).** The plate is bright while the body is
   lum 5.5 with p99 33, which isolates the body material, not the scene light.
   Check `vehiclePipe_setupMaterial` (`vehiclePipe.cpp:1261-1271`) vertex-alpha
   decision, the dual-pass gate `:1469`, and whether the env/spec map is bound for
   this model. Compare against a frame where the same model shows a highlight.
3. **Resolve the black wedge and the flat horizon (D3/D4).** For the wedge, dump
   blend + ZWRITE at draw time for the shadow/geometry pass (restore block
   `vehiclePipe.cpp:1185-1238`); pure-black with a hard edge and no falloff is not
   a normal blob shadow. For the horizon, log fog colour/start/end for this camera
   - a city view with *zero* distant silhouettes and a band brighter than the sky
   points at over-dense fog or a far-blend that ignores geometry.

## Known-class matches (docs/artifacts/intro-*.md)

- **class A black wedge / building mass** (intro-geometry-analysis, 24/33 frames) -
  D1 (and D4 if the wedge is geometry), the dominant class in this frame too.
- **Building PBR ambient -> black** (intro-lighting-analysis finding 1) - mechanism for D1.
- **Vehicle paint corruption** (intro-lighting-analysis finding 3) - D2.
- **Distant water / horizon seam, no structure** (intro-water-analysis finding 4) - D3, if it is water.
- **Daytime flatness / fog colour** (intro-lighting-analysis finding 7) - D3.
- **Black vegetation blobs** (intro-lighting-analysis finding 5) - D5, weak.
- **HUD stretched at widescreen** (intro-ui-analysis finding 1) - D7, non-skygfx.
- **F 0 / C 0x0000 stubs** (intro-ui-analysis finding 2) - overlay in this frame.
- **Not reproduced here**: sprite/corona brown squares (alpha finding 1), glass
  missing/solid-black (alpha finding 2), night near-black frames (alpha finding 3).

## Notes

- Severity mix here is one heavy frame (D1 sev 4), one solid material bug (D2
  sev 3) and a tail of low-confidence items; D3-D6 are single-still judgements
  and need a second frame of the same location at a different time of day.
- The build (`B 12-21 00:37`) is newer than every intro-*.md source batch
  (`B 12-20 19:21`), so a class listed as fixed there would not necessarily be
  absent here - but the black-mass class clearly persists.
