#!/usr/bin/env python3
"""convert_texture.py - clean-room, stdlib-only texture validator/converter helper (W13).

Purpose
-------
User-run helper for texture-level asset work (Definitive Edition W13, rung 1):

  * validate legacy DDS files (BC1/DXT1, BC2/DXT3, BC3/DXT5, 32-bit A8R8G8B8 /
    X8R8G8B8/X8B8G8R8/A8B8G8R8) and report dimensions, mip layout, payload
    size and trailing bytes;
  * pack/unpack a project-original flat dictionary envelope, W13TDL01, which
    carries named DDS blobs (a "TXD-like" container for user-local tooling and
    synthetic tests - it is NOT a RAGE .xtd/.xtl file);
  * sanitize a DDS by writing the canonical header + expected payload only;
  * write outputs only outside this repository, and never overwrite an input.

What this tool does NOT do
--------------------------
  * No RAGE XTD/XTL/RSC5 parsing, no AES/LZX, no CTX1 decode, no Xbox 360
    swizzle/de-swizzle, no DXT re-encoding. Those remain deferred until a real
    user-owned copy and a one-prop spike prove the path (see
    docs/reports/world-W13-texture-tool.md).
  * No network, no writes inside the repo, no writes to input files, no
    embedded game bytes. `--selftest` uses only synthetic bytes in a temp dir
    and deletes it before exit.

Clean-room provenance
---------------------
The DDS layout is standard public Microsoft DirectDraw Surface documentation
(magic, 124-byte header, 32-byte pixel format, caps). W13TDL01 is defined by
this project in docs/reports/world-W13-texture-tool.md. No LARecomp or CodeX
code, tables or comments were copied. Format facts used for scope only:
docs/reports/larecomp-scaffold-analysis.md section 8 (texture formats).

CLI
---
  python tools/asset/convert_texture.py --selftest
  python tools/asset/convert_texture.py inspect <file.dds|file.w13td> [--json]
  python tools/asset/convert_texture.py unpack <file.w13td> <out-dir> [--overwrite]
  python tools/asset/convert_texture.py pack <dds-dir> <out.w13td> [--overwrite]
  python tools/asset/convert_texture.py sanitize <in.dds> <out.dds> [--overwrite]

Exit codes
----------
  0  ok
  1  corrupt / invalid texture or container
  2  usage error (argparse)
  3  unsupported format (not DDS/W13TDL01, DX10, unknown pixel format)
  4  input not found / I/O error / would overwrite without --overwrite
  5  unsafe path (output inside repo or same as input)
"""

from __future__ import annotations

import argparse
import json
import os
import struct
import sys
import tempfile
from dataclasses import dataclass, field
from typing import List, Optional, Sequence, Tuple

# ---------------------------------------------------------------------------
# Bounds / constants
# ---------------------------------------------------------------------------
MAX_INPUT_BYTES = 128 * 1024 * 1024       # hard cap for any file read
MAX_DDS_FILE_BYTES = 64 * 1024 * 1024     # hard cap for one DDS blob
MAX_TOTAL_BLOB_BYTES = 128 * 1024 * 1024  # hard cap for all blobs in a dict
MAX_TEXTURES = 256                        # entries per W13TDL01 container
MAX_NAME_LEN = 64                         # ASCII name bytes / sanitized stem
MAX_DIM = 4096                            # width / height cap (W13 bound)
MAX_MIPS = 16                             # mip count cap
DDS_HEADER_BYTES = 128
W13TD_MAGIC = b"W13TDL01"
W13TD_HEADER_BYTES = 12                   # 8 magic + 4 count


EXIT_OK = 0
EXIT_ERROR = 1
EXIT_USAGE = 2
EXIT_UNSUPPORTED = 3
EXIT_IO = 4
EXIT_POLICY = 5

DDSD_CAPS = 0x1
DDSD_HEIGHT = 0x2
DDSD_WIDTH = 0x4
DDSD_PITCH = 0x8
DDSD_PIXELFORMAT = 0x1000
DDSD_MIPMAPCOUNT = 0x20000
DDSD_LINEARSIZE = 0x80000
DDSD_REQUIRED = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT

DDPF_ALPHAPIXELS = 0x1
DDPF_ALPHA = 0x2
DDPF_FOURCC = 0x4
DDPF_RGB = 0x40
DDPF_LUMINANCE = 0x00020000

DDSCAPS_TEXTURE = 0x1000
# Source-agnostic raw input adapter (project-defined, not a game format).
# Layout (little-endian): magic[8]="RAW1DDS0", u16 w, u16 h, u8 mips, u8 fmt,
# u16 reserved, u32 payload_len, payload bytes.
# fmt: 1=A8R8G8B8(BGRA32), 2=X8R8G8B8, 3=A8L8, 4=L8
RAW1_MAGIC = b"RAW1DDS0"
RAW1_HEADER_BYTES = 20
RAW1_FMT = {
    1: ("A8R8G8B8", 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000, DDPF_RGB | DDPF_ALPHAPIXELS),
    2: ("X8R8G8B8", 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0x00000000, DDPF_RGB),
    3: ("A8L8",     16, 0x000000FF, 0x00000000, 0x00000000, 0x0000FF00, DDPF_LUMINANCE | DDPF_ALPHAPIXELS),
    4: ("L8",        8, 0x000000FF, 0x00000000, 0x00000000, 0x00000000, DDPF_LUMINANCE),
}

# fourCC -> (format label, bytes per 4x4 block)
_BC_FORMATS = {
    b"DXT1": ("BC1", 8),
    b"DX1 ": ("BC1", 8),  # DX1 alias (seen in some tools)
    b"DXT3": ("BC2", 16),
    b"DXT5": ("BC3", 16),
}

# 32-bit RGB(A) mask patterns -> format label.
_RGBA_FORMATS = {
    (0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000): "A8R8G8B8",
    (0x00FF0000, 0x0000FF00, 0x000000FF, 0x00000000): "X8R8G8B8",
    (0x000000FF, 0x0000FF00, 0x00FF0000, 0xFF000000): "A8B8G8R8",
    (0x000000FF, 0x0000FF00, 0x00FF0000, 0x00000000): "X8B8G8R8",
}

# 16-bit luminance/alpha (A8L8: 8 lum bits in low byte, 8 alpha in high byte)
_LUMA_FORMATS = {
    (16, 0x000000FF, 0x00000000, 0x00000000, 0x0000FF00): "A8L8",
    (8,  0x000000FF, 0x00000000, 0x00000000, 0x00000000): "L8",
}

_WINDOWS_RESERVED = {
    "CON", "PRN", "AUX", "NUL",
    "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
    "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9",
}


class TextureError(Exception):
    """Base error with a process exit code."""

    exit_code = EXIT_ERROR

    def __init__(self, message: str, exit_code: Optional[int] = None) -> None:
        super().__init__(message)
        if exit_code is not None:
            self.exit_code = exit_code


class CorruptTexture(TextureError):
    exit_code = EXIT_ERROR


class UnsupportedTexture(TextureError):
    exit_code = EXIT_UNSUPPORTED


class IOFailure(TextureError):
    exit_code = EXIT_IO


class UnsafePath(TextureError):
    exit_code = EXIT_POLICY


# ---------------------------------------------------------------------------
# Data model
# ---------------------------------------------------------------------------
@dataclass
class DdsInfo:
    format: str
    fourcc: str
    width: int
    height: int
    mip_count: int
    depth: int
    expected_payload: int
    actual_payload: int
    trailing_bytes: int
    flags: int
    pixel_flags: int
    rgb_bit_count: int
    masks: Tuple[int, int, int, int]
    caps: int
    warnings: List[str] = field(default_factory=list)

    def to_dict(self) -> dict:
        return {
            "format": self.format,
            "fourcc": self.fourcc,
            "width": self.width,
            "height": self.height,
            "mip_count": self.mip_count,
            "depth": self.depth,
            "expected_payload": self.expected_payload,
            "actual_payload": self.actual_payload,
            "trailing_bytes": self.trailing_bytes,
            "flags": "0x%08X" % self.flags,
            "pixel_flags": "0x%08X" % self.pixel_flags,
            "rgb_bit_count": self.rgb_bit_count,
            "masks": ["0x%08X" % m for m in self.masks],
            "caps": "0x%08X" % self.caps,
            "warnings": list(self.warnings),
        }


