# Race R28 — Original Route Packs (P1, data-only)

## Scope

Lane R28 (P1) per `docs/plans/mcla-sa-definitive-edition-plan.md` §5, §9 P1 R28 row, §11.
Data-only lane on SA's map: expanded **airport**, **off-road**, **stadium**, **freeway**, and
**4-city (LS / SF / LV / RC) championship** route packs.

**Write scope honored (new data files + docs only):**
- `race_packs/base/races/<24 new>.race`
- `race_packs/base/routes/<24 new>.route`
- `race_packs/base/README.md` (R01 section intact; appended R28 section)
- `docs/reports/race-R28-route-packs.md` (this report)

Not touched: `src/race/*` (R01 owns), `race_packs/base/classes.ini` and `series.ini` (R18 owns),
the 3 R01 sample races/routes (`ls_downtown_sprint`, `ls_stadium_circuit`, `ls_airport_tt`,
preserved unchanged), vcxproj, any source/build/INI file. No parser/code changes.

Pack totals after R28: **27 `.race` + 27 `.route`** files (loader caps 64 / 64).

## New race / route table (24)

All routes use parser-valid kinds (`0=ring` start, `1=arrow`/`2=gate` intermediate, `3=finish`
final), `version=1`, matching `n=<rows>`, sequential row indices, radius 6–14 m, `laps=0` for
non-circuit and `laps>=1` for circuits, class masks using only `classes.ini` letters (D/C/B/A/S).

| Race id (file = route id) | Pack | Mode | Territory | class_mask | Entries | Laps | Cps | Series hint | Unlock |
|---|---|---|---|---|---|---|---|---|---|
| ls_airport_runway_tt | airport | timetrial | airport | C\|B\|A | 1 | 0 | 8 | airport_club | ls_done |
| ls_airport_gate_sprint | airport | sprint | airport | D\|C\|B | 4 | 0 | 10 | airport_club | ls_done |
| sf_airport_bay_circuit | airport | circuit | san_fierro | C\|B\|A | 4 | 3 | 10 | airport_club | ls_done |
| lv_airport_drag_sprint | airport | sprint | las_venturas | B\|A\|S | 2 | 0 | 7 | airport_club | ls_done |
| rc_countryside_dirt_sprint | off-road | sprint | countryside | D\|C\|B | 4 | 0 | 12 | offroad_club | tier:1 |
| flint_hill_climb_tt | off-road | timetrial | countryside | D\|C\|B\|A | 1 | 0 | 10 | offroad_club | tier:1 |
| bone_desert_offroad_circuit | off-road | circuit | desert | D\|C\|B | 4 | 2 | 12 | offroad_club | tier:1 |
| tierra_robada_quarry_sprint | off-road | sprint | desert | D\|C\|B | 3 | 0 | 10 | offroad_club | tier:1 |
| ls_stadium_oval_tt | stadium | timetrial | stadium | D\|C\|B\|A | 1 | 0 | 10 | stadium_club | ls_done |
| ls_stadium_infield_sprint | stadium | sprint | stadium | D\|C | 4 | 0 | 10 | stadium_club | ls_done |
| ls_stadium_outer_circuit | stadium | circuit | stadium | D\|C\|B | 4 | 3 | 10 | stadium_club | ls_done |
| ls_stadium_reverse_sprint | stadium | sprint | stadium | B\|A | 2 | 0 | 8 | stadium_club | ls_done |
| ls_freeway_loop_circuit | freeway | circuit | los_santos | C\|B\|A | 4 | 2 | 14 | freeway_club | tier:1 |
| lv_strip_freeway_ptp | freeway | pointtopoint | las_venturas | B\|A\|S | 4 | 0 | 14 | freeway_club | tier:3 |
| sf_bay_freeway_sprint | freeway | sprint | san_fierro | C\|B\|A | 4 | 0 | 12 | freeway_club | tier:2 |
| ls_rc_freeway_ptp | freeway | pointtopoint | countryside | D\|C\|B | 4 | 0 | 17 | freeway_club | tier:1 |
| champ_ls_hood_sprint | championship | sprint | los_santos | D\|C\|B | 4 | 0 | 12 | four_cities_championship | tier:4 |
| champ_ls_eastside_circuit | championship | circuit | los_santos | C\|B\|A | 4 | 2 | 12 | four_cities_championship | tier:4 |
| champ_sf_docks_sprint | championship | sprint | san_fierro | C\|B\|A | 4 | 0 | 12 | four_cities_championship | tier:4 |
| champ_sf_hills_circuit | championship | circuit | san_fierro | B\|A | 4 | 2 | 11 | four_cities_championship | tier:4 |
| champ_lv_strip_sprint | championship | sprint | las_venturas | B\|A\|S | 4 | 0 | 12 | four_cities_championship | tier:4 |
| champ_lv_desert_ring | championship | circuit | las_venturas | A\|S | 4 | 2 | 12 | four_cities_championship | tier:4 |
| champ_rc_town_ptp | championship | pointtopoint | countryside | D\|C\|B | 4 | 0 | 16 | four_cities_championship | tier:4 |
| champ_rc_lake_circuit | championship | circuit | countryside | D\|C\|B | 4 | 2 | 12 | four_cities_championship | tier:4 |

Aggregate: 24 new routes, 273 checkpoints (avg 11.4, max 17 ≤ 64), 82 grid entries
(max 4/race ≤ 16), modes used: sprint / circuit / timetrial / pointtopoint only.

## Series grouping R18 should add to `series.ini`

R28 references 5 series ids not yet present in `series.ini` (R18 owns that file; left untouched).
Suggested blocks (all event ids exist and match the new races; `four_cities_championship` has
8 events ≤ `RACE_MAX_SERIES_EVENTS=16`):

