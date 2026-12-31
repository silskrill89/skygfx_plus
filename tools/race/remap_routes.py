#!/usr/bin/env python3
"""
remap_routes.py -- R27 remap: MCLA race_pack (Y-up) -> SA-compatible race_pack (Z-up).

Reads a BYO-local race_pack produced by tools/race/mcla_race_convert.py
(races/*.race, routes/*.route, manifest.json) and emits a remapped pack to a
separate output directory (default K:\\art\\mcla_extract\\race_pack_sa).
The input pack is never modified.

Clean-room, stdlib only, no network. Fail-closed on malformed input.

Coordinate convention
---------------------
MCLA source pack: Y-up, right-handed, origin arbitrary (MCLA world units).
GTA SA world: Z-up, right-handed, metres, +X east / +Y north / +Z up.

Default axis transform ("rh", handedness-preserving, +90 deg about X):
    (x, y, z)_mcla -> (x, -z, y)_sa
Other selectable axis modes:
    "simple": (x, y, z) -> (x, z, y)   (mirror; flips handedness)
    "raw":    (x, y, z) -> (x, y, z)   (identity; for tests/diagnostics)

Optional per-district placement (config JSON):
    after axis swap: p *= scale; p = yaw_rotate_z(p, rotate_deg); p += origin
    districts override global scale / rotate_deg / origin.
DEFAULT has NO placement (scale=1, rotate=0, origin=0, districts={}):
no MCLA district is claimed to sit at any SA world region. Output manifest
flags placed=false and the report lists the unresolved district table.

Validation mirrors src/race/race_data.cpp + src/race/race_internal.h (R01):
- caps: 64 routes, 64 races (scan cap 2x), 64 checkpoints/route, 16 entries
- ids: <48 chars, [A-Za-z0-9_.-], no "..", unique case-insensitive
- routes: version=1, n (optional) 1..64 and matching, rows 2..64, contiguous
  row index, kind 0..3, 0<radius<=500, at least one finish (kind=3)
- SA bounds for emitted files: x,y in [-10000,10000], z in [-2000,5000]
  (input pack is parsed with relaxed +-50000 MCLA bounds first)
- finite values only (NaN/Inf rejected)
- races: version=1, safe id, title, known mode, territory, safe route ref,
  1..16 entries in bounds, laps 0..99 (circuit>=1), reward_cash>=0
- R01 also requires a non-empty class_mask; the converter left it empty
  (class mapping is a separate lane). remap_routes.py preserves it and
  reports it as an R01-strict finding, never fabricating a mask.
"""
from __future__ import annotations

import argparse
import contextlib
import datetime as dt
import hashlib
import io
import json
import math
import os
import re
import shutil
import sys
import tempfile
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

# --- caps mirrored from src/race/race_internal.h (R01) ---
RACE_MAX_RACES = 64
RACE_MAX_ROUTES = 64
RACE_MAX_CHECKPOINTS = 64
RACE_MAX_GRID_SLOTS = 16
RACE_ID_LEN = 48
RACE_TITLE_LEN = 64
RACE_PATH_LEN = 128
RACE_TERRITORY_LEN = 32
RACE_NAME_LEN = 48
RACE_LINE_MAX = 512
RACE_ERR_MAX = 8
SCAN_CAP = RACE_MAX_ROUTES * 2  # R01 bounded scan: 2x store cap per dir
MAX_FILE_BYTES = 65534  # R01 rejects size >= 65535 (bufSize-1)
MAX_MANIFEST_BYTES = 16 * 1024 * 1024
MAX_CONFIG_BYTES = 64 * 1024
MAX_DISTRICTS = 64

# --- R01 coordinate bounds ---
BOUNDS_RELAXED = ((-50000.0, 50000.0), (-50000.0, 50000.0), (-50000.0, 50000.0))
BOUNDS_SA = ((-10000.0, 10000.0), (-10000.0, 10000.0), (-2000.0, 5000.0))

MODES = {"sprint", "circuit", "timetrial", "pointtopoint", "tournament", "pinkslip", "club"}
CLASS_MASK_CHARS = set("DCBASdcbas|, \t")

FLOAT_RE = re.compile(r"^[+-]?(?:(?:\d+(?:\.\d*)?)|(?:\.\d+))(?:[eE][+-]?\d+)?$")
INT_RE = re.compile(r"^[+-]?\d+$")
SAFE_ID_RE = re.compile(r"^[A-Za-z0-9_.\-]+$")
UNSAFE_FILENAME_CHARS = set('/\\:*?"<>|')

AXIS_MODES = {
    "rh": ("(x, y, z)_mcla -> (x, -z, y)_sa", lambda x, y, z: (x, -z, y)),
    "simple": ("(x, y, z)_mcla -> (x, z, y)_sa", lambda x, y, z: (x, z, y)),
    "raw": ("(x, y, z)_mcla -> (x, y, z)_sa", lambda x, y, z: (x, y, z)),
}

DEFAULT_PACK = r"K:\art\mcla_extract\race_pack"
DEFAULT_OUT = r"K:\art\mcla_extract\race_pack_sa"

DEFAULT_CONFIG = {
    "axis": "rh",
    "scale": 1.0,
    "rotate_deg": 0.0,
    "origin": [0.0, 0.0, 0.0],
    "districts": {},
    "heading_offset_deg": 0.0,
}


class PackError(Exception):
    pass


class ConfigError(Exception):
    pass


# --------------------------------------------------------------------------
# basic helpers
# --------------------------------------------------------------------------
def eprint(*a: object) -> None:
    print(*a, file=sys.stderr)


def add_err(errors: List[str], msg: str) -> None:
    if len(errors) < RACE_ERR_MAX and msg not in errors:
        errors.append(msg)


def fmt_num(v: float) -> str:
    if v == 0.0:
        v = 0.0
    s = f"{v:.9g}"
    if s == "-0":
        s = "0"
    return s


def parse_float(tok: str) -> float:
    t = tok.strip()
    if not FLOAT_RE.fullmatch(t):
        raise ValueError("bad_float")
    v = float(t)
    if not math.isfinite(v) or abs(v) > 1e12:
        raise ValueError("nonfinite_float")
    return v


def parse_int(tok: str) -> int:
    t = tok.strip()
    if not INT_RE.fullmatch(t):
        raise ValueError("bad_int")
    v = int(t)
    if abs(v) > 10**9:
        raise ValueError("int_out_of_range")
    return v


def is_safe_id(s: str) -> bool:
    if not s or len(s) >= RACE_ID_LEN:
        return False
    if not SAFE_ID_RE.fullmatch(s):
        return False
    if ".." in s:
        return False
    return True


def is_safe_rel_path(p: str) -> bool:
    if not p or len(p) >= RACE_PATH_LEN:
        return False
    if p[0] in "/\\":
        return False
    if len(p) >= 2 and p[1] == ":":
        return False
    for c in p:
        if ord(c) < 0x20 or c == ":":
            return False
    parts = p.replace("\\", "/").split("/")
    if ".." in parts or "." in parts:
        return False
    return True


def is_safe_filename(name: str) -> bool:
    if not name or len(name) >= RACE_PATH_LEN:
        return False
    if any(ord(c) < 0x20 for c in name):
        return False
    if any(c in UNSAFE_FILENAME_CHARS for c in name):
        return False
    if name in (".", "..") or ".." in name:
        return False
    return True


def validate_class_mask(s: str) -> bool:
    if not s:
        return False
    has = False
    for c in s:
        if c in CLASS_MASK_CHARS:
            if c in "DCBASdcbas":
                has = True
            continue
        return False
    return has


def strip_comment(line: str) -> str:
    # Mirror RaceData_StripComment: '#' or ';' at col 0 or preceded by ws.
    for i, ch in enumerate(line):
        if ch in "#;" and (i == 0 or line[i - 1] in " \t"):
            return line[:i]
    return line


def normcase(p: str) -> str:
    return os.path.normcase(os.path.abspath(os.path.realpath(p)))


def is_within(root: str, cand: str) -> bool:
    r = normcase(root)
    c = normcase(cand)
    try:
        return os.path.commonpath([r, c]) == r
    except ValueError:
        return False


def paths_disjoint(pack: str, out: str) -> bool:
    a, b = normcase(pack), normcase(out)
    return not (is_within(a, b) or is_within(b, a))


def safe_join(root: str, *parts: str) -> str:
    root_real = os.path.realpath(root)
    cand = os.path.realpath(os.path.join(root_real, *parts))
    if not is_within(root_real, cand):
        raise ValueError(f"path_traversal_blocked:{cand}")
    return cand


def read_text_bounded(path: str, max_bytes: int = MAX_FILE_BYTES) -> Tuple[Optional[str], Optional[str]]:
    try:
        st = os.stat(path)
    except OSError:
        return None, "stat_fail"
    if st.st_size > max_bytes:
        return None, f"file_too_large:{st.st_size}"
    try:
        with open(path, "rb") as f:
            data = f.read(max_bytes + 1)
    except OSError:
        return None, "read_fail"
    if len(data) > max_bytes:
        return None, "file_too_large"
    return data.decode("utf-8", errors="ignore"), None


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    try:
        with open(path, "rb") as f:
            while True:
                chunk = f.read(65536)
                if not chunk:
                    break
                h.update(chunk)
    except OSError:
        return ""
    return h.hexdigest()


