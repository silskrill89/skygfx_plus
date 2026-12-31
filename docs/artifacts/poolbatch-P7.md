# Pool batch P7 - capture dissection

Lane: **P7** (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Source directory: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`
(30 `gta_sa_*` files, newest first by mtime).

**Capture analysed:** `gta_sa_pBUfhEjuVG.png` - 7th newest
(`i3mDJw8uX1`, `iURaAtGIxu`, `z1WvcWCvOa`, `OATArotUKf`, `FikA5pBIAm`, `KmIusly4Lk`,
`pBUfhEjuVG`), mtime 2026-12-21 02:31:13, 1,879,335 bytes, 1920x1080 PNG.

Overlay text: `B 12-21 02:27 | T 02:31:11.296 | 26 FPS | F 0 | C 0x0000`
(no in-game clock is printed, so day/night claims are **not** made from this frame).
Scene: residential alley at dusk - two walls, street lamp, road, no ped, no vehicle, no HUD.

No log accompanies this capture, so every code chain below is **static** (source
reading), never a runtime receipt. Tags: **[M]** measured pixels, **[INF]** inference,
**[U]** unverified.

---

## 0. Frame measurements used below [M]

| Metric | Value |
|---|---|
| exact `(2,2,2)` pixels | 5,334 (0.26 % of frame) - 4,753 of them inside D1's wedge |
| luminance histogram | 35.9 % in [16,32), 22.3 % in [32,48), 0.3 % < 8, 1.8 % < 20, 0.02 % > 200 |
| sky top (600-1400, 20-200) | mean (61.8, 117.3, 183.9) |
| sunset glow p99 (600-1400, 550-700) | (255, 167, 146) |
| road foreground (200-900, 900-1060) | mean (33.7, 29.9, 21.4), std (3.74, 3.55, 3.13), mean abs dx 0.19 |
| far road plane (100-700, 640-730) | mean L 40.6, std 13.9 |
| left wall (0-320, 520-740) | mean L 31.1 / 28.7, std 4.6 / 4.3 |
| right wall stone (1520-1900, 700-900) | mean L 29.9, std 4.6 |
| lamp head (1100-1160, 400-460) | mean (178.9, 169.4, 149.6), max 255 |

---

## 1. Defects

| # | Defect | Location | Sev | Measured evidence | Code chain | Status vs ledger | Minimal fix |
|---|---|---|---|---|---|---|---|
| D1 | **Pure-black hard-edged wedge over the left building silhouette** - flat fill, no texture, no alpha falloff | bbox x 380-520, y 377-499 (apex (520,377), widest 87 px at y 437) | **4** | 5,116 px below L 12; 4,753 px **exactly `(2,2,2)`**, fill mean (2.5, 2.4, 2.4) - the grade's black floor, not a lit surface. Neighbouring wall in the same frame is L 31 and the sky is L 131, so this is local, not exposure | Building PBR draw -> `bldBlackReason` (`src/render/buildingPipe.cpp:2670-2686`: tests `notex` / `mat` / `amb`) -> `bldVSColorFloor` (`:2723-2769`, VS colour lower bound) -> `[BldBlack]` receipt; ambient term `bldFloorAmbient` (`:646-668`); texture bind `bldSetTexture` (`:376`) with white fallback `bldWhiteTexture` (`:255-258`) | **STILL-OPEN** - M1 giant world mass family (`docs/reports/black-mass-consolidation.md` §2.1, M1 dominant class; verdict still (a) building PBR zero-output vs (b) opaque stencil volume) | Run the consolidation §4 discriminator on this corner: re-shoot identical camera with `buildingPipe=BUILDING_PS2`, then `stencilShadows=0`, and read `[BldBlack]` (`tex`, `matCol`, `c24`, `rawAmb`, `floored`) + `[ShadowState] bld_shadow_in/out`. Mass gone in A -> fix the PBR material term; gone in B -> apply `SP_ShadowVolume` (`src/render/statecontract.cpp:250-289`). Do not touch the ambient floor first. |
| D2 | **Road/sidewalk foreground is flat and untextured** - no aggregate detail, uniform dark fill across the whole near ground | x 200-900, y 900-1060 (also x 950-1300, y 800-900: std 3.6) | **3** | std (3.74, 3.55, 3.13) around mean (33.7, 29.9, 21.4) -> ~11 % contrast; mean abs horizontal gradient 0.19/px vs 1.14/px on the far road plane in the same frame (6x flatter up close); an asphalt surface at this distance should be the *most* detailed | Building pipe material path `bldSetTexture(material->texture, 0)` (`src/render/buildingPipe.cpp:376`; call sites `:1735`, `:2074`, `:2250`); sampler tuple is never fully set - the low-res sampler guard notes `MIPFILTER` is "the member no site in this file ever set" (`buildingPipe.cpp:276-293`, `bldSamplerGet` `:299-304`) | **STILL-OPEN** - TEX / untextured world material class (`shot-batch-S6.md` D5, `shot-batch-S8.md` D2, `shots-30min-B8.md` D1) | Log texdef name + raster + the live sampler tuple (`MIN/MAG/MIP`, aniso) once per distinct material at this draw; if the tuple is POINT mip or aniso is off, set `D3DTEXF_ANISOTROPIC` + `MaxAnisotropy` for stage 0 in `bldSetTexture`. If a texdb miss is the cause, bind a neutral textured fallback instead of flat grey. |
| D3 | **World is ~4x darker than the sky; whole lower frame sits in the 16-48 luminance band** | full frame below the horizon (ground L 28-41 vs sky L 131) | **2** | 58.2 % of all pixels have L < 48 and 35.9 % have L in [16,32); walls L 29-31, road L 28-34, while the sky is L 131 with a (255,167,146) sunset. No surface in the frame exceeds L 80 except the lamp | `bldFloorAmbient` (`src/render/buildingPipe.cpp:646-668`) + `AmbientFloor` config (`src/skygfx.h:817-819`) read at `src/core/main.cpp:4524-4526` (default 0.10, clamped 0.0-0.2); PBR ambient chain `GetTimecycleAmbientPBR` (`src/render/pipelinecommon.cpp:358-379`) | **STILL-OPEN** - M3 ambient/exposure class (`black-mass-consolidation.md` §2.3; `MASTER-TODO` §2) | Log hour + timecyc slot + raw/floored ambient in one `[PBR-Ambient]` line, then decide. Do **not** raise the floor before D1's discriminator - the consolidation explicitly warns that every ambient fix has already been masked by M1. |
| D4 | **Thin geometry aliases into a moiré dot pattern** (lattice antenna / ironwork) - 1-px lines, no AA | x 110-230, y 140-290 | **1** | 2,310 dark px of 22,400 in the region (10.3 %), alternating single-pixel on/off runs (`#......####.....####...`), i.e. structure at the pixel Nyquist limit | PostFX AA toggle `smaaEnable` (`src/skygfx.h:309`, `:439`; INI read `src/core/main.cpp:4220`; menu `src/core/menu_inject.cpp:118`); texture filtering for the antenna texture in the building pipe | **STILL-OPEN** - aliasing / moiré class (`shot-batch-S7.md` D5, sev 2, flicker-prone) | Confirm `smaaEnable=1` for this run and log whether `DrawSMAA` actually ran for this frame; enable anisotropic filtering on the antenna texture. A single still cannot judge flicker - needs two frames. |
| D5 | **Sunset/sky gradient bands** - visible terraces in the pink-orange glow | y 430-620, full width (measured column x 1000) | **1** | 23 row-to-row steps >= 2 and 5 steps >= 3 luminance units over 190 rows, max step 3.3 at y 525; long flat plateaus (y 500-520 rows: 141.7, 141.7, 142.3, 143.0, 143.3, 144.7 ...) | Colour-filter / tonemap output `CPostEffects::ColourFilter_switch` (`src/render/postfx.cpp:5272`), filter chain `postfx.cpp:5311`, `:5551`, `:5617`; no dither in the grade (vanilla uses a 4x4 dither matrix per `docs/GTA SA Design Document.md:431`) | **STILL-OPEN** - sky tone step / banding class (`shot-batch-S6.md` D8, "partial - cloud/tone class") | Add an ordered 4x4 dither (or blue-noise) of 1/255 amplitude in the colour-filter stage before the 8-bit write. |

---

## 2. Checked and dismissed (not counted as defects)

| Observation | Location | Measured | Why dismissed |
|---|---|---|---|
| Dark sliver flock in the sky | sliver A x 732-978, y 268-279; sliver B x 402-463, y 278-284 | 609 px, mean RGB (34.6, 42.1, 39.0) against surrounding sky (96.1, 135.3, 167.5); 12 rows, 6-103 px per row | Most likely a distant bird flock (normal content), not a sprite bug. No receipt ties it to a pipeline. Would need a second frame at the same camera: animating wings = content, static identical slivers = sprite/billboard scaling bug (`src/render/spriteFlushShield.cpp:789` `SpriteFlushIndexedDraw_hook`). **Unresolved, low value.** |
| Street lamp has no ground pool | lamp head (1100-1160, 400-460) | wall under the lamp L 71.9 vs wall 200 px away L 36.8 -> the lamp *does* light the wall; ground under it L 61 mean | Illumination is present; the missing pool is a lighting-model question, not a proven defect. |
| Right wall darker above, brighter below | x 1400-1900, y 200-450 vs y 700-900 | top mean (36.7, 27.6, 18.7), bottom mean (36.1, 31.7, 24.5) | Two different surfaces (plank fence over stone wall) with a coherent boundary; no black floor, no hard untextured mass. |
| Horizon ground/sky edge | x 930-1180, y ~743 | step from L 150 above to L 69 below | Correct perspective termination of the road plane at the horizon; no missing-world signature (compare `jtuQZNUql1` in the consolidation §2.3). |

---

## 3. Counts

**FIXED-EXPECTED 0 · STILL-OPEN 5 (D1-D5) · NEW 0**

No element of this frame exercises a landed fix (no ped, no vehicle, no shadow decal,
no HUD, and no receipt to check a state contract), so nothing can be FIXED-EXPECTED
here - that is a property of the shot, not evidence that the fixes work.

## 4. Top 3

1. **D1 black wedge (sev 4, STILL-OPEN).** The only pure-black structure in the frame
   (4,753 px exactly `(2,2,2)`) while its neighbours are lit - textbook M1. It is also
   the cheapest M1 specimen in the corpus: one small wedge, one corner, no peds or
   cars in frame to confuse the discriminator. Run the consolidation §4 A/B here.
2. **D2 flat road (sev 3, STILL-OPEN).** 6x less detail up close than at distance in
   the same frame. The sampler-tuple guard comment (`buildingPipe.cpp:276-293`) already
   names the missing lever (`MIPFILTER` never set), so this is a one-line change plus a
   receipt, testable without a discriminator.
3. **D3 ambient darkness (sev 2, STILL-OPEN).** Ground L 28-41 under a L 131 sky.
   Deliberately third: the consolidation §4 says do not touch the ambient floor
   before D1 is decided.