```ini
[series.airport_club]
title=Airport Club Series
requires=ls_done
events=ls_airport_runway_tt,ls_airport_gate_sprint,sf_airport_bay_circuit,lv_airport_drag_sprint
boss=lv_airport_drag_sprint
points=10,6,4,2
[next]
tier=countryside_desert

[series.stadium_club]
title=Stadium Club Series
requires=ls_done
events=ls_stadium_oval_tt,ls_stadium_infield_sprint,ls_stadium_outer_circuit,ls_stadium_reverse_sprint
boss=ls_stadium_outer_circuit
points=10,6,4,2
[next]
tier=countryside_desert

[series.offroad_club]
title=Countryside Off-Road Series
requires=tier:1
events=rc_countryside_dirt_sprint,flint_hill_climb_tt,bone_desert_offroad_circuit,tierra_robada_quarry_sprint
boss=tierra_robada_quarry_sprint
points=10,6,4,2
[next]
tier=san_fierro

[series.freeway_club]
title=Freeway Run Series
requires=tier:1
events=ls_freeway_loop_circuit,ls_rc_freeway_ptp,sf_bay_freeway_sprint,lv_strip_freeway_ptp
boss=lv_strip_freeway_ptp
points=10,6,4,2
[next]
tier=las_venturas

[series.four_cities_championship]
title=Four-Cities Championship
requires=tier:4
events=champ_ls_hood_sprint,champ_ls_eastside_circuit,champ_sf_docks_sprint,champ_sf_hills_circuit,champ_lv_strip_sprint,champ_lv_desert_ring,champ_rc_town_ptp,champ_rc_lake_circuit
boss=champ_lv_desert_ring
points=10,6,4,2
[next]
tier=endgame
```

Notes for R18: `ls_club`/`sf_club` existing entries were left as-is; `four_cities_championship`
is the near-endgame series (tier 4 done + endgame condition per §5.7/§6 — gate logic lives in
R18/R20/R21, not in race data). `unlock=tier:4` on championship races is an authored gate hint
only; the parser stores it as an opaque string.

## UNVERIFIED coordinate note

**All R28 coordinates are UNVERIFIED until drive-tested.** They are original-authored
approximations on SA's map (not copied from Rockstar/MCLA/beta data). Airport races use the
LS/SF/LV airport areas (LS airport anchored on R01's sample coords around `1960,-2250,13.5`);
off-road races use Red County / Flint County / Bone County / Tierra Robada; stadium races are
anchored on the LS stadium area (`2850,-1820,10.8`); freeway races follow approximate city
freeway rings/corridors; championship legs approximate LS, SF, LV and Red County districts.
Z is an approximate ground level and radii are conservative trigger volumes (6–14 m). No
coordinate is claimed road-accurate; driveable review is still required (plan §5.8).

## Validation / hardening pass

Temp Python checker (not committed; `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\r28_check.py`)
re-implements the `race_data.cpp` grammar/caps read-only: comment stripping, key=value/row
parsing, `version=1`, `n=` match, ordered row indices, kind 0–3, finish present, ≥2 rows,
radius 0<r≤500, parser coord bounds, line ≤512, file <64 KB, ASCII, safe ids/filenames/paths,
required race fields, mode whitelist, class_mask chars + letters cross-checked against
`classes.ini`, entry parse/bounds/count ≤16, circuit laps≥1 / non-circuit laps=0, route ref
canonical `routes/<id>.route` resolved to a loaded valid route, duplicate id/file checks,
pack caps ≤64, and stricter SA plausibility bounds (x/y ±3000, z −50..600, radius ≤50,
step distance ≥1 m, headings −360..360). It also asserts the 3 R01 samples still load.

Command:
```text
python C:/Users/aaaaaaaaa/AppData/Local/Temp/opencode/r28_check.py
```

Output (verbatim):
```text
=== R28 route/race pack validator (mirrors src/race/race_data.cpp grammar/caps) ===
classes.ini parsed classes: ['A', 'B', 'C', 'D', 'S'] = 5
series.ini parsed series: ['ls_club', 'sf_club'] = 2
discovered race files: 27  route files: 27
valid routes: 27 / 27
valid races: 27 / 27
new R28 races: 24
  ... (24 per-race lines: mode/territory/mask/laps/entries/cps/closure/series/unlock) ...
new route checkpoints total: 273 (avg 11.4/route, cap 64)
new race grid entries total: 82 (max per race 4, cap 16)
series referenced by new races not yet in series.ini (pending R18): ['airport_club', 'four_cities_championship', 'freeway_club', 'offroad_club', 'stadium_club']
checks run: 1718  errors: 0  warnings: 1
--- warnings ---
WARN ls_downtown_sprint.race: [pre-existing R01 sample] entry 0 is 130 m from route start
RESULT: PASS
```

Result: **PASS**, 1718 checks, 0 errors. The single warning is on the pre-existing R01 sample
`ls_downtown_sprint.race` (entry 130 m from first checkpoint), which R28 was instructed not to
modify — flagged for R01/R02 owner only, not an R28 regression. Note: `classes.ini` and
`series.ini` contain pre-existing non-ASCII bytes; untouched by R28.

## Build status

**Skipped** — data-only lane; `race_data.cpp` is not yet wired into the build (R02 vcxproj
integration pending, R04 runtime wiring). No source/build/INI edits made, no game launch /
`--fastest` run performed or required for R28. Runtime `[Race] data load` receipt will only
appear once R02/R04 land.

Fix type: race-data | Duration: 2026-12-25T19:01:52Z-2026-12-25T19:03:30Z | Files: race_packs/base/races/*.race (24 new; R01 samples unchanged), race_packs/base/routes/*.route (24 new; R01 samples unchanged), race_packs/base/README.md, docs/reports/race-R28-route-packs.md
