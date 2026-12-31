# Shots-30min B6 - gta_sa_Z0FUI2jFgy.png

Lane B6. Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_Z0FUI2jFgy.png`
(00:46:22 capture, 6th newest of the last-30-min batch). Read at full resolution;
ambiguous regions cropped in temp (`b6_car_boost` = 3x contrast, `b6_left_zoom`,
`b6_window`, `b6_road_br`, `b6_minimap`) and re-inspected. Nothing in the project
tree was modified except this file.

## Image facts

| Fact | Value |
|---|---|
| Resolution | 1920x1080 PNG |
| Capture | 00:46:22.081, 84 FPS |
| Build stamp | `B 12-21 00:37` (debug overlay, top-left) |
| Overlay flags | `F 0 \| C 0x0000` (no feature flags, no ImGui menu) |
| Game clock | 07:40, morning, clear sky |
| Scene | Street T-junction by the coast: dark-blue sedan (plate `MV87 SCH`) stopped on asphalt, white/glass buildings + palm + arch monument across a strip of sea at left, open road at right |
| Sun | Low east light (07:40); left buildings lit, right side in the black mass |

## Defect table

Severity 1-10 (10 = worst). "Black quad" = the flat (2,2,2) polygon.

| # | Sev | Defect | Location / measured evidence | Suspect code chain |
|---|-----|--------|------------------------------|--------------------|
| D1 | 10 | **Giant opaque black quad fills the upper-right of the frame** | 593,216 px = **28.6 %** of frame in one connected component, bbox (520,0)-(1916,952). Interior is a **single colour (2,2,2)** - 16,800/16,800 sampled pixels identical, 1 unique colour, no texture, no gradient. Left edge is a perfect line `x = 1479 - 1.217*y`; bottom edge `y = 0.23*x + 351`; the two edges intersect at a quad corner **~ (862, 507)** (hidden behind the car roof) => reads as ONE planar quad, 2 corners off-screen. Drawn **behind** the car and behind the road (both render over it), **over** the sky, HUD renders on top. Hard 1-2 px edge (row 300: sky (84,134,169) at x=1106 -> (2,2,2) at x=1114, no blend ramp) | If world geometry: building PBR material path `buildingPipe.cpp` `buildingPipe_selectPS` (:1035) / `buildingPipe_uploadSurfProps` (:257, ambient-only collapse documented :248-255); `[BldDedup] tex_skips` bind-dedupe in `pipelinecommon.cpp`. If shadow volume: contract off (`shadowContractEnable=0`, install skipped `shadowContract.cpp:475-477`), CShadows hooks `shadowContract.cpp:489-492`, z-fail state probe `pipelinecommon.cpp:2317-2325`. If a billboard/light card: pinned blend `pipelinecommon.cpp:2095-2102`, `statecontract.cpp:213-238` |
| D2 | 8 | **Vehicle shadow drawn as a hard black skirt on the road** | Pure (2,2,2) decal under/left of the car spanning x≈520-1110, y≈768-930 (>550 px left of the car body), wrapping the tyres; edges polygonal, no alpha falloff. Same RGB as D1 | `CShadows::RenderStoredShadows` (0x70A960, hooked `shadowContract.cpp:489-492`) under disabled contract; `SP_ShadowDecal` profile `statecontract.cpp:213-238` (blend SRCALPHA/INVSRCALPHA, ZFUNC ALWAYS); vehicle PBR state block `vehiclePipe.cpp` |
| D3 | 7 | **Car body almost unlit / crushed to near-black** | Paint (7,7,12) @(900,640), (7,7,10) @(1150,760), rear panel (15,14,15); only roof highlight (50,48,46) and window interior (43,39,35) survive. Whole silhouette reads black against the road | Vehicle PBR: `vehiclePipe.cpp:1261-1271` (vertex-alpha material), `:2822` (`VehShaders_IsGlassTexture`), `:1469` (dual-pass gate); IBL/env stage s3 |
| D4 | 5 | **Palm canopy near-black, no leaf detail** | Canopy mean (40,58,65), max (92,136,165) (trunk only); crown reads as a black cut-out against the sky | Foliage/tree-alpha path (`TreeAlpha_Upload`); `buildingPipe.cpp:411` per alpha lane |
| D5 | 3 | Floating tan/black fragment in the sky (uncertain) | ~36x34 px at bbox (694-730, 400-434): left half (2,2,2), right half tan (150,138,113), no support geometry, sits above the hill | Stray atomic / LOD seam (geometry class B); may be a real distant structure - needs same-camera daylight re-shoot |
| D6 | 2 | Sea strip flat and featureless (known water class, not new) | 95 px band y≈432-530 at left, gradient (85,117,139)->(97,130,152), no waves, no horizon seam detail | Cross-ref `intro-water-analysis.md` #1-#4 (`Water_Parallax.hlsl`, `waterPipe.cpp`) |

Defect count: **6** (D1-D4 counted, D5 uncertain, D6 known-class cross-reference).
Dominant defect: D1.

## Top 3 fixes

1. **Kill the giant black quad (D1).** It is one planar quad with a uniform (2,2,2)
   fill, so first classify it: re-shoot the same corner with `buildingPipe = PS2`
   (force `BUILDING_PS2`). If it disappears it is the building PBR material path
   (`buildingPipe_uploadSurfProps` ambient collapse at `buildingPipe.cpp:248-257`,
   or the `tex_skips` dedupe binding a stale/null raster); if it survives, turn on
   `shadowContractEnable=1` and check whether the stencil/blend contract removes it
   (`shadowContract.cpp:475-477`, `statecontract.cpp:213-238`). A `SP_ShadowDecal`
   black source with SRCALPHA/INVSRCALPHA explains a black slab exactly; an opaque
   material write explains the uniform (2,2,2).
2. **Fix the stored-shadow decal (D2).** Enable the three-layer contract so
   `CShadows::RenderStoredShadows` gets `SP_ShadowDecal` (blend SRCALPHA/INVSRCALPHA,
   ZFUNC ALWAYS, AT off, CULL NONE), and confirm the vehicle PBR pass restores
   ZWRITE/blend before it. Expected: the skirt becomes a soft alpha decal on the
   ground instead of a solid polygon.
3. **Restore vehicle paint response (D3).** The body is (7,7,12) with a single roof
   highlight - the env/IBL term is effectively 0 on most faces (`normalBuf`,
   `iblTex` stage s3). Check `vehiclePipe.cpp:1261-1271` vertex alpha and the glass
   split at `:2822`/`:1469` before touching the INI.

## Known-class matches (`docs/artifacts/intro-*.md`)

| This frame | Known class | Document |
|---|---|---|
| D1 black quad | MT-A "Black / untextured world material" (#1); geometry class A "oversized pure-black building mass / wedge"; shadow class 1 "shadow volumes render as opaque black slabs" | `intro-materials-analysis.md`, `intro-geometry-analysis.md`, `intro-shadows-analysis.md` |
| D2 black skirt | Shadow class 2 "vehicle shadows drawn as a solid black skirt around the car, not on the ground" | `intro-shadows-analysis.md` |
| D3 dark car | MT-C "vehicle material split: painted panels correct, hood/roof/glass black" (#3); lighting #3 "vehicle paint corruption" | `intro-materials-analysis.md`, `intro-lighting-analysis.md` |
| D4 palm | MT-D "vegetation streaked/smeared" (#5); lighting #5 "black spiky blobs on vegetation" | `intro-materials-analysis.md`, `intro-lighting-analysis.md` |
| D5 fragment | Geometry class B "stray/floating polygon fragment" | `intro-geometry-analysis.md` |
| D6 sea | Water #1-#4 (blotchy, no reflection, no foam, hard horizon) | `intro-water-analysis.md` |

New vs the known catalogue: the black slab here is a clean **single planar quad**
(corner measurable at ~(862,507)), which is stronger evidence for a quad/plane draw
(billboard, card, plane) than for a building box - worth carrying into the
D1 classification test.

## Checked and NOT counted as defects

- Minimap, clock `07:40`, money `$00000419`, weapon icon: correct (radar shows the
  T-junction, green strip and water in the normal SA palette - it also confirms the
  blue band at left is sea, not a broken plane).
- Left buildings, lamp posts, arch monument, kerb and lane markings: lit and intact.
- HUD text renders correctly on top of the black quad (so the quad is pre-HUD).

## Limits

One still cannot prove which atom produced D1. The uniform (2,2,2) fill, the exact
quad corners and the draw order (behind car/road, over sky) are the discriminators.
Next lane: log material name + `surfaceProps.ambient/diffuse` for the atomics in
that screen region, and capture the same corner with the PBR building pipe forced
off and with `shadowContractEnable=1`.
