#!/usr/bin/env python3
"""Scan ShareX GTA SA screenshot batches for known visual artifact classes.

Heuristic, stdlib + optional Pillow/numpy. Designed for the skyfx_plus
debug loop (game not required). Read-only on screenshots/logs.

Examples:
  python tools/visual_artifact_scan.py --since "2026-12-26 20:18:10" --limit 40
  python tools/visual_artifact_scan.py --dir .../2026-12 --since 20:18:10 --json --strict
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import math
import os
import re
import sys
from pathlib import Path
from typing import Any

try:
    from PIL import Image  # type: ignore
except Exception:  # pragma: no cover
    Image = None  # type: ignore

try:
    import numpy as np  # type: ignore
except Exception:  # pragma: no cover
    np = None  # type: ignore

# Log parsing (small subset borrowed from tools/live_correlate.py style)
LOG_RE = re.compile(
    r"^\[(?P<h>\d{2}):(?P<m>\d{2}):(?P<s>\d{2})\.(?P<ms>\d{3})\]\s+"
    r"\[(?P<level>[^\]]+)\]\s+(?P<rest>.*)$"
)
TAG_RE = re.compile(r"\[([A-Za-z0-9_\-]+)\]")

DEFAULT_DIR = r"C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12"
DEFAULT_REFS = r"C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-06"
DEFAULT_LOG = r"E:\games\gtasa_skygfx_plus\skygfx_dbg.log"
DEFAULT_OUT = "docs/reports/visual-artifact-scan.md"

# Categories considered "critical" for --strict exit code.
CRITICAL = {
    "blue_rect_block",
    "bubble_particles",
    "white_wedge",
    "flat_cyan_sky",
    "washed_bright",
}

# Receipt tags worth surfacing when correlating shot mtime to log.
RECEIPT_TAGS = {
    "UISkin", "VehRefl", "SysDump", "BldPbrTex", "SpriteQuad", "Tonemap",
    "Tonemap-L1", "ColourFilter_Modern", "IVGrade", "DrawIVGrade",
    "PBR-Ambient", "PostFX", "PostFX-REPORT", "WfStage", "SkyRT", "Sky",
    "SESSION", "Preset", "Config", "VehGlassRefl", "ShadowState",
}


def eprint(msg: str) -> None:
    print(msg, file=sys.stderr)


def safe_float(v: Any, default: float = 0.0) -> float:
    try:
        return float(v)
    except Exception:
        return default


def parse_log_ts_seconds(h: str, m: str, s: str, ms: str) -> float:
    return int(h) * 3600 + int(m) * 60 + int(s) + int(ms) / 1000.0


def fmt_hms(sec: float) -> str:
    sec = max(0.0, sec) % (24 * 3600)
    h = int(sec // 3600)
    m = int((sec % 3600) // 60)
    s = sec % 60
    return f"{h:02d}:{m:02d}:{s:06.3f}"


def is_gta_shot(path: Path) -> bool:
    n = path.name.lower()
    return n.startswith("gta_sa_") and n.rsplit(".", 1)[-1] in {"jpg", "jpeg", "png"}


def shot_time(path: Path) -> dt.datetime:
    return dt.datetime.fromtimestamp(path.stat().st_mtime)


def shot_wall_seconds(path: Path) -> float:
    t = shot_time(path)
    return t.hour * 3600 + t.minute * 60 + t.second + t.microsecond / 1_000_000


def parse_since(value: str | None, *, now: dt.datetime | None = None) -> dt.datetime | None:
    if value is None:
        return None
    v = value.strip()
    if not v:
        return None
    now = now or dt.datetime.now()
    # relative minutes
    if re.fullmatch(r"\d+(?:\.\d+)?", v):
        return now - dt.timedelta(minutes=float(v))
    # time only HH:MM or HH:MM:SS
    m = re.fullmatch(r"(\d{1,2}):(\d{2})(?::(\d{2}))?", v)
    if m:
        hh, mm, ss = int(m.group(1)), int(m.group(2)), int(m.group(3) or 0)
        return now.replace(hour=hh, minute=mm, second=ss, microsecond=0)
    # full datetime
    for fmt in ("%Y-%m-%d %H:%M:%S", "%Y-%m-%d %H:%M", "%Y-%m-%dT%H:%M:%S"):
        try:
            return dt.datetime.strptime(v, fmt)
        except Exception:
            pass
    raise ValueError(f"unrecognized --since value: {value!r}")


def parse_since_end(value: str | None, *, now: dt.datetime | None = None) -> dt.datetime | None:
    # Optional convenience: "HH:MM:SS-HH:MM:SS" not used by CLI but handy internally.
    return None


def collect_shots(directory: Path, since: dt.datetime | None, limit: int | None) -> list[Path]:
    if not directory.exists():
        return []
    shots = [p for p in directory.iterdir() if p.is_file() and is_gta_shot(p)]
    if since is not None:
        # If since has no date component confusion, compare absolute mtime.
        shots = [p for p in shots if shot_time(p) >= since]
    shots.sort(key=lambda p: (p.stat().st_mtime_ns, p.name.lower()))
    if limit is not None and limit >= 0:
        shots = shots[:limit]
    return shots


def _require_image_deps() -> None:
    if Image is None or np is None:
        raise RuntimeError(
            "Pillow and numpy are required for image analysis. "
            "Install with: pip install pillow numpy"
        )


def box_blur(arr: "np.ndarray", k: int) -> "np.ndarray":
    """Separable box blur for 2D float arrays (numpy-only)."""
    k = max(1, int(k))
    if k % 2 == 0:
        k += 1
    pad = k // 2
    c = np.pad(arr, ((0, 0), (pad + 1, pad)), mode="edge")
    cs = np.cumsum(c, axis=1)
    out = (cs[:, k:] - cs[:, :-k]) / k
    c2 = np.pad(out, ((pad + 1, pad), (0, 0)), mode="edge")
    cs2 = np.cumsum(c2, axis=0)
    out2 = (cs2[k:, :] - cs2[:-k, :]) / k
    return out2


def luma(arr: "np.ndarray") -> "np.ndarray":
    return 0.2126 * arr[..., 0] + 0.7152 * arr[..., 1] + 0.0722 * arr[..., 2]


def saturation(arr: "np.ndarray") -> "np.ndarray":
    mx = arr.max(axis=2)
    mn = arr.min(axis=2)
    return np.where(mx > 0, (mx - mn) / np.maximum(mx, 1.0), 0.0)


def rgb_mean_hex(rgb: "np.ndarray") -> str:
    r, g, b = [int(max(0, min(255, round(float(x))))) for x in rgb[:3]]
    return f"#{r:02X}{g:02X}{b:02X}"


def _crop_frac(arr: "np.ndarray", x0: float, x1: float, y0: float, y1: float) -> "np.ndarray":
    h, w = arr.shape[:2]
    xa = max(0, min(w, int(w * x0)))
    xb = max(0, min(w, int(w * x1)))
    ya = max(0, min(h, int(h * y0)))
    yb = max(0, min(h, int(h * y1)))
    if xb <= xa or yb <= ya:
        return arr[0:0, 0:0]
    return arr[ya:yb, xa:xb]


def basic_stats(arr: "np.ndarray") -> dict[str, float]:
    if arr.size == 0:
        return {"luma_mean": 0, "luma_p50": 0, "luma_p95": 0, "luma_std": 0, "sat_mean": 0,
                "mean_r": 0, "mean_g": 0, "mean_b": 0}
    a = arr.astype(np.float32)
    lum = luma(a)
    sat = saturation(a)
    mean_rgb = a.reshape(-1, 3).mean(axis=0)
    return {
        "mean_r": float(mean_rgb[0]),
        "mean_g": float(mean_rgb[1]),
        "mean_b": float(mean_rgb[2]),
        "luma_mean": float(lum.mean()),
        "luma_p50": float(np.percentile(lum, 50)),
        "luma_p95": float(np.percentile(lum, 95)),
        "luma_std": float(lum.std()),
        "sat_mean": float(sat.mean()),
    }


def _ratio(a: float, b: float) -> float:
    lo = min(a, b)
    hi = max(a, b)
    if lo <= 1e-6:
        return float("inf") if hi > 1e-6 else 1.0
    return hi / lo


def detect_sky(arr: "np.ndarray") -> dict[str, Any]:
    """Sky flatness/cyan/seam metrics from top band."""
    h, w = arr.shape[:2]
    sky = arr[: max(1, int(h * 0.25)), :, :].astype(np.float32)
    lum = luma(sky)
    top = arr[: max(1, int(h * 0.10)), :, :].reshape(-1, 3).mean(axis=0)
    bot = arr[int(h * 0.18): max(int(h * 0.18) + 1, int(h * 0.25)), :, :].reshape(-1, 3).mean(axis=0)
    sky_mean = sky.reshape(-1, 3).mean(axis=0)

    # hue-ish variance (low => flat). Use channel spread across sky.
    sky_r, sky_g, sky_b = sky[..., 0], sky[..., 1], sky[..., 2]
    hue_var = float(np.std(sky_r - sky_b) + np.std(sky_g - sky_r))
    # also overall color std
    color_std = float(np.std(sky.reshape(-1, 3), axis=0).mean())

    # seam/banding: row-mean deltas in sky
    row_means = lum.mean(axis=1)
    row_diffs = np.abs(np.diff(row_means)) if len(row_means) > 1 else np.array([0.0])
    seam_max = float(row_diffs.max())
    seam_p95 = float(np.percentile(row_diffs, 95))
    seam_mean = float(row_diffs.mean())
    # count "band" steps: large row jumps
    band_steps = int((row_diffs > max(2.5, seam_mean * 4)).sum())

    # cyan score: B and G noticeably above R, and B/G high
    r, g, b = [float(x) for x in sky_mean]
    cyan_score = float(((g - r) + (b - r)) / 2.0)
    cyanish = (b > r + 8) and (g > r + 2)

    # flatness: top~bot and low hue variance
    top_bot_delta = float(np.linalg.norm(top - bot))
    flat = (top_bot_delta < 18.0 and hue_var < 45.0)
    very_flat = (top_bot_delta < 10.0 and hue_var < 35.0)

    flags: list[str] = []
    if cyanish and (flat or cyan_score > 18):
        flags.append("flat_cyan_sky")
    if band_steps >= 3 and seam_max > 5.0:
        flags.append("sky_banding")
    # horizontal seam: one very strong jump
    if seam_max > 20.0 and seam_p95 < seam_max * 0.25:
        flags.append("sky_seam")

    return {
        "sky_mean_rgb": [round(x, 1) for x in sky_mean.tolist()],
        "sky_hex": rgb_mean_hex(sky_mean),
        "sky_top_rgb": [round(x, 1) for x in top.tolist()],
        "sky_bot_rgb": [round(x, 1) for x in bot.tolist()],
        "sky_top_bot_delta": round(top_bot_delta, 2),
        "sky_hue_var": round(hue_var, 2),
        "sky_color_std": round(color_std, 2),
        "sky_seam_max": round(seam_max, 2),
        "sky_seam_p95": round(seam_p95, 3),
        "sky_band_steps": band_steps,
        "sky_cyan_score": round(cyan_score, 2),
        "flags": flags,
    }


def detect_blue_rect_block(arr: "np.ndarray") -> dict[str, Any]:
    """Detect translucent pale-blue rectangular block near right edge/horizon.

    Heuristic: in ROI y=25%-60%, x=55%-100%, find low-texture blue-cyan blocks
    that touch the right edge and form a large rectangular-ish region.
    """
    h, w = arr.shape[:2]
    y0, y1, x0, x1 = int(h * 0.25), int(h * 0.62), int(w * 0.55), w
    roi = arr[y0:y1, x0:x1, :].astype(np.float32)
    if roi.size == 0:
        return {"flags": [], "blue_block_score": 0.0}
    lum = luma(roi)
    R, G, B = roi[..., 0], roi[..., 1], roi[..., 2]
    # pale blue/cyan: blue/green elevated over red, not too dark/bright
    blue = (B > R + 8) & (G > R - 10) & (B > 70) & (lum > 75) & (lum < 215)

    bh, bw = 16, 16
    H, W = lum.shape
    gh, gw = H // bh, W // bw
    if gh < 2 or gw < 2:
        return {"flags": [], "blue_block_score": 0.0}
    block_std = np.zeros((gh, gw), dtype=np.float32)
    block_blue = np.zeros((gh, gw), dtype=np.float32)
    for i in range(gh):
        for j in range(gw):
            sl = lum[i * bh:(i + 1) * bh, j * bw:(j + 1) * bw]
            sb = blue[i * bh:(i + 1) * bh, j * bw:(j + 1) * bw]
            block_std[i, j] = float(sl.std())
            block_blue[i, j] = float(sb.mean())

    cand = (block_blue > 0.60) & (block_std < 8.0)
    cov = float(cand.mean() * 100.0)
    flags: list[str] = []
    score = 0.0
    bbox = None
    right_edge_rows = 0
    rectangularity = 0.0
    if cand.any():
        ys, xs = np.where(cand)
        x_min, x_max, y_min, y_max = int(xs.min()), int(xs.max()), int(ys.min()), int(ys.max())
        bbox = [x_min, y_min, x_max, y_max]
        area = (x_max - x_min + 1) * (y_max - y_min + 1)
        rectangularity = float(cand[ys.min():ys.max() + 1, xs.min():xs.max() + 1].mean()) if area > 0 else 0.0
        right_edge_rows = int(cand[:, -3:].any(axis=1).sum())
        touches_right = x_max >= gw - 2
        # "block" = touches right edge, sizeable, fairly rectangular, not just a thin strip
        width_frac = (x_max - x_min + 1) / max(1, gw)
        height_frac = (y_max - y_min + 1) / max(1, gh)
        score = cov * (0.5 + rectangularity / 2.0)
        if touches_right and cov >= 8.0 and rectangularity >= 0.55 and width_frac >= 0.15 and height_frac >= 0.15:
            flags.append("blue_rect_block")
        elif touches_right and cov >= 20.0 and rectangularity >= 0.45:
            # softer: big uniform blue region stuck to right edge (still suspicious)
            flags.append("blue_rect_block")

    return {
        "blue_block_cov_pct": round(cov, 2),
        "blue_block_score": round(score, 2),
        "blue_block_bbox_grid": bbox,
        "blue_block_rectangularity": round(rectangularity, 3),
        "blue_block_right_edge_rows": right_edge_rows,
        "flags": flags,
    }


def detect_white_wedge(arr: "np.ndarray") -> dict[str, Any]:
    """Detect translucent white/grey wedge/triangle artifact.

    Heuristic: large bright low-saturation region in mid-frame with a tapered
    vertical profile (wedge-like).
    """
    h, w = arr.shape[:2]
    a = arr.astype(np.float32)
    lum = luma(a)
    sat = saturation(a)
    R, G, B = a[..., 0], a[..., 1], a[..., 2]
    mask = (lum > 130) & (sat < 0.18) & (np.abs(R - G) < 25) & (np.abs(G - B) < 30)
    # exclude very top (sky) and bottom HUD
    mask[: int(h * 0.12), :] = False
    mask[int(h * 0.85):, :] = False

    flags: list[str] = []
    cov = float(mask.mean() * 100.0)
    profile = None
    taper = 0.0
    bbox = None
    if mask.any():
        ys, xs = np.where(mask)
        bbox = [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())]
        row_cov = mask.mean(axis=1)
        active = np.where(row_cov > 0.05)[0]
        if len(active) > 10:
            n = len(active)
            top_cov = float(row_cov[active[: n // 3]].mean())
            mid_cov = float(row_cov[active[n // 3: 2 * n // 3]].mean())
            bot_cov = float(row_cov[active[2 * n // 3:]].mean())
            profile = {"top": round(top_cov, 3), "mid": round(mid_cov, 3), "bot": round(bot_cov, 3)}
            taper = float(max(top_cov - bot_cov, bot_cov - top_cov))
        else:
            profile = None
    # wedge: big coverage, clear taper
    if cov >= 8.0 and taper >= 0.25:
        flags.append("white_wedge")
    elif cov >= 15.0 and taper >= 0.15:
        flags.append("white_wedge")

    return {
        "white_wedge_cov_pct": round(cov, 2),
        "white_wedge_taper": round(taper, 3),
        "white_wedge_profile": profile,
        "white_wedge_bbox": bbox,
        "flags": flags,
    }


def detect_bubbles(arr: "np.ndarray") -> dict[str, Any]:
    """Detect floating circular bubble/droplet particle candidates.

    Heuristic (weak): count small bright blob peaks in sky/upper frame with
    local contrast ring. This can false-positive on busy foliage/highlights.
    """
    h, w = arr.shape[:2]
    # downscale for speed/stability
    im = Image.fromarray(arr.astype(np.uint8))
    im_small = im.resize((960, 540), Image.Resampling.BILINEAR if hasattr(Image, "Resampling") else Image.BILINEAR)
    a = np.asarray(im_small).astype(np.float32)
    lum = luma(a)
    H, W = lum.shape
    sky_roi = lum[: int(H * 0.55), :]
    small = box_blur(sky_roi, 5)
    big = box_blur(sky_roi, 25)
    dog = small - big

    peaks: list[tuple[int, int, float, float]] = []
    H2, W2 = dog.shape
    # stride 2 for speed
    for y in range(6, H2 - 6, 2):
        for x in range(6, W2 - 6, 2):
            v = float(dog[y, x])
            if v < 8.0:
                continue
            window = dog[y - 3:y + 4, x - 3:x + 4]
            if v >= float(window.max()) - 0.01:
                inner = float(dog[y - 2:y + 3, x - 2:x + 3].mean())
                outer_vals = []
                for dy in range(-6, 7):
                    for dx in range(-6, 7):
                        r2 = dy * dy + dx * dx
                        if 16 <= r2 <= 36:
                            outer_vals.append(float(dog[y + dy, x + dx]))
                outer_mean = float(np.mean(outer_vals)) if outer_vals else 0.0
                contrast = inner - outer_mean
                if contrast > 5.0:
                    peaks.append((x, y, v, contrast))

    # de-dup by distance
    peaks.sort(key=lambda t: -t[2])
    filtered: list[tuple[int, int, float, float]] = []
    for x, y, v, c in peaks:
        if any((x - x2) ** 2 + (y - y2) ** 2 < 64 for x2, y2, _, _ in filtered):
            continue
        filtered.append((x, y, v, c))

    bubble_score = len(filtered)
    flags: list[str] = []
    # Threshold tuned as heuristic; see report limitations.
    # Catches the known 2026-12-26 bubble case (gpY8dENDlB ~167) but may also
    # flag busy foliage/highlight scenes (false positives).
    if bubble_score >= 160:
        flags.append("bubble_particles")

    return {
        "bubble_score": bubble_score,
        "bubble_peaks_raw": len(peaks),
        "flags": flags,
        "bubble_note": "heuristic: bright-ring blob count in upper frame; may false-positive on foliage/highlights",
    }


def detect_noise(arr: "np.ndarray") -> dict[str, Any]:
    """Noise/speckle severity on road/grass/terrain (high-frequency local variance)."""
    h, w = arr.shape[:2]
    a = arr.astype(np.float32)
    lum = luma(a)

    # road/ground band
    road = lum[int(h * 0.55):int(h * 0.88), int(w * 0.15):int(w * 0.85)]
    if road.size == 0:
        road = lum[int(h * 0.5):, :]
    # High-frequency proxy: mean absolute neighbor diffs (cheap gradient magnitude).
    dx = np.abs(np.diff(road, axis=1))
    dy = np.abs(np.diff(road, axis=0))
    noise = float((dx.mean() + dy.mean()) / 2.0)
    noise_p95 = float(np.percentile(dx, 95)) if dx.size else 0.0

    # local block variance (speckle): 8x8 blocks
    bh, bw = 8, 8
    H, W = road.shape
    gh, gw = H // bh, W // bw
    vars_ = []
    for i in range(gh):
        for j in range(gw):
            b = road[i * bh:(i + 1) * bh, j * bw:(j + 1) * bw]
            vars_.append(float(b.var()))
    block_var_mean = float(np.mean(vars_)) if vars_ else 0.0
    block_var_p90 = float(np.percentile(vars_, 90)) if vars_ else 0.0

    flags: list[str] = []
    # Thresholds: tuned from observed batch (quiet ~1.2, noisy ~2.5-3.5)
    if noise >= 2.8 or block_var_mean >= 180:
        flags.append("noise_speckle")
    elif noise >= 2.2:
        flags.append("noise_speckle_mild")

    return {
        "noise_score": round(noise, 3),
        "noise_dx_p95": round(noise_p95, 3),
        "noise_block_var_mean": round(block_var_mean, 2),
        "noise_block_var_p90": round(block_var_p90, 2),
        "flags": flags,
    }


def detect_grass(arr: "np.ndarray") -> dict[str, Any]:
    """Lime/yellow-green grass oversaturation."""
    h, w = arr.shape[:2]
    a = arr.astype(np.float32)
    # grass/terrain regions: lower half, sides + center-bottom
    regions = [
        a[int(h * 0.55):int(h * 0.92), int(w * 0.00):int(w * 0.45), :],
        a[int(h * 0.55):int(h * 0.92), int(w * 0.55):int(w * 1.00), :],
    ]
    grass = np.concatenate([r.reshape(-1, 3) for r in regions if r.size], axis=0)
    if grass.size == 0:
        return {"flags": [], "grass_lime_pct": 0.0}
    R, G, B = grass[:, 0], grass[:, 1], grass[:, 2]
    mx = np.maximum(np.maximum(R, G), B)
    mn = np.minimum(np.minimum(R, G), B)
    sat = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1), 0)
    lum = 0.2126 * R + 0.7152 * G + 0.0722 * B

    # "lime/yellow-green": green channel dominant, some yellow tilt, high sat, not too dark
    green_dom = (G > R + 8) & (G > B + 8) & (lum > 35) & (lum < 220)
    lime = green_dom & (sat > 0.45) & (R > 30)  # yellow-green/lime tends to have some R
    yellow_green = (G > R + 5) & (G > B + 15) & (R > B + 10) & (sat > 0.45) & (lum > 40)

    lime_mask = lime | yellow_green
    green_pct = float(green_dom.mean() * 100.0)
    lime_pct = float(lime_mask.mean() * 100.0)
    lime_sat = float(sat[lime_mask].mean()) if lime_mask.any() else 0.0
    green_sat = float(sat[green_dom].mean()) if green_dom.any() else 0.0

    flags: list[str] = []
    # flag when there's a meaningful amount of very saturated lime/yellow-green
    if lime_pct >= 1.5 and lime_sat >= 0.50:
        flags.append("grass_lime_oversat")
    elif lime_pct >= 0.8 and lime_sat >= 0.55:
        flags.append("grass_lime_oversat")

    return {
        "grass_green_pct": round(green_pct, 2),
        "grass_lime_pct": round(lime_pct, 2),
        "grass_lime_sat": round(lime_sat, 3),
        "grass_green_sat": round(green_sat, 3),
        "flags": flags,
    }


def compute_baseline(ref_dir: Path, max_refs: int = 60) -> dict[str, Any]:
    """Compute baseline stats from reference screenshots."""
    if Image is None or np is None or not ref_dir.exists():
        return {"available": False, "reason": "refs unavailable or deps missing"}
    files = sorted([p for p in ref_dir.iterdir() if p.is_file() and is_gta_shot(p)])
    # sample evenly if too many
    if len(files) > max_refs:
        step = len(files) / max_refs
        files = [files[int(i * step)] for i in range(max_refs)]
    stats = []
    for f in files:
        try:
            with Image.open(f) as im:
                arr = np.asarray(im.convert("RGB")).astype(np.float32)
            s = basic_stats(arr)
            # keep gameplay-like refs
            if 30 <= s["luma_mean"] <= 170 and s["luma_std"] > 10:
                s["name"] = f.name
                stats.append(s)
        except Exception:
            continue
    if not stats:
        return {"available": False, "reason": "no usable reference shots", "count": 0}

    def med(key: str) -> float:
        vals = sorted(s[key] for s in stats)
        return float(vals[len(vals) // 2])

    def p75(key: str) -> float:
        vals = sorted(s[key] for s in stats)
        return float(vals[int(len(vals) * 0.75)])

    def p25(key: str) -> float:
        vals = sorted(s[key] for s in stats)
        return float(vals[int(len(vals) * 0.25)])

    return {
        "available": True,
        "count": len(stats),
        "luma_mean_med": round(med("luma_mean"), 2),
        "luma_mean_p25": round(p25("luma_mean"), 2),
        "luma_mean_p75": round(p75("luma_mean"), 2),
        "luma_p50_med": round(med("luma_p50"), 2),
        "luma_p95_med": round(med("luma_p95"), 2),
        "luma_std_med": round(med("luma_std"), 2),
        "sat_mean_med": round(med("sat_mean"), 4),
        "sat_mean_p25": round(p25("sat_mean"), 4),
        "sat_mean_p75": round(p75("sat_mean"), 4),
    }


def detect_washed(stats: dict[str, float], baseline: dict[str, Any]) -> dict[str, Any]:
    """Over-bright/washed look vs old refs."""
    flags: list[str] = []
    info: dict[str, Any] = {"flags": flags}
    if not baseline.get("available"):
        # fallback absolute heuristic
        lm = stats["luma_mean"]
        std = stats["luma_std"]
        sat = stats["sat_mean"]
        washed_abs = (lm >= 85 and std <= 38 and sat <= 0.32)
        info.update({"washed_baseline": "none", "washed_abs": washed_abs})
        if washed_abs:
            flags.append("washed_bright")
        return info

    lm = stats["luma_mean"]
    p50 = stats["luma_p50"]
    std = stats["luma_std"]
    sat = stats["sat_mean"]
    # Compare to baseline medians
    lm_delta = lm - float(baseline["luma_mean_med"])
    p50_delta = p50 - float(baseline["luma_p50_med"])
    std_delta = std - float(baseline["luma_std_med"])
    sat_delta = sat - float(baseline["sat_mean_med"])

    # washed: brighter than baseline median AND (lower contrast or lower saturation than baseline median)
    bright = (lm >= float(baseline["luma_mean_p75"]) or p50 >= float(baseline["luma_p50_med"]) + 10)
    low_contrast = std <= float(baseline["luma_std_med"]) - 2
    low_sat = sat <= float(baseline["sat_mean_med"]) + 0.02
    very_bright = lm >= float(baseline["luma_mean_med"]) + 15

    info.update({
        "washed_baseline": "refs",
        "luma_delta_vs_ref": round(lm_delta, 2),
        "p50_delta_vs_ref": round(p50_delta, 2),
        "std_delta_vs_ref": round(std_delta, 2),
        "sat_delta_vs_ref": round(sat_delta, 4),
        "bright_vs_refs": bright,
        "low_contrast_vs_refs": low_contrast,
    })
    if very_bright and (low_contrast or low_sat):
        flags.append("washed_bright")
    elif bright and low_contrast and low_sat:
        flags.append("washed_bright")
    return info


def load_log_entries(log_path: Path) -> list[dict[str, Any]]:
    entries: list[dict[str, Any]] = []
    if not log_path.exists():
        return entries
    try:
        lines = log_path.read_text(encoding="utf-8", errors="replace").splitlines()
    except Exception:
        return entries
    for line in lines:
        m = LOG_RE.match(line)
        if not m:
            continue
        ts = parse_log_ts_seconds(m.group("h"), m.group("m"), m.group("s"), m.group("ms"))
        rest = m.group("rest")
        dash = rest.find(" - ")
        after = rest[dash + 3:] if dash != -1 else rest
        tm = TAG_RE.search(after) or TAG_RE.search(rest)
        tag = tm.group(1) if tm else "misc"
        entries.append({
            "ts": ts,
            "hms": fmt_hms(ts),
            "tag": tag,
            "text": after.strip(),
            "raw": line,
        })
    return entries


def correlate_log(entries: list[dict[str, Any]], shot_sec: float, window_ms: int = 2000) -> dict[str, Any]:
    if not entries:
        return {"available": False, "nearest": [], "matched_tags": []}
    lo = shot_sec - window_ms / 1000.0
    hi = shot_sec + window_ms / 1000.0
    window = [e for e in entries if lo <= e["ts"] <= hi]
    # nearest receipts by tag
    nearest: list[dict[str, Any]] = []
    seen_tags: set[str] = set()
    # prefer entries in window, then closest overall for key tags
    for e in window:
        if e["tag"] in RECEIPT_TAGS and e["tag"] not in seen_tags:
            nearest.append({"tag": e["tag"], "hms": e["hms"], "dt_s": round(e["ts"] - shot_sec, 3), "text": e["text"][:180]})
            seen_tags.add(e["tag"])
    # if no window hits, find closest for key tags
    if not nearest:
        for tag in sorted(RECEIPT_TAGS):
            best = None
            best_dt = None
            for e in entries:
                if e["tag"] != tag:
                    continue
                d = abs(e["ts"] - shot_sec)
                if best_dt is None or d < best_dt:
                    best_dt = d
                    best = e
            if best is not None and best_dt is not None and best_dt <= 10.0:
                nearest.append({"tag": tag, "hms": best["hms"], "dt_s": round(best["ts"] - shot_sec, 3), "text": best["text"][:180]})
    nearest.sort(key=lambda x: abs(x.get("dt_s", 999)))
    return {
        "available": True,
        "window_ms": window_ms,
        "window_lines": len(window),
        "nearest": nearest[:12],
        "matched_tags": [n["tag"] for n in nearest[:12]],
    }


def analyze_shot(path: Path, prev: dict[str, Any] | None, baseline: dict[str, Any],
                 log_entries: list[dict[str, Any]], window_ms: int) -> dict[str, Any]:
    _require_image_deps()
    with Image.open(path) as im:
        arr = np.asarray(im.convert("RGB"))
    h, w = arr.shape[:2]
    stats = basic_stats(arr)
    sky = detect_sky(arr)
    blue = detect_blue_rect_block(arr)
    wedge = detect_white_wedge(arr)
    bubbles = detect_bubbles(arr)
    noise = detect_noise(arr)
    grass = detect_grass(arr)
    washed = detect_washed(stats, baseline)

    # CJ box (borrowed from live_correlate.py)
    cj = basic_stats(_crop_frac(arr, 0.43, 0.57, 0.42, 0.95))
    center = basic_stats(_crop_frac(arr, 0.25, 0.75, 0.25, 0.75))

    st = shot_time(path)
    rec: dict[str, Any] = {
        "file": str(path),
        "file_name": path.name,
        "time": st.strftime("%Y-%m-%d %H:%M:%S.%f")[:-3],
        "time_hms": st.strftime("%H:%M:%S"),
        "mtime": st.timestamp(),
        "w": w,
        "h": h,
        "stats": stats,
        "sky": sky,
        "blue_block": blue,
        "white_wedge": wedge,
        "bubbles": bubbles,
        "noise": noise,
        "grass": grass,
        "washed": washed,
        "cj_box_luma": round(cj["luma_mean"], 2),
        "center_luma": round(center["luma_mean"], 2),
    }

    # CJ flicker vs previous (<=6s)
    cj_ratio = None
    cj_delta = None
    dt_sec = None
    if prev is not None:
        dt_sec = float(st.timestamp() - prev["mtime"])
        prev_cj = float(prev.get("cj_box_luma", 0.0))
        cur_cj = float(cj["luma_mean"])
        cj_ratio = _ratio(cur_cj, prev_cj)
        cj_delta = cur_cj - prev_cj
        rec["cj_ratio_vs_prev"] = round(cj_ratio, 4)
        rec["cj_delta_vs_prev"] = round(cj_delta, 2)
        rec["dt_vs_prev_sec"] = round(dt_sec, 3)
    else:
        rec["cj_ratio_vs_prev"] = None
        rec["cj_delta_vs_prev"] = None
        rec["dt_vs_prev_sec"] = None

    flags: list[str] = []
    flags.extend(sky.get("flags", []))
    flags.extend(blue.get("flags", []))
    flags.extend(wedge.get("flags", []))
    flags.extend(bubbles.get("flags", []))
    flags.extend(noise.get("flags", []))
    flags.extend(grass.get("flags", []))
    flags.extend(washed.get("flags", []))

    # CJ flicker (borrowed logic): ratio >= 1.20 or delta >= 10 while non-CJ stable; within 6s
    if prev is not None and dt_sec is not None and abs(dt_sec) <= 6.0:
        prev_center = float(prev.get("center_luma", 0.0))
        center_delta = abs(float(center["luma_mean"]) - prev_center)
        prev_sky = float(prev.get("sky_luma_mean", 0.0))
        sky_delta = abs(float(sky.get("sky_mean_rgb", [0, 0, 0])[1]) - 0.0)  # not used directly
        # use sky luma proxy from sky mean rgb
        cur_sky_luma = 0.2126 * sky["sky_mean_rgb"][0] + 0.7152 * sky["sky_mean_rgb"][1] + 0.0722 * sky["sky_mean_rgb"][2]
        sky_luma_delta = abs(cur_sky_luma - prev_sky)
        non_cj_stable = (center_delta < 4.0 and sky_luma_delta < 4.0)
        if (cj_ratio is not None and (cj_ratio >= 1.20 or abs(cj_delta or 0.0) >= 10.0)) and non_cj_stable:
            flags.append(f"cj_flicker")
            rec["cj_flicker_detail"] = {
                "ratio": round(cj_ratio, 4), "cj_delta": round(cj_delta or 0.0, 2),
                "center_delta": round(float(center["luma_mean"]) - prev_center, 2),
                "sky_luma_delta": round(sky_luma_delta, 2), "dt_sec": round(dt_sec, 3),
            }

    rec["sky_luma_mean"] = round(0.2126 * sky["sky_mean_rgb"][0] + 0.7152 * sky["sky_mean_rgb"][1] + 0.0722 * sky["sky_mean_rgb"][2], 2)
    rec["flags"] = sorted(set(flags))

    # Log correlation
    rec["log"] = correlate_log(log_entries, shot_wall_seconds(path), window_ms=window_ms)
    return rec


def fmt(v: Any, nd: int = 2) -> str:
    if isinstance(v, float):
        if math.isnan(v) or math.isinf(v):
            return str(v)
        return f"{v:.{nd}f}"
    if v is None:
        return ""
    return str(v)


def render_markdown(records: list[dict[str, Any]], baseline: dict[str, Any], args: argparse.Namespace) -> str:
    now = dt.datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    lines: list[str] = []
    lines.append("# Visual artifact scan report")
    lines.append("")
    lines.append(f"Updated: {now}")
    lines.append("")
    lines.append("## Config")
    lines.append("")
    lines.append(f"- dir: `{args.dir}`")
    lines.append(f"- since: `{args.since}`")
    lines.append(f"- limit: `{args.limit}`")
    lines.append(f"- log: `{args.log}`")
    lines.append(f"- strict: `{args.strict}`")
    lines.append(f"- refs baseline: `{args.refs}`")
    if baseline.get("available"):
        lines.append(f"- baseline: n={baseline.get('count')} luma_mean_med={baseline.get('luma_mean_med')} luma_p50_med={baseline.get('luma_p50_med')} luma_std_med={baseline.get('luma_std_med')} sat_med={baseline.get('sat_mean_med')}")
    else:
        lines.append(f"- baseline: unavailable ({baseline.get('reason')})")
    lines.append("")
    lines.append("## Shots")
    lines.append("")
    lines.append("| shot | time | flags | luma/p50/p95/std | sat | sky hex | top-bot d | noise | bubble | CJ ratio | log tags |")
    lines.append("|---|---:|---|---:|---:|---|---:|---:|---:|---:|---|")
    for r in records:
        s = r["stats"]
        flags = " ".join(r.get("flags", [])) or "-"
        cj = r.get("cj_ratio_vs_prev")
        cj_s = fmt(cj, 3) if cj is not None else "-"
        log_tags = ",".join(r.get("log", {}).get("matched_tags", [])[:5]) or "-"
        lines.append(
            "| {shot} | {time} | {flags} | {lum}/{p50}/{p95}/{std} | {sat} | {sky} | {tbd} | {noise} | {bubble} | {cj} | {log} |".format(
                shot=r["file_name"],
                time=r["time_hms"],
                flags=flags.replace("|", "/"),
                lum=fmt(s["luma_mean"], 1),
                p50=fmt(s["luma_p50"], 1),
                p95=fmt(s["luma_p95"], 1),
                std=fmt(s["luma_std"], 1),
                sat=fmt(s["sat_mean"], 3),
                sky=r["sky"]["sky_hex"],
                tbd=fmt(r["sky"]["sky_top_bot_delta"], 1),
                noise=fmt(r["noise"]["noise_score"], 2),
                bubble=r["bubbles"]["bubble_score"],
                cj=cj_s,
                log=log_tags,
            )
        )
    lines.append("")

    # Flag summary
    lines.append("## Flag summary")
    lines.append("")
    counts: dict[str, int] = {}
    for r in records:
        for f in r.get("flags", []):
            counts[f] = counts.get(f, 0) + 1
    if counts:
        for k, v in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0])):
            crit = " (CRITICAL)" if k in CRITICAL else ""
            lines.append(f"- {k}: {v}{crit}")
    else:
        lines.append("- No flags detected.")
    lines.append("")

    # Notable details per flagged shot
    flagged = [r for r in records if r.get("flags")]
    lines.append("## Flagged shots (detail)")
    lines.append("")
    if not flagged:
        lines.append("- None.")
    for r in flagged:
        lines.append(f"### {r['file_name']} ({r['time_hms']})")
        lines.append("")
        lines.append(f"- flags: `{'`, `'.join(r['flags'])}`")
        s = r["stats"]
        lines.append(f"- luma mean/p50/p95/std: {fmt(s['luma_mean'],1)} / {fmt(s['luma_p50'],1)} / {fmt(s['luma_p95'],1)} / {fmt(s['luma_std'],1)}  sat={fmt(s['sat_mean'],3)}")
        sky = r["sky"]
        lines.append(f"- sky: mean={sky['sky_mean_rgb']} hex={sky['sky_hex']} top={sky['sky_top_rgb']} bot={sky['sky_bot_rgb']} top-bot d={sky['sky_top_bot_delta']} cyan={sky['sky_cyan_score']} hueVar={sky['sky_hue_var']} seamMax={sky['sky_seam_max']} seamP95={sky['sky_seam_p95']} bandSteps={sky['sky_band_steps']}")
        bb = r["blue_block"]
        lines.append(f"- blue block: cov={bb['blue_block_cov_pct']}% rect={bb['blue_block_rectangularity']} rightRows={bb['blue_block_right_edge_rows']} bbox(grid)={bb['blue_block_bbox_grid']} score={bb['blue_block_score']}")
        wdg = r["white_wedge"]
        lines.append(f"- white wedge: cov={wdg['white_wedge_cov_pct']}% taper={wdg['white_wedge_taper']} profile={wdg['white_wedge_profile']}")
        bub = r["bubbles"]
        lines.append(f"- bubbles: score={bub['bubble_score']} raw={bub['bubble_peaks_raw']} ({bub.get('bubble_note','')})")
        nz = r["noise"]
        lines.append(f"- noise: score={nz['noise_score']} dx_p95={nz['noise_dx_p95']} blockVarMean={nz['noise_block_var_mean']} blockVarP90={nz['noise_block_var_p90']}")
        gr = r["grass"]
        lines.append(f"- grass: lime%={gr['grass_lime_pct']} limeSat={gr['grass_lime_sat']} green%={gr['grass_green_pct']} greenSat={gr['grass_green_sat']}")
        ws = r["washed"]
        if ws.get("washed_baseline") == "refs":
            lines.append(f"- washed vs refs: dLuma={ws.get('luma_delta_vs_ref')} dP50={ws.get('p50_delta_vs_ref')} dStd={ws.get('std_delta_vs_ref')} dSat={ws.get('sat_delta_vs_ref')}")
        else:
            lines.append(f"- washed: absolute heuristic (no baseline)")
        if r.get("cj_ratio_vs_prev") is not None:
            lines.append(f"- CJ: ratio={r['cj_ratio_vs_prev']} delta={r['cj_delta_vs_prev']} dt={r['dt_vs_prev_sec']}s")
        if r.get("cj_flicker_detail"):
            lines.append(f"- CJ flicker detail: {r['cj_flicker_detail']}")
        log = r.get("log", {})
        if log.get("nearest"):
            near = "; ".join(f"{n['tag']}@{n['hms']}({n['dt_s']:+.2f}s)" for n in log["nearest"][:6])
            lines.append(f"- log nearest: {near}")
        lines.append("")

    # Limitations
    lines.append("## Limitations / false-positive notes")
    lines.append("")
    lines.append("- Heuristic-only (no ML). Thresholds tuned on the 2026-12-26 20:18:10-20:22:35 batch + 2026-06 refs; other scenes/weather may shift scores.")
    lines.append("- `bubble_particles` is weakest: it counts bright ring-like blob peaks in the upper frame and can false-positive on foliage/specular highlights or miss translucent droplets. Treat as a review hint, not proof.")
    lines.append("- `blue_rect_block` detects low-texture blue-cyan regions touching the right edge in the horizon ROI; it can also fire on large flat cyan sky patches that contact the right edge (overlaps with sky issue).")
    lines.append("- `white_wedge` uses bright low-sat coverage + vertical taper; unusual fog/overexposed sky can mimic it.")
    lines.append("- `washed_bright` compares against 2026-06 gameplay-like refs (median). Scene/time-of-day differences affect this; use as relative signal.")
    lines.append("- `noise_speckle` is a gradient-energy proxy on the road/ground band; busy textures can raise it.")
    lines.append("- `grass_lime_oversat` is hue/saturation based; neon props/ads in the lower frame can false-positive.")
    lines.append("- CJ flicker uses fixed ROI (from live_correlate.py); camera/cutscene framing can invalidate it.")
    lines.append("- No game/log writes; log correlation is read-only and matches by wall-clock mtime vs log H:M:S.")
    lines.append("")
    return "\n".join(lines) + "\n"


def build_summary(records: list[dict[str, Any]], baseline: dict[str, Any]) -> dict[str, Any]:
    counts: dict[str, int] = {}
    for r in records:
        for f in r.get("flags", []):
            counts[f] = counts.get(f, 0) + 1
    critical = {k: v for k, v in counts.items() if k in CRITICAL}
    return {
        "shot_count": len(records),
        "flag_counts": counts,
        "critical_flag_counts": critical,
        "critical_total": sum(critical.values()),
        "baseline": {k: baseline.get(k) for k in ("available", "count", "luma_mean_med", "luma_p50_med", "luma_std_med", "sat_mean_med") if k in baseline},
        "shots": [
            {
                "file_name": r["file_name"],
                "time": r["time"],
                "flags": r.get("flags", []),
                "luma_mean": round(r["stats"]["luma_mean"], 2),
                "luma_p50": round(r["stats"]["luma_p50"], 2),
                "luma_p95": round(r["stats"]["luma_p95"], 2),
                "luma_std": round(r["stats"]["luma_std"], 2),
                "sat_mean": round(r["stats"]["sat_mean"], 4),
                "sky_hex": r["sky"]["sky_hex"],
                "noise_score": r["noise"]["noise_score"],
                "bubble_score": r["bubbles"]["bubble_score"],
                "cj_ratio_vs_prev": r.get("cj_ratio_vs_prev"),
                "blue_block_cov_pct": r["blue_block"]["blue_block_cov_pct"],
                "white_wedge_cov_pct": r["white_wedge"]["white_wedge_cov_pct"],
                "grass_lime_pct": r["grass"]["grass_lime_pct"],
                "log_tags": r.get("log", {}).get("matched_tags", [])[:6],
            }
            for r in records
        ],
    }


def parse_args(argv: list[str]) -> argparse.Namespace:
    ap = argparse.ArgumentParser(description="Scan GTA SA screenshots for known visual artifact classes.")
    ap.add_argument("--dir", default=DEFAULT_DIR, help="Screenshot directory to scan.")
    ap.add_argument("--since", default=None, help="Only shots at/after this time (YYYY-MM-DD HH:MM:SS, HH:MM:SS, or minutes-ago).")
    ap.add_argument("--until", default=None, help="Only shots at/before this time (YYYY-MM-DD HH:MM:SS or HH:MM:SS).")
    ap.add_argument("--limit", type=int, default=None, help="Max shots after filtering/sort.")
    ap.add_argument("--json", action="store_true", help="Print JSON summary to stdout.")
    ap.add_argument("--out", default=DEFAULT_OUT, help="Markdown report output path.")
    ap.add_argument("--strict", action="store_true", help="Exit 1 when critical artifact categories are detected.")
    ap.add_argument("--log", default=DEFAULT_LOG, help="Path to skygfx_dbg.log for mtime correlation.")
    ap.add_argument("--refs", default=DEFAULT_REFS, help="Reference screenshot dir for washed/brightness baseline.")
    ap.add_argument("--window-ms", type=int, default=2000, help="Log correlation window (+/- ms) around shot mtime.")
    ap.add_argument("--max-refs", type=int, default=60, help="Max reference shots to sample for baseline.")
    ap.add_argument("--quiet", action="store_true", help="Suppress per-shot stdout lines.")
    return ap.parse_args(argv)


def _parse_until(value: str | None, *, since: dt.datetime | None = None) -> dt.datetime | None:
    if value is None:
        return None
    v = value.strip()
    if not v:
        return None
    # If HH:MM:SS and since has a date, use since's date
    m = re.fullmatch(r"(\d{1,2}):(\d{2})(?::(\d{2}))?", v)
    if m:
        base = since or dt.datetime.now()
        hh, mm, ss = int(m.group(1)), int(m.group(2)), int(m.group(3) or 0)
        return base.replace(hour=hh, minute=mm, second=ss, microsecond=999000)
    for fmt in ("%Y-%m-%d %H:%M:%S", "%Y-%m-%d %H:%M", "%Y-%m-%dT%H:%M:%S"):
        try:
            parsed = dt.datetime.strptime(v, fmt)
            # If no fractional seconds were provided, include the whole second.
            if "." not in v:
                parsed = parsed.replace(microsecond=999000)
            return parsed
        except Exception:
            pass
    raise ValueError(f"unrecognized --until value: {value!r}")


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv or sys.argv[1:])
    if Image is None or np is None:
        eprint("error: Pillow and numpy are required. Install with: pip install pillow numpy")
        return 2

    shot_dir = Path(args.dir)
    if not shot_dir.exists():
        eprint(f"error: screenshot dir not found: {shot_dir}")
        return 2

    try:
        since = parse_since(args.since)
    except ValueError as ex:
        eprint(f"error: {ex}")
        return 2
    try:
        until = _parse_until(args.until, since=since)
    except ValueError as ex:
        eprint(f"error: {ex}")
        return 2

    shots = collect_shots(shot_dir, since, None)
    if until is not None:
        shots = [p for p in shots if shot_time(p) <= until]
    if args.limit is not None and args.limit >= 0:
        shots = shots[: args.limit]

    if not shots:
        eprint(f"no gta_sa_* screenshots found in {shot_dir} (since={args.since}, until={args.until})")

    log_entries = load_log_entries(Path(args.log))
    if not args.quiet:
        eprint(f"log: {args.log} ({len(log_entries)} parsed lines)")
        eprint(f"refs: {args.refs}")

    baseline = compute_baseline(Path(args.refs), max_refs=args.max_refs)
    if not args.quiet:
        if baseline.get("available"):
            eprint(f"baseline: n={baseline['count']} luma_med={baseline['luma_mean_med']} std_med={baseline['luma_std_med']} sat_med={baseline['sat_mean_med']}")
        else:
            eprint(f"baseline: {baseline.get('reason')}")

    records: list[dict[str, Any]] = []
    prev: dict[str, Any] | None = None
    for p in shots:
        try:
            rec = analyze_shot(p, prev, baseline, log_entries, window_ms=args.window_ms)
        except Exception as ex:
            eprint(f"warn: failed to analyze {p.name}: {ex}")
            continue
        records.append(rec)
        prev = rec
        if not args.quiet:
            flags = ",".join(rec.get("flags", [])) or "-"
            s = rec["stats"]
            cj = rec.get("cj_ratio_vs_prev")
            cj_s = f" cj={cj:.3f}" if isinstance(cj, float) else ""
            print(
                f"{rec['time_hms']} {rec['file_name']} lum={s['luma_mean']:.1f} std={s['luma_std']:.1f} "
                f"sat={s['sat_mean']:.3f} sky={rec['sky']['sky_hex']} noise={rec['noise']['noise_score']:.2f} "
                f"bub={rec['bubbles']['bubble_score']}{cj_s} flags={flags}"
            )

    summary = build_summary(records, baseline)
    summary["config"] = {
        "dir": str(args.dir),
        "since": args.since,
        "until": args.until,
        "limit": args.limit,
        "log": str(args.log),
        "refs": str(args.refs),
        "strict": bool(args.strict),
    }

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    report = render_markdown(records, baseline, args)
    out_path.write_text(report, encoding="utf-8")
    if not args.quiet:
        eprint(f"report: {out_path}")

    if args.json:
        json_path = out_path.with_suffix(".json")
        json_path.write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")
        if not args.quiet:
            eprint(f"json: {json_path}")
        print(json.dumps(summary, ensure_ascii=False, indent=2))

    critical_total = int(summary.get("critical_total", 0))
    if args.strict and critical_total > 0:
        eprint(f"strict: FAIL ({critical_total} critical flag hits)")
        return 1
    if not args.quiet:
        eprint(f"done: shots={len(records)} critical_hits={critical_total}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
