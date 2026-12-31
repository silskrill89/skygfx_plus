# World W08 — clean-room read-only archive lister spike

Status: tooling spike report. Lane: `fixer` (W08). Write scope: `tools/asset/list_xarchive.py`, `docs/reports/world-W08-archive-lister.md` only. No source/INI/build/resource edits, no game data added to repo.
Snapshot: 2026-12-25T19:01:09Z (end). Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`).

Inputs read: `docs/plans/mcla-sa-definitive-edition-plan.md` §7 (§7.2 importer guardrails, §7.3 ladder, §7.4–§7.5), §9 P1 W08, §11 (locks); `docs/reports/larecomp-scaffold-analysis.md` §0, §2 (licence boundary), §3, §4 (RPF3/RSC5 container facts), §8(1), §9.3; `docs/reports/world-W01-asset-spec.md` (§1 BYO-local-only, §5 limits); `docs/reports/world-W03-world-spike.md` (§4.2, §6 G1c, §7). Also re-read W02 for cross-lane constraints (§8 M3/M4).

Evidence labels: **[V]** verified in this tree/run; **[F]** format fact quoted from the report/plan prose; **[UNVERIFIED]** not proven against a real MCLA archive; **[OPEN]** pending.

## 1. Deliverable

`tools/asset/list_xarchive.py` — Python 3 stdlib-only, clean-room, read-only metadata lister. 998 lines, 41,595 B, SHA-256 `5173e9eb2a155ce71cc4cdf5a9bb7c9d06731e3060cc91d3e2968177370cd2a0`.

What it does:
- Parses a plaintext **RPF3** header + TOC (magic, bounded header fields, 16-byte entries, contiguous child walk, case-insensitive names) and prints file rows: relative path, RAGE hash, size, offset, resource type, resource/compressed flags, OOB marker.
- Scans a directory for top-level `*.rpf` files (case-insensitive extension, sorted, capped).
- Identifies an `.iso` as Xbox 360 **XISO** by magic at `0x10000` (`--probe` or default detection) and reports embedded-archive listing as unsupported cleanly (exit 3).
- `--filter` (case-insensitive substring on path or hash hex), `--limit N`, `--json`, `--probe`, `--selftest`.

What it does **not** do (deliberate, stated in the tool header): no extraction, no LZX decompression, no AES decryption, no RSC5 parsing, no ISO filesystem parsing or partition carving, no network, no write to the input or to the repo. `--selftest` writes only synthetic bytes into a system temp dir that is deleted before exit.

### 1.1 Clean-room provenance

Implemented from prose format facts only; no LARecomp or CodeX code, comments or tables were read for this lane or copied.
- `docs/reports/larecomp-scaffold-analysis.md` §4 "Container facts" **[F]**: 20-byte LE header (`'RPF3'`, TOC size, entry count, 0, `0xFFFFFFFF`); TOC at offset 2048; entries 16 B + name heap; file entry `{hash, size, (offset/2048)<<11 | resourceType, flag}`; directory entry `{hash, 0, 0x80000000|firstChild, childCount}`; children sorted by hash; flag bit31 = resource, bit30 = LZX compressed.
- `docs/plans/mcla-sa-definitive-edition-plan.md` §7.2 **[F]**: user-run, stdlib only, never saves extracted game bytes to repo.
- Standard public Xbox media knowledge **[F]**: XISO magic `MICROSOFT*XBOX*MEDIA` at offset `0x10000`.
- No MCLA copy was inspected; every RPF3 assumption beyond the header is **[UNVERIFIED]** against a real archive (see §5).

## 2. CLI schema

```
python tools/asset/list_xarchive.py <dir-or-xarchive.rpf-or-iso> [--json] [--limit N] [--filter substr]
python tools/asset/list_xarchive.py <file-or-dir> --probe [--json]
python tools/asset/list_xarchive.py --selftest
```

| Arg | Type | Default | Meaning |
|---|---|---|---|
| `target` | path | required unless `--selftest` | directory (top-level `*.rpf` scan), single `.rpf`/xarchive, `.iso`, or `.xex` (rejected cleanly) |
| `--json` | flag | off | JSON output (`tool`, `schema`, `target`, `limit`, `filter`, `archives[]`, `errors[]`, `totals`; each entry has `path/hash/type/name_source/size/offset/resource_type/resource/compressed/flag/out_of_bounds`) |
| `--limit N` | int 1..100000 | 500 | max listed file rows per invocation (shared budget across dir mode); `matched` still counts all filtered rows |
| `--filter substr` | str | none | case-insensitive substring on sanitised path or `0x` hash hex |
| `--probe` | flag | off | container identity only: RPF3 header summary, XISO magic, XEX2, or unknown; no TOC listing |
| `--selftest` | flag | off | synthetic in-memory fixtures (via temp dir) covering parse/filter/limit/probe/error paths |

Exit codes: `0` ok · `1` corrupt/unparsable archive (or dir-mode partial failure) · `2` usage (argparse) · `3` unsupported container (bad magic, encrypted/non-plaintext TOC, ISO listing, XEX) · `4` not found / I/O error.

Text output example (synthetic fixture):
```
archive: <tmp>/xarchive_test.rpf
format: RPF3  file_bytes=8192  toc_bytes=182  header_entries=7  names=no_root
  f           8  r=0 c=0 flag=0x00000000 hash=0x00000103 off=4096 rt=0  /____evil.txt
  f          16  r=0 c=0 flag=0x00000000 hash=0x00000101 off=4096 rt=0  /root.txt
  f         200  r=0 c=1 flag=0x40000000 hash=0x00000106 off=4096 rt=6  /tune/Career/RubberBandTune01
  f         100  r=1 c=1 flag=0xC0000003 hash=0x00000104 off=4096 rt=0  /tune/RubberBandTune00
