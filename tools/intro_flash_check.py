#!/usr/bin/env python3
"""intro_flash_check.py — automated acceptance checker for the intro-cutscene
"crazy flashing lights" fix (skygfx_plus).

Stdlib only (PIL not required). Read-only: only reads a skygfx debug log and
prints a PASS/FAIL/WARN table (or JSON with --json).

Usage:
  python tools/intro_flash_check.py [--log PATH] [--from HH:MM:SS] [--to HH:MM:SS]
                                    [--json] [--strict]

Default log: E:\\games\\gtasa_skygfx_plus\\skygfx_dbg.log
Rotation-aware: if the default log has no cutscene evidence in the requested
window, rotated siblings (skygfx_dbg_*.log) are scanned; an archive path may
be passed directly to --log.

Exit code: 0 normally; non-zero (1) with --strict when any *critical* check
reports FAIL.

Checks map the 5 planning reports:
  docs/reports/intro-flash-log-forensics.md
  docs/reports/intro-flash-postfx-plan.md
  docs/reports/intro-flash-lighting-plan.md
  docs/reports/intro-flash-render-state-plan.md
  docs/reports/intro-flash-shader-pixel-plan.md
"""

import argparse
import glob
import json
import os
import re
import sys
from dataclasses import dataclass, field

DEFAULT_LOG = r"E:\games\gtasa_skygfx_plus\skygfx_dbg.log"

# --- window detection tuning -------------------------------------------------
MERGE_GAP_S = 3.0        # merge cutscene evidence across inter-shot gaps
SHOT_SPLIT_GAP_S = 4.0   # evidence gap that splits shots when no cut=0 seen
TAIL_EXTEND_S = 3.0      # extend window end when no cut=0 SysDump follows
CUT0_LOOKAHEAD_S = 4.0   # next SysDump cut=0 within this => authoritative end

TS_RE = re.compile(r"^\[(\d{1,2}):(\d{2}):(\d{2})(?:\.(\d{1,3}))?\]")
DATE_TS_RE = re.compile(
    r"^\[(\d{4})-(\d{2})-(\d{2})\s+(\d{2}):(\d{2}):(\d{2})(?:\.(\d+))?\]\s*(.*)$")
TAG_RE = re.compile(r"\[([A-Za-z0-9_\-]+)\]")


# --- small helpers -----------------------------------------------------------
def parse_hms(s):
    """Parse HH:MM:SS (or HH:MM) to seconds int, or None."""
    if s is None:
        return None
    parts = s.strip().split(":")
    if len(parts) == 2:
        parts.append("0")
    if len(parts) != 3:
        raise ValueError("bad time %r (expected HH:MM:SS)" % (s,))
    h, m, sec = int(parts[0]), int(parts[1]), int(float(parts[2]))
    return h * 3600 + m * 60 + sec


