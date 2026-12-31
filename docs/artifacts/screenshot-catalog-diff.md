# Screenshot Catalog DIFF — 2026-12 (San Andreas)

Follow-up to `screenshot-catalog-2026-12.md`. Written 2026-12-20 by the CATALOG DIFF lane.
Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` captures.

Method: full directory listing with mtimes, then every cataloged file and every new file
re-opened individually and re-checked against its catalog row. Catalog rows are append-only:
stale entries are corrected here with dated notes, never deleted or rewritten.

---

## 1. New files since the catalog

The catalog covered captures from **2026-12-18 21:02** through **2026-12-20 04:00**.
Everything after 04:00 is new (mtime is authoritative; ShareX names are hashes):

- **25 new `gta_sa_*` captures**, in two sessions:
  - **06:30-06:33** (build `B 12-20 06:30`) — 3 files
  - **19:16-19:21** (build `B 12-20 19:16`) — 22 files

New files:

```
2026-12-20 06:33  gta_sa_2Fms5lbeJG.png   gta_sa_8LvCbVhT1y.png   gta_sa_VZ2gWGYTtF.jpg
2026-12-20 19:17  gta_sa_j3cMUEVyVI.png
2026-12-20 19:18  gta_sa_M6HXSpSSwA.jpg   gta_sa_Voi7807u8G.jpg   gta_sa_VssOLzcXDr.jpg
                  gta_sa_Y6kzc1pcOZ.jpg   gta_sa_cK75TieY8W.jpg   gta_sa_jgAuxA91sw.jpg
                  gta_sa_ngxOBYvKxn.jpg
2026-12-20 19:19  gta_sa_GubzWJ7Big.png   gta_sa_Ov49KyWvZM.png   gta_sa_lSYOMBkxnq.png
2026-12-20 19:20  gta_sa_1V2Mg1CSa3.png   gta_sa_3F0Z8dFFfo.png   gta_sa_JL72AXFW4T.png
                  gta_sa_MXpgRpFMLy.png   gta_sa_fQQ7FTBcON.png   gta_sa_fz3dldtizl.png
                  gta_sa_oIBIWTk2fn.png   gta_sa_ogB3hAu6TJ.png   gta_sa_tt92f8LRbr.jpg
                  gta_sa_wpryxwsoKi.png
