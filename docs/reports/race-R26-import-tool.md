# Race R26 — MCLA archive race importer (`tools/race/import_xarchive.py`)

Status: tooling lane report. Lane R26 (P5) per `docs/plans/mcla-sa-definitive-edition-plan.md` §7.2, §9 P5, §10/R26.
Write scope: `tools/race/*` (new) and this report only. No source/INI/build/resource/menu/config edits. No game assets in repo. Clean-room: no LARecomp/CodeX code copied.
Snapshot (end): 2026-12-25T20:27:59Z. Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs read: `docs/reports/world-W08-archive-lister.md` (what the lister proved), `tools/asset/list_xarchive.py`, `docs/reports/race-R01-data-parser.md`, `race_packs/base/README.md`, `race_packs/base/races/*.race`, `race_packs/base/routes/*.route`, `src/race/race_data.cpp` (grammar mirrors only), `src/race/race_internal.h` (bounds), plan §7.2/§7.3/§9 P5/§10 R26/§11/§12(12).

Evidence labels: **[V]** verified in this run; **[F]** format fact quoted from a report/plan; **[UNVERIFIED]** not proven against a real MCLA archive; **[OPEN]**.

## 1. Deliverable

`tools/race/import_xarchive.py` — Python 3 stdlib only, clean-room, user-run. 1647 lines, 66,294 B, SHA-256 `8afb6af59fceee6dc65f8f414e29f949235209b3f64ddaf287d4b95d547797c8`.

Subcommands:

| Command | What it emits | Notes |
|---|---|---|
| `probe <archive>` | container identity + RPF3 header summary + `toc_plaintext` | bounded header reads only; `probe_header` `:463` |
| `list <archive> [--filter] [--limit] [--json]` | bounded metadata rows (path/hash/size/flags/OOB) | same proven shape as W08 lister; `parse_rpf3` `:297`, `cmd_list` `:760` |
| `tune <archive> --out DIR` | `tune/tune.ini` + `tune/tune_skipped.ini` | bounded INI-like dump of tune text entries (inventory/reference only); `cmd_tune` `:879` |
| `localisation <archive> --out DIR` | `localisation/localisation.ini` + `localisation/race_inventory.ini` | `game/Race/<District>/<Type>/<id>` keys -> string table + inventory; `scan_localisation` `:935`, `cmd_localisation` `:996` |
| `extract-text <archive> --out DIR` | `text/<entry path>` | plain text-like entries only, size-capped (`_flat_io_path` `:818`) |
| `scaffold <archive\|--inventory INI> --out DIR` | `scaffold/races/*.race` + `scaffold/routes/*.route` | PLACEHOLDER coordinates; syntactically valid for `race_data`; `cmd_scaffold` `:1227` |
| `--selftest` | 42 synthetic checks in a temp dir (cleaned) | `run_selftest` `:1393` |

Exit codes: `0` ok · `1` corrupt/unparsable (incl. encrypted/non-plaintext TOC) · `2` usage · `3` unsupported container (bad magic, XISO/XEX probe returns 0 when identified; listing unsupported) · `4` not found / I/O · `5` output path refused (`OutputPolicyError`, `:160`).

### 1.1 Output layout (only under the user's `--out`)

```
<out>/manifest.ini
<out>/tune/tune.ini                  (tune command)
<out>/tune/tune_skipped.ini
<out>/localisation/localisation.ini  (localisation command)
<out>/localisation/race_inventory.ini
<out>/text/<entry path>              (extract-text command)
<out>/scaffold/races/<id>.race       (scaffold command)
<out>/scaffold/routes/<id>.route
```

Recommended `--out`: `<game dir>/race/imported/` (plan §7.2/§8.2). The repo tree is refused automatically.

## 2. Format coverage and fail-closed matrix **[V]**

| Case | Behaviour | Where |
|---|---|---|
| Plaintext RPF3 TOC (root entry = directory) | parsed: header, entry table, name heap (with_root / no_root fallback) | `:297` |
| Encrypted / non-plaintext TOC (retail AES-256 per W08 B2) | `CorruptArchive`: `root entry is not a directory; TOC is encrypted or not plaintext RPF3 (no decryption is attempted)` → exit 1 | `:352-360` |
| Bad magic | `UnsupportedFormat` → exit 3 | `:311-313` |
| Truncated header / TOC / absurd entry_count / oversize TOC / bad sentinel | `CorruptArchive` (all bounded caps mirror W08: 32 MiB TOC, 200k entries) | `:308-345` |
| Compressed entry flag (bit30, LZX) | skipped, reason `compressed_unsupported` | `classify_skip` `:559` |
| Resource entry flag (bit31, RSC5) | skipped, reason `resource_unsupported` | `:559` |
| Hash-only name (`hash_only` name heap) | skipped for extraction, reason `unknown_name` | `:559` |
| OOB / empty / oversize (>256 KiB) payload | skipped (`out_of_bounds`, `empty`, `oversize`), never read | `:542-575` |
| Binary payload (NUL/control bytes) | skipped (`not_text`) | `looks_like_text` `:527` |
| `.iso` / `.xex` | probe: identified; listing/extraction unsupported (XISO magic at 0x10000) | `:463` |

