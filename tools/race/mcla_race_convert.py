#!/usr/bin/env python3
"""
mcla_race_convert.py — clean-room converter: MCLA extracted race text blob -> skygfx_plus .race/.route.

Reads local extracted text (BYO). Emits .race/.route into a BYO-local output dir only.
No network. No code/assets copied from rusty-mcla/GPL. Fail-closed on malformed input.

Grammar (discovered from local extracted samples, see docs/reports/mcla-race-route-conversion.md):
- File is a sequence of blocks: <race_id> line, then '{', then key/value lines, then '}'.
- race_id is a path-like token starting with "game/Race/".
- Key/Value pairs are whitespace-separated (spaces or tabs). Some keys repeat (TargetTime).
- GridPosition: 4 floats: x y z heading_deg
- CheckpointPosition: 3 floats: x y z  (no radius/kind in source)
- NumGridPositions / NumCheckpointPositions declare row counts.

Conversion policy (deterministic, documented defaults; not guessed from source):
- Only races with a provable checkpoint position block (NumCheckpointPositions == actual count) are emitted.
- Route kind: last checkpoint = finish(3), all others = ring(0). Source provides no kind -> DERIVED_DEFAULT_KIND.
- Route radius: 10.0. Source provides no radius -> DERIVED_DEFAULT_RADIUS.
- Heading: omitted (source has none per checkpoint position row).
- Mode map: SubType Circuit + laps>0 -> circuit; SubType Ordered + laps==0 -> sprint;
            SubType Blitz + laps==0 -> pointtopoint; others -> skipped with reason.
- Entry: StartBeaconPosition (x,y,z) + StartBeaconRadius (r) -> entry=x,y,z,r.

Caps mirror src/race/race_internal.h: 64 checkpoints/route, 16 grid slots, 64 races/routes store cap noted.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import re
import sys
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

# --- caps (mirror race_internal.h) ---
MAX_CHECKPOINTS = 64
MAX_GRID_SLOTS = 16
MAX_RACES_STORE = 64
MAX_ROUTES_STORE = 64
MAX_ID_LEN = 48
MAX_TITLE_LEN = 64
MAX_PATH_LEN = 128
MAX_TERRITORY_LEN = 32
MAX_NAME_LEN = 48
DEFAULT_RADIUS = 10.0
DERIVED_KIND_DEFAULT = "derived_default_ring_finish"
DERIVED_RADIUS_DEFAULT = "derived_default_10"

SAFE_ID_RE = re.compile(r"[^A-Za-z0-9_\-]+")
FLOAT_RE = re.compile(r'^[+-]?(\d+(\.\d*)?|\.\d+)([eE][+-]?\d+)?$')
INT_RE = re.compile(r'^[+-]?\d+$')


def eprint(*a: object) -> None:
    print(*a, file=sys.stderr)


def is_safe_rel_path(p: str) -> bool:
    if not p or len(p) > MAX_PATH_LEN:
        return False
    if p.startswith('/') or p.startswith('\\'):
        return False
    if len(p) >= 2 and p[1] == ':':
        return False
    if '..' in p.replace('\\', '/').split('/'):
        return False
    for c in p:
        o = ord(c)
        if o < 0x20 or c == ':':
            return False
    return True


def safe_join(root: str, *parts: str) -> str:
    root_abs = os.path.realpath(root)
    candidate = os.path.realpath(os.path.join(root_abs, *parts))
    if os.path.commonpath([root_abs, candidate]) != root_abs:
        raise ValueError(f"path_traversal_blocked:{candidate}")
    return candidate


def sanitize_id(raw: str) -> str:
    s = raw.strip().replace('\\', '/').strip('/')
    s = s.replace('/', '__')
    s = SAFE_ID_RE.sub('_', s).strip('_')
    if not s:
        s = "race_unknown"
    max_len = MAX_ID_LEN - 1  # C char[48] -> max 47 chars + NUL
    if len(s) > max_len:
        s = "r" + s[-(max_len - 1):]
    return s


def slug_title(race_id: str) -> str:
    base = race_id.strip().replace('\\', '/').rstrip('/').split('/')[-1]
    base = base.replace('_', ' ').strip()
    base = ' '.join(w.capitalize() for w in base.split()) if base else "Race"
    if len(base) > MAX_TITLE_LEN - 1:
        base = base[:MAX_TITLE_LEN - 1].rstrip()
    return base or "Race"


def parse_float(tok: str) -> float:
    tok = tok.strip()
    if not FLOAT_RE.fullmatch(tok):
        raise ValueError(f"bad_float:{tok}")
    v = float(tok)
    if not (v == v and abs(v) < 1e9):
        raise ValueError(f"bad_float_range:{tok}")
    return v


def parse_int(tok: str) -> int:
    tok = tok.strip()
    if not INT_RE.fullmatch(tok):
        raise ValueError(f"bad_int:{tok}")
    return int(tok)


@dataclass
class RaceRecord:
    race_id: str = ""
    fields: Dict[str, List[str]] = field(default_factory=dict)
    grid_positions: List[Tuple[float, float, float, float]] = field(default_factory=list)
    checkpoint_positions: List[Tuple[float, float, float]] = field(default_factory=list)
    line_no: int = 0

    def get(self, key: str, default: Optional[str] = None) -> Optional[str]:
        vals = self.fields.get(key)
        return vals[-1] if vals else default

    def get_int(self, key: str, default: Optional[int] = None) -> Optional[int]:
        v = self.get(key)
        if v is None:
            return default
        try:
            return parse_int(v)
        except Exception:
            return default

    def get_float(self, key: str, default: Optional[float] = None) -> Optional[float]:
        v = self.get(key)
        if v is None:
            return default
        try:
            return parse_float(v)
        except Exception:
            return default


def parse_race_blob_strict(lines: List[str]) -> List[RaceRecord]:
    races: List[RaceRecord] = []
    cur: Optional[RaceRecord] = None
    state = 'top'  # top, expect_brace, in_block
    for i, raw in enumerate(lines, start=1):
        line = raw.rstrip('\n').rstrip('\r')
        stripped = line.strip()
        if not stripped:
            continue
        if state == 'top':
            if stripped.startswith(';') or stripped.lower().startswith('city '):
                continue
            if stripped.startswith('game/'):
                cur = RaceRecord(race_id=stripped, line_no=i)
                state = 'expect_brace'
                continue
            continue
        if state == 'expect_brace':
            if stripped == '{':
                if cur is not None:
                    races.append(cur)
                state = 'in_block'
                continue
            eprint(f"[warn] expected '{{' after race id at line {i}: {stripped[:80]}")
            cur = None
            state = 'top'
            if stripped.startswith('game/'):
                cur = RaceRecord(race_id=stripped, line_no=i)
                state = 'expect_brace'
            continue
        # in_block
        if stripped == '}':
            cur = None
            state = 'top'
            continue
        if stripped.startswith(';'):
            continue
        if stripped.startswith('GridPosition'):
            if cur is None:
                continue
            parts = stripped.split()
            if len(parts) != 5:
                cur.fields.setdefault('__bad_grid__', []).append(str(i))
                continue
            try:
                cur.grid_positions.append((parse_float(parts[1]), parse_float(parts[2]), parse_float(parts[3]), parse_float(parts[4])))
            except Exception:
                cur.fields.setdefault('__bad_grid__', []).append(str(i))
            continue
        if stripped.startswith('CheckpointPosition'):
            if cur is None:
                continue
            parts = stripped.split()
            if len(parts) != 4:
                cur.fields.setdefault('__bad_cp__', []).append(str(i))
                continue
            try:
                cur.checkpoint_positions.append((parse_float(parts[1]), parse_float(parts[2]), parse_float(parts[3])))
            except Exception:
                cur.fields.setdefault('__bad_cp__', []).append(str(i))
            continue
        m = re.match(r'^(\S+)\s+(.*)$', stripped)
        if m:
            key, val = m.group(1), m.group(2).strip()
            if cur is not None:
                cur.fields.setdefault(key, []).append(val)
        else:
            if cur is not None:
                cur.fields.setdefault(stripped, []).append('')
    return races


def parse_race_blob(path: str, max_bytes: int = 16 * 1024 * 1024) -> List[RaceRecord]:
    st = os.stat(path)
    if st.st_size > max_bytes:
        raise ValueError(f"input_too_large:{st.st_size}>{max_bytes}")
    with open(path, 'r', errors='ignore', newline='') as f:
        lines = f.readlines()
    return parse_race_blob_strict(lines)


def parse_index_ids(path: str) -> List[str]:
    ids: List[str] = []
    with open(path, 'r', errors='ignore') as f:
        text = f.read()
    ids = re.findall(r'\bId\s+(game/Race/\S+)', text)
    # dedupe preserve order
    seen = set()
    out = []
    for x in ids:
        if x not in seen:
            seen.add(x)
            out.append(x)
    return out


def parse_grid_mapping(path: str) -> List[Dict[str, object]]:
    grids: List[Dict[str, object]] = []
    cur: Optional[Dict[str, object]] = None
    with open(path, 'r', errors='ignore') as f:
        for raw in f:
            s = raw.strip()
            m = re.match(r'^Grid\s+(\S+)\s+(\d+)', s)
            if m:
                cur = {"name": m.group(1), "index": int(m.group(2)), "cutscenes": []}
                grids.append(cur)
                continue
            m2 = re.match(r'^Cutscene\s+(\S+)', s)
            if m2 and cur is not None:
                cast_list = cur["cutscenes"]
                if isinstance(cast_list, list):
                    cast_list.append(m2.group(1))
    return grids


def validate_route_text(route_id: str, rows: List[Tuple[int, float, float, float, float, int]]) -> Tuple[bool, str]:
    if not route_id or len(route_id) >= MAX_ID_LEN:
        return False, "bad_route_id"
    if len(rows) < 2 or len(rows) > MAX_CHECKPOINTS:
        return False, "bad_checkpoint_count"
    has_finish = False
    for idx, x, y, z, radius, kind in rows:
        if idx < 0 or idx >= MAX_CHECKPOINTS:
            return False, "bad_row_index"
        # Generous bounds for MCLA source coords (Y-up, large world). R27 remap will enforce SA bounds.
        if not (-50000.0 <= x <= 50000.0 and -50000.0 <= y <= 50000.0 and -50000.0 <= z <= 50000.0):
            return False, "coord_out_of_range"
        if not (0.0 < radius <= 500.0):
            return False, "bad_radius"
        if kind < 0 or kind > 3:
            return False, "bad_kind"
        if kind == 3:
            has_finish = True
    if not has_finish:
        return False, "missing_finish"
    for expect, row in enumerate(rows):
        if row[0] != expect:
            return False, "non_contiguous_index"
    return True, "ok"


def validate_race_fields(d: Dict[str, str]) -> Tuple[bool, str]:
    rid = d.get("id", "")
    if not rid or len(rid) >= MAX_ID_LEN:
        return False, "bad_id"
    mode = d.get("mode", "")
    if mode not in {"sprint", "circuit", "timetrial", "pointtopoint", "tournament", "pinkslip", "club"}:
        return False, "bad_mode"
    laps = int(d.get("laps", "0"))
    if laps < 0 or laps > 99:
        return False, "bad_laps"
    if mode == "circuit" and laps < 1:
        return False, "circuit_needs_laps"
    route = d.get("route", "")
    if not route or not is_safe_rel_path(route):
        return False, "bad_route_ref"
    entry = d.get("entry", "")
    if not entry:
        return False, "missing_entry"
    parts = [p.strip() for p in entry.split(',')]
    if len(parts) != 4:
        return False, "bad_entry"
    try:
        ex, ey, ez, er = (parse_float(parts[0]), parse_float(parts[1]), parse_float(parts[2]), parse_float(parts[3]))
    except Exception:
        return False, "bad_entry_numeric"
    # Generous bounds for MCLA source coords; R27 remap will enforce SA bounds.
    if not (-50000.0 <= ex <= 50000.0 and -50000.0 <= ey <= 50000.0 and -50000.0 <= ez <= 50000.0):
        return False, "entry_coord_out_of_range"
    if not (0.0 < er <= 1000.0):
        return False, "entry_radius_out_of_range"
    return True, "ok"


def map_mode(rec: RaceRecord) -> Tuple[Optional[str], Optional[str], int]:
    race_type = rec.get("RaceType", "") or ""
    sub_type = rec.get("SubType", "") or ""
    laps = rec.get_int("NumLaps", 0) or 0
    if laps < 0:
        laps = 0
    if laps > 99:
        laps = 99
    if race_type == "CaptureTheFlag":
        return None, "mode_ctf_no_checkpoints", laps
    if race_type == "Delivery" or sub_type == "Delivery":
        return None, "mode_delivery_not_in_schema", laps
    if race_type == "Payback" or sub_type == "Payback":
        return None, "mode_payback_not_in_schema", laps
    if race_type == "Unordered" or sub_type == "Unordered":
        return None, "mode_unordered_not_in_schema", laps
    if sub_type == "Circuit":
        return "circuit", None, (laps if laps > 0 else 1)
    if race_type == "Ordered" and sub_type == "Ordered":
        return "sprint", None, 0
    if sub_type == "Blitz":
        return "pointtopoint", None, 0
    if race_type == "Ordered" and laps == 0:
        return "sprint", None, 0
    return None, f"mode_unmapped_{race_type}_{sub_type}", laps


def choose_entry(rec: RaceRecord) -> Optional[Tuple[float, float, float, float]]:
    sbp = rec.get("StartBeaconPosition")
    sbr = rec.get_float("StartBeaconRadius")
    if sbp and sbr is not None:
        parts = sbp.split()
        if len(parts) == 3:
            try:
                x, y, z = parse_float(parts[0]), parse_float(parts[1]), parse_float(parts[2])
                if sbr <= 0 or sbr > 1000:
                    sbr = 25.0
                return (x, y, z, sbr)
            except Exception:
                pass
    if rec.grid_positions:
        x, y, z, _h = rec.grid_positions[0]
        return (x, y, z, 20.0)
    if rec.checkpoint_positions:
        x, y, z = rec.checkpoint_positions[0]
        return (x, y, z, 20.0)
    return None


def make_race_id(raw_id: str, used: set) -> str:
    base = sanitize_id(raw_id)
    cand = base
    n = 2
    while cand.lower() in used:
        suffix = f"_{n}"
        cand = (base[: MAX_ID_LEN - len(suffix) - 1] + suffix) if len(base) + len(suffix) >= MAX_ID_LEN else (base + suffix)
        n += 1
    used.add(cand.lower())
    return cand

def emit_race_route(rec: RaceRecord, out_races: str, out_routes: str, used_ids: set) -> Tuple[Optional[Dict[str, object]], Optional[str]]:
    raw_id = rec.race_id
    mode, skip_reason, laps = map_mode(rec)
    if skip_reason:
        return None, skip_reason
    if mode is None:
        return None, "mode_unknown"

    n_declared = rec.get_int("NumCheckpointPositions")
    actual = len(rec.checkpoint_positions)
    if n_declared is None or actual == 0:
        return None, "no_checkpoint_positions"
    if n_declared != actual:
        return None, "checkpoint_count_mismatch"
    if actual > MAX_CHECKPOINTS:
        return None, "too_many_checkpoints"
    if rec.fields.get('__bad_cp__') or rec.fields.get('__bad_grid__'):
        return None, "bad_numeric"

    entry = choose_entry(rec)
    if entry is None:
        return None, "missing_required_field"

    rid = make_race_id(raw_id, used_ids)
    title = slug_title(raw_id)
    district = (rec.get("District", "") or "").strip()
    territory = district.lower().replace(' ', '_')[:MAX_TERRITORY_LEN - 1] if district else "unknown"

    rows: List[Tuple[int, float, float, float, float, int]] = []
    cps: List[Tuple[float, float, float]] = list(rec.checkpoint_positions)
    prepended_start = False
    # Blitz/point-to-point single-destination: prepend start beacon as ring(0) so route has >=2 points.
    if len(cps) == 1:
        sb = choose_entry(rec)
        if sb is None:
            return None, "too_few_checkpoints_no_start"
        cps = [(sb[0], sb[1], sb[2])] + cps
        prepended_start = True
    if len(cps) < 2:
        return None, "too_few_checkpoints"
    for idx, (x, y, z) in enumerate(cps):
        kind = 3 if idx == len(cps) - 1 else 0
        rows.append((idx, x, y, z, DEFAULT_RADIUS, kind))

    ok_route, route_reason = validate_route_text(rid, rows)
    if not ok_route:
        return None, f"validation_failed_route:{route_reason}"

    route_rel = f"routes/{rid}.route"
    if not is_safe_rel_path(route_rel):
        return None, "unsafe_id"

    race_fields = {
        "version": "1",
        "id": rid,
        "title": title,
        "mode": mode,
        "territory": territory,
        "class_mask": "",
        "laps": str(laps),
        "route": route_rel,
        "entry": f"{entry[0]:.6g},{entry[1]:.6g},{entry[2]:.6g},{entry[3]:.6g}",
        "reward_cash": "0",
        "reward_car": "",
        "series": "",
        "unlock": "always",
    }
    ok_race, race_reason = validate_race_fields(race_fields)
    if not ok_race:
        return None, f"validation_failed_race:{race_reason}"

    route_path = safe_join(out_routes, f"{rid}.route")
    race_path = safe_join(out_races, f"{rid}.race")

    route_lines = [
        "version=1",
        f"n={len(rows)}",
        f"# source={raw_id}",
        f"# checkpoint_kind_radius={DERIVED_KIND_DEFAULT}; {DERIVED_RADIUS_DEFAULT}; source_has_xyz_only=true",
    ]
    for idx, x, y, z, radius, kind in rows:
        route_lines.append(f"{idx} {x:.6g} {y:.6g} {z:.6g} {radius:.6g} {kind}")
    route_text = "\n".join(route_lines) + "\n"

    race_lines = [
        "version=1",
        f"id={race_fields['id']}",
        f"title={race_fields['title']}",
        f"mode={race_fields['mode']}",
        f"territory={race_fields['territory']}",
        f"class_mask={race_fields['class_mask']}",
        f"laps={race_fields['laps']}",
        f"route={race_fields['route']}",
        f"entry={race_fields['entry']}",
        f"reward_cash={race_fields['reward_cash']}",
        f"reward_car={race_fields['reward_car']}",
        f"series={race_fields['series']}",
        f"unlock={race_fields['unlock']}",
        f"# source_id={raw_id}",
        f"# source_race_type={rec.get('RaceType','') or ''}",
        f"# source_sub_type={rec.get('SubType','') or ''}",
        f"# source_district={district}",
        f"# source_goal_target_time={rec.get('GoalTargetTime','') or ''}",
        f"# source_car_config={rec.get('CarConfigName','') or ''}",
        f"# source_num_laps={rec.get('NumLaps','') or ''}",
    ]
    race_text = "\n".join(race_lines) + "\n"

    if len(route_text.encode('utf-8')) > 64 * 1024:
        return None, "validation_failed_route:too_large"
    if len(race_text.encode('utf-8')) > 16 * 1024:
        return None, "validation_failed_race:too_large"

    with open(route_path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(route_text)
    with open(race_path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(race_text)

    return {
        "id": rid,
        "source_id": raw_id,
        "mode": mode,
        "laps": laps,
        "territory": territory,
        "checkpoint_count": actual,
        "route_point_count": len(rows),
        "grid_count": len(rec.grid_positions),
        "entry": race_fields["entry"],
        "route_file": route_rel,
        "race_file": f"races/{rid}.race",
        "source_race_type": rec.get("RaceType", "") or "",
        "source_sub_type": rec.get("SubType", "") or "",
        "source_num_laps": rec.get_int("NumLaps", 0) or 0,
        "source_goal_target_time": rec.get("GoalTargetTime", "") or "",
        "derived_defaults": [DERIVED_KIND_DEFAULT, DERIVED_RADIUS_DEFAULT] + (["prepended_start_beacon_as_first_ring"] if prepended_start else []),
    }, None


def main(argv: Optional[List[str]] = None) -> int:
    ap = argparse.ArgumentParser(description="MCLA race blob -> skygfx_plus .race/.route converter (clean-room, BYO local).")
    ap.add_argument('--input', required=True, help='Path to extracted race blob (text)')
    ap.add_argument('--index', default='', help='Optional race index file (0x0f1f4d8d)')
    ap.add_argument('--grid', default='', help='Optional racestartgridmapping.tbl')
    ap.add_argument('--out', required=True, help='Output root (BYO local). Will create races/ routes/ under it.')
    ap.add_argument('--report', default='', help='Optional report markdown path to write')
    ap.add_argument('--max-races', type=int, default=0, help='Optional cap on emitted races (0 = no extra cap)')
    args = ap.parse_args(argv)

    in_path = args.input
    out_root = args.out
    if not os.path.isfile(in_path):
        eprint(f"[error] input not found: {in_path}")
        return 2
    out_root_abs = os.path.realpath(out_root)
    races_dir = safe_join(out_root_abs, 'races')
    routes_dir = safe_join(out_root_abs, 'routes')
    os.makedirs(races_dir, exist_ok=True)
    os.makedirs(routes_dir, exist_ok=True)

    records = parse_race_blob(in_path)
    index_ids = parse_index_ids(args.index) if args.index and os.path.isfile(args.index) else []
    grids = parse_grid_mapping(args.grid) if args.grid and os.path.isfile(args.grid) else []

    used_ids: set = set()
    emitted: List[Dict[str, object]] = []
    skipped: List[Dict[str, object]] = []
    seen_source_ids: set = set()

    for rec in records:
        if rec.race_id in seen_source_ids:
            skipped.append({"source_id": rec.race_id, "reason": "duplicate_source_id"})
            continue
        seen_source_ids.add(rec.race_id)
        if args.max_races and len(emitted) >= args.max_races:
            skipped.append({"source_id": rec.race_id, "reason": "max_races_cap"})
            continue
        try:
            entry, reason = emit_race_route(rec, races_dir, routes_dir, used_ids)
        except ValueError as ve:
            skipped.append({"source_id": rec.race_id, "reason": f"error:{ve}"})
            continue
        if entry is None:
            skipped.append({
                "source_id": rec.race_id,
                "reason": reason or "unknown",
                "race_type": rec.get("RaceType", "") or "",
                "sub_type": rec.get("SubType", "") or "",
                "num_checkpoint_positions": rec.get_int("NumCheckpointPositions"),
                "actual_checkpoint_positions": len(rec.checkpoint_positions),
            })
        else:
            emitted.append(entry)

    manifest = {
        "tool": "tools/race/mcla_race_convert.py",
        "generated_utc": dt.datetime.now(dt.timezone.utc).replace(microsecond=0).isoformat().replace('+00:00', 'Z'),
        "input": os.path.abspath(in_path),
        "index": os.path.abspath(args.index) if args.index else "",
        "grid_mapping": os.path.abspath(args.grid) if args.grid else "",
        "out_root": out_root_abs,
        "counts": {
            "records_parsed": len(records),
            "index_ids": len(index_ids),
            "grid_types": len(grids),
            "emitted": len(emitted),
            "skipped": len(skipped),
            "runtime_store_caps": {"races": MAX_RACES_STORE, "routes": MAX_ROUTES_STORE, "checkpoints_per_route": MAX_CHECKPOINTS, "grid_slots": MAX_GRID_SLOTS},
        },
        "conversion_policy": {
            "mode_map": {
                "Ordered/Circuit,laps>0": "circuit",
                "Ordered/Ordered,laps==0": "sprint",
                "Ordered/Blitz,laps==0": "pointtopoint",
            },
            "checkpoint_kind": DERIVED_KIND_DEFAULT,
            "checkpoint_radius": DERIVED_RADIUS_DEFAULT,
            "entry_source": "StartBeaconPosition+StartBeaconRadius (fallback: first GridPosition/CheckpointPosition)",
            "coordinate_system": "MCLA source coordinates preserved as-is; no SA remap applied (R27).",
        },
        "emitted": emitted,
        "skipped": skipped,
    }
    manifest_path = safe_join(out_root_abs, 'manifest.json')
    with open(manifest_path, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(manifest, f, indent=2, ensure_ascii=False)
        f.write('\n')

    blockers = [
        "CTF/Stockpile/KeepAway/Delivery/Payback/Unordered modes not mapped to .race schema (skipped).",
        "CheckpointPosition rows contain xyz only; radius/kind/heading not present in source. Converter emits deterministic defaults (radius=10, last=finish others=ring) and marks them; NOT source-proven.",
        "Coordinates are MCLA space; SA remap/anchor/scale/rotation is required before in-game use (R27).",
        "CarConfigName is a vehicle config name, not SA class D/C/B/A/S; class_mask left empty (needs mapping).",
        "Runtime store caps: 64 races/routes, 64 checkpoints/route, 16 grid slots (race_internal.h). Emitted set may exceed store cap; loader will cap.",
        "No per-checkpoint trigger radius/width/height/type in source blob; only StartBeaconRadius is present.",
        "No binary assets extracted/copied; this tool reads local text only.",
    ]
    blockers_path = safe_join(out_root_abs, 'blockers.txt')
    with open(blockers_path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(blockers) + '\n')

    print(f"[mcla_race_convert] records={len(records)} emitted={len(emitted)} skipped={len(skipped)} out={out_root_abs}")
    by_reason: Dict[str, int] = {}
    for s in skipped:
        r = str(s.get('reason'))
        by_reason[r] = by_reason.get(r, 0) + 1
    for k, v in sorted(by_reason.items(), key=lambda kv: (-kv[1], kv[0])):
        print(f"  skip {k}={v}")
    print(f"  manifest={manifest_path}")
    print(f"  blockers={blockers_path}")

    if args.report:
        write_report(args.report, manifest, grids, index_ids)
        print(f"  report={os.path.abspath(args.report)}")
    return 0


def write_report(path: str, manifest: Dict[str, object], grids: List[Dict[str, object]], index_ids: List[str]) -> None:
    counts = manifest.get('counts', {}) if isinstance(manifest.get('counts'), dict) else {}
    emitted = manifest.get('emitted', []) if isinstance(manifest.get('emitted'), list) else []
    skipped = manifest.get('skipped', []) if isinstance(manifest.get('skipped'), list) else []
    reason_counts: Dict[str, int] = {}
    for s in skipped:
        if isinstance(s, dict):
            r = str(s.get('reason'))
            reason_counts[r] = reason_counts.get(r, 0) + 1
    mode_counts: Dict[str, int] = {}
    for e in emitted:
        if isinstance(e, dict):
            m = str(e.get('mode'))
            mode_counts[m] = mode_counts.get(m, 0) + 1
    sample_ids = []
    for e in emitted[:10]:
        if isinstance(e, dict):
            sample_ids.append(f"- `{e.get('source_id')}` -> `{e.get('id')}` mode={e.get('mode')} laps={e.get('laps')} cps={e.get('checkpoint_count')}")

    lines: List[str] = []
    lines.append("# MCLA race route conversion (R27 follow-up)")
    lines.append("")
    lines.append("## Scope / safety")
    lines.append("- Clean-room parse of local extracted text only (no rusty-mcla/GPL code/assets copied).")
    lines.append("- Inputs (BYO local): `K:\\art\\mcla_extract\\cache\\tune\\race\\0xf55d78a1` (race blob), `...\\0x0f1f4d8d` (index), `K:\\art\\mcla_extract\\cache\\tune\\cutscene\\racestartgridmapping.tbl`.")
    lines.append("- Outputs (BYO local only): `K:\\art\\mcla_extract\\race_pack\\races\\*.race`, `K:\\art\\mcla_extract\\race_pack\\routes\\*.route`, `manifest.json`, `blockers.txt`. No proprietary coordinates committed to repo.")
    lines.append("- Tool: `tools/race/mcla_race_convert.py` (stdlib only, no network, path traversal guard, caps, fail-closed).")
    lines.append("")
    lines.append("## Discovered grammar (exact, from source)")
    lines.append("")
    lines.append("Top-level: `City sc` header line (optional) then repeated race blocks.")
    lines.append("")
    lines.append("Block form:")
    lines.append("```text")
    lines.append("game/Race/<District>/<Type>/<name>")
    lines.append("{")
    lines.append("    <Key>    <Value>        ; whitespace-separated (space/tab)")
    lines.append("    GridPosition        <x> <y> <z> <heading_deg>")
    lines.append("    CheckpointPosition  <x> <y> <z>")
    lines.append("}")
    lines.append("```")
    lines.append("")
    lines.append("Field table (observed):")
    lines.append("")
    lines.append("| Field | Example / type | Notes |")
    lines.append("|---|---|---|")
    lines.append("| Race ID line | `game/Race/Hollywood/Circuit/<name>` | path-like identifier; block key |")
    lines.append("| SafetyCam | `0/1` int | |")
    lines.append("| AllowRaceStarter | `0/1` int | |")
    lines.append("| EasyRace | race id | optional; easy variant ref |")
    lines.append("| DevOnly | `0/1` int | |")
    lines.append("| RaceType | `Ordered` / `CaptureTheFlag` / `Delivery` / `Payback` / `Unordered` | high-level type |")
    lines.append("| SubType | `Circuit` / `Ordered` / `Blitz` / `Unordered` / `Delivery` / `Payback` / `CTF_*` / `Stockpile_*` / `KeepAway` | race mode/subtype |")
    lines.append("| District | `Hollywood` / `Beaches` / ... | |")
    lines.append("| NumLaps | int | 0 for point-to-point/ordered/blitz |")
    lines.append("| StartBeaconPosition | `<x> <y> <z>` | 3 floats |")
    lines.append("| StartBeaconRadius | float | |")
    lines.append("| FFAInnerRadius / FFAOuterRadius | float | present on most; sometimes missing |")
    lines.append("| OpponentsAllowed | int | |")
    lines.append("| CarConfigName | string token | vehicle config id (not SA class) |")
    lines.append("| TargetTime | int | repeated (4x common) |")
    lines.append("| GoalTargetTime | int | |")
    lines.append("| TargetDamage | int | |")
    lines.append("| GridType | `2x4_Race_Grid` etc | references racestartgridmapping.tbl |")
    lines.append("| NumGridPositions | int (usually 16) | count for following GridPosition rows |")
    lines.append("| GridPosition | `<x> <y> <z> <heading>` | 4 floats; heading degrees |")
    lines.append("| NumCheckpointPositions | int | count for following CheckpointPosition rows |")
    lines.append("| CheckpointPosition | `<x> <y> <z>` | 3 floats; NO radius/kind/heading in source |")
    lines.append("| NumCopZones | int | trailing field |")
    lines.append("")
    lines.append("Index (`0x0f1f4d8d`) grammar: `City sc` + repeated `Race { Id <race_id> }` entries.")
    lines.append("Grid mapping (`racestartgridmapping.tbl`): `RacestartGridMappingTable { NumGrids N  Grid <name> <idx> { Cutscene <path> ... } ... }`.")
    lines.append("")
    lines.append("## Checkpoint block structure")
    lines.append("- Checkpoints are a flat list: `NumCheckpointPositions N` followed by N `CheckpointPosition x y z` lines.")
    lines.append("- No per-checkpoint radius, kind, heading, trigger type, or width/height is present in the race blob.")
    lines.append("- Grid positions are separate (`GridPosition x y z heading`) and include heading; count declared by `NumGridPositions`.")
    lines.append("- CTF/Stockpile/KeepAway blocks have no checkpoint positions; some CTF blocks have two grid blocks (teams).")
    lines.append("")
    lines.append("## Conversion mapping")
    lines.append("")
    lines.append("| MCLA source | Output | Rule |")
    lines.append("|---|---|---|")
    lines.append("| race id path | `.race` id + filename | sanitized; max 48 chars; stable suffix on collision |")
    lines.append("| SubType Circuit, NumLaps>0 | mode=circuit, laps=NumLaps | Circuit->circuit |")
    lines.append("| RaceType Ordered, SubType Ordered, NumLaps==0 | mode=sprint, laps=0 | Ordered+laps0 -> sprint (task allows sprint/pointtopoint) |")
    lines.append("| SubType Blitz, NumLaps==0 | mode=pointtopoint, laps=0 | Blitz -> pointtopoint |")
    lines.append("| StartBeaconPosition + StartBeaconRadius | entry=x,y,z,r | direct |")
    lines.append("| CheckpointPosition x y z | route row `i x y z radius kind` | radius/kind DERIVED defaults (see blockers) |")
    lines.append("| last checkpoint | kind=3 (finish) | deterministic default |")
    lines.append("| other checkpoints | kind=0 (ring) | deterministic default |")
    lines.append("| radius | 10.0 | deterministic default; not in source |")
    lines.append("| District | territory | lowercased |")
    lines.append("| GoalTargetTime/CarConfigName | preserved as comments in .race | not in schema fields |")
    lines.append("")
    lines.append("## Generated counts")
    lines.append("")
    lines.append(f"- Records parsed: **{counts.get('records_parsed','?')}**")
    lines.append(f"- Index ids: **{counts.get('index_ids','?')}**")
    lines.append(f"- Grid mapping types: **{counts.get('grid_types','?')}**")
    lines.append(f"- Emitted race/route pairs: **{counts.get('emitted','?')}**")
    lines.append(f"- Skipped: **{counts.get('skipped','?')}**")
    lines.append(f"- Runtime store caps (race_internal.h): races/routes={MAX_RACES_STORE}, checkpoints/route={MAX_CHECKPOINTS}, grid={MAX_GRID_SLOTS}")
    lines.append("")
    lines.append("Mode counts (emitted):")
    for k, v in sorted(mode_counts.items()):
        lines.append(f"- {k}: {v}")
    lines.append("")
    lines.append("Skip reasons:")
    for k, v in sorted(reason_counts.items(), key=lambda kv: (-kv[1], kv[0])):
        lines.append(f"- {k}: {v}")
    lines.append("")
    lines.append("Sample emitted (ids only, no coordinates):")
    lines.extend(sample_ids or ["- (none)"])
    lines.append("")
    lines.append("## Validation")
    lines.append("- Parser: bounded line/block parser; malformed numeric tokens fail-closed per record; duplicate source ids skipped.")
    lines.append("- Route validator (mirrors `src/race/race_data.cpp`): version=1, contiguous indices, n==rows, 2..64 rows, has finish, radius>0<=500, coords in sane bounds, kind 0..3.")
    lines.append("- Race validator: required id/title/mode/route/entry, mode known, laps>=0 (circuit>=1), entry has 4 numeric values in bounds, route ref is safe relative path.")
    lines.append("- Path safety: output constrained under `--out` via realpath commonpath guard; ids sanitized; no `..`/absolute/drive refs accepted for route refs.")
    lines.append("")
    lines.append("## Blockers")
    lines.append("- **Checkpoint kind/radius not in source**: `CheckpointPosition` gives xyz only. Emitted routes use deterministic defaults (radius=10.0, last=finish, others=ring) and are flagged in manifest/report; this is a documented conversion default, not source-proven geometry metadata.")
    lines.append("- **Coordinate system/remap**: MCLA coords preserved as-is; SA remap/anchor/scale/rotation required before in-game use (R27).")
    lines.append("- **No class mapping**: `CarConfigName` is an MCLA vehicle config token; no D/C/B/A/S class_mask mapping.")
    lines.append("- **Unmapped modes**: CTF/Stockpile/KeepAway/Delivery/Payback/Unordered not emitted (no schema fit / no checkpoint route semantics).")
    lines.append("- **Store cap**: runtime loader caps at 64 races/routes; emitted set is larger (selection/packaging needed).")
    lines.append("- **No trigger semantics**: StartBeaconRadius exists; checkpoint radii/widths/heights do not.")
    lines.append("")
    lines.append("## 5 next steps")
    lines.append("1. R27 remap: define SA anchor/scale/rotation per district and transform route/entry/grid coordinates; validate against SA world bounds.")
    lines.append("2. Class mapping: build `CarConfigName` -> SA class (D/C/B/A/S) table using MCLA vehicle metadata + SA handling stats; populate `class_mask`.")
    lines.append("3. Mission graph wiring: parse `tune/career/missions/*.xml` objectives/rewards/prereqs into `series.ini`/progression (addendum §6 unlock/side-story).")
    lines.append("4. Checkpoint semantics: confirm in-game whether ring radius 10.0 is acceptable or derive per-type radii from route spacing; add gate/arrow kinds where evidence exists.")
    lines.append("5. Pack selection: choose <=64 races for base pack (LS-first per plan), add titles/localisation from mission strings, and add `source_id` manifest for traceability.")
    lines.append("")
    lines.append("## Files")
    lines.append("- Tool: `tools/race/mcla_race_convert.py`")
    lines.append("- Report: `docs/reports/mcla-race-route-conversion.md`")
    lines.append("- BYO outputs (local, not in repo): `K:\\art\\mcla_extract\\race_pack\\races\\`, `...\\routes\\`, `...\\manifest.json`, `...\\blockers.txt`")
    lines.append("")
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines))


if __name__ == '__main__':
    try:
        raise SystemExit(main())
    except BrokenPipeError:
        raise SystemExit(1)
    except ValueError as e:
        eprint(f"[error] {e}")
        raise SystemExit(2)
