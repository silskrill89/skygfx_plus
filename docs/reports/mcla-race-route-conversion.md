# MCLA race route conversion (R27 follow-up)

## Scope / safety
- Clean-room parse of local extracted text only (no rusty-mcla/GPL code/assets copied).
- Inputs (BYO local): `K:\art\mcla_extract\cache\tune\race\0xf55d78a1` (race blob), `...\0x0f1f4d8d` (index), `K:\art\mcla_extract\cache\tune\cutscene\racestartgridmapping.tbl`.
- Outputs (BYO local only): `K:\art\mcla_extract\race_pack\races\*.race`, `K:\art\mcla_extract\race_pack\routes\*.route`, `manifest.json`, `blockers.txt`. No proprietary coordinates committed to repo.
- Tool: `tools/race/mcla_race_convert.py` (stdlib only, no network, path traversal guard, caps, fail-closed).

## Discovered grammar (exact, from source)

Top-level: `City sc` header line (optional) then repeated race blocks.

Block form:
```text
game/Race/<District>/<Type>/<name>
{
    <Key>    <Value>        ; whitespace-separated (space/tab)
    GridPosition        <x> <y> <z> <heading_deg>
    CheckpointPosition  <x> <y> <z>
}
```

Field table (observed):

| Field | Example / type | Notes |
|---|---|---|
| Race ID line | `game/Race/Hollywood/Circuit/<name>` | path-like identifier; block key |
| SafetyCam | `0/1` int | |
| AllowRaceStarter | `0/1` int | |
| EasyRace | race id | optional; easy variant ref |
| DevOnly | `0/1` int | |
| RaceType | `Ordered` / `CaptureTheFlag` / `Delivery` / `Payback` / `Unordered` | high-level type |
| SubType | `Circuit` / `Ordered` / `Blitz` / `Unordered` / `Delivery` / `Payback` / `CTF_*` / `Stockpile_*` / `KeepAway` | race mode/subtype |
| District | `Hollywood` / `Beaches` / ... | |
| NumLaps | int | 0 for point-to-point/ordered/blitz |
| StartBeaconPosition | `<x> <y> <z>` | 3 floats |
| StartBeaconRadius | float | |
| FFAInnerRadius / FFAOuterRadius | float | present on most; sometimes missing |
| OpponentsAllowed | int | |
| CarConfigName | string token | vehicle config id (not SA class) |
| TargetTime | int | repeated (4x common) |
| GoalTargetTime | int | |
| TargetDamage | int | |
| GridType | `2x4_Race_Grid` etc | references racestartgridmapping.tbl |
| NumGridPositions | int (usually 16) | count for following GridPosition rows |
| GridPosition | `<x> <y> <z> <heading>` | 4 floats; heading degrees |
| NumCheckpointPositions | int | count for following CheckpointPosition rows |
| CheckpointPosition | `<x> <y> <z>` | 3 floats; NO radius/kind/heading in source |
| NumCopZones | int | trailing field |

Index (`0x0f1f4d8d`) grammar: `City sc` + repeated `Race { Id <race_id> }` entries.
Grid mapping (`racestartgridmapping.tbl`): `RacestartGridMappingTable { NumGrids N  Grid <name> <idx> { Cutscene <path> ... } ... }`.

## Checkpoint block structure
- Checkpoints are a flat list: `NumCheckpointPositions N` followed by N `CheckpointPosition x y z` lines.
- No per-checkpoint radius, kind, heading, trigger type, or width/height is present in the race blob.
- Grid positions are separate (`GridPosition x y z heading`) and include heading; count declared by `NumGridPositions`.
- CTF/Stockpile/KeepAway blocks have no checkpoint positions; some CTF blocks have two grid blocks (teams).

## Conversion mapping

| MCLA source | Output | Rule |
|---|---|---|
| race id path | `.race` id + filename | sanitized; max 48 chars; stable suffix on collision |
| SubType Circuit, NumLaps>0 | mode=circuit, laps=NumLaps | Circuit->circuit |
| RaceType Ordered, SubType Ordered, NumLaps==0 | mode=sprint, laps=0 | Ordered+laps0 -> sprint (task allows sprint/pointtopoint) |
| SubType Blitz, NumLaps==0 | mode=pointtopoint, laps=0 | Blitz -> pointtopoint |
| StartBeaconPosition + StartBeaconRadius | entry=x,y,z,r | direct |
| CheckpointPosition x y z | route row `i x y z radius kind` | radius/kind DERIVED defaults (see blockers) |
| last checkpoint | kind=3 (finish) | deterministic default |
| other checkpoints | kind=0 (ring) | deterministic default |
| radius | 10.0 | deterministic default; not in source |
| District | territory | lowercased |
| GoalTargetTime/CarConfigName | preserved as comments in .race | not in schema fields |

## Generated counts

- Records parsed: **227**
- Index ids: **227**
- Grid mapping types: **9**
- Emitted race/route pairs: **103**
- Skipped: **124**
- Runtime store caps (race_internal.h): races/routes=64, checkpoints/route=64, grid=16

Mode counts (emitted):
- circuit: 25
- pointtopoint: 18
- sprint: 60

Skip reasons:
- mode_ctf_no_checkpoints: 79
- mode_delivery_not_in_schema: 25
- mode_payback_not_in_schema: 14
- mode_unordered_not_in_schema: 6

