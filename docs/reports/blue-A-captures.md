# Blue splotch hunt - capture batch A (2026-12, newest 30 `gta_sa_*`)

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, newest 30 `gta_sa_*` by mtime
(2026-12-20 21:12 -> 23:50). All 1920x1080.

Method: HSV over a 480-wide downsample, saturated-blue mask
(`195<=hue<=275`, `S>0.5`, `V>0.2`), 8-connected components (min 20 px), then
per-component width-profile shape classification and a 3-px ring background
contrast sample. Full-res profiles re-measured on the candidate frames.

**Headline:** only **2 frames** carry the real opaque royal-blue cone defect
(hue ~240). Everything else that reads "blue" is either the daylight sky, sky
seen through missing/black geometry, or a faint dark-blue night tint.

---

## Per-frame table (newest first)

`blue%` = fraction of frame in the saturated-blue mask. Hue/S/V are component
means. `class` is my read after visual inspection.

| # | file | mtime | blue% | shape | size (px) | hue | class |
|---|------|-------|-------|-------|-----------|-----|-------|
| 1 | gta_sa_fVfQVsWAvp.jpg | 23:50:50 | 0.00 | - | - | - | no blue |
| 2 | gta_sa_C6RYLP2KF4.png | 23:50:42 | 0.00 | - | - | - | no blue |
| 3 | gta_sa_dUw8jlX5eW.png | 23:48:16 | 2.67 | thin vertical sliver | 8x180 | 205 | sky sliver beside pole + black-geometry frame (see C3) |
| 4 | gta_sa_DT2ZVFbi6L.png | 23:47:50 | 15.63 | wide band / triangle | 1244x224 | 209 | **sky through black geometry** (see C3) |
| 5 | gta_sa_PGuhoYpRq8.png | 23:46:31 | 0.11 | square (cyan) + cone (yellow) | 64x36 + 100x305 | 195 / 61 | **yellow light-cone** + cyan window glass (see C1) |
| 6 | gta_sa_LD001sZuHt.png | 23:46:01 | 0.00 | - | - | - | no blue |
| 7 | gta_sa_TFBi0pHUMw.png | 21:45:30 | 0.02 | tiny top strip | 24x20 | 217 | sky speck, benign |
| 8 | gta_sa_PTYanBlZra.png | 21:45:18 | 2.07 | flat wedge / triangle | 327x259 | 221 | **ambiguous flat-blue wedge** (see C2) |
| 9 | gta_sa_uVIKpvmjmV.jpg | 21:44:19 | 1.53 | top band | 644x76 | 216 | sky, benign |
| 10 | gta_sa_bxyZ7Dvgyu.png | 21:40:57 | 14.60 | top band + bright square | 768x240 | 205 | sky (V 0.96) through translucent tiles, benign |
| 11 | gta_sa_ut8HK1w39h.png | 21:40:42 | 0.00 | - | - | - | no blue |
| 12 | gta_sa_4OsSDe943r.png | 21:40:40 | 0.00 | - | - | - | no blue |
| 13 | gta_sa_d7czO0jzON.jpg | 21:40:25 | 1.91 | blob / triangle | 200x276 | 218 | faint dark-blue night tint, contrast 6-52, benign |
| 14 | gta_sa_CSzG8VVGFT.png | 21:40:17 | 0.31 | blob | 36x60 | 219 | near-invisible (contrast 1-6), benign |
| 15 | gta_sa_mvpGzagyoH.png | 21:17:50 | 15.91 | many patches | - | 214-219 | sky behind translucent square-tile bug, benign |
| 16 | gta_sa_8WLsByjbke.png | 21:17:49 | 15.43 | many patches | - | 213-218 | sky behind translucent square-tile bug, benign |
| 17 | gta_sa_4kbmumoBb4.jpg | 21:16:34 | 0.00 | - | - | - | no blue |
| 18 | gta_sa_0rCFi7hWhn.jpg | 21:16:26 | 0.00 | - | - | - | no blue |
| 19 | gta_sa_xK6VBCIlOr.jpg | 21:16:24 | 11.85 | top cones | - | 206-212 | sky at dusk, benign |
| 20 | gta_sa_r0aspqsKiu.jpg | 21:16:19 | 7.82 | top cone | - | 206-212 | sky at dusk, benign |
| 21 | gta_sa_BMk6dfbf3l.jpg | 21:16:10 | 2.22 | top cone | 464x276 | 210-211 | sky, benign |
| 22 | gta_sa_EBNoOZa4EC.jpg | 21:16:02 | 0.00 | - | - | - | no blue |
| 23 | gta_sa_uX7BivHsdo.jpg | 21:15:54 | 0.00 | - | - | - | no blue |
| 24 | gta_sa_OhW1y4SSNr.jpg | 21:15:42 | 0.00 | - | - | - | no blue |
| 25 | gta_sa_3R1zYnasgl.png | 21:15:08 | 1.38 | top cones | - | 208-213 | sky at dusk, benign |
| 26 | gta_sa_sDqH8Mb875.png | 21:13:58 | 0.10 | **royal-blue cone** | 62x90 | 241 | **BLUE CONE DEFECT** (see C1) |
| 27 | gta_sa_5gMA1xSLZn.png | 21:13:49 | 0.43 | **royal-blue cone** | 120x190 | 240 | **BLUE CONE DEFECT** (see C1) |
| 28 | gta_sa_Tqghvqtit0.png | 21:12:44 | 0.00 | - | - | - | no blue |
| 29 | gta_sa_p0AVz0rXA6.png | 21:12:41 | 0.00 | - | - | - | no blue |
| 30 | gta_sa_Y6ua0n0UnG.png | 21:12:38 | 0.00 | - | - | - | no blue |

