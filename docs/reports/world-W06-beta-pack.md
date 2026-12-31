# World W06 — beta restoration pack v1 (scaffolding + metadata)

Status: data/docs lane. Write scope honoured: `asset_packs/beta/**`, `tools/asset/beta_provenance.md`, this report only. No source/build/INI/resource edits. No binaries added, no game assets downloaded/extracted. Quiet-window respected; `asset_packs/base/**` read-only (not edited).
Snapshot: 2026-12-25 UTC (start 19:01:20Z). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
Inputs: plan §7.4–§7.5, §9 P1 W06, §11; `docs/reports/world-W02-beta-research.md`; `docs/reports/world-W01-asset-spec.md`; `docs/reports/world-W05-base-pack.md`; `asset_packs/base/{pack.ini,provenance.md}`; `tools/asset/beta_provenance.md`.

## 1. Outcome

W06 v1 delivered as **local-only beta-pack scaffolding + metadata** for the W02 top-8 candidates: manifest template (`pack.ini`), W02-format provenance ledgers (8 rows, all `planned`), per-class placeholder READMEs, candidate map doc, and the W06 v1 ledger filled in `tools/asset/beta_provenance.md`. **No binary/executable/converted/copyrighted payloads**; no manifest entries enabled (`[content]` all `0`); no override data rows emitted (docs placeholders only, safe/original). Runtime loader (`src/world/world_assets.*`, W04) is not landed, so the `betaRestoreEnable` / absent-pack / skip-receipt contract is documented as spec-only, not executed.

## 2. Files created / updated (all inside write scope)