Sample emitted (ids only, no coordinates):
- `game/Race/Hollywood/Circuit/hw_circuit_jp_02` -> `rme__Race__Hollywood__Circuit__hw_circuit_jp_02` mode=circuit laps=2 cps=15
- `game/Race/Hollywood/Circuit/hw_circuit_gs_01` -> `rme__Race__Hollywood__Circuit__hw_circuit_gs_01` mode=circuit laps=2 cps=14
- `game/Race/Hollywood/Circuit/hw_circuit_ds_02a` -> `re__Race__Hollywood__Circuit__hw_circuit_ds_02a` mode=circuit laps=2 cps=19
- `game/Race/Hollywood/Circuit/hw_circuit_mb_04a` -> `re__Race__Hollywood__Circuit__hw_circuit_mb_04a` mode=circuit laps=2 cps=11
- `game/Race/Hollywood/Circuit/hw_circuit_mb_01` -> `rme__Race__Hollywood__Circuit__hw_circuit_mb_01` mode=circuit laps=2 cps=14
- `game/Race/Hollywood/Circuit/hw_circuit_jj_01c` -> `re__Race__Hollywood__Circuit__hw_circuit_jj_01c` mode=circuit laps=2 cps=13
- `game/Race/Hollywood/Circuit/hw_circuit_jp_03` -> `rme__Race__Hollywood__Circuit__hw_circuit_jp_03` mode=circuit laps=2 cps=9
- `game/Race/Hollywood/Ordered/hw_ordered_jp_04` -> `rme__Race__Hollywood__Ordered__hw_ordered_jp_04` mode=sprint laps=0 cps=20
- `game/Race/Hollywood/Ordered/hw_ordered_ds_03` -> `rme__Race__Hollywood__Ordered__hw_ordered_ds_03` mode=sprint laps=0 cps=21
- `game/Race/Hollywood/Ordered/hw_ordered_mb_01` -> `rme__Race__Hollywood__Ordered__hw_ordered_mb_01` mode=sprint laps=0 cps=17

## Validation
- Parser: bounded line/block parser; malformed numeric tokens fail-closed per record; duplicate source ids skipped.
- Route validator (mirrors `src/race/race_data.cpp` structure): version=1, contiguous indices, n==rows, 2..64 rows, has finish, radius>0<=500, kind 0..3. Coord bounds relaxed to ±50000 for MCLA source space (R01 uses SA-tight z bounds -2000..5000 which reject MCLA Y-up horizontal coords); R27 remap must enforce SA bounds before game use.
- Race validator: required id/title/mode/route/entry, mode known, laps>=0 (circuit>=1), entry has 4 numeric values in bounds, route ref is safe relative path.
- Path safety: output constrained under `--out` via realpath commonpath guard; ids sanitized; no `..`/absolute/drive refs accepted for route refs.
- Result: 227 parsed, 103 emitted, 124 skipped (all skips are non-street modes). No coordinate values written to repo.

## Blockers
- **Checkpoint kind/radius not in source**: `CheckpointPosition` gives xyz only. Emitted routes use deterministic defaults (radius=10.0, last=finish, others=ring) and are flagged in manifest/report; this is a documented conversion default, not source-proven geometry metadata.
- **Single-checkpoint Blitz**: 18 Blitz races have 1 checkpoint position (destination). Converter prepends StartBeaconPosition as row 0 (ring) and marks checkpoint as finish to satisfy min-2 route rule; flagged as `prepended_start_beacon_as_first_ring` in manifest.
- **Coordinate system/remap**: MCLA coords preserved as-is; SA remap/anchor/scale/rotation required before in-game use (R27). R01 z-bounds are SA-tight; converter used generous bounds for MCLA Y-up coords.
- **No class mapping**: `CarConfigName` is an MCLA vehicle config token; no D/C/B/A/S class_mask mapping.
- **Unmapped modes**: CTF/Stockpile/KeepAway/Delivery/Payback/Unordered not emitted (no schema fit / no checkpoint route semantics).
- **Store cap**: runtime loader caps at 64 races/routes; emitted set is larger (selection/packaging needed).
- **No trigger semantics**: StartBeaconRadius exists; checkpoint radii/widths/heights do not.

## 5 next steps
1. R27 remap: define SA anchor/scale/rotation per district and transform route/entry/grid coordinates; validate against SA world bounds.
2. Class mapping: build `CarConfigName` -> SA class (D/C/B/A/S) table using MCLA vehicle metadata + SA handling stats; populate `class_mask`.
3. Mission graph wiring: parse `tune/career/missions/*.xml` objectives/rewards/prereqs into `series.ini`/progression (addendum §6 unlock/side-story).
4. Checkpoint semantics: confirm in-game whether ring radius 10.0 is acceptable or derive per-type radii from route spacing; add gate/arrow kinds where evidence exists.
5. Pack selection: choose <=64 races for base pack (LS-first per plan), add titles/localisation from mission strings, and add `source_id` manifest for traceability.

## Files
- Tool: `tools/race/mcla_race_convert.py`
- Report: `docs/reports/mcla-race-route-conversion.md`
- BYO outputs (local, not in repo): `K:\art\mcla_extract\race_pack\races\`, `...\routes\`, `...\manifest.json`, `...\blockers.txt`
