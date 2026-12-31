# Beta restoration provenance ledger (template)

Status: provenance template (W02) + W06 v1 candidate ledger filled. No game binaries/assets are stored in this repo.
Write scope: this file documents provenance only; actual restored assets live locally under the user's game folder.

## Purpose

Track every beta/cut San Andreas item considered or restored by the project so that:
- origin is explicit (original re-author vs user-local BYO vs community-permitted),
- no Rockstar/MCLA/beta binary asset is committed or redistributed by the repo,
- each item is removable and auditable,
- W06 (beta restoration v1) can pick from a vetted list.

Authority: `docs/plans/mcla-sa-definitive-edition-plan.md` §7.4-§7.5, §9 P0/P1 (W02/W06), §14 D12; `docs/reports/larecomp-scaffold-analysis.md` §8(2), §9.3.

## Ledger format (one row per asset/item)

| id | source | pack | licence | evidence link | added date | status | notes |
|---|---|---|---|---|---|---|---|
| `beta_<category>_<slug>` | `original-authored` \| `community-permission` \| `user-local-only` | `asset_packs/base/` \| `asset_packs/beta/` \| `local-only` | `original` \| `user-owned-copy` \| `CC-BY`/etc. (with proof) \| `unknown-no-ship` | URL(s) / report ref / local audit ref | `YYYY-MM-DD` | `planned` \| `local-audit` \| `restored-local` \| `shipped-original` \| `rejected` | short risk/feasibility note |

### Column rules

- **id**: stable slug, lowercase, `[a-z0-9_]+`. Prefix by category: `veh_`, `tex_`, `map_`, `hud_`, `audio_`, `data_`, `prop_`, `ped_`, `weapon_`, `mission_`.
- **source**:
  - `original-authored` — created by this project from scratch (no Rockstar/beta binary copied). May ship in repo/release only if truly original.
  - `community-permission` — third-party asset with explicit, verifiable redistribution permission compatible with project distribution. Do not use without written/licence proof linked in `evidence link`.
  - `user-local-only` — extracted/converted by the user from their own legally owned copy (retail SA, beta disc/build, or other owned title). Never committed, never packaged, never uploaded.
- **pack**: where the file lives at runtime.
  - `asset_packs/base/` — original authored pack shipped by project (only original-authored assets).
  - `asset_packs/beta/` — user-local folder under the game dir (default location under the game's asset_packs folder). **Never committed.**
  - `local-only` — outside pack system (e.g. user IMG/TXD edit); documented only.
- **licence**: legal/use basis. `unknown-no-ship` means do not distribute.
- **evidence link**: at least one public documentation URL (TCRF/GTA Wiki/GTAModsWiki/rockstaruniverse/etc.) or local audit note (`local-audit:YYYY-MM-DD:<machine>`). No warez/leak links.
- **added date**: date row added (UTC, ISO 8601 date).
- **status**: lifecycle state; `shipped-original` is allowed only for `original-authored`.

## Rules for user-supplied / BYO assets (binding)

1. **Never committed.** `asset_packs/beta/` contents, extracted game files, converted binaries, and any Rockstar/MCLA/beta-derived bytes are gitignored and must not appear in commits, PRs, release zips, installers, or issue attachments.
2. **Local path only.** User-supplied beta restorations live under the user's game dir: `asset_packs/beta/` (default) with an optional `pack.ini` manifest. The repo may ship only the manifest *schema* and this provenance template.
3. **User owns the source copy.** `user-local-only` rows require the user to own the source (retail SA disc/Steam/owned build, or owned beta material). The project does not source, mirror, link, or instruct how to obtain copyrighted game data.
4. **Provenance before enablement.** No item is enabled in a distributed pack without a ledger row containing source, licence, evidence link, and risk note. Missing provenance => `status=rejected` for shipping.
5. **Removable.** Deleting `asset_packs/beta/` (or setting `betaRestoreEnable=0`) must return the game to base behavior. No save-breaking hard dependency.
6. **No mission-script redistribution.** SCM/script/main.scm edits or compiled mission scripts derived from cut/beta binaries are out of scope for v1 and must not be redistributed. Data-only/texture/model overrides only, unless a later decision explicitly approves original re-authored scripts.
7. **Local audit note format.** When verifying against a local copy, record: `local-audit:YYYY-MM-DD|build=1.0US|file=<gta3.img/models/gta3.img etc>|result=present|absent|partial|notes=`. Do not record hashes of copyrighted game files in public docs unless required for a non-redistributable local workflow; prefer presence/absence.
8. **Community assets.** `community-permission` requires explicit licence proof (screenshot/link to licence text + author permission). "Publicly posted" is not permission.

## Suggested gitignore entries (for game-dir / local workflows)

```
asset_packs/beta/
asset_packs/*/user/
*.dff
*.txd
*.col
*.ipl
*.ide
*.ifp
*.img
*.rrr
*.scm
```

(Repo-level gitignore decision is owned by the implementing lane; this is the policy requirement.)

## Template rows (examples only — not live rows)

| id | source | pack | licence | evidence link | added date | status | notes |
|---|---|---|---|---|---|---|---|
| veh_fbitruck_unused | user-local-only | asset_packs/beta/ | user-owned-copy | https://gta.fandom.com/wiki/FBI_Truck ; local-audit:pending | 2026-12-25 | planned | Model/handling present in some copies? verify locally; no repo binary. |
| tex_ogloc_house_beta | original-authored | asset_packs/base/ | original | https://tcrf.net/Grand_Theft_Auto:_San_Andreas/Unused_Mission-Related_Content (context only) | 2026-12-25 | planned | Example only: only ship if texture is newly authored from references, not extracted. |
| data_rio_handling | user-local-only | local-only | user-owned-copy | https://gta.fandom.com/wiki/Rio | 2026-12-25 | rejected | Handling-only leftover; no visible restoration value without model; keep as research note. |

## W06 v1 candidate ledger (filled 2026-12-25)

Scope: W02 top-8 v1 candidates. All rows `planned`; local retail audit not performed (retail files absent; ISO dump still arriving). No payloads committed. Pack-local copy: `asset_packs/beta/provenance.md`.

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
