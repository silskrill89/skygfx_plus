# Intro Geometry & Occlusion Analysis (screenshot lane)

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\` newest batch
(2026-12-20 19:24:05–19:27:29, 33 `gta_sa_*` PNGs, 1920x1080, HUD clock 06:48–07:01).
Every image in the batch was read directly. Lane focus: geometry / occlusion only
(black masses, missing meshes, clipping, z-fighting, popping, holes, floating or
buried objects, LOD seams). Lighting, tonemapping and colour defects are covered in
`docs/artifacts/intro-lighting-analysis.md`.

Severity is 1–10 (10 = worst). "Black wedge" below means a flat, pure-black,
straight-edged polygon silhouette where a building/awning/prop should render.

## Class key

| Class | Meaning |
|---|---|
| A | Oversized pure-black building mass / wedge (opaque geometry, wrong or missing shading) |
| B | Stray / floating polygon fragment (mesh piece detached from its object) |
| C | Broken mesh deformation (crumpled, inverted or stretched vertices) |
| D | Billboard / quad sprite debris (floating square decals, hand icon, light quads) |
| E | Near-total black occlusion of the frame (scene missing behind black plane) |
| F | Minor or clean |

## Ranked per-image table

| # | Sev | File | Object | Symptom | Suspect code path |
|---|-----|------|--------|---------|-------------------|
| 1 | 10 | gta_sa_5PWzZT1cfo.png | East LS building block | One giant black wall fills the left/centre of frame behind walking peds; perfectly straight edges, no texture detail | A. Building PBR material path: `buildingPipe.cpp` `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR` → `buildingPipe_selectPS` / `buildingPipe_uploadSurfProps` (ambient-only term when diffuse==0) |
| 2 | 9 | gta_sa_urgshCWK76.png | Dusk street corner | Three large black pyramid/wedge masses replace whole buildings; street lamp and cars render normally inside the same frame | A. Same building PBR path; also check envmap setup cache `CustomBuildingEnvMapPipeline__SetupEnv` (stale envmat across atomics) |
| 3 | 9 | gta_sa_41UxR6bPwn.png | Overhead slab / awning | Huge black diagonal plane spans the sky across the whole top of the frame, trees visible *above* it; brown square sprites float below | A+E. Black mass drawn over sky = depth/cull or oversized mesh; verify ZWRITE state and `pipeEnterCullMode` cull snapshot before IBL pass (`buildingPipe.cpp` ~2056) |
| 4 | 8 | gta_sa_qvtvBS82Vz.png | Alley + CJ | Floating dark-blue triangle polygon mid-air; black spiky blob at CJ's hip; brown square decals scattered on wall and sky; black building band overhead | B+D. Stray poly = broken atomic/instance data; squares = particle/corona quads; blob = black-shaded bush/plant model (alpha test) |
| 5 | 8 | gta_sa_xOOFQYe56r.png | Road under bridge | A white/beige facade fragment floats in mid-air over the dark road; fence lines drawn as thin stripes over blackness | B. Detached mesh fragment / LOD seam; check building atomic render order and the near/far LOD handoff |
| 6 | 8 | gta_sa_zYUWfgpIXr.png | Night street | Frame almost entirely black; only lamp glows survive | E. Black plane occlusion vs exposure crush; the straight silhouette edges point at opaque black geometry |
| 7 | 8 | gta_sa_OnR6R3j3dI.png | Night intersection | Near-total black; beige diagonal band bottom-right is the only lit surface; green/red light dots | E. Same class as #6 |
| 8 | 8 | gta_sa_HYtWk3wZ2m.png | Cop car at dusk | Black wedge left (covers a building), black angular shapes right; row of dark-brown cube blocks glued along the car's lower body | A+D. Brown cubes = decal/particle quads with wrong texture or UV; wedges = building PBR |
| 9 | 7 | gta_sa_BJI7cNgNy1.png | Same corner, headlights on | Identical black wedges to #2 with car headlights in front | A. Same path as #2 (repeatable location → deterministic, not a race) |
| 10 | 7 | gta_sa_jv71nty87b.png | Night street | Black mass covers ~80% of frame; a single car sits in the one lit pool | A/E. Black building plane; compare Z-clear and cull |
| 11 | 7 | gta_sa_5TwDYTpc2j.png | Night, low angle | Dozens of brown square quads scattered across the sky; red crossing-hand icon floats with no pole; black frame | D. Corona/particle billboards; check sprite texture binding (`bldSetTexture` stage leaks) |
| 12 | 7 | gta_sa_0ID0I4ITfl.png | Night skyline | Rows of black pyramid shapes (trees?) over orange blur blobs; mostly black | A/E. Tree/plant renderer black-shaded; light coronas |
| 13 | 7 | gta_sa_ZcRJDZYu44.png | Night street | Car roof fragment floats at right edge with no body; red hand icon; rest black | B+D. Popping / partial atomic draw |
| 14 | 7 | gta_sa_YpLpGmfsQ0.png | Dusk street, parked car | Large black awning/building masses; a road sign floats above the car roof; black blotch on car side | A+B. Floating prop = positioned atomic with no support; blotch = vehicle PBR mask |
| 15 | 7 | gta_sa_d9pJB7ltsX.png | Alley, morning | Solid black rectangle closes the alley end; black spiky blob floats mid-air; hard white light wedge on right wall | A+B. Black building face + detached bush/blob |
| 16 | 6 | gta_sa_mCrYQfjH1E.png | Night street, one-storey shop | Large black mass sits on top of the low shop, reads as a second storey that isn't there; car renders flat pale blue | A. Building LOD/extra-storey mesh black; check building pipeline LOD selection |
| 17 | 6 | gta_sa_9FPu8hsauJ.png | Dusk, police talk | Black building mass left of the traffic light; everything else renders | A. Same building PBR class |
| 18 | 6 | gta_sa_FEKNTWIIDG.png | Cop scene | Black wedge at right edge behind the cop; car hood has a hard yellow-green glow patch | A. Building PBR; hood glow = vehicle spec path |
| 19 | 6 | gta_sa_UeEAjaV1bg.png | Alley, palms | Black wedge upper-left, black band across the background; muddy palm canopies | A. Building PBR + tree alpha |
| 20 | 6 | gta_sa_P1wIrtWbxS.png | Alley | Big black rectangle area centre-left, black band top-left; heavy grey haze | A. Building PBR + fog |
| 21 | 6 | gta_sa_5GcgiqryX4.png | Night lamp cone | A pale triangular plane sticks out of the building at left over the sky; black band top-left | B. Stray polygon / inverted face; could be a roof plane with wrong vertices |
| 22 | 6 | gta_sa_44kJZx4a69.png | Police car door | Window frame of the open door looks crumpled/inverted (double outline, self-crossing frame) | C. Vehicle door atomic deformation or double-sided duplicate → z-fight; check vehicle PBR matrix upload |
| 23 | 6 | gta_sa_B1RWFm8dIR.png | Night fence line | Whole scene nearly black except fence; left edge has a broken white gate polygon | E+F. Black mass + one stray bright poly |
| 24 | 5 | gta_sa_Gwqch56BPl.png | PD car door | Black mass behind the open door; door edge clips into the ped | A. Building PBR + vehicle clipping |
| 25 | 5 | gta_sa_dt8kLCTZi7.png | Same scene | Black wedge right edge, same as #18 | A. Repeat of #18 |
| 26 | 5 | gta_sa_7Y8h0v3CSz | Arrest scene | Black shape at right edge behind the cop; otherwise OK | A. Building PBR |
| 27 | 5 | gta_sa_7JlJLKHThS.png | Parked car, alley | Black jagged blotches on the hood and roof; small "V" acne marks on road | Vehicle PBR paint-noise/mask; shadow bias |
| 28 | 4 | gta_sa_Z0bBO6IVaA.png | Truck trailer | Large black angular mass at left — plausible dark trailer, but edge is suspiciously razor-straight | A? Needs a daylight shot to confirm |
| 29 | 4 | gta_sa_yrU0bwutGE.png | Cop walking | "LSD" lettering on the door overlaid by black shapes; milky haze patch right of the door | Vehicle decal layering + particle |
| 30 | 4 | gta_sa_KrbJVcdIFG.png | Car roof, top-down | Roof shows large abstract white/orange brush-stroke shapes | Not geometry: envmap reflection artifact (vehicle PBR) |
| 31 | 2 | gta_sa_6p7uQLXiE2.png | Tenpenny close-up | Clean; background buildings render normally | F |
| 32 | 1 | gta_sa_KtlpPmkCd3.png | Road, top-down | Clean | F |
| 33 | 1 | gta_sa_DSMC8ScNW3.png | Airport interior | Clean; "JUANK AIR" letters and pillars intact | F |

## Five worst images

1. **gta_sa_5PWzZT1cfo.png** (sev 10) — one black wall swallows half the frame.
2. **gta_sa_urgshCWK76.png** (sev 9) — three black pyramid masses instead of buildings.
3. **gta_sa_41UxR6bPwn.png** (sev 9) — black slab spanning the sky with trees above it.
4. **gta_sa_qvtvBS82Vz.png** (sev 8) — floating blue triangle + black blob + square decal debris in one frame.
5. **gta_sa_xOOFQYe56r.png** (sev 8) — facade fragment floating in mid-air.

## Reading of the batch

- **One dominant class (A/E):** 24 of 33 frames show at least one flat-black,
  straight-edged mass where a building should be. It repeats at the *same*
  locations across consecutive shots (#2 → #9, #18 → #25), so it is deterministic
  per asset, not a random race.
- The masses have crisp polygon edges, are fully opaque (they hide the sky and
  write depth), and are surrounded by correctly lit ground, lamps and cars. That
  is consistent with a mesh being drawn with a valid matrix but a black pixel
  output, not with a missing draw (a missing draw would show sky/ground behind).
- **Class B (stray fragments)** appears in 6 frames (#4, #5, #13, #14, #15, #21).
  These are small, sharp-edged polygons detached from their parent object.
- **Class D (quad debris)** appears in 4 frames (#4, #8, #11, #13): brown squares
  and the red hand icon floating unsupported.
- **Class C (deformation)** is rare: #22 police-car door frame is the clearest.
- Clean frames (#31–#33) are interiors/close-ups with few world buildings in view.

## Suspect code paths (grounded in source)

- Library: `src/render/buildingPipe.cpp`, PBR world callback
  `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR` (line 2044).
- **Black buildings (A):** the surface-props upload. `buildingPipe_uploadSurfProps`
  (line 257) notes that SA ships `diffuse=0` with lighting baked into vertex
  prelight, so the by-contract diffuse term is 0 and `prelight * surfDiff`
  collapses to 0, leaving only the ambient term (comment at lines 248–255). If the
  ambient term is 0 or the shader returns black for a material variant, the whole
  building is a black silhouette. Cross-check `buildingPipe_selectPS` (line 1035)
  and `pipeUploadPBR` in `pipelinecommon.cpp`.
- **Envmap leakage (A/B, #8 #14 #30):** `CustomBuildingEnvMapPipeline__SetupEnv`
  (line 315) caches the last matrix/object (`s_setupEnv_lastmat`, `s_setupEnv_lastobject`,
  `s_setupEnv_lastfrm`, `s_setupEnv_lastrenderframe`). A stale cache across
  atomics can bind the wrong reflection to the wrong mesh. The env-material
  dereference at line 2520 is explicitly described as "unchecked" upstream of the
  guard at 2530; an env-rated raster on s1 is guarded at 2541.
- **IBL capture ordering (#2 #3 #5):** the IBL cubemap is rendered once per frame
  inside the building PBR callback (line 2048). The comment at 2056 warns the cull
  snapshot is taken *before* the IBL pass because `RenderIBLBuffer`'s Im2D pass may
  leave `CULLNONE` behind. A cull state leak here would explain inverted/black
  geometry in the same frame the capture runs.
- **Depth / z state (#3 #6 #7 #10):** `ZWRITEENABLE` is saved and restored by hand
  in `vehiclePipe.cpp` (lines 1185–1238, 2167–2215, 2979–3043) and `waterPipe.cpp`
  (lines 326–396, 1974–1975). A restore miss leaves later world geometry with
  ZWRITE off (popping, black planes) or ZTEST off (overdraw of black masses).
- **PostFX colour filter:** `postfx.cpp` `ColourFilter_switch` is hooked at
  `0x704D1E`. The near-total-black frames (#6 #7 #10 #12 #23) could be a black-mass
  occlusion *or* an exposure crush; the two are distinguishable only by looking at
  the depth buffer, so don't attribute them to lighting on the strength of the
  image alone.

## Suggested discriminators for the next lane

1. Same camera coordinates in a daylight save, or disable the PBR building pipe
   (force `BUILDING_PS2`) and re-shoot the same corner: if the black masses
   disappear, it is the PBR material path, not the world mesh.
2. Log material name + `surfaceProps.ambient/specular/diffuse` for the atomics
   that render black; ambient=0 confirms class A.
3. For #3/#41UxR6bPwn, dump the cull mode and ZWRITE at draw time for the slab.
4. For #5/#21, identify whether the stray poly shares the parent's frame matrix
   (broken vertices) or renders at world origin (bad instance/atomic data).
