# World W09 — P1 wave check (provenance / no-redistribution / loader safety / data consistency)

**Lane:** W09 (P1, plan `docs/plans/mcla-sa-definitive-edition-plan.md` §9 P1, §10 W09 row, §12 acceptance).
**Write scope:** `docs/reports/world-W09-wave-check.md` only — no code, data, INI, build or asset edits.
**Snapshot (UTC):** 2026-12-25T19:08:06Z → 2026-12-25T19:09:08Z. Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
**Inputs audited (read-only):** `asset_packs/**`, `race_packs/**`, `tools/asset/**`, `src/world/world_assets.*`, `src/race/race_data.*` (headers/validation only), `src/core/main_config.cpp` (world/race keys), `src/skygfx.h:1061-1077`, `build/skygfx.vcxproj`, `build/skygfx.vcxproj.filters`, reports W01–W08, R01, R02, R18, R28, R03.
**Lanes in flight during audit:** R02b (vcxproj hand-off for `src/world/world_assets.cpp`, landed at 19:08:15Z), R18 (`race_packs/base/series.ini` 19:08:33Z, report 19:08:52Z). States below are as observed at the snapshot; re-check on next boot.

## 1. Verdict

**PASS (static) with 3 conditions** — no FAIL on provenance, no-redistribution, loader safety or data consistency.

