# Race Packs (base) — Data Format (R01)

This folder contains the **authored base race pack** for the skygfx_plus race module.
Format and rules mirror `docs/plans/mcla-sa-definitive-edition-plan.md` §5 (data format sketches), §5.8, §8.1, §8.2 and §9 P0 R01.

**Policy:** original/authored data only. No Rockstar/MCLA/beta binary assets. Coordinates are
placeholder Los Santos examples until drive-tested in-game (see plan §5.8).

## Layout

Loaded from `<gameDir>\<raceDataDir>\` (default `raceDataDir=race`) with this structure:

```
<root>/
  races/*.race
  routes/*.route
  classes.ini
  series.ini
```

The loader also accepts the repo-style layout `<root>/race_packs/base/...` as a fallback.
Repo ships this sample under `race_packs/base/`.

## `races/*.race` (text, key=value)

```
version=1
id=ls_downtown_sprint          # safe id: [A-Za-z0-9_.-], unique
title=Downtown Sprint
mode=sprint                    # sprint|circuit|timetrial|pointtopoint|tournament|pinkslip|club
territory=los_santos           # e.g. los_santos|stadium|airport|countryside|desert|san_fierro|las_venturas|championship
class_mask=D|C                 # allowed classes (letters D/C/B/A/S, | separated)
laps=0                         # >0 required for circuit; 0 for non-circuit modes
route=routes/ls_downtown_sprint.route  # relative, safe path (no .., no absolute)
entry=2450.0,-1680.0,13.5,3.0  # x,y,z,trigger_radius (repeats allowed, up to 16 grid slots)
reward_cash=5000
reward_car=                    # optional SA model name (owned car unlock), may be empty
series=ls_club                 # optional series id
unlock=ls_done                 # ls_done|tier:<n>|always (authored gate condition)
```

Notes:
- `entry` may repeat (max 16). At least 1 entry required.
- `route` is resolved by basename to a loaded `.route` file.
- Unknown keys are ignored (forward compat); invalid required fields reject the file.

## `routes/*.route` (text)

```
version=1
n=6
# index  x        y        z      radius  kind  heading(optional degrees)
0        2320.0   -1690.0  13.0   6.0     0
...
5        2010.0   -2040.0  9.5    8.0     3     90.0
```

Row format: `i x y z radius kind [heading]`
- `kind`: 0=ring, 1=arrow, 2=gate, 3=finish (plan §5.3 / §5.8)
- `n` (if present) must match row count.
- At least 2 checkpoints; at least one finish (kind 3) required.
- Bounds: max 64 checkpoints per route (R01 cap; plan §8.1 / §15).

## `classes.ini`

```
[class.D]
name=Street / Compact
models=                    ; optional comma/space-separated SA model names
```

Classes D/C/B/A/S. Model lists are optional (eligibility may be authored later per plan §5.2).

## `series.ini`

```
[series.ls_club]
title=Los Santos Club Series
requires=ls_done
events=ls_downtown_sprint,ls_stadium_circuit,ls_airport_tt
boss=ls_stadium_circuit
points=10,6,4,2
[next]
tier=countryside_desert
```

Minimal parse (R01): stores id/title/requires/events/boss/points/nextTier. Unknown keys ignored.

## Validation / Hardening (R01)

- Bounded parser (no JSON), fixed-size arrays, no per-frame heap.
- Safe strings (`snprintf`/bounded copy, NUL-terminated), overlong lines rejected.
- Path traversal guards on `raceDataDir` and relative names (`..`, absolute paths, drive/UNC rejected).
- Case-insensitive file discovery via `FindFirstFileA` (bounded scan).
- SEH-fenced file reads/parsing; invalid files are skipped with bounded receipts.
- Deterministic validation errors: `[Race] data skip file=<name> reason=<reason>` (capped).
- Load receipt: `[Race] data load races=<n> routes=<n> ok=<n> bad=<n>`.

## Source

Plan: `docs/plans/mcla-sa-definitive-edition-plan.md` (§5, §5.8, §8.1, §8.2, §9 P0 R01, §11, §15).

---

# R28 Expanded Route Packs (P1, data-only)

R28 adds **24 original-authored races + 24 matching routes** on SA's map, grouped into
five packs: **airport**, **off-road**, **stadium**, **freeway**, and a **4-city
(Los Santos / San Fierro / Las Venturas / Red County) championship**. The three R01
sample races/routes (`ls_downtown_sprint`, `ls_stadium_circuit`, `ls_airport_tt`) are
preserved unchanged. Pack totals: 27 races / 27 routes (caps: 64 / 64).

**Coordinates are UNVERIFIED.** All R28 route and entry coordinates are authored
from SA map knowledge/approximations and are *not* claimed road-accurate until
drive-tested in-game (plan §5.8). Z values are approximate ground-level guesses;
radii are conservative trigger volumes (6–14 m). Treat every R28 coordinate as a
candidate pending an in-game driveable review.

**Series note:** R28 does not edit `series.ini` (R18 owns it). New races reference
these five series ids; R18 should add matching `[series.*]` blocks:
`airport_club`, `stadium_club`, `offroad_club`, `freeway_club`,
`four_cities_championship` (see `docs/reports/race-R28-route-packs.md` for the
suggested event lists, bosses, points and tier links).

## R28 race index

| Race id | Pack | Mode | Territory | Class mask | Entries | Laps | Checkpoints | Series hint | Unlock |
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

Existing R01 samples (unchanged): `ls_downtown_sprint` (sprint, los_santos, D|C),
`ls_stadium_circuit` (circuit, los_santos, D|C|B), `ls_airport_tt` (timetrial, airport, C|B|A).

## R28 authoring conventions

- **Grid entries:** 1–4 slots per race (cap 16), placed within ~2.5 m of the route's
  first checkpoint at `radius=3.0`; time-trial races use a single entry.
- **Checkpoint kinds:** `0=ring` at the start, `1=arrow`/`2=gate` through the route,
  `3=finish` on the final row (checked by the loader; every route has a finish).
- **Circuit closure:** circuit routes repeat the start point as the final finish row
  (same convention as R01 `ls_stadium_circuit.route`), with `laps` 2–3.
- **Modes:** only parser-supported modes are used: `sprint`, `circuit`, `timetrial`,
  `pointtopoint`. `laps=0` for all non-circuit races; circuits use `laps>=1`.
- **Classes:** masks only use letters defined in `classes.ini` (D/C/B/A/S).
- **Geography:** airport routes sit at the three SA airport areas; off-road routes use
  Red County / Flint County / Bone County / Tierra Robada; stadium routes are all
  anchored on the LS stadium oval area; freeway routes follow approximate city
  freeway rings/corridors; championship legs cover LS, SF, LV and Red County.
- **Routing:** every race's `route=` is `routes/<same-id>.route`; ids/filenames are
  lowercase `[a-z0-9_]` safe ids.

## R28 validation

A temporary Python checker (not committed; mirrors `race_data.cpp` grammar/caps and
cross-references) validated all 27 race files and 27 route files: 27/27 routes valid,
27/27 races valid, 24 new races, 273 new checkpoints (avg 11.4, max 17 ≤ 64), 82 grid
entries (max 4 ≤ 16), 0 errors. See `docs/reports/race-R28-route-packs.md`.

Build skipped for R28 (data-only lane; R02 vcxproj wiring still pending).
