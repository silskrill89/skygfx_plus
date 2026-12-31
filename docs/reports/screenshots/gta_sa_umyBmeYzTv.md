# Screenshot analysis: gta_sa_umyBmeYzTv.png

Source: `C:/Users/aaaaaaaaa/Documents/ShareX/Screenshots/2026-12/gta_sa_umyBmeYzTv.png`
Frame: 1920x1080, GTA SA, third-person camera directly behind CJ.

## Scene / location / time
- **Location**: Ganton, Los Santos (residential street, Grove Street area). Confirmed by the area-name HUD text "Ganton" (bottom right, blue blackletter) and the radar shape bottom left.
- **Time**: in-game clock HUD "10:35", sunny daylight. Sky visible top right is a pale, hazy blue-grey.
- Camera is low and very close behind the player, in a narrow gap between buildings (alley / driveway).

## What renders CORRECTLY
- **HUD**: camera icon (screenshot mode) top right with "14-29" under it, clock "10:35", red health bar, green money "$00001099".
- **Radar**: bottom left, Ganton road layout with N indicator, "BS" and "Cv" street labels, red "R" marker; white road outlines and green blocks correct.
- **Area name** "Ganton" bottom right, correct font and colour.
- **Ped (CJ)**: centre-bottom, back to camera. White tank top with correct fold shading, brown skin with correct shading, dark hair. Proportions and lighting look correct.
- **Ground**: asphalt road, kerb/pavement and lawn on the right, correct textures and plausible shadows (soft dark blobs on the road).
- **Right side of frame**: Ganton houses (tan/cream walls, grey gable roofs), wooden fences, palm trunks and fronds - correct textures and geometry.
- **Sky**: top right, correct (washed-out daylight).

## What renders WRONG

### A1 - Giant black mass, left half of frame
- **Appearance**: Solid, completely black (no texture, no shading gradient) region covering roughly the left 55% of the frame, from the top edge to the bottom edge.
- **Shape / edge**: One long straight edge runs from about (1050, 0) at the top down-left to about (580, 1080), passing just left of CJ's head. It is composed of at least two overlapping planes: a wedge-shaped sliver of the real scene (a garage door / house wall and a distant ped) is visible around x≈780-1000, y≈380-640 between them. A lit grey wall corner is visible above the radar at ≈(430-560, 950-1040).
- **Silhouette resembles**: the near building/wall on the left of the gap and its roofline - i.e. real street geometry at plausible (near-camera) scale.
- **Relative size**: ~half the frame, extends beyond all edges.

### A2 - Black triangle, right of centre
- **Appearance**: Flat, pure black triangle. Apex ≈(1345, 285); base spans ≈(1250, 560) to ≈(1690, 575).
- **Attached to**: mid-distance street, occluding the road and the tan house behind it. A thin grey line runs along its lower-left edge, like a roof trim / gutter edge that *does* render.
- **Silhouette resembles**: a gable roof seen edge-on, or a large tilted wall plane.
- **Relative size**: roughly 400x300 px, about a sixth of the frame width.

### A3 - Thin black diagonal line, top centre
- From ≈(1060, 200) toward ≈(1420, 0) at the frame top. Could be the edge of another black polygon, or a genuine power line. Ambiguous from a single frame.

### A4 - Dark soft blob on the road, ≈(1080-1600, 555-625)
- Blurred, gradient-edged shadow. Most likely a legitimate shadow (palm/roof), not an artifact.

## Classification of each artifact

| Artifact | Class | Reasoning |
|---|---|---|
| A1 | **(b) black shader/texture output** (primary); (c) possible secondary | Uniform pure black with clean, planar, straight edges at a plausible position/scale for a nearby wall/roof. Multiple faces at different depths (the sliver gap) argue for real geometry. (a) is unlikely: garbage vertices give chaotic non-planar spikes and z-fighting speckle. (c) is possible but a bad matrix usually shows smeared/stretched *texture*, not flat black. |
| A2 | **(b) black shader/texture output** | Same flat-black fill, while the roof-trim line at its edge renders grey - so the geometry is placed correctly and only the main face's material output is black. Not (d): alpha/blend failure would show texture through or missing chunks, not a solid black triangle. |
| A3 | undetermined (likely same as A1/A2 if it is a polygon edge) | Too thin to judge; may be a wire. |
| A4 | not an artifact | Soft gradient edge and correct occlusion indicate a real shadow; depth/occlusion looks correct here. |

**Leading hypothesis**: building-pipeline geometry near the camera renders pure black - consistent with a shader output of zero/NaN (SM3.0 NaN renders black) on the building material, rather than broken vertex data or depth corruption. The ped, vehicles-free street, ground and shadows render correctly, so the fault appears material/pipeline-specific, not global.
