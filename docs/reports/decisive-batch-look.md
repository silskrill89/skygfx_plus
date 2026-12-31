# Decisive batch look audit + time-of-day reference match (read-only)

Date: 2026-12-27. Scope: read-only visual analysis of the newest ShareX captures + old film-reference
photos vs live logs/INI/timecyc. **Only this file was written** (plus temp contact sheets in
`%TEMP%/opencode/look_*.jpg`); no source/shader/INI edits, no build, no taskkill, no `E:\games` writes.

Evidence sources (all read-only):
- Captures: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_*` (01:41–01:54 = 28 files, pid=4984)
  and 00:50–01:13 samples (pid=15304 full-day run).
- Old refs: `2026-06\gta_sa_*.jpg` + `2026-09\gta_sa_48nxwJm2Vz.jpg`; aggregate ref numbers from
  `docs/reports/tonemap-config-ref-match.md` §1 and `docs/reports/building-sky-consistency.md`.
- Live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (pid=4984, 01:40:36→01:55:41, clock 06:46→16:06,
  79 `[WxHour]`, 364 `[SysDump]`).
- Previous-session rotated log `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-27_014036.log`
  (pid=15304, 23:32:01→01:40:36, 347 `[WxHour]`, 1,346 `[SysDump]`, full 24 h cycle → used for 16–23 h).
- `E:\games\gtasa_skygfx_plus\skygfx.ini` (8,150 B @ 00:14), `data/timecyc.dat` (23 weathers × 8 day rows).
- Method: Python 3 + Pillow 12.2.0 + NumPy 2.2.6; ROI boxes on native 1920×1080 frames; luma = Rec.709 on
  sRGB-coded RGB; saturation = HSV (max−min)/max; R−B = mean R − mean B (warm +, cool −).

Contact sheets viewed (read tool): `look_new0..4.jpg` (all 28 new frames), `look_old_batch.jpg`
(00:54–01:13 sample), `look_ref1.jpg` / `look_ref2.jpg` (old film refs), `v_blz/v_08/v_1147/v_yellow/
v_dark/v_nb.jpg` (full-size), `g_*.jpg` (ROI grids).

---

## 0. Answer in one screen

1. **Day sky regressed hard between the two sessions.** Same `tcSkyTop` values, but rendered sky
   luma/tc ratio fell from **0.74–0.95** (pid=15304, 00:54–01:13 batch) to **0.42–0.52** (pid=4984,
   01:41–01:54 batch), and blue separation collapsed: sky R−B **−19…−55** (new) vs **−37…−90** (old batch)
   vs **−98…−185** (old film refs). The new day sky reads slate-teal-grey, not cerulean.
2. **Building↔sky luma ratio** (target 0.41–0.77): dawn **0.84**, 08:03 **1.10**, 11:47 **1.08–1.18**,
   15:06 **0.76**. Buildings' absolute luma (72–80) is already inside the old-ref facade range (60–88);
   the ratio is broken because the **sky is too dark** (67–78 vs ref 115–130), not because buildings are bright.
3. **Global grade**: new day mean luma 68.8 / p95 92.5 / sat 0.29 / R−B +8.8 vs old day refs 83.8 / 133.1 /
   0.40 / −14.2 → darker highlights, flatter contrast, ~28 % less saturated, warm-cast.
4. **Yellow-prelight artifacts are still visible** in the new batch (08:03, 10:19, 10:44), even though the
   log reports `[BldPrelight] … yellow=0` — yellow verdict branch is unexercised, so the visual is the proof.
5. **Police car (black-stays-black): borderline FAIL at 06:46** — LSPD body reads grey (hood p50 84, door
   luma 81, R−B +17) while its shadow p5 is 13–28. True black cars at other hours stay black (31–47).
6. **Night no-regress: NOT TESTABLE from this batch** — no frame was captured between 22:00 and 05:00
   (earliest clock 06:46; the 08:58–09:06 "dark" frames are tunnel interior, sky band black by geometry).
7. **Time-of-day range from the 7 LA refs** maps cleanly onto existing game hours: warm-hazy dawn
   06:15–07:45, cerulean/deep-blue 10:00–13:45 (+ 15:45–18:45), murky overcast block 14:00–15:45,
   golden-hour amber 19:45–21:15, amber→grey sunset 21:45–22:45, near-black night 23:15–04:45.
   The game has **no royal-blue night** (night top ≈ (17,13,19), B−R ≈ 0) and **no blue hour** → gaps.

---

## 1. Inventory actually inspected

| Set | Window (local) | n | Clock span | Note |
|---|---|---:|---|---|
| New batch (pid=4984, ASI 2,798,080 B @ 01:38) | 01:41:29–01:54:06 | 28 | 06:46 → ~15:1x | `gta_sa_BLZ0pz2h7a.png` … `gta_sa_nbNBIi0Jba.jpg`; 4 no-HUD frames 01:41:29–01:42:37, rest with HUD |
| Old batch (pid=15304, ASI 2,787,328 B @ 23:31) | 00:50:15–01:13:35 | 107 total, 9 sampled | 06:31 → 15:34 | `KFUrX4x7cj`, `dF0o04hS0z`, `LOb812TXbz`, `04A5q4YAE9`, `teIW0TaMlg`, `vYY8UU72m9`, `jMNVGnU4HM`, `cz6gZDOvTu`, `gp3HgHAMs8` |

**Timestamp discrepancy (flag):** the brief says "files newer than 01:40 = `gta_sa_jMNVGnU4HM.jpg` and
later", but `jMNVGnU4HM.jpg` is stamped **01:13:35** (last frame of the old batch). Everything from
01:41:29 on is the new batch and is what was audited frame-by-frame (28 files, all 1920×1080).

---

## 2. Global statistics — new batch vs old refs vs old batch

| Group | n | mean | p5 | p50 | p95 | sat | R−B | sky luma | sky sat | sky R−B |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Old day refs (`tonemap-config-ref-match.md`) | 4 | **83.8** | 23.9 | 83.3 | **133.1** | **0.40** | **−14.2** | **115–130** | **0.57–0.81** | **−98…−185** |
| Old film ref `2026-09/gta_sa_48nxwJm2Vz.jpg` | 1 | 74.3 | 24.0 | 76.9 | 112.6 | 0.23 | +8.8 | 89.6 | 0.16 | −0.6 |
| Old batch day (pid=15304, 06:31–15:34) | 6 | 101.3 | 33.1 | 110.3 | 147.1 | 0.33 | +5.7 | **121.0** (99–134) | 0.52 | −69.7 |
| **New batch dawn 06:46** (`BLZ0pz2h7a`, `lYgWBeAfDu`) | 2 | 135.8 | 46.4 | 155.1 | 187.7 | 0.23 | +19.6 | 158.6 | 0.20 | −10.7 |
| **New batch day 08:03–12:00** | 16 | **68.8** | 33.7 | 71.5 | **92.5** | **0.29** | **+8.8** | **74.2** (53.5–91.7) | **0.39** | **−15.2** |
| New batch tunnel 08:58–09:06 (interior) | 7 | 38.5 | 11.0 | 35.5 | 61.5 | 0.37 | +12.5 | 20.4 (6.1–26.9) | 0.55 | +15.4 |
| New batch 15:1x (`nbNBIi0Jba`) | 1 | 55.4 | 31.5 | 55.5 | 75.2 | 0.28 | +11.3 | 64.6 | 0.31 | −15.6 |

### 2a. The regression, quantified at matched timecycle values

| Shot (clock) | log `tcSkyTop` | tc luma | measured sky RGB | sky luma | ratio | sat | R−B | session |
|---|---|---:|---|---:|---:|---:|---:|---|
| old `04A5q4YAE9` 09:16 | (90,178,255) | 165 | (89,132,136) | 122.8 | **0.74** | 0.40 | −47 | pid=15304 |
| old `teIW0TaMlg` 11:20 | (80,148,244) | 142 | (66,136,154) | 122.4 | **0.86** | 0.58 | −87 | pid=15304 |
| old `vYY8UU72m9` 13:36 | (68,117,210) | 133 | (60,126,150) | 113.7 | **0.86** | 0.60 | −90 | pid=15304 |
| old `KFUrX4x7cj` 06:31 | (90,176,241) | 160 | (71,151,148) | 133.6 | **0.84** | 0.54 | −78 | pid=15304 |
| old `jMNVGnU4HM` 15:34 | (73,101,154) | 104 | (71,106,108) | 99.0 | **0.95** | 0.45 | −37 | pid=15304 |
| new `BqWSqTf1zk` 08:03 | (89,191,254) | 172 | (56,77,75) | 72.0 | **0.42** | 0.36 | −19 | pid=4984 |
| new `nghFha9wtv` 09:57 | (77,153,228) | 152 | (46,85,100) | 77.5 | **0.51** | 0.54 | −54 | pid=4984 |
| new `2yTlN4VQSW` 10:19 | (75,146,225) | 148 | (43,82,98) | 75.0 | **0.51** | 0.56 | −56 | pid=4984 |
| new `nb4fdpnTAc` 10:44 | (~72,133,218) | 140 | (39,75,87) | 68.4 | **0.49** | 0.58 | −48 | pid=4984 |
| new `4b5LlDXoJv` 11:47 | (85,143,246) | 152 | (58,69,79) | 67.5 | **0.44** | 0.33 | −21 | pid=4984 |
| new `XjR1yVAI7X` 12:00 | (~90,146,250) | 156 | — | 72.9 | **0.47** | 0.30 | −23 | pid=4984 |
| new `nbNBIi0Jba` 15:1x | (~95,140,185) | ~134 | (54,72,75) | 64.6 | **0.48** | 0.31 | −16 | pid=4984 |

The timecycle is unchanged; the **post-pipeline multiplier on the sky halved and the blue channel
collapsed toward G** (B ≈ G in every new day frame, e.g. (56,77,75), (58,69,79)).

Candidate deltas observed between the two sessions (evidence only — root cause belongs to a code lane):
- `[Tonemap] VAL` gameplay lines: pid=15304 `bl=0.0200 ct≈1.14–1.16 lift=0.030–0.034`; pid=4984
  `bl=0.0150 ct=1.10–1.12 lift=0.017–0.018` (e.g. log 01:42:34, 01:43:51, 01:44:50).
- `[Overcast] A4 CF tint` does **not** exist in the old log (0 matches) and fires **permanently** in the
  new log at `strength=0.350 gate≤0 cutscene=0` (grep count ~370 lines, all strength 0.350); A1 lines
  carry negative gates and A2 fires only 3× at 01:55. The spec (`building-sky-code-fix.md` §A4) says the
  receipt must be `strength=0.150 gate=1.00` on overcast and "strength=0.350 gate=0.00 everywhere else"
  — i.e. **0.35 tint is active outside overcast in this build**; the old build's unconditional tint
  constant was also 0.35, so this is a suspect, not proof.
- INI changed mid-day at 00:14 (`tonemapBlackLift 0.020→0.015`, `vcsTrails 1→0`), both deliberate this round.

---

## 3. Per-region ROI stats (new batch, native frames)

| Frame (clock) | ROI | box (x0–x1, y0–y1) | luma p50 | p95 | sat | R−B | mean RGB |
|---|---|---|---:|---:|---:|---:|---|
| `BLZ0pz2h7a` (06:46) | sky_top | .10–.45, .03–.20 | 177.4 | 177.9 | **0.05** | −8.6 | (170,179,179) |
| | sky_horizon | .45–.62, .28–.45 | 185.3 | 200.7 | 0.14 | **+27.8** | (194,187,166) |
| | facade (white bldg) | .10–.30, .65–.70 | 150.8 | 163.2 | 0.04 | +4.7 | (153,149,148) |
| | palm foliage | .32–.42, .42–.56 | 150.4 | 180.9 | 0.28 | +43.8 | (161,150,117) |
| | yellow car body | .70–.85, .60–.80 | 106.0 | 108.7 | **0.58** | +78.1 | (120,94,42) |
| | **LSPD hood** | .32–.48, .82–.88 | **84.0** | 111.4 | 0.21 | +17.1 | (88,79,71) |
| | **LSPD door ("PD" panel)** | .12–.25, .80–.90 | **79.8** | 166.8 | 0.20 | +13.6 | (87,80,73) |
| | road | .45–.55, .93–.99 | 138.1 | 160.2 | 0.23 | +26.4 | (120,105,94) |
| `lYgWBeAfDu` (06:47) | sky_top | .05–.35, .03–.20 | 176.9 | 176.9 | 0.26 | −49.0 | (143,180,192) |
| | beige bldg | .72–.90, .55–.72 | 141.7 | 176.2 | 0.34 | **+57.7** | (171,142,113) |
| | **cop hood** | .20–.32, .56–.63 | **73.7** | 139.8 | 0.21 | +16.4 | (83,76,66) |
| | **cop side** | .02–.09, .62–.72 | **93.5** | 96.5 | 0.17 | +16.6 | (98,89,82) |
| | CJ tank (white ref) | .47–.54, .30–.42 | 167.8 | 171.3 | 0.11 | +19.1 | (178,165,159) |
| | tree | .80–.97, .10–.30 | 122.6 | 156.8 | 0.33 | +42.2 | (130,125,87) |
| `BqWSqTf1zk` (08:03) | sky_top | .05–.50, .02–.25 | 82.0 | 83.8 | 0.36 | −18.9 | (56,77,75) |
| | road | .42–.60, .80–.95 | 76.3 | 88.3 | 0.11 | +8.9 | (78,74,69) |
| | car body (charcoal) | .42–.55, .58–.66 | 48.0 | 67.6 | 0.25 | +11.8 | (50,47,38) |
| | wall right | .74–.86, .25–.40 | 77.3 | 97.1 | 0.28 | +20.0 | (81,80,61) |
| | palm foliage | .28–.36, .05–.22 | 46.0 | 79.0 | 0.44 | +8.9 | (43,50,34) |
| | yellow trunk area | .27–.30, .32–.42 | 80.7 | 111.6 | 0.29 | +17.0 | (80,86,63) |
| | sidewalk | .70–.92, .60–.74 | 69.3 | 74.1 | 0.27 | +21.2 | (80,67,58) |
| `2yTlN4VQSW` (10:19) | sky_top | .05–.45, .02–.25 | 75.2 | 75.9 | 0.56 | −55.5 | (43,82,99) |
| | road | .30–.45, .70–.90 | 61.9 | 79.3 | 0.27 | +18.5 | (70,63,51) |
| | hill veg | .60–.72, .20–.32 | 55.3 | 81.8 | 0.44 | +27.6 | (64,60,37) |
| | grass | .55–.75, .42–.50 | 64.8 | 82.4 | 0.27 | +11.2 | (64,68,53) |
| | car body (red Admiral) | .48–.60, .58–.66 | 40.6 | 49.2 | 0.35 | +18.5 | (50,38,31) |
| | **yellow artifact** | .49–.52, .23–.33 | **96.5** | 120.3 | 0.58 | +24.9 | (87,101,62) |
| `nb4fdpnTAc` (10:44) | sky_top | .02–.25, .02–.10 | 69.6 | 70.7 | 0.58 | −47.6 | (39,75,87) |
| | **yellow artifact (big flat area)** | .50–.70, .04–.14 | **119.8** | 121.3 | 0.48 | **+59.1** | (123,121,64) |
| | sand | .20–.35, .25–.45 | 89.4 | 92.6 | 0.23 | +22.1 | (95,89,73) |
| | car body (red Admiral) | .44–.55, .55–.68 | 46.8 | 71.6 | 0.42 | +27.4 | (63,43,36) |
| `4b5LlDXoJv` (11:47) | sky_top | .05–.45, .02–.25 | 74.0 | 76.2 | 0.33 | −21.2 | (58,69,79) |
| | facade white (right) | .60–.70, .32–.48 | 81.6 | 103.0 | 0.19 | +11.1 | (80,80,69) |
| | facade left (brick/white) | .12–.20, .32–.45 | 84.9 | 96.0 | 0.15 | +10.1 | (75,73,65) |
| | road | .70–.95, .72–.92 | 61.8 | 83.4 | 0.31 | +21.2 | (70,63,48) |
| | car (grey sedan) | .30–.45, .62–.74 | 52.5 | 70.3 | 0.15 | +6.0 | (50,48,44) |
| | palm foliage | .63–.73, .14–.28 | 59.2 | 75.8 | 0.29 | **−9.0** | (50,62,59) |
| | billboard face | .14–.38, .08–.18 | 59.1 | 78.9 | 0.25 | +0.6 | (60,60,59) |
| `nghFha9wtv` (09:57) | sky_top | .05–.55, .02–.25 | 77.6 | 78.4 | 0.54 | −53.7 | (46,85,100) |
| | road | .35–.48, .60–.90 | 52.4 | 77.4 | 0.36 | +22.9 | (62,49,39) |
| | veg hill | .75–.95, .22–.36 | 66.6 | 78.1 | 0.50 | −12.6 | (49,68,61) |
| | car (red Admiral) | .44–.58, .58–.66 | 38.7 | 45.5 | 0.32 | +16.6 | (48,37,31) |
| `nbNBIi0Jba` (15:1x) | sky_top | .33–.50, .02–.20 | 73.7 | 82.3 | 0.30 | −21.1 | (54,72,75) |
| | rock right | .68–.90, .10–.35 | 52.5 | 69.3 | 0.28 | +14.5 | (54,53,39) |
| | road | .10–.40, .70–.90 | 63.4 | 75.4 | 0.25 | +16.7 | (67,63,51) |
| | veg grass | .10–.30, .38–.45 | 50.8 | 61.1 | 0.34 | +14.5 | (49,52,35) |
| | car (blue-grey) | .45–.58, .52–.60 | **31.5** | 54.4 | 0.13 | +1.4 | (31,31,29) |

### 3a. Building ↔ sky luma ratio vs target 0.41–0.77

| Frame (clock) | facade luma | sky luma | ratio | verdict |
|---|---:|---:|---:|---|
| `BLZ0pz2h7a` 06:46 (white bldg) | 149.5 | 177.4 (top) / 186.8 (horizon) | **0.84 / 0.80** | slightly high (sun-glow frame), acceptable for dawn |
| `lYgWBeAfDu` 06:47 (beige wall) | 145.7 | 173.3 | **0.84** | slightly high |
| `BqWSqTf1zk` 08:03 (light wall) | 79.1 | 72.0 | **1.10** | **out of band** |
| `4b5LlDXoJv` 11:47 (white facade R / L) | 79.6 / 72.7 | 67.5 | **1.18 / 1.08** | **out of band** |
| `nghFha9wtv` 09:57 (veg-hill analogue) | 63.0 | 77.5 | 0.81 | near band |
| `nbNBIi0Jba` 15:1x (rock face) | 52.3 | 68.4 | **0.76** | in band (top edge) |
| Old refs (target) | 60–88 | 115–148 | **0.41–0.77** | — |

Key point: facade **absolute** luma is already inside the reference range (72–80 vs 60–88). The ratio fails
because the sky is rendered 35–42 % darker than the old refs, not because buildings are too bright.
Any fix that dims buildings further would push facades below the 60 luma ref floor.

---

## 4. Findings (Task A)

### 4.1 Day sky = main visual defect in the newest batch (high confidence)
- Rendered sky/tc-luma ratio 0.42–0.52 (new, 16 day frames) vs 0.74–0.95 (old batch, same timecyc) — the
  same frames' `[WxHour]`/`[SysDump]` values confirm identical `tcSkyTop` (e.g. 08:03 (89,191,254)).
- Rendered sky loses blue dominance entirely: R−B −19…−55 in new day frames; old refs −98…−185; the
  timecycle itself carries −142…−165. Even the sky's saturation peak (0.54–0.58 at 09:57–10:44) is a
  teal (G≈B) hue, not blue (B≫G).
- Dawn 06:46 shows the same failure at high luma: sky_top (170,179,179) sat 0.05 — a neutral grey; the
  timecycle at that moment is (90,191,248).

### 4.2 Day grade flat/dim vs refs (high confidence)
- Global: mean 68.8 vs ref 83.8; p95 92.5 vs 133.1; sat 0.29 vs 0.40; R−B +8.8 vs −14.2.
- Alpine/veg greens are olive-dark: palm ROI (43,50,34)/(50,62,59)/(49,68,61); old refs' greens 0.45–0.55 sat.
- Red Admiral body reads near-black brown (50,38,31) luma 39–41; old ref car paint p95 108–179 (sat 0.52–0.65).
- White reference surfaces are OK: CJ tank 167, sunlit white facade 150–160 → highlights on near-white are
  fine; it is mid-scale sky/veg/road that is dim.

### 4.3 Yellow-prelight artifacts still visible (high confidence, visual)
- `nb4fdpnTAc` (10:44): large flat fluorescent-yellow polygons across the upper third (building silhouette
  + palm trunks), ROI (123,121,64) luma 120 sat 0.48 R−B +59 — stands out ~+40 luma over the sand (89).
- `2yTlN4VQSW` (10:19): yellow patches on hillside/poles/tree tops, ROI (87,101,62) luma 96 sat 0.58.
- `BqWSqTf1zk` (08:03): palm trunks and sign-side structures tinted lime (80,86,63).
- Same class as the old batch (07:41/09:16/11:20 yellow trees) — the `yellowDay` branch in the log never
  fired (`[BldPrelight]` 16/16 `yellow=0`), so this is the visual proof the yellow fix is NOT effective
  in this build; needs the code lane (prelight DN classification), timecyc/INI cannot fix it.

### 4.4 Police car black-stays-black check (borderline FAIL)
- 06:46 `BLZ0pz2h7a`: LSPD hood p50 **84** (p5 27.6, p95 111), door panel p50 **80** (p5 12.8); R−B +14…+17;
  0.54× the ~150 facade and 0.47× the 177 sky → mid-grey, reads silver in the frame (viewed full-size).
- 06:47 `lYgWBeAfDu`: cop hood p50 **74**, side **93.5**, p5 32 — same grey lift.
- Comparison: genuinely dark cars in the same batch stay dark — `nbNBIi0Jba` 15:1x car (31,31,29) luma 31;
  `2yTlN4VQSW` / `nghFha9wtv` Admiral body luma 39–41; `BqWSqTf1zk` car luma 46–48.
- So the LSPD black body is lifted +35–50 luma **only in the 06:46–06:47 dawn frames** (bright low-sun
  ambient + env reflection on horizontal panels; p5 13–28 proves the base paint is black). Verdict:
  black shadow regions are intact, lit horizontal panels lift to grey — needs a dawn-frame re-check after
  the sky/grade fix; not a universal "black becomes grey" failure.

### 4.5 Night frames no-regress vs accepted baseline
- **No night gameplay frames exist in the new batch** (clock 06:46→~15:1x). The seven dark frames
  08:58–09:06 (`oyolDW2Tu7`, `JZv0zvRYuI`, `dcDC4yLh1t`, `ylTbQXwPbG`, `vKGnOJHzYV`, `l3Ol0eubp6`,
  `RoUNxqOZlm`) are tunnel interior: sky band luma 6.1–26.9, whole-frame 32–42, warm lights/walls
  (R−B +12.5), `[SysDump] int=0` and `tcSkyTop=(81,170,237)` — the black is tunnel geometry, not night.
- Accepted night baseline (old `2026-06/gta_sa_*.png` 06-29 21:15–21:34: frame mean luma 1.4–6.4, near
  black) and the night-baseline INI keys (`change-playbook.md` §4.1) are untouched by these frames.
- Live INI currently differs from the accepted night baseline on two keys (deliberate this round):
  `tonemapBlackLift 0.015` (baseline 0.02), `vcsTrails 0` (baseline 1); accepted-baseline keys
  `envMapSize=256, envMapFarClipMult=1.0, ssaoTemporalEnable=0, neoWaterDrops=0, tonemapOperator=0,
  tonemapAutoExposure=0, tonemapMinExposure=0.15, tonemapCurveHighs/Lows=0, tonemapCurveMid=0.5`,
  bloom `0.12/1.8/0.04` are intact.
- **Verdict: UNVERIFIED** — a 22:00–05:00 capture set (same location, HUD on) is required for the night
  no-regress check; log hours 22–05 in the rotated log show `tcSkyTop` (17–34, 13–30, 19–27) and no
  receipt anomalies were introduced by this batch.

### 4.6 Old batch (pid=15304) sampled frames — what changed
- Sky was brighter and bluer (sky luma 99–134, sat 0.45–0.60, R−B −37…−90) but still teal-leaning
  (B≈G in render, e.g. (60,126,150) vs tc (68,117,210)).
- Yellow vegetation bug was massive (whole hillsides lime in `teIW0TaMlg` 11:20 and `vYY8UU72m9` 13:36).
- 07:41 `LOb812TXbz` (weather 3→3 smog) sky luma 97.9, sat 0.22, R−B +7 → neutral grey smog band.

---

## 5. Time-of-day reference matching (Task B)

The 7 LA period photos live in the conversation only (described, not measured). Their extracted range:

| # | Ref | Sky / light signature (described) | Approx target stats |
|---|---|---|---|
| 1 | LA riot street | warm hazy daylight, washed pale sky, salmon/pink facade, orange fire, black smoke | sky luma ~170–190, sat ≤0.15, horizon warm (R−B +20…+40) |
| 2 | Hollywood sign, golden hour | amber/gold lit hills, pale cream-blue sky | sky luma ~140–155, sat 0.45–0.55, R−B +70…+100 (warm top), pale cool bot |
| 3 | Urban Light, night (variant A) | **deep saturated royal-blue sky** (not black), warm-white globes, dark palm silhouettes, cool blue-grey posts | sky luma ~35–50, sat ≥0.75, **B−R ≥ 60** |
| 4 | Urban Light, night (variant B) | near-black sky, same warm lamps | sky luma ≤ 18, bot ≤ 12 |
| 5–7 | Urban Light, daytime | vivid cerulean/deep blue sky, hard sun, white lamps, green palms | sky luma ~110–145, sat 0.65–0.75, **R−B ≤ −110**; green foliage sat ≥0.45 |

The 7 refs span 4 moods + 1 sub-variant: **warm-hazy (1) → hard-noon cerulean (5–7) → golden-hour amber
(2) → deep-blue night / near-black night (3, 4)**. The game's own timecycle already carries all four
in its sky columns; what is missing is (a) the render path delivering the blue (see §4.1), and (b) a
royal-blue night column + blue-hour transition in the data.

### 5.1 Hour → timecycle mapping (log-measured, weather cycle is per-session random)

`[SysDump]` every 30 min; live log (pid=4984) for 06:30–16:06, rotated log (pid=15304) for 16–23 and
00–05. `topL` = Rec.709 luma of `tcSkyTop`. timecyc slot = the `[WxHour] slot=a->b` day-row index
(0=Midnight,1=5AM,2=6AM,3=7AM,4=Midday,5=7PM,6=8PM,7=10PM); `wx` = weather index (0 EXTRASUNNY_LA,
1 SUNNY_LA, 2 EXTRASUNNY_SMOG_LA, 3 SUNNY_SMOG_LA, 4 CLOUDY_LA, 9 FOGGY_SF, 14 SUNNY_COUNTRYSIDE,
15 CLOUDY_COUNTRYSIDE, 16 RAINY_COUNTRYSIDE).

| Clock | live log `wx` | live tcSkyTop → tcSkyBot | live topL | rotated-log top → bot (cross-check) | slot |
|---|---|---|---:|---|---|
| 06:45 | 14/14 | (92,195,254) → (195,149,111) | 177 | (90,190,248)→(190,145,108) luma 173 | 2→3 |
| 07:16–07:44 | 14→2 | (89,202,254)→(159,150,140); (90,197,255)→(128,148,159) | 182 / 178 | (89,202,254)→(162,146,134) | 3→4 |
| 08:45 | 2→0 | (83,176,242) → (81,164,219) | 161 | (88,187,251)→(106,155,187) | 3→4 |
| 09:15–09:45 | 0/0 | (80,165,234)→(65,162,229); (77,156,230)→(60,154,224) | 152 / 145 | (90,178,255)→(120,148,173) | 3→4 |
| 10:14–10:43 | 0/0 | (75,148,225)→(55,146,218); (73,139,221)→(49,138,213) | 138 / 131 | (87,165,252)→(134,157,177); (82,156,247)→(153,174,180) | 3→4 |
| 11:15–11:45 | 0→2 | (75,136,225)→(64,133,199); (84,142,244)→(106,141,185) | 130 / 137 | (80,149,244)→(154,179,178); (79,143,243)→(146,176,176) | 3→4 |
| 12:14–12:44 | 2/2 | (90,146,251)→(127,147,182); (90,144,244)→(124,147,182) | 142 / 140 | (76,134,231)→(113,158,180); (71,122,215)→(60,130,192) | 4→5 |
| 13:14–13:44 | 2/2 | (88,140,234)→(115,144,182); (90,142,230)→(119,147,182) | 136 / 137 | **0/0 (68,117,210)→(36,117,198)** luma 113 | 4→5 |
| 14:15–14:44 | 2→14 | (88,144,220)→(99,146,191); (95,158,216)→(102,157,199) | 138 / 149 | **0→16 (71,107,176)→(44,104,163)**; **(76,89,112)→(61,81,102)** luma 88 | 4→5 |
| 15:15–15:45 | 14→15 | (97,148,184)→(103,147,174); (97,137,174)→(110,139,159) | 140 / 131 | **16→0 (77,89,112)→(61,81,101)** luma 88; (71,107,177)→(44,105,164) | 4→5 |
| 16:06–16:45 | 15→9 | (101,154,212)→(125,158,182) | 147 | 0→4 (82,124,194)→(58,124,183); (111,138,165)→(103,138,161) | 4→5 |
| 17:15–17:45 | — | — | — | 4→1 (109,145,165)→(109,145,161); (80,148,194)→(78,146,179) | 4→5 |
| 18:15–18:44 | — | — | — | 1/1 (69,151,208)→(65,145,185); (72,154,208)→(66,144,183) | 4→5 |
| 19:15 | — | — | — | 1/1 (102,154,175)→(93,137,151) luma 145, R−B −73 | 5→6 |
| **19:45** | — | — | — | 1/1 **(154,151,114)→(142,124,93) luma 149, R−B +40** | 5→6 |
| **20:15–20:45** | — | — | — | 1/1 **(179,149,84)/(177,147,85) → (167,117,65) luma 151/149, sat 0.53, R−B +95/+92** | 6→7 |
| **21:14–21:45** | — | — | — | 1→0 (169,138,85)→(150,106,62); (149,115,84)→(96,72,55) luma 141/120, R−B +84/+65 | 6→7 |
| 22:15–22:45 | — | — | — | 0/0 (118,89,76)→(51,47,49); (85,70,61)→(37,42,44) luma 94/72, R−B +42/+24 | 7→0 |
| 23:15–23:45 | — | — | — | 0→2 (60,54,45)→(33,40,37); (34,30,27)→(20,22,24) luma 55/31 | 7→0 |
| 00:15–04:45 | — | — | — | 2/2–3/3 **(18,13,19)/(17,14,20)/(16,12,15) → (6,6,17)/(9,9,18)/(13,13,22)** luma 12.6–15.8, R−B −3…+2 | 7→0 / 0→1 |
| 05:15–05:44 | — | — | — | 3/3 (34,65,79)→(63,48,37); (70,155,193)→(152,110,68) luma 59→140 | 1→2 |

timecyc.dat rows behind the key values (`data/timecyc.dat`):
- 0 EXTRASUNNY_LA: Midnight top (0,23,24) bot (0,31,32); 6AM (90,205,255)/(200,144,85); Midday
  (68,117,210)/(36,117,199); 7PM (68,117,210)/(36,117,194); 8PM (181,150,84)/(167,108,65); 10PM
  (137,100,84)/(60,50,52).
- 1 SUNNY_LA: Midnight (5,12,15)/(12,14,13); Midday (30,117,210)/(53,162,227); 7PM (74,156,208)/(67,144,182);
  8PM (181,150,84)/(167,118,65); 10PM (172,143,88)/(167,118,65).
- 2 EXTRASUNNY_SMOG_LA: Midnight (19,14,19)/(6,6,17); Midday (90,147,255)/(129,148,182).
- 15 CLOUDY_COUNTRYSIDE: Midday (125,145,151)/(125,145,151). 16 RAINY_COUNTRYSIDE: Midday (80,80,80)/(70,70,70).

### 5.2 Mood → in-game clock window (assignment)

| Ref mood | GTA clock window (best) | timecyc slot / weather at that hour (log) | Log tcSkyTop → tcSkyBot | Current render vs mood | Gap |
|---|---|---|---|---|---|
| **1. Warm hazy day / LA riot** (washed pale sky, salmon facade) | **06:15–07:45** (peak 06:30–07:15) | slot 2→3 (6AM→7AM); w=14 SUNNY_COUNTRYSIDE, then w=2 EXTRASUNNY_SMOG_LA | (90,205,255)→(200,144,85), bot warm peach; live 06:45 (92,195,254)→(195,149,111) | `BLZ0pz2h7a` 06:46: sky (170,179,179) luma 177, horizon (194,187,166) R−B +28, beige bldg (171,142,113) R−B +58 → **mood MATCHES** (washed pale + warm haze) | top is sat 0.05 (pure neutral); facade/sky 0.84 vs 0.41–0.77; no salmon wall (art/texture). Sand/smog daytime 08–13 does not match this mood (too blue/cool). |
| **5–7. Urban Light DAYTIME — hard cerulean/deep blue** | **10:00–13:45** (peak 12:30–13:45, w=0 EXTRASUNNY_LA; live peak 12:15–13:45 w=2) — secondary 15:45–18:45 | slot 3→4 (7AM→Midday) then 4→5 (Midday→7PM); w=0/2/3; 13:15–13:45 w=0 | 10:15 (87,165,252)→(134,157,177); 12:15 (90,146,251)→(127,147,182); 13:15 **(68,117,210)→(36,117,198)** sat 0.68 R−B −142 | New day frames measured sky luma 67–75 (ratio 0.42–0.52), sat 0.30–0.58, **R−B −19…−56** → slate-teal, **mood FAILS** | #1 gap: timecycle is right (−142…−165), post/grade kills it; also "hard sunlight" absent (flat shadows, p95 92) and palms olive-dark. No frame captured 12:15–13:45. |
| *(non-ref) overcast/murky block* | 14:00–15:45 | slot 4→5; rotated w=0→16 RAINY_COUNTRYSIDE (Midday 80,80,80), live w=14→15 CLOUDY_COUNTRYSIDE (Midday 125,145,151) | rotated 14:44–15:14 (76,89,112)/(77,89,112) luma 88 sat 0.32; live 15:15–15:45 (97,148,184)/(97,137,174) | `nbNBIi0Jba` 15:1x sky (54,72,75) luma 65 sat 0.31 → grey murk | weather-driven; neither cerulean nor amber ref; A1 sky-lift gate only reaches >0 at full overcast (live gate ≤0 until 01:55:06). |
| **2. Hollywood sign GOLDEN HOUR** (amber/gold hills, pale cream-blue sky) | **19:45–21:15** (peak 20:00–20:45) | slot 5→6→7 (7PM→8PM→10PM); w=1 SUNNY_LA (w=0 after 21:00) | 19:45 (154,151,114)→(142,124,93); 20:15 **(179,149,84)→(167,117,65)** sat 0.53 R−B +95; 21:14 (169,138,85)→(150,106,62) | **no capture 18:00–06:00 → unverified visually** | data already amber/gold; before 19:15 the sky is still blue (19:15 top 102,154,175 R−B −73) → transition is 30 min; our grade compresses amber (R−B +95 in tc, new-batch grade carries only ~35 % of tc's R−B on blue; unknown on amber). Needs captures 19:15–21:30. |
| *(dusk / sunset)* | 21:45–22:45 | slot 6→7 / 7→0; w=1→0 | (149,115,84)→(96,72,55) → (118,89,76)→(51,47,49) → (85,70,61)→(37,42,44) | no capture | amber fades warm grey; **no blue-hour** (never returns to blue before black). |
| **4. Urban Light NIGHT — near-black** | **23:15–04:45** | slot 7→0 / 0→1; w=0/2/3 (and 1) | (34,30,27)→(20,22,24) → (17–18,13–15,19–20)→(6–13,6–13,17–22) luma 12–16, **R−B −3…+2** | **no capture 22:00–05:00 → unverified**; matches old accepted night refs (mean luma 1.4–6.4) | matches variant B by data; night-baseline keys must stay untouched. |
| **3. Urban Light NIGHT — deep royal-blue** | **none exists** (nearest: 22:45–23:00 warm dark, or 00:00–04:45 black with B−R ≤ 3) | all night weathers | best night top is w=0 Midnight (0,23,24)/(0,31,32) — teal-dark, luma 18, B−R −24; w=2/3 Midnight (19,14,19)/(22,5,12) | **mood FAILS by data** — no royal-blue column anywhere in timecyc.dat | need a night-safe timecyc night-row edit (see §6 #2) + blue-hour hand-off. |

### 5.3 Gap analysis by clock hour (current grade/INI vs refs)

| Hours | What timecycle says | What the new batch renders | Gap vs refs |
|---|---|---|---|
| 06:15–07:45 | cerulean top (90,205,255) + warm peach bot (200,144,85) | pale neutral-warm sky (170,179,179), horizon (194,187,166); luma 158–177; facade 146–150 | **closest to refs**; sky too achromatic (sat 0.05 vs tc 0.65); facade/sky 0.84 (target ≤0.77) |
| 07:45–10:00 | cerulean (89,191,254)→(80,165,234), luma 152–172 | slate-teal (56,77,75)–(46,85,100), luma 72–78, ratio 0.42–0.51; R−B −19…−54 | **sky dim + blue collapse; yellow artifacts (08:03, 10:19); bld/sky 1.10** |
| 10:00–13:45 | deep cerulean→deep blue (68,117,210), luma 113–155, R−B −142…−165 | luma 68–75, sat 0.30–0.58, R−B −21…−56 (10:19–12:00 frames only) | **hard-noon cerulean mood fails**; no frames 12:15–13:45; global sat 0.29 vs 0.40; p95 92 vs 133 |
| 14:00–15:45 | grey overcast (76–97 luma, sat 0.3) — weather 16/15 | luma 65, sat 0.31 (one frame) | murky block, matches weather, not a ref mood; A1 gate only engages at gate→1 |
| 15:45–18:45 | blue recovers (104–140 luma, sat 0.58–0.67, R−B −112…−139) | no frames | unverified — likely same 0.45× collapse as other day hours |
| 19:45–21:15 | amber/gold (149–151 luma, sat 0.52–0.53, R−B +40…+95) | no frames | golden-hour ref unverified |
| 21:45–22:45 | amber→warm grey, no blue hour | no frames | missing blue hour |
| 23:15–04:45 | near-black (luma 13–16, R−B −3…+2) | no frames | ref #4 OK by data; ref #3 royal-blue gap (need top ≈ luma 35–50, B−R ≥ 60) |

### 5.4 Ranked tweaks (night-safe; no GTA settings touched; mod-side only)

Ranked by expected look gain / risk. Items 1–2 are **not INI values** — they are the owners of the
measured gap; listed first because no INI knob recovers 0.45× sky luma + lost blue without side effects.

| # | Change | Type | Expected effect | Night-safe? / risk |
|---:|---|---|---|---|
| 1 | **Find and undo the sky multiplier / blue collapse** introduced between ASI 2,787,328 (23:31) and 2,798,080 (01:38): first diff `[Tonemap] VAL` (bl 0.020→0.015, lift 0.034→0.018, ct 1.14→1.10) and the always-on `[Overcast] A4 CF tint strength=0.350 gate≤0` path; A/B one run each with `%TEMP%` captures at 10:19/11:47/13:30 | code (analysis evidence only) | sky/tc 0.45→0.8–0.9; sky R−B −20→−90; p95 92→115+; fixes both cerulean day and dawn sat 0.05 | Night frames not captured; verify 22–05 after |
| 2 | **Night royal-blue range (timecyc data, Sky top only)**: in `data/timecyc.dat` raise only the Sky-top/ Sky-bot B channel of night rows, e.g. 0 EXTRASUNNY_LA Midnight (0,23,24)→≈(14,30,72), 5AM (0,20,20)→≈(12,26,64); 1 SUNNY_LA Midnight (5,12,15)→≈(14,28,64), 5AM (0,0,7)→≈(10,24,58); 2 EXTRASUNNY_SMOG_LA Midnight (19,14,19)→≈(18,28,64). **Leave Amb/Amb_Obj/Dir untouched** (keeps night building luma, floor, practicals) and keep 8PM/10PM rows as-is except a -5 luma cool shift at 10PM top (137,100,84)→(120,105,130) to give a blue-hour edge 22:15–23:00 | timecycle data | turns 22:45–04:45 from black-with-R≈B into navy/royal blue (top luma 14→~30, B−R ~55–60) while skyBot stays ≤ ~20 luma; moves ref #3 into reach and keeps ref #4 as the pre-midnight half | Night-safe if only Sky top/B changes: no black-floor lift, no lamp/prelight change; must A/B vs old 06-29 night refs (mean luma 1.4–6.4) and `[SysDump] tcAmb` unchanged |
| 3 | **Cerulean daytime chroma via grade**: `ivSaturation 0.020 → 0.25–0.35` (and/or `ivCurves 1.58 → 1.45`) only as an A/B once #1 lands; keep `ivDesaturation=0`, `ivExposure=1.0`, `ivGamma=1.0`, `bloomThreshold=1.8`, `ivBloomIntensity=0.04`, `tonemapOperator=0`, `tonemapAutoExposure=0`, `tonemapMinExposure=0.15`, `tonemapCurve*=0/0/0.5` (accepted night-baseline keys) | INI | +0.05–0.10 global sat; recovers R−B and green foliage/paint chroma in day | **NOT night-neutral** (global) — must check night frames for chroma noise on black; cap ≤0.35 and prefer fixing #1 first |
| 4 | **Dawn sky neutrality**: after #1, if 06:15–07:45 top is still sat <0.15, do not touch timecyc — the cerulean is in weather 14/2 6AM/7AM rows already; the loss is downstream (same owner as #1) | — | ratio 0.84→~0.65 | — |
| 5 | **Overcast block 14:00–15:45**: keep timecyc; let A1/A2 gate engage (verify `gate` reaches ~1.0 and `strength=0.150` on overcast day as specified in `building-sky-code-fix.md` §A4; current log shows strength 0.350 at gate≤0 only, 372 lines) | code/verify | lifts grey sky 88→~105–115 luma, building/sky 1.15→≤1.1 | Day-only gate; night untouched |
| 6 | **Yellow artifacts (08:03, 10:19, 10:44)**: no INI/timecyc lever — prelight DN classification in VS/`setDnParams` (same class as `yellow-bug-residual-fix.md`, `yellowDay` branch never fired) | code | removes fluorescent polygons (luma 120, R−B +59) | Day-only class; verify `[BldPrelight] yellow`>0 fires |
| 7 | **Do NOT**: lower `ambientMult`, `pbrAmbientFloor`, `ambientFloor` to "fix" bld/sky ratio (facades already 72–80 = ref range; would go <60); do not enable `altTimecycEnable=1` (weathers2.dat duplicates the grey weather-16 rows); do not move accepted night-baseline keys | rule | — | — |

Suggested next capture set (for verification): same spot (LSPD/CJ scene), HUD off, at 06:45, 10:20, 11:50,
13:30, 15:15, 18:30, 20:30 (golden), 21:30, 22:45, 23:45, 01:30, 03:30 — covers gold ref #2, both night
refs #3/#4, cerulean #5–7, hazy #1, with 5-minute dwell for weather blend.

---

Fix type: analysis (look + time-of-day reference match) | Duration: ~30 min | Files: docs/reports/decisive-batch-look.md
