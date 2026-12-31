# asset_packs/beta — local-only beta restoration pack (W06 scaffold)

Status: **W06 v1 pack metadata + placeholder layout.** **No binary assets, no payload files, no enabled entries.** No Rockstar/MCLA/beta game data exists in this folder. `pack.ini` is a parseable local-BYO manifest template (schema 1, version 1.0.0); all candidate rows are `planned` in `provenance.md`.

This folder is the repo-side **template/schema** for the user-local beta-restoration override pack of the Definitive San Andreas Edition world lane. The runtime copy lives under the user's game folder (default `<game dir>/asset_packs/beta/`).

## Policy (binding)

- **BYO, local only.** Any beta/retail-derived item is produced by the user from their own legally owned copy and lives only in the user's game folder. Never committed, packaged, or uploaded (plan §7.4.1, W02 rules 1-8).
- **No Rockstar / MCLA / beta binaries in this repo.** No DFF/TXD/COL/IMG/IPL/IDE/audio/script/converted bytes. Text docs/metadata only in `asset_packs/beta/`.
- **Original-authored shippable work lives in `asset_packs/base/`**, not here (W02 v1 #5-#8). Those candidates are tracked in this ledger only for completeness.
- **Amend, don't replace.** Overrides layer on SA assets by name and must be removable.
- **No mission/script changes in v1.** `main.scm`/SCM edits, cut-mission restoration, voice/audio redistribution and mission-pack menus are out of scope (W02 §1, §7).

## Layout

```
asset_packs/beta/
  README.md                 # this file (policy, contract, boundaries)
  pack.ini                  # local-BYO manifest template (priority 200, kind=beta-restore)
  provenance.md             # W02-format ledger (8 rows, all planned)
  v1-candidates.md          # W02 v1 top-8 candidate map + status/receipt notes
  overrides/
    data/README.md          # data-only re-enable candidates (ped/vehicle) - placeholder
    textures/README.md      # original re-draw / BYO-local texture candidates - placeholder
    models/README.md        # model/COL overrides - not v1 (M3 boundary) - placeholder
    ide/README.md           # additive/amend IDE rows - placeholder
    ipl/README.md           # additive/amend IPL rows - placeholder
    timecyc/README.md       # timecyc overlay - out of v1 (deferred) - placeholder
```

## `betaRestoreEnable` contract (W02 §6; loader W04 not landed yet)

Config key `betaRestoreEnable` (0/1, default `0`; owned by config lane R03). Until W04 (`src/world/world_assets.*`) lands, this contract is spec-only; runtime receipts are not yet emitted.

1. **Default off.** Fresh/missing key => `0`. `legacyFaithful=1` forces `betaRestoreEnable=0`.
2. **Absent-pack no-op.** `betaRestoreEnable=1` with no valid local pack/manifest behaves exactly like off, except one one-shot receipt: `[World] beta pack=absent reason=no_manifest`. No spam, no fault.
3. **Local-only content.** The key enables only user-local `asset_packs/beta/` manifests/overrides (and original-authored base-pack entries marked shippable). It never downloads, extracts, or unlocks redistributed assets.
4. **Fail closed per entry.** Invalid manifest entry, missing file, bad path, oversize, unsupported format, unknown/unloadable provenance status, handling patch, or override conflict => skip that entry, emit one one-shot `[World] beta skip id=<id> reason=<reason>`, continue. Never crash on a bad entry.
5. **Removable / reversible.** Set `betaRestoreEnable=0` or delete the local pack folder => base behavior on next boot/load. No save mutation.
6. **No story/mission impact.** Entries requiring SCM/script/reward/logic changes are rejected in v1.
7. **Non-interference.** Beta overrides load after base SA assets and after the base pack (`priority=200` > base `100`, W01 §4.1) and must not alter race gate/menu behavior except optional props/textures.
8. **Receipts (one-shot / change-only, no per-frame logs):**
   - `[World] beta enable=<0|1> entries=<n> ok=<n> skipped=<n>`
   - `[World] beta skip id=<id> reason=<missing_file|bad_path|oversize|bad_format|forbidden_handling_patch|type_conflict|unknown_provenance|status_not_loadable|other>`
   - `[World] beta pack=absent reason=no_manifest`
9. **Scope gate.** Only entries whose ledger row has status `local-audit`, `restored-local`, or `shipped-original` may load. `planned` / `rejected` / unknown rows are ignored. All current rows are `planned` => expected `entries=0 ok=0`.

W01 §3.6 also applies: any pack entry that modifies handling/handling.cfg/vehicle physics is invalid (`reason=forbidden_handling_patch`). W02 vehicle data candidates (`veh_fbitruck_enable`, `veh_freightbox_enable`, etc.) must pass local audit and stay handling-free or remain local-only doc recipes instead of loader overrides.

## Provenance

- Pack-local ledger: `provenance.md` (same 8 columns as `tools/asset/beta_provenance.md`).
- Authority/template: `tools/asset/beta_provenance.md` (W02 format, W06-owned; W06 v1 candidate rows filled).
- W02 research: `docs/reports/world-W02-beta-research.md`; W06 report: `docs/reports/world-W06-beta-pack.md`.
- Local audit note format (W02 rule 7): `local-audit:YYYY-MM-DD|build=1.0US|file=<file>|result=present|absent|partial|notes=`. No copyrighted hashes in public docs; presence/absence only.

## M2 / M3 / M4 boundary

- **M2 (this pack):** beta-SA restoration research + first restored pieces. W06 v1 delivers metadata/scaffolding only: original-authored items go to the base pack, BYO items stay user-local. No binaries.
- **M3 (not in this pack):** MCLA-LA district conversion spike (archive lister, one cherry-picked prop/landmark to RW DFF+TXD+COL). Requires BYO/user-run tools, W03/W08 go/no-go, and VA/streaming/collision proof. Converted MCLA bytes never enter repo or this pack template.
- **M4 (not in this pack):** blended world / separate-process launcher horizon; report-only (W14), outside the beta pack.

## Owners / next lanes

- W04: override-pack loader + `betaRestoreEnable` gate + pack/absent/skip receipts.
- W06 continuation / W13: local presence audit against user's retail archives, promote `planned` rows, handling-free check for vehicle candidates.
- W09: P1 wave check (provenance/no-redistribution/absent-pack boot audit).

*No binaries. No source code. Removable by deleting the local pack folder or setting `betaRestoreEnable=0`.*