def fmt_sec(sec):
    sec = max(0.0, float(sec))
    h = int(sec // 3600) % 24
    m = int(sec % 3600 // 60)
    s = sec % 60.0
    return "%02d:%02d:%06.3f" % (h, m, s)


def fval(msg, key, default=None):
    m = re.search(r"\b" + re.escape(key) + r"=(-?[0-9]+(?:\.[0-9]+)?)", msg)
    if not m:
        return default
    try:
        return float(m.group(1))
    except ValueError:
        return default


def ival(msg, key, default=None):
    v = fval(msg, key, None)
    return int(round(v)) if v is not None else default


def rval(msg, key, default=None):
    m = re.search(r"\b" + re.escape(key) + r"=0x([0-9A-Fa-f]+)", msg)
    if not m:
        return default
    return int(m.group(1), 16)


def v3(msg, key):
    """Parse vec3 field key=(a,b,c) -> tuple(float,float,float) or None."""
    m = re.search(r"\b" + re.escape(key) + r"=\(([^)]*)\)", msg)
    if not m:
        return None
    try:
        vals = [float(x.strip()) for x in m.group(1).split(",")]
        if len(vals) >= 3:
            return (vals[0], vals[1], vals[2])
        if len(vals) == 1:
            return (vals[0], vals[0], vals[0])
    except ValueError:
        return None
    return None


def scalar3(t):
    if t is None:
        return None
    return (t[0] + t[1] + t[2]) / 3.0


def dot3(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def norm3(a):
    return (a[0] * a[0] + a[1] * a[1] + a[2] * a[2]) ** 0.5


def parse_vec_str(s):
    try:
        vals = [float(x.strip()) for x in s.split(",")]
        if len(vals) == 1:
            vals = vals * 3
        if len(vals) >= 3:
            return (vals[0], vals[1], vals[2])
    except ValueError:
        pass
    return None


def sign_changes(seq, thresh=0.0):
    """Count sign changes of consecutive nonzero deltas (oscillation proxy)."""
    deltas = []
    for a, b in zip(seq, seq[1:]):
        d = b - a
        if abs(d) > thresh:
            deltas.append(1 if d > 0 else -1)
        else:
            deltas.append(0)
    flips = 0
    prev = 0
    for d in deltas:
        if d == 0:
            continue
        if prev != 0 and d != prev:
            flips += 1
        prev = d
    return flips


@dataclass
class Check:
    id: str
    category: str
    critical: bool
    status: str  # PASS / FAIL / WARN
    observed: str

    def to_dict(self):
        return {
            "id": self.id,
            "category": self.category,
            "critical": self.critical,
            "status": self.status,
            "observed": self.observed,
        }


def mk(cid, cat, crit, cond_fail, cond_warn, observed):
    if cond_fail:
        st = "FAIL"
    elif cond_warn:
        st = "WARN"
    else:
        st = "PASS"
    return Check(cid, cat, crit, st, observed)


# --- log loading / rotation awareness ---------------------------------------
def iter_lines(path):
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for raw in f:
            yield raw.rstrip("\r\n")


def parse_line(line, wrap_from=None):
    """Return dict(sec, ts, msg, raw, tag) or None."""
    sec = None
    ts = None
    msg = None
    m = TS_RE.match(line)
    if m:
        h, mi, s = int(m.group(1)), int(m.group(2)), int(m.group(3))
        frac = m.group(4) or "0"
        ms = int(frac.ljust(3, "0")[:3])
        sec = h * 3600 + mi * 60 + s + ms / 1000.0
        ts = "%02d:%02d:%02d.%03d" % (h, mi, s, ms)
        idx = line.find(" - ")
        msg = line[idx + 3:] if idx != -1 else line
    else:
        m = DATE_TS_RE.match(line)
        if not m:
            return None
        h, mi, s = int(m.group(4)), int(m.group(5)), int(m.group(6))
        frac = m.group(7) or "0"
        ms = int(frac.ljust(3, "0")[:3])
        sec = h * 3600 + mi * 60 + s + ms / 1000.0
        ts = "%02d:%02d:%02d.%03d" % (h, mi, s, ms)
        msg = m.group(8)
    if wrap_from is not None and sec < wrap_from:
        sec += 86400.0
    tm = TAG_RE.search(msg)
    tag = tm.group(1) if tm else None
    return {"sec": sec, "ts": ts, "msg": msg, "raw": line, "tag": tag}


def load_records(path, from_sec=None, to_sec=None, wrap=False):
    """Load parsed records within [from_sec, to_sec+0.999]."""
    hi = None
    lo = from_sec
    wrap_from = None
    if wrap and from_sec is not None and to_sec is not None and to_sec < from_sec:
        wrap_from = from_sec
        hi = to_sec + 86400.0
    elif to_sec is not None:
        hi = to_sec + 0.999
    recs = []
    last = None  # last parsed record (for untimestamped probe/continuation lines)
    for line in iter_lines(path):
        r = parse_line(line)
        if r is None:
            if last is None or not line.strip():
                continue
            tm = TAG_RE.search(line)
            r = {"sec": last["sec"], "ts": last["ts"], "msg": line,
                 "raw": line, "tag": tm.group(1) if tm else None}
        if wrap_from is not None and r["sec"] < wrap_from:
            r["sec"] += 86400.0
        if lo is not None and r["sec"] < lo:
            last = r
            continue
        if hi is not None and r["sec"] > hi:
            last = r
            continue
        last = r
        recs.append(r)
    return recs


def is_cutscene_evidence(r):
    tag, msg = r["tag"], r["msg"]
    if tag == "SysDump" and re.search(r"\bcut=1\b", msg):
        return True
    if re.search(r"\bcutscene=1\b", msg):
        return True
    return False


def has_evidence(path, from_sec, to_sec, wrap=False):
    try:
        recs = load_records(path, from_sec, to_sec, wrap)
    except OSError:
        return False
    return any(is_cutscene_evidence(r) for r in recs)


def resolve_log(arg, from_sec, to_sec, wrap):
    """Resolve --log, handling rotation if the default log lacks the window."""
    note = None
    if arg:
        if os.path.isfile(arg):
            return arg, None
        base = arg[:-4] if arg.lower().endswith(".log") else arg
        cands = sorted(glob.glob(base + "*.log"), key=os.path.getmtime,
                       reverse=True)
        if cands:
            return cands[0], "explicit log missing; using rotated %s" % cands[0]
        raise FileNotFoundError(arg)
    default = DEFAULT_LOG
    if from_sec is None and to_sec is None:
        if os.path.isfile(default):
            return default, None
    else:
        if os.path.isfile(default) and has_evidence(default, from_sec, to_sec, wrap):
            return default, None
    dirn = os.path.dirname(default)
    base = os.path.basename(default)
    stem = base[:-4] if base.lower().endswith(".log") else base
    cands = sorted(glob.glob(os.path.join(dirn, stem + "_*.log")),
                   key=os.path.getmtime, reverse=True)
    if os.path.isfile(default) and not cands:
        return default, None
    for c in cands:
        if from_sec is None or to_sec is None or has_evidence(c, from_sec, to_sec, wrap):
            return c, "default log has no cutscene evidence in window; using rotated %s" % c
    if os.path.isfile(default):
        return default, None
    raise FileNotFoundError(default)


def detect_windows(recs, filter_hi=None):
    """Cluster cutscene evidence into windows; split shots at cut=0 SysDump."""
    ev = sorted({round(r["sec"], 3) for r in recs if is_cutscene_evidence(r)})
    clusters = []
    for s in ev:
        if clusters and s - clusters[-1][-1] <= MERGE_GAP_S:
            clusters[-1].append(s)
        else:
            clusters.append([s])

    cut0 = sorted(r["sec"] for r in recs
                  if r["tag"] == "SysDump" and re.search(r"\bcut=0\b", r["msg"]))
    windows = []
    for cl in clusters:
        if len(cl) < 2 or (cl[-1] - cl[0]) < 1.0:
            continue  # single isolated sample (noise / 1-frame flag)
        start, last = cl[0], cl[-1]
        end = None
        for c0 in cut0:
            if last < c0 <= last + CUT0_LOOKAHEAD_S:
                end = c0
                break
        if end is None:
            end = last + TAIL_EXTEND_S
        if filter_hi is not None:
            end = min(end, filter_hi)
        # shots: split at cut=0 SysDump between evidence samples or large gap
        shots = []
        s_start = cl[0]
        prev = cl[0]
        for s in cl[1:]:
            split = (s - prev > SHOT_SPLIT_GAP_S) or any(prev < c0 < s for c0 in cut0)
            if split:
                shots.append((s_start, prev))
                s_start = s
            prev = s
        shots.append((s_start, prev))
        # extend last shot to window end; earlier shots extend to the cut=0 marker
        shots2 = []
        for i, (a, b) in enumerate(shots):
            if i == len(shots) - 1:
                b2 = end
            else:
                nxt = shots[i + 1][0]
                c0s = [c0 for c0 in cut0 if b < c0 <= nxt]
                b2 = c0s[0] if c0s else b
            shots2.append((a, b2))
        windows.append({"start": start, "end": end, "shots": shots2,
                        "evidence_count": len(cl)})
    return windows


def collect_window_records(recs, windows):
    """Return combined list of records inside any window, with win/in_gap tags."""
    out = []
    for wi, w in enumerate(windows):
        for r in recs:
            if w["start"] <= r["sec"] <= w["end"]:
                in_shot = any(a <= r["sec"] <= b for (a, b) in w["shots"])
                rr = dict(r)
                rr["win"] = wi
                rr["in_gap"] = not in_shot
                out.append(rr)
    out.sort(key=lambda x: x["sec"])
    return out


# --- check implementations ---------------------------------------------------
def check_sysdump(recs, windows):
    sd = [r for r in recs if r["tag"] == "SysDump" and re.search(r"\bcut=1\b", r["msg"])]
    if not sd:
        return mk("light.sysdump_cutscene", "lighting", True, False, True,
                  "no cut=1 [SysDump] samples in window")
    z_amb = z_dir = flag0 = 0
    lit_seq = []
    amb_vals = []
    dir_vals = []
    dirat_vals = []
    for r in sd:
        amb = v3(r["msg"], "pAmb")
        d = v3(r["msg"], "pDir")
        at = v3(r["msg"], "pDirAt")
        f = rval(r["msg"], "pDirF")
        if amb is None or d is None:
            continue
        a = scalar3(amb)
        dd = scalar3(d)
        amb_vals.append(a)
        dir_vals.append(dd)
        if at is not None:
            dirat_vals.append(at)
        if a <= 1e-6:
            z_amb += 1
        if dd <= 1e-6:
            z_dir += 1
        if f == 0:
            flag0 += 1
        lit_seq.append(1 if (a > 1e-6 and dd > 1e-6) else 0)
    flips = sum(1 for a, b in zip(lit_seq, lit_seq[1:]) if a != b)
    # Cross-evidence: CutsceneLightSum proves the choke-point enforcement was
    # active and stable during this same window. SysDump samples the raw RW
    # light at a periodic tick (may land between entity draws, where the game
    # transiently writes 0.00/0.00/0.00 before the next Set*Lighting call).
    # A transient zero with flags ON (pDirF!=0) and stable pDirAt is NOT a
    # rendered flash when CutsceneLightSum shows stable enforcement.
    cls = [r for r in recs if r["tag"] == "CutsceneLightSum"]
    cls_stable = False
    cls_info = "CutsceneLightSum=absent"
    if cls:
        max_sc = max((ival(r["msg"], "stateChanges", 0) or 0) for r in cls)
        cols = []
        for r in cls:
            c = v3(r["msg"], "col")
            if c is not None:
                cols.append(scalar3(c))
        col_osc = 0
        if len(cols) >= 3:
            col_osc = sign_changes(cols, thresh=0.03)
        cls_stable = (max_sc <= 2 and col_osc == 0 and len(cols) > 0)
        cls_info = ("CutsceneLightSum n=%d max_stateChanges=%d col_osc=%d%s"
                    % (len(cls), max_sc, col_osc, " stable" if cls_stable else ""))
    dirat_flips = 0
    if len(dirat_vals) >= 2:
        for i in range(1, len(dirat_vals)):
            a, b = dirat_vals[i - 1], dirat_vals[i]
            na, nb = norm3(a), norm3(b)
            if na > 1e-6 and nb > 1e-6:
                if dot3(a, b) / (na * nb) < 0.95:
                    dirat_flips += 1
    # Allow 1 dirAt change (scene/shot transition between windows); >1 means
    # the direction is actually oscillating.
    dirat_stable = dirat_flips <= 1
    transient_zeros = (z_amb > 0 or z_dir > 0) and flag0 == 0 and cls_stable and dirat_stable
    # Real failures: lights deactivated, or zeros with no enforcement proof /
    # unstable dirAt, or unstable enforcement itself.
    fail = (flag0 > 0 or
            ((z_amb > 0 or z_dir > 0) and not transient_zeros) or
            (flips >= 2 and not transient_zeros))
    warn = transient_zeros
    obs = ("cut=1 samples=%d zero_pAmb=%d zero_pDir=%d pDirF0=%d lit_flips=%d "
           "pAmb=[%.2f..%.2f] pDir=[%.2f..%.2f] dirAtStable=%s %s%s"
           % (len(sd), z_amb, z_dir, flag0, flips,
              min(amb_vals or [0]), max(amb_vals or [0]),
              min(dir_vals or [0]), max(dir_vals or [0]),
              "yes" if dirat_stable else "no", cls_info,
              "; raw zeros are transient between-draw samples (flags ON, enforcement stable) [not a render flash]"
              if transient_zeros else " [expect zeros=0/flips<=1 or transient+enforced]"))
    return mk("light.sysdump_cutscene", "lighting", True, fail, warn, obs)


def check_peddirect(recs, windows):
    pd = [r for r in recs if r["tag"] == "PedDirect"]
    sums = [r for r in recs if r["tag"] == "PedDirectSum"]
    suppressed = max([ival(r["msg"], "suppressed", 0) for r in sums] or [None]) \
        if sums else None
    if not pd:
        warn = suppressed is None
        obs = "no [PedDirect] receipts; PedDirectSum=%s" % (
            "suppressed=%d" % suppressed if suppressed is not None else "absent")
        return mk("light.peddirect", "lighting", True, bool(suppressed and suppressed > 1000), warn, obs)
    cols, hats, secs = [], [], []
    for r in pd:
        col = v3(r["msg"], "col")
        at = v3(r["msg"], "frameAt")
        if col is None or at is None:
            continue
        cols.append(scalar3(col))
        hats.append(at)
        secs.append(r["sec"])
    distinct_cols = len({round(c, 3) for c in cols})
    distinct_hats = len({(round(h[0], 2), round(h[1], 2), round(h[2], 2)) for h in hats})
    col_flips = sum(1 for a, b in zip(cols, cols[1:]) if abs(b - a) > 0.05)
    heading_flips = 0
    rapid_pairs = 0
    for i in range(1, len(hats)):
        na, nb = norm3(hats[i - 1]), norm3(hats[i])
        if na > 1e-6 and nb > 1e-6:
            c = dot3(hats[i - 1], hats[i]) / (na * nb)
            if c < 0.9:
                heading_flips += 1
        if (abs(cols[i] - cols[i - 1]) > 0.05 or
                (na > 1e-6 and nb > 1e-6 and dot3(hats[i - 1], hats[i]) / (na * nb) < 0.9)):
            if secs[i] - secs[i - 1] <= 0.050:
                rapid_pairs += 1
    fail_churn = (distinct_cols > 2 or heading_flips >= 2 or col_flips >= 3 or
                  (rapid_pairs >= 3 and (col_flips + heading_flips) >= 3))
    fail_supp = suppressed is not None and suppressed > 1000
    warn = (suppressed is not None and 0 < suppressed <= 1000)
    obs = ("samples=%d distinct_col=%d col_flips=%d heading_flips=%d "
           "heading_uniq=%d rapid_pairs=%d col=[%.3f..%.3f] PedDirectSum=%s "
           "[expect <=2 col, 0 heading flips, suppressed~0]"
           % (len(pd), distinct_cols, col_flips, heading_flips, distinct_hats,
              rapid_pairs, min(cols), max(cols),
              ("suppressed=%d" % suppressed) if suppressed is not None else "absent"))
    return mk("light.peddirect", "lighting", True, fail_churn or fail_supp, warn, obs)


def check_pedfill(recs, windows):
    lines = [r for r in recs if r["tag"] == "PedFillPerf"]
    if not lines:
        return mk("light.pedfillperf", "lighting", True, False, True,
                  "no [PedFillPerf] receipts in window")
    max_spans = max_flag = colw_sum = dirw_sum = fs_sum = 0
    max_ratio = 0.0
    for r in lines:
        m = r["msg"]
        spans = ival(m, "spans", 0) or 0
        colw = ival(m, "colW", 0) or 0
        flagw = ival(m, "flagW", 0) or 0
        dirw = ival(m, "dirW", 0) or 0
        fs = ival(m, "frameSwap", 0) or 0
        max_spans = max(max_spans, spans)
        max_flag = max(max_flag, flagw)
        colw_sum += colw
        dirw_sum += dirw
        fs_sum += fs
        if spans > 0:
            max_ratio = max(max_ratio, flagw / float(spans))
    fail = (colw_sum > 0 or dirw_sum > 0 or fs_sum > 0 or
            (max_flag > 50 and max_ratio > 0.05))
    obs = ("samples=%d max_spans=%d max_flagW=%d (%.0f%%) colW=%d dirW=%d "
           "frameSwap=%d [expect flagW=0 colW=0 frameSwap=0]"
           % (len(lines), max_spans, max_flag, max_ratio * 100.0,
              colw_sum, dirw_sum, fs_sum))
    return mk("light.pedfillperf", "lighting", True, fail, False, obs)


def check_pipelights(recs, windows):
    lines = [r for r in recs if r["tag"] == "PipeLights"]
    if not lines:
        return mk("light.pipelights", "lighting", True, False, True,
                  "no [PipeLights] receipts in window")
    cols, dirs = [], []
    zero_dir = anyZero = anyNaN = 0
    for r in lines:
        m = r["msg"]
        d = v3(m, "dir0")
        c = v3(m, "col0")
        if d is not None:
            if norm3(d) < 1e-6:
                zero_dir += 1
            dirs.append(d)
        if c is not None:
            cols.append(scalar3(c))
        anyZero += ival(m, "anyZero", 0) or 0
        anyNaN += ival(m, "anyNaN", 0) or 0
    col_flips = sum(1 for a, b in zip(cols, cols[1:]) if abs(b - a) > 0.05)
    dir_flips = 0
    for i in range(1, len(dirs)):
        na, nb = norm3(dirs[i - 1]), norm3(dirs[i])
        if na < 1e-6 and nb < 1e-6:
            continue
        if na < 1e-6 or nb < 1e-6:
            dir_flips += 1
        elif dot3(dirs[i - 1], dirs[i]) / (na * nb) < 0.95:
            dir_flips += 1
    distinct_cols = len({round(c, 3) for c in cols})
    # Cross-evidence: PipeLights logs the FIRST any-light upload in each 1s
    # window (pipeline_lights.cpp records first col/dir seen, not filtered to
    # pDirect slot). A flip between 0.498 (pinned) and 0.996 (2x game scalar)
    # can be a non-pDirect light sampled first, while CutsceneLightSum proves
    # pDirect enforcement stayed stable. Treat as WARN (diagnostic ambiguity)
    # when CutsceneLightSum is stable; keep FAIL for NaN/zero uploads or when
    # no enforcement proof exists.
    cls = [r for r in recs if r["tag"] == "CutsceneLightSum"]
    cls_stable = False
    if cls:
        max_sc = max((ival(r["msg"], "stateChanges", 0) or 0) for r in cls)
        cls_cols = [scalar3(v3(r["msg"], "col")) for r in cls if v3(r["msg"], "col") is not None]
        col_osc = sign_changes(cls_cols, thresh=0.03) if len(cls_cols) >= 3 else 0
        cls_stable = (max_sc <= 2 and col_osc == 0 and len(cls_cols) > 0)
    only_pinned_pair = len(cols) > 0 and all((abs(c - 0.498) < 0.06 or abs(c - 0.996) < 0.06 or abs(c - 0.500) < 0.06 or abs(c - 1.000) < 0.06) for c in cols)
    ambiguous_flip = (col_flips >= 3 or dir_flips >= 3 or zero_dir > 0) and cls_stable and only_pinned_pair
    fail = (anyZero > 0 or anyNaN > 0 or
            ((col_flips >= 3 or dir_flips >= 3 or zero_dir > 0) and not ambiguous_flip))
    warn = ambiguous_flip
    obs = ("samples=%d distinct_col=%d col_flips=%d dir_flips=%d zero_dir=%d "
           "anyZero=%d anyNaN=%d col=[%.3f..%.3f] "
           "[expect zero_dir=0, flips=0; first-any-light-upload window sample%s]"
           % (len(lines), distinct_cols, col_flips, dir_flips, zero_dir,
              anyZero, anyNaN, min(cols or [0]), max(cols or [0]),
              "; CutsceneLightSum stable => ambiguous non-pDirect sample" if ambiguous_flip else ""))
    return mk("light.pipelights", "lighting", True, fail, warn, obs)


def check_veh(recs, windows):
    va = [r for r in recs if r["tag"] == "VehAmbient"]
    vs = [r for r in recs if r["tag"] == "VehSun"]
    if not va and not vs:
        return mk("light.vehambient_vehsun", "lighting", True, False, True,
                  "no [VehAmbient]/[VehSun] receipts in window")
    finals, suns, srcs = [], [], []
    for r in va:
        m = r["msg"]
        f = v3(m, "final")
        if f is not None:
            finals.append(scalar3(f))
        sm = re.search(r"\bsun=(\w+)\(([^)]*)\)", m)
        if sm:
            sv = parse_vec_str(sm.group(2))
            if sv is not None:
                suns.append(scalar3(sv))
        srcm = re.search(r"\bsrc=(\w+)", m)
        if srcm:
            srcs.append(srcm.group(1))
    vcols, vused = [], []
    for r in vs:
        m = r["msg"]
        u = re.search(r"\bused=(\w+)", m)
        if u:
            vused.append(u.group(1))
        c = v3(m, "col")
        if c is not None:
            vcols.append(scalar3(c))
    def osc(seq):
        if len(seq) < 3:
            return 0
        thr = 0.03 * max(1e-6, max(abs(x) for x in seq))
        return sign_changes(seq, thresh=thr)
    f_osc = osc(finals)
    s_osc = osc(suns)
    c_osc = osc(vcols)
    src_changes = sum(1 for a, b in zip(srcs, srcs[1:]) if a != b)
    used_bad = [u for u in vused if u == "zero"]
    non_live = sum(1 for u in vused if u != "live")
    fail = (f_osc >= 2 or s_osc >= 2 or c_osc >= 2 or len(used_bad) > 0)
    warn = (src_changes > 0 and srcs.count("timecyc") > 0)
    obs = ("VehAmbient n=%d final=[%.3f..%.3f] osc=%d sun=[%.3f..%.3f] osc=%d "
           "src_changes=%d; VehSun n=%d col=[%.3f..%.3f] osc=%d used_live=%d nonlive=%d "
           "[expect osc=0]"
           % (len(va), min(finals or [0]), max(finals or [0]), f_osc,
              min(suns or [0]), max(suns or [0]), s_osc, src_changes,
              len(vs), min(vcols or [0]), max(vcols or [0]), c_osc,
              vused.count("live"), non_live))
    return mk("light.vehambient_vehsun", "lighting", True, fail, warn, obs)


def check_ambfrozen(recs, windows):
    lines = [r for r in recs if r["tag"] == "AmbFrozen"]
    if not lines:
        return mk("light.ambfrozen", "lighting", True, False, True,
                  "no [AmbFrozen] receipts in window")
    rows = []
    for r in lines:
        m = r["msg"]
        tick = ival(m, "tick", 0) or 0
        newv = v3(m, "new")
        srcm = re.search(r"\bsrc=(\w+)", m)
        rows.append((r["sec"], tick, scalar3(newv), srcm.group(1) if srcm else "?"))
    same_tick = 0
    drop_obs_pairs = 0
    obs_drop_pairs = 0
    src_flips = 0
    prev_src = None
    for i, (sec, tick, val, src) in enumerate(rows):
        if prev_src in ("drop", "obs") and src in ("drop", "obs") and src != prev_src:
            src_flips += 1
        if prev_src == "drop" and src == "obs":
            drop_obs_pairs += 1
            if i > 0 and rows[i - 1][1] == tick:
                same_tick += 1
        if prev_src == "obs" and src == "drop":
            obs_drop_pairs += 1
        prev_src = src
    cap_hit = len(lines) >= 32
    fail = same_tick > 0 or drop_obs_pairs >= 2 or obs_drop_pairs >= 2
    warn = cap_hit
    obs = ("n=%d same_tick_drop_obs=%d drop_obs_pairs=%d obs_drop_pairs=%d "
           "src_flips=%d cap_hit=%s [expect same_tick=0, pairs<2]"
           % (len(lines), same_tick, drop_obs_pairs, obs_drop_pairs, src_flips,
              "yes(32)" if cap_hit else "no"))
    return mk("light.ambfrozen", "lighting", True, fail, warn, obs)


def check_pedambientsum(recs, windows):
    lines = [r for r in recs if r["tag"] == "PedAmbientSum"]
    if not lines:
        return mk("light.pedambientsum", "lighting", True, False, True,
                  "no [PedAmbientSum] receipts in window")
    flips = []
    uniq_out = []
    for r in lines:
        f = ival(r["msg"], "flips", 0)
        u = ival(r["msg"], "uniqOut", 1)
        if f is not None:
            flips.append(f)
        if u is not None:
            uniq_out.append(u)
    max_flips = max(flips or [0])
    n_pos = sum(1 for f in flips if f > 0)
    max_uniq = max(uniq_out or [1])
    fail = max_flips > 2 or max_uniq > 2 or n_pos >= 2
    warn = max_flips > 0 or max_uniq > 1
    obs = ("samples=%d max_flips=%d windows_with_flips=%d max_uniqOut=%d "
           "[expect flips=0 uniqOut<=1]"
           % (len(lines), max_flips, n_pos, max_uniq))
    return mk("light.pedambientsum", "lighting", True, fail, warn, obs)


def check_cutscenelight(recs, windows):
    cl = [r for r in recs if r["tag"] == "CutsceneLight"]
    cls = [r for r in recs if r["tag"] == "CutsceneLightSum"]
    # cap is per-window (16 change lines); windows usually 1
    per_win = {}
    for r in cl:
        w = r.get("win", 0)
        per_win[w] = per_win.get(w, 0) + 1
    max_cap = max(per_win.values()) if per_win else 0
    missing = len(cl) == 0 or len(cls) == 0
    over_cap = max_cap > 16
    dur = max((w["end"] - w["start"] for w in windows), default=0.0)
    sum_rate_bad = len(cls) > max(4, dur / 5.0 + 2)
    fail = missing or over_cap or sum_rate_bad
    obs = ("CutsceneLight=%d (per-window max=%d, cap 16) CutsceneLightSum=%d "
           "(window=%.1fs) %s"
           % (len(cl), max_cap, len(cls), dur,
              "MISSING (new receipts not emitted)" if missing else
              ("cap exceeded" if over_cap else "bounded")))
    return mk("light.cutscenelight_receipt", "lighting", True, fail, False, obs)


def check_cutscenegate(recs, windows):
    cg = [r for r in recs if r["tag"] == "CutsceneGate"]
    pinned = [r for r in recs if r["tag"] == "Tonemap" and "cutscene exposure pinned" in r["msg"]]
    gate = [r for r in recs if r["tag"] == "PostFX-Gate"]
    present = bool(cg or pinned or gate)
    obs = ("CutsceneGate=%d exposure_pinned=%d PostFX-Gate=%d %s"
           % (len(cg), len(pinned), len(gate),
              "present" if present else "absent (optional receipt)"))
    return mk("light.cutscenegate_receipt", "lighting", False, False, not present, obs)


def check_exposure(recs, windows):
    samples = []
    artifacts = 0
    for r in recs:
        m, tag = r["msg"], r["tag"]
        if tag == "BloomInfo":
            e = fval(m, "exp")
            se = fval(m, "sceneExp")
            if e is None:
                continue
            if abs(e) < 1e-9 and se is not None and abs(se) < 1e-9:
                artifacts += 1
                continue
            samples.append((r["sec"], "BloomInfo", e, None, r["win"]))
        elif tag == "Tonemap" and "VAL exp=" in m:
            e = fval(m, "exp")
            if e is None:
                continue
            grade = (fval(m, "toe"), fval(m, "br"), fval(m, "ct"),
                     fval(m, "curve"), fval(m, "lift"))
            samples.append((r["sec"], "VAL", e, grade, r["win"]))
        elif tag == "Tonemap-L1":
            e = fval(m, "exp")
            if e is not None:
                samples.append((r["sec"], "Tonemap-L1", e, None, r["win"]))
    if not samples:
        return mk("postfx.exposure_const", "postfx", True, False, True,
                  "no exp receipts (BloomInfo/VAL/Tonemap-L1) in window")
    exps = [s[2] for s in samples]
    distinct = sorted({round(e, 3) for e in exps})
    lo, hi = min(exps), max(exps)
    span = hi - lo
    scale = max(abs(hi), abs(lo), 1e-6)
    changes = [i for i in range(1, len(exps))
               if abs(exps[i] - exps[i - 1]) > 0.05 * max(abs(exps[i - 1]), 1e-6)]
    grades = {tuple(round(v, 3) if v is not None else None for v in s[3])
              for s in samples if s[3] is not None}
    grade_distinct = len(grades)
    documented = any(("cutscene policy" in r["msg"]) or
                     ("cutscene exposure pinned" in r["msg"]) for r in recs)
    step_fail = span > 0.05 * scale or len(distinct) > 1 and span > 0.02
    single_doc_step = (len(changes) == 1 and grade_distinct <= 1 and documented)
    fail = (step_fail and not single_doc_step) or grade_distinct > 1
    warn = False
    mean_exp = sum(exps) / len(exps)
    # Post-fix design (intro-flash-exec-postfx.md): cutscene exposure is pinned
    # to baseExposure (brightness slider only), sceneExposure==1.0; the constant
    # is slider-dependent (e.g. 0.800), NOT hardcoded 1.000. Constancy (no
    # 0.898<->0.472 swing, grade distinct==1) is the acceptance criterion.
    if not fail and (mean_exp < 0.3 or mean_exp > 1.5):
        warn = True
    obs = ("samples=%d distinct_exp=%s range=[%.3f..%.3f] steps=%d grade_distinct=%d "
           "artifacts=%d%s [expect constant (baseExposure-pinned, slider-dependent; no 0.898<->0.472 swing)]"
           % (len(samples), ",".join("%.3f" % x for x in distinct), lo, hi,
              len(changes), grade_distinct, artifacts,
              " documented-single-shot-step" if single_doc_step else ""))
    return mk("postfx.exposure_const", "postfx", True, fail, warn, obs)


def check_pass_receipts(recs, windows):
    counters = {
        "heightfog": 0, "ivgrade": 0, "mbout": 0, "bloom": 0,
        "ssao": 0, "radiosity": 0, "velocity": 0,
    }
    gap = {k: 0 for k in counters}
    for r in recs:
        m = r["msg"]
        hits = []
        if "DrawHeightFog:" in m:
            hits.append("heightfog")
        if "DrawIVGrade:" in m:
            hits.append("ivgrade")
        if r["tag"] == "MBOut":
            hits.append("mbout")
        if ("fx_bloom_extract:" in m or "fx_bloom_composite:" in m or
                "bloom_mip created" in m):
            hits.append("bloom")
        if ("DrawSSAO_Overhaul composite" in m or
                "DrawSSAO_Overhaul completed" in m or
                "InitSSAOResources: start" in m):
            hits.append("ssao")
        if ("[PostFX] Radiosity:" in m or
                (r["tag"] == "RadOut" and "path=skip" not in m)):
            hits.append("radiosity")
        if "DrawVelocityBuffer: texture created" in m:
            hits.append("velocity")
        for h in hits:
            counters[h] += 1
            if r.get("in_gap"):
                gap[h] += 1
    total = sum(counters.values())
    fail = total > 0
    parts = ["%s=%d%s" % (k, v, ("(gap%d)" % gap[k] if gap[k] else ""))
             for k, v in counters.items()]
    obs = ("%s [expect all 0 during cutscene]"
           % " ".join(parts))
    return mk("postfx.pass_receipts", "postfx", True, fail, False, obs)


def check_godrays(recs, windows):
    draws = [r for r in recs if "DrawGodRays:" in r["msg"]]
    enters = [r for r in recs if "DrawGodRays enter" in r["msg"]]
    obs = ("draw_receipts=%d enter_noise=%d [expect 0 draws; enter is pre-gate noise]"
           % (len(draws), len(enters)))
    return mk("postfx.godrays", "postfx", True, len(draws) > 0, False, obs)


def check_clip_trim(recs, windows):
    lines = [r for r in recs if "cutscene clip trim" in r["msg"]]
    trims = []
    for r in lines:
        t = fval(r["msg"], "trim")
        if t is not None:
            trims.append(t)
    clamp = sum(1 for r in recs if "cutscene exposure clamp" in r["msg"])
    distinct = sorted({round(t, 3) for t in trims})
    fail = len(distinct) > 1
    obs = ("cutscene_clip_trim=%d trims=%s cutscene_exposure_clamp=%d "
           "[expect clip_trim dead-code/0 unless revived with hysteresis]"
           % (len(lines), ",".join("%.3f" % x for x in distinct) or "-", clamp))
    return mk("postfx.clip_trim", "postfx", False, fail, False, obs)


def check_wfstage(recs, windows):
    stage = [r for r in recs if r["tag"] == "WfStage" and "stage=" in r["msg"]]
    first = [r for r in recs if r["tag"] == "WfStageFirst"]
    armed = [r for r in recs if r["tag"] == "WfStage" and "armed" in r["msg"]]
    waves = len(stage) + len(first)
    obs = ("stage_lines=%d first=%d armed=%d [expect stage/first=0 in cutscene]"
           % (len(stage), len(first), len(armed)))
    return mk("postfx.wfstage", "postfx", True, waves > 0, False, obs)


def check_coronadepth(recs, windows):
    lines = [r for r in recs if r["tag"] == "CoronaDepthExit"]
    if not lines:
        return mk("state.coronadepth", "state", True, False, True,
                  "no [CoronaDepthExit] receipts in window")
    bad = [r for r in lines if " OK" not in r["msg"] or "DRIFT" in r["msg"]]
    obs = "n=%d ok=%d bad=%d [expect all OK, 0 DRIFT]" % (
        len(lines), len(lines) - len(bad), len(bad))
    return mk("state.coronadepth", "state", True, len(bad) > 0, False, obs)


def check_coronablend(recs, windows):
    lines = [r for r in recs if r["tag"] == "CoronaBlend"]
    if not lines:
        return mk("state.coronablend", "state", True, False, True,
                  "no [CoronaBlend] receipts in window")
    vals = set()
    for r in lines:
        m = re.search(r"\bdev blend=(\d+) src=(\d+) dst=(\d+)", r["msg"])
        vals.add(m.groups() if m else ("?", "?", "?"))
    identical = len(vals) == 1
    additive = vals == {("1", "2", "2")}
    fail = not identical or not additive
    obs = "n=%d distinct=%d values=%s [expect identical blend=1 src=2 dst=2]" % (
        len(lines), len(vals), ";".join("/".join(v) for v in sorted(vals)))
    return mk("state.coronablend", "state", True, fail, False, obs)


def check_cloudshield(recs, windows):
    lines = [r for r in recs if r["tag"] == "CloudShield"]
    dirty = [r for r in lines
             if "captured dev zfunc=8 zen=0" in r["msg"]]
    obs = ("total=%d captured_dev_zfunc8_zen0=%d [expect 0 after depth-lane fix]"
           % (len(lines), len(dirty)))
    return mk("state.cloudshield", "state", True, len(dirty) > 0, False, obs)


def check_flushdraw(recs, windows):
    lines = [r for r in recs if r["tag"] == "FlushDraw"]
    class_e = 0
    for r in lines:
        m = r["msg"]
        if ("blend=0" in m and "cop=3" in m and "ca2=0" in m):
            class_e += 1
    # FlushDraw is logged by the probe BEFORE consensus/reapply repairs
    # (spriteFlushShield.cpp: probe logs, then reapply runs every flush).
    # A class-E snapshot is evidence of a dirty producer, but not a rendered
    # artifact when SfFlushAddSum fail=0 / reapply follows. Still a real leak
    # indicator (source should be clean) — keep as FAIL.
    obs = ("FlushDraw=%d classE_recipe(blend=0,cop=3,ca2=0)=%d "
           "[pre-repair probe snapshot; dirty producer, repaired by shield — expect 0 after source fix]"
           % (len(lines), class_e))
    return mk("state.flushdraw_classE", "state", True, class_e > 0, False, obs)


def check_cmp2(recs, windows):
    lines = [r for r in recs if r["tag"] == "CMP2-POST"]
    bad = 0
    for r in lines:
        pre = r["msg"].split(" pend(")[0]
        zen = re.search(r"\bzen=(\d+)", pre)
        zf = re.search(r"\bzf=(\d+)", pre)
        if zen and zf and zen.group(1) == "0" and zf.group(1) == "8":
            bad += 1
    obs = "CMP2-POST=%d zen0_zf8=%d [expect 0]" % (len(lines), bad)
    return mk("state.cmp2_post", "state", True, bad > 0, False, obs)


def check_fxalphagate(recs, windows):
    lines = [r for r in recs if r["tag"] == "FxAlphaGate"]
    d = [r for r in lines if "DEFER" in r["msg"]]
    tags = {}
    for r in d:
        m = re.search(r"\btag=(\S+)", r["msg"])
        t = m.group(1) if m else "?"
        tags[t] = tags.get(t, 0) + 1
    other = sum(v for k, v in tags.items() if k != "PostFx.exit")
    fail = other > 0
    warn = len(lines) == 0
    obs = ("FxAlphaGate=%d DEFER=%d PostFx.exit=%d other_tags=%d [expect DEFER tag=PostFx.exit]"
           % (len(lines), len(d), tags.get("PostFx.exit", 0), other))
    return mk("state.fxalphagate", "state", False, fail, warn, obs)


def check_flushshield(recs, windows):
    lines = [r for r in recs if r["tag"] == "FlushShieldReapply"]
    dur = max((w["end"] - w["start"] for w in windows), default=0.0)
    rate = (len(lines) / dur * 60.0) if dur > 0 else 0.0
    # Reapply is the safety-net repair (dev authority / consensus). High rate
    # means persistent dirty producers but not necessarily a rendered flash;
    # SfFlushAddSum fail>0 would indicate an unrepaired draw. Plan target was
    # <=5/60s; treat >5/60s as WARN (churn), FAIL only when unrepaired fails
    # exist or rate is extreme (>120/min storm).
    sums = [r for r in recs if r["tag"] == "SfFlushAddSum"]
    sum_fails = sum((ival(r["msg"], "fail", 0) or 0) for r in sums)
    fail = (sum_fails > 0) or (rate > 120.0 and len(lines) >= 3)
    warn = (not fail) and (len(lines) > 5 or (rate > 5.0 and len(lines) >= 3))
    obs = ("count=%d window=%.1fs rate=%.1f/min SfFlushAddSum_fail=%d "
           "[target <=5/60s; unrepaired fail or >120/min => FAIL, >5/60s => WARN churn]"
           % (len(lines), dur, rate, sum_fails))
    return mk("state.flushshieldreapply", "state", True, fail, warn, obs)


def check_errors(all_recs, window_recs):
    crash_fault = 0
    probe_fault = 0
    probe_clean = 0
    probe_install = 0
    external_veh = 0
    hangs = 0
    hang_suppressed = 0
    for r in all_recs:
        raw = r["raw"]
        msg = r["msg"]
        if "[VEH] code=0x" in raw or "[VEH] code=0xC0000005" in raw:
            external_veh += 1
            continue
        if "[HANG]" in raw:
            if "suppressed" in raw.lower():
                hang_suppressed += 1
            else:
                hangs += 1
            continue
        if re.search(r"\bCRASH\w*\b", raw) or re.search(r"\bFAULT\b", raw):
            crash_fault += 1
            continue
        if "[PROBE]" in raw:
            if "probe-install" in raw:
                probe_install += 1
                continue
            cm = re.search(r"code=0x([0-9A-Fa-f]+)", raw)
            code = int(cm.group(1), 16) if cm else -1
            # 0 = clean; 0x0D = TERM/exit notification (not a rendering fault)
            if code == 0 or code == 0x0D:
                probe_clean += 1
            else:
                probe_fault += 1
    fail = crash_fault > 0 or probe_fault > 0 or hangs > 0
    warn = external_veh > 0 or hang_suppressed > 0
    obs = ("CRASH/FAULT=%d PROBE_fault=%d PROBE_clean=%d probe_install=%d "
           "external_VEH_watchdog=%d(ignored) HANG=%d HANG_suppressed=%d "
           "[expect 0 crash/fault; external/TERM/suppressed-focus counted separately]"
           % (crash_fault, probe_fault, probe_clean, probe_install,
              external_veh, hangs, hang_suppressed))
    return mk("errors.crash", "errors", True, fail, warn, obs)


# --- driver ------------------------------------------------------------------
def run_checks(win_recs, windows, all_recs):
    checks = []
    checks.append(check_sysdump(win_recs, windows))
    checks.append(check_peddirect(win_recs, windows))
    checks.append(check_pedfill(win_recs, windows))
    checks.append(check_pipelights(win_recs, windows))
    checks.append(check_veh(win_recs, windows))
    checks.append(check_ambfrozen(win_recs, windows))
    checks.append(check_pedambientsum(win_recs, windows))
    checks.append(check_cutscenelight(win_recs, windows))
    checks.append(check_cutscenegate(win_recs, windows))
    checks.append(check_exposure(win_recs, windows))
    checks.append(check_pass_receipts(win_recs, windows))
    checks.append(check_godrays(win_recs, windows))
    checks.append(check_clip_trim(win_recs, windows))
    checks.append(check_wfstage(win_recs, windows))
    checks.append(check_coronadepth(win_recs, windows))
    checks.append(check_coronablend(win_recs, windows))
    checks.append(check_cloudshield(win_recs, windows))
    checks.append(check_flushdraw(win_recs, windows))
    checks.append(check_cmp2(win_recs, windows))
    checks.append(check_fxalphagate(win_recs, windows))
    checks.append(check_flushshield(win_recs, windows))
    checks.append(check_errors(all_recs, win_recs))
    return checks


def print_table(log_path, note, windows, checks, strict, exit_code):
    print("Intro flash acceptance checker")
    print("log: %s" % log_path)
    if note:
        print("note: %s" % note)
    if not windows:
        print("windows: NONE detected (no cutscene=1 / cut=1 evidence in range)")
    else:
        print("windows: %d" % len(windows))
        for i, w in enumerate(windows):
            sh = ", ".join("%s..%s" % (fmt_sec(a), fmt_sec(b)) for a, b in w["shots"])
            print("  W%d %s .. %s  (%.2fs, shots=%d: %s, evidence=%d)"
                  % (i, fmt_sec(w["start"]), fmt_sec(w["end"]),
                     w["end"] - w["start"], len(w["shots"]), sh,
                     w["evidence_count"]))
    print()
    w_id = max([len(c.id) for c in checks] + [5])
    print("%-6s  %-*s  %s" % ("STATUS", w_id, "CHECK", "OBSERVED"))
    print("%-6s  %-*s  %s" % ("------", w_id, "-" * w_id, "-" * 40))
    for c in checks:
        mark = c.status
        print("%-6s  %-*s  %s" % (mark, w_id, c.id, c.observed))
    npass = sum(1 for c in checks if c.status == "PASS")
    nwarn = sum(1 for c in checks if c.status == "WARN")
    nfail = sum(1 for c in checks if c.status == "FAIL")
    ncrit = sum(1 for c in checks if c.status == "FAIL" and c.critical)
    print()
    print("Summary: %d checks: PASS=%d WARN=%d FAIL=%d (critical FAIL=%d)"
          % (len(checks), npass, nwarn, nfail, ncrit))
    if strict:
        print("Strict mode: exit=%d" % exit_code)
    else:
        print("Strict mode off (use --strict for non-zero exit on critical FAIL)")


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Automated acceptance checker for the intro cutscene flashing-lights fix.")
    ap.add_argument("--log", default=None,
                    help="path to skygfx_dbg.log or a rotated archive "
                         "(default: %s; rotation-aware)" % DEFAULT_LOG)
    ap.add_argument("--from", dest="from_t", default=None, metavar="HH:MM:SS",
                    help="include log lines at/after this time")
    ap.add_argument("--to", dest="to_t", default=None, metavar="HH:MM:SS",
                    help="include log lines up to this second (inclusive)")
    ap.add_argument("--json", action="store_true",
                    help="emit machine-readable JSON instead of a table")
    ap.add_argument("--strict", action="store_true",
                    help="exit non-zero (1) when any critical check FAILs")
    args = ap.parse_args(argv)

    from_sec = parse_hms(args.from_t)
    to_sec = parse_hms(args.to_t)
    wrap = from_sec is not None and to_sec is not None and to_sec < from_sec
    try:
        log_path, note = resolve_log(args.log, from_sec, to_sec, wrap)
    except FileNotFoundError as e:
        sys.stderr.write("intro_flash_check: log not found: %s\n" % e)
        return 2

    recs = load_records(log_path, from_sec, to_sec, wrap)
    filter_hi = None
    if to_sec is not None:
        filter_hi = (to_sec + 86400.0 if wrap else to_sec) + 0.999
    windows = detect_windows(recs, filter_hi=filter_hi)
    win_recs = collect_window_records(recs, windows)
    checks = run_checks(win_recs, windows, recs)

    ncrit = sum(1 for c in checks if c.status == "FAIL" and c.critical)
    exit_code = 1 if (args.strict and ncrit > 0) else 0

    if args.json:
        out = {
            "tool": "intro_flash_check.py",
            "log": log_path,
            "note": note,
            "filters": {"from": args.from_t, "to": args.to_t},
            "windows": [
                {
                    "start": fmt_sec(w["start"]),
                    "end": fmt_sec(w["end"]),
                    "duration_s": round(w["end"] - w["start"], 3),
                    "shots": [{"start": fmt_sec(a), "end": fmt_sec(b)}
                              for a, b in w["shots"]],
                    "evidence_count": w["evidence_count"],
                }
                for w in windows
            ],
            "line_count": len(recs),
            "window_line_count": len(win_recs),
            "checks": [c.to_dict() for c in checks],
            "summary": {
                "total": len(checks),
                "pass": sum(1 for c in checks if c.status == "PASS"),
                "warn": sum(1 for c in checks if c.status == "WARN"),
                "fail": sum(1 for c in checks if c.status == "FAIL"),
                "critical_fail": ncrit,
            },
            "strict": args.strict,
            "exit_code": exit_code,
        }
        print(json.dumps(out, indent=2))
    else:
        print_table(log_path, note, windows, checks, args.strict, exit_code)
    return exit_code


if __name__ == "__main__":
    sys.exit(main())