## 3. Hardening / leak pass (all implemented)

- **Output path policy** (`check_out_dir` `:634`, `OutputPolicyError` `:160`): refuses any `--out` inside the repo (`REPO_ROOT`, `:129`), inside the input archive folder, into the archive's own directory, or an output dir that contains the input; per-file targets validated segment-by-segment (`SAFE_OUT_SEG`) and resolved inside `out_real` (`_safe_out_target` `:661`); refuses symlinked targets and existing directories; refuses relative `..` traversal.
- **Bounded reads:** header 20 B; TOC ≤ 32 MiB; per-entry payload ≤ 256 KiB (`MAX_TEXT_BYTES` `:98`); per-run text budget 8 MiB (`:100`); probe window 128 KiB; source fingerprint hashes at most first 1 MiB (`SOURCE_HASH_BYTES`).
- **Bounded allocations:** entry_count capped at 200,000 before any loop; name heap only split when NUL count matches; token/budget caps on text entries (`MAX_TEXT_ENTRIES` 512), tune entries (128), localisation strings (2000), KV lines/file (4096), output files (256), scaffold races (32 ≤ RACE_MAX_RACES).
- **Recursion/cycle guards:** iterative stack, depth 32, visited-index set, warnings capped (64 stored, 20 shown).
- **Integer/OOB guards:** `offset + size > file_size` flagged OOB and never read; child ranges checked; `toc_offset + toc_size > file_size` checked; Python ints cannot wrap.
- **Name sanitisation:** names decoded to printable ASCII, `/ \ :` -> `_`, `..` collapsed, no leading/trailing dot/space, segment ≤ 96, path ≤ 512; **display metadata only** — never used to open a filesystem path; output file names re-sanitised (`_flat_io_path` `:818`, `_safe_out_target` `:661`).
- **No writes to inputs, no extraction outside `--out`:** archives are opened `rb` only; every write goes through `write_output` under `out_real`; no network; no temp files left (selftest temp dir is a context manager).
- **Safe output:** ASCII/UTF-8 replace, `ensure_ascii=True` JSON, magic bytes echoed ASCII-escaped, warnings/lists capped; generated `.race`/`.route` titles stripped of `#`/`;`/control chars (`_safe_title` `:1052`).
- **Determinism:** entries sorted by (path.lower, hash, index); outputs written in fixed order; manifest contains no timestamps; selftest compares manifests from two runs byte-for-byte.

## 4. Validation

### 4.1 `py_compile` **[V]**

```
$ python -m py_compile tools/race/import_xarchive.py
PY_COMPILE_OK
exit=0   (tools/race/__pycache__ removed afterwards)
```

### 4.2 `--selftest` — **SELFTEST OK (42 checks passed), exit 0** **[V]**

Synthetic fixtures only (built in a system temp dir, deleted before exit):
- RPF3 synthetic archive: `/tune/RubberBandTune00` (plain text), `/tune/CareerTune02` (plain text), `/tune/RubberBandTune01` (compressed flag), `/localisation/race_strings.txt` (three `game/Race/...` keys), `/binary.bin`, hostile name `../../evil.txt`.
- Checks include: parse/list/name mode, hostile name sanitised, filter/limit, probe plaintext RPF3, tune dump + skip reason, localisation string + inventory, scaffold race/route written and passes the mirror validator, placeholder marker present, mode heuristic, manifest + determinism, out-dir policy (repo/input-folder/relative traversal refused), encrypted TOC rejected (`CorruptArchive`), probe reports `toc_plaintext=False`, bad magic/truncated TOC/truncated header rejected, oversize payload skipped pre-read, XISO/unknown probe, title sanitisation.
- Key lines: `PASS name heap mapped without root name`, `PASS compressed entry fail-closed`, `PASS scaffold race passes mirror validator`, `PASS output inside repo refused`, `PASS encrypted/non-plaintext TOC rejected`, `PASS oversize text entry skipped before read`, `SELFTEST OK (42 checks passed)`.

### 4.3 CLI smoke on synthetic fixture (temp dir, cleaned) **[V]**