Conditions carried forward (all runtime/integration, none in W09's write scope):
1. **No runtime call site** — `WorldAssets_*` is invoked nowhere outside `src/world/`; the loader compiles (`build/obj/Release/world_assets.obj`, 19:08:21Z) but cannot emit `[World] pack load` until the owner wires `WorldAssets_LoadFromConfig` (same for `RaceData_Load`). Receipts today: **none**.
2. **`world/` data is inert** — W04 scans only `overrides/<type>/`; IDE/IPL rows under `asset_packs/base/world/` have no parser/loader and no ID-collision proof against the user's game data (`asset_packs/base/world/README.md:63`, `:81-83`).
3. **Runtime regressions UNVERIFIED** — absent-pack boot, collision/stream/save soak were not run in this lane (no `--fastest`, no game launch). Expected receipt strings are listed in §4 for the next boot grep.

## 2. Audit table (item | verdict | evidence)

| # | Item | Verdict | Evidence |
|---|---|---|---|
| 1.1 | No binaries (DFF/TXD/COL/IMG/DDS/PNG) in `asset_packs/` + `race_packs/` | **PASS** | `find` over both trees: 93 files = 8 `.gitkeep`, 2 `.ide`, 2 `.ipl`, 6 `.ini`, 21 `.md`, 27 `.race`, 27 `.route`; `file(1)` reports no binary/executable payloads. Only `.ide`/`.ipl` hits are text (`asset_packs/base/world/roads_ls_extension.ide`, `freeway_loops.ide`, and their `.ipl`). |
| 1.2 | `pack.ini` `[content]` flags all 0 | **PASS** | `asset_packs/base/pack.ini:18-23` (textures/models/ide/ipl/timecyc/data = 0); `asset_packs/beta/pack.ini:21-26` (all 0). Manifests parse to schema 1 (`base:7-14`, `beta:10-17`). |
| 1.3 | Provenance ledgers present, 8-column W02 format | **PASS** | `asset_packs/base/provenance.md:11-17` (5 rows, `original-authored`, status `planned`); `asset_packs/beta/provenance.md:10-19` (8 rows, 4 `user-local-only` + 4 `original-authored`, all `planned`); `asset_packs/base/world/provenance.md:9-14` (4 rows, `shipped-original`, text-only); `tools/asset/beta_provenance.md:3,67,75` (template + W06 v1 candidate ledger). |
| 1.4 | BYO-local-only honoured | **PASS** | `asset_packs/beta/pack.ini:16-17` (`license=byo-local`, `kind=beta-restore`); `asset_packs/beta/README.md:5,9,61` (runtime copy in user's game dir; never committed/packaged); `asset_packs/beta/v1-candidates.md:9-12` (user-local-only rows, local audit pending); no beta binary or extracted payload exists in the tree. |
| 1.5 | W08 lister emits no game bytes into repo | **PASS** | `tools/asset/list_xarchive.py` only (998 lines, `py_compile` OK at 19:08Z; no `__pycache__` left); report `docs/reports/world-W08-archive-lister.md:3,20,80-81` (read-only metadata, no extraction/writes). |
| 2.1 | Loader fail-closed | **PASS** | `src/world/world_assets.cpp:1281-1293` (read/parse failure → pack skipped, `packsFailed++`, continue); `:1350-1355` (fatal scan reason → no commit); `:989-993` (forbidden handling/physics file invalidates whole pack `forbidden_handling_patch`, `:592-609`); `:1380-1400` (`__try/__except` around the whole load; on fault store cleared + `reason=io_error`, `overrideCount=0`); `:668-671` (embedded NUL in manifest rejected). |
| 2.2 | Traversal guards | **PASS** | `worldDataDir`: `:306-322` (no abs/`..`/`:`/wildcards/control, len < 128) + `:1198-1205` (`path_traversal`, return -1); folder name `[A-Za-z0-9_-]{1,32}` `:325-337`; file name single-component `:354-369`; asset key `:371-384`; rel path rebuilt from validated components only `:1075-1078`, never from manifest text. |
| 2.3 | Caps | **PASS** | `world_assets.h:25-44` (8 packs / 512 overrides / 512 files-per-pack / 32 MB per file / 256 MB pack+global / 32 KB manifest / 256-char line / 512 lines); enforced at `world_assets.cpp:931-933,970-982,1005-1015,1023-1028,1106-1110,1294-1298,1321-1325`. Manifest line/line-count caps `:678-686`. |
| 2.4 | Absent / disabled / `legacyFaithful` → no reads | **PASS** | `world_assets.cpp:1422-1431` (disabled or `legacyFaithful!=0` → store reset, one-shot `dbglog_first("WorldPackDisabledCfgOff")` receipt, return 0, **before** any path build/read); `:1413-1421` (NULL cfg); `:1189-1196` (NULL/empty gameDir → `reason=absent`, 0); `:1214-1217,1227-1229,1246-1249` (root missing / no dirs → `reason=absent`, 0). `betaRestoreEnable=0` skips beta by name/kind with no file scan `:1327-1332`. |
| 2.5 | Deterministic order / precedence | **PASS** | Immediate dirs collected then case-insensitive lexical sort `:1232-1262`; candidates sorted by `(priority asc, name asc)` `:1161-1165,1303-1313`; requires checked against already-loaded packs `:1334-1345`; last-writer-wins per `(type, asset)` key with conflict receipt `:1080-1104`; type conflict keeps earlier `:1082-1087`. |
| 2.6 | Receipts `[World] pack load` | **PASS (code)** | `world_assets.cpp:107-160` canonical lines: `[World] pack load pack=%s ver=%s schema=%d files=%d/%d skipped=%d ok=%d reason=%s` (`:110`), `pack skip` (`:119,128`), `pack conflict` (`:139`), `pack warn … unknown_key` (`:155`). Warnings capped (per-pack/load counters, W04 report §5). **OA-1:** no caller yet → zero `[World]` lines in any log until wired. |
| 3.1 | Does W04 read `world/`? | **N/A — expected NO** | `world_assets.h:13-14` and `world_assets.cpp:935-945` scan only `overrides/<type>/`; no IDE/IPL/world parser exists in `src/world/`. `asset_packs/base/world/manifest.ini:14` and `README.md:3` declare `runtime_loader=deferred`. W07 IDE/IPL rows are therefore not validated by W04 at all (see follow-up F2). |
| 3.2 | W07 IDE/IPL/internal consistency | **PASS (data)** | Static check: `roads_ls_extension.ide` 24 rows (19900-19923) + `.ipl` 24 instances; `freeway_loops.ide` 16 rows (19940-19955) + `.ipl` 16 instances; 5 fields per `objs` row, 11 per `inst` row, `end` present, IPL id set == IDE id set, ranges disjoint; counts match `manifest.ini` `[counts]`; `route_anchors.ini` 5 zones + 10 anchors, `connects_to` references resolve; IDs inside the reserved range 19900-19999 (`manifest.ini:10-12`, `README.md` ID map). |
| 3.3 | R28 routes vs R01 parser/sample format | **PASS (static)** | 27 `.race` + 27 `.route`; every race `route=` resolves to `routes/<id>.route`; fields match parser grammar (`race_data.cpp:600-650`); modes ⊆ {sprint,circuit,timetrial,pointtopoint}; circuits laps ≥ 1, non-circuit laps 0 (`race_data.cpp:646`); 1–4 entries ≤ 16 (`:617`); class masks ⊆ D/C/B/A/S; routes: first kind 0, last kind 3, `n` == row count, max 17 ≤ 64 checkpoints (`race_internal.h:11-19` caps 64/64/64/16/8/16 vs used 27/27/17/4/5/7). Winding same as R01 sample (`race_packs/base/README.md` R28 section). |
| 3.4 | New series names (`airport_club`, `offroad_club`, `stadium_club`, `freeway_club`, `four_cities_championship`) | **PASS at 19:08:33Z** | `race_packs/base/series.ini:22-77` now contains all five blocks (plus pre-existing `ls_club`, `sf_club`); static cross-ref: 0 race→series refs without a block; event lists match the 24 R28 race ids. Authored by R18 (`docs/reports/race-R18-series-entries.md`, landed 19:08:52Z during this audit); R28 report's note "series.ini not edited by R28" still holds. |
| 4.1 | `world_assets.cpp` in vcxproj | **PASS (observed)** | `build/skygfx.vcxproj:311` `<ClCompile Include="..\src\world\world_assets.cpp" />`, `:188` `<ClInclude … world_assets.h />`; filters `build/skygfx.vcxproj.filters:39,56`; include dirs `..\src\world;..\src\race` in all 4 config blocks `:63,75,100,109`. Timestamp 19:08:15Z (R02b hand-off in flight); `build/obj/Release/world_assets.obj` 164,131 B at 19:08:21Z and `race_data.obj` at 19:06:31Z exist (R01 backslash-literal fix at `race_data.cpp:95` verified in tree). Link/deploy not re-verified by this lane. |
| 4.2 | Loader call site | **OPEN — FAIL (integration)** | `grep -rn 'WorldAssets_' src/ | grep -v '^src/world/'` → empty; same for `RaceData_Load`. `src/core/main.cpp` / `src/core/main_hooks.cpp` do not call either. Config keys exist and sanitise correctly (`src/skygfx.h:1061-1077`, `src/core/main_config.cpp:231-243,593-597,1129-1132,2540-2558`). Deployed ASI observed `3,128,320` B, mtime 19:08:24Z (same size as pre-W04 ASI in R02 report — consistent with dead-strip of an unreferenced TU; **UNVERIFIED** without a link map). |
| 5.1 | Absent pack boot expectation | **PASS (static) / UNVERIFIED (runtime)** | Game dir `E:\games\gtasa_skygfx_plus` has no `asset_packs/` or `race/` dir and `skygfx.ini` has none of the new keys → defaults off (`main_config.cpp:1129-1132`), legacy path byte-identical. With `worldAssetPackEnable=1` and no pack folder: `[World] pack load pack=none ver=- schema=0 files=0/0 skipped=0 ok=0 reason=absent`. With pack folder present but missing manifests: `reason=bad_manifest`. With `worldAssetPackEnable=0` or `legacyFaithful=1`: one-shot `reason=absent` receipt and zero file opens. |
| 5.2 | Collision / stream / save regression | **UNVERIFIED (runtime), safe by construction (static)** | No asset bytes or IDE/IPL rows are loaded by any code path (no call site, no `CFileLoader`/`CIplStore`/streaming hook); `asset_packs/base/world/README.md:79-89` records the COL/DFF/streaming hazard as deferred. No save/progress writer exists yet (R17/R04 pending). So a pack-on/off boot cannot regress collision/stream/save until F1/F2 land; runtime confirmation is the next boot's job. |

## 4. Receipts to grep on the next boot run

```
[World] pack load pack=base ver=1.0.0 schema=1 files=0/0 skipped=0 ok=1 reason=ok
[World] pack load pack=beta ver=1.0.0 schema=1 files=0/0 skipped=0 ok=1 reason=ok
[World] pack load pack=none ver=- schema=0 files=0/0 skipped=0 ok=0 reason=absent   (disabled, absent dir, or legacyFaithful)
[World] pack skip pack=beta reason=beta_restore_disabled                           (betaRestoreEnable=0)
[World] pack skip pack=<name> reason=path_traversal|limit|missing_requires
[World] pack conflict pack=<winner> overrides=<loser> asset=<name>
[World] pack warn pack=<name> field=<key> reason=unknown_key
[Race] data load races=27 routes=27 ...                                           (only after R04 wires RaceData_Load)
```
Note: base pack has `[content]` all 0 and only README/`.gitkeep` under `overrides/*` → `files=0/0 skipped=0 ok=1 reason=ok` is the expected clean line once wired. `[RaceWorldCfg]` (`main_config.cpp:595`) is already emitted at config load and is the earliest proof the keys are live.

Grep: `grep -E '^\[(World|Race|RaceWorldCfg)\]' E:/games/gtasa_skygfx_plus/skygfx_dbg.log`.

## 5. Ranked follow-ups (P2 lanes)

1. **F1 — Wire W04 loader call site (W10 host / `main.cpp` owner, not W04 scope).** Call `WorldAssets_LoadFromConfig(&config, gameDir)` once at post-config init (and `WorldAssets_Release()` on shutdown); confirm the `[World] pack load` line appears with `worldAssetPackEnable=1` and stays silent with `0`/`legacyFaithful=1`. Same single-call pattern needed for `RaceData_Load` in R04. Blocker for any runtime evidence of W04–W07.
2. **F2 — `world/` IDE/IPL consumer + ID-collision audit (W10 zones, W13 audit).** No parser reads `asset_packs/base/world/*.ide|ipl`; the range 19900-19999 free-ness is **[OPEN]** (`asset_packs/base/world/README.md:63`). Before any load: check the user's `data/*.ide`/`gta.dat` for collisions, define COL/DFF absence policy (`:81-83`), keep the path inert under `worldAssetPackEnable=0`.
3. **F3 — `race_packs` runtime validation (R04, then R11).** Run `RaceData_Load` against the 27 races/27 routes + `series.ini` (R18, 5 new blocks at 19:08:33Z) and confirm `[Race] data load races=27 routes=27`. Static grammar is clean; no `[Race]` line can exist until R04 calls the loader.
4. **F4 — Build/link confirmation for R02b (R02).** `world_assets.cpp` is in vcxproj/filters and its obj exists; re-run `--fastest` after R01's fix and record ASI bytes/mtime — current evidence (ASI unchanged size) suggests the TU is dead-stripped until F1 lands.
5. **F5 — Absent-pack / pack-on-off soak (next boot + R29).** With new keys default off, confirm byte-identical boot; then with `worldAssetPackEnable=1` and no `asset_packs/` folder confirm `reason=absent` and zero `[World]` fault; add pack on/off collision/stream/save matrix to R29 soak (currently no runtime evidence either way).
6. **F6 — W05/W06/W07 payload policy hold (W05/W06 owners).** All rows remain `planned` / `[content]=0`; beta stays BYO-local by design (never repo payloads). No action until original payload authoring is scoped (W13).

## 6. Evidence status summary

| Class | Result |
|---|---|
| Zero binary Rockstar/MCLA/beta data committed (working tree) | **VERIFIED static** (93 text files, no binary extensions; `asset_packs/` and `race_packs/` are untracked, not yet in git index) |
| Loader hardening (fail-closed, traversal, caps, gating, determinism, receipts in code) | **VERIFIED static** (`src/world/world_assets.cpp` lines above) |
| Data consistency (W07 IDE/IPL, R28 races/routes, R18 series) | **VERIFIED static** (Python cross-check: 0 issues) |
| vcxproj/filters wiring | **VERIFIED observed** at 19:08:15Z (`skygfx.vcxproj:188,311`) |
| Runtime boot / receipts / collision / stream / save | **UNVERIFIED** — requires F1 then a boot run |

Fix type: docs | Duration: 2026-12-25T19:08:06Z-2026-12-25T19:09:08Z | Files: docs/reports/world-W09-wave-check.md