@dataclass
class DictEntry:
    name: str
    data: bytes
    info: DdsInfo


@dataclass
class TextureDict:
    entries: List[DictEntry]
    total_bytes: int

    def to_dict(self) -> dict:
        return {
            "magic": W13TD_MAGIC.decode("ascii"),
            "texture_count": len(self.entries),
            "total_bytes": self.total_bytes,
            "textures": [
                {"name": e.name, "dds": e.info.to_dict()} for e in self.entries
            ],
        }


# ---------------------------------------------------------------------------
# Low-level helpers
# ---------------------------------------------------------------------------
def _fourcc_text(fourcc: bytes) -> str:
    return "".join(chr(b) if 0x20 <= b <= 0x7E else "." for b in fourcc)


def _safe_stem(raw: str) -> str:
    """Turn an arbitrary name into a safe single filename stem.

    Printable ASCII alphanumerics plus '.', '_' and '-' are kept; everything
    else becomes '_'. '..' runs are collapsed, leading/trailing dots, spaces,
    underscores and hyphens are stripped, Windows device names are prefixed.
    """
    chars: List[str] = []
    for ch in raw[:MAX_NAME_LEN * 2]:
        if ch.isascii() and (ch.isalnum() or ch in "._-"):
            chars.append(ch)
        else:
            chars.append("_")
    s = "".join(chars)
    while ".." in s:
        s = s.replace("..", "_")
    s = s.strip(" ._-")
    if not s:
        s = "texture"
    if s.upper() in _WINDOWS_RESERVED:
        s = "_" + s
    if len(s) > MAX_NAME_LEN:
        s = s[:MAX_NAME_LEN].rstrip(" ._-") or "texture"
    return s


def _strip_dds_suffix(name: str) -> str:
    base = os.path.basename(name)
    if base.lower().endswith(".dds"):
        base = base[:-4]
    return base


def _is_within(child: str, parent: str) -> bool:
    try:
        c = os.path.normcase(os.path.realpath(os.path.abspath(child)))
        p = os.path.normcase(os.path.realpath(os.path.abspath(parent)))
        return os.path.commonpath([c, p]) == p
    except (OSError, ValueError):
        return False


def _repo_root() -> Optional[str]:
    """Return this repository root when the script is running from the tree."""
    here = os.path.dirname(os.path.abspath(__file__))
    candidate = os.path.dirname(os.path.dirname(here))
    if os.path.exists(os.path.join(candidate, ".git")) and \
            os.path.isdir(os.path.join(candidate, "tools", "asset")):
        return candidate
    return None


def _guard_output_path(dest: str, input_paths: Sequence[str] = ()) -> None:
    """Refuse writes inside the repo and refusals to overwrite an input path."""
    dest_real = os.path.realpath(os.path.abspath(dest))
    for src in input_paths:
        if not src:
            continue
        if os.path.normcase(dest_real) == os.path.normcase(
                os.path.realpath(os.path.abspath(src))):
            raise UnsafePath("refusing to overwrite input path: %s" % dest)
    root = _repo_root()
    if root is not None and _is_within(dest_real, root):
        raise UnsafePath(
            "refusing to write inside the repository (%s); write to the user's "
            "game-dir pack folder instead" % dest)


def _read_file_limited(path: str, limit: int) -> bytes:
    try:
        st = os.stat(path)
    except OSError as exc:
        raise IOFailure("cannot stat %s: %s" % (path, exc)) from exc
    if not os.path.isfile(path):
        raise IOFailure("not a regular file: %s" % path)
    if st.st_size > limit:
        raise CorruptTexture(
            "input %s is %d bytes, exceeds cap %d" % (path, st.st_size, limit))
    try:
        with open(path, "rb") as fh:
            data = fh.read(limit + 1)
    except OSError as exc:
        raise IOFailure("cannot read %s: %s" % (path, exc)) from exc
    if len(data) > limit:
        raise CorruptTexture("input %s exceeds read cap %d" % (path, limit))
    return data


def _write_output(dest: str, data: bytes, overwrite: bool) -> None:
    """Write atomically via a temp file in the destination directory."""
    dest = os.path.abspath(dest)
    parent = os.path.dirname(dest)
    try:
        os.makedirs(parent, exist_ok=True)
    except OSError as exc:
        raise IOFailure("cannot create directory %s: %s" % (parent, exc)) from exc
    if not os.path.isdir(parent):
        raise IOFailure("output parent is not a directory: %s" % parent)
    if os.path.isdir(dest):
        raise IOFailure("output path is a directory: %s" % dest)
    if os.path.exists(dest) and not overwrite:
        raise IOFailure(
            "output exists (use --overwrite to replace): %s" % dest)
    tmp_path = None
    try:
        fd, tmp_path = tempfile.mkstemp(prefix=".w13tmp_", dir=parent)
        with os.fdopen(fd, "wb") as fh:
            fh.write(data)
        os.replace(tmp_path, dest)
        tmp_path = None
    except OSError as exc:
        raise IOFailure("cannot write %s: %s" % (dest, exc)) from exc
    finally:
        if tmp_path is not None:
            try:
                os.unlink(tmp_path)
            except OSError:
                pass


