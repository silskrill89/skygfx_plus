# asset_packs/beta — W02 v1 candidate map (W06 metadata)

Status: metadata/planning table only. All candidates are **planned**; local retail audit not performed (retail files absent; ISO dump still arriving). No payloads in repo.

Source: `docs/reports/world-W02-beta-research.md` §7 (top-8 v1 candidates), §6 (`betaRestoreEnable` contract). Ledger: `asset_packs/beta/provenance.md` and `tools/asset/beta_provenance.md`.

| # | Ledger id | Candidate | Class | Delivery path | Source policy | Status | Notes / fail-closed gate |
|---:|---|---|---|---|---|---|---|
| 1 | ped_unused_variants_reenable | Curated unused ped variants re-enable (2-4 peds) | data-only | user-local beta pack data override (PEDGRP/IDE/popcycle); no DFF/TXD copied | user-local-only | planned | Local audit pending; conservative list; popcycle balance test; no script. |
| 2 | veh_fbitruck_enable | FBI Truck (FBITRUCK) enable | mixed / data-only if present | user-local beta pack data override | user-local-only | planned | Local audit pending; `forbidden_handling_patch` if handling edit needed; handling-free check required. |
| 3 | veh_utilitr1_enable | Utility Trailer (UTILTR1) enable | mixed / data-only if present | user-local beta pack data override | user-local-only | planned | Local audit pending; towing test; no repo binary. |
| 4 | veh_freightbox_enable | Freight Box (FREIBOX) enable | mixed / data-only if present | user-local beta pack train-consist override | user-local-only | planned | Deferred (train fragility); local audit pending. |
| 5 | map_beta_markers_original | Beta map markers / documentation overlay | data-only (original) | asset_packs/base/ original data/docs | original-authored | planned | Safe shippable path once authored; no Rockstar asset. |
| 6 | tex_beta_hud_icon_original | Original re-drawn unused HUD/radio icon | texture override | asset_packs/base/ original texture (authored from scratch) | original-authored | planned | Original art only; no extraction; placeholder only. |
| 7 | weapon_beta_icon_original | Original cut weapon icon/texture cleanup | texture override | asset_packs/base/ original texture | original-authored | planned | Original art only; no model/binary extraction. |
| 8 | prop_crane_downtownls_original | Construction yard crane prop (Downtown LS) | model override + data-only | asset_packs/base/ original DFF/TXD/COL + IDE/IPL (only if authored) | original-authored | planned | Deferred; needs model/COL tooling (W13) and M3 gating; placeholder only. |

## Explicitly not in v1

Cut missions/scripts, RC Spy, map landmass changes (San Fierro Bay Island, park/dock rework), copyrighted audio/voice, extracted beta models/textures, mission-pack menus, animal AI, casino ownership, car washes, territory-system overhaul (W02 §7).

## Expected runtime state after W04 lands

With the current ledger (all `planned`) and absent local payloads:

- `betaRestoreEnable=0` (default): no pack read; inert.
- `betaRestoreEnable=1`, no local manifest: one-shot `[World] beta pack=absent reason=no_manifest`; identical to off.
- `betaRestoreEnable=1`, manifest present but no promoted rows: `[World] beta enable=1 entries=0 ok=0 skipped=0`; planned rows ignored by scope gate.
- Any invalid/missing entry: one-shot `[World] beta skip id=<id> reason=<reason_code>`; entry skipped, game continues (fail closed).
- `legacyFaithful=1`: forces `betaRestoreEnable=0`.
