#!/usr/bin/env python3
"""list_xarchive.py - clean-room, read-only archive lister (Definitive Edition W08 spike).

Purpose
-------
List metadata (directory paths, hashes, sizes, flags) of a user's own RAGE-style
xarchive / RPF3 file, a folder that contains such files, or (probe only) an
Xbox 360 XISO image. It NEVER extracts, decrypts, decompresses or writes game
asset bytes, and it never writes to the input path.

Format facts used (prose sources only; no LARecomp or CodeX code was copied):
  * docs/reports/larecomp-scaffold-analysis.md, section 4 "Container facts":
      - RPF3: 20-byte little-endian header: 'RPF3' magic, TOC size, entry count,
        0, 0xFFFFFFFF.
      - TOC at byte offset 2048; entries are 16 bytes followed by a name heap
        (in retail MCLA archives the TOC is AES-256 ECB protected; this spike
        has no key and does not attempt decryption).
      - File entry: {hash, size, (offset/2048)<<11 | resourceType, flag};
        directory entry: {hash, 0, 0x80000000 | firstChild, childCount};
        children are contiguous and hash-sorted.
      - File flag: bit31 = resource, bit30 = LZX compressed, remaining bits per
        public RPF3 descriptions encode segment sizes.
  * docs/plans/mcla-sa-definitive-edition-plan.md, section 7.2 / section 9 P1 W08:
      - user-run, Python 3 stdlib only, output never saved into the repo.
  * Xbox 360 XISO media magic at offset 0x10000 ("MICROSOFT*XBOX*MEDIA") is
    standard, widely documented Xbox disc-layout knowledge; used for --probe.

What this tool does NOT do
--------------------------
  * No extraction, no decompression (LZX), no AES decryption, no RSC5 parsing.
  * No ISO filesystem parsing or embedded-partition carving: an .iso target is
    identified (when it has the XISO magic) and reported as unsupported for
    listing (exit code 3).
  * No network access, no writes outside a system temp dir used by --selftest
    (deleted immediately after the test).

Exit codes
----------
  0  ok
  1  corrupt / unparsable archive, or one or more directory-mode archives failed
  2  usage error (argparse)
  3  unsupported container (bad magic, encrypted/unrecognised TOC, ISO listing)
  4  input not found / I/O error
"""

from __future__ import annotations

import argparse
import json
import os
import struct
import sys
import tempfile
from dataclasses import dataclass, field
from typing import Iterable, List, Optional, Sequence, Tuple

# ---------------------------------------------------------------------------
# Bounds / constants (all reads and allocations below are bounded by these)
# ---------------------------------------------------------------------------
HEADER_SIZE = 20
TOC_OFFSET = 2048
SECTOR_SIZE = 2048
MAX_TOC_BYTES = 32 * 1024 * 1024        # never read more than 32 MiB of TOC
MAX_ENTRIES = 200_000                   # hard cap on header entry_count
MAX_DEPTH = 32                          # directory recursion cap (iterative walk)
MAX_NAME_BYTES = 512                    # raw name length cap before sanitising
MAX_SEGMENT_LEN = 96                    # sanitised path segment cap
MAX_PATH_LEN = 512                      # sanitised full path cap
MAX_ARCHIVES = 64                       # max .rpf files scanned in directory mode
DEFAULT_LIMIT = 500                     # default max listed entries
MAX_LIMIT = 100_000                     # user-facing --limit cap
MAX_WARNINGS_SHOWN = 20                 # text-mode warning lines per archive
PROBE_READ = 0x20000                    # 128 KiB header window for --probe
XISO_MAGIC_OFFSET = 0x10000
XISO_MAGIC = b"MICROSOFT*XBOX*MEDIA"

EXIT_OK = 0
EXIT_ERROR = 1
EXIT_USAGE = 2
EXIT_UNSUPPORTED = 3
EXIT_IO = 4


class ArchiveError(Exception):
    """Base error with an associated process exit code."""

    exit_code = EXIT_ERROR

    def __init__(self, message: str, exit_code: Optional[int] = None) -> None:
        super().__init__(message)
        if exit_code is not None:
            self.exit_code = exit_code


class UnsupportedFormat(ArchiveError):
    exit_code = EXIT_UNSUPPORTED


class CorruptArchive(ArchiveError):
    exit_code = EXIT_ERROR


class IOFailure(ArchiveError):
    exit_code = EXIT_IO


# ---------------------------------------------------------------------------
# Data model
# ---------------------------------------------------------------------------
@dataclass
class Record:
    path: str
    hash: int
    kind: str            # "file" | "dir"
    size: int = 0
    offset: int = 0
    resource_type: int = 0
    flag: int = 0
    resource: bool = False
    compressed: bool = False
    oob: bool = False    # file payload range lies outside the archive
    name_source: str = "plain"  # "plain" | "hash"

    def to_dict(self) -> dict:
        d = {
            "path": self.path,
            "hash": "0x%08X" % self.hash,
            "type": self.kind,
            "name_source": self.name_source,
        }
        if self.kind == "file":
            d.update({
                "size": self.size,
                "offset": self.offset,
                "resource_type": self.resource_type,
                "resource": self.resource,
                "compressed": self.compressed,
                "flag": "0x%08X" % self.flag,
                "out_of_bounds": self.oob,
            })
        return d