# --------------------------------------------------------------------------
# transform config
# --------------------------------------------------------------------------
def _reject_constant(tok: str):
    raise ConfigError(f"nonfinite_config:{tok}")


def _num(val, name: str) -> float:
    if isinstance(val, bool) or not isinstance(val, (int, float)):
        raise ConfigError(f"config_not_number:{name}")
    v = float(val)
    if not math.isfinite(v) or abs(v) > 1e9:
        raise ConfigError(f"config_nonfinite:{name}")
    return v


def _vec3(val, name: str) -> List[float]:
    if not isinstance(val, list) or len(val) != 3:
        raise ConfigError(f"config_not_vec3:{name}")
    return [_num(v, name) for v in val]


def _validate_placement_dict(d: dict, name: str) -> dict:
    if not isinstance(d, dict):
        raise ConfigError(f"config_not_object:{name}")
    allowed = {"origin", "scale", "rotate_deg"}
    for k in d:
        if k not in allowed:
            raise ConfigError(f"config_unknown_key:{name}.{k}")
    out: dict = {}
    if "origin" in d:
        out["origin"] = _vec3(d["origin"], f"{name}.origin")
    if "scale" in d:
        s = _num(d["scale"], f"{name}.scale")
        if not (0.0 < s <= 1000.0):
            raise ConfigError(f"config_bad_scale:{name}.scale")
        out["scale"] = s
    if "rotate_deg" in d:
        out["rotate_deg"] = _num(d["rotate_deg"], f"{name}.rotate_deg")
    return out


def load_config(path: str) -> dict:
    cfg = json.loads(json.dumps(DEFAULT_CONFIG))  # deep copy
    if not path:
        return cfg
    text, err = read_text_bounded(path, MAX_CONFIG_BYTES)
    if err or text is None:
        raise ConfigError(f"config_read_fail:{err}")
    try:
        raw = json.loads(text, parse_constant=_reject_constant)
    except ConfigError:
        raise
    except Exception:
        raise ConfigError("config_bad_json")
    if not isinstance(raw, dict):
        raise ConfigError("config_not_object")
    allowed = {"axis", "scale", "rotate_deg", "origin", "districts", "heading_offset_deg"}
    for k in raw:
        if k not in allowed:
            raise ConfigError(f"config_unknown_key:{k}")
    if "axis" in raw:
        if raw["axis"] not in AXIS_MODES:
            raise ConfigError("config_bad_axis")
        cfg["axis"] = raw["axis"]
    if "scale" in raw:
        s = _num(raw["scale"], "scale")
        if not (0.0 < s <= 1000.0):
            raise ConfigError("config_bad_scale")
        cfg["scale"] = s
    if "rotate_deg" in raw:
        cfg["rotate_deg"] = _num(raw["rotate_deg"], "rotate_deg")
    if "origin" in raw:
        cfg["origin"] = _vec3(raw["origin"], "origin")
    if "heading_offset_deg" in raw:
        cfg["heading_offset_deg"] = _num(raw["heading_offset_deg"], "heading_offset_deg")
    if "districts" in raw:
        dist = raw["districts"]
        if not isinstance(dist, dict):
            raise ConfigError("config_districts_not_object")
        if len(dist) > MAX_DISTRICTS:
            raise ConfigError("config_too_many_districts")
        out_dist: Dict[str, dict] = {}
        for k, v in dist.items():
            if not isinstance(k, str) or not k.strip() or len(k) > RACE_TERRITORY_LEN - 1:
                raise ConfigError("config_bad_district_name")
            if not SAFE_ID_RE.fullmatch(k.strip()):
                raise ConfigError("config_bad_district_name")
            out_dist[k.strip().lower()] = _validate_placement_dict(v, f"districts.{k}")
        cfg["districts"] = out_dist
    return cfg


def district_placement(cfg: dict, district: str) -> dict:
    name = (district or "").strip().lower()
    base = {
        "scale": cfg["scale"],
        "rotate_deg": cfg["rotate_deg"],
        "origin": list(cfg["origin"]),
        "placed": False,
    }
    d = cfg.get("districts", {}).get(name)
    if d:
        if "scale" in d:
            base["scale"] = d["scale"]
        if "rotate_deg" in d:
            base["rotate_deg"] = d["rotate_deg"]
        if "origin" in d:
            base["origin"] = list(d["origin"])
        base["placed"] = True
    return base


def transform_point(p: Tuple[float, float, float], cfg: dict, district: str) -> Tuple[float, float, float]:
    x, y, z = p
    fn = AXIS_MODES[cfg["axis"]][1]
    sx, sy, sz = fn(x, y, z)
    pl = district_placement(cfg, district)
    sc = pl["scale"]
    sx *= sc
    sy *= sc
    sz *= sc
    rot = math.radians(pl["rotate_deg"])
    if rot != 0.0:
        c, s = math.cos(rot), math.sin(rot)
        sx, sy = sx * c - sy * s, sx * s + sy * c
    ox, oy, oz = pl["origin"]
    sx += ox
    sy += oy
    sz += oz
    return (sx, sy, sz)


def transform_heading(heading: float, cfg: dict, district: str) -> float:
    pl = district_placement(cfg, district)
    h = heading + cfg.get("heading_offset_deg", 0.0) + pl["rotate_deg"]
    h = h % 360.0
    if h < 0.0:
        h += 360.0
    return h


def transform_radius(r: float, cfg: dict, district: str) -> float:
    # Uniform scale preserves relative gate tolerance (documented).
    return r * district_placement(cfg, district)["scale"]


# --------------------------------------------------------------------------
# parsing (.route / .race) -- mirrors R01 grammar with configurable bounds
# --------------------------------------------------------------------------
@dataclass
class Row:
    idx: int
    x: float
    y: float
    z: float
    radius: float
    kind: int
    heading: Optional[float] = None


@dataclass
class RouteFile:
    filename: str
    rel: str
    path: str
    route_id: str
    rows: List[Row] = field(default_factory=list)
    comments: List[str] = field(default_factory=list)
    source_comment: str = ""
    errors: List[str] = field(default_factory=list)
    raw_text: str = ""
    has_heading: bool = False


def parse_row_tokens(toks: List[str], bounds) -> Row:
    n = len(toks)
    if n < 5 or n > 7:
        raise ValueError("bad_row_tokens")
    if n >= 6:
        idx = parse_int(toks[0])
        base = 1
    else:
        idx = -1
        base = 0
    if base + 5 > n:
        raise ValueError("bad_row_tokens")
    x = parse_float(toks[base + 0])
    y = parse_float(toks[base + 1])
    z = parse_float(toks[base + 2])
    r = parse_float(toks[base + 3])
    kind = parse_int(toks[base + 4])
    heading: Optional[float] = None
    if base + 6 <= n:
        heading = parse_float(toks[base + 5])
    if kind < 0 or kind > 3:
        raise ValueError("bad_kind")
    if not (0.0 < r <= 500.0):
        raise ValueError("bad_radius")
    if not (bounds[0][0] <= x <= bounds[0][1] and bounds[1][0] <= y <= bounds[1][1]
            and bounds[2][0] <= z <= bounds[2][1]):
        raise ValueError("coord_out_of_bounds")
    return Row(idx, x, y, z, r, kind, heading)


def parse_route_text(text: str, filename: str, rel: str, path: str, bounds) -> RouteFile:
    rf = RouteFile(filename=filename, rel=rel, path=path,
                   route_id=os.path.splitext(filename)[0])
    rf.raw_text = text
    saw_version = False
    n_declared: Optional[int] = None
    saw_n = False
    for raw in text.splitlines():
        raw = raw.rstrip("\r")
        if len(raw.encode("utf-8")) > RACE_LINE_MAX:
            add_err(rf.errors, "line_too_long")
        lstripped = raw.lstrip()
        if lstripped.startswith("#"):
            rf.comments.append(raw.strip())
            if lstripped.lower().startswith("# source="):
                rf.source_comment = lstripped[len("# source="):].strip()
            continue
        eff = strip_comment(raw).strip()
        if not eff:
            continue
        if "=" in eff:
            key, val = eff.split("=", 1)
            key = key.strip().lower()
            val = val.strip()
            if key == "version":
                try:
                    iv = parse_int(val)
                except ValueError:
                    add_err(rf.errors, "bad_version")
                    continue
                if iv != 1:
                    add_err(rf.errors, "bad_version")
                    continue
                saw_version = True
            elif key == "n":
                try:
                    iv = parse_int(val)
                except ValueError:
                    add_err(rf.errors, "bad_n")
                    continue
                if iv < 1 or iv > RACE_MAX_CHECKPOINTS:
                    add_err(rf.errors, "bad_n")
                    continue
                n_declared = iv
                saw_n = True
            continue
        toks = eff.split()
        try:
            row = parse_row_tokens(toks, bounds)
        except ValueError as e:
            add_err(rf.errors, str(e) or "bad_row")
            continue
        if row.heading is not None:
            rf.has_heading = True
        rf.rows.append(row)
    if not saw_version:
        add_err(rf.errors, "missing_version")
    if saw_n and n_declared != len(rf.rows):
        add_err(rf.errors, "n_mismatch")
    if len(rf.rows) < 2:
        add_err(rf.errors, "too_few_rows")
    if len(rf.rows) > RACE_MAX_CHECKPOINTS:
        add_err(rf.errors, "too_many_rows")
    for i, row in enumerate(rf.rows):
        if row.idx >= 0 and row.idx != i:
            add_err(rf.errors, "bad_row_index")
            break
    if not any(r.kind == 3 for r in rf.rows):
        add_err(rf.errors, "missing_finish")
    return rf


