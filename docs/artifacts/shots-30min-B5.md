# Shot dissection B5 - gta_sa_n9KwcwpAw3.png

Lane B5 of the 30-minute screenshot batch. Source:
`C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_n9KwcwpAw3.png`
(mtime 2026-12-21 00:46:20, 5th newest of the batch).

## Image facts

| Field | Value |
|---|---|
| Resolution / mode | 1920x1080, RGBA PNG |
| Debug overlay | `B 12-21 00:37 | T 00:46:19.993 | 138 FPS | F 0 | C 0x0000` |
| Build | 2026-12-21 00:37 - newer than the `B 12-20 19:21` build covered by the `intro-*.md` docs |
| Flags | `F 0`, `C 0x0000` - no feature flags toggled, no ImGui menu open |
| Scene | Daylight LS street, sun up, HUD clock 07:38. Dark sedan (`MV87 5CH`) centre, ped on the right sidewalk, palm + lamp post left, minimap and HUD fully rendered |
| Near-black coverage | 20.3% of the frame (~421k px have max channel < 18) |

Reference surfaces that render correctly in this frame (the defect is local, not
global exposure): distant houses mean RGB (101,104,102), road (60,58,52), lamp post
(59,56,51), palm trunk (53,51,47), right-sidewalk ped (43,43,43), HUD/minimap/icons.
Sky has a normal gradient (R 57->88, G 130->146, B 202->185 from y=40 to y=400).

## Defect table

Severity 1-10 (10 = worst). "Pure black" = max(R,G,B) < 18.

| # | Sev | Location (px) | Defect | Measured evidence | Class / code chain |
|---|-----|---------------|--------|-------------------|--------------------|
| D1 | 9 | Top-left mass x[0-240] y[0-560] | Giant pure-black polygon over sky and upper palm canopy | 73-93% pure black per 40px cell, mean RGB (15,14,14); width 212px at y=160-200; palm-canopy region x[0-130] y[440-640] is 47.6% pure black while the fronds below y=600 render normally | Geometry A / E; shadows #1 (opaque shadow volume) - indistinguishable from a black-shaded building in a still |
| D2 | 8 | Right mass x[1244-1916] y[400-660] | Pure-black band + wedge where the right-side buildings are; the ped in front is lit correctly | 97.6k px black; the band x[1450-1900] y[440-495] is 93.8% pure black, mean RGB (6,9,11); ped x[1610-1660] y[520-600] mean (43,43,43) | Geometry A; materials MT-A; PBR #7 |
| D3 | 8 | Left stacked bands x[180-780] y[212-490] | Floating dark facade quad plus three hard-edged horizontal bands over the sky, above the brown hill | Facade quad x[180-385] y[215-405], mean (44,36,31), p99=98, 1-2px bright vertical edge at x~380. Rows: y[212-405] dark (29,43,54)->(60,64,68); y[410-445] (81,129,158) (sky hue but p50 162 vs sky p50 ~204); y[448-490] (80,95,104); hill resumes (60,53,48) at y=500. Row transitions are single-step at y~212/408/446/490 | Geometry B (stray/floating fragment); materials MT-H (UV stretch). Same family as geometry #5 (`xOOFQYe56r` floating facade) |
| D4 | 8 | Car x[760-1290] y[550-940] | Vehicle body renders as untextured black; only plate, tail lamps and edge pixels survive | Roof/trunk-top strip x[860-1150] y[600-640]: 99.6% near-black, p99=15, mean (9,9,11). Trunk mid 56.8% black. Plate p50=35, tail lamps mean (24,12,10). Only 17.5% of car px exceed 60 brightness (plate/lights/edges) | Materials MT-C; PBR #2. `vehiclePipe.cpp:1567` `vehiclePipe_setupMaterial`; env path `vehiclePipe.cpp:801` `PreRenderUpdate`; `pipeUploadPBR()` c22/c23 |
| D5 | 8 | Car shadow streaks x[630-1471] y[900-1080] | Vehicle shadow drawn as opaque black bands stretched from the car to the frame bottom instead of a soft ground blob | Two diagonal pure-black bands: x[1216-1289] at y=900 -> x[1300-1397] at y=1000 -> x[1362-1471] at y=1070; second x[630-719] at y=900 -> x[776-837] at y=1000. Widths 60-110px, hard edges, reach within 10px of frame bottom | Shadows #1/#2 (vehicle shadow as black skirt). `CShadows::RenderStoredShadows` (0x70A960) under `shadowContractEnable`; `shadowContract.cpp:322` `SP_ShadowDecal` span; `shadowContract.cpp:164` gate |
| D6 | 3 | Ped right sidewalk; car | No contact/ground shadow under the ped or the car | Ped renders but no darkening on the pavement under it; under-car region mean (50,50,46) is plain road, not a shadow | Shadows #3 (missing ground shadows) |

