#!/usr/bin/env python3
"""skygfx_dbg.log performance analyzer.

Reads a skygfx debug log, slices by wall-clock window, and reports:
  - total span / line rate / byte rate
  - per-tag line + byte counts (message `[TAG]` or `<func>` or `Prefix:`)
  - top flood tags (count, bytes, max lines in one second)
  - largest adjacent-line timestamp gaps (stall candidates) with context
  - SysDump cadence + frame counter deltas
  - PostFX-REPORT render-frame deltas -> derived FPS timeline
  - MemPress priv/ws/va growth timeline, delta and rate
  - EnvCube / EnvMap capture cadence and overhead indicators
  - WfStage stage transition counts
  - PedDirect / PedAmbPin / UISkin receipt rates
  - crash / PROBE / TERM markers + LogVol self-summary line

Stdlib only. Reads the log read-only.

Examples:
  python tools/perf_log_analyze.py --log E:/games/gtasa_skygfx_plus/skygfx_dbg.log
  python tools/perf_log_analyze.py --log run.log --top 25 --json out.json
  python tools/perf_log_analyze.py --log run.log --since 02:14:20 --until 02:15:10 --min-gap 0.5
"""
from __future__ import annotations

import argparse
import collections
import json
import math
import re
import statistics
import sys
from pathlib import Path
from typing import Any, Iterable

# ----------------------------------------------------------------------------
# parsing
# ----------------------------------------------------------------------------

# [HH:MM:SS.mmm] [LEVEL] file:line func() - message
LINE_RE = re.compile(
    r"^\[(?P<h>\d{2}):(?P<m>\d{2}):(?P<s>\d{2})(?:[.,](?P<frac>\d{1,6}))?\]\s*"
    r"(?:\[(?P<level>[^\]]*)\])?\s*(?P<rest>.*)$"
)
# diagnostics.cpp:905 MemPress() - msg   /   :0 () - msg
HEAD_RE = re.compile(r"^(?P<site>\S+)\s+(?P<func>[^\s(]*)\s*\(\)\s+-\s+(?P<msg>.*)$")

TAG_RE = re.compile(r"^\[([A-Za-z0-9_+\-.]+)\]")
PREFIX_RE = re.compile(r"^([A-Za-z_][A-Za-z0-9_+\-]*)")
CLOCK_RE = re.compile(r"^(\d{1,2}):(\d{2}):(\d{2})(?:[.,](\d{1,6}))?$")

KEEPALIVE_TAGS = {"MemPress", "SysDump"}

MARKER_RE = re.compile(
    r"(\[PROBE\]|\bTERM\s+code=|\[PROBE\]\s*TERM|\bFATAL\b|\bCRASH\b|"
    r"\bcrash(?:ed)?\b|unhandled exception|access violation|0xC0000005|"
    r"\bwatchdog\b|\bterminat(?:e|ed|ing)\b)",
)

RECEIPT_TAGS = ("PedDirect", "PedAmbPin", "UISkin")


def parse_hms(h: str, m: str, s: str, frac: str | None) -> float:
    f = 0.0
    if frac:
        f = int(frac.ljust(3, "0")[:3]) / 1000.0 if len(frac) <= 3 else int(frac) / (10 ** len(frac))
    return int(h) * 3600 + int(m) * 60 + int(s) + f


def parse_clock_arg(text: str) -> float:
    m = CLOCK_RE.match(text.strip())
    if not m:
        raise argparse.ArgumentTypeError(f"bad time {text!r}; expected HH:MM:SS[.mmm]")
    return parse_hms(*m.groups())


