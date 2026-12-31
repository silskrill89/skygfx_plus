#!/usr/bin/env python3
"""Live ShareX screenshot <-> skygfx_dbg.log correlator.

Watches new gta_sa_* screenshots, computes image stats/region deltas,
correlates each shot with log receipts in a time window, and writes a
Markdown report + JSONL. Read-only on game/log inputs.

Examples:
  python tools/live_correlate.py --once --since-minutes 30
  python tools/live_correlate.py --watch
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import math
import os
import re
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

# Optional deps (Pillow + numpy). Degrade gracefully.
try:
    from PIL import Image, ImageDraw, ImageFont  # type: ignore
except Exception:  # pragma: no cover
    Image = None  # type: ignore
    ImageDraw = None  # type: ignore
    ImageFont = None  # type: ignore

try:
    import numpy as np  # type: ignore
except Exception:  # pragma: no cover
    np = None  # type: ignore

LOG_RE = re.compile(
    r"^\[(?P<h>\d{2}):(?P<m>\d{2}):(?P<s>\d{2})\.(?P<ms>\d{3})\]\s+"
    r"\[(?P<level>[^\]]+)\]\s+(?P<rest>.*)$"
)
SESSION_RE = re.compile(
    r"\[SESSION\]\s+===\s+skygfx run\s+(?P<date>\d{4}-\d{2}-\d{2})\s+"
    r"(?P<h>\d{2}):(?P<m>\d{2}):(?P<s>\d{2})\s+pid=(?P<pid>\d+)"
)
TAG_RE = re.compile(r"\[([A-Za-z0-9_\-]+)\]")
KV_RE = re.compile(r"(?P<k>[A-Za-z_][A-Za-z0-9_.-]*)=(?P<v>[^\s,\)\]]+)")

# Subsystems to surface in "latest known state" (order matters).
STATE_TAGS = [
    "SESSION", "Preset", "Config", "WxHour", "PBR-Ambient", "VehAmbient",
    "PedAmb", "PedAmbientSum", "PedTex", "PedMultiMat", "PED", "PedShader",
    "InteriorSun", "PedLight", "CutsceneLight", "ShadowState", "DecalFix",
    "DecalState", "Tonemap", "Tonemap-L1", "ColourFilter_Modern", "IVGrade",
    "DrawIVGrade", "WfStage", "BloomInfo", "PF", "PostFX", "PostFX-REPORT",
    "VehRefl", "VehGlassRefl", "VehGlass2", "WaterDraw", "water", "Water",
    "NativeMenu", "UISkin", "Race", "EnvMap", "CamSwap", "SkyRT", "NeoRender",
    "MirrorPass", "SunBasis", "PipeLights", "ShaderHygiene",
]

DEFAULT_WINDOW_MS = 1500
DEFAULT_POLL = 2.0
MAX_TABLE_ROWS = 40
MAX_EVENTS = 30
MAX_CHANGED = 12
MAX_STATE_CHARS = 220


def eprint(msg: str) -> None:
    print(msg, file=sys.stderr)


def now_local() -> dt.datetime:
    return dt.datetime.now()


def safe_float(v: Any, default: float = 0.0) -> float:
    try:
        return float(v)
    except Exception:
        return default


def parse_log_ts_seconds(h: str, m: str, s: str, ms: str) -> float:
    return int(h) * 3600 + int(m) * 60 + int(s) + int(ms) / 1000.0


def fmt_hms(sec: float) -> str:
    if sec < 0:
        sec = 0
    sec = sec % (24 * 3600)
    h = int(sec // 3600)
    m = int((sec % 3600) // 60)
    s = sec % 60
    return f"{h:02d}:{m:02d}:{s:06.3f}"


def screenshot_time(path: Path) -> dt.datetime:
    return dt.datetime.fromtimestamp(path.stat().st_mtime)


def screenshot_wall_seconds(path: Path) -> float:
    t = screenshot_time(path)
    return t.hour * 3600 + t.minute * 60 + t.second + t.microsecond / 1_000_000


def is_gta_screenshot(path: Path) -> bool:
    n = path.name.lower()
    return n.startswith("gta_sa_") and n.rsplit(".", 1)[-1] in {"jpg", "jpeg", "png"}


def pick_newest_screens_dir(root: Path) -> Path:
    candidates = []
    if not root.exists():
        return root
    for p in root.iterdir():
        if p.is_dir() and re.fullmatch(r"\d{4}-\d{2}", p.name):
            candidates.append(p)
    if not candidates:
        # fallback: any dir
        candidates = [p for p in root.iterdir() if p.is_dir()]
    if not candidates:
        return root
    return sorted(candidates, key=lambda p: p.name)[-1]


def parse_kv(text: str) -> dict[str, str]:
    out: dict[str, str] = {}
    for m in KV_RE.finditer(text):
        k = m.group("k")
        v = m.group("v").rstrip(".,;")
        # keep first occurrence? no, last wins (more specific)
        out[k] = v
    return out


def parse_numeric_map(kv: dict[str, str]) -> dict[str, float]:
    out: dict[str, float] = {}
    for k, v in kv.items():
        # simple numeric token (int/float/hex like 0x.. ignored except parseable)
        if re.fullmatch(r"[-+]?\d+(?:\.\d+)?", v):
            try:
                out[k] = float(v)
            except Exception:
                pass
    return out


@dataclass
class LogEntry:
    ts: float  # seconds since midnight
    level: str
    tag: str
    text: str
    raw: str
    kv: dict[str, str]
    line_no: int


class LogTail:
    def __init__(self, path: Path):
        self.path = path
        self.offset = 0
        self.lines: list[LogEntry] = []
        self.tag_latest: dict[str, LogEntry] = {}
        self.session_date: str | None = None
        self.session_pid: str | None = None
        self.session_header: str | None = None
        self._line_no = 0
        self._mtime_ns: int | None = None
        self._size: int | None = None

    def reset(self) -> None:
        self.offset = 0
        self.lines.clear()
        self.tag_latest.clear()
        self.session_date = None
        self.session_pid = None
        self.session_header = None
        self._line_no = 0
        self._mtime_ns = None
        self._size = None

    def _stat_sig(self) -> tuple[int, int] | None:
        try:
            st = self.path.stat()
            return (st.st_size, st.st_mtime_ns)
        except Exception:
            return None

    def poll(self) -> int:
        """Read new bytes. Returns number of parsed log entries added."""
        if not self.path.exists():
            return 0
        try:
            st = self.path.stat()
        except Exception:
            return 0
        size = st.st_size
        # Rotation/truncation detection
        if self._size is not None and size < self.offset:
            self.reset()
        self._size = size
        self._mtime_ns = st.st_mtime_ns
        if size == self.offset:
            return 0
        added = 0
        try:
            with self.path.open("r", encoding="utf-8", errors="replace") as f:
                # determine if offset is at a line boundary
                drop_partial = False
                if self.offset != 0:
                    f.seek(max(0, self.offset - 1))
                    prev = f.read(1)
                    drop_partial = prev not in ("\n", "\r", "")
                f.seek(self.offset)
                data = f.read()
                new_offset = f.tell()
        except Exception:
            return 0
        if not data:
            self.offset = new_offset
            return 0
        # If offset was mid-line, drop the partial fragment up to next newline.
        if self.offset != 0 and drop_partial:
            nl = data.find("\n")
            if nl == -1:
                # no full line yet; don't advance offset
                return 0
            data = data[nl + 1:]
        self.offset = new_offset
        for raw_line in data.splitlines():
            self._line_no += 1
            entry = self._parse_line(raw_line, self._line_no)
            if entry is None:
                continue
            # Session header => rotation/new run marker.
            m = SESSION_RE.search(entry.text)
            if m:
                # New session header: reset state but keep this entry as first.
                # (If this is the first header at start, reset is harmless.)
                new_date = m.group("date")
                new_pid = m.group("pid")
                # Reset only when it looks like a different session than current
                if self.session_header is not None and (self.session_date != new_date or self.session_pid != new_pid or entry.ts < (self.lines[-1].ts if self.lines else -1)):
                    self.lines.clear()
                    self.tag_latest.clear()
                self.session_date = new_date
                self.session_pid = new_pid
                self.session_header = entry.raw.strip()
            self.lines.append(entry)
            self.tag_latest[entry.tag] = entry
            added += 1
        return added

    def _parse_line(self, line: str, line_no: int) -> LogEntry | None:
        m = LOG_RE.match(line)
        if not m:
            return None
        ts = parse_log_ts_seconds(m.group("h"), m.group("m"), m.group("s"), m.group("ms"))
        level = m.group("level").strip()
        rest = m.group("rest")
        # Extract first [...] tag after " - " or anywhere in rest.
        # rest usually looks like ":0 () - [Tag] ..." or "file:line Func() - [Tag] ..."
        tag = "misc"
        # Prefer tag after " - "
        after_dash = rest
        dash_idx = rest.find(" - ")
        if dash_idx != -1:
            after_dash = rest[dash_idx + 3:]
        tm = TAG_RE.search(after_dash)
        if tm:
            tag = tm.group(1)
        else:
            tm2 = TAG_RE.search(rest)
            if tm2:
                tag = tm2.group(1)
        text = after_dash.strip() if dash_idx != -1 else rest.strip()
        kv = parse_kv(text)
        return LogEntry(ts=ts, level=level, tag=tag, text=text, raw=line, kv=kv, line_no=line_no)

    def window(self, center_sec: float, before_ms: int, after_ms: int) -> list[LogEntry]:
        if not self.lines:
            return []
        lo_t = center_sec - before_ms / 1000.0
        hi_t = center_sec + after_ms / 1000.0
        # binary search
        lo, hi = 0, len(self.lines)
        while lo < hi:
            mid = (lo + hi) // 2
            if self.lines[mid].ts < lo_t:
                lo = mid + 1
            else:
                hi = mid
        i0 = lo
        lo, hi = i0, len(self.lines)
        while lo < hi:
            mid = (lo + hi) // 2
            if self.lines[mid].ts <= hi_t:
                lo = mid + 1
            else:
                hi = mid
        i1 = lo
        return self.lines[i0:i1]

    def latest_before(self, center_sec: float, after_ms: int) -> dict[str, LogEntry]:
        # latest per tag with ts <= center+after
        cutoff = center_sec + after_ms / 1000.0
        out: dict[str, LogEntry] = {}
        for e in self.lines:
            if e.ts <= cutoff:
                out[e.tag] = e
            else:
                # lines are in chronological order within session
                # but be safe: don't break hard if slight disorder
                pass
        return out


def _to_float(v: str) -> float | None:
    if re.fullmatch(r"[-+]?\d+(?:\.\d+)?", v):
        try:
            return float(v)
        except Exception:
            return None
    return None


def extract_changed(prev: dict[str, dict[str, str]], cur: dict[str, dict[str, str]], limit: int = MAX_CHANGED) -> list[dict[str, Any]]:
    changes: list[dict[str, Any]] = []
    keys = set(prev) | set(cur)
    for tag in sorted(keys):
        p = prev.get(tag, {})
        c = cur.get(tag, {})
        if not c and p:
            continue
        if not p and c:
            # new tag appeared
            # show a couple of numeric keys
            sample = {k: c[k] for k in list(c.keys())[:4]}
            changes.append({"tag": tag, "kind": "new", "sample": sample})
            continue
        # compare numeric keys
        diffs = []
        for k in sorted(set(p) | set(c)):
            pv = _to_float(p.get(k, ""))
            cv = _to_float(c.get(k, ""))
            if pv is None or cv is None:
                continue
            if abs(pv - cv) > 1e-6:
                diffs.append({"k": k, "from": pv, "to": cv, "delta": cv - pv})
        # also detect non-numeric change in small key sets
        text_change = None
        if not diffs:
            # compare a compact signature of important stringy keys
            sig_keys = [k for k in c.keys() if k in ("reason", "active", "name", "filter", "pipeline", "mode", "applied")]
            if sig_keys:
                sp = {k: p.get(k) for k in sig_keys}
                sc = {k: c.get(k) for k in sig_keys}
                if sp != sc and sc:
                    text_change = sc
        if diffs:
            # sort by magnitude
            diffs.sort(key=lambda d: abs(d["delta"]), reverse=True)
            changes.append({"tag": tag, "kind": "delta", "diffs": diffs[:4]})
        elif text_change:
            changes.append({"tag": tag, "kind": "text", "to": text_change})
    # prioritize known interesting tags
    priority = {t: i for i, t in enumerate([
        "Tonemap", "ColourFilter_Modern", "IVGrade", "DrawIVGrade", "PBR-Ambient",
        "PedAmbientSum", "PedAmb", "VehAmbient", "VehRefl", "VehGlassRefl", "WxHour",
        "PostFX-REPORT", "PostFX", "WfStage", "SkyRT", "EnvMap", "water", "WaterDraw",
        "ShadowState", "InteriorSun", "SunBasis", "PipeLights",
    ])}
    changes.sort(key=lambda c: (priority.get(c["tag"], 999), 0 if c["kind"] == "delta" else 1, c["tag"]))
    return changes[:limit]


def collect_state(entries: list[LogEntry]) -> dict[str, dict[str, str]]:
    """Latest kv map per tag from entries (chronological)."""
    out: dict[str, dict[str, str]] = {}
    for e in entries:
        if e.kv:
            out[e.tag] = e.kv
        else:
            # keep a marker so presence is known
            out.setdefault(e.tag, {"_text": e.text[:120]})
    return out


def collect_state_full(entries: list[LogEntry]) -> dict[str, LogEntry]:
    out: dict[str, LogEntry] = {}
    for e in entries:
        out[e.tag] = e
    return out


def _require_image_deps() -> None:
    if Image is None or np is None:
        raise RuntimeError(
            "Pillow and numpy are required for image analysis. "
            "Install with: pip install pillow numpy"
        )


def _luma(arr: "np.ndarray") -> "np.ndarray":
    # arr float32 RGB
    return 0.2126 * arr[..., 0] + 0.7152 * arr[..., 1] + 0.0722 * arr[..., 2]


def _stats(arr: "np.ndarray") -> dict[str, float]:
    # arr is HxWx3 uint8 or float
    if arr.size == 0:
        return {"mean_r": 0, "mean_g": 0, "mean_b": 0, "luma_mean": 0, "luma_p50": 0, "luma_p95": 0, "luma_p99": 0, "luma_std": 0, "sat_mean": 0}
    a = arr.astype(np.float32)
    lum = _luma(a)
    mean_rgb = a.reshape(-1, 3).mean(axis=0)
    # saturation: (max-min)/max (avoid div0)
    mx = a.max(axis=2)
    mn = a.min(axis=2)
    with np.errstate(invalid='ignore', divide='ignore'):
        sat = np.where(mx > 0, (mx - mn) / np.where(mx > 0, mx, 1.0), 0.0)
    return {
        "mean_r": float(mean_rgb[0]),
        "mean_g": float(mean_rgb[1]),
        "mean_b": float(mean_rgb[2]),
        "luma_mean": float(lum.mean()),
        "luma_p50": float(np.percentile(lum, 50)),
        "luma_p95": float(np.percentile(lum, 95)),
        "luma_p99": float(np.percentile(lum, 99)),
        "luma_std": float(lum.std()),
        "sat_mean": float(sat.mean()),
    }


def _crop_frac(arr: "np.ndarray", x0: float, x1: float, y0: float, y1: float) -> "np.ndarray":
    h, w = arr.shape[:2]
    xa = max(0, min(w, int(w * x0)))
    xb = max(0, min(w, int(w * x1)))
    ya = max(0, min(h, int(h * y0)))
    yb = max(0, min(h, int(h * y1)))
    if xb <= xa or yb <= ya:
        return arr[0:0, 0:0]
    return arr[ya:yb, xa:xb]


def analyze_image(path: Path) -> dict[str, Any]:
    _require_image_deps()
    with Image.open(path) as im:
        im = im.convert("RGB")
        arr = np.asarray(im)
    h, w = arr.shape[:2]
    regions_def = {
        "sky": (0.0, 1.0, 0.0, 0.25),
        "center": (0.25, 0.75, 0.25, 0.75),
        "gameplay": (0.0, 1.0, 0.25, 0.75),
        "cj_box": (0.43, 0.57, 0.42, 0.95),
        "hud_tl": (0.0, 0.25, 0.0, 0.12),
        "hud_br": (0.75, 1.0, 0.88, 1.0),
        "left_third": (0.0, 0.33, 0.25, 0.75),
        "right_third": (0.66, 1.0, 0.25, 0.75),
    }
    regions: dict[str, Any] = {}
    for name, (x0, x1, y0, y1) in regions_def.items():
        regions[name] = _stats(_crop_frac(arr, x0, x1, y0, y1))
        regions[name]["box_frac"] = [x0, x1, y0, y1]
    global_stats = _stats(arr)
    # extra: sky gradient (top vs bottom of sky strip)
    sky_top = _stats(_crop_frac(arr, 0.0, 1.0, 0.0, 0.10))
    sky_horizon = _stats(_crop_frac(arr, 0.0, 1.0, 0.18, 0.25))
    regions["sky_top"] = sky_top
    regions["sky_horizon"] = sky_horizon
    return {
        "w": w,
        "h": h,
        "stats": global_stats,
        "regions": regions,
    }


def _ratio(a: float, b: float) -> float:
    lo = min(a, b)
    hi = max(a, b)
    if lo <= 1e-6:
        return float('inf') if hi > 1e-6 else 1.0
    return hi / lo


def compare_shots(cur: dict[str, Any], prev: dict[str, Any], dt_sec: float) -> dict[str, Any]:
    cs = cur["stats"]
    ps = prev["stats"]
    cr = cur["regions"]
    pr = prev["regions"]

    def d(key: str, a: dict[str, float], b: dict[str, float]) -> float:
        return float(a.get(key, 0.0) - b.get(key, 0.0))

    out: dict[str, Any] = {
        "dt_sec": dt_sec,
        "global_luma_delta": d("luma_mean", cs, ps),
        "global_luma_ratio": _ratio(cs.get("luma_mean", 0.0), ps.get("luma_mean", 0.0)),
        "cj_luma_delta": d("luma_mean", cr["cj_box"], pr["cj_box"]),
        "cj_luma_ratio": _ratio(cr["cj_box"].get("luma_mean", 0.0), pr["cj_box"].get("luma_mean", 0.0)),
        "center_luma_delta": d("luma_mean", cr["center"], pr["center"]),
        "center_luma_ratio": _ratio(cr["center"].get("luma_mean", 0.0), pr["center"].get("luma_mean", 0.0)),
        "sky_luma_delta": d("luma_mean", cr["sky"], pr["sky"]),
        "sky_luma_ratio": _ratio(cr["sky"].get("luma_mean", 0.0), pr["sky"].get("luma_mean", 0.0)),
        "gameplay_luma_delta": d("luma_mean", cr["gameplay"], pr["gameplay"]),
    }
    return out


def detect_flags(cur: dict[str, Any], prev: dict[str, Any] | None, cmp: dict[str, Any] | None) -> list[str]:
    flags: list[str] = []
    if prev is None or cmp is None:
        return flags
    cj_ratio = cmp["cj_luma_ratio"]
    cj_delta = abs(cmp["cj_luma_delta"])
    center_delta = abs(cmp["center_luma_delta"])
    sky_delta = abs(cmp["sky_luma_delta"])
    gameplay_delta = abs(cmp["gameplay_luma_delta"])
    global_ratio = cmp["global_luma_ratio"]
    global_delta = abs(cmp["global_luma_delta"])

    # FLICKER: CJ-box mean brightness ratio >= 1.20 or delta >= 10 while non-CJ center/sky delta < 4
    non_cj_stable = (center_delta < 4.0 and sky_delta < 4.0)
    if (cj_ratio >= 1.20 or cj_delta >= 10.0) and non_cj_stable:
        flags.append(f"FLICKER_CJ ratio={cj_ratio:.3f} dCJ={cmp['cj_luma_delta']:+.2f} dCenter={cmp['center_luma_delta']:+.2f} dSky={cmp['sky_luma_delta']:+.2f}")
    # Generic global jump
    if global_ratio >= 1.10 or global_delta >= 10.0:
        flags.append(f"GLOBAL_JUMP ratio={global_ratio:.3f} dGlobal={cmp['global_luma_delta']:+.2f}")
    # Gameplay jump but not CJ-only
    if (abs(gameplay_delta) >= 8.0 or cmp["gameplay_luma_delta"] == cmp["gameplay_luma_delta"] and _ratio(cur["regions"]["gameplay"]["luma_mean"], prev["regions"]["gameplay"]["luma_mean"]) >= 1.10) and not any(f.startswith("FLICKER_CJ") for f in flags):
        if non_cj_stable is False and global_ratio >= 1.10:
            flags.append(f"GAMEPLAY_JUMP dGameplay={cmp['gameplay_luma_delta']:+.2f}")
    # Brightness/contrast proxy
    cur_std = cur["stats"].get("luma_std", 0.0)
    prev_std = prev["stats"].get("luma_std", 0.0)
    std_ratio = _ratio(cur_std, prev_std)
    if std_ratio >= 1.15 and abs(cur_std - prev_std) >= 2.0:
        flags.append(f"CONTRAST_SHIFT ratio={std_ratio:.3f} dStd={cur_std-prev_std:+.2f}")
    return flags


AMBIENT_TAGS = {"PBR-Ambient", "PedAmbientSum", "PedAmb", "VehAmbient"}
GRADE_TAGS = {"Tonemap", "Tonemap-L1", "ColourFilter_Modern", "IVGrade", "DrawIVGrade", "WxHour"}


def correlate(flags: list[str], changed: list[dict[str, Any]], window_entries: list[LogEntry], state: dict[str, LogEntry]) -> list[str]:
    notes: list[str] = []
    changed_tags = {c["tag"] for c in changed}
    has_flicker = any(f.startswith("FLICKER_CJ") for f in flags)
    has_jump = any(f.startswith("GLOBAL_JUMP") or f.startswith("GAMEPLAY_JUMP") or f.startswith("CONTRAST_SHIFT") for f in flags)
    ambient_changed = bool(changed_tags & AMBIENT_TAGS)
    grade_changed = bool(changed_tags & GRADE_TAGS)

    if has_flicker and not ambient_changed:
        notes.append("CJ flicker with ambient unchanged -> suspect ped lighting/draw path or material/state (not ambient).")
    if has_flicker and ambient_changed:
        notes.append("CJ flicker with ambient changed -> ambient/light state may explain brightness delta.")
    if has_jump and grade_changed:
        g = sorted(changed_tags & GRADE_TAGS)
        notes.append(f"Brightness/contrast jump coincides with grade/exposure/weather change: {', '.join(g)}.")
    if has_jump and not grade_changed:
        notes.append("Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.")

    # VehRefl envBound=0
    veh = state.get("VehRefl")
    if veh:
        env_bound = veh.kv.get("envBound")
        if env_bound in {"0", "0.0"} and (has_jump or has_flicker):
            notes.append("VehRefl envBound=0 in window -> reflection missing/boundary issue possible.")

    # fault lines
    for e in window_entries:
        up = e.raw.upper()
        if "FAULT" in up or " AV " in up or "CRASH" in up or e.level.upper().startswith("ERROR"):
            notes.append(f"Log anomaly: [{e.tag}] {e.text[:140]}")
            if len(notes) > 12:
                break

    # session/preset hints
    if "SESSION" in changed_tags:
        notes.append("Session header seen in window (log rotation/new run).")
    return notes[:12]


def summarize_window(entries: list[LogEntry]) -> dict[str, Any]:
    tags: dict[str, int] = {}
    for e in entries:
        tags[e.tag] = tags.get(e.tag, 0) + 1
    top = sorted(tags.items(), key=lambda kv: (-kv[1], kv[0]))[:10]
    return {
        "lines": len(entries),
        "top_tags": [{"tag": k, "n": v} for k, v in top],
    }


def load_processed(jsonl_path: Path) -> set[str]:
    seen: set[str] = set()
    if not jsonl_path.exists():
        return seen
    try:
        with jsonl_path.open("r", encoding="utf-8", errors="replace") as f:
            for line in f:
                line = line.strip()
                if not line:
                    continue
                try:
                    obj = json.loads(line)
                    p = obj.get("file")
                    if isinstance(p, str):
                        seen.add(os.path.normcase(os.path.normpath(p)))
                except Exception:
                    continue
    except Exception:
        return seen
    return seen


def _json_sanitize(obj: Any) -> Any:
    if isinstance(obj, float):
        if math.isnan(obj) or math.isinf(obj):
            return None
        return obj
    if np is not None:
        if isinstance(obj, np.integer):
            return int(obj)
        if isinstance(obj, np.floating):
            v = float(obj)
            if math.isnan(v) or math.isinf(v):
                return None
            return v
        if isinstance(obj, np.ndarray):
            return [_json_sanitize(v) for v in obj.tolist()]
    if isinstance(obj, dict):
        return {str(k): _json_sanitize(v) for k, v in obj.items()}
    if isinstance(obj, (list, tuple)):
        return [_json_sanitize(v) for v in obj]
    if isinstance(obj, (dt.datetime, dt.date)):
        return obj.isoformat()
    if isinstance(obj, Path):
        return str(obj)
    return obj


def append_jsonl(jsonl_path: Path, record: dict[str, Any]) -> None:
    jsonl_path.parent.mkdir(parents=True, exist_ok=True)
    safe = _json_sanitize(record)
    with jsonl_path.open("a", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(safe, ensure_ascii=False) + "\n")


def atomic_write_text(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(path.suffix + ".tmp")
    with tmp.open("w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    os.replace(tmp, path)


def fmt_num(v: Any, nd: int = 2) -> str:
    if isinstance(v, (int, float)):
        if isinstance(v, float) and (math.isinf(v) or math.isnan(v)):
            return str(v)
        return f"{v:.{nd}f}"
    return str(v)


def short(s: str, n: int = MAX_STATE_CHARS) -> str:
    s = s.replace("\n", " ").strip()
    return s if len(s) <= n else s[: n - 3] + "..."


def latest_state_lines(state: dict[str, LogEntry]) -> list[str]:
    lines: list[str] = []
    # ordered tags first
    seen = set()
    for tag in STATE_TAGS:
        if tag in state:
            e = state[tag]
            lines.append(f"- `{tag}`: {short(e.text)}")
            seen.add(tag)
    # then a few others (non-noisy) excluding very frequent building spam
    skip = {"PBRBuilding", "misc"}
    rest = [(t, e) for t, e in state.items() if t not in seen and t not in skip]
    rest.sort(key=lambda kv: kv[1].ts, reverse=True)
    for t, e in rest[:15]:
        lines.append(f"- `{t}`: {short(e.text)}")
    return lines[:60]


def render_report(
    *,
    out_path: Path,
    shots: list[dict[str, Any]],
    latest_state: dict[str, LogEntry],
    config: dict[str, Any],
    events: list[dict[str, Any]],
) -> None:
    now = now_local().strftime("%Y-%m-%d %H:%M:%S")
    lines: list[str] = []
    lines.append("# Live capture correlation report")
    lines.append("")
    lines.append(f"Updated: {now}")
    lines.append("")
    lines.append("## Run config")
    lines.append("")
    for k, v in config.items():
        lines.append(f"- {k}: `{v}`")
    lines.append("")
    # Latest shot
    lines.append("## Latest shot")
    lines.append("")
    if shots:
        s = shots[-1]
        lines.append(f"- time: `{s['time']}`")
        lines.append(f"- file: `{s['file']}`")
        lines.append(f"- luma mean/p50/p95/p99: `{fmt_num(s['stats']['luma_mean'])}` / `{fmt_num(s['stats']['luma_p50'])}` / `{fmt_num(s['stats']['luma_p95'])}` / `{fmt_num(s['stats']['luma_p99'])}`")
        cj = s["regions"]["cj_box"]
        cen = s["regions"]["center"]
        sky = s["regions"]["sky"]
        lines.append(f"- CJ box mean luma: `{fmt_num(cj['luma_mean'])}` (center `{fmt_num(cen['luma_mean'])}`, sky `{fmt_num(sky['luma_mean'])}`)")
        if s.get("prev"):
            p = s["prev"]
            lines.append(f"- delta vs prev ({fmt_num(p['dt_sec'],2)}s): global {p['global_luma_delta']:+.2f} (r={fmt_num(p['global_luma_ratio'],3)}), CJ {p['cj_luma_delta']:+.2f} (r={fmt_num(p['cj_luma_ratio'],3)}), center {p['center_luma_delta']:+.2f}, sky {p['sky_luma_delta']:+.2f}")
        if s.get("flags"):
            lines.append(f"- flags: {'; '.join(s['flags'])}")
        if s.get("correlation_notes"):
            lines.append("- correlation:")
            for n in s["correlation_notes"]:
                lines.append(f"  - {n}")
        if s.get("changed"):
            lines.append("- changed tags:")
            for c in s["changed"][:8]:
                lines.append(f"  - {format_change(c)}")
    else:
        lines.append("- No screenshots processed yet.")
    lines.append("")

    # Table
    lines.append(f"## Screenshots (last {MAX_TABLE_ROWS})")
    lines.append("")
    lines.append("| time | file | luma mean/p99 | CJ mean | dCJ | dCenter | flags | top correlated changes |")
    lines.append("|---|---|---:|---:|---:|---:|---|---|")
    for s in shots[-MAX_TABLE_ROWS:]:
        prev = s.get("prev") or {}
        dcj = prev.get("cj_luma_delta")
        dcen = prev.get("center_luma_delta")
        flags = "; ".join(s.get("flags", [])) or ""
        changes = "; ".join(format_change(c) for c in s.get("changed", [])[:3])
        lines.append(
            "| {time} | {file} | {lm}/{lp99} | {cj} | {dcj} | {dcen} | {flags} | {chg} |".format(
                time=s["time"],
                file=s["file_name"],
                lm=fmt_num(s["stats"]["luma_mean"], 2),
                lp99=fmt_num(s["stats"]["luma_p99"], 2),
                cj=fmt_num(s["regions"]["cj_box"]["luma_mean"], 2),
                dcj=fmt_num(dcj, 2) if isinstance(dcj, (int, float)) else "",
                dcen=fmt_num(dcen, 2) if isinstance(dcen, (int, float)) else "",
                flags=flags.replace("|", "/"),
                chg=changes.replace("|", "/"),
            )
        )
    lines.append("")

    # Latest known state
    lines.append("## Latest known state per subsystem")
    lines.append("")
    st_lines = latest_state_lines(latest_state)
    if st_lines:
        lines.extend(st_lines)
    else:
        lines.append("- (no log state parsed)")
    lines.append("")

    # Flagged events
    lines.append(f"## Flagged events (last {MAX_EVENTS})")
    lines.append("")
    ev = events[-MAX_EVENTS:]
    if ev:
        for e in ev:
            lines.append(f"- `{e['time']}` `{e['file_name']}`: {e['flag']}")
            if e.get("note"):
                lines.append(f"  - note: {e['note']}")
    else:
        lines.append("- None.")
    lines.append("")

    # Flicker candidates
    lines.append("## Flicker candidates")
    lines.append("")
    flickers = []
    for s in shots:
        for f in s.get("flags", []):
            if f.startswith("FLICKER_CJ"):
                flickers.append((s, f))
    if flickers:
        for s, f in flickers[-MAX_EVENTS:]:
            prev = s.get("prev") or {}
            lines.append(
                f"- `{s['time']}` `{s['file_name']}`: {f} (CJ mean {fmt_num(s['regions']['cj_box']['luma_mean'])}, global {fmt_num(s['stats']['luma_mean'])}, dt {fmt_num(prev.get('dt_sec', 0.0),2)}s)"
            )
    else:
        lines.append("- None detected.")
    lines.append("")

    # Notes
    lines.append("## Notes")
    lines.append("")
    lines.append("- CJ/player box is a fixed fractional ROI (x 0.43..0.57, y 0.42..0.95); verify against the burst screenshots if camera/player framing changes.")
    lines.append("- Log correlation uses a time window around screenshot mtime; throttled tags are surfaced via latest-known-state cache.")
    lines.append("- When in-ASI `[SysDump]` lines are present, this tool will capture them in the correlated window/state automatically (no code change needed).")
    lines.append("")

    atomic_write_text(out_path, "\n".join(lines) + "\n")


def format_change(c: dict[str, Any]) -> str:
    tag = c.get("tag", "?")
    kind = c.get("kind")
    if kind == "delta":
        diffs = c.get("diffs", [])
        parts = []
        for d in diffs[:3]:
            parts.append(f"{d['k']}:{fmt_num(d['from'],2)}->{fmt_num(d['to'],2)}")
        return f"{tag}({', '.join(parts)})"
    if kind == "text":
        to = c.get("to", {})
        inner = ",".join(f"{k}={v}" for k, v in list(to.items())[:3])
        return f"{tag}({inner})"
    if kind == "new":
        sample = c.get("sample", {})
        inner = ",".join(f"{k}={v}" for k, v in list(sample.items())[:3])
        return f"{tag} new({inner})"
    return f"{tag}:{kind}"


def make_contact_sheet(shots: list[dict[str, Any]], out_path: Path, max_items: int = 12, thumb_w: int = 480) -> None:
    if Image is None or ImageDraw is None:
        return
    items = shots[-max_items:]
    if not items:
        return
    thumbs = []
    labels = []
    for s in items:
        p = Path(s["file"])
        try:
            with Image.open(p) as im:
                im = im.convert("RGB")
                w, h = im.size
                scale = thumb_w / max(1, w)
                th = max(1, int(h * scale))
                im = im.resize((thumb_w, th), Image.Resampling.LANCZOS if hasattr(Image, "Resampling") else Image.LANCZOS)
                thumbs.append(im.copy())
        except Exception:
            # placeholder
            im = Image.new("RGB", (thumb_w, int(thumb_w * 9 / 16)), (40, 40, 40))
            thumbs.append(im)
        labels.append(
            f"{s['time']} {s['file_name']}  L={fmt_num(s['stats']['luma_mean'],1)} CJ={fmt_num(s['regions']['cj_box']['luma_mean'],1)}"
        )
    cols = 4 if len(thumbs) > 4 else len(thumbs)
    rows = (len(thumbs) + cols - 1) // cols
    label_h = 28
    # normalize row heights per row? simpler: use each thumb's height and pad
    max_h = max(t.size[1] for t in thumbs)
    sheet_w = cols * thumb_w
    sheet_h = rows * (max_h + label_h)
    sheet = Image.new("RGB", (sheet_w, sheet_h), (20, 20, 20))
    draw = ImageDraw.Draw(sheet)
    try:
        font = ImageFont.load_default()
    except Exception:
        font = None
    for idx, (im, label) in enumerate(zip(thumbs, labels)):
        r = idx // cols
        c = idx % cols
        x = c * thumb_w
        y = r * (max_h + label_h)
        # center vertically in slot
        y_img = y + (max_h - im.size[1]) // 2
        sheet.paste(im, (x, y_img))
        # label bg
        draw.rectangle([x, y + max_h, x + thumb_w, y + max_h + label_h], fill=(0, 0, 0))
        draw.text((x + 4, y + max_h + 6), label[:90], fill=(255, 220, 120), font=font)
        # flag mark
        s = items[idx]
        if s.get("flags"):
            draw.rectangle([x, y_img, x + 8, y_img + 8], fill=(255, 60, 60))
    out_path.parent.mkdir(parents=True, exist_ok=True)
    tmp = out_path.with_suffix(".tmp.jpg")
    sheet.save(tmp, format="JPEG", quality=88)
    os.replace(tmp, out_path)


def collect_screenshots(screens_dir: Path, since_minutes: float | None, all_shots: bool) -> list[Path]:
    if not screens_dir.exists():
        return []
    shots = [p for p in screens_dir.iterdir() if p.is_file() and is_gta_screenshot(p)]
    if not all_shots and since_minutes is not None:
        cutoff = now_local() - dt.timedelta(minutes=since_minutes)
        shots = [p for p in shots if screenshot_time(p) >= cutoff]
    shots.sort(key=lambda p: (p.stat().st_mtime_ns, p.name.lower()))
    return shots


def build_config(args: argparse.Namespace, screens_dir: Path, log_path: Path) -> dict[str, Any]:
    cfg: dict[str, Any] = {
        "screens_dir": str(screens_dir),
        "log": str(log_path),
        "window_before_ms": args.window_before_ms,
        "window_after_ms": args.window_after_ms,
        "out_dir": str(args.out_dir),
        "report": str(args.report),
        "jsonl": str(args.jsonl),
        "mode": "watch" if args.watch else "once",
    }
    # deployed ASI info
    asi = Path(r"E:\games\gtasa_skygfx_plus\skygfx.asi")
    try:
        st = asi.stat()
        cfg["asi_path"] = str(asi)
        cfg["asi_size"] = st.st_size
        cfg["asi_mtime"] = dt.datetime.fromtimestamp(st.st_mtime).strftime("%Y-%m-%d %H:%M:%S")
    except Exception as ex:
        cfg["asi_path"] = str(asi)
        cfg["asi_error"] = str(ex)
    try:
        lst = log_path.stat()
        cfg["log_size"] = lst.st_size
        cfg["log_mtime"] = dt.datetime.fromtimestamp(lst.st_mtime).strftime("%Y-%m-%d %H:%M:%S")
    except Exception:
        pass
    return cfg


def bisect_right_ts(lines: list[LogEntry], cutoff: float) -> int:
    # lines sorted by ts
    lo, hi = 0, len(lines)
    while lo < hi:
        mid = (lo + hi) // 2
        if lines[mid].ts <= cutoff:
            lo = mid + 1
        else:
            hi = mid
    return lo

def process_shot(
    shot: Path,
    log: LogTail,
    prev_shot: dict[str, Any] | None,
    prev_state: dict[str, dict[str, str]],
    args: argparse.Namespace,
) -> tuple[dict[str, Any], dict[str, dict[str, str]], dict[str, LogEntry]]:
    analysis = analyze_image(shot)
    shot_dt = screenshot_time(shot)
    shot_sec = screenshot_wall_seconds(shot)

    before_ms = args.window_before_ms
    after_ms = args.window_after_ms
    entries = log.window(shot_sec, before_ms, after_ms)
    state_full = collect_state_full(log.lines[: bisect_right_ts(log.lines, shot_sec + after_ms / 1000.0)])
    state_kv = {k: v.kv for k, v in state_full.items()}

    # comparison
    cmp = None
    if prev_shot is not None:
        prev_dt = prev_shot.get("_shot_dt")
        if isinstance(prev_dt, dt.datetime):
            dt_sec = (shot_dt - prev_dt).total_seconds()
        else:
            dt_sec = 999999.0
        if abs(dt_sec) <= 6.0:
            cmp = compare_shots(analysis, prev_shot["analysis"], dt_sec)
        else:
            cmp = compare_shots(analysis, prev_shot["analysis"], dt_sec)
            # mark as not same burst; still compute delta but flicker rule will still evaluate
            cmp["same_burst"] = False
        if abs(dt_sec) <= 6.0:
            cmp["same_burst"] = True

    flags = detect_flags(analysis, prev_shot["analysis"] if prev_shot else None, cmp)
    changed = extract_changed(prev_state, state_kv)
    corr_notes = correlate(flags, changed, entries, state_full)

    win_summary = summarize_window(entries)
    # errors in window
    err_lines = []
    for e in entries:
        up = e.raw.upper()
        if "FAULT" in up or " AV " in up or "CRASH" in up or e.level.upper().startswith("ERROR"):
            err_lines.append(short(e.text, 160))
    record: dict[str, Any] = {
        "time": shot_dt.strftime("%Y-%m-%d %H:%M:%S.%f")[:-3],
        "time_hms": shot_dt.strftime("%H:%M:%S.%f")[:-3],
        "file": str(shot),
        "file_name": shot.name,
        "w": analysis["w"],
        "h": analysis["h"],
        "stats": analysis["stats"],
        "regions": analysis["regions"],
        "prev": cmp,
        "flags": flags,
        "window": {
            "from": fmt_hms(shot_sec - before_ms / 1000.0),
            "to": fmt_hms(shot_sec + after_ms / 1000.0),
            "lines": win_summary["lines"],
            "top_tags": win_summary["top_tags"],
            "errors": err_lines[:10],
        },
        "state": {tag: short(entry.text, 200) for tag, entry in state_full.items() if tag in STATE_TAGS or tag in {c["tag"] for c in changed}},
        "changed": changed,
        "correlation_notes": corr_notes,
    }
    # internal for next comparison
    record["_shot_dt"] = shot_dt
    record["analysis"] = analysis
    return record, state_kv, state_full




def print_summary(record: dict[str, Any]) -> None:
    prev = record.get("prev") or {}
    parts = [
        record["time_hms"],
        record["file_name"],
        f"lum={fmt_num(record['stats']['luma_mean'],1)}",
        f"cj={fmt_num(record['regions']['cj_box']['luma_mean'],1)}",
    ]
    if prev:
        parts.append(f"dCJ={prev.get('cj_luma_delta', 0.0):+.2f}")
        parts.append(f"rCJ={fmt_num(prev.get('cj_luma_ratio', 1.0),3)}")
        parts.append(f"dCen={prev.get('center_luma_delta', 0.0):+.2f}")
    if record.get("flags"):
        parts.append("FLAGS=" + " | ".join(record["flags"]))
    if record.get("changed"):
        parts.append("chg=" + "; ".join(format_change(c) for c in record["changed"][:3]))
    print("  ".join(parts))


def parse_args(argv: list[str]) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description="Correlate ShareX gta_sa screenshots with skygfx_dbg.log.")
    ap.add_argument("--screens-dir", default=None, help="Screenshots directory (default: newest YYYY-MM under ShareX Screenshots).")
    ap.add_argument("--screens-root", default=r"C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots", help="ShareX screenshots root used when --screens-dir is omitted.")
    ap.add_argument("--log", default=r"E:\games\gtasa_skygfx_plus\skygfx_dbg.log", help="Path to skygfx_dbg.log.")
    ap.add_argument("--once", action="store_true", help="Process matching screenshots once then exit.")
    ap.add_argument("--watch", action="store_true", help="Poll for new screenshots and update report.")
    ap.add_argument("--poll", type=float, default=DEFAULT_POLL, help="Watch poll interval seconds (default: 2).")
    ap.add_argument("--since-minutes", type=float, default=10.0, help="In --once mode, only process shots from the last N minutes (default: 10).")
    ap.add_argument("--all", action="store_true", help="In --once mode, process all matching screenshots in the folder.")
    ap.add_argument("--window-ms", default=str(DEFAULT_WINDOW_MS), help="Log window ms before/after screenshot mtime (default: 1500). Also accepts 'before,after' e.g. 2000,500.")
    ap.add_argument("--window-before-ms", type=int, default=None, help="Override window ms before screenshot (default: --window-ms).")
    ap.add_argument("--window-after-ms", type=int, default=None, help="Override window ms after screenshot (default: --window-ms).")
    ap.add_argument("--out-dir", default="docs/reports/live", help="Output directory for JSONL/contact sheet.")
    ap.add_argument("--report", default="docs/reports/live-capture.md", help="Markdown report path.")
    ap.add_argument("--jsonl", default=None, help="JSONL output path (default: <out-dir>/correlate.jsonl).")
    ap.add_argument("--sheet", default=None, help="Contact sheet path (default: <out-dir>/latest_sheet.jpg).")
    ap.add_argument("--sheet-count", type=int, default=12, help="Max screenshots in contact sheet.")
    ap.add_argument("--no-sheet", action="store_true", help="Skip contact sheet generation.")
    ap.add_argument("--quiet", action="store_true", help="Suppress per-shot stdout lines.")
    ap.add_argument("--max-shots", type=int, default=0, help="Optional cap for processed shots (0 = no cap).")
    args = ap.parse_args(argv)

    if not args.once and not args.watch:
        # default to once for scripted use
        args.once = True
    if args.watch:
        args.once = False
    # parse window-ms
    wms = str(args.window_ms)
    if "," in wms:
        parts = [p.strip() for p in wms.split(",", 1)]
        try:
            w_before = int(parts[0])
            w_after = int(parts[1])
        except Exception:
            raise SystemExit("error: --window-ms must be int or 'before,after'")
    else:
        try:
            w_before = w_after = int(wms)
        except Exception:
            raise SystemExit("error: --window-ms must be int or 'before,after'")
    if args.window_before_ms is None:
        args.window_before_ms = w_before
    if args.window_after_ms is None:
        args.window_after_ms = w_after
    return args


def resolve_paths(args: argparse.Namespace) -> tuple[Path, Path, Path, Path, Path]:
    if args.screens_dir:
        screens_dir = Path(args.screens_dir)
    else:
        screens_dir = pick_newest_screens_dir(Path(args.screens_root))
    log_path = Path(args.log)
    out_dir = Path(args.out_dir)
    report_path = Path(args.report)
    jsonl_path = Path(args.jsonl) if args.jsonl else out_dir / "correlate.jsonl"
    sheet_path = Path(args.sheet) if args.sheet else out_dir / "latest_sheet.jpg"
    return screens_dir, log_path, out_dir, report_path, jsonl_path, sheet_path


def ensure_inputs(screens_dir: Path, log_path: Path) -> None:
    errors = []
    if not screens_dir.exists():
        errors.append(f"screenshots dir not found: {screens_dir}")
    if not log_path.exists():
        errors.append(f"log file not found: {log_path}")
    if errors:
        for e in errors:
            eprint("error: " + e)
        raise SystemExit(1)


def run(args: argparse.Namespace) -> int:
    screens_dir, log_path, out_dir, report_path, jsonl_path, sheet_path = resolve_paths(args)
    ensure_inputs(screens_dir, log_path)

    # dependency check early with clear message
    if Image is None or np is None:
        eprint("error: Pillow and numpy are required. Install with: pip install pillow numpy")
        return 1

    out_dir.mkdir(parents=True, exist_ok=True)
    report_path.parent.mkdir(parents=True, exist_ok=True)

    log = LogTail(log_path)
    log.poll()
    if not args.quiet:
        print(f"log: {log_path} ({len(log.lines)} lines parsed, session={log.session_date} pid={log.session_pid})")
        print(f"screens: {screens_dir}")

    processed = load_processed(jsonl_path)
    shots_out: list[dict[str, Any]] = []
    events: list[dict[str, Any]] = []
    prev_shot: dict[str, Any] | None = None
    prev_state: dict[str, dict[str, str]] = {}
    global_state: dict[str, LogEntry] = {}

    def handle_one(path: Path) -> bool:
        nonlocal prev_shot, prev_state, global_state
        key = os.path.normcase(os.path.normpath(str(path)))
        if key in processed:
            return False
        try:
            record, state_kv, state_full = process_shot(path, log, prev_shot, prev_state, args)
        except Exception as ex:
            eprint(f"warn: failed to process {path.name}: {ex}")
            return False
        # strip internal fields before writing
        public = {k: v for k, v in record.items() if not k.startswith("_") and k != "analysis"}
        append_jsonl(jsonl_path, public)
        processed.add(key)
        shots_out.append(record)
        prev_shot = record
        prev_state = state_kv
        global_state.update(state_full)
        for f in record.get("flags", []):
            events.append({
                "time": record["time"],
                "file_name": record["file_name"],
                "flag": f,
                "note": (record.get("correlation_notes") or [None])[0],
            })
        if not args.quiet:
            print_summary(record)
        return True

    def refresh_report() -> None:
        config = build_config(args, screens_dir, log_path)
        config["processed_count"] = len(shots_out)
        config["jsonl"] = str(jsonl_path)
        if log.session_header:
            config["session_header"] = log.session_header
        # report uses stripped records
        public_shots = [{k: v for k, v in s.items() if not k.startswith("_") and k != "analysis"} for s in shots_out]
        render_report(out_path=report_path, shots=public_shots, latest_state=global_state, config=config, events=events)
        if not args.no_sheet:
            try:
                make_contact_sheet(public_shots, sheet_path, max_items=args.sheet_count)
            except Exception as ex:
                eprint(f"warn: contact sheet failed: {ex}")

    def scan_once() -> int:
        log.poll()  # pick up any new log bytes
        since = None if args.all else args.since_minutes
        candidates = collect_screenshots(screens_dir, since, args.all)
        added = 0
        for p in candidates:
            if args.max_shots and added >= args.max_shots:
                break
            if handle_one(p):
                added += 1
        # if no shots processed, still show global log latest state
        if not shots_out and log.tag_latest:
            global_state.update(log.tag_latest)
        if added > 0 or not report_path.exists():
            refresh_report()
        return added

    if args.once:
        added = scan_once()
        if not args.quiet:
            print(f"done: processed={added} total_session={len(shots_out)} report={report_path}")
        return 0

    # watch mode
    if not args.quiet:
        print(f"watching every {args.poll}s (Ctrl+C to stop)...")
    try:
        while True:
            added = scan_once()
            if added and not args.quiet:
                print(f"updated: +{added} (total {len(shots_out)})")
            time.sleep(max(0.2, args.poll))
    except KeyboardInterrupt:
        if not args.quiet:
            print("stopped.")
        return 0


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv or sys.argv[1:])
    try:
        return run(args)
    except SystemExit:
        raise
    except KeyboardInterrupt:
        return 0
    except Exception as ex:
        eprint(f"error: {ex}")
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