@dataclass
class ArchiveInfo:
    path: str
    format: str = "RPF3"
    file_size: int = 0
    toc_size: int = 0
    entry_count: int = 0
    reserved: int = 0
    name_mode: str = "hash_only"   # with_root | no_root | hash_only
    records: List[Record] = field(default_factory=list)
    warnings: List[str] = field(default_factory=list)
    walk_truncated: bool = False

    def header_dict(self) -> dict:
        return {
            "path": self.path,
            "format": self.format,
            "file_size": self.file_size,
            "toc_size": self.toc_size,
            "entry_count": self.entry_count,
            "reserved": self.reserved,
            "name_mode": self.name_mode,
            "walk_truncated": self.walk_truncated,
            "warnings": list(self.warnings),
        }


# ---------------------------------------------------------------------------
# Low-level bounded helpers
# ---------------------------------------------------------------------------
def _read_exact(fh, n: int, what: str) -> bytes:
    """Read exactly n bytes or raise CorruptArchive."""
    if n < 0 or n > MAX_TOC_BYTES:
        raise CorruptArchive("%s: read size %d exceeds bound" % (what, n))
    try:
        data = fh.read(n)
    except OSError as exc:
        raise IOFailure("read failed for %s: %s" % (what, exc)) from exc
    if data is None or len(data) != n:
        got = 0 if data is None else len(data)
        raise CorruptArchive("truncated %s: need %d bytes, got %d" % (what, n, got))
    return data


def _sanitize_segment(raw: bytes, name_source: str) -> Tuple[str, bool]:
    """Turn a raw archive name byte string into a safe single path segment.

    Returns (segment, altered). Guarantees: printable ASCII only, no '/', '\\',
    ':', no leading/trailing '.' or spaces, never '', '.', or '..', bounded
    length. Nothing here is ever used to build a filesystem path; output is
    display/metadata only.
    """
    altered = False
    if len(raw) > MAX_NAME_BYTES:
        raw = raw[:MAX_NAME_BYTES]
        altered = True
    out_chars: List[str] = []
    for b in raw:
        if 0x20 <= b <= 0x7E:
            ch = chr(b)
            if ch in "/:\\":
                out_chars.append("_")
                altered = True
            else:
                out_chars.append(ch)
        else:
            out_chars.append("_")
            altered = True
    s = "".join(out_chars)
    # collapse any '..' run and dots at both ends (defeats traversal-looking names)
    while ".." in s:
        s = s.replace("..", "_")
        altered = True
    stripped = s.strip(" .")
    if stripped != s:
        s = stripped
        altered = True
    if s == "":
        s = "_"
        altered = True
    if len(s) > MAX_SEGMENT_LEN:
        s = s[:MAX_SEGMENT_LEN]
        altered = True
    if name_source != "plain":
        altered = True
    return s, altered


def _hash_segment(h: int) -> str:
    return "<hash:%08X>" % (h & 0xFFFFFFFF)


