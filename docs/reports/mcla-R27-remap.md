# MCLA R27 — Race route remap to SA-compatible coordinates

## Scope / safety

- Tool: `tools/race/remap_routes.py` (new, clean-room, stdlib only, no network).
- Reads BYO-local `race_pack` (`K:\art\mcla_extract\race_pack`: `races/*.race`, `routes/*.route`, `manifest.json`) produced by `tools/race/mcla_race_convert.py` — **read-only**.
- Writes BYO-local remapped pack to `--out` (default `K:\art\mcla_extract\race_pack_sa`): `races/*.race`, `routes/*.route`, `manifest.json`, `blockers.txt`.
- Original pack is never touched; verified by tree sha256 before/after (`de8fcc0b…134926` unchanged).
- No binaries/assets/coordinates committed to the repo; no source/build files changed (docs + tools only).
- No fabricated placement: default transform is the axis swap only (`scale=1, rotate=0, origin=0, districts={}`). Every emitted file/manifest entry carries `placed=false` unless a district entry is explicitly supplied via `--config`.
- Fail-closed: input parse errors, non-finite values, coordinate bounds violations, duplicate ids, caps overflow, bad paths → explicit skip with reason; never silently clamped.
- Path safety: output must be disjoint from input pack (refuses `out == pack`, `out` inside `pack`, `pack` inside `out`); no traversal/absolute/drive route refs; all writes through `realpath` commonpath guard; existing output targets require `--overwrite` (pre-flight check before any write).
- Bounded I/O: file read cap `65534` bytes (R01 buffer limit), manifest cap 16 MB, config cap 64 KB, directory scan cap `128` per dir (2× R01 store cap), line cap `512`, error lists capped at 8.
- Quiet window: no game launch, no build; `gta_sa.exe` not running (`tasklist`: `INFO: No tasks are running which match the specified criteria.`).

## CLI

```bash
python tools/race/remap_routes.py probe    --pack K:\art\mcla_extract\race_pack [--config cfg.json]
python tools/race/remap_routes.py dry-run  --pack K:\art\mcla_extract\race_pack --out K:\art\mcla_extract\race_pack_sa [--config cfg.json]
python tools/race/remap_routes.py apply    --pack K:\art\mcla_extract\race_pack --out K:\art\mcla_extract\race_pack_sa [--config cfg.json] [--overwrite]
python tools/race/remap_routes.py selftest
```

- `probe`: parse + report input pack health, district counts, manifest hash, strict R01 findings, transform preview. Writes nothing.
- `dry-run`: full remap + R01-tight validation + output-path pre-flight; writes nothing and does not create `--out`.
- `apply`: writes remapped files, `manifest.json`, `blockers.txt`; refuses if output targets exist without `--overwrite` or if paths overlap.
- `selftest`: synthetic fixture in a temp dir; 50 assertions (transform math, config rejection, R01 parse/validation rejections, dup ids, path traversal, bounds violation, NaN, overwrite/safety refusals, input-untouched hashes, district placement).
- Exit codes: `0` ok, `1` selftest failure, `2` input/config error, `3` safety refusal / nothing valid.

## Coordinate conventions & mapping math

| Space | Axes | Handedness / units |
|---|---|---|
| MCLA source (`race_pack`) | Y-up (X/Z horizontal, Y vertical) | treated as right-handed, MCLA world units (assumed metres) |
| GTA SA target | Z-up (+X east, +Y north, +Z up) | right-handed, metres; R01 bounds x,y ∈ [-10000, 10000], z ∈ [-2000, 5000] |

Base axis swap happens first, then uniform scale, then yaw about SA +Z, then origin offset:

