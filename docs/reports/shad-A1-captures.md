# SH-A1 — Shadow defect catalogue: newest 20 `gta_sa_*` captures

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, last 20 files by mtime
(2026-12-20 21:16 → 23:50). Read-only inspection; no other files touched.

Classes used: **A** too-dark shadow · **B** grey/black splotch extending randomly ·
**C** shadow not blending / alpha (hard opaque edges, sawtooth, stencil residue) ·
**D** misplaced/shifted shadow · **E** missing shadow · **F** shadow acne.
Severity: critical / high / medium / low.

## Per-image catalogue

| # | Image (mtime) | Defects seen | Region | Sev. | One-line hypothesis |
|---|---------------|--------------|--------|------|---------------------|
| 1 | fVfQVsWAvp.jpg (23:50) | C | horizontal band along wall at mid-height and around ped: red/white/brown checkerboard blocks; wall face near-black | high | Stencil mask residue: shadow-volume fragments drawn with garbage colour/blend instead of mask-only |
| 2 | C6RYLP2KF4.png (23:50) | C | band of red/white/dark blocks circling ped across walls and ground | high | Same stencil residue pattern; mask texture/bit state left over between passes |
| 3 | dUw8jlX5eW.png (23:48) | A, B, D(susp.) | black blob around sedan spreading onto road; long pitch-black diagonal bands across road; buildings at both edges fully black | critical | Opaque shadow fill (no alpha) + projected volume stretched far from caster; possibly stale projection matrix |
| 4 | DT2ZVFbi6L.png (23:47) | A, C | sky filled with blue and black rectangles; car under-shadow near-black | critical | Mask/stencil residue rendered to backbuffer with wrong clear colour (blue) and no blend; depth write on |
| 5 | PGuhoYpRq8.png (23:46) | A, C | huge black triangle over ground/fence at left, sawtooth top edge | high | Shadow-volume cap filled opaque; jagged edge = per-triangle silhouette without smoothing |
| 6 | LD001sZuHt.png (23:46) | A, C | black jagged wedges bottom-left / bottom-centre; black mass behind van at left | medium | Opaque shadow polygon leaking past its caster; blend disabled or dst=zero |
| 7 | TFBi0pHUMw.png (21:45) | A, C | single giant black polygon covering right half of frame; black blob under car | critical | Cleanest example of shadow volume drawn fully opaque with hard straight edges |
| 8 | PTYanBlZra.png (21:45) | E (low conf.) | whole scene very dark; ped and palms cast nothing readable | low | Ambient too low rather than shadow bug; possible missing dynamic shadow for peds |
| 9 | uVIKpvmjmV.jpg (21:44) | — | none clear | — | Clean frame |
| 10 | bxyZ7Dvgyu.png (21:40) | A, C | large black trapezoid at right over tree/building | high | Opaque shadow volume past caster; no depth/clip against sky-side geometry |
| 11 | ut8HK1w39h.png (21:40) | A, C | black ped silhouettes behind police car; black hood; black region under yellow car | high | Shadow volume applied to actors too (ped fully black); shadow over-lit car surfaces |
| 12 | 4OsSDe943r.png (21:40) | A | same scene: black hood/underside, dark ped | medium | Same as #11, one frame later |
| 13 | d7czO0jzON.jpg (21:40) | — | interior close-up | — | Clean |
| 14 | CSzG8VVGFT.png (21:40) | E (low conf.) | airport interior; no contact shadows | low | Interior has no cast shadows at all; may be expected |
| 15 | mvpGzagyoH.png (21:17) | B | whole screen tiled with translucent grey squares, darker toward ground | critical | Shadow/decal texture projected with broken UV scale, tiled across screen; mask not clamped |
| 16 | 8WLsByjbke.png (21:17) | B | same full-screen grey block mosaic, 2 s earlier | critical | Same as #15 |
| 17 | 4kbmumoBb4.jpg (21:16) | A, B, C | black staircase mass around car on road; black jagged wedge bottom-right | high | Shadow rendered as opaque blocky rectangles (low-res mask upscaled?) extending well beyond caster |
| 18 | 0rCFi7hWhn.jpg (21:16) | A, C | car entirely black; black jagged polygon top-left; black triangle at right edge | high | Vehicle surface inside shadow volume turned pure black; volume polygon leaking into frame |
| 19 | xK6VBCIlOr.jpg (21:16) | C | black jagged band along top of both walls at the underpass | medium | Shadow polygon strip along geometry edge; overpass interior dark but plausible |
| 20 | r0aspqsKiu.jpg (21:16) | A, B | two cars as pure-black silhouettes; black blob extending right onto sidewalk | critical | Opaque shadow covering cars + splotch far from caster |

## Counts per class

| Class | Images | Notes |
|-------|--------|-------|
| A too-dark shadow | 12 | #3,4,5,6,7,10,11,12,17,18,20 (+#1 wall) |
| B splotch extending randomly | 5 | #3,15,16,17,20 |
| C not blending / stencil residue | 11 | #1,2,3,4,5,6,7,10,11,17,18,19 |
| D misplaced/shifted | 1 (suspected) | #3 only |
| E missing shadow | 2 (low conf.) | #8, #14 |
| F shadow acne | 0 | none observed on lit surfaces |

## Ranking by frequency × severity

Weights: critical 3, high 2, medium 1, low 0.5.

1. **C — not blending / stencil residue** (~25): 11 images, the dominant class; residue can even carry garbage colours (red/white in #1-2, blue/black in #4).
2. **A — too-dark shadow** (~24): 12 images; nearly always co-occurs with C, i.e. the same pass drawn opaque.
3. **B — splotch extending randomly** (~15): only 5 images but every one is critical; includes 2 full-screen mosaics.
4. **D misplaced/shifted** (~1) and **E missing** (~1): rare and low-confidence.
5. **F acne** (0): nothing observed in this batch.

Working conclusion: A+C are one defect family (shadow drawn with blending off / wrong mask). B is a separate UV/projection defect. D/E/F are not evidenced here.

## 3 most diagnostic images

1. **TFBi0pHUMw.png** (#7) — one huge, hard-edged opaque black polygon; isolates the blend/mask failure from every other effect.
2. **mvpGzagyoH.png** (#15) — full-screen regular block tiling; isolates the projection/UV-scale failure (B).
3. **dUw8jlX5eW.png** (#3) — combines opaque blob (A), out-of-place splotch (B) and over-long projected bands (D); best single frame for checking whether A/B/D share one root cause.

Secondary: **fVfQVsWAvp.jpg** (#1) is the best evidence that residue keeps stale colour/bit state (red/white blocks).

## Caveats

- Judgement made from downscaled captures; exact world positions are not measurable here.
- #8, #14 and #19 are ambiguous: dark/interior scenes where "missing" may just be the game's ambient level.
- Separately from shadows, many daytime shots (10:00-10:19) look far too dark, and several actors/props render pure black; this may be an ambient/lighting defect rather than a shadow defect and deserves its own lane.