2026-12-20 19:21  gta_sa_8Y5YvAkup5.png
```

Note: the new captures carry the **debug overlay** in the top-left
(`B <build> | T <time> | <n> FPS | F <frame> | C <code>`), which the catalog's 30-row set
almost entirely lacked. This matters for the "FPS counter missing" class below.

---

## 2. Re-verification of the existing catalog (30 rows + 2 appendix)

All 32 entries re-opened. Result: **31 confirmed as written, 1 minor correction.**
No defect class or severity was found to be wrong.

| Catalog row | File | Re-check result (2026-12-20) |
|---|---|---|
| 1-4 | qPjWMyuvol, qOxXNQeIk2, 4O3juLSmlI, 4DxxQOoEB1 | Confirmed. Patchy black ground-shadow blotches, HUD ok, no overlay. Sev 4 stands. |
| 5 | bZIFnGw7fH | **CORRECTION (2026-12-20):** scene is **dusk**, not night — blue sky with an orange horizon is visible. Defect ("buildings fully black/unlit, no HUD") and Sev 4 unchanged. |
| 6 | npyTfpC8il | Confirmed: ~100% black, streetlight only, no HUD, top-left garbage strip. Sev 5. |
| 7 | f97gtzrhVT | Confirmed: black building masses, sky sliver, no HUD. Sev 4. |
| 8-9 | 5GOJTA5YcM, bKzwHBjz3F | Confirmed: mint-white untextured car frames, black wedges, no HUD. Sev 5 / 4. |
| 10-11 | dk7u8xK7Rx, ZPBen6RlEh | Confirmed: paint banding (yellow→white), washed-out cars, no HUD. Sev 3 / 3. |
| 12-14 | zJ634uJb3C, SGO64ERZjY, 4P19UGBF5c | Confirmed: black rect + blown glow on ceiling light; 4P19UGBF5c only minor smudge. Sev 3 / 3 / 2. |
| 15-20 | GMvwTUHAcu, cseL5A3HcQ, KxDOhGNnBp, lJBbHUYxzX, SoJJrY6INs, 1VEU6nIZkK | Confirmed: black wedges, yellow flat vegetation, patchy ground shadows. Sev 5 / 4 / 5 / 4 / 4 / 4. |
| 21-24 | LtT1fVC7rx, umyBmeYzTv, 51pNHyll7R, 5KG4Gj2gzZ | Confirmed: near-black frames, streaked palm alpha. Sev 5 / 4 / 4 / 5. |
| 25-30 | UM6bHRo4o4, wlOszTPzWc, tYmjyb6fl4, u9XI1XHHCJ, IVyRw5pAyx, TCJKAGD808 | Confirmed as written. |
| appx | XHM6QSk5c6 | Confirmed: very dark interior, **yellow triangle over TV/head**, HUD partial. Sev 4. |
| appx | V9jRqVfwDE | Confirmed: overlay `B 12-18 05:02 … 35 FPS … C 0xA75C9`; black blob bottom-right, black tree shapes top. Sev 3. |

Stale-class check:
- "FPS counter missing (29/30)" was accurate **for the cataloged set**, but is **stale as a live
  defect**: the debug overlay is present in all 25 new captures (8-204 FPS). Treat it as
  fixed/temporary, not recurring.
- "HUD missing (10)" and the light-fixture / paint-banding classes did **not** reappear in the
  new set (0/25 each).

---

## 3. DELTA table (25 new files)

Severity: 1 = cosmetic, 5 = scene unreadable. "Matches" = earlier defect it repeats.

| New file | mtime | Defect seen | Class | Sev | Matches earlier defect |
|---|---|---|---|---|---|
| 2Fms5lbeJG | 06:33 | Bright yellow triangle over doorway/head, interior otherwise clean (92 FPS) | Yellow cone/triangle billboard | 3 | **Recurring** — XHM6QSk5c6 (yellow triangle over TV/head) |
| 8LvCbVhT1y | 06:30 | Black wedges cover ~70% of frame, Ganton (8 FPS) | Black untextured geometry | 5 | **Recurring** — catalog rows 15/17/26/27 |
| VZ2gWGYTtF | 06:33 | Yellow cone over character's head, interior (66 FPS) | Yellow cone/triangle billboard | 2 | **Recurring** — XHM6QSk5c6 |
| j3cMUEVyVI | 19:17 | Yellow cone over doorway, dim interior (154 FPS) | Yellow cone/triangle billboard | 2 | **Recurring** |
| M6HXSpSSwA | 19:18 | Yellow triangle over doorway (162 FPS) | Yellow cone/triangle billboard | 2 | **Recurring** |
| Voi7807u8G | 19:18 | Same yellow triangle (148 FPS) | Yellow cone/triangle billboard | 2 | **Recurring** |
| VssOLzcXDr | 19:18 | Same (194 FPS) | Yellow cone/triangle billboard | 2 | **Recurring** |
| Y6kzc1pcOZ | 19:18 | Same (148 FPS) | Yellow cone/triangle billboard | 2 | **Recurring** |
| cK75TieY8W | 19:18 | Same (178 FPS) | Yellow cone/triangle billboard | 2 | **Recurring** |
| jgAuxA91sw | 19:18 | Same (204 FPS) | Yellow cone/triangle billboard | 2 | **Recurring** |
| ngxOBYvKxn | 19:18 | Same (146 FPS) | Yellow cone/triangle billboard | 2 | **Recurring** |
| GubzWJ7Big | 19:19 | Giant black wedge masses over centre of frame (42 FPS) | Black untextured geometry | 4 | **Recurring** |
| Ov49KyWvZM | 19:19 | Black wedge masses ~half frame (23 FPS) | Black untextured geometry | 4 | **Recurring** |
| lSYOMBkxnq | 19:19 | Black wedges + dark overlay (31 FPS) | Black untextured geometry | 4 | **Recurring** |
| 1V2Mg1CSa3 | 19:20 | Black untextured car bodies, flat-yellow trees (80 FPS) | Black geometry + missing texture | 4 | **Recurring** — rows 16/19 |
| 3F0Z8dFFfo | 19:20 | Near-black frame, HUD only, faint red dot (84 FPS) | Whole-scene black | 5 | **Recurring** — rows 21/24/25/30 |
| JL72AXFW4T | 19:20 | Almost fully black, HUD only (70 FPS) | Whole-scene black | 5 | **Recurring** |
| MXpgRpFMLy | 19:20 | Black building masses, flat-yellow vegetation (48 FPS) | Black geometry + missing texture | 4 | **Recurring** |
| fQQ7FTBcON | 19:20 | Black car bodies, flat-yellow trees (78 FPS) | Black geometry + missing texture | 4 | **Recurring** |
| fz3dldtizl | 19:20 | Flat-yellow ground/lawn patch, black mass on right (60 FPS) | Missing/wrong texture | 3 | **Recurring** — rows 16/19 |
| oIBIWTk2fn | 19:20 | Flat-yellow vegetation, black wedge building (74 FPS) | Black geometry + missing texture | 4 | **Recurring** |
| ogB3hAu6TJ | 19:20 | Huge black car-body wedge over centre (64 FPS) | Black untextured geometry | 5 | **Recurring** |
| tt92f8LRbr | 19:20 | Black car-body mass, open door (74 FPS) | Black untextured geometry | 4 | **Recurring** |
| wpryxwsoKi | 19:20 | Only a black wedge top-right; rest of scene renders fine (74 FPS) | Black untextured geometry | 3 | **Recurring** (mildest case) |
| 8Y5YvAkup5 | 19:21 | Almost entirely black, HUD only + tiny grey quad (68 FPS) | Whole-scene black | 5 | **Recurring** |

**No NEW defect class appeared in the delta.** Every new file maps to an existing class.

New-set class counts (25 files, multi-label):
- Black untextured geometry (wedges / black car bodies): **12**
- Yellow cone/triangle billboard artifact: **10**
- Missing/wrong texture (flat yellow vegetation/ground): **5**
- Whole-scene black / near-black: **3**
- HUD missing: 0 · FPS overlay missing: 0 · Ground shadow blotches: 0 · Light-fixture artifact: 0 · Paint banding: 0

---

## 4. Recurring vs one-off classes (fix priority)

Recurring = seen in captures from **more than one date/session cluster**. Sessions in the data:
Dec 18 21:02 · Dec 19 23:23-37 · Dec 20 00:46 · Dec 20 01:17-19 · Dec 20 03:59-04:00 ·
Dec 20 06:30-33 · Dec 20 19:16-21.

| Rank | Class | Sessions it appears in | Verdict |
|---|---|---|---|
| 1 | **Black untextured geometry** (building/car wedges, triangles) | all 7 clusters | **RECURRING — top fix priority** |
| 2 | **Whole-scene black / unlit** (night, interior, or occlusion) | 5+ clusters (Dec 18 21:02, Dec 19 23:23-37, Dec 20 01:19, Dec 20 19:20) | **RECURRING** (likely downstream of #1 + lighting) |
| 3 | **Yellow cone/triangle billboard artifact** | Dec 18 21:02, Dec 20 00:46, Dec 20 06:33, Dec 20 19:17-21 | **RECURRING** — dominant artifact in interiors now |
| 4 | **Missing/wrong texture** (flat yellow vegetation/ground) | Dec 20 00:46, Dec 20 19:20 | **RECURRING** |
| 5 | Ground shadow blotches (patchy black fields) | Dec 20 00:46, Dec 20 03:59-04:00 | Recurring but narrow (2 clusters, one evening) |
| 6 | Light-fixture artifact (black rect + blown glow) | Dec 20 01:17 only | One-off (single session, 3 shots) |
| 7 | Car paint banding / washed-out lighting | Dec 20 01:17-18 only | One-off |
| 8 | HUD missing entirely | Dec 20 01:17-19 only (not in new set) | One-off / session-specific |
| 9 | FPS overlay missing | catalog only — **present in all new captures** | Not recurring; consider fixed |

Fix-lane note: classes 1-4 persist across every evening of captures and still reproduce
after the 12-20 rebuilds (`B 12-20 06:30` and `B 12-20 19:16`), so the latest build has not
touched them. The yellow cone is cheap to isolate (10/25 new files, interior scenes only) and
is a good first triage target; the black-wedge geometry is the highest-impact one.