```
# axis modes (config "axis")
rh     (default):  (sx, sy, sz) = ( x, -z,  y)    # +90 deg rotation about X, handedness preserved
simple:            (sx, sy, sz) = ( x,  z,  y)    # axis swap with mirror (handedness flipped)
raw:               (sx, sy, sz) = ( x,  y,  z)    # identity (diagnostics/tests only)

# placement (global config, overridden per district when present)
sx, sy, sz = sx * scale, sy * scale, sz * scale
if rotate_deg != 0:
    c, s = cos(radians(rotate_deg)), sin(radians(rotate_deg))   # CCW about SA +Z
    sx, sy = sx*c - sy*s, sx*s + sy*c
(sa_x, sa_y, sa_z) = (sx + origin_x, sy + origin_y, sz + origin_z)

# radius: scaled by the same `scale` (preserves relative gate tolerance), still validated 0 < r <= 500
# heading (only if a route row carries an optional heading column):
#   heading_out = (heading + rotate_deg + heading_offset_deg) mod 360   (reference axis UNVERIFIED; pack has no heading columns)
```

`rh` maps MCLA vertical `+Y → SA +Z` and MCLA `+Z → SA -Y`. Choice rationale: MCLA `(x, y, z) → (x, -z, y)` is a proper rotation so route winding/handedness is not mirrored. Whether MCLA `+Z` is north or south is **not verifiable from the pack**; that sign ambiguity must be absorbed into a district `rotate_deg` (e.g. 180° or a sign flip via `axis: "simple"`) once placement data exists.

### Transform config (`--config`, strict JSON, no NaN/Inf, unknown keys rejected)

```json
{
  "axis": "rh",
  "scale": 1.0,
  "rotate_deg": 0.0,
  "origin": [0.0, 0.0, 0.0],
  "heading_offset_deg": 0.0,
  "districts": {
    "<district_lower>": { "origin": [0.0, 0.0, 0.0], "scale": 1.0, "rotate_deg": 0.0 }
  }
}
```

- Defaults: `axis=rh`, identity placement, empty `districts` (no fabricated placement).
- District keys are lowercased MCLA district names as emitted in `.race` `territory` (`beaches`, `downtown`, `hills`, `hollywood`, `southcentral`).
- Precedence: global fields apply first; a matching district entry overrides `origin` / `scale` / `rotate_deg` only. Max 64 districts; district name safe-id chars (`A-Za-z0-9_.-`), ≤31 chars.
- `origin` is in SA world coordinates; it is added last, after axis swap, scale and yaw, matching the formula above.

## R01-mirror validation

Mirrors `src/race/race_data.cpp` + `src/race/race_internal.h` (R01):

| Check | Rule |
|---|---|
| caps | 64 routes, 64 races, 64 checkpoints/route, 16 grid entries; scan cap 128 files/dir; file ≤ 65534 B; line ≤ 512 chars |
| ids | `< 48` chars, `[A-Za-z0-9_.-]`, no `..`; unique case-insensitive (races and routes) |
| route header | `version=1`; `n=` optional, 1..64, must equal row count |
| route rows | 2..64 rows; `i x y z radius kind [heading]` (index optional fallback `x y z radius kind`); contiguous index; `kind ∈ 0..3`; `0 < radius <= 500`; finite only (NaN/Inf rejected); ≥1 finish (`kind=3`) |
| SA bounds (emitted) | `x,y ∈ [-10000, 10000]`, `z ∈ [-2000, 5000]` (input MCLA parsed with relaxed `±50000` first) |
| race | `version=1`; safe id; non-empty title; mode ∈ {sprint, circuit, timetrial, pointtopoint, tournament, pinkslip, club}; non-empty territory; safe relative `route=` resolving to an existing route; 1..16 `entry=x,y,z,r` rows in SA bounds, `0 < r <= 500`; laps 0..99; circuit ⇒ laps ≥ 1; `reward_cash >= 0` |
| R01-strict extra | R01 loader also requires non-empty `class_mask` (chars D/C/B/A/S with `|`, `,`, space). remap preserves the converter's empty `class_mask`, reports `class_mask_empty` as a strict finding per race, and never fabricates a mask. |

Every composed output file is re-parsed with the SA-tight bounds before it is accepted or written (self-check on the exact bytes written).

## Results on available extracted pack