def parse_entry_val(val: str, bounds) -> Tuple[float, float, float, float]:
    toks = val.replace(",", " ").split()
    if len(toks) != 4:
        raise ValueError("bad_entry")
    x = parse_float(toks[0])
    y = parse_float(toks[1])
    z = parse_float(toks[2])
    r = parse_float(toks[3])
    if not (bounds[0][0] <= x <= bounds[0][1] and bounds[1][0] <= y <= bounds[1][1]
            and bounds[2][0] <= z <= bounds[2][1]):
        raise ValueError("entry_coord_out_of_bounds")
    if not (0.0 < r <= 500.0):
        raise ValueError("entry_radius_out_of_bounds")
    return (x, y, z, r)


@dataclass
class RaceFile:
    filename: str
    rel: str
    path: str
    file_id: str
    tokens: List[dict] = field(default_factory=list)
    fields: Dict[str, str] = field(default_factory=dict)
    entries: List[Tuple[float, float, float, float]] = field(default_factory=list)
    errors: List[str] = field(default_factory=list)
    strict_findings: List[str] = field(default_factory=list)
    raw_text: str = ""
    race_id: str = ""
    mode: str = ""
    laps: int = 0
    territory: str = ""
    route_ref: str = ""
    route_basename: str = ""


def parse_race_text(text: str, filename: str, rel: str, path: str, bounds) -> RaceFile:
    rf = RaceFile(filename=filename, rel=rel, path=path,
                  file_id=os.path.splitext(filename)[0])
    rf.raw_text = text
    rf.race_id = rf.file_id
    saw_version = False
    entry_raw_vals: List[str] = []
    fields: Dict[str, str] = {}
    for raw in text.splitlines():
        raw = raw.rstrip("\r")
        if len(raw.encode("utf-8")) > RACE_LINE_MAX:
            add_err(rf.errors, "line_too_long")
        lstripped = raw.lstrip()
        if lstripped.startswith("#") or lstripped.startswith(";"):
            rf.tokens.append({"kind": "comment", "raw": raw.rstrip()})
            continue
        eff = strip_comment(raw).strip()
        if not eff:
            rf.tokens.append({"kind": "blank", "raw": ""})
            continue
        if "=" in eff:
            key, val = eff.split("=", 1)
            key = key.strip()
            val = val.strip()
            kl = key.lower()
            rf.tokens.append({"kind": "kv", "raw": raw.rstrip(), "key": key, "val": val})
            if kl == "version":
                try:
                    iv = parse_int(val)
                except ValueError:
                    add_err(rf.errors, "bad_version")
                    continue
                if iv != 1:
                    add_err(rf.errors, "bad_version")
                    continue
                saw_version = True
            elif kl == "entry":
                entry_raw_vals.append(val)
            else:
                fields[kl] = val
            continue
        rf.tokens.append({"kind": "other", "raw": raw.rstrip()})

    rf.fields = fields
    if not saw_version:
        add_err(rf.errors, "missing_version")
    rid = fields.get("id", rf.file_id)
    rf.race_id = rid
    if not is_safe_id(rid):
        add_err(rf.errors, "bad_id")
    title = fields.get("title", "")
    if not title.strip():
        add_err(rf.errors, "missing_title")
    mode = fields.get("mode", "").strip().lower()
    rf.mode = mode
    if mode not in MODES:
        add_err(rf.errors, "bad_mode")
    territory = fields.get("territory", "").strip()
    rf.territory = territory
    if not territory:
        add_err(rf.errors, "missing_territory")
    elif len(territory) > RACE_TERRITORY_LEN - 1:
        add_err(rf.errors, "territory_too_long")
    class_mask = fields.get("class_mask", "")
    if not validate_class_mask(class_mask):
        rf.strict_findings.append("class_mask_empty" if not class_mask.strip() else "class_mask_invalid")
    route_ref = fields.get("route", "").strip()
    rf.route_ref = route_ref
    if not route_ref or not is_safe_rel_path(route_ref):
        add_err(rf.errors, "bad_route_ref")
    else:
        base = route_ref.replace("\\", "/").rstrip("/").split("/")[-1]
        if "." in base:
            base = base.rsplit(".", 1)[0]
        rf.route_basename = base
        if not base:
            add_err(rf.errors, "bad_route_ref")
    # laps
    laps = 0
    if "laps" in fields:
        try:
            laps = parse_int(fields["laps"])
        except ValueError:
            add_err(rf.errors, "bad_laps")
            laps = 0
        if laps < 0 or laps > 99:
            add_err(rf.errors, "bad_laps")
            laps = 0
    rf.laps = laps
    if mode == "circuit" and laps < 1:
        add_err(rf.errors, "circuit_needs_laps")
    # reward_cash
    if "reward_cash" in fields:
        try:
            rc = parse_int(fields["reward_cash"])
            if rc < 0:
                add_err(rf.errors, "bad_reward_cash")
        except ValueError:
            add_err(rf.errors, "bad_reward_cash")
    # entries
    for raw_val in entry_raw_vals:
        try:
            rf.entries.append(parse_entry_val(raw_val, bounds))
        except ValueError as e:
            add_err(rf.errors, str(e) or "bad_entry")
    if len(entry_raw_vals) < 1:
        add_err(rf.errors, "missing_entry")
    if len(entry_raw_vals) > RACE_MAX_GRID_SLOTS:
        add_err(rf.errors, "too_many_entries")
    return rf


# --------------------------------------------------------------------------
# pack loading / listing
# --------------------------------------------------------------------------
@dataclass
class PackData:
    real: str
    routes: Dict[str, RouteFile]
    races: List[RaceFile]
    route_file_count: int
    race_file_count: int
    load_notes: List[str]
    manifest: dict


def list_pack_dir(dir_path: str, ext: str, notes: List[str]) -> List[Tuple[str, str]]:
    out: List[Tuple[str, str]] = []
    if not os.path.isdir(dir_path):
        return out
    dir_real = os.path.realpath(dir_path)
    entries = []
    try:
        with os.scandir(dir_path) as it:
            for e in it:
                entries.append(e)
    except OSError:
        notes.append(f"scan_fail:{os.path.basename(dir_path)}")
        return out
    entries.sort(key=lambda e: e.name.lower())
    scanned = 0
    for e in entries:
        if not e.name.lower().endswith(ext):
            continue
        if scanned >= SCAN_CAP:
            notes.append(f"scan_cap_reached:{os.path.basename(dir_path)}:{SCAN_CAP}")
            break
        try:
            if not e.is_file(follow_symlinks=False):
                continue
        except OSError:
            continue
        scanned += 1
        if not is_safe_filename(e.name):
            notes.append(f"unsafe_filename:{e.name}")
            continue
        real_path = os.path.realpath(e.path)
        if not is_within(dir_real, real_path):
            notes.append(f"path_escape:{e.name}")
            continue
        out.append((e.name, real_path))
    return out


def read_manifest(pack_real: str, notes: List[str]) -> dict:
    mpath = os.path.join(pack_real, "manifest.json")
    info: dict = {"present": False, "status": "missing", "path": "", "sha256": "", "emitted_count": 0, "ids": []}
    if not os.path.isfile(mpath):
        return info
    info["present"] = True
    info["path"] = os.path.abspath(mpath)
    info["sha256"] = sha256_file(mpath)
    text, err = read_text_bounded(mpath, MAX_MANIFEST_BYTES)
    if err or text is None:
        info["status"] = f"error:{err}"
        notes.append(f"manifest_{err}")
        return info
    try:
        data = json.loads(text, parse_constant=_reject_constant)
    except Exception:
        info["status"] = "error:bad_json"
        notes.append("manifest_bad_json")
        return info
    if not isinstance(data, dict):
        info["status"] = "error:not_object"
        return info
    emitted = data.get("emitted")
    ids: List[str] = []
    if isinstance(emitted, list):
        for item in emitted:
            if isinstance(item, dict) and isinstance(item.get("id"), str):
                ids.append(item["id"])
    info["ids"] = ids
    info["emitted_count"] = len(ids)
    info["status"] = "ok"
    return info