entries: matched=4 shown=4 limit=500 truncated=0
```

## 3. Format coverage and limits

| Format / case | Coverage | Notes |
|---|---|---|
| RPF3 plaintext header + TOC | Yes — magic, `toc_size`, `entry_count`, `reserved`, sentinel `0xFFFFFFFF`; root-dir validation; directory walk with child-range checks; file metadata rows; resource/compressed flags | TOC is read at byte 2048, capped at 32 MiB; file payloads are never read |
| RPF3 entry names | Name heap after `entry_count*16` bytes, mapped 1:1 when its NUL-terminated string count equals `entry_count` (`with_root`) or `entry_count-1` (`no_root`); otherwise `hash_only` placeholder `<hash:XXXXXXXX>` + warning | Heap-to-entry ordering is an assumption from public prose **[UNVERIFIED]** on a real archive; hash-only fallback keeps the lister useful regardless |
| RPF3 AES-256 encrypted TOC (retail MCLA) | **Not decrypted** — no key in scope. Detected via sentinel/root-entry structural validation and reported as `CorruptArchive: root entry is not a directory; TOC is encrypted or not plaintext RPF3` (exit 1) | This is the key real-copy blocker (§5) |
| LZX decompression / RSC5 | Not implemented (lister is metadata-only) | Phase 2+ per plan §7.2 |
| Directory input | Top-level `*.rpf` (case-insensitive), sorted, capped at 64; per-archive errors recorded; exit 1 if any failed | Non-recursive by design |
| `.iso` | `--probe`: XISO magic at `0x10000` (`MICROSOFT*XBOX*MEDIA`) detected (exit 0), else unknown (exit 3). Listing: always clean `iso_unsupported` (exit 3) — no ISO filesystem parser, no embedded-RPF carving | Read-only; only up to first 128 KiB ever read |
| `.xex` | Rejected with `xex_unsupported` (exit 3) | Pass folder or `.rpf` instead |
| Other magic | `UnsupportedFormat` (exit 3), magic echoed ASCII-escaped | |

### 3.1 Hardening / leak pass (all implemented)

- **File handles:** every open is a `with open(...)`; no path leaves a handle open; error paths close via context manager. Temp dir in `--selftest` is a context manager (cleanup proves no Windows handles leak).
- **Bounded reads:** header 20 B; TOC ≤ 32 MiB (`MAX_TOC_BYTES`); `_read_exact` enforces cap and exact length; `--probe` reads ≤ 128 KiB.
- **Bounded allocations:** `entry_count` capped at 200,000 before any per-entry loop; `toc_size < entry_count*16` rejected; name heap only split when NUL count equals `entry_count`/`entry_count-1` and length ≤ `entry_count*(MAX_NAME_BYTES+1)` (avoids a 32 MB NUL-bomb splitting into millions of objects).
- **Recursion cap:** iterative explicit stack, max directory depth 32, visited-index set breaks cycles/duplicates, warnings capped at 64 stored (20 shown in text).
- **Integer guards:** Python ints cannot wrap; explicit `offset + size > file_size`, `offset < 2048` (non-empty payload) OOB flag; child range `first == 0 / first + count > entry_count` checked; `toc_offset + toc_size > file_size` checked; `(word3 >> 11) * 2048` bounded by comparison.
- **Path-traversal name sanitisation:** names decoded bytes → printable ASCII only; `/ \ :` → `_`; `..` runs collapsed; leading/trailing dots/spaces stripped; never empty/`.`/`..`; segment ≤ 96 chars, path ≤ 512; output is display metadata only, never used to open/build a filesystem path.
- **Safe output:** `ensure_ascii=True` JSON, ASCII-escaped magic/name output, no raw bytes dumped, warning/entry output capped by `--limit`.
- **No writes to inputs, no extraction:** tool only `stat`/`open(...,'rb')`/`seek`/`read`; never writes game bytes anywhere.

## 4. Validation (exact commands, outputs, exit codes)

Environment: Python 3.10 32-bit (`C:\Program Files (x86)\Python310-32`), Windows, git-bash.

### 4.1 `py_compile`
```
$ python -m py_compile tools/asset/list_xarchive.py
PY_COMPILE_OK
exit=0   (tools/asset/__pycache__ removed afterwards; not kept in repo)
```

### 4.2 `--help`
```
$ python tools/asset/list_xarchive.py --help
usage: list_xarchive.py [-h] [--json] [--limit LIMIT] [--filter FILTER]
                        [--probe] [--selftest]
                        [target]