Created:
- `asset_packs/beta/pack.ini` — parseable INI manifest template (schema 1, `name=beta`, `version=1.0.0`, `priority=200` vs base `100`, `kind=beta-restore` vs base `remaster`, `license=byo-local`, `author=local-user`, `targets=sa_1_0_us`); `[content]` all 0; `[limits] max_files=256, max_total_mb=32`; `[provenance] provenance_sheet=tools/asset/beta_provenance.md`.
- `asset_packs/beta/README.md` — policy, layout, `betaRestoreEnable` gate + absent-pack no-op + fail-closed skip receipt contract, scope gate, M2/M3/M4 boundary.
- `asset_packs/beta/provenance.md` — pack ledger, exact 8 columns of `tools/asset/beta_provenance.md`; 8 rows (W02 v1 #1-#8), all `status=planned`.
- `asset_packs/beta/v1-candidates.md` — top-8 candidate map (class, delivery path, source policy, status, fail-closed notes, "explicitly not in v1", expected runtime state).
- `asset_packs/beta/overrides/data/README.md` — placeholder (v1 data-only candidates; handling-free rule; `forbidden_handling_patch`).
- `asset_packs/beta/overrides/textures/README.md` — placeholder (original re-draw in base pack / BYO-local here; container TBD W04).
- `asset_packs/beta/overrides/models/README.md` — placeholder (not v1; M3 boundary).
- `asset_packs/beta/overrides/ide/README.md` — placeholder (additive/amend only).
- `asset_packs/beta/overrides/ipl/README.md` — placeholder (no map landmass changes in v1).
- `asset_packs/beta/overrides/timecyc/README.md` — placeholder (deferred, not v1).

Updated:
- `tools/asset/beta_provenance.md` — status line updated; template rows labelled "examples only — not live rows"; added `## W06 v1 candidate ledger (filled 2026-12-25)` with the same 8 rows as the pack ledger; reworded one existing drive-letter default-path mention to a generic game-dir phrasing (hardening; no rule change).

Unchanged: `asset_packs/base/**` (W05), all source/build/INI/resource files.

## 3. Placeholder vs real metadata (explicit)

| File | Kind |
|---|---|
| `asset_packs/beta/pack.ini` | **Real metadata** (parseable local-BYO manifest template, schema v1). |
| `provenance.md` (pack) + W06 section of `tools/asset/beta_provenance.md` | **Real metadata** (8 ledger rows, all `planned`; none claimed authored/shipped/restored). |
| `README.md`, `v1-candidates.md` | Policy/contract/candidate-map docs. |
| `overrides/*/README.md` | **Placeholders** (documentation only, zero asset bytes, zero override rows). |

`asset_packs/beta/` is 10 files / 19,895 bytes (1 `.ini`, 9 `.md`), all UTF-8 text. `tools/asset/beta_provenance.md` is 9,210 bytes, UTF-8 text. No DFF/TXD/COL/IMG/IDE/IPL/DDS/PNG/SCM/audio/executable files.

## 4. `betaRestoreEnable` contract documented (W02 §6; spec-only until W04)

- Default `0`; `legacyFaithful=1` forces `0`.
- Present only as **user-local** `asset_packs/beta/` copy; absent local manifest with `betaRestoreEnable=1` = identical to off + one-shot `[World] beta pack=absent reason=no_manifest`.
- Fail closed per entry: one-shot `[World] beta skip id=<id> reason=<reason_code>`, continue, never crash. Reason vocabulary documented (missing_file, bad_path, oversize, bad_format, forbidden_handling_patch, type_conflict, unknown_provenance, status_not_loadable, other).
- One-shot enable receipt: `[World] beta enable=<0|1> entries=<n> ok=<n> skipped=<n>`; no per-frame logging.
- Scope gate: only ledger statuses `local-audit` / `restored-local` / `shipped-original` loadable; all 8 current rows `planned` => expected `entries=0 ok=0`.
- Removable/reversible via `betaRestoreEnable=0` or deleting the local pack folder; no save mutation; no SCM/mission/script impact in v1.
- **W01 §3.6 conflict flagged:** vehicle data candidates (`veh_fbitruck_enable`, `veh_freightbox_enable`, `veh_utilitr1_enable`) must stay handling-free or remain local-only doc recipes — handling.cfg/handling edits are invalid in the pack loader (`forbidden_handling_patch`). Recorded in ledger notes and placeholder docs.

## 5. M2 / M3 / M4 boundary

- **M2 (this pack):** beta-SA restoration research + first restored pieces; W06 v1 = metadata/scaffolding only. Original-authored candidates (v1 #5-#8) go to `asset_packs/base/` once authored; BYO-local candidates (v1 #1-#4) stay in user's local `asset_packs/beta/`. No binaries.
- **M3 (not in this pack):** MCLA-LA district conversion spike (BYO/user-run tools, W03/W08 go-no-go, VA/streaming/collision proof); converted MCLA bytes never enter repo or beta pack template.
- **M4 (not in this pack):** blended world / separate-process launcher horizon; report-only (W14).

## 6. Provenance counts

- Pack ledger rows: **8** (2 sources: `user-local-only` = 4, `original-authored` = 4; statuses: `planned` = 8; 0 `local-audit`/`restored-local`/`shipped-original`/`rejected`).
- `tools/asset/beta_provenance.md` W06 section rows: **8**, identical ids/content to pack ledger (verified programmatically).
- Pack/ledger rows for user-local-only: `ped_unused_variants_reenable`, `veh_fbitruck_enable`, `veh_utilitr1_enable`, `veh_freightbox_enable` (pack `asset_packs/beta/`, licence `user-owned-copy`).
- Original-authored rows (pack `asset_packs/base/` per W02 delivery path, tracked for candidate completeness): `map_beta_markers_original`, `tex_beta_hud_icon_original`, `weapon_beta_icon_original`, `prop_crane_downtownls_original` (licence `original`).

## 7. Validation (static only; no build per lane scope)

Command: `python "C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\w06_validate.py"` (temp script outside repo). Checks: file walk; extension allowlist (`md`, `ini` only — no binaries/executables); UTF-8 decode, no NUL; per-file ≤ 64 KiB; line ≤ 1024 chars; no `..` / drive-letter / UNC path tokens (after stripping http(s) URLs); pack.ini parsed both INI-like and Python `configparser`; W01 required keys/regex; base-vs-beta kind/priority distinct; ledger headers/columns compared to template; 8-column row regex validation; row parity across both ledgers; per-class placeholder presence.

Result: **PASS** — 11 files / 29,105 bytes total (10 beta files + tools ledger); 0 errors.
Parse proof: `pack.ini` sections `['pack','content','limits','provenance']`; `[pack]` keys `author, kind, license, name, priority, requires, schema, targets, version`; base `priority=100 kind=remaster` vs beta `priority=200 kind=beta-restore license=byo-local author=local-user`; 8 provenance rows each ledger, rows match `True`; statuses `['planned']`; sources `['original-authored','user-local-only']`.

`git status --short asset_packs/beta tools/asset/beta_provenance.md`: both untracked (new files); no deletes; no edits outside write scope.

Skips (dependencies unavailable): runtime absent-pack boot / `[World] beta ...` receipt execution and W04 pack-load validation — **skipped**, `src/world/` W04 loader not landed; build/`--fastest` **not run** (static data/docs lane, no source changes); local retail command execution — **not run** (see blockers). No `.gitignore` edit attempted (outside write scope).

## 8. Blockers / [OPEN]

- **B1:** Retail local files absent; **ISO dump still arriving on external K volume** — no local presence audit performed. All rows remain `planned`; `local-audit:pending`.
- **B2:** W04 override loader (`src/world/world_assets.*`) not landed — `betaRestoreEnable` gate, absent-pack no-op, and fail-closed skip receipts are documented contract only; runtime proof deferred to W04/W09.
- **B3:** W01 §3.6 forbids handling/physics edits in pack data; vehicle candidates (FBI Truck, Freight Box, Utility Trailer) may not be expressible as handling-free pack entries — needs local audit + decision (loader override vs local recipe only).
- **B4:** Repo `.gitignore` has no `asset_packs/beta/` / game-binary entries (W02 suggestion; repo-level decision outside W06 write scope). The folder currently contains only text placeholders; user payloads must not be committed.
- **B5:** D12 beta scope still OPEN (which cut items to restore) and community-permission assets have no licence proofs (default no-ship).

Fix type: data | Duration: 2026-12-25T19:01:20Z-2026-12-25T19:02:25Z | Files: asset_packs/beta/pack.ini, asset_packs/beta/README.md, asset_packs/beta/provenance.md, asset_packs/beta/v1-candidates.md, asset_packs/beta/overrides/data/README.md, asset_packs/beta/overrides/textures/README.md, asset_packs/beta/overrides/models/README.md, asset_packs/beta/overrides/ide/README.md, asset_packs/beta/overrides/ipl/README.md, asset_packs/beta/overrides/timecyc/README.md, tools/asset/beta_provenance.md, docs/reports/world-W06-beta-pack.md