# ---------------------------------------------------------------------------
# RPF3 parsing (bounded, read-only)
# ---------------------------------------------------------------------------
def parse_rpf3(path: str, max_entries: int = MAX_ENTRIES) -> ArchiveInfo:
    """Parse an RPF3 header + TOC, returning a listing of entries.

    Only metadata is read: at most the 20-byte header and the TOC (bounded by
    MAX_TOC_BYTES). File payloads are never read.
    """
    try:
        file_size = os.path.getsize(path)
    except OSError as exc:
        raise IOFailure("cannot stat %s: %s" % (path, exc)) from exc
    if not os.path.isfile(path):
        raise IOFailure("not a regular file: %s" % path)

    try:
        with open(path, "rb") as fh:
            if file_size < HEADER_SIZE:
                raise CorruptArchive(
                    "truncated header: file is %d bytes, need %d" % (file_size, HEADER_SIZE))
            header = _read_exact(fh, HEADER_SIZE, "header")
            magic = header[:4]
            if magic != b"RPF3":
                raise UnsupportedFormat(
                    "not an RPF3 archive (magic=%s)" % _safe_repr_bytes(magic))
            toc_size, entry_count, reserved, sentinel = struct.unpack_from("<IIII", header, 4)

            info = ArchiveInfo(path=path, file_size=file_size, toc_size=toc_size,
                               entry_count=entry_count, reserved=reserved)
            if sentinel != 0xFFFFFFFF:
                raise CorruptArchive(
                    "bad header sentinel 0x%08X (expected 0xFFFFFFFF); "
                    "encrypted or unsupported RPF variant" % sentinel)
            if reserved != 0:
                info.warnings.append("header reserved field is 0x%08X (expected 0)" % reserved)
            if entry_count == 0:
                raise CorruptArchive("entry_count is 0")
            if entry_count > max_entries or entry_count > MAX_ENTRIES:
                raise CorruptArchive(
                    "entry_count %d exceeds cap %d" % (entry_count, min(max_entries, MAX_ENTRIES)))
            if toc_size < entry_count * 16:
                raise CorruptArchive(
                    "toc_size %d smaller than entry table (%d entries x 16 = %d)"
                    % (toc_size, entry_count, entry_count * 16))
            if toc_size > MAX_TOC_BYTES:
                raise CorruptArchive(
                    "toc_size %d exceeds cap %d" % (toc_size, MAX_TOC_BYTES))
            toc_end = TOC_OFFSET + toc_size
            if toc_end > file_size:
                raise CorruptArchive(
                    "truncated TOC: need bytes %d..%d but file is %d bytes"
                    % (TOC_OFFSET, toc_end, file_size))

            fh.seek(TOC_OFFSET)
            toc = _read_exact(fh, toc_size, "TOC")
    except OSError as exc:
        raise IOFailure("cannot read %s: %s" % (path, exc)) from exc

    if len(toc) < entry_count * 16:  # defensive; _read_exact already enforces
        raise CorruptArchive("short TOC after read")

    # Entry table: fixed 16-byte little-endian records.
    entries: List[Tuple[int, int, int, int]] = []
    try:
        for i in range(entry_count):
            entries.append(struct.unpack_from("<IIII", toc, i * 16))
    except struct.error as exc:
        raise CorruptArchive("entry table unpack failed: %s" % exc) from exc

    # Root entry must be a directory (hash 0, a == 0, high bit set in word 3).
    root_h, root_a, root_b, root_c = entries[0]
    if root_a != 0 or (root_b & 0x80000000) == 0:
        raise CorruptArchive(
            "root entry is not a directory; TOC is encrypted or not plaintext RPF3")

    # Name heap: entries table is followed by NUL-terminated names. Count is
    # either entry_count (root name "/" included) or entry_count - 1 (root
    # implicit). Anything else is treated as hash-only names.
    names_raw = toc[entry_count * 16:]
    names: Optional[List[bytes]] = None
    if len(names_raw) <= entry_count * (MAX_NAME_BYTES + 1):
        nul_count = names_raw.count(b"\x00")
        if nul_count in (entry_count, entry_count - 1):
            parts = names_raw.split(b"\x00")
            while parts and parts[-1] == b"":
                parts.pop()
            if len(parts) in (entry_count, entry_count - 1) and all(
                    len(p) > 0 for p in parts):
                names = parts
                info.name_mode = "with_root" if len(parts) == entry_count else "no_root"
    if names is None:
        info.name_mode = "hash_only"
        if len(names_raw) > 0:
            info.warnings.append(
                "name heap did not match entry count; listing hash-only names")
    else:
        info.name_mode = "with_root" if len(names) == entry_count else "no_root"

    def entry_name(idx: int) -> Tuple[str, str]:
        """Return (sanitized segment, name_source) for entry index idx."""
        if names is not None:
            if info.name_mode == "with_root":
                raw = names[idx]
            else:
                raw = names[idx - 1] if idx >= 1 else b"/"
            if idx == 0:
                return "/", "plain"
            seg, _alt = _sanitize_segment(raw, "plain")
            return seg, "plain"
        if idx == 0:
            return "/", "plain"
        return _hash_segment(entries[idx][0]), "hash"

    # Iterative directory walk with cycle/depth/entry caps.
    info_records: List[Record] = []
    visited = set()
    warnings = info.warnings
    stack: List[Tuple[int, Tuple[str, ...], int]] = [(0, tuple(), 0)]

    def add_warning(msg: str) -> None:
        if len(warnings) < 64:
            warnings.append(msg)
        elif len(warnings) == 64:
            warnings.append("warning cap reached; further warnings suppressed")

    while stack:
        idx, parts, depth = stack.pop()
        if idx < 0 or idx >= entry_count:
            add_warning("child index %d out of range" % idx)
            continue
        if idx in visited:
            add_warning("duplicate/cyclic entry index %d skipped" % idx)
            continue
        if depth > MAX_DEPTH:
            add_warning("directory depth cap %d reached; subtree skipped" % MAX_DEPTH)
            continue
        if len(visited) >= min(max_entries, MAX_ENTRIES):
            info.walk_truncated = True
            add_warning("walk entry cap reached; listing truncated")
            break
        visited.add(idx)
        h, a, b, c = entries[idx]

        if a == 0 and (b & 0x80000000) != 0:
            # Directory entry.
            first = b & 0x7FFFFFFF
            count = c
            if idx == 0:
                dir_parts = parts
            else:
                seg, src = entry_name(idx)
                dir_parts = parts + (seg,)
                if seg != "/" and src == "plain":
                    p = "/" + "/".join(dir_parts)
                    if len(p) > MAX_PATH_LEN:
                        add_warning("path length cap reached at entry %d" % idx)
                        continue
            if count == 0:
                continue
            if first == 0 or first >= entry_count or first + count > entry_count:
                add_warning(
                    "directory entry %d child range %d..%d out of range" % (idx, first, first + count - 1))
                continue
            if count > entry_count:
                add_warning("directory entry %d child count %d exceeds entry count" % (idx, count))
                continue
            for child in range(first + count - 1, first - 1, -1):
                stack.append((child, dir_parts, depth + 1))
        else:
            # File entry.
            seg, src = entry_name(idx)
            full_parts = parts + (seg,)
            path_str = "/" + "/".join(full_parts)
            if len(path_str) > MAX_PATH_LEN:
                add_warning("path length cap reached at entry %d" % idx)
                continue
            size = a
            offset = (b >> 11) * SECTOR_SIZE
            resource_type = b & 0x7FF
            flag = c
            oob = (offset + size > file_size) or (size > 0 and offset < TOC_OFFSET)
            info_records.append(Record(
                path=path_str,
                hash=h,
                kind="file",
                size=size,
                offset=offset,
                resource_type=resource_type,
                flag=flag,
                resource=bool(flag & 0x80000000),
                compressed=bool(flag & 0x40000000),
                oob=oob,
                name_source=src,
            ))

    # Directory records are not emitted as listing rows; files only.
    info_records.sort(key=lambda r: (r.path.lower(), r.hash))
    info.records = info_records
    return info