Clean-room read-only RPF3/xarchive lister (W08 spike). Never extracts,
decrypts or writes game assets.

positional arguments:
  target           directory containing .rpf files, a single .rpf/xarchive
                   file, or an .iso

options:
  -h, --help       show this help message and exit
  --json           emit JSON instead of text
  --limit LIMIT    max listed entries (default 500, max 100000)
  --filter FILTER  case-insensitive substring filter on path or hash hex
  --probe          identify container only (RPF3 header / XISO magic); no
                   listing
  --selftest       run in-memory synthetic self-test and exit
exit=0
```

### 4.3 `--selftest` (31/31 PASS, exit 0)
```
PASS header entry_count parsed
PASS four files listed (dirs omitted)
PASS root file path listed
PASS nested tune file path listed
PASS case-preserving nested path listed
PASS hostile name sanitised (no '..' or backslash)
PASS hostile name still listed in sanitised form
PASS resource/compressed flags decoded
PASS resource_type and flag bits decoded
PASS in-bounds payloads not flagged OOB
PASS name heap mapped without root name
PASS case-insensitive substring filter
PASS filter matches case-insensitively across path
PASS limit caps output, matched count preserved
PASS non-matching filter yields empty list
PASS filter can match hash hex
PASS truncated TOC rejected (CorruptArchive: truncated TOC: need bytes 2048..2086 but file is 1000 bytes)
PASS truncated header rejected (CorruptArchive: truncated header: file is 10 bytes, need 20)
PASS bad magic rejected (UnsupportedFormat: not an RPF3 archive (magic=ZIP3))
PASS absurd entry_count rejected before allocation (CorruptArchive: entry_count 4294967295 exceeds cap 200000)
PASS oversize TOC rejected (CorruptArchive: toc_size 33554448 exceeds cap 33554432)
PASS bad header sentinel rejected (CorruptArchive: bad header sentinel 0x12345678 (expected 0xFFFFFFFF); encrypted or unsupported RPF variant)
PASS encrypted/non-plaintext TOC rejected cleanly (CorruptArchive: root entry is not a directory; TOC is encrypted or not plaintext RPF3)
PASS directory cycle terminates and warns
PASS out-of-bounds payload flagged, not read
PASS XISO magic at 0x10000 identified
PASS XISO note says listing unsupported
PASS RPF3 probe header fields ok
PASS unknown container classified unknown
PASS directory scan finds .RPF case-insensitively
PASS directory scan skips non-rpf files
SELFTEST OK (31 checks passed)
exit=0
```

### 4.4 CLI smoke tests on synthetic fixtures (temp dir, cleaned up)

| Command | Result | Exit |
|---|---|---|
| `list_xarchive.py <tmp>/xarchive_test.rpf` | 4 file rows listed (see §2 example) | 0 |
| `list_xarchive.py <tmp>/xarchive_test.rpf --filter RUBBER --limit 1 --json` | 1 entry emitted, `matched: 2`, `truncated: true` | 0 |
| `list_xarchive.py <tmp>/fake.iso --probe` | `kind: xiso`, `xiso_magic: 1`, note: embedded RPF listing unsupported | 0 |
| `list_xarchive.py <tmp>/fake.iso` | `error: [iso_unsupported] ... ISO container detected (Xbox 360 XISO); embedded RPF/xarchive partition listing unsupported in this spike` | 3 |
| `list_xarchive.py <tmp>/bad.rpf` (magic `ZIP3`) | `error: [UnsupportedFormat] ... not an RPF3 archive (magic=ZIP3)` | 3 |
| `list_xarchive.py <tmp>/nope.rpf` | `error: [not_found] ... input not found` | 4 |
| `list_xarchive.py <tmp>` (dir with one good + one bad `.rpf`) | good archive listed, bad archive error line, overall exit 1 | 1 |

No game data was created, extracted or committed during validation; fixtures were synthetic bytes in the system temp dir only.

## 5. Blockers / open items and go/no-go status

| # | Item | Status |
|---:|---|---|
| B1 | **No complete user MCLA copy available in this lane.** The Xbox 360 ISO at `K:\C22167221459861C74BD18B65940C9DB.iso` is still being dumped. Read-only `stat` only at 19:01 UTC reported `3,581,747,200` bytes; the file was NOT opened, read or modified. Completeness unverified. | **[OPEN]** — do not touch K: until the user confirms the dump completed; no `--probe` of the ISO was run |
| B2 | **Retail MCLA RPF3 TOC is AES-256 ECB encrypted** per report §4 **[F]**. Without the key, a real `xarchive_*.rpf` will fail at plaintext root-entry validation (clean `CorruptArchive`, exit 1), not list. The spike proves plaintext RPF3 parsing and all error paths; real-copy listing needs either a key source the user supplies at runtime (out of scope here; explicit operator decision) or plaintext/unencrypted RPF3 input | **[OPEN]** — key handling is not implemented and was not invented |
| B3 | **Name-heap mapping and entry-field bit details are [UNVERIFIED]** on a real archive; hash-only fallback is in place. If a real plaintext archive disproves the `with_root`/`no_root` ordering, the lister degrades to hash-only names with a warning | **[UNVERIFIED]** |
| B4 | Four first outputs (tune list, `game/Race/...` localisation inventory, sector names/AABBs, road material names) require a successful real TOC read + content parsing (localisation/RSC5/tune); the lister only proves the file-row inventory path | Blocked on B1/B2 |
| B5 | ISO embedded RPF/xarchive partition listing unsupported (no ISO filesystem parser); XISO identity probe only | By design; future work if the user wants ISO-direct listing |
| B6 | Delete `__pycache__` after `py_compile` so the repo stays clean | Done |

**M3 / D11 go/no-go implication (W08 contribution, not the final decision):** the tool-side lister is ready and validated on synthetic plaintext RPF3; **inventory of a real MCLA copy is NOT yet proven** because no complete copy was accessible and the retail TOC is encrypted (B1/B2). Go/no-go remains **HOLD / not GO** until a real copy is listed and the four first outputs are observed; this matches W03 §4.3/§7 (M3 conditional GO only after W08 inventory + one-prop conversion proof). No M3/M4 code or asset claims are made.

## 6. Compliance checklist

- [x] stdlib only, Python 3; no network; user-run only; not shipped in ASI.
- [x] No extraction, decryption, decompression or asset writes; input opened read-only.
- [x] Clean-room from prose format facts; no LARecomp/CodeX code copied; sources cited in tool header.
- [x] Bounded reads/allocations, entry cap, depth cap, cycle guard, integer/OOB guards, path-traversal name sanitisation, safe ASCII/JSON output.
- [x] File handles closed on all paths; selftest temp dir cleaned by context manager.
- [x] Validation: `py_compile`, `--help`, `--selftest` (31 PASS), CLI smoke tests; exact outputs/exit codes captured above.
- [x] No source/INI/build/resource/game-data edits; write scope respected (`tools/asset/list_xarchive.py`, this report only; `__pycache__` removed).
- [ ] Real-copy listing — blocked (B1/B2).

Fix type: tooling | Duration: 2026-12-25T19:00:27Z-2026-12-25T19:01:09Z | Files: tools/asset/list_xarchive.py, docs/reports/world-W08-archive-lister.md