def load_pack(pack_dir: str) -> PackData:
    if not pack_dir or not os.path.isdir(pack_dir):
        raise PackError(f"pack_not_found:{pack_dir}")
    pack_real = os.path.realpath(pack_dir)
    notes: List[str] = []
    routes_dir = os.path.join(pack_real, "routes")
    races_dir = os.path.join(pack_real, "races")
    route_files = list_pack_dir(routes_dir, ".route", notes)
    race_files = list_pack_dir(races_dir, ".race", notes)
    if not route_files and not race_files:
        raise PackError("pack_has_no_race_files")
    routes: Dict[str, RouteFile] = {}
    route_count = 0
    for name, path in route_files:
        text, err = read_text_bounded(path)
        if err or text is None:
            rf = RouteFile(filename=name, rel=f"routes/{name}", path=path,
                           route_id=os.path.splitext(name)[0])
            add_err(rf.errors, err or "read_fail")
            routes[f"__bad__{name.lower()}"] = rf
            route_count += 1
            continue
        rf = parse_route_text(text, name, f"routes/{name}", path, BOUNDS_RELAXED)
        if not is_safe_id(rf.route_id):
            add_err(rf.errors, "bad_route_id")
        routes[name.lower()] = rf
        route_count += 1
    races: List[RaceFile] = []
    for name, path in race_files:
        text, err = read_text_bounded(path)
        if err or text is None:
            rf = RaceFile(filename=name, rel=f"races/{name}", path=path,
                          file_id=os.path.splitext(name)[0])
            add_err(rf.errors, err or "read_fail")
            races.append(rf)
            continue
        rf = parse_race_text(text, name, f"races/{name}", path, BOUNDS_RELAXED)
        if not is_safe_id(rf.file_id):
            add_err(rf.errors, "bad_race_filename")
        races.append(rf)
    manifest = read_manifest(pack_real, notes)
    return PackData(
        real=pack_real,
        routes=routes,
        races=races,
        route_file_count=route_count,
        race_file_count=len(races),
        load_notes=notes,
        manifest=manifest,
    )


# --------------------------------------------------------------------------
# remap plan
# --------------------------------------------------------------------------
def _bounds_acc(b: dict, x: float, y: float, z: float) -> None:
    if not b:
        b["min"] = [x, y, z]
        b["max"] = [x, y, z]
        b["n"] = 1
        return
    mn, mx = b["min"], b["max"]
    if x < mn[0]:
        mn[0] = x
    if y < mn[1]:
        mn[1] = y
    if z < mn[2]:
        mn[2] = z
    if x > mx[0]:
        mx[0] = x
    if y > mx[1]:
        mx[1] = y
    if z > mx[2]:
        mx[2] = z
    b["n"] += 1


def _bounds_final(b: dict) -> Optional[dict]:
    if not b:
        return None
    return {
        "points": b["n"],
        "min": [round(v, 6) for v in b["min"]],
        "max": [round(v, 6) for v in b["max"]],
    }


def compose_route_text(rf: RouteFile, rows: List[Row], remap_comment: str) -> str:
    src = rf.source_comment or rf.rel
    lines = [
        "version=1",
        f"n={len(rows)}",
        f"# source={src}",
        f"# remap={remap_comment}",
    ]
    for idx, row in enumerate(rows):
        s = f"{idx} {fmt_num(row.x)} {fmt_num(row.y)} {fmt_num(row.z)} {fmt_num(row.radius)} {row.kind}"
        if row.heading is not None:
            s += f" {fmt_num(row.heading)}"
        lines.append(s)
    # preserve additional non-source comments from input (bounded)
    for c in rf.comments:
        if c.lower().startswith("# source="):
            continue
        if c.startswith("#"):
            lines.append(c[:RACE_LINE_MAX])
    return "\n".join(lines) + "\n"


def compose_race_text(rf: RaceFile, new_entries: List[Tuple[float, float, float, float]],
                      route_ref: str, remap_comment: str) -> str:
    lines: List[str] = []
    ent_idx = 0
    for tok in rf.tokens:
        kind = tok["kind"]
        if kind == "comment":
            lines.append(tok["raw"])
        elif kind == "blank":
            lines.append("")
        elif kind == "other":
            lines.append(tok["raw"])
        else:
            key_l = tok["key"].lower()
            if key_l == "entry":
                if ent_idx < len(new_entries):
                    e = new_entries[ent_idx]
                    ent_idx += 1
                    lines.append(f"entry={fmt_num(e[0])},{fmt_num(e[1])},{fmt_num(e[2])},{fmt_num(e[3])}")
                elif ent_idx < len(rf.entries):
                    ent_idx += 1  # entry failed to parse; drop line (file already invalid)
            elif key_l == "route":
                lines.append(f"route={route_ref}")
            else:
                lines.append(tok["raw"])
    lines.append(f"# remap={remap_comment}")
    return "\n".join(lines) + "\n"


@dataclass
class Plan:
    pack_real: str
    out_root: str
    cfg: dict
    transform_meta: dict
    emitted: List[dict]
    orphan_routes: List[dict]
    skipped: List[dict]
    notes: List[str]
    districts: Dict[str, dict]
    counts: Dict[str, int]
    manifest_info: dict
    input_errors: int
    r01_strict_failures: Dict[str, int]