Totals: 14 frames with no saturated blue, 12 benign sky / tint frames,
2 royal-blue cone frames, 1 yellow-cone frame, 1 ambiguous flat wedge.

---

## Clustered defect shapes

### C1 - Opaque royal-blue light cone (apex down) - THE defect
The real "blue splotch". A downward-pointing triangle/cone, **hue ~240**
(distinctly bluer-purple than sky at ~210), dark navy fill.

Measured profiles:

| frame | bbox | WxH | width profile | mean RGB | S | V |
|-------|------|-----|---------------|----------|---|---|
| 5gMA1xSLZn | x1097-1216, y265-454 | 120x190 | 114 at top -> 7 at tip (linear taper) | 34,34,73 | 0.53 | 0.29 |
| sDqH8Mb875 | x527-588, y633-722 | 62x90 | 56 at top -> 2 at tip (linear taper) | 46,46,99 | 0.54 | 0.39 |

- **Shape:** clean linear taper, base at top, point at bottom = a projected
  **spot/light cone**, not a square or blob.
- **Opacity:** not a hard opaque fill. `V` climbs monotonically from the base
  (~0.20) to the tip (~0.42) and `S` is ~0.53 throughout, i.e. a **semi-opaque
  additive-ish cone volume** - brightest at the apex (nearest the light), fading
  toward the wide base. It reads solid because the background is near-black.
- **Location:** floating in dark space, in front of / through geometry:
  - `5gMA1xSLZn`: hanging in a black garage/loading-bay opening, above and
    behind the player ped; low brick walls to both sides, a black blob
    (bag/ped) on the right. No vehicle visible in frame.
  - `sDqH8Mb875`: over the concrete wall at mid-left of the player ped, palm
    trees behind; the same frame is also full of large translucent
    yellow/orange square billboards.
- **Same geometry, other colours:** `PGuhoYpRq8` shows the identical cone
  shape at the right screen edge, but **yellow** (hue 61, S 0.96, 100x305,
  V 0.18 -> 0.87 gradient). The cone is a light-volume primitive whose colour
  follows the light source, so the "blue" is one instance of a general
  coloured-cone bug.

