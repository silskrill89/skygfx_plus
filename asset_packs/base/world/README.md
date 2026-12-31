# asset_packs/base/world — SA district extension data (W07)

Status: **original-authored text data only** (IDE/IPL-style rows + route anchors + index + pack-local ledger). No binary assets, no DFF/TXD/COL/IMG payloads, no Rockstar/MCLA/beta data. Nothing here is loaded at runtime yet: the W04 loader (`src/world/world_assets.*`) scans only `overrides/<type>/` under a pack; `world/` is not consumed by W04. Treat all placement as **ILLUSTRATIVE / UNVERIFIED**.

## Files

| File | Format | Rows | Purpose |
|---|---|---|---|
| `manifest.ini` | INI-like sections | index | Index/manifest: file list, counts, ID map, limits, status. |
| `roads_ls_extension.ide` | SA IDE text (`objs ... end`) | 24 objects (19900-19923) | LS downtown extension, underground connectors, airport/port access, race markers. |
| `roads_ls_extension.ipl` | SA IPL text (`inst ... end`) | 24 instances (19900-19923) | Text placement rows matching the road IDE definitions. |
| `freeway_loops.ide` | SA IDE text (`objs ... end`) | 16 objects (19940-19955) | One conceptual LS east freeway loop (straights/curves/overpasses/ramps/merges). |
| `freeway_loops.ipl` | SA IPL text (`inst ... end`) | 16 instances (19940-19955) | Text placement rows matching the freeway IDE definitions. |
| `route_anchors.ini` | INI-like sections | 5 zones + 10 anchors | Zone transforms and entry/exit route anchors for race route authoring (R27/R28). |
| `provenance.md` | Markdown ledger (W05 columns) | 4 rows | Pack-local original-authorship ledger for `world/` (W05 ledger not edited). |

## IDE format (standard SA text, subset used here)

```
objs
<id>, <modelname>, <txdname>, <drawdistance>, <flags>
end
```

- 5 comma-separated fields per data row. `id` int in the reserved range; `modelname`/`txdname` `[a-z0-9_]{1,21}`; `drawdistance` positive int; `flags` int (0 in v1).
- No other IDE sections (`tobj`, `anim`, `2dfx`, `path`, etc.) are authored in v1.

## IPL format (standard SA text, subset used here)

```
inst
<id>, <modelname>, <interior>, <x>, <y>, <z>, <rx>, <ry>, <rz>, <flags>, <lod>
end
```

- 11 comma-separated fields per data row. `id`+`modelname` must match an `objs` row; `interior` int (0 = exterior); x/y/z/rx/ry/rz floats; `flags`/`lod` ints (0 = none).
- IDs are not reused for LOD instances in v1; one instance per definition.
- Binary IPL/streamed IPL is **not** authored (text only).

## Route anchor format

```
[zone.<zone_id>]      title, district, kind, id_band, anchor_x, anchor_y, anchor_z, anchor_yaw, anchor_scale, connects_to, status
[anchor.<anchor_id>]  zone, kind(entry|exit|waypoint), x, y, z, heading, radius, connects_to, status
```

- Section names unique; `anchor.zone` must reference an existing `zone.<id>`; `connects_to` is either `sa_ls_road_grid`, `sa_ls_freeway_network`, or an existing `zone.<id>`.
- `id_band` must lie within the reserved ID range.

## Reserved project model ID range (W01-F3)

- SA model-info table bound: **0..19999** (`0x4E20` = 20000 entries) — evidence: `src/render/envmap.cpp:344-350` (tree comment; `docs/reports/world-W03-world-spike.md` §1.2/§8).
- **Reserved project range (W07 decision): `19900-19999`** (top 100 IDs of the table), sub-banded:
  - `19900-19910` road extension objects (downtown) — used
  - `19911-19915` underground connector objects — used
  - `19916-19918` airport access objects — used
  - `19919-19921` port access objects — used
  - `19922-19923` race marker/gate objects — used
  - `19924-19939` reserved (unused in v1)
  - `19940-19955` freeway loop objects — used
  - `19956-19979` reserved (unused in v1)
  - `19980-19999` reserved for future W07/W06-continuation rows
