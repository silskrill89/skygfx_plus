# asset_packs/base — original remaster override pack (W01 scaffold)

Status: **W05 v1 pack metadata + placeholder layout** (W01 scaffold extended). **No binary assets yet.** No Rockstar/MCLA/beta game data. `pack.ini` is real, parseable manifest metadata (schema 1, version 1.0.0); everything else is placeholder documentation until original payloads are authored and recorded in `provenance.md`.

This folder is the repo-side home for the **original, shippable** base asset-override pack for the Definitive San Andreas Edition world-expansion/remaster lane.

## Policy (binding)

- **No Rockstar / MCLA / beta binaries in this repo.** Never commit or ship extracted/converted game assets. (Plan §2.7, §7.4.1, §12.1)
- **Original-only here.** Files placed under `asset_packs/base/` for release must be project-authored original data/assets (or original-generated). User-owned conversions from MCLA/beta/newer titles are **BYO-local only** and must live in the user's local game folder, not in git. (Plan §7.4.1–§7.4.2)
- **Amend, don't replace.** Overrides layer on SA assets by name (TXD/DFF/IDE/IPL/timecyc/data) and must be removable. Game must run with this pack absent. (Plan §7.4.3)
- **No asset bytes in the ASI.** ASI reads manifest/mapping only; content is loose files. (Plan §7.4.4)

## Layout (v1 spec)

See `docs/reports/world-W01-asset-spec.md` for the full W01 spec.

```
asset_packs/base/
  README.md                 # this file
  pack.ini                  # manifest (INI-like, no JSON) — schema/name/version/priority/requires/author/targets
  overrides/
    textures/               # texture-by-name overrides (original only in repo)
    models/                 # DFF/model overrides (original only in repo; BYO conversions local-only)
    ide/                    # additive IDE rows (text)
    ipl/                    # additive IPL placement rows (text)
    timecyc/                # timecyc overlay data (text; only if loader supports)
    data/                   # handling-free class/zone metadata (NO handling.cfg edits)
  world/                    # SA district extensions / roads / freeway loops (W07, IDE/IPL data)
  raceprops/                # original race prop assets (small/original)
```

## Manifest

`pack.ini` is required before loader use (W04). Required keys: `schema, name, version, priority, author, license, targets` in `[pack]`. Repo packs must declare `license=original`.

## Provenance

- **W05 base-pack ledger:** `provenance.md` in this folder uses the `tools/asset/beta_provenance.md` ledger columns and lists every planned/shipped original override (`source=original-authored`, `licence=original`, `status=planned|shipped-original`). No row is `shipped-original` until the real original payload exists in this folder.
- Any non-original/BYO/beta-restored item requires a `tools/asset/beta_provenance.md` entry (format defined by W02; see plan §10 W02 / §11 lock). That file is W06-owned and not edited by W05.
- Do not add entries for third-party binaries to git; provenance tracks local/user-run items and original authorship decisions.

## Receipts (W04)

Loader emits: `[World] pack load pack=<name> ver=<ver> files=<n> ok=<0|1> reason=<...>` (see W01 spec §7).

## Owners / next lanes

- W01 (this): spec + scaffold.
- W04: loader (`src/world/world_assets.*`) + manifest reader + receipt.
- W05 (done: metadata/placeholder layer): real `pack.ini`, `provenance.md` ledger, per-directory placeholder docs. Original texture/prop payloads remain to be authored (rows `planned` in `provenance.md`; `[content]` flags stay 0 until then).
- W07: `world/` IDE/IPL extensions.

*No binaries. No source code. Removable by deleting the pack folder / `worldAssetPackEnable=0`.*