| Command | Result | Exit |
|---|---|---|
| `probe <tmp>/xarchive_test.rpf` | `kind: rpf3`, `toc_plaintext: True` | 0 |
| `list ... --filter tune --limit 5` | 3 tune rows, `matched=3 shown=3 limit=5` | 0 |
| `extract-text ... --out <tmp>/imported` | 4 text files written; `binary.bin (not_text)`, `RubberBandTune01 (compressed_unsupported)` skipped | 0 |
| `tune ... --out ...` | `tune/tune.ini` (658 B), `tune/tune_skipped.ini` (62 B) | 0 |
| `localisation ... --out ...` | `localisation.ini` (160 B), `race_inventory.ini` (513 B) | 0 |
| `scaffold ... --out ...` | 3 race + 3 route files (all pass mirror validator) | 0 |
| `scaffold --inventory <race_inventory.ini> --out <tmp>/imported2` | 3 race + 3 route files | 0 |
| `tune <archive> --out C:/Dev/shaisse_hub/skygfx_plus/race/_bad` | `refusing output inside the repository` | 5 |
| `probe <tmp>/nope.rpf` | `IOFailure` not found | 4 |

No game data was created/extracted during validation; fixtures were synthetic bytes in the system temp dir only.

## 5. Findings / limits / open items

| # | Item | Status |
|---:|---|---|
| L1 | **Real-retail TOC is encrypted** (W08 B2): a real `xarchive_*.rpf` fails closed at plaintext-root validation (exit 1). No key handling was invented; importer is ready for a plaintext/unencrypted RPF3 input or a future explicit operator decision. | **[OPEN]** (consistent with W08) |
| L2 | Name-heap ordering and entry-field semantics remain **[UNVERIFIED]** on a real archive (W08 B3). `hash_only` falls back to skip-by-name for extraction. | **[UNVERIFIED]** |
| L3 | No LZX inflate and no RSC5 resource decode: in a real archive most tune/localisation entries are likely compressed/resource-flagged and are skipped with explicit reasons. Only plain text entries are importable today. | By design |
| L4 | **Event/route/class extraction is NOT implemented** (plan says not promised). The importer surfaces localisation-key inventory (`District/Type/id`), display titles and tune text only. MCLA race events, checkpoint geometry (`.xcs`/script) and class rosters are not derived. | By design |
| L5 | `scaffold` output uses **placeholder coordinates** (2450,-1680,13.5) and a type-name mode guess (`Circuit`→circuit laps=2, `Time`→timetrial, else sprint); it passes the R01 mirror grammar but is NOT driveable/road-accurate. Coordinate remap is R27. | **[OPEN]** (R27) |
| L6 | Tune dump has no in-game consumer yet (`tune/tune.ini` is reference/inventory only); the game reads `races/*.race`, `routes/*.route`, `classes.ini`, `series.ini` per R01. `classes.ini`/`series.ini` are not emitted. | By design |
| L7 | Manifest is overwritten per command (lists that invocation's outputs only); `sha256` per output plus bounded source fingerprint (`source_head_sha256`). | By design |
| L8 | `scaffold` can import `race_inventory.ini` written earlier (`--inventory`) or re-scan the archive in the same run. | **[V]** |
| L9 | Selftest's mirror validators (`validate_race_text` `:1125`, `validate_route_text` `:1187`) mirror `race_data.cpp` grammar (version/mode/territory/class_mask/route/entry/laps bounds, route >= 2 rows + finish, kind 0..3); they are not the C++ parser itself. | Mirror only |

## 6. Compliance checklist

- [x] stdlib only, Python 3; no network; user-run only; never shipped in ASI.
- [x] Clean-room from prose format facts; no LARecomp/CodeX code copied; sources cited in the tool header.
- [x] Output only under user-chosen `--out` (repo / input folder refused, exit 5); no writes to inputs; no game bytes in repo.
- [x] Bounded reads/allocations, size/entry/line caps, depth/cycle guards, OOB guards, path sanitisation, safe ASCII/JSON output.
- [x] Fail-closed on encrypted/unknown/compressed/resource entries; explicit skip reasons recorded.
- [x] Deterministic ordering + manifest; selftest compares two runs.
- [x] `py_compile` pass; `--selftest` 42/42 PASS; CLI smoke tests with exit codes captured.
- [x] Write scope respected: `tools/race/import_xarchive.py` + this report only; `__pycache__` removed.
- [ ] Real-copy run — blocked on an accessible plaintext archive (L1/L2).

Fix type: race-tooling | Duration: 2026-12-25T20:05:00Z-2026-12-25T20:27:59Z | Files: tools/race/import_xarchive.py, docs/reports/race-R26-import-tool.md
