# Screenshot analysis: gta_sa_1VEU6nIZkK.jpg

Source: `C:/Users/aaaaaaaaa/Documents/ShareX/Screenshots/2026-12/gta_sa_1VEU6nIZkK.jpg`
Resolution: 1920x1080. Viewed once, read-only.

## Scene / location / time

- GTA San Andreas, third-person on-foot view of CJ on a concrete driveway/sidewalk.
- HUD clock reads **10:55**, clear daylight, day counter icon shows "14-29".
- Radar (bottom-left) is Los Santos street grid (green/white), north indicator "N",
  labels visible: **BS**, **CV**, **R**. Looks like the Grove Street / Idlewood area.
- No visible fog; distant houses on the right are fully lit.

## Renders CORRECTLY

- **HUD**: camera/screenshot icon (top-right), clock 10:55, full red health bar,
  money `$00001099`, radar with compass and street labels.
- **Ped**: CJ is fully correct - white tank top, green bandana, blue jeans, brown
  shoes, brown hair; correct skin tone, correct lighting, clean silhouette, no
  texture or vertex artifacts.
- **Ground/architecture**: concrete texture on the driveway is correct; the house
  on the left (door, windows, stone base wall, potted plant, trash can), the low
  stone wall and fence at top-right, grass lawn, shrubs, and the distant houses
  on the right all render with correct textures and lighting.
- **Sky**: pale/overcast strip visible at the top-left, consistent with the scene.
- *Notable absence*: CJ has **no visible contact shadow** on the ground.

## Renders WRONG

### Artifact A - solid black wedge, upper centre-right

- **Appearance**: opaque flat black polygon, no texture, no lighting gradient,
  perfectly straight edges. A wedge/trapezoid: slanted left edge from about
  (840, 0) down to (760, 130), bottom edge running right to about (1410, 95),
  right edge back up to the frame top around (1440, 0).
- **Size**: roughly 680 px wide (~35 % of frame width) and ~130 px tall
  (~12 % of frame height).
- **Silhouette resembles**: the gable/roof plane or wall of the house behind the
  low wall and fence - i.e. it reads as a real building surface, not random
  vertices.
- **Attached to**: the building geometry behind the stone wall at top-right;
  it occludes that area correctly (it is in the right depth order), it just draws black.

### Artifact B - dithered black blotch on the ground

- **Appearance**: large irregular dark mass with ragged, speckled edges. It is
  **not fully opaque**: concrete texture shows through the stipple holes, and the
  edge is a noisy dither/alpha fringe rather than a clean polygon or clean penumbra.
  The interior has streaks and holes like a badly sampled shadow mask.
- **Size/position**: from the left frame edge (x = 0) to about x = 700 at its
  widest, from y ~180 down to y ~760, with scattered speckles reaching y ~830.
  Covers roughly a third of the ground area visible in frame.
- **Silhouette resembles**: the projected shadow of a palm tree / large plant or
  of the nearby building - but blown up and dithered, not a clean tree shadow.
- **Attached to**: the ground plane only; it is unrelated to CJ (who casts no
  shadow at all), which points at the shadow pass rather than at world geometry.

## Classification

| Artifact | Primary class | Reasoning |
|---|---|---|
| A - black wedge | **(b) black shader/texture output** | Solid flat black with clean geometric edges and correct depth ordering means real geometry is being rasterised but its shader/texture returns black (missing texture or a shader path writing 0). Garbage vertex data (a) would usually give broken/jagged topology, and a bad-matrix stretched triangle (c) would typically be much larger and cross the frame with a needle shape. The straight, plausible roof/wall silhouette fits a building drawing black. Secondary possibility: (c), since one edge is a very long thin triangle. |
| B - ground blotch | **(d) alpha/blend/colour-state corruption** | The concrete is visible through the speckle holes, so it is a blended/dithered pass, not an opaque surface. The ragged stipple fringe and streaky interior are characteristic of a shadow/alpha-tested texture drawn with a wrong blend state, wrong alpha test or wrong texture sampling - not of bad vertices. (e) depth/occlusion corruption is a secondary possibility if the pattern comes from shadow-map depth acne; but the shape is a coherent projected blob, so blend/alpha state is the better fit. |

**Overall read**: the ped and HUD are healthy; the world has one black-shaded
surface (A) and one corrupted shadow-like blended decal (B), plus CJ's own shadow
is missing - so the shadow/blend path is the prime suspect, with a separate
missing-texture/shader-black issue for A.