## Known-class cross-reference (`docs/artifacts/intro-*.md`)

| This shot | intro-geometry | intro-alpha | intro-shadows | intro-materials | intro-pbr |
|---|---|---|---|---|---|
| D1 | A, E | #33 (black wedge geometry) | #1 shadow volumes as opaque slabs | MT-A | #7 hard black wedges |
| D2 | A | #18/#19 wedge notes | #1 | MT-A | #1/#7 |
| D3 | B | - | - | MT-H (UV stretch) | - |
| D4 | - | #24 vehicle glass | #2 vehicle black skirt | MT-C | #2 car paint flat/black |
| D5 | - | - | #2 vehicle shadow skirt | - | - |
| D6 | - | - | #3 missing ground shadows | - | - |

Classes **absent** in this frame: C (mesh deformation), D (sprite/quad debris - no brown
corona squares), MT-B, MT-F, MT-G. The HUD, minimap, weapon icon and money text are clean.

Note: the intro docs attribute the black masses differently - `intro-geometry`
blames the building PBR material path, `intro-shadows` blames opaque shadow volumes.
A still cannot separate the two: a black-shaded building and an opaque shadow
volume both read as flat pure-black triangles. D5 proves the shadow path is
leaking state in this frame regardless.

## Top 3 fixes

1. **Shadow pass state (D5, D6, likely D1/D2).** Run the `CShadows` passes under the
   three-layer contract (`shadowContractEnable=1`) and verify stencil test + blend
   survive the colour pass. Chain: `shadowContract.cpp:164` (gate),
   `shadowContract.cpp:315/322` (`SP_ShadowDecal` spans around static/stored shadows),
   `statecontract.h:45` `SP_ShadowDecal`, `depthPrepass.cpp:253` (depth-stencil bind),
   `postfx.cpp` INTZ depth-stencil swaps. Discriminator: same camera with the contract
   on/off - the streaks are shadow geometry for certain, so if the slabs vanish it is
   the same leak.
2. **Black building masses (D1, D2).** Give the building PBR path an ambient floor and
   check the texture-bind dedupe. Chain: `buildingPipe.cpp:2376`
   `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR`, `buildingPipe.cpp:447`
   `buildingPipe_uploadSurfProps` (SA ships diffuse=0, so `prelight * surfDiff` can
   collapse to the ambient term only), `buildingPipe.cpp:1286` `buildingPipe_selectPS`,
   `pipelinecommon.cpp` blend/alpha state (:1934-1935, :2095-2098), `[BldDedup]`
   `tex_skips` bind dedupe. Discriminator: log material name + surfProps
   (ambient/diffuse) for the black atomics; force `BUILDING_PS2` at the same corner.
3. **Vehicle body black (D4).** The car is black even on up-facing surfaces that
   should catch sky/sun, with no env lobe. Chain: `vehiclePipe.cpp:1567`
   `vehiclePipe_setupMaterial` (material float4 {amb, 0, diff, prelit}),
   `vehiclePipe.cpp:801` `CCustomCarEnvMapPipeline__PreRenderUpdate` (env frames from
   the camera), `pipeUploadPBR()` c22/c23 (glossiness/specular). Discriminator: log
   c22/c23 and whether s1/s3 are bound for this draw; retest with a light-coloured car
   at the same spot.

## Reading

The frame is one continuous daylight scene on the newest build: lighting and
exposure are fine (road, houses, ped, HUD all read normally), while three
independent systems fail in the same frame - shadow geometry painted opaque,
building-scale polygons solid black, and a vehicle with no material response.
That co-occurrence on one frame is consistent with a shared render-state leak
rather than three unrelated material bugs, and the shadow path (D5) is the most
directly attributable piece of evidence.