Input: `K:\art\mcla_extract\race_pack` (manifest sha256 `3b262f64aa085ac7…`, 103 emitted races).
Output: `K:\art\mcla_extract\race_pack_sa` (208 files: 103 races + 103 routes + `manifest.json` + `blockers.txt`).

| Metric | Value |
|---|---|
| route files / race files | 103 / 103 |
| input valid (relaxed MCLA bounds) | 103 routes / 103 races |
| remapped & SA-tight valid | 103 routes / 103 races |
| orphan routes remapped | 0 |
| skipped (input / remap) | 0 / 0 |
| R01-strict findings | `class_mask_empty = 103` (pre-existing converter state; blocks R01 loader until class mapping lane) |
| placement | `none` (axis swap only, `placed=false`) |

District stats (MCLA routes + entries, default `rh` swap, no placement):

| District | Races | MCLA bounds (min → max) | SA bounds after default remap (min → max) |
|---|---|---|---|
| beaches | 14 | (-3297.37, -32.07, -1761.52) → (2694.58, 39.69, 1070.72) | (-3297.37, -1070.72, -32.07) → (2694.58, 1761.52, 39.69) |
| downtown | 17 | (-2913.51, -21.99, -2005.54) → (2714.88, 29.82, 1123.40) | (-2913.51, -1123.40, -21.99) → (2714.88, 2005.54, 29.82) |
| hills | 15 | (-2864.77, -29.64, -2320.90) → (1781.59, 98.88, 974.25) | (-2864.77, -974.25, -29.64) → (1781.59, 2320.90, 98.88) |
| hollywood | 31 | (-2939.58, -29.52, -2266.31) → (2718.67, 90.01, 1120.41) | (-2939.58, -1120.41, -29.52) → (2718.67, 2266.31, 90.01) |
| southcentral | 26 | (-2807.24, -26.28, -2086.00) → (2632.99, 39.69, 1958.21) | (-2807.24, -1958.21, -26.28) → (2632.99, 2086.00, 39.69) |

Observation: MCLA vertical extent is ~-32..+99 units and horizontal extent ~±3300; after `rh` swap all values fall inside the R01 SA bounds (x/y ±10000, z -2000..5000). This is a bounds coincidence, **not** proof of correct SA placement.

## Sample before/after (no placement)

`game__Race__Beaches__Blitz__be_blitz_mb_01` (point-to-point, entry from StartBeaconPosition):

```text
# before (.race)
entry=-2811.47,-4.7893,-389.224,15.5
# after (.race)
entry=-2811.47,389.224,-4.7893,15.5
# + # remap=tool=remap_routes.py; axis=rh; scale=1; rotate_deg=0; origin=0,0,0; district=beaches; placed=false

# before (.route)
0 -2811.47 -4.7893 -389.224 10 0
1  1873.44  6.84918 -811.301 10 3
# after (.route)
0 -2811.47  389.224 -4.7893 10 0
1  1873.44  811.301  6.84918 10 3
```

(Entry/route comments preserved; `# checkpoint_kind_radius=...` and other comments retained.)

## Unresolved district placement table (blocker)

No MCLA district → SA world affine (origin/scale/yaw/sign) is established. The table below is intentionally **empty of values**; remap emits `placed=false`. Fill per-district entries via `--config` only after a placement source is proven (e.g., map bounds comparison against SA `water.dat`/`pathfind.dat` coordinates); do not guess.

| MCLA district | Races | SA placement (origin, scale, rotate_deg) | Status |
|---|---|---|---|
| beaches | 14 | — | unresolved |
| downtown | 17 | — | unresolved |
| hills | 15 | — | unresolved |
| hollywood | 31 | — | unresolved |
| southcentral | 26 | — | unresolved |

Template config shape (placeholder values are identity, not a claim):

```json
{
  "axis": "rh",
  "districts": {
    "hollywood": { "origin": [0.0, 0.0, 0.0], "scale": 1.0, "rotate_deg": 0.0 }
  }
}
```