def _safe_repr_bytes(data: bytes, limit: int = 16) -> str:
    """Printable ASCII repr of a short byte string (safe for terminal output)."""
    out = []
    for b in data[:limit]:
        if 0x20 <= b <= 0x7E and b not in (0x5C,):
            out.append(chr(b))
        else:
            out.append("\\x%02X" % b)
    return "".join(out)


# ---------------------------------------------------------------------------
# Filtering / limiting
# ---------------------------------------------------------------------------
def select_records(records: Sequence[Record], substr: Optional[str],
                   limit: int) -> Tuple[List[Record], int]:
    """Apply case-insensitive substring filter and a bounded output limit.

    Returns (emitted, matched_count). Deduplicates nothing; preserves order.
    """
    needle = substr.lower() if substr else None
    matched: List[Record] = []
    for rec in records:
        if needle is not None:
            hay_path = rec.path.lower()
            hay_hash = "0x%08x" % rec.hash
            if needle not in hay_path and needle not in hay_hash:
                continue
        matched.append(rec)
    return matched[:limit], len(matched)


# ---------------------------------------------------------------------------
# Container probe (RPF3 magic / XISO magic / XEX2) - bounded header reads only
# ---------------------------------------------------------------------------
def probe_file(path: str) -> dict:
    """Identify a file's container kind using bounded header reads."""
    try:
        size = os.path.getsize(path)
    except OSError as exc:
        raise IOFailure("cannot stat %s: %s" % (path, exc)) from exc
    if not os.path.isfile(path):
        raise IOFailure("not a regular file: %s" % path)
    info = {
        "path": path,
        "size": size,
        "kind": "unknown",
        "xiso_magic": False,
        "rpf3": None,
        "note": "",
    }
    try:
        with open(path, "rb") as fh:
            window = fh.read(min(size, PROBE_READ))
    except OSError as exc:
        raise IOFailure("cannot read %s: %s" % (path, exc)) from exc

    if window[:4] == b"XEX2":
        info["kind"] = "xex"
        info["note"] = "Xbox 360 executable (default.xex), not an archive"
    if window[:4] == b"RPF3":
        info["kind"] = "rpf3"
        hdr = {"magic": "RPF3"}
        if len(window) >= HEADER_SIZE:
            toc_size, entry_count, reserved, sentinel = struct.unpack_from("<IIII", window, 4)
            hdr.update({
                "toc_size": toc_size,
                "entry_count": entry_count,
                "reserved": reserved,
                "sentinel": "0x%08X" % sentinel,
                "header_ok": sentinel == 0xFFFFFFFF and entry_count > 0
                             and entry_count <= MAX_ENTRIES,
            })
        info["rpf3"] = hdr
    if size >= XISO_MAGIC_OFFSET + len(XISO_MAGIC):
        if len(window) >= XISO_MAGIC_OFFSET + len(XISO_MAGIC) and \
                window[XISO_MAGIC_OFFSET:XISO_MAGIC_OFFSET + len(XISO_MAGIC)] == XISO_MAGIC:
            info["xiso_magic"] = True
            info["kind"] = "xiso"
            info["note"] = ("Xbox 360 XISO media magic present at 0x%X; "
                            "embedded RPF/xarchive partition listing is unsupported "
                            "in this spike (no ISO filesystem parser)" % XISO_MAGIC_OFFSET)
    if info["kind"] == "unknown":
        info["note"] = "unrecognised container magic"
    return info


