# asset_packs/base — provenance ledger (W05)

Status: original-authorship ledger for the `base` pack (shippable metadata + planned original overrides only).
Columns and status values follow `tools/asset/beta_provenance.md` (W02 template; that file is W06-owned and is not edited here).
Scope rule (plan §7.4, W01 §1): this pack ships **original-authored** work only. Rockstar / MCLA / beta binaries are never committed; user-owned conversions are BYO-local only (never listed as shippable here).
No item is claimed verified, authored, or shipped until its status is updated and the actual original file exists in this pack with a matching row.
Machine note: `pack.ini` `[content]` flags stay `0` until real original payloads are added; all rows below are `planned` (placeholder stubs only, no binary bytes in repo).

## Ledger

| id | source | pack | licence | evidence link | added date | status | notes |
|---|---|---|---|---|---|---|---|
| tex_road_markings_original | original-authored | asset_packs/base/ | original | docs/plans/mcla-sa-definitive-edition-plan.md §7.4; docs/reports/world-W05-base-pack.md | 2026-12-25 | planned | Lane lines / arrows / crosswalk texture set authored from scratch by the project. Placeholder stub only (`overrides/textures/README.md`); no DDS/TXD payload yet. Texture-by-name target keys to be confirmed against SA assets when authored. |
| tex_start_grid_decal_original | original-authored | asset_packs/base/ | original | docs/plans/mcla-sa-definitive-edition-plan.md §7.4; docs/reports/world-W05-base-pack.md | 2026-12-25 | planned | Race start-grid decal authored from scratch. Placeholder stub only; no binary payload. |
| tex_road_sign_generic_original | original-authored | asset_packs/base/ | original | docs/plans/mcla-sa-definitive-edition-plan.md §7.4; docs/reports/world-W05-base-pack.md | 2026-12-25 | planned | Original generic road/race-direction sign faces (no real-world or Rockstar artwork copied). Placeholder stub only; no binary payload. |
| prop_race_gate_arch_original | original-authored | asset_packs/base/ | original | docs/plans/mcla-sa-definitive-edition-plan.md §7.4; docs/reports/world-W05-base-pack.md | 2026-12-25 | planned | Start/finish arch or checkpoint gate mesh. Placeholder stub only (`raceprops/README.md`); DFF authoring is gated (plan §7.5 M1/M3; W13 tooling). May instead be drawn by `race_render.cpp` with no asset. |
| prop_race_arrow_billboard_original | original-authored | asset_packs/base/ | original | docs/plans/mcla-sa-definitive-edition-plan.md §7.4; docs/reports/world-W05-base-pack.md | 2026-12-25 | planned | Directional arrow/checker billboard. Placeholder stub only; may instead be drawn by `race_render.cpp` with no asset. |

## Rules for rows in this pack

- `source=original-authored`, `licence=original`, `pack=asset_packs/base/`, and `status=shipped-original` are the only combination allowed for files committed under `asset_packs/base/`.
- Any row needing third-party bytes is `user-local-only` → `pack=local-only` or `asset_packs/beta/` → never committed here (see `tools/asset/beta_provenance.md` rules 1–8).
- Missing or stale row ⇒ item must not ship. Update the row (`status=shipped-original`, add file path under `notes`) in the same change that adds a real original payload.