Also unresolved: MCLA horizontal axis sign/orientation (+Z north vs south), MCLA metres-per-unit, and whether MCLA district hubs map 1:1 to SA cities (MCLA "Hollywood"/"Beaches"/"Downtown"/"Hills"/"South Central" are fictional city districts, not SA Los Santos/San Fierro/Las Venturas districts — mapping is a design decision, not an arithmetic fact).

## Validation performed

All commands from `C:\Dev\shaisse_hub\skygfx_plus` (Windows bash). No C++ build (docs/tools lane).

| # | Command | Result |
|---|---|---|
| 1 | `python -m py_compile tools/race/remap_routes.py` | exit 0, no output |
| 2 | `python tools/race/remap_routes.py selftest` | exit 0, `[selftest] 50 passed, 0 failed` |
| 3 | `python tools/race/remap_routes.py probe --pack "K:/art/mcla_extract/race_pack"` | exit 0; 103/103 files, manifest ok (103), districts 14/17/15/31/26, `r01_strict_findings: class_mask=103`, no files written |
| 4 | `python tools/race/remap_routes.py dry-run --pack "K:/art/mcla_extract/race_pack" --out "K:/art/mcla_extract/race_pack_sa"` | exit 0; routes 103/103 remapped, races 103/103 remapped, skipped 0, `out_check=ok`, no files written |
| 5 | `python tools/race/remap_routes.py apply --pack "K:/art/mcla_extract/race_pack" --out "K:/art/mcla_extract/race_pack_sa"` | exit 0; written routes=103 races=103; manifest + blockers written; 208 files total in out |
| 6 | `find K:/art/mcla_extract/race_pack -type f \| sort \| xargs sha256sum \| sha256sum` before & after apply | identical hash `de8fcc0b1bc4c0473ebe886d5d99ec1bf72c412447796b3db50c3cfa3b134926` → original pack unchanged |
| 7 | `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` | `INFO: No tasks are running which match the specified criteria.` (no game running during run) |

Selftest coverage (fixture in temp dir, cleaned up): `rh`/`simple`/`raw` math; district scale+rotate+origin override (route row and entry); radius/heading transform; 7 invalid configs rejected; NaN token rejected; missing finish rejected; 65-row route rejected; duplicate race id rejected; traversal route ref rejected; SA-bounds violation after transform skipped; R01-tight re-parse of emitted files; `--overwrite` required/preflight; refusals for `out == pack`, `out` inside `pack`, `pack` inside `out`; input pack/hash unchanged after dry-run/apply/refusals.

## Blockers / notes for next lanes

- **No fabricated placement**: output is axis-swapped only; routes are not road-accurate in SA until the district table above is filled from a proven source.
- **class_mask empty (103)**: pre-existing converter state; R01 loader (`RaceData_ValidateClassMask`) rejects empty masks, so the emitted pack is geometry-valid but not R01-loadable until the class-mapping lane populates `class_mask` (D/C/B/A/S).
- **Coordinate system caveat**: default `rh` assumed MCLA right-handed Y-up in metres; vertical axis alignment is exact (`MCLA +Y -> SA +Z`), horizontal orientation sign/yaw unverified.
- **Store cap**: 103 emitted races/routes exceed R01 runtime caps (64 each); pack selection needed before load.
- **Heading**: converter emits no heading columns; transform supports an optional heading column with `heading + rotate_deg + heading_offset_deg` but this is unverified against MCLA's reference axis.
- **Checkpoint radius/kind defaults** (radius 10, last=finish, rest=ring) remain converter-derived; radius scales with placement `scale`.

## Files

- Tool: `tools/race/remap_routes.py` (new)
- Report: `docs/reports/mcla-R27-remap.md` (new)
- BYO-local output (not in repo): `K:\art\mcla_extract\race_pack_sa\` (`races/*.race`, `routes/*.route`, `manifest.json`, `blockers.txt`)

Fix type: tooling | Duration: 2026-12-25T23:48:00Z-2026-12-25T23:58:00Z | Files: tools/race/remap_routes.py, docs/reports/mcla-R27-remap.md
