# Alpha / Transparency Defects — 2026-12 captures

Lane: **ALPHAS**. Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`
(`gta_sa_*` captures only). Build stamps read from the in-frame debug line.

## Sampling scope (honest limit)

The folder holds **768** San Andreas captures. 30 of them were opened and
inspected for this pass, newest-first: the whole 19:17–19:21 group (build
`B 12-20 19:16`), the 06:30–06:33 group, and the alpha-suspect shots named in
`screenshot-catalog-2026-12.md` (vegetation, car frames, ceiling lights).
The remaining ~738 were not opened. Absence of a symptom below means "not seen
in the sample", not "not in the set".

Flicker cannot be judged from stills; it is listed as **not observable**.

## Per-defect table

Severity 1 = cosmetic, 5 = scene unreadable. "Suspect" is the code path that
could produce the symptom, with the closest matching site.

| # | File | What is visible | Sev | Suspect code path |
|---|------|-----------------|-----|--------------------|
| 1 | gta_sa_zJ634uJb3C.jpg | Ceiling light: opaque **black rectangle** with a soft glow blob inside it (glow's black background not transparent) | 4 | `pipeEnterAlphaMode` forces `SRCALPHA/INVSRCALPHA` + `ALPHATESTENABLE TRUE` (`src/render/pipelinecommon.cpp:1774-1777`, `:1831`); effects pin `effectsForceAlphaBlock` (`src/core/main.cpp:2062`, `:2150`) |
| 2 | gta_sa_SGO64ERZjY.png | Same ceiling light: black quad + blown glow core | 4 | same as #1 |
| 3 | gta_sa_51pNHyll7R.png | Palm fronds shredded into thin streaks / holes; trunk and nearby trees fine | 4 | `TagRenderCB` alpha-ref from user value `255 - 240*alpha/255` (`src/render/buildingPipe.cpp:410-411`); ref bump 0→1 (`pipelinecommon.cpp:1826-1831`) |
| 4 | gta_sa_SoJJrY6INs.png | Every palm and broadleaf tree renders as a **flat yellow silhouette** (alpha silhouette correct, colour gone) | 4 | Tree alpha PS handle `GetTreeAlphaPS` (`src/render/buildingPipe.cpp:44-46`), `treeWind.h`; material/texture upload in building PBR path |
| 5 | gta_sa_cseL5A3HcQ.png | Bushes flat yellow; yellow cone top-right; fence and houses fine | 3 | same as #4; cone → blend pair (`pipelinecommon.cpp:1774-1777`) |
| 6 | gta_sa_1V2Mg1CSa3.png | Roadside trees/bushes flat yellow; car body solid black | 4 | #4 for foliage; car → `vehiclePipe_setupMaterial` vertex-alpha/L2 mirror (`src/render/vehiclePipe.cpp:1261-1271`) |
| 7 | gta_sa_fQQ7FTBcON.png | Trees flat yellow; car body/roof solid black; large black mass behind car | 4 | #4 + #6; black mass → dual-pass gate (`vehiclePipe.cpp:1267-1271`, `:1469`) |
| 8 | gta_sa_oIBIWTk2fn.png | Bush and tree flat yellow; black building wedge | 3 | #4 |
| 9 | gta_sa_MXpgRpFMLy.png | Trees flat yellow; black building wedge | 3 | #4 |
| 10 | gta_sa_fz3dldtizl.png | Grass clumps flat yellow and a yellow splotch across the ground | 3 | grass dual pass (`src/render/PC_PlantsMgr.cpp:504-505` sets `ALPHATESTFUNCTIONALWAYS` @ ref 0, `:624-625` restores); `dualPassGrass` (`src/skygfx.h:346`) |
| 11 | gta_sa_Voi7807u8G.jpg | Translucent light cone in doorway renders as **solid yellow triangle** | 3 | blend pair forced in `pipeEnterAlphaMode` (`pipelinecommon.cpp:1774-1777`); PS2 building path sets `ONE/ZERO` (`buildingPipe.cpp:406-407`) |
| 12 | gta_sa_M6HXSpSSwA.jpg | Same solid yellow cone | 3 | #11 |
| 13 | gta_sa_jgAuxA91sw.jpg | Same solid yellow cone | 3 | #11 |
| 14 | gta_sa_cK75TieY8W.jpg | Same solid yellow cone | 3 | #11 |
| 15 | gta_sa_ngxOBYvKxn.jpg | Same solid yellow cone | 3 | #11 |
| 16 | gta_sa_VssOLzcXDr.jpg | Same solid yellow cone | 3 | #11 |
| 17 | gta_sa_j3cMUEVyVI.png | Yellow cone hanging from the lamp above the doorway (clearly the lamp's glow cone, opaque) | 3 | #11 |
| 18 | gta_sa_2Fms5lbeJG.png | Same yellow cone | 3 | #11 |
| 19 | gta_sa_tt92f8LRbr.jpg | Huge **opaque black rectangle** lying over car and pavement (shadow quad with hard rectangular edge); car body black | 4 | vehicle dual-pass gate (`vehiclePipe.cpp:1267-1271`), `D3D9RenderDual(config->dualPassVehicle, …)` (`:1469`) |
| 20 | gta_sa_5GOJTA5YcM.png | Car frame mint-white untextured; window openings solid black; giant black wedge | 4 | glass classification `VehShaders_IsGlassTexture` + ghost-car guard (`vehiclePipe.cpp:2822-2832`); `Glass_Vehicle.hlsl:190` alpha floor |
| 21 | gta_sa_bKzwHBjz3F.png | Car frame mint-white; black triangle over centre; windows read solid | 4 | #20 |
| 22 | gta_sa_ogB3hAu6TJ.png | Car hood/roof solid black; palm crowns flat yellow | 4 | #6 + #4 |

Adjacent (opened, but the defect is probably **not** alpha — solid black
untextured geometry): `gta_sa_8LvCbVhT1y.png` (sev 5), `gta_sa_Ov49KyWvZM.png`,
`gta_sa_lSYOMBkxnq.png`, `gta_sa_GubzWJ7Big.png`, `gta_sa_wpryxwsoKi.png`,
`gta_sa_3F0Z8dFFfo.png` (all sev 4). Dark/near-black frames with no alpha
symptom: `gta_sa_8Y5YvAkup5.png`, `gta_sa_JL72AXFW4T.png` (sev 3).

## Grouped by class

| Class | Count (sample) | Files |
|---|---|---|
| Solid where transparent (alpha cards / blended geometry drawn opaque) | 15 | SoJJrY6INs, cseL5A3HcQ, 1V2Mg1CSa3, fQQ7FTBcON, oIBIWTk2fn, MXpgRpFMLy, fz3dldtizl, Voi7807u8G, M6HXSpSSwA, jgAuxA91sw, cK75TieY8W, ngxOBYvKxn, VssOLzcXDr, j3cMUEVyVI, 2Fms5lbeJG |
| Black box (opaque black background around a glow/corona) | 2 | zJ634uJb3C, SGO64ERZjY |
| Disappearing mesh (cutout eats visible texels) | 1 | 51pNHyll7R |
| Wrong blend / opaque quad (shadow) | 1 | tt92f8LRbr |
| Vehicle material/glass (solid window, untextured frame) | 3 | 5GOJTA5YcM, bKzwHBjz3F, ogB3hAu6TJ |
| Flicker | 0 (not observable in stills) | — |
| Water surface | 0 in sample | — |
| Fence / ped alpha | 0 defects seen | wpryxwsoKi, fz3dldtizl |

## Ranking

1. **Corona/glow black box** (#1–2) — sev 4, high confidence, exact code path.
2. **Foliage/grass cards flat yellow** (#4–10) — sev 3–4, most frequent.
3. **Palm frond cutout erosion** (#3) — sev 4, high confidence.
4. **Yellow lamp cone solid** (#11–18) — sev 3, very frequent, one mechanism.
5. **Vehicle black body / opaque shadow quad** (#6, #7, #19) — sev 4, lower confidence.
6. **Vehicle frame/window** (#20–21) — sev 4, classification-dependent.

## Top 3 — minimal fix location

**1. Corona / glow black box.**
`pipeEnterAlphaMode` unconditionally rewrites the blend pair to
`SRCALPHA/INVSRCALPHA` (`src/render/pipelinecommon.cpp:1774-1777`) and forces
`ALPHATESTENABLE TRUE` (`:1831`) for every pipe draw. An additive light card
(`ONE/ONE`) drawn under that pin keeps its bright core but its black RGB
background is now blended as opaque black. Minimal fix: in the building
callback that draws the light card, set the blend pair from the material's
`RwBlendFunction` for the draw instead of inheriting the pipe pin
(`src/render/buildingPipe.cpp:395-417`, save/restore already exists at
`:403-404`, `:414-416`), or exempt additive-alpha materials from the
`ALPHATESTENABLE TRUE` force. The effects-side repair already exists and can
also be extended to the light draw: `effectsForceAlphaBlock`
(`src/core/main.cpp:2062`), called at `:2161`, `:2166`, `:2188`, `:2504`.

**2. Foliage / grass flat yellow.**
Alpha silhouette is correct (tree shape visible), so the cutout works and the
colour is lost. Start at the tree alpha PS handle `GetTreeAlphaPS`
(`src/render/buildingPipe.cpp:44-46`) and its `treeWind.h` inputs; if the PS is
fine, the material/texture upload in the building PBR path. Grass-specific
suspect: `PC_PlantsMgr.cpp:504-505` sets `ALPHATESTFUNCTIONALWAYS` at ref 0 for
the first plant pass.

**3. Palm frond cutout erosion.**
`TagRenderCB` derives the alpha ref from the atomic user value:
`255 - (int)(240.0f*alpha/255.0f)` (`src/render/buildingPipe.cpp:410-411`).
A high user alpha pushes the ref up and cuts the thin frond texels. Minimal
fix: clamp the computed ref for cutout materials (or use the material's own
alpha instead of the user value) at `buildingPipe.cpp:411`.

## Notes

- The yellow foliage/cone colour is the same flat yellow in both the newest
  build (`B 12-20 19:16`) and the catalogued 04:00 build, so it is not a
  one-build regression.
- `VehiclePBR_Modern.hlsl:961-964` documents a previously fixed decal-alpha
  bug ("alpha-blended road decals rendered opaque → black marks"). If the road
  decals regress, that return line (`saturate(diff.a * IN.color.a)`) is the
  first place to check.
- `Glass_Vehicle.hlsl:190` floors material opacity at 1/3
  (`max(opacity, 1.0/3.0) * lerp(0.28, 0.72, fresnel)`), so zero-alpha glass
  still draws at 0.09–0.24. That is intentional, but it is why "glass
  disappears" is unlikely while "glass is too solid" is plausible.