# ---------------------------------------------------------------------------
# Output formatting (text / JSON)
# ---------------------------------------------------------------------------
def format_text_archive(info: ArchiveInfo, emitted: Sequence[Record],
                        matched: int, limit: int) -> List[str]:
    lines: List[str] = []
    lines.append("archive: %s" % info.path)
    lines.append(
        "format: %s  file_bytes=%d  toc_bytes=%d  header_entries=%d  names=%s"
        % (info.format, info.file_size, info.toc_size, info.entry_count, info.name_mode))
    for rec in emitted:
        if rec.kind == "file":
            lines.append(
                "  f  %10d  r=%d c=%d flag=0x%08X hash=0x%08X off=%d rt=%d%s  %s"
                % (rec.size, int(rec.resource), int(rec.compressed), rec.flag, rec.hash,
                   rec.offset, rec.resource_type, " OOB" if rec.oob else "", rec.path))
        else:
            lines.append("  d  hash=0x%08X  %s" % (rec.hash, rec.path))
    lines.append("entries: matched=%d shown=%d limit=%d truncated=%d"
                 % (matched, len(emitted), limit, int(matched > len(emitted))))
    if info.walk_truncated:
        lines.append("walk_truncated=1")
    if info.warnings:
        lines.append("warnings: %d" % len(info.warnings))
        for w in info.warnings[:MAX_WARNINGS_SHOWN]:
            lines.append("  warn: %s" % w)
        if len(info.warnings) > MAX_WARNINGS_SHOWN:
            lines.append("  warn: ... %d more suppressed"
                         % (len(info.warnings) - MAX_WARNINGS_SHOWN))
    return lines


def print_probe(info: dict, as_json: bool) -> None:
    if as_json:
        print(json.dumps({"tool": "list_xarchive", "schema": 1, "probe": info},
                         indent=2, ensure_ascii=True))
        return
    print("path: %s" % info["path"])
    print("size: %d" % info["size"])
    print("kind: %s" % info["kind"])
    print("xiso_magic: %s" % int(info["xiso_magic"]))
    if info.get("rpf3"):
        print("rpf3_header: %s" % json.dumps(info["rpf3"], sort_keys=True))
    if info.get("note"):
        print("note: %s" % info["note"])


# ---------------------------------------------------------------------------
# Directory input handling
# ---------------------------------------------------------------------------
def find_rpf_files(directory: str) -> Tuple[List[str], bool]:
    """Return (sorted .rpf paths, truncated_flag) in directory (top-level only)."""
    try:
        names = sorted(os.listdir(directory))
    except OSError as exc:
        raise IOFailure("cannot list directory %s: %s" % (directory, exc)) from exc
    found: List[str] = []
    for name in names:
        if len(found) >= MAX_ARCHIVES:
            return found, True
        if name.lower().endswith(".rpf"):
            full = os.path.join(directory, name)
            if os.path.isfile(full):
                found.append(full)
    return found, False


