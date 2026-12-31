# asset_packs/base/world — provenance ledger (W07)

Status: pack-local original-authorship ledger for the W07 SA district extension data under `asset_packs/base/world/`.
Columns and status values follow the W05 ledger (`asset_packs/base/provenance.md`), which follows `tools/asset/beta_provenance.md` (W02 template; W06-owned, not edited here). The W05 files (`pack.ini`, `provenance.md`, `README.md`) are **not edited** by W07; this file is the W07-owned ledger for `world/` only.
Scope rule (plan §7.4, W01 §1): original-authored text data only. No Rockstar / MCLA / beta binary assets; no DFF/TXD/COL/IPL/IDE bytes extracted from any game. All placement rows and anchors are illustrative/unverified (plan line 189).

## Ledger

| id | source | pack | licence | evidence link | added date | status | notes |
|---|---|---|---|---|---|---|---|
| world_district_road_rows_original | original-authored | asset_packs/base/world/ | original | docs/reports/world-W07-district-extensions.md; docs/plans/mcla-sa-definitive-edition-plan.md §9 P1 W07 | 2026-12-25 | shipped-original | `roads_ls_extension.ide` + `.ipl`: 24 IDE object definitions (IDs 19900-19923) and 24 text IPL placement rows. Original-authored text rows only; coordinates illustrative/unverified; no DFF/TXD/COL payloads. |
| world_freeway_loop_rows_original | original-authored | asset_packs/base/world/ | original | docs/reports/world-W07-district-extensions.md; docs/plans/mcla-sa-definitive-edition-plan.md §9 P1 W07 | 2026-12-25 | shipped-original | `freeway_loops.ide` + `.ipl`: 16 IDE object definitions (IDs 19940-19955) and 16 text IPL placement rows for one conceptual LS east freeway loop. Original-authored text rows only; illustrative/unverified; no binary payloads. |
| world_route_anchors_original | original-authored | asset_packs/base/world/ | original | docs/reports/world-W07-district-extensions.md; docs/plans/mcla-sa-definitive-edition-plan.md §9 P1 W07 | 2026-12-25 | shipped-original | `route_anchors.ini`: 5 zone anchors + 10 entry/exit route anchors. Original-authored data; illustrative/unverified coordinates, not snapped to SA road nodes. |
| world_manifest_index_original | original-authored | asset_packs/base/world/ | original | docs/reports/world-W07-district-extensions.md | 2026-12-25 | shipped-original | `manifest.ini` + `README.md`: index, ID map, counts, limits, format notes. Original-authored metadata, no payload. |

## Rules for rows in this pack

- Only `source=original-authored`, `licence=original`, `pack=asset_packs/base/world/` rows are allowed for files committed under `asset_packs/base/world/`.
- Any row needing third-party bytes (converted MCLA district geometry/textures, beta map pieces) is BYO/user-local only and must never appear here (see `tools/asset/beta_provenance.md`; W05 policy).
- Update the row in the same change that adds/renames a real file under `asset_packs/base/world/`.
- W05 follow-up (not done here, W05-owned): `asset_packs/base/provenance.md` may add a pointer row to this pack-local ledger; W07 deliberately did not edit it.