def fmt_ts(sec: float) -> str:
    if sec is None:
        return "-"
    sec = sec % 86400
    h = int(sec // 3600)
    m = int((sec % 3600) // 60)
    s = sec % 60
    return f"{h:02d}:{m:02d}:{s:06.3f}"


def rnd(v: float | None, n: int = 2) -> float | None:
    if v is None:
        return None
    if isinstance(v, float) and (math.isnan(v) or math.isinf(v)):
        return None
    return round(v, n)


def stats(vals: list[float], n: int = 3) -> dict[str, Any]:
    if not vals:
        return {"count": 0, "min": None, "median": None, "mean": None, "p95": None, "max": None}
    sv = sorted(vals)
    p95 = sv[min(len(sv) - 1, int(round(0.95 * (len(sv) - 1))))]
    return {
        "count": len(sv),
        "min": rnd(sv[0], n),
        "median": rnd(statistics.median(sv), n),
        "mean": rnd(sum(sv) / len(sv), n),
        "p95": rnd(p95, n),
        "max": rnd(sv[-1], n),
    }


class Rec:
    __slots__ = ("lineno", "ts", "day_offset", "raw_ts", "clock", "level", "site", "func", "msg", "tag", "nbytes", "text")

    def __init__(self, lineno: int, ts: float, raw_ts: float, clock: str, level: str,
                 site: str, func: str, msg: str, tag: str, nbytes: int, text: str):
        self.lineno = lineno
        self.ts = ts
        self.raw_ts = raw_ts
        self.clock = clock
        self.level = level
        self.site = site
        self.func = func
        self.msg = msg
        self.tag = tag
        self.nbytes = nbytes
        self.text = text


def derive_tag(func: str, msg: str) -> str:
    m = TAG_RE.match(msg)
    if m:
        return m.group(1)
    if func == "MemPress":
        return "MemPress"
    if msg.startswith("==="):
        return "misc"
    # things like "MemPress()" without bracket handled above; "why=" only appears there
    if msg.startswith("why="):
        return "MemPress"
    m = PREFIX_RE.match(msg)
    if m:
        tok = m.group(1)
        # trim trailing punctuation-only / low-value tokens
        if tok and tok not in ("a", "the"):
            return tok
    return "misc"


def parse_log(path: Path, since: float | None, until: float | None):
    data = path.read_bytes()
    raw_lines = data.splitlines(keepends=True)
    recs: list[Rec] = []
    untimed: list[dict[str, Any]] = []
    markers: list[dict[str, Any]] = []
    logvol_line: str | None = None
    day_offset = 0.0
    prev_raw: float | None = None
    total_bytes = len(data)

    for idx, raw in enumerate(raw_lines, 1):
        nbytes = len(raw)
        text = raw.decode("utf-8", errors="replace").rstrip("\r\n")
        m = LINE_RE.match(text)
        if not m:
            untimed.append({"lineno": idx, "bytes": nbytes, "text": text[:240]})
            if MARKER_RE.search(text):
                markers.append({"lineno": idx, "ts": None, "clock": None, "text": text[:240]})
            continue
        raw_ts = parse_hms(m.group("h"), m.group("m"), m.group("s"), m.group("frac"))
        # day rollover handling for midnight-crossing logs
        if prev_raw is not None and raw_ts < prev_raw - 43200.0:
            day_offset += 86400.0
        prev_raw = raw_ts
        ts = raw_ts + day_offset
        clock = fmt_ts(raw_ts)
        level = (m.group("level") or "").strip()
        rest = m.group("rest")
        hm = HEAD_RE.match(rest)
        if hm:
            site, func, msg = hm.group("site"), hm.group("func"), hm.group("msg")
        else:
            site, func, msg = "", "", rest
        tag = derive_tag(func, msg)
        if "[LogVol]" in msg:
            logvol_line = text
        in_window = True
        if since is not None and raw_ts < since:
            in_window = False
        if until is not None and raw_ts > until:
            in_window = False
        if in_window:
            recs.append(Rec(idx, ts, raw_ts, clock, level, site, func, msg, tag, nbytes, text))
        if MARKER_RE.search(text):
            if in_window or not m:
                markers.append({"lineno": idx, "ts": ts if in_window else None, "clock": clock if in_window else None,
                                "text": text[:240]})

    meta = {
        "path": str(path),
        "bytes": total_bytes,
        "total_lines": len(raw_lines),
        "timed_lines": sum(1 for r in recs),
        "untimed_lines": len(untimed),
        "skipped_timed_lines": len(raw_lines) - len(untimed) - len(recs),
        "first_ts": None,
        "last_ts": None,
        "first_clock": None,
        "last_clock": None,
        "span_s": None,
        "lines_per_sec": None,
        "bytes_per_sec": None,
        "window": {"since": fmt_ts(since) if since is not None else None,
                   "until": fmt_ts(until) if until is not None else None},
    }
    if recs:
        first, last = recs[0], recs[-1]
        span = max(0.0, last.ts - first.ts)
        bytes_sel = sum(r.nbytes for r in recs)
        meta.update({
            "first_ts": first.ts, "last_ts": last.ts,
            "first_clock": first.clock, "last_clock": last.clock,
            "span_s": rnd(span, 3),
            "bytes_in_window": bytes_sel,
            "lines_per_sec": rnd(len(recs) / span, 2) if span > 0 else None,
            "bytes_per_sec": rnd(bytes_sel / span, 1) if span > 0 else None,
            "avg_bytes_per_line": rnd(bytes_sel / len(recs), 1),
        })
    return recs, untimed, markers, logvol_line, meta


# ----------------------------------------------------------------------------
# analysis blocks
# ----------------------------------------------------------------------------

def analyze_tags(recs: list[Rec], top: int) -> dict[str, Any]:
    counts: collections.Counter[str] = collections.Counter()
    nbytes: collections.Counter[str] = collections.Counter()
    sec_counts: dict[str, collections.Counter[int]] = collections.defaultdict(collections.Counter)
    for r in recs:
        counts[r.tag] += 1
        nbytes[r.tag] += r.nbytes
        sec_counts[r.tag][int(math.floor(r.ts))] += 1
    total_lines = len(recs) or 1
    total_bytes = sum(nbytes.values()) or 1
    span = (recs[-1].ts - recs[0].ts) if len(recs) > 1 else 0.0
    rows = []
    for tag, c in counts.items():
        sc = sec_counts[tag]
        rows.append({
            "tag": tag,
            "lines": c,
            "bytes": nbytes[tag],
            "pct_lines": rnd(100.0 * c / total_lines, 2),
            "pct_bytes": rnd(100.0 * nbytes[tag] / total_bytes, 2),
            "lines_per_sec": rnd(c / span, 2) if span > 0 else None,
            "bytes_per_line": rnd(nbytes[tag] / c, 1),
            "active_seconds": len(sc),
            "max_lines_in_1s": max(sc.values()) if sc else 0,
            "avg_lines_per_active_s": rnd(c / len(sc), 2) if sc else None,
        })
    by_lines = sorted(rows, key=lambda x: (-x["lines"], x["tag"]))
    by_bytes = sorted(rows, key=lambda x: (-x["bytes"], x["tag"]))
    return {
        "distinct_tags": len(rows),
        "top_by_lines": by_lines[:top],
        "top_by_bytes": by_bytes[:top],
        "all": by_lines,
    }


def analyze_busiest_seconds(recs: list[Rec], top: int) -> list[dict[str, Any]]:
    per_sec: dict[int, list[Rec]] = collections.defaultdict(list)
    for r in recs:
        per_sec[int(math.floor(r.ts))].append(r)
    out = []
    for sec, rs in sorted(per_sec.items(), key=lambda kv: -len(kv[1]))[:top]:
        tags = collections.Counter(r.tag for r in rs)
        out.append({
            "clock": fmt_ts(sec),
            "lines": len(rs),
            "bytes": sum(r.nbytes for r in rs),
            "top_tags": [{"tag": t, "lines": c} for t, c in tags.most_common(5)],
        })
    return out


def analyze_gaps(recs: list[Rec], min_gap: float, top: int, keepalive: set[str] | None = None) -> dict[str, Any]:
    pool = [r for r in recs if keepalive is None or r.tag not in keepalive]
    gaps: list[dict[str, Any]] = []
    all_deltas: list[float] = []
    backward = 0
    for a, b in zip(pool, pool[1:]):
        d = b.ts - a.ts
        if d < -0.05:
            backward += 1
            d = 0.0
        all_deltas.append(d)
        if d >= min_gap:
            gaps.append({
                "gap_s": rnd(d, 3),
                "prev_lineno": a.lineno,
                "next_lineno": b.lineno,
                "prev_clock": a.clock,
                "next_clock": b.clock,
                "prev_ts": a.ts,
                "next_ts": b.ts,
                "prev_tag": a.tag,
                "next_tag": b.tag,
                "prev_text": a.text[:220],
                "next_text": b.text[:220],
            })
    gaps.sort(key=lambda g: -g["gap_s"])
    return {
        "pool_lines": len(pool),
        "min_gap_s": min_gap,
        "count_gaps": len(gaps),
        "backward_steps": backward,
        "gap_stats": stats(all_deltas, 3),
        "top_gaps": gaps[:top],
    }


ENVCUBE_RE = re.compile(r"\[EnvCube\]\s+(created|capture ok|.*?)(?:\s|$)")
ENVCUBE_CAP_RE = re.compile(
    r"\[EnvCube\]\s+capture ok\s+size=(\d+)\s+frame=(\d+)\s+faces=(\d+)/(\d+)\s+fallback=(\S+)"
)
ENVCUBE_CREATE_RE = re.compile(r"\[EnvCube\]\s+created\s+(\S+)\s+size=(\d+)\s+fmt=(\d+)")
ENVMAP_RE = re.compile(r"\[EnvMap\]\s+(.*)$")
ENVMAP_LUMA_RE = re.compile(r"sphere\.luma capture luma avg=([\d.]+) max=([\d.]+)")
MEMPRESS_RE = re.compile(
    r"MemPress\(\)\s+-\s+why=(\S+)\s+priv=(\d+)K\s+ws=(\d+)K\s+va=(\d+)K/(\d+)K\s+"
    r"sysCommit=(\d+)K\s+texAvail=(\d+)K\s+maxFree=(\d+)K"
)
SYSD_RE = re.compile(r"\[SysDump\]\s+t=(\d+)\s+frame=(\d+)\s+clk=(\d+):(\d+):(\d+)(.*)$")
POSTFX_RE = re.compile(r"\[PostFX-REPORT\]\s+frame=(\d+)")
WF_ARMED_RE = re.compile(r"\[WfStage\]\s+armed\s+stages=(\S+)\s+max=(\d+)\s+gate=(.*)$")
WF_STAGE_RE = re.compile(r"\[WfStage\]\s+stage=(\S+)\s+p99=([\d.]+)\s+mean=([\d.]+)\s+clip=([\d.]+)%")
PROBE_TERM_RE = re.compile(r"^\[PROBE\]\s+TERM\s+code=0x([0-9A-Fa-f]+)\s+extra=0x([0-9A-Fa-f]+)\s+caller=(.*)$")


def analyze_env(recs: list[Rec]) -> dict[str, Any]:
    captures: list[dict[str, Any]] = []
    creates: list[dict[str, Any]] = []
    envmap: collections.Counter[str] = collections.Counter()
    luma: list[dict[str, Any]] = []
    env_capture_tag_lines = 0
    envcube_burst: list[dict[str, Any]] = []
    for i, r in enumerate(recs):
        if r.tag == "EnvCube":
            mc = ENVCUBE_CAP_RE.search(r.msg)
            if mc:
                captures.append({
                    "ts": r.ts, "clock": r.clock, "size": int(mc.group(1)),
                    "frame": int(mc.group(2)), "faces": mc.group(3) + "/" + mc.group(4),
                    "fallback": mc.group(5), "lineno": r.lineno,
                })
            mk = ENVCUBE_CREATE_RE.search(r.msg)
            if mk:
                creates.append({"ts": r.ts, "clock": r.clock, "mode": mk.group(1),
                                "size": int(mk.group(2)), "fmt": int(mk.group(3)), "lineno": r.lineno})
        elif r.tag == "EnvMap":
            mm = ENVMAP_RE.search(r.msg)
            sub = mm.group(1) if mm else r.msg
            if ENVMAP_LUMA_RE.search(sub):
                envmap["luma_capture"] += 1
                lm = ENVMAP_LUMA_RE.search(sub)
                luma.append({"ts": r.ts, "clock": r.clock, "avg": float(lm.group(1)),
                             "max": float(lm.group(2)), "lineno": r.lineno})
            elif sub.startswith("envFB recreated"):
                envmap["envfb_recreated"] += 1
            elif sub.startswith("ReleaseEnvMapResources"):
                envmap["release_envmap"] += 1
            elif sub.startswith("ShutdownEnvMap"):
                envmap["shutdown"] += 1
            elif "capture" in sub.lower():
                envmap["other_capture"] += 1
            else:
                envmap["other"] += 1
        if "EnvCapture" in r.msg or "EnvCapture" in r.tag:
            env_capture_tag_lines += 1

    cap_ts = [c["ts"] for c in captures]
    cap_intervals = [b - a for a, b in zip(cap_ts, cap_ts[1:])]
    luma_ts = [c["ts"] for c in luma]
    luma_intervals = [b - a for a, b in zip(luma_ts, luma_ts[1:])]
    # burst density around each EnvCube capture (+-0.25s)
    if captures and recs:
        times = [r.ts for r in recs]
        import bisect
        for c in captures:
            lo = bisect.bisect_left(times, c["ts"] - 0.25)
            hi = bisect.bisect_right(times, c["ts"] + 0.25)
            window = recs[lo:hi]
            tags = collections.Counter(r.tag for r in window)
            envcube_burst.append({
                "clock": c["clock"], "lines_pm250ms": len(window),
                "bytes_pm250ms": sum(r.nbytes for r in window),
                "top_tags": [t for t, _ in tags.most_common(3)],
            })
    burst_lines = [b["lines_pm250ms"] for b in envcube_burst]

    # indicative fps in PostFX intervals that contain vs do not contain an EnvCube capture
    pf = []
    for r in recs:
        mp = POSTFX_RE.search(r.msg)
        if mp:
            pf.append((r.ts, int(mp.group(1))))
    cap_fps: list[float] = []
    noncap_fps: list[float] = []
    for (t0, f0), (t1, f1) in zip(pf, pf[1:]):
        dt = t1 - t0
        if dt <= 0:
            continue
        fps = (f1 - f0) / dt
        if any(t0 <= ct <= t1 for ct in cap_ts):
            cap_fps.append(fps)
        else:
            noncap_fps.append(fps)

    return {
        "envcube": {
            "created_count": len(creates),
            "creates": creates,
            "capture_count": len(captures),
            "captures_first_clock": captures[0]["clock"] if captures else None,
            "captures_last_clock": captures[-1]["clock"] if captures else None,
            "capture_span_s": rnd(cap_ts[-1] - cap_ts[0], 3) if len(cap_ts) > 1 else None,
            "capture_interval_s": stats(cap_intervals, 3),
            "captures_per_sec": rnd(len(captures) / (cap_ts[-1] - cap_ts[0]), 3)
            if len(cap_ts) > 1 and cap_ts[-1] > cap_ts[0] else None,
            "size": captures[0]["size"] if captures else (creates[0]["size"] if creates else None),
            "fallback_modes": sorted({c["fallback"] for c in captures}),
            "frame_field_range": [min(c["frame"] for c in captures), max(c["frame"] for c in captures)]
            if captures else None,
            "burst_lines_pm250ms": stats(burst_lines, 1),
            "bursts": envcube_burst[:10],
            "fps_in_capture_intervals": stats(cap_fps, 1),
            "fps_in_non_capture_intervals": stats(noncap_fps, 1),
        },
        "envmap": {
            "counts": dict(envmap),
            "luma_captures": len(luma),
            "luma_interval_s": stats(luma_intervals, 3),
            "luma_first_clock": luma[0]["clock"] if luma else None,
            "luma_last_clock": luma[-1]["clock"] if luma else None,
            "luma_avg_range": [min(x["avg"] for x in luma), max(x["avg"] for x in luma)] if luma else None,
            "luma_max_range": [min(x["max"] for x in luma), max(x["max"] for x in luma)] if luma else None,
        },
        "env_capture_tag_lines": env_capture_tag_lines,
        "capture_events_total": len(luma) + len(captures),
    }


def analyze_mempress(recs: list[Rec]) -> dict[str, Any]:
    entries: list[dict[str, Any]] = []
    for r in recs:
        m = MEMPRESS_RE.search(r.text)
        if not m:
            continue
        entries.append({
            "ts": r.ts, "clock": r.clock, "why": m.group(1),
            "priv_kb": int(m.group(2)), "ws_kb": int(m.group(3)),
            "va_used_kb": int(m.group(4)), "va_total_kb": int(m.group(5)),
            "sysCommit_kb": int(m.group(6)), "texAvail_kb": int(m.group(7)),
            "maxFree_kb": int(m.group(8)), "lineno": r.lineno,
        })
    if not entries:
        return {"count": 0}
    timeline = []
    prev = None
    for e in entries:
        item = dict(e)
        if prev is not None:
            dt = e["ts"] - prev["ts"]
            dp = e["priv_kb"] - prev["priv_kb"]
            dw = e["ws_kb"] - prev["ws_kb"]
            dcom = e["sysCommit_kb"] - prev["sysCommit_kb"]
            item.update({
                "dt_s": rnd(dt, 3),
                "d_priv_kb": dp, "d_ws_kb": dw, "d_sysCommit_kb": dcom,
                "priv_rate_kb_s": rnd(dp / dt, 2) if dt > 0 else None,
                "ws_rate_kb_s": rnd(dw / dt, 2) if dt > 0 else None,
            })
        else:
            item.update({"dt_s": None, "d_priv_kb": None, "d_ws_kb": None, "d_sysCommit_kb": None,
                         "priv_rate_kb_s": None, "ws_rate_kb_s": None})
        timeline.append(item)
        prev = e

    first, last = entries[0], entries[-1]
    span = last["ts"] - first["ts"]
    deltas = [(b["priv_kb"] - a["priv_kb"], b["ts"] - a["ts"], b) for a, b in zip(entries, entries[1:])]
    rates = [dp / dt for dp, dt, _ in deltas if dt > 0]
    biggest = max(deltas, key=lambda x: x[0]) if deltas else None
    # steady-state subset: skip initial warmup (first 20s of MemPress span, or first 25% of entries if short)
    warm_cut = first["ts"] + min(20.0, span * 0.25) if span > 0 else first["ts"]
    steady = [e for e in entries if e["ts"] >= warm_cut]
    steady_info: dict[str, Any] = {}
    if len(steady) >= 2:
        s0, s1 = steady[0], steady[-1]
        sdt = s1["ts"] - s0["ts"]
        steady_info = {
            "window": [s0["clock"], s1["clock"]],
            "span_s": rnd(sdt, 2),
            "priv_start_kb": s0["priv_kb"], "priv_end_kb": s1["priv_kb"],
            "priv_delta_kb": s1["priv_kb"] - s0["priv_kb"],
            "priv_rate_kb_s": rnd((s1["priv_kb"] - s0["priv_kb"]) / sdt, 2) if sdt > 0 else None,
            "priv_rate_mb_min": rnd((s1["priv_kb"] - s0["priv_kb"]) / sdt * 60.0 / 1024.0, 2) if sdt > 0 else None,
            "ws_start_kb": s0["ws_kb"], "ws_end_kb": s1["ws_kb"],
            "ws_delta_kb": s1["ws_kb"] - s0["ws_kb"],
            "ws_rate_kb_s": rnd((s1["ws_kb"] - s0["ws_kb"]) / sdt, 2) if sdt > 0 else None,
            "ws_rate_mb_min": rnd((s1["ws_kb"] - s0["ws_kb"]) / sdt * 60.0 / 1024.0, 2) if sdt > 0 else None,
        }

    return {
        "count": len(entries),
        "first_clock": first["clock"], "last_clock": last["clock"],
        "span_s": rnd(span, 2),
        "first": {k: first[k] for k in ("priv_kb", "ws_kb", "va_used_kb", "va_total_kb", "sysCommit_kb", "texAvail_kb", "maxFree_kb")},
        "last": {k: last[k] for k in ("priv_kb", "ws_kb", "va_used_kb", "va_total_kb", "sysCommit_kb", "texAvail_kb", "maxFree_kb")},
        "growth": {
            "priv_kb": last["priv_kb"] - first["priv_kb"],
            "priv_mb": rnd((last["priv_kb"] - first["priv_kb"]) / 1024.0, 1),
            "ws_kb": last["ws_kb"] - first["ws_kb"],
            "ws_mb": rnd((last["ws_kb"] - first["ws_kb"]) / 1024.0, 1),
            "va_used_kb": last["va_used_kb"] - first["va_used_kb"],
            "sysCommit_kb": last["sysCommit_kb"] - first["sysCommit_kb"],
            "priv_rate_kb_s": rnd((last["priv_kb"] - first["priv_kb"]) / span, 2) if span > 0 else None,
            "priv_rate_mb_min": rnd((last["priv_kb"] - first["priv_kb"]) / span * 60.0 / 1024.0, 2) if span > 0 else None,
            "ws_rate_kb_s": rnd((last["ws_kb"] - first["ws_kb"]) / span, 2) if span > 0 else None,
            "ws_rate_mb_min": rnd((last["ws_kb"] - first["ws_kb"]) / span * 60.0 / 1024.0, 2) if span > 0 else None,
        },
        "peak": {
            "priv_kb": max(e["priv_kb"] for e in entries),
            "ws_kb": max(e["ws_kb"] for e in entries),
            "texAvail_min_kb": min(e["texAvail_kb"] for e in entries),
            "maxFree_min_kb": min(e["maxFree_kb"] for e in entries),
            "maxFree_first_kb": first["maxFree_kb"],
            "maxFree_last_kb": last["maxFree_kb"],
        },
        "interval_rate_kb_s": stats(rates, 2),
        "interval_d_priv_kb": stats([dp for dp, _, _ in deltas], 0),
        "biggest_jump": {
            "clock": biggest[2]["clock"], "d_priv_kb": biggest[0],
            "dt_s": rnd(biggest[1], 3),
            "priv_from_kb": biggest[2]["priv_kb"] - biggest[0], "priv_to_kb": biggest[2]["priv_kb"],
        } if biggest else None,
        "steady_after_warmup": steady_info,
        "timeline": timeline,
    }


def analyze_sysdump(recs: list[Rec]) -> dict[str, Any]:
    entries: list[dict[str, Any]] = []
    for r in recs:
        m = SYSD_RE.search(r.msg)
        if not m:
            continue
        entries.append({
            "ts": r.ts, "clock": r.clock, "lineno": r.lineno,
            "t": int(m.group(1)), "frame": int(m.group(2)),
            "clk": f"{int(m.group(3)):02d}:{int(m.group(4)):02d}:{int(m.group(5)):02d}",
            "tail": m.group(6).strip(),
        })
    if not entries:
        return {"count": 0}
    intervals = []
    for a, b in zip(entries, entries[1:]):
        dt = b["ts"] - a["ts"]
        dt_ms = b["t"] - a["t"]
        df_raw = b["frame"] - a["frame"]
        df_wrap = (b["frame"] - a["frame"]) & 0xFFFF
        intervals.append({
            "clock": b["clock"], "prev_clock": a["clock"],
            "dt_s": rnd(dt, 3), "t_delta_ms": dt_ms,
            "t_rate": rnd(dt_ms / 1000.0 / dt, 3) if dt > 0 else None,
            "frame_from": a["frame"], "frame_to": b["frame"],
            "dframe_raw": df_raw, "dframe_wrap16": df_wrap,
            "rate_wrap16_per_s": rnd(df_wrap / dt, 0) if dt > 0 else None,
            "rate_raw_per_s": rnd(df_raw / dt, 0) if dt > 0 else None,
        })
    w = [x["dframe_wrap16"] for x in intervals]
    raw_neg = sum(1 for x in intervals if x["dframe_raw"] < 0)
    return {
        "count": len(entries),
        "first_clock": entries[0]["clock"], "last_clock": entries[-1]["clock"],
        "wall_interval_s": stats([x["dt_s"] for x in intervals], 3),
        "t_delta_ms": stats([x["t_delta_ms"] for x in intervals], 1),
        "t_rate": stats([x["t_rate"] for x in intervals if x["t_rate"] is not None], 3),
        "frame_field": {
            "min": min(e["frame"] for e in entries),
            "max": max(e["frame"] for e in entries),
            "wraps_16bit_observed": sum(1 for x in intervals if x["dframe_raw"] < 0),
            "negative_raw_deltas": raw_neg,
            "max_abs_raw_delta": max((abs(x["dframe_raw"]) for x in intervals), default=0),
            "raw_delta_stats": stats([x["dframe_raw"] for x in intervals], 1),
            "wrap16_delta_stats": stats(w, 0),
            "wrap16_rate_per_s_stats": stats([x["rate_wrap16_per_s"] for x in intervals if x["rate_wrap16_per_s"] is not None], 0),
            "reliable": False,
            "note": (
                "SysDump frame=RWSRCGLOBAL(renderFrame) jumps/wraps at 16 bits and is not monotonic "
                "(see negative_raw_deltas). Do NOT read it as an FPS counter; use PostFX-REPORT frame= instead."
            ),
        },
        "clk": {
            "first": entries[0]["clk"], "last": entries[-1]["clk"],
            "distinct": len({e["clk"] for e in entries}),
        },
        "timeline": intervals,
    }


def analyze_postfx_fps(recs: list[Rec]) -> dict[str, Any]:
    entries: list[dict[str, Any]] = []
    for r in recs:
        m = POSTFX_RE.search(r.msg)
        if m:
            entries.append({"ts": r.ts, "clock": r.clock, "frame": int(m.group(1)), "lineno": r.lineno})
    if len(entries) < 2:
        return {"count": len(entries), "intervals": [], "note": "not enough PostFX-REPORT lines"}
    intervals = []
    for a, b in zip(entries, entries[1:]):
        dt = b["ts"] - a["ts"]
        df = b["frame"] - a["frame"]
        intervals.append({
            "from_clock": a["clock"], "to_clock": b["clock"],
            "dt_s": rnd(dt, 3), "dframe": df,
            "fps": rnd(df / dt, 2) if dt > 0 and df >= 0 else None,
            "frame_from": a["frame"], "frame_to": b["frame"],
        })
    valid = [x for x in intervals if x["fps"] is not None]
    fps_vals = [x["fps"] for x in valid]
    span = entries[-1]["ts"] - entries[0]["ts"]
    total_frames = entries[-1]["frame"] - entries[0]["frame"]
    avg_fps = total_frames / span if span > 0 else None
    # thirds for collapse detection
    n = len(valid)
    thirds = {}
    if n >= 3:
        k = n // 3
        groups = {"first_third": valid[:k], "middle_third": valid[k:2 * k], "last_third": valid[2 * k:]}
        for name, g in groups.items():
            dts = sum(x["dt_s"] for x in g if x["dt_s"])
            dfs = sum(x["dframe"] for x in g)
            thirds[name] = {
                "from": g[0]["from_clock"], "to": g[-1]["to_clock"],
                "intervals": len(g),
                "fps_mean": rnd(statistics.mean(x["fps"] for x in g), 2) if g else None,
                "fps_weighted": rnd(dfs / dts, 2) if dts > 0 else None,
                "fps_min": min(x["fps"] for x in g) if g else None,
                "fps_max": max(x["fps"] for x in g) if g else None,
            }
    low = sorted(valid, key=lambda x: x["fps"])[:5]
    high = sorted(valid, key=lambda x: -x["fps"])[:5]
    return {
        "count": len(entries),
        "first_clock": entries[0]["clock"], "last_clock": entries[-1]["clock"],
        "span_s": rnd(span, 3),
        "first_frame": entries[0]["frame"], "last_frame": entries[-1]["frame"],
        "total_frames": total_frames,
        "avg_fps": rnd(avg_fps, 2),
        "reported_cadence_s": stats([x["dt_s"] for x in intervals], 3),
        "fps_stats": stats(fps_vals, 2),
        "thirds": thirds,
        "lowest_intervals": low,
        "highest_intervals": high[:3],
        "intervals": intervals,
        "source": "[PostFX-REPORT] frame= (postfxReportFrame, per rendered frame, 1 Hz throttle)",
    }


def analyze_wfstage(recs: list[Rec]) -> dict[str, Any]:
    armed: list[dict[str, Any]] = []
    stages: collections.Counter[str] = collections.Counter()
    events: list[dict[str, Any]] = []
    for r in recs:
        if r.tag != "WfStage":
            continue
        ma = WF_ARMED_RE.search(r.msg)
        if ma:
            armed.append({"clock": r.clock, "lineno": r.lineno, "stages": ma.group(1).split(","),
                          "max": int(ma.group(2)), "gate": ma.group(3)})
            continue
        ms = WF_STAGE_RE.search(r.msg)
        if ms:
            stage = ms.group(1)
            stages[stage] += 1
            events.append({"clock": r.clock, "lineno": r.lineno, "stage": stage,
                           "p99": float(ms.group(2)), "mean": float(ms.group(3)),
                           "clip": float(ms.group(4))})
    # episodes: split on armed lines or > 2s gap
    episodes = 0
    last_ts = None
    last_clock = None
    ep_times: list[dict[str, Any]] = []
    cur_start = None
    for r in recs:
        if r.tag != "WfStage":
            continue
        if WF_ARMED_RE.search(r.msg) or last_ts is None or r.ts - last_ts > 2.0:
            if cur_start is not None:
                ep_times.append(cur_start)
            episodes += 1
            cur_start = {"start": r.clock, "start_ts": r.ts, "end": r.clock, "stages": 0}
        last_ts = r.ts
        last_clock = r.clock
        if cur_start is not None and WF_STAGE_RE.search(r.msg):
            cur_start["end"] = r.clock
            cur_start["stages"] += 1
    if cur_start is not None:
        ep_times.append(cur_start)
    for e in ep_times:
        e.pop("start_ts", None)
    return {
        "total_lines": len(armed) + len(events),
        "armed_count": len(armed),
        "armed": armed,
        "stage_events": len(events),
        "stage_transition_counts": [{"stage": s, "count": c} for s, c in stages.most_common()],
        "distinct_stages": len(stages),
        "episodes": episodes,
        "episode_ranges": ep_times[:20],
        "first_stage_clock": events[0]["clock"] if events else None,
        "last_stage_clock": events[-1]["clock"] if events else None,
    }


def analyze_receipts(recs: list[Rec]) -> dict[str, Any]:
    span = (recs[-1].ts - recs[0].ts) if len(recs) > 1 else 0.0
    out: dict[str, Any] = {"window_span_s": rnd(span, 3), "tags": {}}
    for tag in RECEIPT_TAGS:
        rs = [r for r in recs if r.tag == tag]
        per_sec = collections.Counter(int(math.floor(r.ts)) for r in rs)
        active = (rs[-1].ts - rs[0].ts) if len(rs) > 1 else 0.0
        ctx: collections.Counter[str] = collections.Counter()
        for r in rs:
            body = re.sub(r"^\[[^\]]+\]\s*", "", r.msg)
            mc = re.search(r"\b(ctx|why)=(\S+)", body)
            if mc:
                ctx[f"{mc.group(1)}={mc.group(2)}"] += 1
            elif tag == "UISkin":
                mm = re.match(r"(\S+)\s+(\S+)", body)
                if mm:
                    ctx[f"{mm.group(1)} {mm.group(2)}"] += 1
        out["tags"][tag] = {
            "count": len(rs),
            "first_clock": rs[0].clock if rs else None,
            "last_clock": rs[-1].clock if rs else None,
            "active_span_s": rnd(active, 3),
            "rate_per_window_s": rnd(len(rs) / span, 3) if span > 0 else None,
            "rate_per_active_s": rnd(len(rs) / active, 2) if active > 0 else None,
            "distinct_seconds": len(per_sec),
            "max_lines_in_1s": max(per_sec.values()) if per_sec else 0,
            "max_burst_clock": fmt_ts(max(per_sec.items(), key=lambda kv: kv[1])[0]) if per_sec else None,
            "subtypes": [{"key": k, "count": c} for k, c in ctx.most_common(10)],
        }
    return out


def analyze_markers(markers: list[dict[str, Any]], untimed: list[dict[str, Any]]) -> dict[str, Any]:
    probe_terms = []
    other = []
    for mk in markers:
        m = PROBE_TERM_RE.match(mk["text"])
        if m:
            probe_terms.append({
                "lineno": mk["lineno"], "ts": mk["ts"], "clock": mk["clock"],
                "code": "0x" + m.group(1).upper(), "extra": "0x" + m.group(2).upper(),
                "caller": m.group(3).strip(),
                "nonzero_code": int(m.group(1), 16) != 0,
            })
        else:
            other.append(mk)
    strict_crash = re.compile(
        r"\bCRASH\b|\bFATAL\b|\bcrash(?:ed)?\b|unhandled exception|access violation|0xC0000005", re.I
    )
    shutdown_notice = re.compile(r"process terminating, no RW calls|DLL_DETACH complete", re.I)
    crash_inds = [m for m in other if strict_crash.search(m["text"])]
    return {
        "marker_count": len(markers),
        "probe_term_count": len(probe_terms),
        "probe_terms": probe_terms,
        "other_markers": other[:50],
        "other_marker_count": len(other),
        "untimed_lines": untimed[:50],
        "untimed_count": len(untimed),
        "crash_indicators": crash_inds,
        "shutdown_notice_markers": [m for m in other if shutdown_notice.search(m["text"])],
        "watchdog_indicators": [m for m in other if re.search(r"watchdog", m["text"], re.I)],
    }


def analyze_logvol(logvol_line: str | None) -> dict[str, Any]:
    if not logvol_line:
        return {"present": False}
    out: dict[str, Any] = {"present": True, "raw": logvol_line[:400]}
    m = re.search(r"\[LogVol\]\s+([\d.]+)s\s+lines=(\d+)\s+bytes=(\d+)\s+linesPerSec=([\d.]+)\s+bytesPerSec=(\d+)", logvol_line)
    if m:
        out.update({
            "span_s": float(m.group(1)), "lines": int(m.group(2)), "bytes": int(m.group(3)),
            "lines_per_sec": float(m.group(4)), "bytes_per_sec": int(m.group(5)),
        })
    # LogVol receipts before 2026-12-26 02:4x emitted top5=; the 256-slot
    # tag table now emits top8= (8 producers). Accept both.
    top = re.search(r"top(?:5|8)=(.*)$", logvol_line)
    if top:
        key = "top8" if "top8=" in logvol_line else "top5"
        out[key] = [{"raw": t.strip()} for t in top.group(1).split("}") if t.strip()]
    return out


# ----------------------------------------------------------------------------
# recommendations
# ----------------------------------------------------------------------------

def build_recommendations(result: dict[str, Any]) -> list[str]:
    rec: list[str] = []
    meta = result["meta"]
    tags = result["tags"]
    if tags["top_by_lines"]:
        t0 = tags["top_by_lines"][0]
        if (t0["pct_lines"] or 0) >= 10.0:
            rec.append(
                f"Logging flood: tag {t0['tag']} is {t0['lines']} lines / {t0['bytes']} B "
                f"({t0['pct_lines']}% lines, {t0['pct_bytes']}% bytes, max {t0['max_lines_in_1s']} lines/s). "
                f"Gate/remove this per-frame dbglog in render path or move to dbglog_throttle."
            )
        # second flood tag if also large
        for t in tags["top_by_lines"][1:4]:
            if (t["pct_lines"] or 0) >= 8.0:
                rec.append(
                    f"Secondary flood: {t['tag']} {t['lines']} lines ({t['pct_lines']}%, "
                    f"max {t['max_lines_in_1s']}/s). Review per-frame/per-draw logging site."
                )
    # fps collapse
    pf = result.get("postfx_fps", {})
    if pf.get("avg_fps"):
        th = pf.get("thirds", {})
        first = th.get("first_third", {}).get("fps_weighted")
        last = th.get("last_third", {}).get("fps_weighted")
        if first and last and first > 0 and last < first * 0.5:
            rec.append(
                f"Frame-rate collapse: PostFX-REPORT frame deltas show ~{first:.1f} fps early -> "
                f"~{last:.1f} fps late (overall avg {pf['avg_fps']:.1f} fps, min "
                f"{pf['fps_stats']['min']} fps). Bisect the late-window systems (see low-fps "
                f"intervals: " + ", ".join(f"{x['from_clock']}..{x['to_clock']} ({x['fps']} fps)" for x in pf.get("lowest_intervals", [])[:3]) + ")."
            )
    # mem growth
    mp = result.get("mempress", {})
    if mp.get("count", 0) >= 2:
        g = mp["growth"]
        rec.append(
            f"Memory growth: priv {mp['first']['priv_kb']}K -> {mp['last']['priv_kb']}K "
            f"(+{g['priv_mb']} MB total, {g['priv_rate_mb_min']} MB/min); ws "
            f"{mp['first']['ws_kb']}K -> {mp['last']['ws_kb']}K (+{g['ws_mb']} MB). "
            f"Steady-state after warmup: priv +{mp['steady_after_warmup'].get('priv_delta_kb')}K "
            f"({mp['steady_after_warmup'].get('priv_rate_mb_min')} MB/min)."
        )
        if (g["priv_rate_mb_min"] or 0) > 30.0:
            rec.append("High steady memory growth rate - run leak audit on late-run allocation paths (textures/buffers/env maps).")
    # EnvCube cadence
    ec = result.get("env", {}).get("envcube", {})
    if ec.get("capture_count", 0) >= 5:
        med = ec["capture_interval_s"]["median"]
        has_luma = bool(result.get("env", {}).get("envmap", {}).get("luma_captures"))
        rec.append(
            f"EnvCube captures: {ec['capture_count']} captures over "
            f"{ec['capture_span_s']}s (median every {med}s, {ec['captures_per_sec']}/s, "
            f"size={ec['size']} fallback={','.join(ec.get('fallback_modes') or [])}). Each capture renders "
            f"{'6 faces plus a separate EnvMap luma capture pass' if has_luma else '6 faces'}; "
            f"raise cadence/throttle or skip when the scene is static if not needed every {med}s."
        )
        if ec.get("fps_in_capture_intervals", {}).get("mean") and ec.get("fps_in_non_capture_intervals", {}).get("mean"):
            a = ec["fps_in_capture_intervals"]["mean"]
            b = ec["fps_in_non_capture_intervals"]["mean"]
            rec.append(
                f"EnvCube indicative fps: capture-bearing PostFX intervals {a} fps vs non-capture {b} fps "
                f"(confounded by time drift; verify via A/B toggle in INI)."
            )
    # bursts
    bs = result.get("busiest_seconds", [])
    if bs and bs[0]["lines"] >= 200:
        rec.append(
            f"Log burst: busiest second {bs[0]['clock']} wrote {bs[0]['lines']} lines "
            f"({bs[0]['bytes']} B) dominated by " + ", ".join(f"{t['tag']}={t['lines']}" for t in bs[0]["top_tags"][:3]) +
            "; synchronous dbglog bursts on the render thread are hitch suspects."
        )
    # gaps
    gs = result.get("gaps", {})
    if gs.get("top_gaps"):
        g0 = gs["top_gaps"][0]
        rec.append(
            f"Stall candidates: largest adjacent-line gap {g0['gap_s']}s at {g0['prev_clock']}->{g0['next_clock']} "
            f"(lines {g0['prev_lineno']}->{g0['next_lineno']}, {g0['prev_tag']} -> {g0['next_tag']}); "
            f"{gs['count_gaps']} gaps >= {gs['min_gap_s']}s (mostly periodic MemPress/SysDump fill and startup loads)."
        )
    # markers
    mk = result.get("markers", {})
    if mk.get("probe_term_count"):
        nonzero = [p for p in mk["probe_terms"] if p["nonzero_code"]]
        rec.append(
            f"Termination markers: {mk['probe_term_count']} untimed [PROBE] TERM lines at EOF "
            f"({len(nonzero)} with nonzero code); log ends with orderly shutdown receipts, so treat TERM as exit probe, not crash."
        )
    return rec[:10]


# ----------------------------------------------------------------------------
# console rendering
# ----------------------------------------------------------------------------

def render_console(res: dict[str, Any], top: int) -> str:
    L: list[str] = []
    m = res["meta"]
    L.append("=== PERF LOG ANALYSIS ===")
    L.append(f"log: {m['path']}")
    L.append(f"size: {m['bytes']} B | lines: {m['total_lines']} (timed {m['timed_lines']}, untimed {m['untimed_lines']}, skipped {m['skipped_timed_lines']})")
    if m["first_clock"]:
        L.append(f"span: {m['first_clock']} -> {m['last_clock']} ({m['span_s']} s) | "
                 f"{m['lines_per_sec']} lines/s | {m['bytes_per_sec']} B/s | avg {m['avg_bytes_per_line']} B/line")
    if m["window"]["since"] or m["window"]["until"]:
        L.append(f"window filter: since={m['window']['since']} until={m['window']['until']}")

    t = res["tags"]
    L.append("")
    L.append(f"[1] TOP FLOOD TAGS by lines (distinct={t['distinct_tags']})")
    L.append(f"  {'#':>2} {'tag':<24} {'lines':>6} {'bytes':>9} {'%ln':>6} {'%B':>6} {'ln/s':>7} {'max/s':>6} {'act_s':>6}")
    for i, r in enumerate(t["top_by_lines"], 1):
        L.append(f"  {i:>2} {r['tag'][:24]:<24} {r['lines']:>6} {r['bytes']:>9} "
                 f"{r['pct_lines']:>6} {r['pct_bytes']:>6} {str(r['lines_per_sec']):>7} "
                 f"{r['max_lines_in_1s']:>6} {r['active_seconds']:>6}")
    L.append("  top by bytes:")
    for r in t["top_by_bytes"][:min(6, top)]:
        L.append(f"    {r['tag'][:24]:<24} {r['bytes']:>9} B ({r['pct_bytes']}%) {r['lines']} lines")

    bs = res["busiest_seconds"]
    if bs:
        L.append("")
        L.append("[1b] BUSIEST SECONDS")
        for s in bs[:5]:
            tags = ", ".join(f"{x['tag']}={x['lines']}" for x in s["top_tags"])
            L.append(f"  {s['clock']}  {s['lines']:>4} lines  {s['bytes']:>7} B  [{tags}]")

    g = res["gaps"]
    L.append("")
    L.append(f"[2] LARGEST ADJACENT-LINE GAPS (>= {g['min_gap_s']}s, count={g['count_gaps']}, backward={g['backward_steps']})")
    L.append(f"  gap stats: median={g['gap_stats']['median']}s p95={g['gap_stats']['p95']}s max={g['gap_stats']['max']}s")
    for x in g["top_gaps"]:
        L.append(f"  {x['gap_s']:>6}s  L{x['prev_lineno']}->{x['next_lineno']}  {x['prev_clock']} [{x['prev_tag']}] -> {x['next_clock']} [{x['next_tag']}]")
        L.append(f"         prev: {x['prev_text'][:120]}")
        L.append(f"         next: {x['next_text'][:120]}")
    ge = res.get("gaps_excluding_keepalive", {})
    if ge.get("top_gaps"):
        L.append(f"  excluding periodic MemPress/SysDump (top {min(5, len(ge['top_gaps']))}):")
        for x in ge["top_gaps"][:5]:
            L.append(f"    {x['gap_s']:>6}s  L{x['prev_lineno']}->{x['next_lineno']}  {x['prev_clock']} [{x['prev_tag']}] -> {x['next_clock']} [{x['next_tag']}]")

    sd = res["sysdump"]
    L.append("")
    L.append(f"[3] SysDump CADENCE (count={sd.get('count', 0)})")
    if sd.get("count", 0):
        wi = sd["wall_interval_s"]; tr = sd["t_rate"]; ff = sd["frame_field"]
        L.append(f"  wall interval s: min={wi['min']} median={wi['median']} mean={wi['mean']} p95={wi['p95']} max={wi['max']}")
        L.append(f"  t= delta ms: median={sd['t_delta_ms']['median']}  t-rate (dt_ms/wall_ms): median={tr['median']} min={tr['min']} max={tr['max']}")
        L.append(f"  frame= field: range {ff['min']}..{ff['max']} | raw delta median={ff['raw_delta_stats']['median']} "
                 f"neg={ff['negative_raw_deltas']} maxAbs={ff['max_abs_raw_delta']}")
        L.append(f"  frame= wrap16 rate/s: min={ff['wrap16_rate_per_s_stats']['min']} median={ff['wrap16_rate_per_s_stats']['median']} max={ff['wrap16_rate_per_s_stats']['max']}")
        L.append(f"  NOTE: {ff['note']}")
        L.append(f"  clk: {sd['clk']['first']}..{sd['clk']['last']} ({sd['clk']['distinct']} distinct)")

    pf = res["postfx_fps"]
    L.append("")
    L.append(f"[4] POSTFX-REPORT FRAME RATE (lines={pf.get('count', 0)})")
    if pf.get("count", 0) >= 2:
        fs = pf["fps_stats"]
        L.append(f"  {pf['first_clock']} frame={pf['first_frame']} -> {pf['last_clock']} frame={pf['last_frame']} "
                 f"(+{pf['total_frames']} frames in {pf['span_s']}s = avg {pf['avg_fps']} fps)")
        L.append(f"  interval fps: min={fs['min']} median={fs['median']} mean={fs['mean']} p95={fs['p95']} max={fs['max']}")
        for name, th in pf.get("thirds", {}).items():
            L.append(f"  {name:<12} {th['from']}..{th['to']}: weighted={th['fps_weighted']} fps mean={th['fps_mean']} range={th['fps_min']}..{th['fps_max']}")
        L.append("  lowest intervals:")
        for x in pf["lowest_intervals"]:
            L.append(f"    {x['from_clock']}..{x['to_clock']}  dt={x['dt_s']}s dframe={x['dframe']} -> {x['fps']} fps")
        L.append("  last intervals:")
        for x in pf["intervals"][-4:]:
            L.append(f"    {x['from_clock']}..{x['to_clock']}  dt={x['dt_s']}s dframe={x['dframe']} -> {x['fps']} fps")
    else:
        L.append(f"  {pf.get('note', 'no data')}")

    mp = res["mempress"]
    L.append("")
    L.append(f"[5] MemPress GROWTH (samples={mp.get('count', 0)})")
    if mp.get("count", 0) >= 2:
        g = mp["growth"]
        L.append(f"  {mp['first_clock']} -> {mp['last_clock']} ({mp['span_s']}s)")
        L.append(f"  priv {mp['first']['priv_kb']}K -> {mp['last']['priv_kb']}K (+{g['priv_mb']} MB, {g['priv_rate_mb_min']} MB/min, {g['priv_rate_kb_s']} KB/s)")
        L.append(f"  ws   {mp['first']['ws_kb']}K -> {mp['last']['ws_kb']}K (+{g['ws_mb']} MB, {g['ws_rate_mb_min']} MB/min)")
        L.append(f"  va   {mp['first']['va_used_kb']}K -> {mp['last']['va_used_kb']}K | sysCommit +{g['sysCommit_kb']}K")
        L.append(f"  peak priv={mp['peak']['priv_kb']}K ws={mp['peak']['ws_kb']}K maxFree min={mp['peak']['maxFree_min_kb']}K (first {mp['peak']['maxFree_first_kb']}K -> last {mp['peak']['maxFree_last_kb']}K)")
        ij = mp["interval_d_priv_kb"]
        L.append(f"  per-interval d_priv KB: min={ij['min']} median={ij['median']} max={ij['max']} | rate KB/s median={mp['interval_rate_kb_s']['median']} max={mp['interval_rate_kb_s']['max']}")
        if mp.get("biggest_jump"):
            bj = mp["biggest_jump"]
            L.append(f"  biggest jump: {bj['clock']} +{bj['d_priv_kb']}K in {bj['dt_s']}s ({bj['priv_from_kb']}K -> {bj['priv_to_kb']}K)")
        st = mp.get("steady_after_warmup") or {}
        if st:
            L.append(f"  steady after warmup {st['window'][0]}..{st['window'][1]} ({st['span_s']}s): priv +{st['priv_delta_kb']}K ({st['priv_rate_mb_min']} MB/min), ws +{st['ws_delta_kb']}K ({st['ws_rate_mb_min']} MB/min)")
    else:
        L.append("  no MemPress samples")

    env = res["env"]
    ec = env["envcube"]; em = env["envmap"]
    L.append("")
    L.append("[6] EnvCube / EnvMap / EnvCapture")
    L.append(f"  EnvCube created={ec['created_count']} captures={ec['capture_count']} span={ec['capture_span_s']}s "
             f"({ec['captures_per_sec']}/s) size={ec['size']} fallback={ec['fallback_modes']}")
    ci = ec["capture_interval_s"]
    L.append(f"  EnvCube capture interval s: min={ci['min']} median={ci['median']} mean={ci['mean']} max={ci['max']}")
    bl = ec["burst_lines_pm250ms"]
    L.append(f"  lines within +-250ms of capture: median={bl['median']} max={bl['max']} (baseline rate {m.get('lines_per_sec')} lines/s)")
    L.append(f"  indicative fps: capture-window={ec['fps_in_capture_intervals']['mean']} vs non-capture={ec['fps_in_non_capture_intervals']['mean']}")
    L.append(f"  EnvMap: {em['counts']} | luma captures={em['luma_captures']} interval median={em['luma_interval_s']['median']}s avg={em['luma_avg_range']} max={em['luma_max_range']}")
    L.append(f"  EnvCapture tag lines={env['env_capture_tag_lines']} | total capture events (luma+envcube)={env['capture_events_total']}")

    wf = res["wfstage"]
    L.append("")
    L.append(f"[7] WfStage (lines={wf['total_lines']}, armed={wf['armed_count']}, stage_events={wf['stage_events']}, episodes={wf['episodes']})")
    if wf["armed"]:
        a0 = wf["armed"][0]
        L.append(f"  armed stages={','.join(a0['stages'])} max={a0['max']} gate={a0['gate']}")
    L.append("  stage transitions: " + ", ".join(f"{s['stage']}={s['count']}" for s in wf["stage_transition_counts"]))
    if wf["episode_ranges"]:
        L.append("  episodes: " + ", ".join(f"{e['start']}..{e['end']}({e['stages']})" for e in wf["episode_ranges"][:6]))

    rc = res["receipts"]
    L.append("")
    L.append("[8] RECEIPT RATES")
    L.append(f"  {'tag':<12} {'count':>5} {'window/s':>9} {'active/s':>9} {'active_span':>11} {'max/s':>5} {'max@':>12}  subtypes")
    for tag in RECEIPT_TAGS:
        d = rc["tags"][tag]
        sub = ",".join(f"{x['key']}={x['count']}" for x in d["subtypes"][:3])
        L.append(f"  {tag:<12} {d['count']:>5} {str(d['rate_per_window_s']):>9} {str(d['rate_per_active_s']):>9} "
                 f"{str(d['active_span_s']):>11} {d['max_lines_in_1s']:>5} {str(d['max_burst_clock']):>12}  {sub}")

    mk = res["markers"]
    L.append("")
    L.append(f"[9] MARKERS / TERMINATION (markers={mk['marker_count']}, probe_term={mk['probe_term_count']}, untimed={mk['untimed_count']})")
    for p in mk["probe_terms"]:
        L.append(f"  L{p['lineno']} {p['clock'] or '(untimed)'} PROBE TERM code={p['code']} extra={p['extra']} caller={p['caller'][:80]}")
    if mk["other_marker_count"]:
        L.append(f"  other markers: {mk['other_marker_count']}")
        for o in mk["other_markers"][:6]:
            L.append(f"    L{o['lineno']} {o['clock'] or '(untimed)'} {o['text'][:120]}")
    if mk["crash_indicators"]:
        L.append(f"  crash/fatal indicators: {len(mk['crash_indicators'])}")
    else:
        L.append("  crash/fatal indicators: 0")
    if mk.get("shutdown_notice_markers"):
        L.append(f"  shutdown notice markers: {len(mk['shutdown_notice_markers'])} (normal DLL_DETACH/process-terminating)")
    lv = res.get("logvol", {})
    if lv.get("present"):
        L.append(f"  [LogVol] self-report: {lv.get('span_s')}s lines={lv.get('lines')} bytes={lv.get('bytes')} "
                 f"{lv.get('lines_per_sec')} lines/s {lv.get('bytes_per_sec')} B/s")

    L.append("")
    L.append("[10] RECOMMENDATIONS")
    for i, r in enumerate(res["recommendations"], 1):
        L.append(f"  {i}. {r}")
    return "\n".join(L)


# ----------------------------------------------------------------------------
# CLI
# ----------------------------------------------------------------------------

def analyze(path: Path, since: float | None, until: float | None, top: int, min_gap: float) -> dict[str, Any]:
    recs, untimed, markers, logvol_line, meta = parse_log(path, since, until)
    res: dict[str, Any] = {"meta": meta}
    res["tags"] = analyze_tags(recs, top)
    res["busiest_seconds"] = analyze_busiest_seconds(recs, max(5, min(top, 10)))
    res["gaps"] = analyze_gaps(recs, min_gap, top)
    res["gaps_excluding_keepalive"] = analyze_gaps(recs, min_gap, min(top, 10), keepalive=KEEPALIVE_TAGS)
    res["sysdump"] = analyze_sysdump(recs)
    res["postfx_fps"] = analyze_postfx_fps(recs)
    res["mempress"] = analyze_mempress(recs)
    res["env"] = analyze_env(recs)
    res["wfstage"] = analyze_wfstage(recs)
    res["receipts"] = analyze_receipts(recs)
    res["markers"] = analyze_markers(markers, untimed)
    res["logvol"] = analyze_logvol(logvol_line)
    res["recommendations"] = build_recommendations(res)
    return res


def parse_args(argv: list[str]) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description="Analyze skygfx_dbg.log for performance stalls, floods, memory and cadence.")
    ap.add_argument("--log", default=r"E:\games\gtasa_skygfx_plus\skygfx_dbg.log", help="path to skygfx_dbg.log")
    ap.add_argument("--top", type=int, default=25, help="number of rows in top lists (default 25)")
    ap.add_argument("--json", dest="json_out", default=None, help="write full analysis JSON to this path")
    ap.add_argument("--since", type=parse_clock_arg, default=None, help="window start HH:MM:SS[.mmm]")
    ap.add_argument("--until", type=parse_clock_arg, default=None, help="window end HH:MM:SS[.mmm] (inclusive)")
    ap.add_argument("--min-gap", type=float, default=0.5, help="min adjacent-line gap in seconds to report (default 0.5)")
    ap.add_argument("--quiet", action="store_true", help="suppress console summary (JSON only)")
    return ap.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv if argv is not None else sys.argv[1:])
    p = Path(args.log)
    if not p.is_file():
        print(f"error: log not found: {p}", file=sys.stderr)
        return 1
    if args.top < 1:
        print("error: --top must be >= 1", file=sys.stderr)
        return 1
    if args.min_gap < 0:
        print("error: --min-gap must be >= 0", file=sys.stderr)
        return 1
    if args.since is not None and args.until is not None and args.since > args.until:
        print("error: --since is after --until", file=sys.stderr)
        return 1
    try:
        res = analyze(p, args.since, args.until, args.top, args.min_gap)
    except Exception as ex:  # noqa: BLE001
        print(f"error: {ex}", file=sys.stderr)
        return 1
    if args.json_out:
        out = Path(args.json_out)
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(json.dumps(res, indent=2, ensure_ascii=False), encoding="utf-8")
    if not args.quiet:
        print(render_console(res, args.top))
        if args.json_out:
            print(f"\nJSON written: {args.json_out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
