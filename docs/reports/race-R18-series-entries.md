# Race R18 — Series entries for R28 route packs

## Scope

Appended 5 series blocks to `race_packs/base/series.ini` for the series ids referenced by the
24 R28 races (`docs/reports/race-R28-route-packs.md`). Existing `ls_club` / `sf_club` entries
and header comments are byte-for-byte untouched (prefix assertion on write).
Format mirrors `RaceData_ParseSeriesBuffer` in `src/race/race_data.cpp`: `[series.<id>]` with
`title=`, `requires=`, `events=` (comma separated, ≤16), `boss=`, `points=`, followed by
`[next]` / `tier=`.

## Entries added (appended, 5 blocks / 44 lines)

| Order | Series id | Title | requires | events | boss | points | [next] tier |
|---|---|---|---|---|---|---|---|
| 1 | airport_club | Airport Club Series | ls_done | ls_airport_runway_tt, ls_airport_gate_sprint, sf_airport_bay_circuit, lv_airport_drag_sprint | lv_airport_drag_sprint | 10,6,4,2 | countryside_desert |
| 2 | stadium_club | Stadium Club Series | ls_done | ls_stadium_oval_tt, ls_stadium_infield_sprint, ls_stadium_outer_circuit, ls_stadium_reverse_sprint | ls_stadium_outer_circuit | 10,6,4,2 | countryside_desert |
| 3 | offroad_club | Countryside Off-Road Series | tier:1 | rc_countryside_dirt_sprint, flint_hill_climb_tt, bone_desert_offroad_circuit, tierra_robada_quarry_sprint | tierra_robada_quarry_sprint | 10,6,4,2 | san_fierro |
| 4 | freeway_club | Freeway Run Series | tier:1 | ls_freeway_loop_circuit, ls_rc_freeway_ptp, sf_bay_freeway_sprint, lv_strip_freeway_ptp | lv_strip_freeway_ptp | 10,6,4,2 | las_venturas |
| 5 | four_cities_championship | Four-Cities Championship | tier:4 | 8 champ_* races (LS/SF/LV/RC legs) | champ_lv_desert_ring | 10,6,4,2 | endgame |

Coherence notes:
- `requires=` per series equals the minimum `unlock=` hint across its member races in R28
  (`ls_done` for airport/stadium, `tier:1` for off-road/freeway, `tier:4` for championship).
- `[next] tier=` follows the existing layer naming (`countryside_desert`, `san_fierro`,
  `las_venturas`, `endgame`) and plan §5.7 tier progression; `four_cities_championship` is
  last in the file and ends at `endgame`.
- No class/territory keys exist in the series grammar (`title`, `requires`, `events`, `boss`,
  `points`, `next/tier` only); those remain per-race fields in `races/*.race`.

## Validation (static; mirrors `race_data.cpp` grammar/caps)

Command: inline Python checker (read-only, temp, not committed) parsing `series.ini` with the
same section/key logic as `RaceData_ParseSeriesBuffer` and cross-checking all `races/*.race`
`series=` values.

Result (verbatim):
```text
parsed series (7): ['ls_club', 'sf_club', 'airport_club', 'stadium_club', 'offroad_club', 'freeway_club', 'four_cities_championship']
series ids referenced by races (6): ['airport_club', 'four_cities_championship', 'freeway_club', 'ls_club', 'offroad_club', 'stadium_club']
unresolved race series refs: []
existing ls_club/sf_club entries still present; new ids appended: True
R28/new races: 24 listed in new series: 24 missing from series: [] listed w/o race: []
errors: []
RESULT: PASS
```

Checks covered: safe-id charset/length (`<48`, `[A-Za-z0-9_.-]`, no `..`), series count ≤16
(now 7), events per series ≤16 (max 8), all event ids resolve to existing `races/<id>.race`
and each race's `series=` matches its listed series, boss ∈ events, no duplicate events,
valid `requires` grammar (`ls_done|always|tier:<n>`), points grammar, championship last,
existing prefix preserved, file size <65536 (1734 bytes), all lines ≤512 (max 181), LF-only,
UTF-8 decodable, no NUL/control bytes, single trailing newline.

Hardening/leak pass: plain text only, no binaries, UTF-8, bounded, no trailing garbage.
Header comment lines 1–2 of `series.ini` contain the pre-existing UTF-8 `§` byte pair
(0xC2 0xA7), unchanged and left untouched per "existing entries untouched". No code changes.

## Build status

**Skipped** — no source/build change; data-only edit. `race_data.cpp` is not yet wired into
the build (R02 vcxproj integration / R04 runtime wiring pending), so `--fastest` was not run;
static resolution check above is the validation receipt.

Fix type: race-data | Duration: 2026-12-25T19:04:30Z-2026-12-25T19:08:51Z | Files: race_packs/base/series.ini, docs/reports/race-R18-series-entries.md