def build_plan(pack: PackData, cfg: dict, out_root: str) -> Plan:
    notes: List[str] = list(pack.load_notes)
    skipped: List[dict] = []
    emitted: List[dict] = []
    orphan_routes: List[dict] = []
    strict_failures: Dict[str, int] = {}

    # 1) routes: dedupe by route id (case-insensitive), reject input-invalid
    valid_routes: Dict[str, RouteFile] = {}
    input_invalid_routes = 0
    for key, rf in pack.routes.items():
        if rf.errors:
            input_invalid_routes += 1
            skipped.append({"kind": "route", "stage": "input", "file": rf.filename,
                            "id": rf.route_id, "reason": rf.errors[0],
                            "errors": list(rf.errors)})
            continue
        rkey = rf.route_id.lower()
        if rkey in valid_routes:
            input_invalid_routes += 1
            skipped.append({"kind": "route", "stage": "input", "file": rf.filename,
                            "id": rf.route_id, "reason": "duplicate_route_id"})
            continue
        valid_routes[rkey] = rf

    # 2) races: valid input, dedupe, route exists, transform + tight validation
    valid_race_input = 0
    accepted_race_ids = set()
    accepted_route_ids: Dict[str, str] = {}  # route_id_lower -> district
    emitted_route_ids = set()
    districts: Dict[str, dict] = {}

    for rf in pack.races:
        if rf.errors:
            skipped.append({"kind": "race", "stage": "input", "file": rf.filename,
                            "id": rf.race_id, "reason": rf.errors[0],
                            "errors": list(rf.errors)})
            continue
        valid_race_input += 1
        rkey = rf.route_basename.lower()
        route = valid_routes.get(rkey)
        if route is None:
            skipped.append({"kind": "race", "stage": "input", "file": rf.filename,
                            "id": rf.race_id, "reason": "missing_or_invalid_route"})
            continue
        district = (rf.territory or "unknown").strip().lower()
        if len(district) > RACE_TERRITORY_LEN - 1:
            district = district[:RACE_TERRITORY_LEN - 1]

        # district bounds (input + remapped), for report table
        dstat = districts.setdefault(district, {
            "races": 0, "routes_remapped": 0,
            "mcla_bounds": {}, "sa_bounds_default": {},
            "placement_configured": False,
        })

        # transform route
        try:
            new_rows: List[Row] = []
            for row in route.rows:
                px, py, pz = transform_point((row.x, row.y, row.z), cfg, district)
                nr = transform_radius(row.radius, cfg, district)
                nh = transform_heading(row.heading, cfg, district) if row.heading is not None else None
                if not (math.isfinite(px) and math.isfinite(py) and math.isfinite(pz) and math.isfinite(nr)):
                    raise ValueError("nonfinite_transform")
                new_rows.append(Row(row.idx, px, py, pz, nr, row.kind, nh))
            new_entries: List[Tuple[float, float, float, float]] = []
            for (ex, ey, ez, er) in rf.entries:
                px, py, pz = transform_point((ex, ey, ez), cfg, district)
                nr = transform_radius(er, cfg, district)
                if not (math.isfinite(px) and math.isfinite(py) and math.isfinite(pz) and math.isfinite(nr)):
                    raise ValueError("nonfinite_transform")
                new_entries.append((px, py, pz, nr))
        except ValueError as e:
            skipped.append({"kind": "race", "stage": "remap", "file": rf.filename,
                            "id": rf.race_id, "reason": f"transform_error:{e}"})
            continue

        placement = district_placement(cfg, district)
        placed_str = "true" if placement["placed"] else "false"
        origin_str = ",".join(fmt_num(v) for v in placement["origin"])
        remap_comment = (
            f"tool=remap_routes.py; axis={cfg['axis']}; scale={fmt_num(placement['scale'])}; "
            f"rotate_deg={fmt_num(placement['rotate_deg'])}; origin={origin_str}; "
            f"district={district}; placed={placed_str}"
        )
        route_out_id = route.route_id
        route_ref = f"routes/{route_out_id}.route"
        route_text = compose_route_text(route, new_rows, remap_comment)
        race_text = compose_race_text(rf, new_entries, route_ref, remap_comment)
        if len(route_text.encode("utf-8")) > MAX_FILE_BYTES:
            skipped.append({"kind": "race", "stage": "remap", "file": rf.filename,
                            "id": rf.race_id, "reason": "tight_validation:file_too_large"})
            continue
        if len(race_text.encode("utf-8")) > MAX_FILE_BYTES:
            skipped.append({"kind": "race", "stage": "remap", "file": rf.filename,
                            "id": rf.race_id, "reason": "tight_validation:file_too_large"})
            continue

        # re-parse composed outputs with R01-tight SA bounds (self-check)
        out_route_name = f"{route_out_id}.route"
        out_race_name = f"{rf.race_id}.race"
        out_route = parse_route_text(route_text, out_route_name, route_ref, "", BOUNDS_SA)
        out_race = parse_race_text(race_text, out_race_name, f"races/{out_race_name}", "", BOUNDS_SA)
        tight_errors = list(out_route.errors) + list(out_race.errors)
        if tight_errors:
            reason = f"sa_validation:{tight_errors[0]}"
            skipped.append({"kind": "race", "stage": "remap", "file": rf.filename,
                            "id": rf.race_id, "district": district, "reason": reason,
                            "errors": tight_errors[:RACE_ERR_MAX]})
            continue

        # uniqueness among accepted (R01: case-insensitive duplicate id rejection)
        if rf.race_id.lower() in accepted_race_ids:
            skipped.append({"kind": "race", "stage": "remap", "file": rf.filename,
                            "id": rf.race_id, "reason": "duplicate_race_id"})
            continue
        if route_out_id.lower() in accepted_route_ids and accepted_route_ids[route_out_id.lower()] != district:
            skipped.append({"kind": "race", "stage": "remap", "file": rf.filename,
                            "id": rf.race_id, "reason": "route_shared_district_conflict"})
            continue
        accepted_race_ids.add(rf.race_id.lower())
        accepted_route_ids[route_out_id.lower()] = district
        emitted_route_ids.add(route_out_id.lower())

        # strict findings (R01 loader rejects empty/invalid class_mask)
        for finding in out_race.strict_findings:
            strict_failures[finding] = strict_failures.get(finding, 0) + 1

        # stats
        dstat["races"] += 1
        dstat["placement_configured"] = bool(cfg.get("districts", {}).get(district))
        for row in route.rows:
            _bounds_acc(dstat["mcla_bounds"], row.x, row.y, row.z)
        for row in new_rows:
            _bounds_acc(dstat["sa_bounds_default"], row.x, row.y, row.z)

        emitted.append({
            "id": rf.race_id,
            "route_id": route_out_id,
            "district": district,
            "source_file": rf.rel,
            "source_id": rf.fields.get("source_id", "") or _source_comment(rf, "source_id"),
            "mode": rf.mode,
            "laps": rf.laps,
            "checkpoint_count": len(new_rows),
            "entry_before": [[round(v, 6) for v in e[:3]] + [round(e[3], 6)] for e in rf.entries],
            "entry_after": [[round(v, 6) for v in e[:3]] + [round(e[3], 6)] for e in new_entries],
            "route_file": route_ref,
            "race_file": f"races/{out_race_name}",
            "sa_bounds_ok": True,
            "r01_strict_ok": not out_race.strict_findings,
            "r01_strict_findings": list(out_race.strict_findings),
            "placed": placement["placed"],
            "_race_text": race_text,
            "_route_text": route_text,
        })
        dstat["routes_remapped"] += 1

    # 3) orphan valid routes (no accepted race references them)
    for rkey, route in sorted(valid_routes.items()):
        if route.route_id.lower() in emitted_route_ids:
            continue
        district = ""
        try:
            new_rows = []
            for row in route.rows:
                px, py, pz = transform_point((row.x, row.y, row.z), cfg, district)
                nr = transform_radius(row.radius, cfg, district)
                nh = transform_heading(row.heading, cfg, district) if row.heading is not None else None
                if not (math.isfinite(px) and math.isfinite(py) and math.isfinite(pz) and math.isfinite(nr)):
                    raise ValueError("nonfinite_transform")
                new_rows.append(Row(row.idx, px, py, pz, nr, row.kind, nh))
        except ValueError as e:
            skipped.append({"kind": "route", "stage": "remap", "file": route.filename,
                            "id": route.route_id, "reason": f"transform_error:{e}"})
            continue
        placement = district_placement(cfg, district)
        origin_str = ",".join(fmt_num(v) for v in placement["origin"])
        remap_comment = (
            f"tool=remap_routes.py; axis={cfg['axis']}; scale={fmt_num(placement['scale'])}; "
            f"rotate_deg={fmt_num(placement['rotate_deg'])}; origin={origin_str}; "
            f"district=<orphan>; placed=false"
        )
        route_text = compose_route_text(route, new_rows, remap_comment)
        out_route = parse_route_text(route_text, f"{route.route_id}.route",
                                     f"routes/{route.route_id}.route", "", BOUNDS_SA)
        if out_route.errors or len(route_text.encode("utf-8")) > MAX_FILE_BYTES:
            reason = f"sa_validation:{out_route.errors[0]}" if out_route.errors else "sa_validation:file_too_large"
            skipped.append({"kind": "route", "stage": "remap", "file": route.filename,
                            "id": route.route_id, "reason": reason})
            continue
        orphan_routes.append({
            "route_id": route.route_id,
            "source_file": route.rel,
            "route_file": f"routes/{route.route_id}.route",
            "checkpoint_count": len(new_rows),
            "_route_text": route_text,
        })

    transform_meta = {
        "axis": cfg["axis"],
        "axis_formula": AXIS_MODES[cfg["axis"]][0],
        "scale": cfg["scale"],
        "rotate_deg": cfg["rotate_deg"],
        "origin": list(cfg["origin"]),
        "heading_offset_deg": cfg.get("heading_offset_deg", 0.0),
        "districts_configured": sorted(cfg.get("districts", {}).keys()),
        "placement": "configured" if cfg.get("districts") else "none (axis swap only; no district->SA placement)",
        "sa_bounds": {"x": [-10000.0, 10000.0], "y": [-10000.0, 10000.0], "z": [-2000.0, 5000.0]},
    }

    # finalize district stats
    for name, d in districts.items():
        d["mcla_bounds"] = _bounds_final(d["mcla_bounds"]) or {}
        d["sa_bounds_default"] = _bounds_final(d["sa_bounds_default"]) or {}

    input_valid_races = valid_race_input
    counts = {
        "route_files": pack.route_file_count,
        "race_files": pack.race_file_count,
        "routes_input_valid": len(valid_routes) - input_invalid_routes,
        "races_input_valid": input_valid_races,
        "routes_remapped": len(emitted_route_ids) + len(orphan_routes),
        "races_remapped": len(emitted),
        "orphan_routes_remapped": len(orphan_routes),
        "skipped": len(skipped),
        "skipped_input": sum(1 for s in skipped if s.get("stage") == "input"),
        "skipped_remap": sum(1 for s in skipped if s.get("stage") == "remap"),
    }
    # routes_input_valid should count unique valid routes (fix above expression)
    counts["routes_input_valid"] = len(valid_routes)
    return Plan(
        pack_real=pack.real,
        out_root=out_root,
        cfg=cfg,
        transform_meta=transform_meta,
        emitted=emitted,
        orphan_routes=orphan_routes,
        skipped=skipped,
        notes=notes,
        districts=districts,
        counts=counts,
        manifest_info=pack.manifest,
        input_errors=sum(1 for rf in pack.races if rf.errors) + sum(1 for rf in pack.routes.values() if rf.errors),
        r01_strict_failures=strict_failures,
    )


def _source_comment(rf: RaceFile, key: str) -> str:
    for tok in rf.tokens:
        if tok["kind"] == "comment":
            raw = tok["raw"].lstrip("#").strip()
            if raw.lower().startswith(key + "="):
                return raw.split("=", 1)[1].strip()
    return ""


# --------------------------------------------------------------------------
# output writing
# --------------------------------------------------------------------------
def blockers_lines(plan: Plan) -> List[str]:
    lines = [
        "MCLA -> SA race pack remap (R27) remaining blockers:",
        "1. District placement: no MCLA district -> SA world origin/scale/yaw table is defined; "
        "default output is axis-swapped only (placed=false). Routes are NOT road-accurate in SA until placements are supplied via --config.",
        "2. class_mask: converter left class_mask empty (R01 loader rejects empty/invalid mask). "
        "Class mapping (CarConfigName -> D/C/B/A/S) is a separate lane; remap does not fabricate it.",
        "3. Checkpoint radius/kind remain converter-derived defaults (radius=10, last finish, others ring).",
        "4. Runtime store caps: 64 races/routes, 64 checkpoints/route, 16 grid entries. Pack selection/cap needed before game load.",
        "5. Heading conversion (if route rows carry heading) is unverified against MCLA reference axis; current pack has no heading columns.",
        "6. MCLA world units are assumed metres (scale=1 default); confirm before any placement.",
    ]
    return lines