# ---------------------------------------------------------------------------
# DDS validation
# ---------------------------------------------------------------------------
def _payload_size(width: int, height: int, mip_count: int,
                  block_size: Optional[int], bytes_per_pixel: Optional[int]) -> int:
    total = 0
    w, h = width, height
    for _ in range(mip_count):
        if block_size is not None:
            total += max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * block_size
        else:
            assert bytes_per_pixel is not None
            total += w * h * bytes_per_pixel
        w = max(1, w // 2)
        h = max(1, h // 2)
    return total


def parse_dds(data: bytes, source: str = "<bytes>") -> DdsInfo:
    """Validate a legacy DDS blob and return its metadata."""
    if len(data) < DDS_HEADER_BYTES:
        raise CorruptTexture(
            "%s: truncated DDS header: %d bytes, need %d"
            % (source, len(data), DDS_HEADER_BYTES))
    if data[:4] != b"DDS ":
        raise UnsupportedTexture("%s: not a DDS file (bad magic)" % source)
    try:
        (size, flags, height, width, pitch_or_linear, depth, mip_header
         ) = struct.unpack_from("<7I", data, 4)
        (pf_size, pf_flags, fourcc, bit_count, rmask, gmask, bmask, amask
         ) = struct.unpack_from("<II4sIIIII", data, 76)
        (caps,) = struct.unpack_from("<I", data, 108)
    except struct.error as exc:
        raise CorruptTexture("%s: DDS header unpack failed: %s" % (source, exc)) from exc

    if size != 124:
        raise CorruptTexture(
            "%s: DDS header size is %d (expected 124)" % (source, size))
    if pf_size != 32:
        raise CorruptTexture(
            "%s: DDS pixel format size is %d (expected 32)" % (source, pf_size))
    if width == 0 or height == 0:
        raise CorruptTexture("%s: zero dimension %dx%d" % (source, width, height))
    if width > MAX_DIM or height > MAX_DIM:
        raise CorruptTexture(
            "%s: dimension %dx%d exceeds cap %d" % (source, width, height, MAX_DIM))
    if depth not in (0, 1):
        raise UnsupportedTexture(
            "%s: volume textures (depth=%d) are unsupported" % (source, depth))

    mip_count = mip_header if mip_header else 1
    if mip_count > MAX_MIPS:
        raise CorruptTexture(
            "%s: mip count %d exceeds cap %d" % (source, mip_count, MAX_MIPS))
    max_possible_mips = max(width, height).bit_length()
    if mip_count > max_possible_mips:
        raise CorruptTexture(
            "%s: mip count %d impossible for %dx%d (max %d)"
            % (source, mip_count, width, height, max_possible_mips))

    warnings: List[str] = []
    if (flags & DDSD_REQUIRED) != DDSD_REQUIRED:
        warnings.append("DDSD required flags missing (flags=0x%08X)" % flags)
    if mip_count > 1 and (flags & DDSD_MIPMAPCOUNT) == 0:
        warnings.append("multiple mips declared without DDSD_MIPMAPCOUNT")

    block_size: Optional[int] = None
    bytes_per_pixel: Optional[int] = None
    fmt = ""
    fourcc_text = _fourcc_text(fourcc)
    if fourcc in _BC_FORMATS:
        fmt, block_size = _BC_FORMATS[fourcc]
        if fourcc == b"DXT1":
            alpha_note = "1-bit alpha optional"
        else:
            alpha_note = "alpha present"
        fmt = "%s (%s, %s)" % (fmt, fourcc_text, alpha_note)
    elif (pf_flags & DDPF_RGB) and bit_count == 32:
        key = (rmask, gmask, bmask, amask)
        if key not in _RGBA_FORMATS:
            raise UnsupportedTexture(
                "%s: unsupported 32-bit RGB masks %s" % (source, key))
        fmt = _RGBA_FORMATS[key]
        bytes_per_pixel = 4
    elif (pf_flags & DDPF_LUMINANCE) and bit_count in (8, 16):
        lkey = (bit_count, rmask, gmask, bmask, amask)
        if lkey not in _LUMA_FORMATS:
            # permissive: accept A8L8-like 16-bit lum+alpha or L8 by mask shape
            if bit_count == 16 and (pf_flags & DDPF_ALPHAPIXELS):
                fmt = "A8L8"
            elif bit_count == 8:
                fmt = "L8"
            else:
                raise UnsupportedTexture(
                    "%s: unsupported luminance format (bit_count=%d masks=%s)"
                    % (source, bit_count, (rmask, gmask, bmask, amask)))
        else:
            fmt = _LUMA_FORMATS[lkey]
        bytes_per_pixel = 2 if bit_count == 16 else 1
    elif fourcc == b"DX10":
        raise UnsupportedTexture("%s: DX10 extended header is unsupported" % source)
    else:
        raise UnsupportedTexture(
            "%s: unsupported pixel format (fourCC=%r pf_flags=0x%08X bit_count=%d)"
            % (source, fourcc_text, pf_flags, bit_count))

    expected = _payload_size(width, height, mip_count, block_size, bytes_per_pixel)
    if expected > MAX_DDS_FILE_BYTES:
        raise CorruptTexture(
            "%s: declared payload %d bytes exceeds cap %d"
            % (source, expected, MAX_DDS_FILE_BYTES))
    actual = len(data) - DDS_HEADER_BYTES
    if actual < expected:
        raise CorruptTexture(
            "%s: truncated payload: need %d bytes, got %d"
            % (source, expected, actual))
    trailing = actual - expected
    if trailing:
        warnings.append("%d trailing byte(s) after expected payload" % trailing)

    return DdsInfo(
        format=fmt,
        fourcc=fourcc_text,
        width=width,
        height=height,
        mip_count=mip_count,
        depth=depth,
        expected_payload=expected,
        actual_payload=actual,
        trailing_bytes=trailing,
        flags=flags,
        pixel_flags=pf_flags,
        rgb_bit_count=bit_count,
        masks=(rmask, gmask, bmask, amask),
        caps=caps,
        warnings=warnings,
    )


# ---------------------------------------------------------------------------
# W13TDL01 flat dictionary container
# ---------------------------------------------------------------------------
def make_w13td(items: Sequence[Tuple[str, bytes]]) -> bytes:
    """Build a W13TDL01 container from (name, dds bytes) pairs."""
    if not items:
        raise CorruptTexture("cannot pack an empty texture dictionary")
    if len(items) > MAX_TEXTURES:
        raise CorruptTexture(
            "texture count %d exceeds cap %d" % (len(items), MAX_TEXTURES))
    out: List[bytes] = [W13TD_MAGIC, struct.pack("<I", len(items))]
    total_blob = 0
    seen = set()
    for raw_name, blob in items:
        if not isinstance(blob, (bytes, bytearray)):
            raise CorruptTexture("texture payload must be bytes: %s" % raw_name)
        name = _safe_stem(_strip_dds_suffix(raw_name))
        if name.lower() in seen:
            raise CorruptTexture("duplicate texture name in dictionary: %s" % name)
        seen.add(name.lower())
        parse_dds(blob, source=name)  # validate before packing
        name_bytes = name.encode("ascii")
        total_blob += len(blob)
        if total_blob > MAX_TOTAL_BLOB_BYTES:
            raise CorruptTexture(
                "total texture payload %d exceeds cap %d"
                % (total_blob, MAX_TOTAL_BLOB_BYTES))
        out.append(struct.pack("<H", len(name_bytes)))
        out.append(name_bytes)
        out.append(struct.pack("<I", len(blob)))
        out.append(bytes(blob))
    data = b"".join(out)
    if len(data) > MAX_INPUT_BYTES:
        raise CorruptTexture(
            "container size %d exceeds cap %d" % (len(data), MAX_INPUT_BYTES))
    return data


def parse_w13td(data: bytes) -> TextureDict:
    """Parse and fully validate a W13TDL01 container."""
    if len(data) < W13TD_HEADER_BYTES:
        raise CorruptTexture(
            "truncated W13TD header: %d bytes, need %d"
            % (len(data), W13TD_HEADER_BYTES))
    if data[:8] != W13TD_MAGIC:
        raise UnsupportedTexture("not a W13TDL01 container (bad magic)")
    (count,) = struct.unpack_from("<I", data, 8)
    if count == 0:
        raise CorruptTexture("W13TD container declares zero textures")
    if count > MAX_TEXTURES:
        raise CorruptTexture(
            "W13TD texture count %d exceeds cap %d" % (count, MAX_TEXTURES))

    off = W13TD_HEADER_BYTES
    entries: List[DictEntry] = []
    total_blob = 0
    for idx in range(count):
        if off + 2 > len(data):
            raise CorruptTexture("W13TD entry %d: truncated name length" % idx)
        (name_len,) = struct.unpack_from("<H", data, off)
        off += 2
        if name_len < 1 or name_len > MAX_NAME_LEN:
            raise CorruptTexture(
                "W13TD entry %d: name length %d out of range 1..%d"
                % (idx, name_len, MAX_NAME_LEN))
        if off + name_len + 4 > len(data):
            raise CorruptTexture("W13TD entry %d: truncated name/blob header" % idx)
        raw_name = data[off:off + name_len]
        off += name_len
        try:
            name = raw_name.decode("ascii")
        except UnicodeDecodeError as exc:
            raise CorruptTexture(
                "W13TD entry %d: non-ASCII name" % idx) from exc
        if any(ord(ch) < 0x20 or ord(ch) > 0x7E for ch in name):
            raise CorruptTexture(
                "W13TD entry %d: control character in name" % idx)
        (blob_len,) = struct.unpack_from("<I", data, off)
        off += 4
        if blob_len < DDS_HEADER_BYTES or blob_len > MAX_DDS_FILE_BYTES:
            raise CorruptTexture(
                "W13TD entry %d: blob length %d out of range %d..%d"
                % (idx, blob_len, DDS_HEADER_BYTES, MAX_DDS_FILE_BYTES))
        if off + blob_len > len(data):
            raise CorruptTexture("W13TD entry %d: truncated DDS blob" % idx)
        total_blob += blob_len
        if total_blob > MAX_TOTAL_BLOB_BYTES:
            raise CorruptTexture(
                "W13TD total payload %d exceeds cap %d"
                % (total_blob, MAX_TOTAL_BLOB_BYTES))
        blob = data[off:off + blob_len]
        off += blob_len
        try:
            info = parse_dds(blob, source="entry %d (%s)" % (idx, name))
        except TextureError as exc:
            raise CorruptTexture("W13TD entry %d: %s" % (idx, exc)) from exc
        entries.append(DictEntry(name=name, data=blob, info=info))

    if off != len(data):
        raise CorruptTexture(
            "W13TD container has %d trailing byte(s)" % (len(data) - off))
    return TextureDict(entries=entries, total_bytes=total_blob)


# ---------------------------------------------------------------------------
# Directory helpers
# ---------------------------------------------------------------------------
def _collect_dds_files(directory: str) -> Tuple[List[str], bool]:
    try:
        names = sorted(os.listdir(directory))
    except OSError as exc:
        raise IOFailure("cannot list directory %s: %s" % (directory, exc)) from exc
    found: List[str] = []
    truncated = False
    for name in names:
        if name.lower().endswith(".dds"):
            full = os.path.join(directory, name)
            if os.path.isfile(full):
                if len(found) >= MAX_TEXTURES:
                    truncated = True
                    break
                found.append(full)
    return found, truncated


def _unique_stem(stem: str, seen: set) -> str:
    candidate = stem
    n = 2
    while candidate.lower() in seen:
        candidate = "%s_%d" % (stem, n)
        n += 1
        if n > 10000:
            raise CorruptTexture("could not derive a unique output name for %s" % stem)
    seen.add(candidate.lower())
    return candidate


# ---------------------------------------------------------------------------
# Commands
# ---------------------------------------------------------------------------
def _dds_lines(info: DdsInfo, label: str = "dds") -> List[str]:
    return [
        "%s: %dx%d  format=%s  mips=%d  depth=%d"
        % (label, info.width, info.height, info.format, info.mip_count, info.depth),
        "  payload: expected=%d actual=%d trailing=%d"
        % (info.expected_payload, info.actual_payload, info.trailing_bytes),
        "  flags=0x%08X  pixel_flags=0x%08X  caps=0x%08X  bitcount=%d  masks=%s"
        % (info.flags, info.pixel_flags, info.caps, info.rgb_bit_count,
           "/".join("0x%08X" % m for m in info.masks)),
    ] + (["  warn: %s" % w for w in info.warnings])


def cmd_inspect(target: str, as_json: bool) -> int:
    if not os.path.exists(target):
        raise IOFailure("input not found: %s" % target)
    if os.path.isdir(target):
        files, truncated = _collect_dds_files(target)
        if not files:
            raise IOFailure("no .dds files found in directory %s" % target)
        entries = []
        errors = []
        for path in files:
            try:
                data = _read_file_limited(path, MAX_DDS_FILE_BYTES)
                entries.append({"path": path, "dds": parse_dds(data, source=path).to_dict()})
            except TextureError as exc:
                errors.append({"path": path, "error": str(exc)})
        if as_json:
            print(json.dumps({
                "tool": "convert_texture", "schema": 1, "kind": "directory",
                "entries": entries, "errors": errors, "truncated": truncated,
            }, indent=2, ensure_ascii=True))
        else:
            print("directory: %s  dds_files=%d  errors=%d  truncated=%d"
                  % (target, len(files), len(errors), int(truncated)))
            for item in entries:
                for line in _dds_lines_from_dict(item["dds"], item["path"]):
                    print(line)
            for err in errors:
                print("error: %s: %s" % (err["path"], err["error"]))
        return EXIT_OK if not errors else EXIT_ERROR

    data = _read_file_limited(target, MAX_INPUT_BYTES)
    if data[:4] == b"DDS ":
        info = parse_dds(data, source=target)
        if as_json:
            print(json.dumps({
                "tool": "convert_texture", "schema": 1, "kind": "dds",
                "path": target, "dds": info.to_dict(),
            }, indent=2, ensure_ascii=True))
        else:
            for line in _dds_lines(info, target):
                print(line)
        return EXIT_OK
    if data[:8] == W13TD_MAGIC:
        td = parse_w13td(data)
        if as_json:
            payload = {"tool": "convert_texture", "schema": 1, "kind": "w13td",
                       "path": target}
            payload.update(td.to_dict())
            print(json.dumps(payload, indent=2, ensure_ascii=True))
        else:
            print("w13td: %s  textures=%d  total_blob_bytes=%d"
                  % (target, len(td.entries), td.total_bytes))
            for idx, entry in enumerate(td.entries):
                for line in _dds_lines(entry.info, "  [%d] %s" % (idx, entry.name)):
                    print(line)
        return EXIT_OK
    raise UnsupportedTexture(
        "unrecognised texture container (expected DDS or W13TDL01): %s" % target)


def _dds_lines_from_dict(d: dict, label: str) -> List[str]:
    lines = [
        "%s: %dx%d  format=%s  mips=%d  depth=%d"
        % (label, d["width"], d["height"], d["format"], d["mip_count"], d["depth"]),
        "  payload: expected=%d actual=%d trailing=%d"
        % (d["expected_payload"], d["actual_payload"], d["trailing_bytes"]),
        "  flags=%s  pixel_flags=%s  caps=%s  bitcount=%d  masks=%s"
        % (d["flags"], d["pixel_flags"], d["caps"], d["rgb_bit_count"],
           "/".join(d["masks"])),
    ]
    lines.extend("  warn: %s" % w for w in d["warnings"])
    return lines


def cmd_pack(in_dir: str, out_file: str, overwrite: bool) -> int:
    if not os.path.isdir(in_dir):
        raise IOFailure("not a directory: %s" % in_dir)
    files, truncated = _collect_dds_files(in_dir)
    if truncated:
        raise CorruptTexture(
            "directory %s contains more than %d .dds files" % (in_dir, MAX_TEXTURES))
    if not files:
        raise IOFailure("no .dds files found in directory %s" % in_dir)
    items: List[Tuple[str, bytes]] = []
    for path in files:
        data = _read_file_limited(path, MAX_DDS_FILE_BYTES)
        parse_dds(data, source=path)
        items.append((_strip_dds_suffix(os.path.basename(path)), data))
    blob = make_w13td(items)
    _guard_output_path(out_file, files + [in_dir])
    _write_output(out_file, blob, overwrite)
    print("packed %d DDS textures into %s (%d bytes)"
          % (len(items), out_file, len(blob)))
    return EXIT_OK


def cmd_unpack(target: str, out_dir: str, overwrite: bool) -> int:
    data = _read_file_limited(target, MAX_INPUT_BYTES)
    td = parse_w13td(data)
    _guard_output_path(out_dir, [target])
    out_abs = os.path.abspath(out_dir)
    try:
        os.makedirs(out_abs, exist_ok=True)
    except OSError as exc:
        raise IOFailure("cannot create output directory %s: %s" % (out_dir, exc)) from exc
    if not os.path.isdir(out_abs):
        raise IOFailure("output path is not a directory: %s" % out_dir)

    plan: List[Tuple[str, bytes]] = []
    seen: set = set()
    for entry in td.entries:
        stem = _safe_stem(_strip_dds_suffix(entry.name))
        filename = _unique_stem(stem, seen) + ".dds"
        dest = os.path.join(out_abs, filename)
        if not _is_within(dest, out_abs):
            raise UnsafePath("output escapes target directory: %s" % dest)
        if os.path.isdir(dest):
            raise IOFailure("output path is a directory: %s" % dest)
        if os.path.exists(dest) and not overwrite:
            raise IOFailure("output exists (use --overwrite to replace): %s" % dest)
        plan.append((dest, entry.data))
    for dest, blob in plan:
        _write_output(dest, blob, overwrite)
        print("wrote %s (%d bytes)" % (dest, len(blob)))
    print("unpacked %d textures into %s" % (len(plan), out_abs))
    return EXIT_OK


def cmd_sanitize(in_path: str, out_path: str, overwrite: bool) -> int:
    data = _read_file_limited(in_path, MAX_DDS_FILE_BYTES)
    info = parse_dds(data, source=in_path)
    end = DDS_HEADER_BYTES + info.expected_payload
    clean = data[:end]
    _guard_output_path(out_path, [in_path])
    _write_output(out_path, clean, overwrite)
    print("sanitized %s -> %s (trimmed %d trailing byte(s), %d bytes)"
          % (in_path, out_path, info.trailing_bytes, len(clean)))
    return EXIT_OK


# ---------------------------------------------------------------------------
# Self-test (synthetic fixtures only)
# ---------------------------------------------------------------------------
def _make_dds(width: int, height: int, fourcc: Optional[bytes] = None,
              mips: int = 1, extra: bytes = b"") -> bytes:
    """Build a synthetic valid DDS blob for selftest only."""
    if fourcc is not None:
        block_size = _BC_FORMATS[fourcc][1]
        payload_len = _payload_size(width, height, mips, block_size, None)
        pf_flags = DDPF_FOURCC
        bit_count = 0
        rmask = gmask = bmask = amask = 0
        linearsize = max(1, (width + 3) // 4) * max(1, (height + 3) // 4) * block_size
        pitch = linearsize
        flags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT | DDSD_LINEARSIZE
        pf_fourcc = fourcc
    else:
        payload_len = _payload_size(width, height, mips, None, 4)
        pf_flags = DDPF_RGB | DDPF_ALPHAPIXELS
        bit_count = 32
        rmask, gmask, bmask, amask = 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000
        pitch = width * 4
        linearsize = 0
        flags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT | DDSD_PITCH
        pf_fourcc = b"\x00\x00\x00\x00"
    if mips > 1:
        flags |= DDSD_MIPMAPCOUNT
    caps = DDSCAPS_TEXTURE
    if mips > 1:
        caps |= 0x8 | 0x400000  # DDSCAPS_COMPLEX | DDSCAPS_MIPMAP
    header = b"DDS " + struct.pack("<7I", 124, flags, height, width,
                                   linearsize if fourcc is not None else pitch,
                                   0, mips)
    header += b"\x00" * 44
    header += struct.pack("<II4sIIIII", 32, pf_flags, pf_fourcc, bit_count,
                          rmask, gmask, bmask, amask)
    header += struct.pack("<IIIII", caps, 0, 0, 0, 0)
    if len(header) != DDS_HEADER_BYTES:
        raise AssertionError("synthetic header length %d" % len(header))
    payload = bytes((i * 7 + 3) & 0xFF for i in range(payload_len))
    return header + payload + extra



def _make_raw1(width: int, height: int, fmt_code: int = 1, mips: int = 1, payload=None) -> bytes:
    fmt_name, bit_count, rmask, gmask, bmask, amask, _pf = RAW1_FMT[fmt_code]
    bpp = bit_count // 8
    if payload is None:
        payload = b"\x11" * _payload_size(width, height, mips, None, bpp)
    header = struct.pack("<8sHHBBHI", RAW1_MAGIC, width, height, mips, fmt_code, 0, len(payload))
    return header + payload

def run_selftest() -> int:
    """Exercise validation, conversion, path-safety and error paths."""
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
        except TextureError as exc:
            raise AssertionError("%s: wrong error %s: %s"
                                 % (label, type(exc).__name__, exc))
        raise AssertionError("%s: expected %s, no error raised"
                             % (label, exc_type.__name__))

    # --- 1. DDS parsing ---------------------------------------------------
    dds_bc1 = _make_dds(8, 8, b"DXT1")
    i1 = parse_dds(dds_bc1)
    check(i1.width == 8 and i1.height == 8 and i1.expected_payload == 32
          and i1.actual_payload == 32 and i1.trailing_bytes == 0,
          "BC1 8x8 validate (32 payload bytes)")
    check("BC1" in i1.format and i1.mip_count == 1, "BC1 format/mip metadata")

    dds_bc3 = _make_dds(8, 8, b"DXT5", mips=4)
    i2 = parse_dds(dds_bc3)
    check(i2.format.startswith("BC3") and i2.mip_count == 4
          and i2.expected_payload == 112,
          "BC3 8x8 with 4 mips validate (112 payload bytes)")

    dds_rgba = _make_dds(4, 4, None, mips=2)
    i3 = parse_dds(dds_rgba)
    check(i3.format == "A8R8G8B8" and i3.expected_payload == 64 + 16,
          "A8R8G8B8 4x4 with 2 mips validate")

    dds_trail = dds_bc1 + b"TRAILING"
    i4 = parse_dds(dds_trail)
    check(i4.trailing_bytes == 8 and any("trailing" in w for w in i4.warnings),
          "trailing DDS bytes reported as warning")

    expect_error(UnsupportedTexture, lambda: parse_dds(b"not-a-dds" * 20),
                 "bad magic rejected")
    expect_error(CorruptTexture, lambda: parse_dds(dds_bc1[:40]),
                 "truncated DDS header rejected")
    expect_error(CorruptTexture, lambda: parse_dds(dds_bc1[:-1]),
                 "truncated DDS payload rejected")
    bad_dim = bytearray(dds_bc1)
    struct.pack_into("<I", bad_dim, 12, 0)  # height = 0
    expect_error(CorruptTexture, lambda: parse_dds(bytes(bad_dim)),
                 "zero dimension rejected")
    bad_big = bytearray(dds_bc1)
    struct.pack_into("<I", bad_big, 16, MAX_DIM + 1)  # width too large
    expect_error(CorruptTexture, lambda: parse_dds(bytes(bad_big)),
                 "oversize dimension rejected before allocation")
    bad_mips = bytearray(dds_bc1)
    struct.pack_into("<I", bad_mips, 28, MAX_MIPS + 1)
    expect_error(CorruptTexture, lambda: parse_dds(bytes(bad_mips)),
                 "oversize mip count rejected")
    dx10 = bytearray(dds_bc1)
    dx10[84:88] = b"DX10"
    expect_error(UnsupportedTexture, lambda: parse_dds(bytes(dx10)),
                 "DX10 extended header rejected as unsupported")
    unk = bytearray(dds_bc1)
    unk[84:88] = b"ABCD"
    expect_error(UnsupportedTexture, lambda: parse_dds(bytes(unk)),
                 "unknown fourCC rejected as unsupported")

    # --- 2. W13TDL01 container -------------------------------------------
    blob = make_w13td([("asphalt.dds", dds_bc1), ("sign", dds_bc3)])
    td = parse_w13td(blob)
    check(len(td.entries) == 2 and td.entries[0].name == "asphalt"
          and td.entries[1].name == "sign",
          "W13TD pack/parse round-trip (2 textures)")
    check(td.entries[0].data == dds_bc1 and td.entries[1].data == dds_bc3,
          "W13TD payloads preserved byte-for-byte")

    expect_error(UnsupportedTexture, lambda: parse_w13td(b"NOPE" + blob[4:]),
                 "W13TD bad magic rejected")
    expect_error(CorruptTexture,
                 lambda: parse_w13td(W13TD_MAGIC + struct.pack("<I", MAX_TEXTURES + 1)),
                 "W13TD oversize entry count rejected before allocation")
    expect_error(CorruptTexture,
                 lambda: parse_w13td(W13TD_MAGIC + struct.pack("<I", 0)),
                 "W13TD empty dictionary rejected")
    expect_error(CorruptTexture, lambda: parse_w13td(blob[:-5]),
                 "W13TD truncated blob rejected")
    expect_error(CorruptTexture, lambda: make_w13td([("a", dds_bc1), ("A", dds_bc3)]),
                 "W13TD duplicate names rejected")

    # hostile names are sanitized when written; raw container still parses.
    hostile_name = b"../../evil"
    hostile = (W13TD_MAGIC + struct.pack("<I", 1)
               + struct.pack("<H", len(hostile_name)) + hostile_name
               + struct.pack("<I", len(dds_bc1)) + dds_bc1)
    htd = parse_w13td(hostile)
    check(htd.entries[0].name == "../../evil",
          "hostile raw entry name tolerated in container")

    with tempfile.TemporaryDirectory(prefix="w13_selftest_") as tdpath:
        # --- 3. Pack / unpack / sanitize filesystem paths ---------------
        src_dir = os.path.join(tdpath, "src")
        os.makedirs(src_dir)
        with open(os.path.join(src_dir, "road.dds"), "wb") as fh:
            fh.write(dds_bc1)
        with open(os.path.join(src_dir, "mark.dds"), "wb") as fh:
            fh.write(dds_bc3)
        with open(os.path.join(src_dir, "notes.txt"), "wb") as fh:
            fh.write(b"not a texture")

        packed = os.path.join(tdpath, "pack.w13td")
        check(cmd_pack(src_dir, packed, False) == EXIT_OK,
              "pack directory of DDS files")
        check(os.path.isfile(packed), "pack output exists")
        with open(packed, "rb") as fh:
            packed_bytes = fh.read()
        td2 = parse_w13td(packed_bytes)
        check(len(td2.entries) == 2 and
              {e.name for e in td2.entries} == {"road", "mark"},
              "pack contains exactly the two DDS files")

        out_dir = os.path.join(tdpath, "out")
        check(cmd_unpack(packed, out_dir, False) == EXIT_OK,
              "unpack W13TD to DDS directory")
        with open(os.path.join(out_dir, "road.dds"), "rb") as fh:
            out_road = fh.read()
        with open(os.path.join(out_dir, "mark.dds"), "rb") as fh:
            out_mark = fh.read()
        check(out_road == dds_bc1 and out_mark == dds_bc3,
              "unpacked DDS bytes match sources")
        expect_error(IOFailure, lambda: cmd_unpack(packed, out_dir, False),
                     "unpack refuses overwrite without --overwrite")

        # hostile-name container unpacks to a contained filename.
        hostile_path = os.path.join(tdpath, "hostile.w13td")
        with open(hostile_path, "wb") as fh:
            fh.write(hostile)
        hout = os.path.join(tdpath, "hout")
        check(cmd_unpack(hostile_path, hout, False) == EXIT_OK,
              "hostile-name container unpacks")
        hfiles = os.listdir(hout)
        check(len(hfiles) == 1 and ".." not in hfiles[0] and
              os.path.dirname(os.path.realpath(os.path.join(hout, hfiles[0])))
              == os.path.realpath(hout),
              "hostile name sanitized and contained in output directory")

        # sanitize trims trailing bytes.
        trailing_path = os.path.join(tdpath, "trail.dds")
        with open(trailing_path, "wb") as fh:
            fh.write(dds_trail)
        clean_path = os.path.join(tdpath, "clean.dds")
        check(cmd_sanitize(trailing_path, clean_path, False) == EXIT_OK,
              "sanitize writes canonical DDS")
        with open(clean_path, "rb") as fh:
            clean = fh.read()
        check(clean == dds_bc1 and len(clean) == DDS_HEADER_BYTES + 32,
              "sanitize trimmed trailing bytes exactly")

        # path safety: no overwrite of input, no write into the repository.
        expect_error(UnsafePath,
                     lambda: _guard_output_path(trailing_path, [trailing_path]),
                     "refuses to overwrite input path")
        root = _repo_root()
        check(root is not None, "repository root detected for output guard")
        if root is not None:
            repo_out = os.path.join(root, "tools", "asset", "should_not_exist.dds")
            expect_error(UnsafePath, lambda: _guard_output_path(repo_out),
                         "refuses to write inside repository")
            check(not os.path.exists(repo_out), "guard left no file in repository")

        # path traversal in output target is refused by containment check.
        escape = os.path.join(tdpath, "escaped.dds")
        check(_is_within(escape, tdpath) is True, "containment accepts in-temp path")
        check(_is_within(os.path.join(tdpath, "..", "escaped.dds"), tdpath) is False,
              "containment rejects parent traversal")

        # inspect on directory of DDS (via files) and invalid file.
        check(cmd_inspect(os.path.join(src_dir, "road.dds"), True) == EXIT_OK,
              "inspect single DDS (JSON)")
        bad_path = os.path.join(tdpath, "bad.bin")
        with open(bad_path, "wb") as fh:
            fh.write(b"no")
        expect_error(UnsupportedTexture, lambda: cmd_inspect(bad_path, False),
                     "inspect rejects unknown container")
        expect_error(IOFailure, lambda: cmd_inspect(os.path.join(tdpath, "missing.dds"), False),
                     "inspect missing input fails cleanly")

        # inspect directory with an invalid DDS should report error and exit 1.
        mixed = os.path.join(tdpath, "mixed")
        os.makedirs(mixed)
        with open(os.path.join(mixed, "good.dds"), "wb") as fh:
            fh.write(dds_bc1)
        with open(os.path.join(mixed, "bad.dds"), "wb") as fh:
            fh.write(b"nope")
        check(cmd_inspect(mixed, False) == EXIT_ERROR,
              "inspect directory reports invalid member with exit 1")


        # RAW1 adapter + convert
        raw1 = _make_raw1(4, 4, fmt_code=1, mips=1)
        ri = parse_raw1(raw1, "raw1")
        check(ri.format == "A8R8G8B8" and ri.width == 4 and ri.height == 4, "RAW1 A8R8G8B8 parses")
        dds_from_raw, di2, note = convert_to_sa_compatible(raw1, "raw1")
        check(di2.format == "A8R8G8B8" and b"DDS " == dds_from_raw[:4], "RAW1 converts to canonical DDS")
        raw1_a8l8 = _make_raw1(4, 4, fmt_code=3, mips=1)
        ri2 = parse_raw1(raw1_a8l8, "raw1a8l8")
        check(ri2.format == "A8L8" and ri2.rgb_bit_count == 16, "RAW1 A8L8 parses")
        dds_a8l8, di3, _ = convert_to_sa_compatible(raw1_a8l8, "raw1a8l8")
        check(di3.format == "A8L8", "RAW1 A8L8 converts to DDS A8L8")
        # A8L8 DDS parse
        a8l8_payload = b"\x22" * _payload_size(4, 4, 1, None, 2)
        a8l8_dds = build_dds_uncompressed(4, 4, 1, a8l8_payload, "A8L8", 16, 0x000000FF, 0, 0, 0x0000FF00, DDPF_LUMINANCE | DDPF_ALPHAPIXELS)
        ai = parse_dds(a8l8_dds, "a8l8.dds")
        check(ai.format == "A8L8" and ai.expected_payload == 32, "A8L8 DDS parses")
        # DX1 alias
        dx1 = _make_dds(4, 4, b"DX1 ")
        dx1i = parse_dds(dx1, "dx1.dds")
        check(dx1i.format.startswith("BC1"), "DX1 alias parses as BC1")
        # 4096 cap
        too_big = _make_dds(4097, 4, b"DXT1")
        expect_error(CorruptTexture, lambda: parse_dds(too_big, "big"), "4097 width rejected (max 4096)")
        # convert path via CLI (writes outside repo)
        in_raw = os.path.join(tdpath, "in.raw1")
        out_dds_p = os.path.join(tdpath, "out.dds")
        with open(in_raw, "wb") as fh:
            fh.write(raw1)
        rc = cmd_convert(in_raw, out_dds_p, False)
        check(rc == EXIT_OK and os.path.exists(out_dds_p), "cmd_convert RAW1->DDS writes output")
        rc_probe = cmd_probe(out_dds_p)
        check(rc_probe == EXIT_OK, "cmd_probe DDS ok")
        rc_meta = cmd_meta(out_dds_p, True)
        check(rc_meta == EXIT_OK, "cmd_meta DDS json ok")
        # overwrite guard on convert
        expect_error(IOFailure, lambda: cmd_convert(in_raw, out_dds_p, False), "convert refuses overwrite without --overwrite")
        # path safety on convert
        inside = os.path.join(root, "bad_out.dds")
        expect_error(UnsafePath, lambda: cmd_convert(in_raw, inside, False), "convert refuses repo output")

    print("SELFTEST OK (%d checks passed)" % passed)
    return EXIT_OK



def parse_raw1(data: bytes, source: str = "<raw1>") -> DdsInfo:
    """Parse a RAW1DDS0 source-agnostic raw container (metadata + validation)."""
    if len(data) < RAW1_HEADER_BYTES:
        raise CorruptTexture("%s: truncated RAW1 header (%d bytes)" % (source, len(data)))
    if data[:8] != RAW1_MAGIC:
        raise UnsupportedTexture("%s: not a RAW1DDS0 container" % source)
    w, h, mips, fmt_code, _res, payload_len = struct.unpack_from("<HHBBHI", data, 8)
    if fmt_code not in RAW1_FMT:
        raise UnsupportedTexture("%s: unknown RAW1 fmt code %d" % (source, fmt_code))
    fmt_name, bit_count, rmask, gmask, bmask, amask, _pf = RAW1_FMT[fmt_code]
    if w == 0 or h == 0 or w > MAX_DIM or h > MAX_DIM:
        raise CorruptTexture("%s: invalid dimensions %dx%d (max %d)" % (source, w, h, MAX_DIM))
    if mips < 1 or mips > MAX_MIPS:
        raise CorruptTexture("%s: invalid mip count %d" % (source, mips))
    max_possible_mips = max(w, h).bit_length()
    if mips > max_possible_mips:
        raise CorruptTexture("%s: mip count %d impossible for %dx%d" % (source, mips, w, h))
    bpp = bit_count // 8
    expected = _payload_size(w, h, mips, None, bpp)
    if payload_len != expected:
        raise CorruptTexture("%s: payload_len %d != expected %d" % (source, payload_len, expected))
    if expected > MAX_DDS_FILE_BYTES:
        raise CorruptTexture("%s: payload %d exceeds cap %d" % (source, expected, MAX_DDS_FILE_BYTES))
    actual = len(data) - RAW1_HEADER_BYTES
    if actual < expected:
        raise CorruptTexture("%s: truncated RAW1 payload: need %d got %d" % (source, expected, actual))
    trailing = actual - expected
    warnings = []
    if trailing:
        warnings.append("%d trailing byte(s) after expected payload" % trailing)
    pf_flags = _pf
    caps = DDSCAPS_TEXTURE | (0x00400000 | 0x00000008 if mips > 1 else 0)
    return DdsInfo(
        format=fmt_name,
        fourcc="RAW1",
        width=w,
        height=h,
        mip_count=mips,
        depth=0,
        expected_payload=expected,
        actual_payload=actual,
        trailing_bytes=trailing,
        flags=DDSD_REQUIRED | DDSD_PITCH | (DDSD_MIPMAPCOUNT if mips > 1 else 0),
        pixel_flags=pf_flags,
        rgb_bit_count=bit_count,
        masks=(rmask, gmask, bmask, amask),
        caps=caps,
        warnings=warnings,
    )


def raw1_to_dds(data: bytes, source: str = "<raw1>") -> bytes:
    """Convert a RAW1DDS0 container to a canonical SA-compatible DDS."""
    info = parse_raw1(data, source)
    _, _, _, fmt_code, _, _ = struct.unpack_from("<HHBBHI", data, 8)
    fmt_name, bit_count, rmask, gmask, bmask, amask, pf_flags = RAW1_FMT[fmt_code]
    payload = data[RAW1_HEADER_BYTES:RAW1_HEADER_BYTES + info.expected_payload]
    return build_dds_uncompressed(info.width, info.height, info.mip_count, payload,
                                  fmt_name, bit_count, rmask, gmask, bmask, amask, pf_flags)


def build_dds_uncompressed(width: int, height: int, mips: int, payload: bytes,
                           fmt_name: str, bit_count: int, rmask: int, gmask: int,
                           bmask: int, amask: int, pf_flags: int) -> bytes:
    """Build a canonical DDS for an uncompressed pixel format."""
    bpp = bit_count // 8
    expected = _payload_size(width, height, mips, None, bpp)
    if len(payload) != expected:
        raise CorruptTexture("payload size %d != expected %d" % (len(payload), expected))
    pitch = width * bpp
    flags = DDSD_REQUIRED | DDSD_PITCH
    caps = DDSCAPS_TEXTURE
    if mips > 1:
        flags |= DDSD_MIPMAPCOUNT
        caps |= 0x00400000 | 0x00000008
    header = bytearray(DDS_HEADER_BYTES)
    struct.pack_into("<4s", header, 0, b"DDS ")
    struct.pack_into("<7I", header, 4, 124, flags, height, width, pitch, 0, mips)
    struct.pack_into("<II4sIIIII", header, 76, 32, pf_flags, b"\0\0\0\0", bit_count, rmask, gmask, bmask, amask)
    struct.pack_into("<4I", header, 108, caps, 0, 0, 0)
    return bytes(header) + payload


def convert_to_sa_compatible(data: bytes, source: str = "<input>"):
    """Convert/normalize input to SA-compatible DDS descriptor/layout.

    Supported outputs: pass-through DXT1/DXT5 (sanitized), BGRA32 (A8R8G8B8/X8R8G8B8),
    A8L8/L8 normalized. A8B8G8R8/X8B8G8R8 swizzled to BGRA. RAW1 accepted.
    Returns (dds_bytes, info, note).
    """
    if len(data) >= 8 and data[:8] == RAW1_MAGIC:
        info = parse_raw1(data, source)
        dds = raw1_to_dds(data, source)
        out_info = parse_dds(dds, source + "->dds")
        return dds, out_info, "raw1->dds(%s)" % out_info.format

    info = parse_dds(data, source)
    fmt_name_base = info.format.split(" ")[0]
    if fmt_name_base in ("BC1", "BC3"):
        out = data[:DDS_HEADER_BYTES + info.expected_payload]
        note = "pass-through %s (sanitized payload bounds)" % fmt_name_base
        return out, parse_dds(out, source + "->sanitized"), note
    if fmt_name_base == "BC2":
        out = data[:DDS_HEADER_BYTES + info.expected_payload]
        note = "pass-through BC2/DXT3 (sanitized; prefer DXT1/DXT5 for SA)"
        return out, parse_dds(out, source + "->sanitized"), note

    payload = data[DDS_HEADER_BYTES:DDS_HEADER_BYTES + info.expected_payload]
    if fmt_name_base in ("A8R8G8B8", "X8R8G8B8"):
        pf_flags = DDPF_RGB | (DDPF_ALPHAPIXELS if fmt_name_base == "A8R8G8B8" else 0)
        out = build_dds_uncompressed(info.width, info.height, info.mip_count, payload,
                                     fmt_name_base, 32, 0x00FF0000, 0x0000FF00, 0x000000FF,
                                     0xFF000000 if fmt_name_base == "A8R8G8B8" else 0x00000000,
                                     pf_flags)
        return out, parse_dds(out, source + "->dds"), "normalized %s" % fmt_name_base
    if fmt_name_base in ("A8B8G8R8", "X8B8G8R8"):
        out_px = bytearray(payload)
        for i in range(0, len(out_px), 4):
            r, g, b, a = out_px[i], out_px[i+1], out_px[i+2], out_px[i+3]
            out_px[i], out_px[i+1], out_px[i+2], out_px[i+3] = b, g, r, a
        target = "A8R8G8B8" if fmt_name_base == "A8B8G8R8" else "X8R8G8B8"
        pf_flags = DDPF_RGB | (DDPF_ALPHAPIXELS if target == "A8R8G8B8" else 0)
        out = build_dds_uncompressed(info.width, info.height, info.mip_count, bytes(out_px),
                                     target, 32, 0x00FF0000, 0x0000FF00, 0x000000FF,
                                     0xFF000000 if target == "A8R8G8B8" else 0x00000000,
                                     pf_flags)
        return out, parse_dds(out, source + "->dds"), "swizzled %s->%s" % (fmt_name_base, target)
    if fmt_name_base == "A8L8":
        out = build_dds_uncompressed(info.width, info.height, info.mip_count, payload,
                                     "A8L8", 16, 0x000000FF, 0, 0, 0x0000FF00,
                                     DDPF_LUMINANCE | DDPF_ALPHAPIXELS)
        return out, parse_dds(out, source + "->dds"), "normalized A8L8"
    if fmt_name_base == "L8":
        out = build_dds_uncompressed(info.width, info.height, info.mip_count, payload,
                                     "L8", 8, 0x000000FF, 0, 0, 0,
                                     DDPF_LUMINANCE)
        return out, parse_dds(out, source + "->dds"), "normalized L8"
    raise UnsupportedTexture("%s: no SA-compatible conversion rule for %s" % (source, info.format))


def cmd_probe(path: str) -> int:
    data = _read_file_limited(path, MAX_INPUT_BYTES)
    src = os.path.basename(path)
    if len(data) >= 8 and data[:8] == W13TD_MAGIC:
        td = parse_w13td(data, src)
        print("probe: kind=W13TDL01 textures=%d total=%d bytes" % (len(td.entries), td.total_bytes))
        return EXIT_OK
    if len(data) >= 8 and data[:8] == RAW1_MAGIC:
        info = parse_raw1(data, src)
        print("probe: kind=RAW1DDS0 format=%s size=%dx%d mips=%d payload=%d bytes=%d"
              % (info.format, info.width, info.height, info.mip_count, info.expected_payload, len(data)))
        return EXIT_OK
    info = parse_dds(data, src)
    print("probe: kind=DDS format=%s size=%dx%d mips=%d payload=%d trailing=%d bytes=%d"
          % (info.format, info.width, info.height, info.mip_count, info.expected_payload, info.trailing_bytes, len(data)))
    return EXIT_OK


def cmd_meta(path: str, as_json: bool) -> int:
    data = _read_file_limited(path, MAX_INPUT_BYTES)
    src = os.path.basename(path)
    if len(data) >= 8 and data[:8] == W13TD_MAGIC:
        td = parse_w13td(data, src)
        report = {
            "schema": "w13-texmeta-v1", "kind": "W13TDL01", "file": path,
            "total_bytes": td.total_bytes, "textures": len(td.entries),
            "entries": [{"name": e.name, "bytes": e.byte_len, "sha256": e.sha256,
                         "dds": {"format": e.dds.format, "width": e.dds.width, "height": e.dds.height,
                                 "mips": e.dds.mip_count, "expected_payload": e.dds.expected_payload,
                                 "trailing_bytes": e.dds.trailing_bytes, "warnings": e.dds.warnings}} for e in td.entries],
        }
        if as_json:
            print(json.dumps(report, indent=2, sort_keys=False))
        else:
            print("meta: W13TDL01 textures=%d bytes=%d" % (len(td.entries), td.total_bytes))
            for e in td.entries:
                print("  - %s %s %dx%d mips=%d bytes=%d" % (e.name, e.dds.format, e.dds.width, e.dds.height, e.dds.mip_count, e.byte_len))
        return EXIT_OK
    if len(data) >= 8 and data[:8] == RAW1_MAGIC:
        info = parse_raw1(data, src)
        kind = "RAW1DDS0"
    else:
        info = parse_dds(data, src)
        kind = "DDS"
    report = {
        "schema": "w13-texmeta-v1", "kind": kind, "file": path,
        "format": info.format, "width": info.width, "height": info.height, "mips": info.mip_count,
        "flags": "0x%08X" % info.flags, "pf_flags": "0x%08X" % info.pixel_flags, "bit_count": info.rgb_bit_count,
        "fourcc": info.fourcc,
        "masks": {"r": "0x%08X" % info.masks[0], "g": "0x%08X" % info.masks[1], "b": "0x%08X" % info.masks[2], "a": "0x%08X" % info.masks[3]},
        "expected_payload": info.expected_payload, "actual_payload": info.actual_payload,
        "trailing_bytes": info.trailing_bytes, "total_file_bytes": len(data), "warnings": info.warnings,
        "sa_compatible_target": ("DXT1/DXT5 pass-through" if info.format.split(" ")[0] in ("BC1","BC3") else "BGRA32/A8L8 normalized"),
    }
    if as_json:
        print(json.dumps(report, indent=2, sort_keys=False))
    else:
        print("meta: kind=%s format=%s size=%dx%d mips=%d bit=%d" % (kind, info.format, info.width, info.height, info.mip_count, info.rgb_bit_count))
        print("  payload: expected=%d actual=%d trailing=%d total=%d" % (info.expected_payload, info.actual_payload, info.trailing_bytes, len(data)))
        print("  masks: R=%s G=%s B=%s A=%s" % (report["masks"]["r"], report["masks"]["g"], report["masks"]["b"], report["masks"]["a"]))
        for w in info.warnings:
            print("  warning: %s" % w)
        print("  sa_compatible: %s" % report["sa_compatible_target"])
    return EXIT_OK


def cmd_convert(in_path: str, out_path: str, overwrite: bool) -> int:
    data = _read_file_limited(in_path, MAX_INPUT_BYTES)
    src = os.path.basename(in_path)
    out_dds, out_info, note = convert_to_sa_compatible(data, src)
    _guard_output_path(out_path, in_path)
    _write_output(out_path, out_dds, overwrite)
    print("converted: %s -> %s (%s, %dx%d mips=%d bytes=%d)" % (
        in_path, out_path, out_info.format, out_info.width, out_info.height, out_info.mip_count, len(out_dds)))
    print("  note: %s" % note)
    return EXIT_OK

# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------
def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="convert_texture.py",
        description="Clean-room DDS/W13TDL01/RAW1 texture validator and converter "
                    "(W13). Never parses RAGE XTD/RSC5; writes only outside the repo.")
    parser.add_argument("--selftest", action="store_true",
                        help="run synthetic in-memory/filesystem self-test and exit")
    parser.add_argument("--probe", metavar="FILE", help="probe a DDS/RAW1/W13TD file (format/dims/mips)")
    parser.add_argument("--meta", metavar="FILE", help="emit bounded metadata report for a DDS/RAW1/W13TD file")
    parser.add_argument("--json", action="store_true", help="JSON output for --meta/inspect")
    parser.add_argument("--convert", nargs=2, metavar=("IN", "OUT"),
                        help="convert/normalize input (DDS or RAW1) to SA-compatible DDS")
    parser.add_argument("--overwrite", action="store_true", help="allow replacing existing output file")
    sub = parser.add_subparsers(dest="cmd")

    p_inspect = sub.add_parser("inspect", help="validate a DDS or W13TDL01 file")
    p_inspect.add_argument("target", help=".dds or .w13td file (or DDS directory)")
    p_inspect.add_argument("--json", action="store_true", help="emit JSON")

    p_unpack = sub.add_parser("unpack", help="write named DDS files from a W13TD")
    p_unpack.add_argument("target", help="input .w13td file")
    p_unpack.add_argument("out_dir", help="user-local output directory")
    p_unpack.add_argument("--overwrite", action="store_true",
                          help="replace existing output files")

    p_pack = sub.add_parser("pack", help="pack a directory of DDS files into W13TD")
    p_pack.add_argument("in_dir", help="directory containing top-level .dds files")
    p_pack.add_argument("out_file", help="output .w13td file (user-local)")
    p_pack.add_argument("--overwrite", action="store_true",
                        help="replace an existing output file")

    p_sanitize = sub.add_parser("sanitize", help="trim trailing bytes from a DDS")
    p_sanitize.add_argument("in_file", help="input .dds file")
    p_sanitize.add_argument("out_file", help="output .dds file (user-local)")
    p_sanitize.add_argument("--overwrite", action="store_true",
                            help="replace an existing output file")
    return parser


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = _build_parser()
    args = parser.parse_args(argv)
    if args.selftest:
        return run_selftest()
    try:
        if args.probe:
            return cmd_probe(args.probe)
        if args.meta:
            return cmd_meta(args.meta, args.json)
        if args.convert:
            return cmd_convert(args.convert[0], args.convert[1], args.overwrite)
    except TextureError as exc:
        print("error: %s" % exc)
        return exc.exit_code
    if not args.cmd:
        parser.print_help()
        return EXIT_USAGE
    try:
        if args.cmd == "inspect":
            return cmd_inspect(args.target, args.json)
        if args.cmd == "unpack":
            return cmd_unpack(args.target, args.out_dir, args.overwrite)
        if args.cmd == "pack":
            return cmd_pack(args.in_dir, args.out_file, args.overwrite)
        if args.cmd == "sanitize":
            return cmd_sanitize(args.in_file, args.out_file, args.overwrite)
    except TextureError as exc:
        print("error: %s" % exc)
        return exc.exit_code
    parser.error("unknown command")
    return EXIT_USAGE


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        print("interrupted", file=sys.stderr)
        sys.exit(130)
