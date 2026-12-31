# World W05 — original base asset-override pack v1 (scaffolding + metadata)

Status: data/docs lane. Write scope honoured: `asset_packs/base/**` and this report only. No source/build/INI/resource edits. No binaries added.
Snapshot: 2026-12-25 UTC (start 19:00:18Z). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
Inputs: plan §7.4–§7.5, §9 P1 (W05), §10 W05, §11; `docs/reports/world-W01-asset-spec.md`; `docs/reports/world-W02-beta-research.md`; `docs/reports/world-W03-world-spike.md`; `asset_packs/base/{pack.ini,README.md}`; `tools/asset/beta_provenance.md` (read-only; W06-owned, not edited).

## 1. Outcome

W05 row delivered as **shippable pack scaffolding + real manifest metadata + provenance ledger + placeholder documentation** for the four W05 asset classes (road markings, road signs, race props, start-grid decal). **No binary payloads were fabricated or added**; all planned override items are recorded as `planned` (original-authored) in the pack ledger. `pack.ini [content]` flags remain `0` until original payloads actually exist (truthful manifest accounting per W01 §2.2).

## 2. Files created / updated (all inside write scope)

Updated:
- `asset_packs/base/pack.ini` — concrete manifest: `schema=1`, `name=base`, `version=1.0.0` (was 0.1.0), `priority=100`, `requires=`, `author=skygfx_plus`, `license=original`, `kind=remaster`, `targets=sa_1_0_us`; `[content]` all `0`; `[limits] max_files=512`, `max_total_mb=64`; `[provenance]` notes + `provenance_sheet=tools/asset/beta_provenance.md`.
- `asset_packs/base/README.md` — W01 content preserved; status updated to W05 metadata layer; provenance section points to pack-local `provenance.md`; owners/next-lanes line updated.

Created:
- `asset_packs/base/provenance.md` — pack ledger using the exact 8 columns of `tools/asset/beta_provenance.md` (`id | source | pack | licence | evidence link | added date | status | notes`). 5 rows, all `original-authored / asset_packs/base/ / original / planned`:
  - `tex_road_markings_original`, `tex_start_grid_decal_original`, `tex_road_sign_generic_original`, `prop_race_gate_arch_original`, `prop_race_arrow_billboard_original`.
- `asset_packs/base/raceprops/README.md` — placeholder doc (no props).
- `asset_packs/base/overrides/textures/README.md` — placeholder doc + planned original texture set.
- `asset_packs/base/overrides/models/README.md` — empty placeholder (BYO conversions local-only; DFF loader HOLD per W03).
- `asset_packs/base/overrides/ide/README.md` — empty placeholder (additive rows only; world/ belongs to W07).
- `asset_packs/base/overrides/ipl/README.md` — empty placeholder (additive rows only).
- `asset_packs/base/overrides/timecyc/README.md` — empty placeholder (deferred per W01-F4).
- `asset_packs/base/overrides/data/README.md` — empty placeholder (handling-free metadata only).

Unchanged / preserved: W01 `.gitkeep` files in all `overrides/*` subdirs, `raceprops/`, `world/` (`asset_packs/base/world/` is W07-only and was not touched). `tools/asset/beta_provenance.md` not edited (W06 lock).

## 3. Placeholder vs real metadata (explicit)

| File | Kind |
|---|---|
| `asset_packs/base/pack.ini` | **Real metadata** (parseable manifest, schema v1) — no payload declaration yet (`[content]` all 0). |
| `asset_packs/base/provenance.md` | **Real metadata** (ledger rows) — all rows `status=planned`, none claimed authored/shipped. |
| `asset_packs/base/README.md`, `provenance.md` policy sections | Real policy/guidance built on W01. |
| `overrides/*/README.md`, `raceprops/README.md`, `.gitkeep`s | **Placeholders** (documentation only, zero asset bytes, zero override rows). |
| `world/.gitkeep` | W01 reservation marker; W07 owns content. |

No TXD/DDS/DFF/COL/IMG/IDE/IPL/PNG/executable payloads exist in the pack. `asset_packs/base/` is 18 files / 12,501 bytes, all UTF-8 text or empty `.gitkeep`.

## 4. Validation (static only; no build per lane scope)

Validation assigned: static checks of pack.ini / provenance; data/docs only, no build needed. W04 (`src/world/world_assets.*`) has **not** landed in this tree (`src/world/` absent), so runtime `[World] pack load` receipt / absent-pack boot **not run (skipped, dependency unavailable)**.

Check script (temp, outside repo): parse `pack.ini` as INI-like (sections, `key=value`, `#`/`;` comments) and as Python `configparser`; enforce W01 §2.2 required keys/regex (`name=[a-z0-9_-]{1,32}` and == folder name, `schema=1`, semver `version`, `priority` int 0..32767, `license=original`, `targets` contains `sa_1_0_us`); walk every file: extension allowlist (`md|ini|txt` + `.gitkeep`), UTF-8 decode, no NUL, per-file ≤ 64 KiB, line ≤ 1024 chars, no binary extensions, no `..` / drive-letter / UNC path tokens; provenance header columns compared to W02 template; rows regex-checked.

Result: **PASS** (`pack.ini sections: ['pack','content','limits','provenance']`, ConfigParser parses same `[pack]`, 5 provenance data rows, 18 files / 12,501 bytes, 0 errors). Earlier run flagged two false positives (`../provenance.md` relative doc links and long markdown table rows) — doc links were reworded to "pack root `provenance.md`"; line bound set to 1024 chars (table rows up to ~435 chars, bounded text).

`git status --short asset_packs/base`: untracked directory (new files; no deletes). No edits outside scope.

## 5. Provenance statement

- All items in `asset_packs/base/provenance.md` are `source=original-authored`, `licence=original`, `status=planned`; none is `shipped-original` and no binary asset exists yet.
- **Zero Rockstar / MCLA / beta binary assets** or converted game bytes committed or referenced. BYO-local-only rule restated in every placeholder doc; user-converted textures/props must never be placed in this repo folder (W01 §1, plan §7.4).
- `tools/asset/beta_provenance.md` (W06-owned) remains the authority for any non-original/BYO/beta item; this pack adds only an original-authorship ledger in the same columns and `pack.ini` still references the W02 sheet.

## 6. Carry-forward / [OPEN]

- Real original payloads (road markings, start-grid decal, sign faces, race props) still to be authored with original tooling; when added, update `provenance.md` row to `shipped-original` + path, flip `[content]` flag, add a bounded payload record. Texture container `.dds`-by-name vs `.txd` pending W04 (W01-D13/F2).
- Reserved project IDE/IPL ID range pending W07 (W01-F3); `asset_packs/base/world/` stays W07-only.
- Runtime pack-load/removal proof deferred to W04 + W09.

Fix type: data | Duration: 2026-12-25T19:00:18Z-2026-12-25T19:01:00Z | Files: asset_packs/base/pack.ini, asset_packs/base/README.md, asset_packs/base/provenance.md, asset_packs/base/raceprops/README.md, asset_packs/base/overrides/textures/README.md, asset_packs/base/overrides/models/README.md, asset_packs/base/overrides/ide/README.md, asset_packs/base/overrides/ipl/README.md, asset_packs/base/overrides/timecyc/README.md, asset_packs/base/overrides/data/README.md, docs/reports/world-W05-base-pack.md