Matches the known **"blue cone" qvtvBS82Vz** ("blue/purple opaque cone in
doorway dark") and the **royal-blue triangle** class in
`docs/artifacts/intro-materials-analysis.md` (MT-I: "flat royal-blue triangle
floating over a wall"). The cone is a **light-cone / light-sprite** primitive -
the same family the `[VehLight]` trace logs (see `artifact-attribution.md`,
`vehicle-parity-deltas.md` #6 lens precedence, `light-defects.md`). No vehicle
is on screen in either blue frame, so the light need not be a car headlight; any
light source that emits a cone volume can trigger it.

### C2 - Flat uniform blue wedge (ambiguous)
`PTYanBlZra` (21:45:18): 327x259 wedge, hue 221, S 0.73, **V uniform 0.73**
(no sky-like vertical gradient), straight diagonal roof edge on the left,
vertical edge on the right, mean RGB 50,93,186. Could be sky between the roof
and a black wall, or an untextured royal-blue polygon. Hue sits between sky
(210) and the cone (240). Needs the next capture of the same corner to resolve.

### C3 - Sky through missing/black geometry (false positive)
`DT2ZVFbi6L`, `dUw8jlX5eW`, `xK6VBCIlOr`, `r0aspqsKiu`, `BMk6dfbf3l`,
`3R1zYnasgl`, `uVIKpvmjmV`, `bxyZ7Dvgyu`, `mvpGzagyoH`, `8WLsByjbke`.
Large saturated-blue regions at hue 205-218 with a dark ring are just **daylight
sky** exposed between black untextured buildings, behind palm silhouettes, or
under the translucent square-tile overlay bug. `DT2ZVFbi6L` also shows a
**magenta/pink triangle** at the right (~x1560, y360) - the same untextured
polygon class in a different colour. These are not blue splotches; they are
companions of the black-geometry and tile-overlay bugs.

### C4 - Faint dark-blue night tint (benign)
`d7czO0jzON` (hue 217-218, V 0.31, contrast 6-52) and `CSzG8VVGFT`
(hue 219, V 0.22, contrast 1-6). Barely distinguishable from their background
(<10 RGB levels) - night shading / window tint, not a defect.

---

## 3 most diagnostic images

1. **`gta_sa_5gMA1xSLZn.png` (21:13:49)** - cleanest single witness. An isolated
   royal-blue cone (120x190, hue 240, V 0.29, base->tip brightness gradient)
   floating in a black garage opening with nothing else blue in frame. Best
   image for shape, opacity and "floating, not on geometry" evidence.

2. **`gta_sa_sDqH8Mb875.png` (21:13:58)** - the cone again (62x90, hue 241) this
   time overlapping a lit wall, next to the player; also carries the
   translucent yellow square overlays. Best image for "renders over/through
   geometry" and for seeing the cone against a non-black background.

3. **`gta_sa_PGuhoYpRq8.png` (23:46:31)** - the same cone primitive in
   **yellow** (hue 61, S 0.96, 100x305) at the right edge of the pizza shop,
   plus a cyan window-glass patch and black jagged geometry on the left. Proves
   the defect is a colour-agnostic light-cone volume, not a blue-only texture
   bug - key for narrowing the fix to the cone/light-sprite draw.

---

## Cross-reference

- Known blue cone: `qvtvBS82Vz` - `docs/artifacts/lamp-forwardplus-findings.md`
  ("Blue/purple opaque cone in doorway dark"), `intro-materials-analysis.md`
  MT-I royal-blue triangle.
- `[VehLight]` / lens frames: `docs/artifacts/artifact-attribution.md` (S6-S9
  VehLight trace counts), `docs/plans/vehicle-parity-deltas.md` #6 (lens
  precedence), `docs/artifacts/light-defects.md`.
- Companion bugs visible in these captures (out of scope here): black
  untextured geometry, translucent square-tile overlay, magenta triangle.
