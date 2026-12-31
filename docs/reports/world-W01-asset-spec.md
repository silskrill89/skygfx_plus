# world-W01 — Asset policy + override-pack specification (Definitive Edition world lane)

Status: docs-only spec. Lane: `doc-writer` (W01). No source, INI, build or resource edits.
Snapshot: 2026-12-25 UTC. Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`).
Write scope (this lane only): `docs/reports/world-W01-asset-spec.md`, `asset_packs/base/README.md`, minimal `asset_packs/base/` skeleton (`.gitkeep`/layout markers). (§10 W01; §11 lock)

Inputs read (required):
- `docs/plans/mcla-sa-definitive-edition-plan.md` — §7.4–§7.5 (asset strategy, blended map), §9 P0, §10 W01–W05/W08/W13, §11 locks, §15 P0 lock addendum. Also §1–§2 (pillars/priority), §4 (LARecomp BYO/licence boundary), §7.1–§7.3 (data sources, importer, ladder), §8.2/§8.6 (config/constraints), §12–§14 (acceptance/risks/decisions).
- `docs/reports/larecomp-scaffold-analysis.md` — §0 (corrections), §2 (licence reuse boundary), §3 (MCLA race anatomy, reference-only), §8 (asset pipeline feasibility + ladder), §9 (priority-adjusted next steps).

Precedence (per plan): companion wins on LARecomp facts; this plan wins on skygfx_plus integration/compat constraints. (§5 note; plan header)

Evidence labels: **[V]** read in live tree/plan/report; **[INF]** spec proposal consistent with plan (not source-proven runtime fact); **[OPEN]** decision pending.

---

## 1. BYO-local-only rule (binding)

### 1.1 Non-negotiable policy

- **No Rockstar / MCLA / beta binary assets in the repo or release.** The repo ships only original data (authored routes, original overrides) and code. (§2 pillar 7; §7.1 "Never bundled in repo or release"; §7.4 policy 1; §9 P0 acceptance "no binary assets added to repo"; §12.1/12.12)
- **Bring-your-own (BYO), local only.** Any asset converted from a newer title (MCLA/LA, or any other title the user legally owns) is produced on the user's machine by a tool they run, from their own copy, into their own game folder. Nothing converted is committed, shipped in the release archive, or distributed by the project. Same BYO-copy pattern as LARecomp states for its own `default.xex`/`xarchive` requirement. (§2 pillar 7; §4 "BYO-copy pattern"; §7.2 hard guardrails; §7.4 policy 1; [R §1.1, §2])
- **No LARecomp / CodeX code copied.** Importer/converter tools are clean-room only (Python 3 stdlib only, optional Pillow for textures). No LARecomp source/header/generated table/tool script/hook table; no GPL code; no CodeX C# code (CodeX has no LICENSE file — format facts only, all-rights-reserved by default). (§4; §7.2; §10 W08/W13; [R §2])
- **No asset bytes in the ASI.** The ASI reads an asset override manifest only; content lives as loose files in the game dir, loaded through SA's own RW streaming (or a small local pack loader); nothing embedded in `resources/*.cso` / `Resource.rc` unless it is original and small. (§7.4 policy 4)
- **No network, no auto-download, no extraction into repo.** Tools output only under a user-local output dir (default next to the tool, never the repo); refuse to write outside output dir; clear log of what was skipped; never touch the game's files except the user-selected output dir; synthetic fixtures only in tests (never a real MCLA-derived fixture committed). (§7.2; §7.3e; [R §8(1)])

### 1.2 What is shippable (repo/release OK)

| Class | Examples | Condition | Plan ref |
|---|---|---|---|
| Original authored data | Route/race/series/class text data, manifest/INI specs, zone anchor tables, placement rows authored by project | Original work; text/data only; no third-party binary | §2.7, §5.8, §7.1, §7.4.2 |
| Original override assets | Higher-res road markings, road signs, race props, checker/arrow billboards, gate arch models, start-line decals authored by the project | Original work; may ship in `asset_packs/base/` as a local override pack; removable | §7.4 policy 2/§7.4 table |
| Original small binaries (exception, narrow) | Only if original and small; never third-party game bytes | Must be justified in provenance/manifest; prefer external loose files | §7.4 policy 4 |
| Specs / schemas / metadata | `pack.ini` manifests, provenance sheet templates, mapping tables, docs/reports | Text; no copyrighted game data | §9 P0, §10 W01/W02 |
| Tools (source) | Clean-room Python tools under `tools/asset/`, `tools/race/` | User-run only; never shipped inside `skygfx.asi`; stdlib-only (+optional Pillow) | §7.2, §9 P5, [R §8(1)] |

### 1.3 What is NOT shippable (user-local only / forbidden)

| Class | Examples | Rule | Plan ref |
|---|---|---|---|
| Rockstar game assets | Any SA/MCLA/beta original binary (DFF/TXD/IMG/IPL/IDE/COL/audio/script/movie) copied from a game | Never bundled/committed/packaged/mirrored/linked | §2.7, §7.4.1, §12.1 |
| Converted newer-title assets | MCLA textures/models/district geometry converted by user tool | User-local BYO only; produced by user-run tool; never committed | §7.1, §7.4.1/6, §7.5 |
| Beta binaries from disc | Beta disc assets the user owns | BYO-local only (rule 1); project does not source/mirror/link | §7.4 policy 5 |
| Extracted archives/data | Raw `xarchive` contents, `mc4.sav`, `hud.xsf`, textures, models, audio, XEX bytes | Never redistributed; importer emits derived defs/intermediates only, not raw bytes | §4, §7.2, [R §2, §8] |
| Fake/legal-risk reuploads | "Free" MCLA/beta packs, pre-extracted bundles | Forbidden; absent pack must fail soft | §2.6, §7.4 |

---

## 2. `asset_packs/` directory layout (spec)

This is the **repo-side / game-side logical layout** for packs. W04 implements loader behaviour; W01 locks the format/semantics. (§10 W01/W04)

### 2.1 Root layout

```
asset_packs/                          # repo-tracked metadata/original-data root (this tree)
  base/                               # original, shippable base pack (W05/W07 fill content)
    README.md                         # pack purpose + policy + provenance pointer (this lane)
    pack.ini                          # manifest (format defined below)
    overrides/                        # name-mapped override payloads (by asset type)
      textures/                       # TXD/texture replacements or DDS-by-name (see §3.1)
      models/                         # DFF/model replacements (original only / local BYO in user folder)
      ide/                            # additive/amend IDE rows (text)
      ipl/                            # additive/amend IPL placement rows (text)
      timecyc/                        # timecyc amend data (text/ini patch form; see §3.5)
      data/                           # handling-free class/zone metadata (text/ini; see §3.6)
    world/                            # SA district extension / road / freeway loop IDE+IPL data (W07) (§10 W07)
    raceprops/                        # original race prop assets (small/original) (§7.4 table)
  beta/                               # OPTIONAL local/user-authored beta-restore pack metadata; no binaries committed (§10 W06)
    README.md                         # policy/provenance pointer (W06 may add; W01 reserves name)
  imported/                           # LOCAL-ONLY output area for user-run importers (gitignored conceptually); never committed
```

User-local runtime folder (W04 spike decides exact name; plan names `skygfx_assets/<pak>/` as proposed): loader reads manifest + overrides from a configured pack root under the game dir. Repo `asset_packs/base/` is the source/original pack; user-local packs follow the same layout. (§7.4 policy 4; [R §8(2)]; §10 W04 "manifest reader for `skygfx_assets/<pak>/`"; §14 D13 [OPEN])

**[INF] layout rule:** only `asset_packs/base/README.md` (+ minimal placeholders) is required by W01. W05/W06/W07/W13 populate content; empty dirs may carry `.gitkeep` where needed to make intent visible. No binary payloads are added by W01.

### 2.2 Manifest file: `pack.ini` (text, INI-like; no JSON)

Consistent with plan's no-JSON rule (tree carries `external/ini_parser.hpp`; race formats are INI-like). (§5.8; §8.1; [R §7])

**File:** `asset_packs/<pack>/pack.ini`
**Encoding:** UTF-8 text, `key=value`, `#` comments, no nested JSON, no binary blobs.

Proposed schema (v1):

```ini
# asset_packs/base/pack.ini — W01 spec example (original/shippable pack)
[pack]
schema=1                        ; required; int; manifest schema version
name=base                       ; required; stable pack id [a-z0-9_-], matches folder name
version=0.1.0                   ; required; semver-like string (informational)
priority=100                    ; required; int 0..32767; lower loads earlier, higher overrides later (see §4)
requires=                       ; optional; comma-separated pack ids; missing req => pack skipped (fail soft)
author=skygfx_plus              ; required; "skygfx_plus" for original, or "local-user" for user-local packs
license=original                ; required; original|byo-local|mixed-original-byo (mixed only for user-local manifests)
kind=remaster                   ; optional; remaster|beta-restore|mcla-conversion|world|mixed
targets=sa_1_0_us               ; required; comma-separated; v1 supports sa_1_0_us only

[content]
textures=1                      ; 0/1 declares override class present (informational; loader also scans)
models=0
ide=0
ipl=0
timecyc=0
data=0

[limits]
max_files=512                   ; hard cap for this pack (loader also enforces global cap) (§5)
max_total_mb=64                 ; soft/content budget cap for manifest accounting; loader refuses oversize

[provenance]
notes=Original project-authored overrides only. No Rockstar/MCLA/beta binaries.
provenance_sheet=tools/asset/beta_provenance.md   ; required when any non-original/BYO/beta-restored item exists
```

**Validation rules (W04 loader must enforce; W01 spec):**
- Missing `[pack]`, `schema`, `name`, `version`, `priority`, `author`, `license`, or `targets` => reject pack, emit receipt `ok=0 reason=bad_manifest`. (§2 pillar 8 fail-closed)
- `schema` != supported version => reject (`reason=unsupported_schema`).
- `name` must match folder name and `[a-z0-9_-]{1,32}`.
- `targets` must include `sa_1_0_us` for this project baseline; unknown target token => reject (fail closed). (§4; [V] AGENTS.md targets SA v1.0 US)
- `license=byo-local` or `mixed-original-byo` packs are valid only in user-local game folders; repo-shipped packs under `asset_packs/` must declare `license=original` and contain no third-party binaries. (§7.4)
- Unknown keys are ignored with one-shot warning receipt (forward-compatible), except malformed required keys. [INF]

---

## 3. Override mapping rules (amend, don't replace world)

### 3.1 General mapping rule

- Overrides layer on SA's own DFF/TXD/IPL/IDE entries **by name** (e.g. replacing a road TXD or adding an IDE object for a race gate) so SA's world, collisions and streaming remain the source of truth. (§7.4 policy 3)
- Every override is removable; the game must still run with the pack absent. (§7.4 policy 3; §12.1/§12.13)
- Overrides are **data/asset references only**; no code, no script bytecode, no DLL/ASI payloads, no executable content. [INF, safety]
- Path resolution is confined to the pack root; absolute paths, `..`, drive letters, UNC paths, and NUL/control bytes are rejected (see §5). [INF; required by task integrity rules]
- Lookup is case-insensitive on Windows target but manifests should use canonical lowercase names. [INF]

### 3.2 Per-asset type rules

| Type | Repo/user path | Mapping key | Semantics | Allowed source | Plan ref |
|---|---|---|---|---|---|
| Textures (TXD/texture-by-name) | `overrides/textures/` | SA texture/TXD/model name as declared in manifest row; W04 spike may start with DDS-by-name bind override | **Amend by name**: replace/overlay texture for matching name only; no global archive rewrite in v1 | Original shippable; user-local BYO converted textures (rung 1) | §7.4 table (Road surface/markings, Vehicles amend), §10 W04/W05, [R §8(2)] |
| Models (DFF) | `overrides/models/` | SA model name / IDE model name | **Amend by name**: replace only the named model; must preserve SA streaming/collision expectations. DFF authoring/conversion is report-first/gated (W08/W13) | Original shippable only for project-created props; converted MCLA models are BYO-local, never repo | §7.4 table (Road signs/props, Vehicles port), §7.5 M3 gate |
| IPL/IDE placement | `overrides/ide/`, `overrides/ipl/` | Explicit object/instance IDs/names inside text rows; new IDs must be in reserved project range [INF] | **Amend/additive, don't replace world**: additive rows for new props/zones/gates; no deletion/reposition of base SA mission-critical instances in v1. Base SA map never replaced | Original authored rows shippable; converted placement rows from BYO tool are local-only until proven original | §7.4 policy 3, §7.5 "SA's map is never replaced; no SA mission is relocated", §10 W07 |
| Timecyc | `overrides/timecyc/` | Named timecyc profile/patch file referenced by manifest | **Amend/overlay only**: patch-style overrides for specific weather/time rows; no wholesale replacement of SA timecyc file in v1. Must be reversible by disabling pack | Original authored only in repo; BYO-local for converted/reference-derived tuning | §2.1 (remaster), §7.4 amend principle [INF detail] |
| Handling-free class data | `overrides/data/classes*.ini` (or manifest-declared path) | Class letter / model name / stat filter | **Metadata only; handling-free**: may declare eligible SA model names or read-only stat filters for race classes. **Must not modify handling.cfg/handling data/vehicle physics.** | Original authored data shippable | §5.2 "filter over SA vehicle handling data (not new physics)... No change to SA handling files; class eligibility is read-only"; §7.1 |

### 3.3 Texture override specifics (W04 first target)

- W04 target is texture-by-name first, manifest only, no embedded assets. (§10 W04)
- Preferred v1 mechanism [INF, subject to W04 spike/D13]: loose texture files named by target texture/model key, applied at bind/lookup by name through the ASI's local override layer; falls back to SA original when file absent.
- Supported source formats for W04 are a loader decision (D13 [OPEN]); spec requires: explicit declared format, no executable container, size cap, and fail-soft skip on bad/unsupported file.
- User-converted MCLA textures (asphalt/road decals/signage) may be applied locally through our texture-by-name override or user's standard SA texture tools; converted outputs remain user-local. (§7.3e; [R §8(2)])

### 3.4 Model/prop specifics

- Race props (checkpoint ring mesh, arrow billboard, start/finish arch): prefer original DFF/TXD in `asset_packs/base/raceprops/`, or draw by `race_render.cpp` with no asset at all. (§7.4 table)
- Converted MCLA car meshes/textures are **never** shippable; require DFF/TXD conversion, user-run tool, SA wheel/damage conventions met. [OPEN] (§7.4 table)
- One-prop/landmark conversion is the rung-2/M3 gate (W08/W13/W10), not a W01 deliverable. (§7.5 M3; [R §8(3)])

### 3.5 Timecyc specifics (conservative)

- Timecyc is an "amend existing" surface only when the pack declares an original patch file and the loader has an explicit handler; otherwise ignored. [INF]
- No replacement of base `timecyc.dat`/`timecycp.dat` semantics in-place by repo pack; v1 is overlay data consumed by skygfx_plus code path only if/when implemented. [INF]
- Under `legacyFaithful=1` or `worldAssetPackEnable=0`, timecyc overrides are inactive. (§2.4, §8.2, §12.13)

### 3.6 Handling-free class / data specifics

- Class data files may be shipped as original text (`*.ini`) under pack `overrides/data/` or referenced from race packs; they define class membership/filter rules only. (§5.2)
- Forbidden in packs: modified `handling.cfg`, `vehicle.ide` handling stats, physics/tire/gravity tables, or any binary that changes SA handling behaviour. (§5.2 "No change to SA handling files")
- A pack containing handling-modifying data is invalid (`reason=forbidden_handling_patch`) and must be skipped. [INF; fail-closed]

---

## 4. Load / precedence / conflict / rollback

### 4.1 Load order (deterministic)

Default precedence (lowest to highest effective override authority):
1. **Base SA assets** (game originals; always source of truth). (§7.4 policy 3)
2. **`asset_packs/base/`** (original project remaster/base overrides, M0/M1). (§7.4.2; §7.5 M0-M1)
3. **District packs** (`asset_packs/<district_or_pack>/` or user-local equivalent), ordered by ascending `priority` then lexical `name` for ties. [INF]
4. **MCLA conversion pack(s)** (user-local BYO outputs, `license=byo-local|mixed-original-byo`), loaded only when present and enabled. (§7.3b/c, §7.4.1, §7.5 M3)
5. **Beta restore pack** (`asset_packs/beta/` or user-local beta restore), BYO/original-per-provenance rules apply. (§7.4.5, §7.5 M2)

This matches the task's required precedence: **base -> district packs -> MCLA conversion -> beta restore**. Where two packs affect the same named asset, the later-loaded pack wins for that name only (name-level last-writer), and a conflict receipt is emitted. [INF]

### 4.2 Conflict rules

- **Name-level override only.** No whole-archive replacement, no "replace all TXD" wildcard in v1. [INF]
- **Same-name conflict:** later in precedence wins; loader emits one-shot `[World] pack conflict pack=<winner> overrides=<loser> asset=<name>`. [INF receipt shape]
- **Type conflict (different kinds for same key):** reject the later entry, keep earlier, `reason=type_conflict`. [INF]
- **Mission-critical SA world protection:** packs must not relocate/remove base SA mission-critical instances (v1 rule). IPL/IDE amends are additive; violations are treated as invalid rows (skip row, keep going if safe). (§7.5)
- **Version/target mismatch:** incompatible `targets` or unsupported `schema` => skip whole pack, fail soft. (§2.6, §2.8)

### 4.3 Disable / rollback semantics

- `worldAssetPackEnable=0` => no pack manifests read, no overrides applied, no world-pack hooks active beyond an inert check; base SA behaviour. (§2.6, §8.2 key naming, §12.13)
- `worldZoneEnable=0` => no blended zone load/unload. (§7.5; §12.13)
- `betaRestoreEnable=0` => beta restore pack skipped. (§7.5)
- `legacyFaithful=1` forces all new world/race keys off, including world pack/zone/beta toggles. (§1.1 legacyFaithful row; §2.4; §8.2; §9 P0 acceptance; §12.13)
- Rollback is config-only; deleting the user's local pack folder is also a valid rollback (game must run with pack absent). (§7.5; §12.13)
- Any loader/init failure => fail closed (no partial unsafe override), emit receipt, continue with base SA assets. (§2.8)

---

## 5. Integrity / limits / safety (manifest + loader requirements)

The loader (W04) must implement these; the manifest spec reserves the fields. (§2.8 fail-closed, §8.6 small static footprint)

| Control | Spec | Plan ref |
|---|---|---|
| Path traversal | Reject absolute paths, `..` segments, drive prefixes (`C:`), UNC (`\\`), NUL/control chars; resolved path must remain under pack root | Task requirement; §2.8 |
| Case-insensitive lookup | Normalize lookups case-insensitively on Windows; canonicalize to lowercase in index | Task requirement; Win32 target [V] |
| File size caps | Per-file cap (W04 sets concrete; spec default proposal `max_file_mb=32` [INF]); pack total cap `max_total_mb` (manifest) and global cap [INF] | Task requirement; §8.6 VA/footprint |
| Bounded file counts | `max_files` per pack; global max packs/files bounded at compile-time constants in W04 [INF] | Task requirement; §8.6 "bounded static tables" |
| File types | Allowlist by extension/type per asset class (e.g. `.dds/.png/.txd` for texture path depending D13, `.ini/.ide/.ipl/.txt` for data); reject unknown executable/script types | [INF], safety |
| No heap/VA abuse | No per-frame heap; bounded static tables; on-demand zone load/unload; VA measurement gate for M3 | §8.6; §7.5 M3; §12.3 |
| Parse limits | Max line length, max rows, max key/value length, bounded strings; reject oversize before read | §8.1 bounded arrays precedent |
| Atomic/readonly load | Read-only at runtime; no writes into game archives; no mutation of shipped base files | §7.2; §7.4.4 |
| Receipt on skip/fail | Every rejected pack/file emits one-shot reasoned receipt; no silent partial apply | §2.8 |

**[OPEN] W04:** concrete byte caps, supported texture container (`.dds`-by-name vs `.txd` vs both), and whether override root is `skygfx_assets/<pak>/` or `asset_packs/<pak>/` in game dir (D13).

---

## 6. Provenance rules & M-ladder (M0–M4)

### 6.1 Provenance (required)

- Every **non-original** asset needs a `tools/asset/beta_provenance.md` entry (W02 defines the format). (§10 W02 "provenance sheet template"; §11 lock notes provenance file owner/read-only rules; §12.2)
- For each restored/converted/imported item record at minimum [INF minimum, W02 finalises]: item id/name, source title/copy (SA beta / MCLA / other), public documentation/source URL or "user-owned local copy", classification (`original` / `byo-local` / `beta-byo-local` / `research-only`), licence/redistribution status, local path/pack, conversion tool + version, hash/size (local audit only; not committed for BYO bytes), and status (`verified-present` / `needs-conversion` / `not-present` / `blocked`). (§7.4.5-6; §10 W02/W06; [R §8(2)])
- No item is claimed verified before local audit. (§10 W02)
- Provenance rows are required in W05/W06/W13 reports for every override shipped or locally produced. (§10 W05/W06/W13; §12.1/12.2)

### 6.2 M-ladder (from plan §7.5; world-first)

| Rung | What | Phase | Risk | Proof/gate to advance | Plan ref |
|---|---|---|---|---|---|
| **M0** | Data-only on SA's map — authored routes + markers, no asset changes | P1 data → P2–P3 races | Low | Races run (§12.6–12.7) | §7.5 M0 |
| **M1** | Original asset overrides (markings, signs, race props) via `asset_packs/base/` — **remaster tier, P1 lead** | P1 | Low–Medium | Override pack loads, game runs with pack absent, no collision/stream regression | §7.5 M1 |
| **M2** | Beta-SA restoration research + first restored pieces (textures/icons/cut props; then cut map pieces) — **remaster tier, P1+** | P1 research/v1, P5 v2 | Medium | Provenance sheet per item; no binary redistribution; boot with restored pieces absent/present | §7.5 M2 |
| **M3** | MCLA-LA district conversion spike: inventory first (archive lister → districts/sectors/road materials), then one cherry-picked prop/landmark converted to RW DFF+TXD+simple COL and placed via custom IPL/IMG (rung-2 gate); whole district converted to a world zone is report-only on current evidence | P0–P1 spike (W03/W08), P2 prototype (W10) only if go and only for cherry-picked pieces | High–Very high | VA budget measured (32-bit, 2 GB), streaming/collision proof, no crash across load/unload, fails closed when data absent; whole-district = go/no-go report | §7.5 M3; [R §8(3)] |
| **M4** | Blended world: several MCLA districts connected to SA LS + beta map pieces + SA missions coexisting — inside the ASI: report-only; **"all games next to each other" = separate-process horizon** (thin launcher/host shell, separate process per game, sharing only own-authored save/progress/race data; no engine merge) | P6+ stretch report (W14) | Very high | M3 proof × districts, save compatibility, traffic/ped density check, full soak; horizon: launcher design, separate process, no code sharing | §7.5 M4; [R §8(4)] |

Ladder rule: no rung is skipped without recorded proof; M3/M4 in-process work is gated (go/no-go / report-only). (§7.5; §10 W03/W08/W10/W14; §14 D11/D15)

---

## 7. `[World] pack load ...` receipt contract (matches plan §8)

Plan §8/§10 require `[World*]` receipts for runs and a `[World] pack load` receipt for W04. (§8 validation line; §10 W04 acceptance " `[World] pack load` receipt")

### 7.1 Contract

One-shot (or once-per-pack-per-load) log line via `dbglog`/`dbglog_first` style (no per-frame spam). (§8.2 receipts note; §2.8)

**Canonical form (W01 spec, for W04 implementation):**

```
[World] pack load pack=<name> ver=<version> schema=<n> files=<n_loaded>/<n_declared> skipped=<n> ok=<0|1> reason=<ok|absent|bad_manifest|unsupported_schema|bad_target|path_traversal|oversize|type_conflict|forbidden_handling_patch|io_error>
```

Required fields: `pack`, `files` (loaded count), `ok`. Recommended fields: `ver`, `schema`, `skipped`, `reason`.
Optional extension fields (bounded): `root=<base|user>`, `prio=<n>`, `ms=<load_ms>`.

### 7.2 Related receipts (same `[World]` family)

```
[World] pack conflict pack=<winner> overrides=<loser> asset=<name>
[World] pack skip pack=<name> reason=<...>
[World] zone load zone=<name> ok=<0|1> reason=<...>   (W10; §10 W10)
[World] zone unload zone=<name> ok=<0|1>              (W10)
```

All receipts must be absent/quiet when `worldAssetPackEnable=0` except an optional one-shot disabled notice (no per-frame). (§2.6; §12.13)

---

## 8. Open questions + what W04/W05 will need from this spec

### 8.1 Open questions (carried / refined)

| ID | Question | Owner / next | Plan ref |
|---|---|---|---|
| W01-D13 | Own ASI override folder (`skygfx_assets/<pak>/`) vs documenting standard user-run modloader workflow; exact supported texture container/format for v1 | W04 spike decides, records in report | §14 D13; §10 W04 |
| W01-F1 | Concrete per-file / per-pack / global byte+count caps (defaults proposed in §5) | W04 (bounded constants in code) | §5; §8.6 |
| W01-F2 | Texture apply mechanism: DDS-by-name at bind vs TXD replacement vs both | W04 | §10 W04; [R §8(2)] |
| W01-F3 | IDE/IPL "reserved project ID range" to avoid collisions with SA/base mods | W07/W05 data lanes | §3.2 [INF] |
| W01-F4 | Whether timecyc overlay is in W04 scope or deferred (spec allows, loader may defer) | W04/W10 | §3.5 [INF] |
| W01-F5 | User-local pack discovery root precedence (game dir vs exe dir vs config path) | W04, R03 key design | §2.6 |
| W01-D11 | M3 in-process prototype go/no-go (district conversion) after W03/W08 | operator after W08 | §14 D11 |
| W01-D12 | Legal/asset-policy report conclusions (not a legal opinion) | W13 | §14 D12; §7.4.6 |

### 8.2 What W04 (asset override loader) needs from this spec

- Manifest filename + schema (`pack.ini`, §2.2) and required/optional keys.
- Validation/fail-closed rules (§2.2, §5) and receipt contract (§7).
- Load precedence/conflict/rollback semantics (§4).
- Per-asset type mapping expectations and "texture-by-name first" scope (§3.1–3.3).
- Safety constraints: path confinement, case-insensitive lookup, caps, no executable payloads, no archive mutation (§5).
- Config gates to honour: `worldAssetPackEnable`, `worldZoneEnable`, `betaRestoreEnable`, `legacyFaithful` forces off (§4.3; §8.2/§12.13).

### 8.3 What W05 (original override pack v1) needs from this spec

- What is shippable: original-only assets/data under `asset_packs/base/` (§1.2, §2.1).
- Allowed v1 asset classes: road markings, road signs, race props, start-grid decal; texture-level first; props may be drawn by `race_render.cpp` with no asset. (§7.4 table; §10 W05)
- Pack layout (`overrides/textures`, `overrides/ide|ipl`, `raceprops/`, `world/`) and manifest template (§2).
- Naming/provenance rule: every override has a provenance row; no third-party binary. (§6.1; §12.1)
- Removability/absent-pack boot requirement and no collision/stream/save regression. (§3.1; §4.3; §12.1)

---

## 9. Acceptance checklist (W01)

- [x] BYO-local-only rule stated; no redistribution of Rockstar/MCLA/beta binary assets. (§1; §7.4.1)
- [x] Shippable vs non-shippable classes defined. (§1.2–1.3)
- [x] `asset_packs/` layout + `pack.ini` INI-like manifest proposed (no JSON). (§2)
- [x] Override mapping rules cover textures, models, IPL/IDE placement, timecyc, handling-free class data. (§3)
- [x] Precedence/conflict/disable/rollback/integrity limits defined. (§4–§5)
- [x] Provenance rule points to `tools/asset/beta_provenance.md` (W02-owned format). (§6.1)
- [x] M0–M4 ladder explained. (§6.2)
- [x] `[World] pack load pack=... files=... ok=` receipt contract defined. (§7)
- [x] W04/W05 needs + open questions recorded. (§8)
- [x] Zero binary assets added; no source/vcxproj edits.

*W01 spec only. Loader/runtime behaviour is UNVERIFIED until W04 lands.*