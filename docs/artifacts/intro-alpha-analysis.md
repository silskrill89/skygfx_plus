# Intro Alpha Analysis - newest batch (2026-12-20 19:24-19:27)

Lane: ALPHAS. Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`.
Build stamp in every frame: `B 12-20 19:21 | F 0 | C 0x0000` (newer than the
`B 12-20 19:16` build sampled in `alpha-defects.md`).

## Scope

The newest batch is the 33 `gta_sa_*` captures with mtime 19:24-19:27
(intro: airport cutscene -> LS PD arrest -> night drive -> Jefferson alley
tutorial -> East Los Santos platform). **All 33 were opened and read** for
this pass. Earlier captures (19:17-19:21 and older) are covered by
`alpha-defects.md` and `screenshot-catalog-2026-12.md` and are not repeated
here. Flicker cannot be judged from stills.

Severity 1 = cosmetic, 5 = scene unreadable.

## Per-screenshot table

| # | File | Object type | Symptom | Sev | Suspect code path |
|---|------|-------------|---------|-----|-------------------|
| 1 | gta_sa_DSMC8ScNW3.png | Ped, interior, HUD text | none - clean | 0 | - |
| 2 | gta_sa_HYtWk3wZ2m.png | Vehicle (PD cruiser) + decals | Row of hard-edged brown/black **square quads** along the lower car body; body panels patchy black/cream | 3 | Sprite/decal quads inherit pinned blend `pipelinecommon.cpp:1774-1777`; no effects repair covers this draw (`main.cpp:2069`, sites `:2168`, `:2173`, `:2195`) |
| 3 | gta_sa_Gwqch56BPl.png | Vehicle glass (right car) | Window openings fully see-through, no glass tint; cyan frame floats around the hole | 2 | Glass classification `vehiclePipe.cpp:2822` (`VehShaders_IsGlassTexture`) |
| 4 | gta_sa_Z0bBO6IVaA.png | Vehicle glass (door frame foreground) | Same: big window opening with sky/tree behind, no glass | 2 | same as #3 |
| 5 | gta_sa_KrbJVcdIFG.png | Vehicle body (top-down) | **Body panel semi-transparent**: engine-bay parts visible through hood/roof | 4 | Per-mesh vertex alpha `vehiclePipe.cpp:1261-1271`; dual-pass gate `:1469` |
| 6 | gta_sa_KtlpPmkCd3.png | Vehicle body (top-down) | Dark interior visible through roof/hood region | 3 | same as #5 |
| 7 | gta_sa_FEKNTWIIDG.png | Ped, tree | none - clean (tree renders correctly) | 0 | - |
| 8 | gta_sa_dt8kLCTZi7.png | Ped | none - clean | 0 | - |
| 9 | gta_sa_6p7uQLXiE2.png | Ped face, fence | none - fence bars and palm trees correct | 0 | - |
| 10 | gta_sa_7Y8h0v3CSz.png | Ped | none - clean | 0 | - |
| 11 | gta_sa_9FPu8hsauJ.png | Billboard | Billboard face fully black with torn white shapes - reads as a distressed poster, **uncertain** | 1 | none identified |
| 12 | gta_sa_yrU0bwutGE.png | Light card / glow | Large **white translucent shaft** standing over the building roof at dawn | 3 | Glow card under pinned blend `pipelinecommon.cpp:1774-1777` |
| 13 | gta_sa_44kJZx4a69.png | Vehicle glass (cruiser) | Windshield shows white streaky blobs; interior visible through the pane | 3 | #3 + `vehiclePipe.cpp:1261` |
| 14 | gta_sa_B1RWFm8dIR.png | Sprites, fence | Tan **square sprites** scattered along the horizon; fence cutout correct | 3 | Effects alpha repair coverage `main.cpp:2069` |
| 15 | gta_sa_jv71nty87b.png | Glow sprites, buildings | Brown circular glow blobs, huge black building mass | 2 | same as #14 (blob variant); night darkness is the darkness lane |
| 16 | gta_sa_zYUWfgpIXr.png | Whole scene | Near-black frame; only glow blobs and traffic light visible | 5 (darkness) | not alpha - night darkness class |
| 17 | gta_sa_mCrYQfjH1E.png | Whole scene, vehicle | Night: black sky mass, bright lamp pole; car wheels flat tan discs | 3 (darkness) | not alpha |
| 18 | gta_sa_urgshCWK76.png | Building face vs palm | Palm silhouette appears **through** the dark building face | 3 | uncertain - depth/alpha order, not confirmed |
| 19 | gta_sa_BJI7cNgNy1.png | Lamp glow | Large yellow glow **renders correctly** (soft blob) | 0 | contrast case for #14 |
| 20 | gta_sa_xOOFQYe56r.png | Street-light cones | ~10 repeated **dark cone sprites** hanging from the top edge; road near-black | 3 | Cone/glow sprites, same family as `pipelinecommon.cpp:1774-1777` pin |
| 21 | gta_sa_ZcRJDZYu44.png | Whole scene | Near-black; only red hand signal + ground | 5 (darkness) | not alpha |
| 22 | gta_sa_5TwDYTpc2j.png | Sprites | Dozens of tan **square quads** in rows + a giant dark-brown circular glow blob | 4 | Effects alpha coverage `main.cpp:2069` |
| 23 | gta_sa_0ID0I4ITfl.png | Sprites | Tan cone glows in a row, brown blobs, tan squares | 3 | same as #22 |
| 24 | gta_sa_YpLpGmfsQ0.png | Vehicle glass, shadow quad | Windows read opaque black; solid black wedge shadow; floating white box above car | 3 | `vehiclePipe.cpp:2822`; dual-pass `:1469` |
| 25 | gta_sa_OnR6R3j3dI.png | Whole scene | Near-black; brown blob + green dot | 5 (darkness) | not alpha |
| 26 | gta_sa_41UxR6bPwn.png | Sprites | Tan cones + tan squares along the horizon under the overpass | 3 | same as #22 |
| 27 | gta_sa_5GcgiqryX4.png | Vehicle (approaching) | White jagged streaks across hood/windshield; black band across body | 4 | Vehicle material/glass path `vehiclePipe.cpp:1261-1271`, `:2822` |
| 28 | gta_sa_7JlJLKHThS.png | Vehicle glass | Black **X** of opaque quads over roof/windshield; half hood black | 3 | `vehiclePipe.cpp:2822`; `:1469` |
| 29 | gta_sa_UeEAjaV1bg.png | Palm canopy | Canopy dark with gaps - **uncertain**, possibly normal at dusk | 2 | `buildingPipe.cpp:411` if confirmed |
| 30 | gta_sa_P1wIrtWbxS.png | Alley, wall | none - clean (small wall light shaft looks correct) | 0 | - |
| 31 | gta_sa_d9pJB7ltsX.png | Prop (trash bag), light | Black blob hovering; spotlight cone on wall renders correctly | 2 | prop shadow, not alpha |
| 32 | gta_sa_qvtvBS82Vz.png | Sprites, cone | **Blue translucent triangle cone** floating mid-air + brown square quads scattered on both walls | 4 | Cone/glow sprite under pinned blend `pipelinecommon.cpp:1774-1777` |
| 33 | gta_sa_5PWzZT1cfo.png | Buildings, peds | Huge black mass; **peds and fence render correctly** | 4 (geometry) | not alpha - black wedge geometry |

## Ranked defect list (frequency x severity)

1. **Sprite/corona quads drawn as opaque squares/cones with dark or tan
   backgrounds** - most frequent, sev 3-4. Seen in #2, #14, #15, #20, #22,
   #23, #26, #32 (8 files; blob-only variants in #15, #16, #25).
   Same mechanism as the black corona box in `alpha-defects.md` (#1-2), now
   showing as tan/brown squares instead of pure black.
   Minimal suspect: the effects alpha path does not cover this draw.
   `effectsForceAlphaBlock` (`src/core/main.cpp:2069`) exists but its
   producer gate is a documented TODO:
   `src/core/main.cpp:2078-2081` ("BACKPORT-TODO: producer gate
   (coronaShield module) ... those symbols do not exist in this tree yet").
   The blend pin that leaks into the sprite draw is
   `src/render/pipelinecommon.cpp:1774-1777` (and `:1831` alpha test force).
   Note `src/render/coronaShield.cpp:45` declares `g_inCoronasRender` as
   "SHARED: read by effectsForceAlphaBlock", so the tree state and the TODO
   comment disagree - check before fixing.

2. **Vehicle body/glass transparency wrong** - 8 files (#3, #4, #5, #6, #13,
   #24, #27, #28), sev 2-4. Two sub-shapes: body panels see-through (#5, #6)
   and glass solid-black or missing (#3, #4, #24, #28).
   Minimal suspect: `src/render/vehiclePipe.cpp:1261-1271`
   (`vehiclePipe_setupMaterial` vertex-alpha decision) and the glass
   classification at `src/render/vehiclePipe.cpp:2822`
   (`VehShaders_IsGlassTexture`); dual-pass gate `:1469`.

3. **Night near-black frames** - #16, #17, #21, #25, plus most of #15, #20,
   #22. Sev 5 but **not alpha** - the darkness lane. Included so the count is
   not mistaken for alpha work.

4. **Black wedge / untextured geometry** - #33, #18, #19, #24. Not alpha.

5. **Light-card cone colour wrong** - #12 (white shaft), #32 (blue cone),
   #20 (dark cones). Sev 3. Sub-case of item 1: the cone cards get the pinned
   blend instead of their additive material pair.

## What is NOT broken in this batch

- **Foliage**: palms and broadleaf trees render with correct green/olive
  colour and intact cutout in #7, #8, #9, #14, #18, #19, #29, #30, #32, #33.
  The flat-yellow foliage defect from the 19:16 build sample was **not seen**
  in this batch.
- **Peds**: correct solid rendering with shadows in #33, #7, #8, #10.
- **Fences**: chain-link and picket cutouts correct in #9, #14, #28, #33.
- **Lamp glow**: correct soft blob in #19 (contrast with item 1).
- **HUD**: present and correct in #32, #33 (unlike the older night captures).

## Notes

- The batch is one continuous intro run on build `B 12-20 19:21`; the debug
  line shows `F 0` and `C 0x0000` throughout (no feature flags toggled, no
  ImGui menu open).
- `qvtvBS82Vz` is the single most diagnostic frame for item 1: the blue cone
  and the wall squares are both hard-edged, both semi-lit, and the scene
  around them is otherwise correct.
- The brown squares on walls in #32 look like decal sprites (bullet holes /
  grime) rather than windows; if they are decals, the vehicle decal row in #2
  is the same class and `VehiclePBR_Modern.hlsl:961-964` (documented decal
  alpha return `saturate(diff.a * IN.color.a)`) is the first place to check.
