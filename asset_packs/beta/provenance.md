# asset_packs/beta — provenance ledger (W06)

Status: local-only beta-restoration pack ledger (template + W02 v1 candidate rows). All rows are `planned`; no payload exists in this folder.
Columns and status values follow `tools/asset/beta_provenance.md` (W02 template, W06-owned authority).
Scope rule (plan §7.4, W02 §1): this pack is **local-only / BYO**. Rockstar / MCLA / beta binaries are never committed; `source=user-local-only` rows describe content the user may place in their own game-folder `asset_packs/beta/` after local audit. Original-authored candidates (W02 v1 #5-#8) live in `asset_packs/base/` once authored and are listed here for v1 candidate-ledger completeness only.
Machine note: `pack.ini` `[content]` flags stay `0`; all rows `status=planned` (loader scope gate ignores them until promoted to `local-audit`, `restored-local`, or `shipped-original` with a real payload/provenance update).

## Ledger

| id | source | pack | licence | evidence link | added date | status | notes |
|---|---|---|---|---|---|---|---|
| ped_unused_variants_reenable | user-local-only | asset_packs/beta/ | user-owned-copy | docs/reports/world-W02-beta-research.md §3.5, §7; local-audit:pending | 2026-12-25 | planned | W02 v1 #1: curated 2-4 unused ped variants re-enabled via local PEDGRP/IDE/popcycle data only; no DFF/TXD copied. Retail presence unverified; conservative list after local audit. |
| veh_fbitruck_enable | user-local-only | asset_packs/beta/ | user-owned-copy | https://gta.fandom.com/wiki/FBI_Truck ; docs/reports/world-W02-beta-research.md §3.3, §7; local-audit:pending | 2026-12-25 | planned | W02 v1 #2: enable FBITRUCK only if present in retail archives. Handling-free rule (W01 §3.6): no handling.cfg/handling edits in pack; `forbidden_handling_patch` applies. No repo binary. |
| veh_utilitr1_enable | user-local-only | asset_packs/beta/ | user-owned-copy | https://gta.fandom.com/wiki/Utility_Trailer_(3D_Universe) ; docs/reports/world-W02-beta-research.md §3.3, §7; local-audit:pending | 2026-12-25 | planned | W02 v1 #3: enable UTILTR1 only if present; towing sanity test required; no repo binary. |
| veh_freightbox_enable | user-local-only | asset_packs/beta/ | user-owned-copy | https://gta.fandom.com/wiki/Freight_Box ; docs/reports/world-W02-beta-research.md §3.3, §7; local-audit:pending | 2026-12-25 | planned | W02 v1 #4 (deferred): FREIBOX train-consist override; train system fragile. No repo binary. |
| map_beta_markers_original | original-authored | asset_packs/base/ | original | docs/plans/mcla-sa-definitive-edition-plan.md §7.4; docs/reports/world-W02-beta-research.md §7 | 2026-12-25 | planned | W02 v1 #5: original-authored beta map markers / documentation overlay only; no Rockstar art or binaries. Shippable only in base pack once authored (W05 ledger convention). |
| tex_beta_hud_icon_original | original-authored | asset_packs/base/ | original | https://tcrf.net/Grand_Theft_Auto:_San_Andreas ; docs/reports/world-W02-beta-research.md §3.8, §7 | 2026-12-25 | planned | W02 v1 #6: original re-drawn unused HUD/radio icon texture; no extraction from Rockstar beta files. Placeholder only. |
| weapon_beta_icon_original | original-authored | asset_packs/base/ | original | https://tcrf.net/Grand_Theft_Auto:_San_Andreas ; docs/reports/world-W02-beta-research.md §3.4, §7 | 2026-12-25 | planned | W02 v1 #7: original re-drawn cut weapon icon/texture cleanup; model swaps remain BYO-local only. Placeholder only. |
| prop_crane_downtownls_original | original-authored | asset_packs/base/ | original | https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas ; docs/reports/world-W02-beta-research.md §3.2, §7 | 2026-12-25 | planned | W02 v1 #8 (deferred): original construction-yard crane prop; needs authored DFF/TXD/COL plus IDE/IPL; model/COL gated per W03/W13 and M3 boundary. Placeholder only. |

## Rules for rows in this pack

- `source=user-local-only` items belong in the user's local game-folder copy of this pack only; never commit them, never package them. `licence=user-owned-copy`; missing licence/evidence => `rejected`.
- Only rows with status `local-audit`, `restored-local`, or `shipped-original` are loadable by the W04 loader scope gate (W02 §6 rule 9). `planned` / `rejected` rows are ignored.
- `source=original-authored` rows with `pack=asset_packs/base/` are recorded for W06 candidate tracking; their file goes under the base pack only when authored and must satisfy the base-pack ledger rules.
- No mission/script (`SCM`) rows in v1; script-requiring candidates are rejected by contract.
- Update the same row (`status`, `notes`) in this file and in `tools/asset/beta_provenance.md` in the change that promotes an item.
