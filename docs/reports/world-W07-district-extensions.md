# World W07 — SA district extension data (IDE/IPL rows + route anchors)

Status: data lane (P1). Write scope honoured: `asset_packs/base/world/**` + this report only. No edits to `asset_packs/base/pack.ini`, `asset_packs/base/provenance.md`, `README.md`, source/build/INI/resource files (W04/W05/W06 owners untouched; quiet-window rule). No binaries added. Build skipped (data only, nothing compiled).
Snapshot: 2026-12-25 UTC (start 19:01:41Z / end 19:02:47Z). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
Inputs: `docs/plans/mcla-sa-definitive-edition-plan.md` §7.5/§9 P1 W07 row/§11/§14 (plan line 189 coordinate rule), `docs/reports/world-W03-world-spike.md`, `docs/reports/world-W01-asset-spec.md`, `docs/reports/world-W05-base-pack.md`, `asset_packs/base/{pack.ini,provenance.md,README.md}`, `src/render/envmap.cpp:333-353` (model-info bound), `src/world/world_assets.{h,cpp}` (W04 loader scan scope, read-only).

## 0. Outcome

W07 row delivered as **original-authored, bounded, UTF-8 text data under `asset_packs/base/world/`**: SA district extension IDE/IPL-style rows (roads extension + one freeway loop), route/zone anchors, a pack-local index manifest, a pack-local provenance ledger, and a README defining formats/limits/ID map. **Zero binary assets, zero DFF/TXD/COL/IMG payloads, zero Rockstar/MCLA/beta data.** All coordinates/anchors are explicitly marked **ILLUSTRATIVE / UNVERIFIED** (plan line 189: no coordinate is claimed road-accurate until drive-tested in-game).

## 1. Files created (all inside write scope)

| File | Bytes | Kind |
|---|---|---|
| `asset_packs/base/world/manifest.ini` | 1888 | Real index/manifest (INI-like, `configparser`-parseable): IDs, counts, file list, status, rollback. |
| `asset_packs/base/world/roads_ls_extension.ide` | 1757 | Real data: SA IDE text `objs ... end`, 24 object definitions (IDs 19900-19923). |
| `asset_packs/base/world/roads_ls_extension.ipl` | 2368 | Real data: SA IPL text `inst ... end`, 24 placement rows (IDs 19900-19923). |
| `asset_packs/base/world/freeway_loops.ide` | 1338 | Real data: SA IDE text `objs ... end`, 16 definitions (IDs 19940-19955). |
| `asset_packs/base/world/freeway_loops.ipl` | 1775 | Real data: SA IPL text `inst ... end`, 16 placement rows (IDs 19940-19955). |
| `asset_packs/base/world/route_anchors.ini` | 3327 | Real data: INI-like section registry, 5 zones + 10 entry/exit anchors. |
| `asset_packs/base/world/provenance.md` | 3072 | Pack-local original-authorship ledger (W05 8-column format), 4 rows, all `shipped-original`. |
| `asset_packs/base/world/README.md` | 7372 | Real doc: formats, ID map, limits, unverified declaration, collision/stream risk, integration notes. |

