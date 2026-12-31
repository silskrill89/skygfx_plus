# Decisive batch artifact audit — newest GTA SA screenshots

- Date: 2026-12-27
- Scope: READ-ONLY visual audit. Only this report + temp contact sheets/crops were written. No source/shader/INI edits, no build, no taskkill, no `E:\games` writes.
- Evidence window: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\`
  - **New run (pid 4984, started 01:40:36): 28 `gta_sa_*` shots, mtime 01:41:29–01:54:06**, all inspected in contact sheets + key frames at full resolution + zoom crops.
  - **Older batch comparison: 60 `gta_sa_*` shots in 00:55–01:13** (108 total 00:50–01:40); 10 sampled and viewed in `dec_old_sample.jpg`.
  - Contact sheets (4x3, viewed): `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\dec_new_1.jpg`, `dec_new_2.jpg`, `dec_new_3.jpg`, `dec_old_sample.jpg`.
- Log evidence: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session 01:40:36–01:55:41, pid 4984; build `DrawSMAA-hoist d0886dd+1`).
  - `skygfx.ini:319` `vcsTrails = 0`; log `[RadOut] path=PS ...` (63 occurrences, **no** `path=VCS`).
  - **23,567** `Radiosity_shader: composite RT bind failed - pass skipped` from 01:41:22 to 01:55:36, each paired with `guardedSetRT: FAULT phase=radiosity_shader_composite_rt` and `...rt_restore` (23,567 each).
  - `[UISkin] radar hook installed` at 01:40:36; `[UISkin] radar draw mode=square ... RT=1FF53630 VP=1920x1080` logged at 01:41:54. HUD code is alive; frames still lose it.
- **Vision note:** this lane CAN view images via `read`; every sheet/crop below was opened and visually inspected.

---

## 1) Verdict table (artifact classes)

| # | Artifact class | Verdict | Evidence frame(s) | Crop saved under `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\` |
|---:|---|---|---|---|
| 1 | HUD / radar missing (P0 radiosity wrong-RT) | **FAIL** — still intermittent | `gta_sa_bsjBmkmr0H.jpg` 01:42:31, `gta_sa_fNLLNGSz1K.jpg` 01:42:37, `gta_sa_e9Sq9TMUSJ.jpg` 01:48:03, `gta_sa_SMfmWWMDgk.jpg` 01:48:06, `gta_sa_Pi0E78bxy9.jpg` 01:48:09, `gta_sa_XjR1yVAI7X.jpg` 01:48:13, `gta_sa_nbNBIi0Jba.jpg` 01:54:06 | `dec_hud_compare.jpg` (present vs 3 missing), `dec_hud_radar_a.jpg`, `dec_hud_radar_b.jpg`, `dec_hud_clock_a.jpg`, `dec_hud_clock_b.jpg` |
| 2 | Grey ghosting / afterimage (VCS veil) | **PASS** for VCS trail veil — old hard grey blocks gone; residual soft smear/translucent overlays remain, see #10 | Old: `gta_sa_JqUB5RGtN4.jpg` 00:55:00, `gta_sa_LOb812TXbz.jpg` 00:55:27, `gta_sa_WyD2kqJ6jV.png` 00:56:05, `gta_sa_vwnfok5ze5.jpg` 00:58:09. New residual: `gta_sa_bsjBmkmr0H.jpg` 01:42:31, `gta_sa_Hg8U6RYlYx.jpg` 01:44:51, `gta_sa_XG6KzOLAA5.jpg` 01:46:22, `gta_sa_d5Qn7dvKZ6.jpg` 01:46:47 | `dec_ghost.jpg`, `dec_ghost_zoom.jpg`, `dec_old_sample.jpg` |
| 3 | Neon-yellow vegetation / poles / hedges | **FAIL** — residual, reduced vs old batch | `gta_sa_2yTlN4VQSW.jpg` 01:46:17, `gta_sa_XG6KzOLAA5.jpg` 01:46:22, `gta_sa_nb4fdpnTAc.jpg` 01:46:46, `gta_sa_d5Qn7dvKZ6.jpg` 01:46:47, `gta_sa_e9Sq9TMUSJ.jpg` 01:48:03 | `dec_yellow.jpg`, `dec_yellow_zoom.jpg` |
| 4 | Water: beige/sand surface, black underwater, shore break | **UNCLEAR** — not exercised in new run | Only distant ocean sliver: `gta_sa_nb4fdpnTAc.jpg` 01:46:46, `gta_sa_d5Qn7dvKZ6.jpg` 01:46:47 (blue strip behind pier). No near-water, underwater or shore-break frame | `dec_water.jpg` |
| 5 | Wire / power-line halos or blocky SSAO around thin geometry | **PASS** — no obvious halo/blocky SSAO in inspected wire frames | `gta_sa_bsjBmkmr0H.jpg` 01:42:31 (overhead wires), `gta_sa_nbNBIi0Jba.jpg` 01:54:06 (distant pylons), `gta_sa_4b5LlDXoJv.jpg` 01:47:48 (sign beams/poles) | `dec_wires.jpg` |
| 6 | Black sky wedges / cloud corruption | **PASS** — none observed | `gta_sa_oyolDW2Tu7.png` 01:44:56 and `gta_sa_vKGnOJHzYV.png` 01:45:02 (black top is tunnel interior/portal, not sky corruption), `gta_sa_nbNBIi0Jba.jpg` 01:54:06 (soft overcast band, no wedges), `gta_sa_BLZ0pz2h7a.png` 01:41:29 (smooth sunset gradient) | `dec_sky.jpg` |
| 7 | Sky-vs-building brightness consistency (building must NOT outshine sky) | **FAIL** — buildings/facades brighter than sky | `gta_sa_XjR1yVAI7X.jpg` 01:48:13, `gta_sa_4b5LlDXoJv.jpg` 01:47:48, `gta_sa_SMfmWWMDgk.jpg` 01:48:06, `gta_sa_e9Sq9TMUSJ.jpg` 01:48:03 | `dec_skybuilding.jpg`, `dec_haze.jpg` |
| 8 | Police car paint (black must stay black, not white-grey) | **FAIL** — black panels lifted to mid-grey/taupe | `gta_sa_BLZ0pz2h7a.png` 01:41:29, `gta_sa_lYgWBeAfDu.jpg` 01:41:43 | `dec_cop.jpg` |
| 9 | Palms / poles light mismatch vs scene | **FAIL** — yellow palms/hedges + pale/cream poles; healthy green palms in some frames proves lighting/asset mismatch | Yellow: `gta_sa_nb4fdpnTAc.jpg` 01:46:46, `gta_sa_d5Qn7dvKZ6.jpg` 01:46:47, `gta_sa_e9Sq9TMUSJ.jpg` 01:48:03. Pale poles/green palms: `gta_sa_4b5LlDXoJv.jpg` 01:47:48, `gta_sa_Pi0E78bxy9.jpg` 01:48:09 | `dec_yellow_zoom.jpg`, `dec_palms.jpg` |
| 10 | Blur / haze washout, crushed blacks, clipping | **FAIL** (haze + blur + crushed blacks); **PASS** for highlight clipping | Haze: `gta_sa_e9Sq9TMUSJ.jpg` 01:48:03, `gta_sa_nbNBIi0Jba.jpg` 01:54:06. Blur: `gta_sa_Hg8U6RYlYx.jpg` 01:44:51, `gta_sa_oyolDW2Tu7.png` 01:44:56, `gta_sa_RoUNxqOZlm.jpg` 01:45:04. Crushed black bars/shadows: `gta_sa_Pi0E78bxy9.jpg` 01:48:09, `gta_sa_XjR1yVAI7X.jpg` 01:48:13, `gta_sa_XG6KzOLAA5.jpg` 01:46:22, `gta_sa_d5Qn7dvKZ6.jpg` 01:46:47, `gta_sa_nbNBIi0Jba.jpg` 01:54:06 | `dec_haze.jpg`, `dec_ghost.jpg`, `dec_blackbars.jpg`, `dec_ghost_zoom.jpg` |

---

## 2) Class notes + measurements

### (1) HUD/radar missing — FAIL (P0 not fixed)
- **7 of 26 gameplay frames (27%) lack the full HUD (radar + money/health/weapon/clock):**
  `bsjBmkmr0H` 01:42:31, `fNLLNGSz1K` 01:42:37, `e9Sq9TMUSJ` 01:48:03, `SMfmWWMDgk` 01:48:06, `Pi0E78bxy9` 01:48:09, `XjR1yVAI7X` 01:48:13, `nbNBIi0Jba` 01:54:06.
- Present in all 19 other gameplay frames (01:44:00–01:47:48 run, incl. tunnels 01:44:56/01:45:04, beach 01:46:46/47, city 01:47:48). The two cutscene frames (`BLZ0pz2h7a`, `lYgWBeAfDu`) correctly have no HUD.
- **Intermittent, not scripted:** HUD is present at 01:47:48, gone 15 s later at 01:48:03–01:48:13, then missing again at 01:54:06; CJ/car visible in normal gameplay, no letterbox. `SMfmWWMDgk` has a ShareX/YouTube overlay top-left yet the game HUD is still completely absent, ruling out a capture crop.
- Heuristic: blue radar-ROI pixel count is 0 on all 7 missing frames and 1,130–24,585 on every present gameplay frame.
- Log corroboration: 23,567 `Radiosity_shader: composite RT bind failed - pass skipped` + paired `guardedSetRT` composite/restore faults (01:41:22–01:55:36). Same radiosity wrong-RT fault family as the known P0; still firing every minute of the new session.

### (2) Grey ghosting / afterimage — PASS for VCS veil; residual soft artifacts
- **Old batch baseline (VCS on):** obvious large translucent grey rectangles/frame-persistence blocks in `JqUB5RGtN4` 00:55:00, `LOb812TXbz` 00:55:27, `WyD2kqJ6jV` 00:56:05, `vwnfok5ze5` 00:58:09.
- **New batch:** config/log confirm `vcsTrails=0` (`skygfx.ini:319`) and `[RadOut] path=PS` only; the hard blocky VCS afterimages are **gone** in all 28 new frames. Verdict: **PASS** for VCS trail removal.
- Residual caveat (not VCS frame-feedback): soft grey haze/overlay patches remain — `bsjBmkmr0H` 01:42:31 (large soft grey patch across sidewalk/road), `Hg8U6RYlYx` 01:44:51 (grey veil + bright wall patch), `XG6KzOLAA5` 01:46:22 (pale translucent shrub cards on cliff), `d5Qn7dvKZ6` 01:46:47 (soft square patch + dark geometric polygon on sand). These are tracked under #10 / shadow corruption rather than as VCS trails.

### (3) Neon-yellow vegetation / poles / hedges — FAIL (residual)
- Visible in `2yTlN4VQSW` 01:46:17 (olive-yellow shrub blobs on hillside right; ~5.2% of upper ROI), `XG6KzOLAA5` 01:46:22 (yellow bush by signs, yellow hillside top-right), `nb4fdpnTAc` 01:46:46 and `d5Qn7dvKZ6` 01:46:47 (palm trunks/fronds, hedge and a whole wall mass bright olive-yellow; ~18.8% of top-band ROI), `e9Sq9TMUSJ` 01:48:03 (upper-left palms and hedges neon yellow).
- Sampled yellow RGB is muted olive-yellow ≈ `(127,127,41)` rather than old-batch saturated lemon, but still reads unmistakably neon against the desaturated scene.
- Reduced vs old sample: old `3XMlodkTDS` 01:07:20 has ~31.8% yellow in the top 600 px; new frames peak ~18.8% in the beach top band.
- Some assets are correctly green in the same run (`4b5LlDXoJv` 01:47:48, `Pi0E78bxy9` 01:48:09), confirming asset/DN-prelight dependent residual, not global color balance.

### (4) Water — UNCLEAR (not exercised)
- New run has **no** near-camera water surface, no underwater shot and no shore-break shot. Only a distant blue ocean strip with white surf lines behind the pier in `nb4fdpnTAc` 01:46:46 / `d5Qn7dvKZ6` 01:46:47 (`dec_water.jpg`), too small/distant to judge beige-sand surface, black underwater or shore break.
- Old sample 00:55–01:13 also contains no usable water close-up. Needs a dedicated water capture (surface + underwater + shore break) before PASS/FAIL.

### (5) Wire/power-line halos or blocky SSAO — PASS
- `bsjBmkmr0H` 01:42:31 top-right overhead wires: thin dark lines, clean against sky; no blocky grey halo around wire quads. Power pole and transformers clean.
- `nbNBIi0Jba` 01:54:06 distant pylons/lines: thin, slight softness only, no rectangular SSAO halo. `4b5LlDXoJv` 01:47:48 overhead sign beams and traffic-light supports: no halo. (`depthPrepassEnable=0` in live INI.)
- Not a stress test: wires are distant/small; no close-up wire against bright sky in this run.

### (6) Black sky wedges / cloud corruption — PASS
- `oyolDW2Tu7` 01:44:56 and `vKGnOJHzYV` 01:45:02: huge black upper region is the tunnel/underpass interior looking toward the lit portal, not a sky wedge; HUD present.
- `nbNBIi0Jba` 01:54:06: soft dark overcast band, no hard black polygons/wedges. `BLZ0pz2h7a` 01:41:29: clean warm gradient sky. No magenta/black cloud corruption seen.

### (7) Sky-vs-building brightness — FAIL
- `XjR1yVAI7X` 01:48:13: pale office block luminance **94.1** (`RGB 97,94,88`) vs sky **68.5** (`RGB 58,71,76`) — building +37% brighter than sky.
- `4b5LlDXoJv` 01:47:48: white building **90.0** vs sky **73.7**; `SMfmWWMDgk` 01:48:06: beige facade **83.9** vs sky **76.4**. `e9Sq9TMUSJ` 01:48:03: light grey buildings (~100) sit against a dark slate-blue sky (~66).
- Visually the daytime sky reads dark/slate while facades are near-white, inverting the expected bright-sky / darker-building relationship (crops `dec_skybuilding.jpg`, `dec_haze.jpg`).

### (8) Police car paint — FAIL
- `BLZ0pz2h7a` 01:41:29: police hood/fender/bumper samples `(89,81,72)`, `(104,94,85)`, `(120,113,105)` — mid-grey/taupe, not black; only grille/interior stay ~`(45,38,33)`. White door/roof ≈ `(196,192,167)`.
- `lYgWBeAfDu` 01:41:43: front fender/bumper samples `(86,77,68)`, `(103,93,84)`, `(83,74,67)` — lifted grey. Officer uniform stays dark (~45-60), so this is car-paint lift, not global exposure.
- Street black cars also read dark grey rather than black (e.g. `Pi0E78bxy9` 01:48:09 body `(38,37,33)` in shade, sunlit panels grey).

### (9) Palms/poles light mismatch — FAIL
- Yellow palms/trunks/hedges listed in #3 are a direct light mismatch: `nb4fdpnTAc` 01:46:46, `d5Qn7dvKZ6` 01:46:47, `e9Sq9TMUSJ` 01:48:03, `XG6KzOLAA5` 01:46:22.
- Streetlight poles and traffic-signal supports render pale cream/near-white against darker sky/road: `4b5LlDXoJv` 01:47:48, `Pi0E78bxy9` 01:48:09, `nbNBIi0Jba` 01:54:06. Healthy green palms in `4b5LlDXoJv` / `Pi0E78bxy9` show the mismatch is per-asset (yellow-baked foliage) plus pale pole shading, not universal foliage tone.

### (10) Blur/haze washout, crushed blacks, clipping — FAIL (haze/blur/blacks), PASS (clipping)
- **Haze washout FAIL:** `e9Sq9TMUSJ` 01:48:03 `p99=100.7`; `SMfmWWMDgk` 01:48:06 `p99=98.3`; `Pi0E78bxy9` 01:48:09 `p99=98.7`; `XjR1yVAI7X` 01:48:13 `p99=97.7`; `nbNBIi0Jba` 01:54:06 `p99=84.7` (all mean 52–66, 0% clipped). Road, car, facade and distance collapse into a flat grey-beige veil (`dec_haze.jpg`).
- **Blur/smear FAIL:** radial road/wall streaking in `Hg8U6RYlYx` 01:44:51, `oyolDW2Tu7` 01:44:56, `vKGnOJHzYV` 01:45:02, `RoUNxqOZlm` 01:45:04; soft grey overlays in `bsjBmkmr0H` 01:42:31, `Hg8U6RYlYx` 01:44:51 (`dec_ghost.jpg`).
- **Crushed blacks / shadow corruption FAIL:** `Pi0E78bxy9` 01:48:09 twin pure-black rectangular strips under rear wheels (sample `(6,6,4)`; 16.1% of wheel ROI <12); `XjR1yVAI7X` 01:48:13 same strips; `XG6KzOLAA5` 01:46:22 twin strips under car; `d5Qn7dvKZ6` 01:46:47 four dark strips + giant dark polygon on sand; `nbNBIi0Jba` 01:54:06 horizontal pure-black strips near cars + blocky dark green shadow smears on cliff (`dec_blackbars.jpg`, `dec_ghost_zoom.jpg`). `oyolDW2Tu7`/`vKGnOJHzYV` tunnel frames have 28.6–32.9% pixels <8 (largely tunnel interior, but very crushed).
- **Clipping PASS:** all 28 new frames clip% ≤0.3% (>250); max 0.3% in `4b5LlDXoJv`; cutscenes 0.0% (p99=207 in `BLZ0pz2h7a`). No highlight blowouts.

---

## 3) Old-batch baseline comparison (00:55–01:13, sample of 10)
- Massive VCS grey rectangular ghosting in 00:55–00:58 (`JqUB5RGtN4`, `LOb812TXbz`, `WyD2kqJ6jV`, `vwnfok5ze5`).
- Much stronger neon-yellow vegetation in `3XMlodkTDS` 01:07:20 and `TQyG3dYDp5` 01:12:06.
- HUD/radar + money + weapon were visible in all sampled old gameplay frames (00:55–01:12), so HUD loss is a new-session/recent regression or intermittent radiosity-RT failure, not an old-batch bug.
- New run improves: VCS blocks eliminated, yellow extent reduced, no wire halos, no sky wedges, no clipping. New/persistent problems: HUD loss, olive-yellow residue, vehicle shadow black bars, sky/building inversion + milky haze, police/dark-paint lift.

---

## 4) Ranked REMAINING issues (top 5)

1. **P0 — HUD/radar intermittently missing (radiosity wrong-RT).** 7/26 gameplay frames: `bsjBmkmr0H` 01:42:31, `fNLLNGSz1K` 01:42:37, `e9Sq9TMUSJ` 01:48:03, `SMfmWWMDgk` 01:48:06, `Pi0E78bxy9` 01:48:09, `XjR1yVAI7X` 01:48:13, `nbNBIi0Jba` 01:54:06. Log: 23,567 radiosity composite/restore RT faults 01:41:22–01:55:36. Must fix RT restore before any visual sign-off.
2. **P1 — Neon-yellow residual on palms/hedges/hillside.** `2yTlN4VQSW` 01:46:17, `XG6KzOLAA5` 01:46:22, `nb4fdpnTAc` 01:46:46, `d5Qn7dvKZ6` 01:46:47, `e9Sq9TMUSJ` 01:48:03; olive-yellow `(127,127,41)`, 5–19% of upper ROI, while nearby palms are green. Day-prelight detector likely not covering all DN/veg atomics.
3. **P1 — Vehicle/prop shadow corruption + crushed blacks.** Twin pure-black strips trailing wheels (`XG6KzOLAA5` 01:46:22, `Pi0E78bxy9` 01:48:09, `XjR1yVAI7X` 01:48:13), four strips + huge dark polygon (`d5Qn7dvKZ6` 01:46:47), horizontal black strips + blocky cliff shadow (`nbNBIi0Jba` 01:54:06). Pure `(6,6,4)` black, 16.1% of ROI <12 in `Pi0E78bxy9`. Not VCS trails — shadow/geometry path.
4. **P1 — Sky/building brightness inversion + milky haze washout.** Buildings outshine sky (`XjR1yVAI7X` 01:48:13: 94.1 vs 68.5; `4b5LlDXoJv` 01:47:48: 90.0 vs 73.7); p99 only 85–101 and flat midtones in 01:48 and 01:54 frames. Daytime looks desaturated grey-beige, not the crisp warm/blue reference.
5. **P2 — Dark-paint lift + motion smear; water still unverified.** Police black panels mid-grey/taupe `(86,77,68)`–`(120,113,105)` (`BLZ0pz2h7a`, `lYgWBeAfDu`); black cars grey. Radial road/wall smear in `Hg8U6RYlYx` 01:44:51 and tunnel frames `oyolDW2Tu7`/`vKGnOJHzYV`/`RoUNxqOZlm`. Water surface/underwater/shore-break untested (only distant sliver in `nb4fdpnTAc`), so water remains an open verification gap.

---

## 5) Best-looking reference frames (keep as target-look candidates)

| Rank | Frame | Why keep | Caveat |
|---:|---|---|---|
| 1 | `gta_sa_BLZ0pz2h7a.png` (01:41:29) | Best golden-hour sky gradient, warm rim light, clean cutscene composition | Police black paint lifted; cutscene has no HUD |
| 2 | `gta_sa_lYgWBeAfDu.jpg` (01:41:43) | Clean character close-up, natural skin/white tank, blue→warm sky gradient | Police car grey; no HUD expected |
| 3 | `gta_sa_4b5LlDXoJv.jpg` (01:47:48) | Best daytime city frame: full HUD, healthy green palms, readable street/vehicles | Pale buildings outshine sky, pale cream poles |
| 4 | `gta_sa_Hg8U6RYlYx.jpg` (01:44:51) | Full HUD, no yellow foliage, clean fences/walls, open highway composition | Grey haze/road smear |
| 5 | `gta_sa_286c0aridZ.jpg` (01:46:29) | Clean HUD, no yellow, readable underpass geometry and cars | Flat grey/beige grade, low contrast |
| 6 | `gta_sa_nbNBIi0Jba.jpg` (01:54:06) | Clean distant power lines/no halos, no yellow, natural mountain road | No HUD, muted washout, black shadow strips/scuffed cliff shadow |

---

Fix type: analysis (decisive batch artifact audit) | Duration: ~30m (contact sheets + full-res views + zoom crops + log cross-check) | Files: docs/reports/decisive-batch-artifacts.md
