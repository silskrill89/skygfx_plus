# Dec 2026 ShareX survey - explosion-window histogram and class map

Snapshot: 2026-12-23. Source dir
`C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\` (1381 entries: 1084
`gta_sa_*` + 297 other prefixes). System clock is UTC; all times below are
mtime-derived.

Method: the ShareX filename (`gta_sa_<13-char id>.<ext>`) carries **no**
timestamp; the file ID is random and mtime == ctime on every file sampled.
All buckets are therefore `st_mtime` in 10-minute buckets. "Run" = maximal
cluster of `gta_sa_*` files with consecutive gaps <= 20 min.

## 1. Per-date 10-minute histogram (gta_sa_* only, n=1084)

| date | files | jpg | png | first..last (HH:MM:SS) | top 10-min buckets (HH:MM=n) | runs |
|---|---|---|---|---|---|---|
| 12-01 | 7 | 5 | 2 | 09:50:03..12:14:18 | 12:10=4, 09:50=3 | 09:50:03-09:50:42 (3); 12:14:14-12:14:18 (4) |
| 12-04 | 86 | 28 | 58 | 12:42:05..17:53:32 | 14:10=20, 17:50=15, 14:00=12, 14:30=9, 13:50=7, 17:40=7 | 12:42 (1); 13:27:37-13:28:07 (5); 13:54:53-14:32:11 (54); 16:50:00-16:50:37 (4); 17:49:33-17:53:32 (22) |
| 12-05 | 192 | 131 | 61 | 09:28:13..21:25:48 | 09:40=43, 11:40=26, 09:30=25, 16:40=21, 09:20=18, 09:50=16 | 09:28:13-09:52:10 (102); 11:45:24-11:50:49 (34); 16:43:19-16:45:12 (21); 17:36:05-17:36:47 (8); 19:05:35-19:05:41 (3); 19:36:23-19:42:58 (17); 20:49:37-20:57:54 (6); 21:25:48 (1) |
| 12-07 | 9 | 0 | 9 | 05:18:56..07:08:26 | 05:10=6, 07:00=3 | 05:18:56-05:19:45 (6); 07:08:14-07:08:26 (3) |
| 12-10 | 53 | 47 | 6 | 00:10:47..03:50:27 | 03:30=15, 03:40=14, 01:00=6, 00:10=4, 02:40=4, 02:30=3 | 00:10:47-00:10:49 (4); 01:05:45-01:14:36 (8); 01:57:05-01:57:09 (2); 02:38:19-02:48:59 (7); 03:09:52 (1); 03:31:22-03:50:27 (31) |
| 12-11 | 24 | 17 | 7 | 14:28:37..15:22:29 | 14:20=21, 15:20=3 | 14:28:37-14:29:28 (21); 15:22:19-15:22:29 (3) |
| 12-14 | 101 | 93 | 8 | 13:06:37..23:51:26 | 23:40=16, 23:30=15, 18:20=13, 18:30=13, 13:00=12, 23:10=11 | 13:06:37-13:30:40 (20); 18:06:37-18:32:24 (27); 23:16:48-23:51:26 (54) |
| 12-15 | 25 | 18 | 7 | 00:09:47..00:33:53 | 00:10=14, 00:30=8, 00:00=2, 00:20=1 | 00:09:47-00:33:53 (25) |
| 12-17 | 134 | 120 | 14 | 17:22:57..23:50:36 | 20:20=30, 20:30=28, 20:50=24, 23:40=10, 18:20=9, 19:50=7 | 17:22:57-17:22:59 (4); 17:57:12-17:57:38 (2); 18:22:14-18:29:10 (9); 19:55:36-19:56:38 (7); 20:18:03-20:59:03 (91); 22:11:51-22:26:26 (3); 22:46:36-22:59:53 (4); 23:19:58-23:20:03 (2); 23:42:59-23:50:36 (12) |
| 12-18 | 83 | 80 | 3 | 00:15:52..21:02:19 | 01:30=16, 17:50=13, 02:20=7, 01:20=6, 04:40=6, 17:40=5 | 00:15:52-00:16:09 (2); 01:04:49-02:22:12 (42); 03:37:30-03:57:27 (11); 04:48:08-05:04:27 (8); 17:44:44-17:55:55 (18); 21:02:04-21:02:19 (2) |
| 12-19 | 7 | 0 | 7 | 23:23:59..23:37:51 | 23:30=5, 23:20=2 | 23:23:59-23:37:51 (7) |
| 12-20 | 125 | 24 | 101 | 00:46:06..23:50:50 | 19:20=44, 21:10=29, 19:10=11, 01:10=10, 21:40=8, 00:40=7 | 00:46:06-01:19:26 (18); 03:59:18-04:00:12 (4); 06:33:47-06:33:54 (3); 19:17:53-19:47:16 (57); 21:10:22-21:17:50 (29); 21:40:17-21:45:30 (8); 23:46:01-23:50:50 (6) |
| 12-21 | 140 | 10 | 130 | 00:43:48..23:15:19 | 01:40=49, 02:30=39, 00:40=33, 02:20=11, 03:50=1, 14:40=1 | 00:43:48-00:48:01 (33); 01:40:28-01:44:39 (49); 02:28:48-02:31:21 (50); 03:53:52 (1); 14:42:56 (1); 15:09:31 (1); 17:53:30 (1); 21:34:05 (1); 22:24:32 (1); 22:44:59 (1); 23:15:19 (1) |
| 12-22 | 59 | 19 | 40 | 00:03:06..11:35:20 | 11:30=19, 02:20=10, 03:00=8, 03:10=7, 03:50=5, 05:10=5 | 00:03:06-00:23:03 (2); 01:29:50 (1); 02:25:46-02:35:37 (12); 03:01:13-03:14:15 (15); 03:57:14-03:57:40 (5); 05:14:47-05:15:21 (5); 11:30:24-11:35:20 (19) |
| 12-23 | 39 | 18 | 21 | 00:46:41..06:29:10 | 05:10=18, 00:40=11, 01:40=3, 06:20=3, 00:50=2, 05:00=1 | 00:46:41-00:51:35 (13); 01:45:30-01:45:33 (3); 05:09:54-05:15:12 (19); 06:18:45-06:29:10 (4) |

Month-wide: 73 runs total, 27 runs >= 10 files holding 916/1084 files (84.5%).
Top month buckets: 12-21 01:40=49, 12-20 19:20=44, 12-05 09:40=43,
12-21 02:30=39, 12-21 00:40=33, 12-17 20:20=30, 12-20 21:10=29,
12-17 20:30=28, 12-05 11:40=26, 12-05 09:30=25, 12-17 20:50=24,
12-05 16:40=21.

Largest single runs: 12-05 09:28:13-09:52:10 (102), 12-17 20:18:03-20:59:03
(91), 12-14 23:16:48-00:33:53 (79, crosses midnight), 12-20 19:17:53-19:47:16
(57), 12-04 13:54:53-14:32:11 (54), 12-21 02:28:48-02:31:21 (50), 12-21
01:40:28-01:44:39 (49), 12-18 01:04:49-02:22:12 (42), 12-05 11:45:24-11:50:49
(34), 12-21 00:43:48-00:48:01 (33).

Dec 23 detail (the two orchestrator-named bands):
- 05:09:54-05:15:12 = one run, 19 files (15 png, 4 jpg). 05:10 bucket = 18.
- 06:18:45-06:29:10 = one run, 4 files: `gta_sa_CFXaWDcfPn.jpg` 06:18:45,
  `gta_sa_y8qP9Y4nA5.jpg` 06:27:48, `gta_sa_tumoWpL07j.jpg` 06:27:50,
  `gta_sa_otO7hajGd0.jpg` 06:29:10 (all jpg).
- 00:46:41-00:51:35 = 13 files; 01:45:30-01:45:33 = 3 files (separate runs).

Other bucket peaks the orchestrator may treat as runs: 12-21 00:43-00:48 (33),
01:40-01:44 (49), 02:28-02:31 (50) are three separate same-morning fields;
12-20 19:17-19:47 (57) and 21:10-21:17 (29); 12-17 20:18-20:59 (91).

## 2. Class register

The user states ~90% of captures repeat: 0.9 * 1084 = 976 files expected in
repeat classes, ~108 distinct/one-off. Per-class pixel counts are **not**
measured in this lane (only 32 files were read by the orchestrator; 17 distinct
filenames are named below). Counts in the "named" column are named sample
files, not class population.

| code | class (description) | named sample files (mtime) | named | owning lane row(s) in `docs/plans/next-lanes.md` | coverage |
|---|---|---|---|---|---|
| A | black building silhouettes (flat black facades/skyline) | `gta_sa_LHC0UwSC0g.jpg` (12-01 12:14:18; shared with H); 3 unnamed Dec 23 captures at ~05:12:02/06/07 | 1 named + 3 timestamp-only | 10 (M1 black-mass discriminator, line 53), 14 (NIGHT-CRUSH ambient, line 57); adjacent: 34 (TEXDB-MISS flat world material, line 92) | owned (B theme) |
| B | black ground blobs with dithered edges = shadow composite | `gta_sa_eF2jZBNO9m.png` (12-05 21:25:48), `gta_sa_F6b0wktRxK.jpg` (12-23 05:14:13), `gta_sa_5RmHEJUrmz.jpg` (12-23 05:15:12) | 3 | 13 (wire `Shadows_DecalOpacity` into composite, line 56), 24 (pin composite blend SV-CMP, line 77), 22 (ZFUNC save/restore, line 75), 27 (contract A/B, line 80); adjacent 11, 12 (lines 54-55) | owned (D/B themes) |
| C | block-grid mosaic squares/bands over sky/characters | `gta_sa_J9gQGTMFTK.png` (12-23 05:10:48), `gta_sa_p9cakHuEYo.jpg` (12-23 05:12:15), `gta_sa_X8I3siUPK6.png` (12-23 05:12:01), `gta_sa_3EM35nbGei.jpg` (12-23 05:12:31) | 4 | 15 (BLOCK-GRID mosaic bisect, sev 5, line 58) | owned (B theme) |
| D | white/gray overexposed frame | `gta_sa_q03ltsoOtM.png` (12-23 05:11:17), `gta_sa_43mupI1nq2.png` (12-23 05:11:15) | 2 | 31 (WhiteFrame real tonemap input histogram, line 89) | owned (E theme) |
| E | flat colored squares instead of radial corona glows + giant yellow cones/blobs | `gta_sa_cb4hGPWHRW.jpg` (12-23 05:13:17), `gta_sa_N3xcqVYG6R.jpg` (12-23 05:13:15), `gta_sa_CFXaWDcfPn.jpg` (12-23 06:18:45) | 3 | 28 (CORONA-HALO bound s0 raster, line 86), 29 (corona cone bisect A-F, line 87) | owned (E theme) |
| F | black point-light cones under streetlamps | `gta_sa_5ru2fl4jxI.jpg` (12-10 03:50:27) | 1 | 29 (cone bisect, line 87); adjacent 28 (line 86) | owned (E theme) |
| G | magenta/pink palms + ground strips | `gta_sa_otO7hajGd0.jpg` (12-23 06:29:10) | 1 | **none**; nearest unconfirmed candidate 34 (TEXDB-MISS, line 92) | **gap - unowned** |
| H | flat yellow mission markers | `gta_sa_LHC0UwSC0g.jpg` (12-01 12:14:18; shared with A) | 1 (shared) | 28/29 only if markers are corona draws (lines 86-87), unconfirmed | partial / ambiguous |
| I | low FPS 3-34 | none named (cannot be read by this lane) | 0 | **none** in the 40-row queue | **gap - unowned** |
| - | clean control (night lamp with soft radial glow) | `gta_sa_cMWnrSMM96.jpg` (12-23 05:12:11) | 1 | n/a | control |
| - | clean control (mostly normal) | `gta_sa_C9RM2GMoNN.jpg` (12-04 17:53:32) | 1 | n/a | control |

Notes on the named samples:
- All 17 named files exist. Their mtimes agree with the orchestrator times
  within <= 2 s (e.g. `J9gQGTMFTK` 05:10:48 vs "05:10:47"; `p9cakHuEYo`
  05:12:15 vs "05:12:13").
- `cMWnrSMM96.jpg` (clean) sits **inside** the Dec 23 05:09-05:15 run between
  the class C/E frames at 05:12:01/15 and 05:13:15; `C9RM2GMoNN.jpg` (clean)
  sits at the tail of the Dec 4 17:49:33-17:53:32 run.
- `gta_sa_LHC0UwSC0g.jpg` is counted in both A and H (same file).
- Class A's three Dec 23 timestamps (05:12:02, 05:12:06, 05:12:07) match files
  at 05:12:01 (`X8I3siUPK6.png`, named class C), 05:12:04 (`2QIjYzdzN9.png`),
  05:12:08 (`Kegd67t7uJ.jpg`) only by timestamp rounding. Without the file
  names from the read, A/C overlapping on the 05:12:01 file is unresolved.

## 3. Coverage gaps (classes with no owning lane row)

1. **G - magenta/pink palms + ground strips**: no row in the 40-row queue;
   only candidate is row 34 (TEXDB-MISS) if the palms are a missing/raster
   material. Needs a `[NEW]` row or confirmation the foliage shares TEXDB-MISS.
2. **I - low FPS 3-34**: no row; the queue has no performance lane (only
   row 15 is a perf-adjacent bisect and it is class C).
3. **H - flat yellow mission markers**: only derivable if mission markers are
   corona flushes (rows 28/29); no explicit row names markers.
4. **Unnamed reads**: 32 files were read by the orchestrator, 17 distinct
   filenames appear in the dispatch context (15 classed + 2 controls). The
   other 15 reads have no filename in the supplied material, so they cannot be
   placed in a date bucket here.

## 4. File types

Dir totals: 1381 entries = 717 `.png`, 641 `.jpg`, 23 `.mp4`; no other
extensions. `gta_sa_*`: 1084 = 474 `.png` (43.7%) + 610 `.jpg` (56.3%); no
non-image extensions under the `gta_sa_` prefix. Non-image files are all
`.mp4` (23) and carry other prefixes: `python` 6, `GTA_SAS_1987_Installer` 3,
`3dsmax` 2, `OpenCode` 2, `explorer` 1, `launcher` 1, `opencode-desktop` 1,
`waterfox` 1, plus 6 loose-ID `.mp4` (12-05 x3, 12-03 x2, 12-06 x1). Other
prefixes total 297 files including 243 png + 31 jpg (captures from
`3dsmax`, `waterfox`, `OpenCode`, `opencode-desktop`, `Editor`, `explorer`,
etc.) which are outside the `gta_sa_` survey and were not histogrammed.

Pipeline observation for classes: Dec 23 05:09-05:15 run mixes png (15) and
jpg (4); Dec 20/21 runs are png-dominant (101/125, 130/140); Dec 4/5/10/14/17
are jpg-dominant. The extension mix changes by day/run, not by class.

---

objective | Dec ShareX survey: mtime 10-min histogram per day + class register + owning-lane map in `docs/reports/dec-survey-class-map.md` | findings: 1381 entries (1084 `gta_sa_*`: 610 jpg/474 png; 297 other incl. 23 mp4); 73 runs, 27 runs >=10 files hold 916/1084; Dec 23 has separate 05:09:54-05:15:12 (19 files) and 06:18:45-06:29:10 (4 files) runs; 17 named samples all resolved with mtimes; classes G (magenta palms) and I (low FPS) have no lane row, H only via corona rows 28/29, A/B/C/D/E/F map to rows 10/14, 13/22/24/27, 15, 31, 28/29, 29; 15 of 32 reads unnamed in dispatch | file:line evidence: `docs/plans/next-lanes.md:53,57,58,75,77,80,86,87,89,92`; mtimes from `os.stat(...).st_mtime` in `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12` | status: docs written, no code or source changed

Fix type: docs | Duration: 17:04-17:20 UTC | Files: docs/reports/dec-survey-class-map.md