# ---------------------------------------------------------------------------
# Self-test (synthetic fixtures only; never touches game data)
# ---------------------------------------------------------------------------
def _build_synthetic_rpf3(entries: Sequence[Tuple[int, int, int, int]],
                          names: Optional[Sequence[bytes]],
                          data_bytes: int = 4096,
                          toc_size_override: Optional[int] = None,
                          entry_count_override: Optional[int] = None,
                          sentinel: int = 0xFFFFFFFF,
                          reserved: int = 0) -> bytes:
    """Build a tiny synthetic RPF3 byte blob for selftest only."""
    entry_blob = b"".join(struct.pack("<IIII", *e) for e in entries)
    name_blob = b""
    if names is not None:
        name_blob = b"".join(n + b"\x00" for n in names)
    toc = entry_blob + name_blob
    toc_size = len(toc) if toc_size_override is None else toc_size_override
    entry_count = len(entries) if entry_count_override is None else entry_count_override
    header = b"RPF3" + struct.pack("<IIII", toc_size, entry_count, reserved, sentinel)
    header = header.ljust(TOC_OFFSET, b"\x00")
    body = header + toc
    body = body.ljust(TOC_OFFSET + len(toc), b"\x00")
    # pad so data starts at an aligned offset
    data_start = ((len(body) + SECTOR_SIZE - 1) // SECTOR_SIZE) * SECTOR_SIZE
    body = body.ljust(data_start, b"\x00") + bytes(data_bytes)
    return body


def _selftest_fixture() -> bytes:
    """One synthetic archive covering dirs, files, flags and a hostile name."""
    # 0 root dir -> children 1..3
    # 1 file root.txt
    # 2 dir tune -> children 4..5
    # 3 file hostile '../../evil.txt'
    # 4 file RubberBandTune00 (resource + compressed flags)
    # 5 dir Career -> child 6
    # 6 file RubberBandTune01 (resource type 6)
    off_base = 4096
    entries = [
        (0x00000000, 0, 0x80000000 | 1, 3),
        (0x00000101, 16, (off_base // SECTOR_SIZE) << 11 | 0, 0x00000000),
        (0x00000102, 0, 0x80000000 | 4, 2),
        (0x00000103, 8, (off_base // SECTOR_SIZE) << 11 | 0, 0x00000000),
        (0x00000104, 100, (off_base // SECTOR_SIZE) << 11 | 0,
         0x80000000 | 0x40000000 | 3),
        (0x00000105, 0, 0x80000000 | 6, 1),
        (0x00000106, 200, (off_base // SECTOR_SIZE) << 11 | 6, 0x40000000),
    ]
    names = [
        b"root.txt",            # entry 1
        b"tune",                # entry 2
        b"../../evil.txt",      # entry 3
        b"RubberBandTune00",    # entry 4
        b"Career",              # entry 5
        b"RubberBandTune01",    # entry 6
    ]
    return _build_synthetic_rpf3(entries, names)


def _write_temp(base_dir: str, name: str, data: bytes) -> str:
    path = os.path.join(base_dir, name)
    with open(path, "wb") as fh:
        fh.write(data)
    return path


def run_selftest() -> int:
    """Exercise parse, filter, limit, probe and error paths on synthetic bytes."""
    passed = 0

    def check(cond: bool, label: str) -> None:
        nonlocal passed
        if not cond:
            raise AssertionError(label)
        passed += 1
        print("PASS %s" % label)

    def expect_error(exc_type, fn, label: str) -> None:
        nonlocal passed
        try:
            fn()
        except exc_type as exc:
            passed += 1
            print("PASS %s (%s: %s)" % (label, type(exc).__name__, exc))
            return
        except ArchiveError as exc:
            raise AssertionError("%s: wrong error %s: %s" % (label, type(exc).__name__, exc))
        raise AssertionError("%s: expected %s, no error raised" % (label, exc_type.__name__))

    fixture = _selftest_fixture()
    with tempfile.TemporaryDirectory(prefix="w08_selftest_") as td:
        good = _write_temp(td, "synthetic.rpf", fixture)

        # 1. Valid parse.
        info = parse_rpf3(good)
        paths = [r.path for r in info.records]
        check(info.entry_count == 7, "header entry_count parsed")
        check(len(info.records) == 4, "four files listed (dirs omitted)")
        check("/root.txt" in paths, "root file path listed")
        check("/tune/RubberBandTune00" in paths, "nested tune file path listed")
        check("/tune/Career/RubberBandTune01" in paths, "case-preserving nested path listed")
        check(all(".." not in p and "\\" not in p for p in paths),
              "hostile name sanitised (no '..' or backslash)")
        check(any(p.startswith("/") and "_" in p and "evil.txt" in p for p in paths),
              "hostile name still listed in sanitised form")
        by_path = {r.path: r for r in info.records}
        rb0 = by_path["/tune/RubberBandTune00"]
        check(rb0.resource and rb0.compressed and rb0.size == 100,
              "resource/compressed flags decoded")
        rb1 = by_path["/tune/Career/RubberBandTune01"]
        check(rb1.resource_type == 6 and rb1.resource is False and rb1.compressed,
              "resource_type and flag bits decoded")
        check(not any(r.oob for r in info.records), "in-bounds payloads not flagged OOB")
        check(info.name_mode == "no_root", "name heap mapped without root name")

        # 2. Filter + limit.
        sel, matched = select_records(info.records, "rubberband", 10)
        check(len(sel) == 2 and matched == 2, "case-insensitive substring filter")
        sel2, matched2 = select_records(info.records, "CAREER", 10)
        check(len(sel2) == 1 and matched2 == 1 and sel2[0].path.endswith("RubberBandTune01"),
              "filter matches case-insensitively across path")
        sel3, matched3 = select_records(info.records, None, 1)
        check(len(sel3) == 1 and matched3 == 4, "limit caps output, matched count preserved")
        sel4, matched4 = select_records(info.records, "no-such-thing", 10)
        check(len(sel4) == 0 and matched4 == 0, "non-matching filter yields empty list")
        selh, matchedh = select_records(info.records, "104", 10)
        check(len(selh) == 1 and matchedh == 1, "filter can match hash hex")

        # 3. Corrupt / truncated / unsupported inputs.
        trunc = _write_temp(td, "truncated.rpf",
                            _build_synthetic_rpf3([(0, 0, 0x80000000 | 1, 1), (1, 4, 0, 0)],
                                                  [b"a.txt"])[:1000])
        expect_error(CorruptArchive, lambda: parse_rpf3(trunc), "truncated TOC rejected")

        tiny = _write_temp(td, "tiny.rpf", fixture[:10])
        expect_error(CorruptArchive, lambda: parse_rpf3(tiny), "truncated header rejected")

        badmagic = _write_temp(td, "bad.rpf", b"ZIP3" + fixture[4:])
        expect_error(UnsupportedFormat, lambda: parse_rpf3(badmagic), "bad magic rejected")

        absurdcnt = _write_temp(td, "absurd.rpf",
                                _build_synthetic_rpf3([(0, 0, 0x80000000 | 1, 0)], [],
                                                      entry_count_override=0xFFFFFFFF))
        expect_error(CorruptArchive, lambda: parse_rpf3(absurdcnt),
                     "absurd entry_count rejected before allocation")

        bigtoc = _write_temp(td, "bigtoc.rpf",
                             _build_synthetic_rpf3([(0, 0, 0x80000000 | 1, 0)], [],
                                                   toc_size_override=MAX_TOC_BYTES + 16))
        expect_error(CorruptArchive, lambda: parse_rpf3(bigtoc), "oversize TOC rejected")

        badsentinel = _write_temp(td, "sentinel.rpf",
                                  _build_synthetic_rpf3([(0, 0, 0x80000000 | 1, 0)], [],
                                                        sentinel=0x12345678))
        expect_error(CorruptArchive, lambda: parse_rpf3(badsentinel),
                     "bad header sentinel rejected")

        # TOC that looks like ciphertext / garbage (root entry not a directory).
        enc = bytearray(fixture)
        enc[TOC_OFFSET:TOC_OFFSET + 16] = b"\xAA" * 16
        encpath = _write_temp(td, "encrypted.rpf", bytes(enc))
        expect_error(CorruptArchive, lambda: parse_rpf3(encpath),
                     "encrypted/non-plaintext TOC rejected cleanly")

        # 4. Defensive walk: directory cycle and OOB file payload.
        cyc_entries = [
            (0, 0, 0x80000000 | 1, 1),          # root -> 1
            (0x10, 0, 0x80000000 | 1, 1),       # dir 1 -> itself (cycle)
            (0x20, 100000, 4096 | 6, 0x80000000),  # oob file (unreachable)
        ]
        cyc = _write_temp(td, "cycle.rpf",
                          _build_synthetic_rpf3(cyc_entries, [b"loop", b"x.bin"]))
        cinfo = parse_rpf3(cyc)
        check(len(cinfo.records) == 0 and any("cyclic" in w for w in cinfo.warnings),
              "directory cycle terminates and warns")

        oob_entries = [
            (0, 0, 0x80000000 | 1, 1),
            (0x30, 0xFFFFF000, 4096 | 0, 0),   # size far beyond the file
        ]
        oobp = _write_temp(td, "oob.rpf",
                           _build_synthetic_rpf3(oob_entries, [b"huge.bin"]))
        oinfo = parse_rpf3(oobp)
        check(len(oinfo.records) == 1 and oinfo.records[0].oob is True,
              "out-of-bounds payload flagged, not read")

        # 5. --probe identification (bounded header reads).
        xiso = _write_temp(td, "fake.iso", b"\x00" * XISO_MAGIC_OFFSET + XISO_MAGIC + b"\x00" * 64)
        pinfo = probe_file(xiso)
        check(pinfo["kind"] == "xiso" and pinfo["xiso_magic"],
              "XISO magic at 0x10000 identified")
        check(pinfo["note"].find("unsupported") >= 0, "XISO note says listing unsupported")
        ninfo = probe_file(good)
        check(ninfo["kind"] == "rpf3" and ninfo["rpf3"]["header_ok"],
              "RPF3 probe header fields ok")
        rand = _write_temp(td, "noise.bin", b"not-an-archive" * 8)
        rinfo = probe_file(rand)
        check(rinfo["kind"] == "unknown", "unknown container classified unknown")

        # 6. Directory scan (top-level .rpf only, case-insensitive extension).
        d1 = _write_temp(td, "AAA.RPF", fixture)
        _write_temp(td, "notes.txt", b"ignored")
        files, trunc_flag = find_rpf_files(td)
        check(any(os.path.basename(f) == "AAA.RPF" for f in files) and not trunc_flag,
              "directory scan finds .RPF case-insensitively")
        check(all(f.lower().endswith(".rpf") for f in files),
              "directory scan skips non-rpf files")
        del d1

    print("SELFTEST OK (%d checks passed)" % passed)
    return EXIT_OK


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        prog="list_xarchive.py",
        description="Clean-room read-only RPF3/xarchive lister (W08 spike). "
                    "Never extracts, decrypts or writes game assets.",
    )
    parser.add_argument("target", nargs="?",
                        help="directory containing .rpf files, a single .rpf/xarchive file, or an .iso")
    parser.add_argument("--json", action="store_true", help="emit JSON instead of text")
    parser.add_argument("--limit", type=int, default=DEFAULT_LIMIT,
                        help="max listed entries (default %d, max %d)" % (DEFAULT_LIMIT, MAX_LIMIT))
    parser.add_argument("--filter", default=None,
                        help="case-insensitive substring filter on path or hash hex")
    parser.add_argument("--probe", action="store_true",
                        help="identify container only (RPF3 header / XISO magic); no listing")
    parser.add_argument("--selftest", action="store_true",
                        help="run in-memory synthetic self-test and exit")
    args = parser.parse_args(argv)

    if args.selftest:
        return run_selftest()
    if not args.target:
        parser.error("target path is required unless --selftest is given")
    if args.limit < 1 or args.limit > MAX_LIMIT:
        parser.error("--limit must be between 1 and %d" % MAX_LIMIT)
    if args.filter is not None and args.filter == "":
        args.filter = None

    target = args.target

    # ---- probe mode ------------------------------------------------------
    if args.probe:
        if os.path.isdir(target):
            try:
                files, trunc = find_rpf_files(target)
            except IOFailure as exc:
                print("error: %s" % exc)
                return exc.exit_code
            probes = []
            for p in files:
                try:
                    probes.append(probe_file(p))
                except ArchiveError as exc:
                    probes.append({"path": p, "kind": "error", "size": 0,
                                   "xiso_magic": False, "rpf3": None, "note": str(exc)})
            if args.json:
                print(json.dumps({"tool": "list_xarchive", "schema": 1,
                                  "probes": probes, "directory_truncated": trunc},
                                 indent=2, ensure_ascii=True))
            else:
                if not probes:
                    print("no .rpf files found in %s" % target)
                for info in probes:
                    print_probe(info, False)
            return EXIT_OK if probes else EXIT_IO
        try:
            info = probe_file(target)
        except ArchiveError as exc:
            print("error: %s" % exc)
            return exc.exit_code
        print_probe(info, args.json)
        if info["kind"] in ("rpf3", "xiso", "xex"):
            return EXIT_OK
        return EXIT_UNSUPPORTED

    # ---- directory / iso / single archive --------------------------------
    errors: List[dict] = []
    archives_out: List[dict] = []
    text_blocks: List[List[str]] = []
    total_matched = 0
    total_shown = 0
    remaining = args.limit

    def add_error(path: str, code: str, msg: str) -> None:
        errors.append({"path": path, "code": code, "message": msg})

    if os.path.isdir(target):
        try:
            rpf_files, dir_trunc = find_rpf_files(target)
        except IOFailure as exc:
            print("error: %s" % exc)
            return exc.exit_code
        if not rpf_files:
            print("error: no .rpf files found in directory %s" % target)
            return EXIT_IO
        inputs = rpf_files
    else:
        dir_trunc = False
        inputs = [target]

    for path in inputs:
        lower = path.lower()
        if not os.path.exists(path):
            msg = "input not found: %s" % path
            add_error(path, "not_found", msg)
            continue
        if not os.path.isfile(path):
            add_error(path, "not_file", "not a regular file: %s" % path)
            continue
        # ISO handling (never parsed, never scanned; identify only).
        if lower.endswith(".iso"):
            try:
                probe = probe_file(path)
            except ArchiveError as exc:
                add_error(path, "io_error", str(exc))
                continue
            if probe["kind"] == "xiso":
                msg = ("ISO container detected (Xbox 360 XISO); embedded RPF/xarchive "
                       "partition listing unsupported in this spike")
                add_error(path, "iso_unsupported", msg)
            else:
                msg = ("ISO target is not a recognised XISO image; listing unsupported "
                       "(kind=%s)" % probe["kind"])
                add_error(path, "iso_unsupported", msg)
            continue
        if lower.endswith(".xex"):
            add_error(path, "xex_unsupported",
                      "XEX executable given; pass the folder or an .rpf archive instead")
            continue

        try:
            info = parse_rpf3(path)
        except ArchiveError as exc:
            add_error(path, type(exc).__name__, str(exc))
            continue

        emitted: List[Record] = []
        matched = 0
        if remaining > 0:
            emitted, matched = select_records(info.records, args.filter, remaining)
        else:
            # budget exhausted: still count matches for truthful totals
            _, matched = select_records(info.records, args.filter, 1)
        remaining -= len(emitted)
        total_matched += matched
        total_shown += len(emitted)

        if args.json:
            hdr = info.header_dict()
            hdr.update({
                "ok": True,
                "matched": matched,
                "entries": [r.to_dict() for r in emitted],
                "truncated": matched > len(emitted),
            })
            archives_out.append(hdr)
        else:
            text_blocks.append(format_text_archive(info, emitted, matched, args.limit))

    if args.json:
        payload = {
            "tool": "list_xarchive",
            "schema": 1,
            "target": target,
            "limit": args.limit,
            "filter": args.filter,
            "archives": archives_out,
            "errors": errors,
            "totals": {"matched": total_matched, "shown": total_shown,
                       "directory_truncated": bool(dir_trunc)},
        }
        print(json.dumps(payload, indent=2, ensure_ascii=True))
    else:
        for block in text_blocks:
            for line in block:
                print(line)
            print("")
        for err in errors:
            print("error: [%s] %s: %s" % (err["code"], err["path"], err["message"]))
        if len(text_blocks) > 1:
            print("totals: archives=%d matched=%d shown=%d limit=%d"
                  % (len(text_blocks), total_matched, total_shown, args.limit))
        if dir_trunc:
            print("warn: directory scan capped at %d .rpf files" % MAX_ARCHIVES)

    if errors:
        # all inputs failed -> classify by first error's nature
        if not archives_out and not text_blocks:
            codes = {e["code"] for e in errors}
            if codes & {"not_found", "not_file", "io_error", "IOFailure"}:
                return EXIT_IO
            if codes & {"iso_unsupported", "UnsupportedFormat", "xex_unsupported"}:
                return EXIT_UNSUPPORTED
            return EXIT_ERROR
        return EXIT_ERROR
    return EXIT_OK


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        print("interrupted", file=sys.stderr)
        sys.exit(130)