Unchanged/preserved: `asset_packs/base/world/.gitkeep` (W01 reservation marker), `asset_packs/base/pack.ini`, `asset_packs/base/provenance.md`, `asset_packs/base/README.md`, all `overrides/**`, `raceprops/**`, `src/**`, `tools/**`. `git status --short asset_packs/base docs/reports` shows untracked directories only (`?? asset_packs/base/`, `?? docs/reports/` — pre-existing other lanes' untracked files); no tracked-file diff from W07.

## 2. Formats and limits

- **IDE** (standard SA text subset): `objs` header, rows `id, modelname, txdname, drawdistance, flags` (5 fields), `end` footer. Unique strictly ascending IDs, unique model names, `[a-z0-9_]{1,21}` names, drawdistance > 0.
- **IPL** (standard SA text subset): `inst` header, rows `id, modelname, interior, x, y, z, rx, ry, rz, flags, lod` (11 fields), `end` footer. 1:1 with IDE definitions (no LOD instances in v1), strict 1:1 placement IDs.
- **Route anchors** (INI-like): `[zone.<id>]` (title, district, kind, id_band, anchor_x/y/z, anchor_yaw, anchor_scale, connects_to, status) and `[anchor.<id>]` (zone, kind=entry|exit|waypoint, x, y, z, heading, radius, connects_to, status). `connects_to` = `sa_ls_road_grid` | `sa_ls_freeway_network` | existing zone id.
- **Limits enforced/documented**: ≤ 64 KiB/file (largest 7.4 KiB), ≤ 1024 chars/line, ≤ 64 IDE objects (40), ≤ 64 IPL instances (40), ≤ 16 zones (5), ≤ 32 anchors (10); UTF-8 no BOM, ASCII-only in `.ide/.ipl/.ini` data; `.md` UTF-8; safe lowercase names `[a-z0-9_.-]`, no `..`/drive/UNC tokens; deterministic ordering (IDs ascending; anchors grouped in zone-definition order, sorted within zone by anchor id).

## 3. Counts

| Item | Count |
|---|---|
| IDE object definitions | **40** (24 roads/underground/airport/port/marker + 16 freeway loop) |
| IPL placement rows | **40** (24 + 16, 1:1 with definitions) |
| Zones | **5** (`ls_ext_downtown`, `ls_ext_freeway_loop`, `ls_ext_underground`, `ls_ext_airport`, `ls_ext_port`) |
| Route anchors | **10** (`anc_dt_entry/exit`, `anc_fw_entry/exit`, `anc_ug_entry/exit`, `anc_air_entry/exit`, `anc_port_entry/exit`) |
| Provenance rows | **4** (`world_district_road_rows_original`, `world_freeway_loop_rows_original`, `world_route_anchors_original`, `world_manifest_index_original`) |

## 4. ID map (W01-F3 reserved project range decision)

- SA model-info table bound: **0..19999** (`0x4E20` = 20000 entries) — tree evidence: `src/render/envmap.cpp:333-353` (line 344 comment; bounds check at `0x4C5971`); cited in W03 §1.2/§8.
- **Reserved project range: `19900-19999`** (top 100 IDs of the table), sub-banded:
  - `19900-19910` road extension objects (downtown) — used (11)
  - `19911-19915` underground connector objects — used (5)
  - `19916-19918` airport access objects — used (3)
  - `19919-19921` port access objects — used (3)
  - `19922-19923` race marker/gate objects — used (2)
  - `19924-19939` reserved, unused in v1 (16)
  - `19940-19955` freeway loop objects — used (16)
  - `19956-19979` reserved, unused in v1 (24)
  - `19980-19999` reserved for future W07 / W06-continuation rows (20)
- Used IDs: 40 unique, span 19900-19955. `txdname` groups: `ls_ext_road`, `ls_ext_ug`, `ls_ext_air`, `ls_ext_port`, `ls_ext_marker`, `ls_ext_fw` (names only; **no TXD payloads exist**).
- **UNVERIFIED caveat [OPEN]**: 19900-19999 being unused by vanilla SA v1.0 US and by user modloader/add-on mods is not proven in this tree; W09/W13 audit must confirm before any live load. W05's `overrides/ide|ipl` contain no rows yet, so no collision there.

## 5. Unverified-coordinate declaration

- Every `x,y,z,heading,radius,yaw,scale` in `.ipl` and `route_anchors.ini` is an **illustrative placeholder near east/south Los Santos** (e.g. downtown band x≈2660-2860, y≈-1450..-1200, z≈20; freeway loop x≈2560-3420, y≈-1600..-600, z=32; underground z≈6-10; airport x≈3120-3180, y≈-1960..-1900, z=15; port x≈2560-2620, y≈-2360..-2300, z=8). **No coordinate is claimed road-accurate until drive-tested in-game (plan line 189).** Not snapped to SA road nodes, not elevation-verified, not collision-checked. Validation ownership: R27/R28 coordinate remap/route packs + W09 audit; manual in-game drive test = W09/W11.

## 6. Collision / streaming / rollback notes

- **No COL collision data** in the pack; IDE/IPL rows without authored COL + local DFF/TXD payloads would be non-driveable/fall-through or fault on streaming. **Collision authoring/fallback deferred to W09 audit** (and W13 tools if ever implemented).
- No loader consumes these rows yet (see §7); data is inert text. Streaming/VA risk notes documented in `world/README.md` (32-bit VA, on-demand load gate W10, no new hooks in W07).
- **Rollback**: `worldAssetPackEnable=0` (and `legacyFaithful=1` forces it 0; R03 owns keys), or deleting `asset_packs/base/world/`. Absent-folder boot = base SA unchanged.

## 7. Integration notes

- **W04 loader (read-only observation)**: `src/world/world_assets.h/.cpp` scans `<pack>/overrides/<type>/` only (`textures|models|ide|ipl|timecyc|data` with extension allowlist `.ide/.txt`, `.ipl/.txt`), NOT `<pack>/world/`. These W07 files are therefore **not consumed at runtime** by W04. If W04/W10 wants them read, it needs a bounded reader for these formats, or a user-local copy into `overrides/ide|ipl` via the documented modloader workflow (W03 M1: IDE/IPL text additions need loader hook or user modloader [OPEN]).
- **`pack.ini` (W05-owned, not edited)**: `[content] ide=0 ipl=0` unchanged; W05 owner may flip flags / add a pointer row in `asset_packs/base/provenance.md` in a follow-up. Pack-local ledger `world/provenance.md` covers W07 files meanwhile.
- **W09 audit**: ID range free vs user's game data, static uniqueness (passes here), absent/rollback inertness, absence of binary payloads, provenance column conformance.
- **W10/W11 (P2, gated)**: only relevant if a zone prototype reads `route_anchors.ini`; no runtime dependency exists now.
- **W08/W03**: these are SA-native original rows, not converted MCLA geometry (no RAGE/RW conversion involved).

## 8. Static validation (hardening/data pass)

Assigned validation: static data validation only (data/docs lane; no build). Script: inline/temp Python checker at `%TEMP%/opencode/w07_check.py` (outside repo; not committed), Python 3 stdlib only (`os, re, sys, configparser`). Command: `python "C:/Users/aaaaaaaaa/AppData/Local/Temp/opencode/w07_check.py"` → **PASS (ERRORS: 0, exit 0)**.

Checks performed (all pass on final files):
1. **File set**: exact 8 files + `.gitkeep`; name regex `[a-z0-9_.-]` (README.md allowed convention) + extension allowlist `md|ini|ide|ipl`; sizes (total 22,897 B, max 7,372 B ≤ 64 KiB).
2. **Text hygiene**: strict UTF-8 decode, no BOM, no NUL, no control chars except `\t`, line ≤ 1024 chars, ASCII-only in `.ide/.ipl/.ini`, non-empty; no `..`/drive-letter/UNC tokens in any file or manifest path.
3. **Manifest**: `configparser` strict parse (no duplicate sections/keys); required `[world_data]` keys; `schema=1`, `pack=base`, `origin=original-authored`, `status=unverified`, `coordinates=illustrative-unverified`, range 19900-19999, `id_table_limit=20000`, `rollback=worldAssetPackEnable=0`; `[files]` paths exist and are plain filenames; every dir file listed; required `[files.*]` sections + `path`.
4. **IDE rows**: `objs ... end`; every row exactly 5 fields; IDs int in 19900-19999, strictly ascending, unique; model/txd regex `[a-z0-9_]{1,21}`; model names unique within and across both IDE files; drawdistance > 0; flags ≥ 0. Checked: 24 + 16 = 40 rows.
5. **IPL rows**: `inst ... end`; every row exactly 11 fields; id defined in matching IDE and modelname matches; unique placement IDs; ascending; interior/floats/flags/lod parse; non-negative flags/lod. Checked: 24 + 16 = 40 rows.
6. **Anchors INI**: only `zone.*`/`anchor.*` sections; unique sections; no duplicate keys; required keys per section type; floats parse; radius > 0; `status=unverified` on all; `district=los_santos`; `id_band` within 19900-19999; zone refs and `connects_to` resolve (zone or allowed `sa_*` token); anchor kinds in `entry|exit|waypoint`; unique anchor ids; grouped in zone-definition order and sorted per zone.
7. **Provenance ledger**: 4 rows, exactly 8 columns each, unique ids, `source=original-authored`, `pack=asset_packs/base/world/`, `licence=original`, `status=shipped-original`; matches manifest `[files.provenance] rows=4`.
8. **Manifest↔data cross-check**: all `[counts]` match parsed totals (ide_objects 40, ipl_instances 40, zones 5, anchors 10, per-file counts 24/24/16/16); per-file `rows`/`id_min`/`id_max`/`zones`/`anchors` match; bounds (64/64/16/32) respected; all used IDs unique and in range.

Final checker output: `PROVENANCE ROWS: 4`; `COUNTS: {'ide_objects': 40, 'ipl_instances': 40, 'zones': 5, 'anchors': 10, 'ide_roads_objects': 24, 'ide_freeway_objects': 16, 'ipl_roads_instances': 24, 'ipl_freeway_instances': 16}`; `USED IDS: 40 unique, span 19900-19955`; `ERRORS: 0`.
Iterations before pass: initial run flagged 6 issues — checker itself (uppercase `README.md`, non-ASCII allowed only in `.md`), 22-char model names `ls_ext_road_junction_a/b` → renamed `ls_ext_road_jct_a/b` (≤ 21 chars) in `.ide`/`.ipl`, and anchor ordering rule clarified in README (zone-definition order + per-zone id sort) and checker.

**Skipped (not assigned / unavailable)**: `tools/fast_build.py --fastest` (data only, no code/shader/INI changes), in-game boot / `[World] pack load` receipt (W04 does not read `world/`; no runtime path exists), drive-test/collision/stream regression (deferred W09/W11; plan gate), ID-range verification against live SA data (W09/W13).

## 9. Provenance statement

- All `asset_packs/base/world/` files are original-authored text (`source=original-authored`, `licence=original`, `status=shipped-original` in `world/provenance.md`). Zero Rockstar / MCLA / beta binaries, zero extracted or converted game bytes, zero DFF/TXD/COL/IMG payloads.
- W05's `asset_packs/base/provenance.md` was **not edited**; follow-up optional for W05 owner to add a pointer row. `tools/asset/beta_provenance.md` not edited.

Fix type: data | Duration: 2026-12-25T19:01:41Z-2026-12-25T19:02:47Z | Files: asset_packs/base/world/manifest.ini, asset_packs/base/world/roads_ls_extension.ide, asset_packs/base/world/roads_ls_extension.ipl, asset_packs/base/world/freeway_loops.ide, asset_packs/base/world/freeway_loops.ipl, asset_packs/base/world/route_anchors.ini, asset_packs/base/world/provenance.md, asset_packs/base/world/README.md, docs/reports/world-W07-district-extensions.md