def build_manifest(plan: Plan, mode: str) -> dict:
    emitted = []
    for e in plan.emitted:
        item = {k: v for k, v in e.items() if not k.startswith("_")}
        emitted.append(item)
    orphans = [{k: v for k, v in o.items() if not k.startswith("_")} for o in plan.orphan_routes]
    m = {
        "tool": "tools/race/remap_routes.py",
        "generated_utc": dt.datetime.now(dt.timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z"),
        "mode": mode,
        "source_pack": plan.pack_real,
        "out_root": plan.out_root,
        "transform": plan.transform_meta,
        "coordinate_convention": {
            "source": "MCLA Y-up, right-handed, MCLA world units (origin arbitrary)",
            "target": "GTA SA Z-up, right-handed, metres (+X east, +Y north, +Z up)",
            "default_axis": "rh: (x,y,z)_mcla -> (x,-z,y)_sa",
            "placement_safety": "No fabricated placement. scale/rotate_deg/origin default to identity; district overrides only from explicit --config.",
        },
        "counts": plan.counts,
        "validation": {
            "mirror": "src/race/race_data.cpp + src/race/race_internal.h (R01)",
            "sa_bounds": {"x": [-10000.0, 10000.0], "y": [-10000.0, 10000.0], "z": [-2000.0, 5000.0]},
            "caps": {"races": RACE_MAX_RACES, "routes": RACE_MAX_ROUTES,
                     "checkpoints_per_route": RACE_MAX_CHECKPOINTS, "grid_entries": RACE_MAX_GRID_SLOTS,
                     "scan_cap_per_dir": SCAN_CAP, "file_max_bytes": MAX_FILE_BYTES},
            "r01_strict_failures": plan.r01_strict_failures,
            "r01_strict_note": "R01 loader additionally requires non-empty class_mask (chars D/C/B/A/S with |, or space); empty mask is preserved and reported, not fabricated.",
            "input_invalid_files": plan.input_errors,
            "remapped_routes_pass_tight": plan.counts["routes_remapped"],
            "remapped_races_pass_tight": plan.counts["races_remapped"],
        },
        "districts": plan.districts,
        "source_manifest": {
            "present": plan.manifest_info.get("present", False),
            "status": plan.manifest_info.get("status", "missing"),
            "sha256": plan.manifest_info.get("sha256", ""),
            "emitted_count": plan.manifest_info.get("emitted_count", 0),
        },
        "notes": plan.notes,
        "emitted": emitted,
        "orphan_routes": orphans,
        "skipped": plan.skipped,
    }
    return m


def preflight_out(pack_real: str, out_root: str, plan: Plan, overwrite: bool) -> Optional[str]:
    if not out_root:
        return "empty_out_path"
    if not paths_disjoint(pack_real, out_root):
        return "out_overlaps_source_pack"
    out_real = os.path.realpath(out_root)
    if not overwrite:
        targets: List[str] = ["manifest.json", "blockers.txt"]
        for e in plan.emitted:
            targets.append(os.path.join("routes", f"{e['route_id']}.route"))
            targets.append(os.path.join("races", f"{e['id']}.race"))
        for o in plan.orphan_routes:
            targets.append(os.path.join("routes", f"{o['route_id']}.route"))
        existing = []
        for t in targets:
            try:
                p = safe_join(out_real, t)
            except ValueError:
                return "unsafe_target_path"
            if os.path.exists(p):
                existing.append(t)
        if existing:
            return f"out_targets_exist(use --overwrite):{existing[0]}"
    return None


def write_plan_outputs(plan: Plan, out_root: str, mode: str) -> dict:
    out_real = os.path.realpath(out_root)
    races_dir = safe_join(out_real, "races")
    routes_dir = safe_join(out_real, "routes")
    os.makedirs(races_dir, exist_ok=True)
    os.makedirs(routes_dir, exist_ok=True)
    written_routes = 0
    written_races = 0
    written_route_ids = set()
    for e in plan.emitted:
        if e["route_id"].lower() not in written_route_ids:
            rp = safe_join(routes_dir, f"{e['route_id']}.route")
            with open(rp, "w", encoding="utf-8", newline="\n") as f:
                f.write(e["_route_text"])
            written_route_ids.add(e["route_id"].lower())
            written_routes += 1
        ap = safe_join(races_dir, f"{e['id']}.race")
        with open(ap, "w", encoding="utf-8", newline="\n") as f:
            f.write(e["_race_text"])
        written_races += 1
    for o in plan.orphan_routes:
        rp = safe_join(routes_dir, f"{o['route_id']}.route")
        with open(rp, "w", encoding="utf-8", newline="\n") as f:
            f.write(o["_route_text"])
        written_routes += 1
    manifest = build_manifest(plan, mode)
    mp = safe_join(out_real, "manifest.json")
    with open(mp, "w", encoding="utf-8", newline="\n") as f:
        json.dump(manifest, f, indent=2, ensure_ascii=False, allow_nan=False)
        f.write("\n")
    bp = safe_join(out_real, "blockers.txt")
    with open(bp, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(blockers_lines(plan)) + "\n")
    return {"routes": written_routes, "races": written_races, "manifest": mp, "blockers": bp}


# --------------------------------------------------------------------------
# CLI commands
# --------------------------------------------------------------------------
def cmd_probe(pack_dir: str, cfg: dict, out_root: str) -> int:
    try:
        pack = load_pack(pack_dir)
    except PackError as e:
        eprint(f"[probe][error] {e}")
        return 2
    routes_valid = sum(1 for rf in pack.routes.values() if not rf.errors)
    routes_invalid = pack.route_file_count - routes_valid
    races_valid = sum(1 for rf in pack.races if not rf.errors)
    races_invalid = pack.race_file_count - races_valid
    class_mask_findings = 0
    districts: Dict[str, int] = {}
    for rf in pack.races:
        if rf.errors:
            continue
        if "class_mask_empty" in rf.strict_findings or "class_mask_invalid" in rf.strict_findings:
            class_mask_findings += 1
        d = (rf.territory or "unknown").strip().lower()
        districts[d] = districts.get(d, 0) + 1
    print(f"[probe] pack={pack.real}")
    print(f"  route_files={pack.route_file_count} race_files={pack.race_file_count}")
    print(f"  input_routes_valid={routes_valid} input_routes_invalid={routes_invalid}")
    print(f"  input_races_valid={races_valid} input_races_invalid={races_invalid}")
    mi = pack.manifest
    print(f"  manifest: present={mi.get('present')} status={mi.get('status')} emitted={mi.get('emitted_count')} sha256={mi.get('sha256','')[:16]}")
    if districts:
        print("  districts: " + ", ".join(f"{k}={v}" for k, v in sorted(districts.items())))
    print(f"  r01_strict_findings: class_mask={class_mask_findings}")
    print(f"  transform_preview: axis={cfg['axis']} ({AXIS_MODES[cfg['axis']][0]}) scale={cfg['scale']} rotate_deg={cfg['rotate_deg']} origin={cfg['origin']} districts_configured={len(cfg['districts'])}")
    print("  placement=" + ("configured" if cfg.get("districts") else "none (axis swap only; no fabricated placement)"))
    for n in pack.load_notes:
        print(f"  note: {n}")
    print("  (no files written)")
    return 0


def _print_plan_summary(tag: str, plan: Plan) -> None:
    c = plan.counts
    print(f"[{tag}] pack={plan.pack_real} out={os.path.realpath(plan.out_root)}")
    print(f"  routes: files={c['route_files']} input_valid={c['routes_input_valid']} remapped={c['routes_remapped']} (orphans={c['orphan_routes_remapped']})")
    print(f"  races:  files={c['race_files']} input_valid={c['races_input_valid']} remapped={c['races_remapped']}")
    print(f"  skipped: total={c['skipped']} input={c['skipped_input']} remap={c['skipped_remap']}")
    print(f"  transform: axis={plan.transform_meta['axis']} ({plan.transform_meta['axis_formula']}) "
          f"scale={plan.transform_meta['scale']} rotate_deg={plan.transform_meta['rotate_deg']} "
          f"origin={plan.transform_meta['origin']} districts={plan.transform_meta['districts_configured']}")
    print(f"  placement={plan.transform_meta['placement']}")
    print(f"  r01_tight_validation: routes_pass={c['routes_remapped']} races_pass={c['races_remapped']} strict_failures={plan.r01_strict_failures}")
    if plan.skipped:
        by_reason: Dict[str, int] = {}
        for s in plan.skipped:
            r = str(s.get("reason"))
            by_reason[r] = by_reason.get(r, 0) + 1
        for k, v in sorted(by_reason.items(), key=lambda kv: (-kv[1], kv[0])):
            print(f"    skip {k}={v}")
    for n in plan.notes:
        print(f"  note: {n}")


def cmd_dry_run(pack_dir: str, out_root: str, cfg: dict) -> int:
    try:
        pack = load_pack(pack_dir)
    except PackError as e:
        eprint(f"[dry-run][error] {e}")
        return 2
    plan = build_plan(pack, cfg, os.path.realpath(out_root))
    _print_plan_summary("dry-run", plan)
    err = preflight_out(pack.real, out_root, plan, overwrite=True)
    if err:
        print(f"  out_check=FAILED:{err}")
    else:
        print("  out_check=ok")
    print("  (no files written)")
    return 0 if not err else 3


def cmd_apply(pack_dir: str, out_root: str, cfg: dict, overwrite: bool) -> int:
    try:
        pack = load_pack(pack_dir)
    except PackError as e:
        eprint(f"[apply][error] {e}")
        return 2
    plan = build_plan(pack, cfg, os.path.realpath(out_root))
    _print_plan_summary("apply", plan)
    err = preflight_out(pack.real, out_root, plan, overwrite=overwrite)
    if err:
        eprint(f"[apply][refused] {err}")
        return 3
    if not plan.emitted and not plan.orphan_routes:
        eprint("[apply][refused] nothing valid to write")
        return 3
    res = write_plan_outputs(plan, out_root, "apply")
    print(f"  written: routes={res['routes']} races={res['races']}")
    print(f"  manifest={res['manifest']}")
    print(f"  blockers={res['blockers']}")
    return 0


# --------------------------------------------------------------------------
# selftest (synthetic fixture, temp dir only)
# --------------------------------------------------------------------------
def _write_file(path: str, text: str) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def _fixture_route(n: int, kind_last: int = 3, y_last: float = 7.0) -> str:
    lines = ["version=1", f"n={n}", "# source=game/Race/Hollywood/Circuit/fx"]
    for i in range(n):
        if i == n - 1:
            lines.append(f"{i} {50 + i:.1f} {y_last} {60 + i:.1f} 10 {kind_last}")
        else:
            lines.append(f"{i} {10 + 2 * i:.1f} {5 + i * 0.1:.1f} {20 + 3 * i:.1f} 10 0")
    return "\n".join(lines) + "\n"


def _fixture_race(rid: str, route_ref: str, entry: str = "10,5,20,8",
                  territory: str = "hollywood", mode: str = "circuit",
                  laps: int = 2, class_mask: str = "D|C") -> str:
    return "\n".join([
        "version=1",
        f"id={rid}",
        f"title={rid.replace('_', ' ').title()}",
        f"mode={mode}",
        f"territory={territory}",
        f"class_mask={class_mask}",
        f"laps={laps}",
        f"route={route_ref}",
        f"entry={entry}",
        "reward_cash=0",
        "reward_car=",
        "series=",
        "unlock=always",
        "# source_id=game/Race/Hollywood/Circuit/fx",
    ]) + "\n"


def _quiet(fn, *args, **kwargs):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
        return fn(*args, **kwargs)


def _tree_hashes(root: str) -> Dict[str, str]:
    out: Dict[str, str] = {}
    for base, _dirs, files in os.walk(root):
        for fn in sorted(files):
            p = os.path.join(base, fn)
            rel = os.path.relpath(p, root).replace("\\", "/")
            out[rel] = sha256_file(p)
    return out


def cmd_selftest() -> int:
    tmp = tempfile.mkdtemp(prefix="remap_selftest_")
    passed = 0
    failed = 0
    results: List[Tuple[str, bool, str]] = []

    def check(name: str, cond: bool, detail: str = "") -> None:
        nonlocal passed, failed
        if cond:
            passed += 1
            results.append((name, True, detail))
        else:
            failed += 1
            results.append((name, False, detail))

    try:
        # --- 1) transform math ---
        cfg = load_config("")
        p = transform_point((10.0, 5.0, 20.0), cfg, "hollywood")
        check("transform_rh_default", p == (10.0, -20.0, 5.0), f"got={p}")

        cfg_simple = load_config("")
        cfg_simple["axis"] = "simple"
        p = transform_point((10.0, 5.0, 20.0), cfg_simple, "")
        check("transform_simple", p == (10.0, 20.0, 5.0), f"got={p}")

        cfg_raw = load_config("")
        cfg_raw["axis"] = "raw"
        p = transform_point((10.0, 5.0, 20.0), cfg_raw, "")
        check("transform_raw", p == (10.0, 5.0, 20.0), f"got={p}")

        # district placement: scale 2, rotate 90 CCW, origin (100,200,300)
        cfg_d = {
            "axis": "rh", "scale": 1.0, "rotate_deg": 0.0, "origin": [0.0, 0.0, 0.0],
            "heading_offset_deg": 0.0,
            "districts": {"hollywood": {"origin": [100.0, 200.0, 300.0], "scale": 2.0, "rotate_deg": 90.0}},
        }
        p = transform_point((10.0, 5.0, 20.0), cfg_d, "hollywood")
        # rh -> (10,-20,5); *2 -> (20,-40,10); rot90 -> (40,20); +origin -> (140,220,310)
        check("transform_district", all(abs(a - b) < 1e-9 for a, b in zip(p, (140.0, 220.0, 310.0))), f"got={p}")
        p_other = transform_point((10.0, 5.0, 20.0), cfg_d, "beaches")
        check("transform_other_district_untouched", p_other == (10.0, -20.0, 5.0), f"got={p_other}")
        check("radius_scaled", abs(transform_radius(10.0, cfg_d, "hollywood") - 20.0) < 1e-9)
        check("heading_rotated", abs(transform_heading(10.0, cfg_d, "hollywood") - 100.0) < 1e-9)

        # config validation rejects bad values
        bad_cfgs = [
            '{"scale": 0}',
            '{"axis": "bogus"}',
            '{"origin": [1, 2]}',
            '{"unknown_key": 1}',
            '{"scale": NaN}',
            '{"districts": {"../x": {"origin": [0,0,0]}}}',
            '{"districts": {"hollywood": {"nope": 1}}}',
        ]
        for i, js in enumerate(bad_cfgs):
            pth = os.path.join(tmp, f"badcfg_{i}.json")
            _write_file(pth, js)
            try:
                load_config(pth)
                ok = False
            except ConfigError:
                ok = True
            check(f"config_reject_{i}", ok, js)

        # --- 2) build synthetic pack ---
        pack_dir = os.path.join(tmp, "pack")
        _write_file(os.path.join(pack_dir, "routes", "good_route.route"), _fixture_route(3))
        _write_file(os.path.join(pack_dir, "routes", "good2_route.route"), _fixture_route(4, kind_last=3, y_last=8.0))
        _write_file(os.path.join(pack_dir, "races", "good_race.race"),
                    _fixture_race("good_race", "routes/good_route.route", class_mask=""))
        _write_file(os.path.join(pack_dir, "races", "strict_race.race"),
                    _fixture_race("strict_race", "routes/good2_route.route", entry="10,5,20,8", class_mask="D|C"))
        # missing finish route
        _write_file(os.path.join(pack_dir, "routes", "nofinish_route.route"), "version=1\nn=2\n0 1 2 3 10 0\n1 4 5 6 10 0\n")
        _write_file(os.path.join(pack_dir, "races", "nofinish_race.race"),
                    _fixture_race("nofinish_race", "routes/nofinish_route.route"))
        # SA bounds violation after transform: mcla y=6000 -> sa z=6000 > 5000
        _write_file(os.path.join(pack_dir, "routes", "oob_route.route"),
                    "version=1\nn=2\n0 10 6000 20 10 0\n1 30 6000 40 10 3\n")
        _write_file(os.path.join(pack_dir, "races", "oob_race.race"),
                    _fixture_race("oob_race", "routes/oob_route.route"))
        # non-finite token
        _write_file(os.path.join(pack_dir, "routes", "nan_route.route"),
                    "version=1\nn=2\n0 nan 5 20 10 0\n1 30 6 40 10 3\n")
        _write_file(os.path.join(pack_dir, "races", "nan_race.race"),
                    _fixture_race("nan_race", "routes/nan_route.route"))
        # duplicate race id field
        _write_file(os.path.join(pack_dir, "races", "dup_a.race"),
                    _fixture_race("dup_id", "routes/good_route.route"))
        _write_file(os.path.join(pack_dir, "races", "dup_b.race"),
                    _fixture_race("dup_id", "routes/good_route.route"))
        # traversal route ref
        _write_file(os.path.join(pack_dir, "races", "badpath_race.race"),
                    _fixture_race("badpath_race", "../evil.route"))
        # too many rows (65)
        many = ["version=1", f"n=65"]
        for i in range(65):
            many.append(f"{i} {i:.1f} 5 20 10 {3 if i == 64 else 0}")
        _write_file(os.path.join(pack_dir, "routes", "many_route.route"), "\n".join(many) + "\n")
        _write_file(os.path.join(pack_dir, "races", "many_race.race"),
                    _fixture_race("many_race", "routes/many_route.route"))
        # manifest
        mf = {
            "tool": "tools/race/mcla_race_convert.py",
            "counts": {"emitted": 2},
            "emitted": [{"id": "good_race"}, {"id": "strict_race"}],
        }
        _write_file(os.path.join(pack_dir, "manifest.json"), json.dumps(mf, indent=2) + "\n")

        before_hashes = _tree_hashes(pack_dir)

        # --- 3) load_pack / probe ---
        pack = load_pack(pack_dir)
        check("load_route_count", pack.route_file_count == 6, str(pack.route_file_count))
        check("load_race_count", pack.race_file_count == 9, str(pack.race_file_count))
        bad_route_errors = {
            "nan_route": any("bad_float" in e for e in pack.routes["nan_route.route"].errors),
            "nofinish_route": "missing_finish" in pack.routes["nofinish_route.route"].errors,
            "many_route": "too_many_rows" in pack.routes["many_route.route"].errors,
        }
        check("parse_rejects_nan", bad_route_errors["nan_route"])
        check("parse_rejects_nofinish", bad_route_errors["nofinish_route"])
        check("parse_rejects_toomany", bad_route_errors["many_route"])
        good_route = pack.routes["good_route.route"]
        check("parse_good_route_ok", not good_route.errors and len(good_route.rows) == 3)

        rc = _quiet(cmd_probe, pack_dir, load_config(""), os.path.join(tmp, "probe_out"))
        check("probe_rc", rc == 0, f"rc={rc}")

        # --- 4) dry-run ---
        out_dir = os.path.join(tmp, "out")
        rc = _quiet(cmd_dry_run, pack_dir, out_dir, load_config(""))
        check("dry_run_rc", rc == 0, f"rc={rc}")
        check("dry_run_no_files", not os.path.exists(out_dir))
        check("pack_untouched_after_dry_run", _tree_hashes(pack_dir) == before_hashes)

        # --- 5) apply default ---
        rc = _quiet(cmd_apply, pack_dir, out_dir, load_config(""), overwrite=False)
        check("apply_rc", rc == 0, f"rc={rc}")
        check("pack_untouched_after_apply", _tree_hashes(pack_dir) == before_hashes)
        out_races = os.path.join(out_dir, "races")
        out_routes = os.path.join(out_dir, "routes")
        raced = sorted(os.listdir(out_races))
        routed = sorted(os.listdir(out_routes))
        check("apply_emitted_races", raced == ["dup_id.race", "good_race.race", "strict_race.race"], str(raced))
        check("apply_emitted_routes", routed == ["good2_route.route", "good_route.route"], str(routed))
        check("apply_skips_invalid", not os.path.exists(os.path.join(out_races, "nan_race.race")))
        check("apply_skips_oob", not os.path.exists(os.path.join(out_races, "oob_race.race")))
        check("apply_skips_dup", not os.path.exists(os.path.join(out_races, "dup_b.race")))
        check("apply_skips_badpath", not os.path.exists(os.path.join(out_races, "badpath_race.race")))
        man = json.loads(open(os.path.join(out_dir, "manifest.json"), encoding="utf-8").read())
        check("manifest_emitted_count", man["counts"]["races_remapped"] == 3, str(man["counts"]))
        check("manifest_strict_failure_class_mask", man["validation"]["r01_strict_failures"].get("class_mask_empty") == 1,
              str(man["validation"]["r01_strict_failures"]))
        check("manifest_placement_not_fabricated", man["transform"]["placement"].startswith("none"))
        # read transformed output back: tight parse with SA bounds
        gp_text = open(os.path.join(out_routes, "good_route.route"), encoding="utf-8").read()
        gp_out = parse_route_text(gp_text, "good_route.route", "routes/good_route.route", "", BOUNDS_SA)
        check("output_route_tight_ok", not gp_out.errors, str(gp_out.errors))
        # row0 before: (10,5,20) -> rh (10,-20,5); row1 (12,5.1,23) -> (12,-23,5.1)
        check("output_route_row0", abs(gp_out.rows[0].x - 10.0) < 1e-6 and abs(gp_out.rows[0].y + 20.0) < 1e-6 and abs(gp_out.rows[0].z - 5.0) < 1e-6,
              f"row0=({gp_out.rows[0].x},{gp_out.rows[0].y},{gp_out.rows[0].z})")
        gr_text = open(os.path.join(out_races, "good_race.race"), encoding="utf-8").read()
        gr_out = parse_race_text(gr_text, "good_race.race", "races/good_race.race", "", BOUNDS_SA)
        check("output_race_tight_ok", not gr_out.errors, str(gr_out.errors))
        check("output_entry_transformed",
              abs(gr_out.entries[0][0] - 10.0) < 1e-6 and abs(gr_out.entries[0][1] + 20.0) < 1e-6
              and abs(gr_out.entries[0][2] - 5.0) < 1e-6 and abs(gr_out.entries[0][3] - 8.0) < 1e-6,
              str(gr_out.entries[0]))

        # --- 6) overwrite behavior ---
        rc = _quiet(cmd_apply, pack_dir, out_dir, load_config(""), overwrite=False)
        check("apply_refuses_without_overwrite", rc == 3, f"rc={rc}")
        rc = _quiet(cmd_apply, pack_dir, out_dir, load_config(""), overwrite=True)
        check("apply_overwrite_rc", rc == 0, f"rc={rc}")

        # --- 7) path safety ---
        rc = _quiet(cmd_apply, pack_dir, pack_dir, load_config(""), overwrite=True)
        check("refuse_out_equals_pack", rc == 3, f"rc={rc}")
        rc = _quiet(cmd_apply, pack_dir, os.path.join(pack_dir, "sub"), load_config(""), overwrite=True)
        check("refuse_out_inside_pack", rc == 3, f"rc={rc}")
        rc = _quiet(cmd_apply, pack_dir, tmp, load_config(""), overwrite=True)
        check("refuse_pack_inside_out", rc == 3, f"rc={rc}")
        check("pack_untouched_after_refusals", _tree_hashes(pack_dir) == before_hashes)

        # --- 8) apply with district config ---
        cfg_path = os.path.join(tmp, "cfg_ok.json")
        _write_file(cfg_path, json.dumps({
            "axis": "rh",
            "districts": {"hollywood": {"origin": [100.0, 200.0, 300.0], "scale": 2.0, "rotate_deg": 90.0}},
        }))
        cfg_ok = load_config(cfg_path)
        out_dir2 = os.path.join(tmp, "out2")
        rc = _quiet(cmd_apply, pack_dir, out_dir2, cfg_ok, overwrite=False)
        check("apply_cfg_rc", rc == 0, f"rc={rc}")
        man2 = json.loads(open(os.path.join(out_dir2, "manifest.json"), encoding="utf-8").read())
        check("manifest_cfg_placed", man2["transform"]["placement"] == "configured")
        # scale=2 on route rows: row0 (10,-20,5)*2=(20,-40,10) rot90=(40,20,10) + (100,200,300) = (140,220,310)
        gp2 = open(os.path.join(out_dir2, "routes", "good_route.route"), encoding="utf-8").read()
        gp2o = parse_route_text(gp2, "good_route.route", "routes/good_route.route", "", BOUNDS_SA)
        check("cfg_route_placement_ok", not gp2o.errors, str(gp2o.errors))
        r0 = gp2o.rows[0]
        check("cfg_route_row0",
              abs(r0.x - 140.0) < 1e-6 and abs(r0.y - 220.0) < 1e-6 and abs(r0.z - 310.0) < 1e-6,
              f"got=({r0.x},{r0.y},{r0.z})")

        # --- 9) invalid pack path / no files ---
        rc = _quiet(cmd_probe, os.path.join(tmp, "missing_pack"), load_config(""), out_dir)
        check("probe_missing_pack_rc", rc == 2, f"rc={rc}")

    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    for name, ok, detail in results:
        if ok:
            print(f"[selftest] PASS {name}")
        else:
            print(f"[selftest] FAIL {name} {detail}")
    print(f"[selftest] {passed} passed, {failed} failed")
    return 0 if failed == 0 else 1


# --------------------------------------------------------------------------
# entrypoint
# --------------------------------------------------------------------------
def main(argv: Optional[List[str]] = None) -> int:
    ap = argparse.ArgumentParser(
        description="R27 remap: MCLA race_pack (Y-up) -> SA-compatible race_pack (Z-up). Clean-room, stdlib, no network.")
    sub = ap.add_subparsers(dest="cmd", required=True)

    for name in ("probe", "dry-run", "apply"):
        sp = sub.add_parser(name)
        sp.add_argument("--pack", default=DEFAULT_PACK, help="Input MCLA race_pack directory (read-only)")
        sp.add_argument("--out", default=DEFAULT_OUT, help="Output SA race_pack directory (apply/dry-run)")
        sp.add_argument("--config", default="", help="Optional transform JSON config")
        if name == "apply":
            sp.add_argument("--overwrite", action="store_true", help="Allow overwriting existing output targets")

    sub.add_parser("selftest")

    args = ap.parse_args(argv)
    try:
        if args.cmd == "selftest":
            return cmd_selftest()
        cfg = load_config(args.config)
        if args.cmd == "probe":
            return cmd_probe(args.pack, cfg, args.out)
        if args.cmd == "dry-run":
            return cmd_dry_run(args.pack, args.out, cfg)
        if args.cmd == "apply":
            return cmd_apply(args.pack, args.out, cfg, overwrite=args.overwrite)
    except ConfigError as e:
        eprint(f"[error] config: {e}")
        return 2
    return 2


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except BrokenPipeError:
        raise SystemExit(1)