- **UNVERIFIED caveat:** that 19900-19999 is unused by the vanilla SA v1.0 US install or by user modloader/add-on mods is **not proven in this repo** [OPEN]. W09/W13 audit must confirm no ID collision against the user's game data before any row is loaded into a running game. Range avoids `overrides/ide|ipl` W05 area (W05 added no IDE/IPL rows yet).

## Limits (bounded; W01 §5 aligned)

- Max file size in `world/`: **64 KiB** per file (all current files are far below; largest is < 8 KiB).
- Max line length: **1024** characters.
- Max rows: **64 IDE objects**, **64 IPL instances**, **16 zones**, **32 anchors** (current: 40 / 40 / 5 / 10).
- Encoding: UTF-8 without BOM; ASCII only in v1; no NUL/control bytes; no binary files; names/paths `[a-z0-9_./-]` only, lowercase, no `..`, no drive letters, no UNC.
- Deterministic ordering: IDE/IPL rows ascending by `id`; anchors grouped in zone-definition order, anchors within a zone sorted by anchor id; manifest sections fixed order. Checked statically.

## Coordinates — ILLUSTRATIVE / UNVERIFIED

- All `x,y,z,heading,radius,yaw` values in `.ipl` and `route_anchors.ini` are **placeholders near east/south Los Santos** authored for shape only.
- **No coordinate is claimed road-accurate until drive-tested in-game** (plan line 189). None is snapped to SA road nodes, checked against SA terrain heights, or verified for collision.
- R27 (coordinate remap) / R28 (route packs) / W09 audit own coordinate validation; drive-test is a manual in-game step (W09/W11), not done here.

## Collision / streaming risk notes

- **No collision (COL) data exists** in this pack. Loaded IDE/IPL rows without matching COL would be non-driveable or fall-through geometry. Collision authoring/fallback is **deferred to W09 audit** (and W13 tools if ever implemented); do not load these rows in a live game without COL + model payloads present locally.
- **No DFF/TXD payloads exist**: IDE objects reference model/TXD names that do not exist in vanilla SA. Loading these rows without locally supplied original/BYO models risks `CModelInfo`/streaming faults (W03 §1.3: no `CFileLoader`/`CIplStore` hooks in tree; IDE/IPL text additions need a loader hook or user modloader workflow [OPEN]).
- **Streaming/VA**: SA is 32-bit; any future load path must be on-demand and bounded (W03 §5 risk table; W10 gate). W07 adds no streaming hooks and no runtime code.
- **Absent-pack/rollback**: data is inert text; rollback is `worldAssetPackEnable=0` (and `legacyFaithful=1` forces it 0), or deleting `world/`. Game must run identically with this folder absent.

## Integration notes

- **W04 loader**: currently scans `overrides/ide|ipl|textures|models|timecyc|data` only, NOT `world/`. If W04/W10 later wants to consume `world/`, it needs a bounded reader for these formats (or the rows copied into a user-local `overrides/ide|ipl` workflow). `pack.ini` `[content]` flags (W05-owned) are **not** modified by W07; W05's `pack.ini` still has `ide=0 ipl=0` (W05 owner may flip them in a follow-up if desired).
- **W09 audit**: verify ID range free, no duplicate IDs/anchors (static check here passes), atomic absence/rollback, no collision/stream regression when rows are absent (inert).
- **W10/W11**: only relevant if a gated zone prototype reads `route_anchors.ini`; no runtime dependency exists now.
- **W03/W08**: blocks W08's RAGE→RW conversion; these rows are SA-native original data, not converted MCLA geometry.

## Provenance

- All files here are `original-authored`, `licence=original`, ledger `asset_packs/base/world/provenance.md`.
- Zero Rockstar/MCLA/beta binary assets or converted game bytes. BYO-local-only rule from `asset_packs/base/README.md` applies unchanged.
