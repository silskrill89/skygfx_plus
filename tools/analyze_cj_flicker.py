#!/usr/bin/env python3
"""
analyze_cj_flicker.py - CJ / ped per-frame brightness flicker: screenshot diff
harness + skygfx_dbg.log receipt miner (lane 9, log forensics + diff harness).

Two independent modes; either or both may run in one invocation.

============================================================================
1) IMAGE MODE (default when --log is not given)
============================================================================
Given a directory / glob / file list of screenshots (default: the 11 ShareX
shots of the 01:20:34-44 CJ flicker wave), ordered chronologically (file
mtime; override with --order), it crops CJ and reports per-frame mean RGB and
luminance for the body regions below, classifies each frame BRIGHT / DARK
against the brightest frame, prints a table, and can optionally write a
contact sheet (--sheet [path]).

Region boxes are FULL-RES PIXELS for a 1920x1080 screenshot and are scaled
linearly when the image size differs.  (x0,y0,x1,y1), origin top-left.

    +----------------------+----------------------------------+---------+
    | region               | boxes (1920x1080)                | what    |
    +----------------------+----------------------------------+---------+
    | cj_crop (frame)      | (760,430,1080,920)               | full CJ |
    | head (head/skin)     | (920,478,1000,548)               | hair +  |
    |                      |                                  | neck    |
    | tank (white tank top)| (890,555,995,650)                | top     |
    | torso                | (875,545,1045,660)               | tank +  |
    |                      |                                  | shoulders|
    | jeans                | (870,672,1015,875)               | legs    |
    | arms (arms/hands)    | (878,565,925,715),               | L arm + |
    |                      | (995,560,1045,720)               | R arm   |
    | shoes                | (870,875,1015,912)               | shoes   |
    | ctrl_room (control)  | (200,300,600,800)                | room,   |
    |                      |                                  | must    |
    |                      |                                  | not move|
    +----------------------+----------------------------------+---------+

  Notes:
  - These coordinates describe the standing-at-the-door CJ pose of the
    01:20:34-44 wave (CJ static across the 11 shots).  If CJ moves, pass
    --crop X0,Y0,X1,Y1 and/or adjust REGIONS below.
  - head includes dark hair, so its bright/dark ratio is muted vs skin.
  - ctrl_room is the flicker-free control: a CJ-only toggle leaves it ~1.00.
  - Classification: DARK if frame cj_crop luminance < --dark-thresh (0.94) *
    brightest frame.  All-bright input classifies everything BRIGHT.

============================================================================
2) LOG MODE (--log FILE)
============================================================================
Parses a skygfx_dbg.log (lines `[HH:MM:SS.mmm] [LVL] where (..) - body`),
optionally restricted to --from / --to timestamps and --tags A,B,C, then:
  - counts receipts per tag;
  - lists distinct values per tag (raw payload; capped, bounded);
  - flags receipts that ALTERNATE A-B-A-B: a tag whose number/hex-normalized
    payload shape sequence satisfies shape[i] == shape[i-2] != shape[i-1]
    at least --alt-min times (prints the transition ratio as well);
  - --list-lines prints raw receipts in the window (bounded by --max-print).

============================================================================
WRITE POLICY
============================================================================
Reads only.  Writes ONLY the contact sheet and only when --sheet is given
(default path under the system temp dir unless an explicit path is passed),
plus the same path echoed in --json output where asked.  Nothing else is
created or modified.

Examples
--------
  python tools/analyze_cj_flicker.py --sheet
  python tools/analyze_cj_flicker.py --log E:/games/gtasa_skygfx_plus/skygfx_dbg.log \
         --from 01:20:06 --to 01:21:53 --tags PedAmb,PedAmbient,PedAmbientSum,PedTex,InteriorSun,PipeLights
  python tools/analyze_cj_flicker.py --log skygfx_dbg.log --from 01:20:30 --to 01:20:46 --list-lines
"""

import argparse
import glob
import json
import os
import re
import sys
import tempfile

# ---------------------------------------------------------------------------
# Image mode constants
# ---------------------------------------------------------------------------
DEFAULT_SHOTS_DIR = r"C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12"
DEFAULT_SHOTS = [
    "SBGzpdtfSO", "mDPCUbN7tC", "GvTVIyon1f", "7ME0xKxgal", "52vNAEfZle",
    "LVd6MI9zUo", "zSoUVoxMtM", "R8XPkh1dFq", "x3XitA3giL", "e77SJtqhi4",
    "M3crtOQnOZ",
]
REF_W, REF_H = 1920, 1080
CJ_CROP = (760, 430, 1080, 920)
REGIONS = [
    ("head",      [(920, 478, 1000, 548)]),
    ("tank",      [(890, 555, 995, 650)]),
    ("torso",     [(875, 545, 1045, 660)]),
    ("jeans",     [(870, 672, 1015, 875)]),
    ("arms",      [(878, 565, 925, 715), (995, 560, 1045, 720)]),
    ("shoes",     [(870, 875, 1015, 912)]),
    ("ctrl_room", [(200, 300, 600, 800)]),
]
REGION_COLORS = {
    "head": (255, 64, 64), "tank": (64, 255, 64), "torso": (255, 255, 64),
    "jeans": (64, 160, 255), "arms": (255, 96, 255), "shoes": (255, 255, 255),
    "ctrl_room": (128, 128, 128),
}
LUMA_R, LUMA_G, LUMA_B = 0.2126, 0.7152, 0.0722


def scale_box(box, sx, sy):
    x0, y0, x1, y1 = box
    return (int(round(x0 * sx)), int(round(y0 * sy)),
            int(round(x1 * sx)), int(round(y1 * sy)))


def resolve_images(positional, pattern, order, limit):
    """Return ordered list of image paths. Chronological = file mtime."""
    files = []
    if positional:
        for item in positional:
            if os.path.isdir(item):
                for pat in pattern.split(","):
                    files.extend(glob.glob(os.path.join(item, pat.strip())))
            elif any(ch in item for ch in "*?["):
                files.extend(glob.glob(item))
            elif os.path.isfile(item):
                files.append(item)
    else:
        # default: the 11 named shots of the wave (in listed order)
        for name in DEFAULT_SHOTS:
            for stem in (name, "gta_sa_" + name):
                hit = None
                for ext in (".jpg", ".jpeg", ".png", ".bmp"):
                    p = os.path.join(DEFAULT_SHOTS_DIR, stem + ext)
                    if os.path.isfile(p):
                        hit = p
                        break
                if hit:
                    files.append(hit)
                    break
        if not files:
            print("ERROR: none of the default shots found in %s (pass files/dirs/globs explicitly)"
                  % DEFAULT_SHOTS_DIR, file=sys.stderr)
    # de-dup, keep name order for ties
    seen, uniq = set(), []
    for f in files:
        k = os.path.normcase(os.path.abspath(f))
        if k not in seen:
            seen.add(k)
            uniq.append(f)
    if order:
        rank = {}
        for i, nm in enumerate(x.strip() for x in order.split(",") if x.strip()):
            rank[os.path.splitext(os.path.basename(nm))[0].lower()] = i
        uniq.sort(key=lambda f: (rank.get(os.path.splitext(os.path.basename(f))[0].lower(), 10 ** 6), f))
    else:
        def mtime_key(f):
            try:
                return os.path.getmtime(f)
            except OSError:
                return 0.0
        # name sort before mtime so equal mtimes stay in name order
        uniq.sort(key=lambda f: (mtime_key(f), os.path.basename(f)))
    if limit and limit > 0:
        uniq = uniq[:limit]
    return uniq


def mean_rgb(boxes, img, ImageStat):
    """Area-weighted mean (r,g,b) pooled over boxes."""
    tot = [0.0, 0.0, 0.0]
    area = 0
    for (x0, y0, x1, y1) in boxes:
        w, h = max(1, x1 - x0), max(1, y1 - y0)
        st = ImageStat.Stat(img.crop((x0, y0, x1, y1)))
        for c in range(3):
            tot[c] += st.mean[c] * (w * h)
        area += w * h
    area = area or 1
    return tuple(t / area for t in tot)


def lum_of(rgb):
    return rgb[0] * LUMA_R + rgb[1] * LUMA_G + rgb[2] * LUMA_B


def run_image_mode(args):
    try:
        from PIL import Image, ImageDraw, ImageStat
    except ImportError:
        print("ERROR: Pillow not available; image mode needs PIL (log mode does not).",
              file=sys.stderr)
        return 2
    paths = resolve_images(args.paths, args.pattern, args.order, args.limit)
    if not paths:
        print("ERROR: no images found (dir=%s pattern=%s)" % (DEFAULT_SHOTS_DIR, args.pattern),
              file=sys.stderr)
        return 2

    frames = []
    for p in paths:
        try:
            img = Image.open(p).convert("RGB")
        except Exception as e:  # noqa: BLE001 - report and continue
            print("WARN: cannot open %s: %s" % (p, e), file=sys.stderr)
            continue
        w, h = img.size
        sx, sy = w / float(REF_W), h / float(REF_H)
        crop_box = (tuple(int(x) for x in args.crop.split(","))
                    if args.crop else scale_box(CJ_CROP, sx, sy))
        reg_stats = {}
        for name, boxes in REGIONS:
            sb = [scale_box(b, sx, sy) for b in boxes]
            rgb = mean_rgb(sb, img, ImageStat)
            reg_stats[name] = {"rgb": [round(v, 2) for v in rgb], "lum": round(lum_of(rgb), 2)}
        crop_rgb = mean_rgb([crop_box], img, ImageStat)
        try:
            mt = os.path.getmtime(p)
            mtime = "%02d:%02d:%02d.%03d" % (
                int((mt // 3600) % 24), int((mt // 60) % 60), int(mt % 60),
                int(round((mt - int(mt)) * 1000)))
            if mtime.endswith(".1000"):
                mtime = mtime[:-5] + ".999"
        except OSError:
            mtime = "?"
        frames.append({
            "path": p, "name": os.path.splitext(os.path.basename(p))[0],
            "mtime": mtime, "size": [w, h], "crop": list(crop_box),
            "cj_rgb": [round(v, 2) for v in crop_rgb], "cj_lum": round(lum_of(crop_rgb), 2),
            "regions": reg_stats,
        })
    if not frames:
        print("ERROR: no readable images", file=sys.stderr)
        return 2

    # classify against the brightest frame (CJ crop luminance)
    ref = max(f["cj_lum"] for f in frames)
    thr = ref * args.dark_thresh
    for f in frames:
        f["cls"] = "DARK" if f["cj_lum"] < thr else "BRIGHT"

    names = [n for n, _ in REGIONS]
    bright = [f for f in frames if f["cls"] == "BRIGHT"]
    dark = [f for f in frames if f["cls"] == "DARK"]
    seq = "".join("B" if f["cls"] == "BRIGHT" else "D" for f in frames)

    def class_mean(fr, name):
        if not fr:
            return None
        n = len(fr)
        return tuple(sum(f["regions"][name]["rgb"][c] for f in fr) / n for c in range(3))

    summary = {}
    for n in names:
        cb, cd = class_mean(bright, n), class_mean(dark, n)
        summary[n] = {"bright_rgb": [round(x, 2) for x in cb],
                      "bright_lum": round(lum_of(cb), 2)}
        if cd is not None:
            lb, ld = lum_of(cb), lum_of(cd)
            summary[n].update({
                "dark_rgb": [round(x, 2) for x in cd], "dark_lum": round(ld, 2),
                "bright_over_dark_lum": round((lb / ld) if ld else 0.0, 3)})

    out = {"mode": "images", "n": len(frames), "ref_lum": ref,
           "dark_thresh": args.dark_thresh, "frames": frames, "regions": names,
           "class_sequence": seq, "summary": summary,
           "bright": len(bright), "dark": len(dark)}

    if args.json:
        sheet_path = write_sheet(frames, args, Image, ImageDraw) if args.sheet is not None else None
        if sheet_path:
            out["sheet"] = sheet_path
        print(json.dumps(out, indent=2))
        return 0

    # ---- table 1: luminance per region per frame ----
    print("CJ flicker - %d frames; CJ crop (1920x1080 ref) %s; DARK if cj_lum < %.2f x %.1f"
          % (len(frames), args.crop or CJ_CROP, args.dark_thresh, ref))
    hdr = "%-3s %-12s %-14s %-6s %6s " % ("#", "time(mtime)", "name", "class", "cj_lum") + \
          " ".join("%7s" % n for n in names)
    print(hdr)
    print("-" * len(hdr))
    for i, f in enumerate(frames, 1):
        row = "%-3d %-12s %-14s %-6s %6.1f " % (i, f["mtime"], f["name"][:14], f["cls"], f["cj_lum"])
        row += " ".join("%7.1f" % f["regions"][n]["lum"] for n in names)
        print(row)

    # ---- summary: class sequence + bright/dark ratio per region ----
    print("\nclass sequence: %s   (B=BRIGHT %d, D=DARK %d)" % (seq, len(bright), len(dark)))
    if not dark:
        print("no DARK frames: CJ brightness uniform across the set.")
    print("\nmean RGB / luminance by class (BRIGHT vs DARK) and ratio:")
    print("%-10s %-26s %-26s %8s %8s" % ("region", "BRIGHT rgb (lum)", "DARK rgb (lum)", "B/D lum", "B/D rgb"))
    for n in names:
        s = summary[n]
        cb = s["bright_rgb"]
        if "dark_rgb" not in s:
            print("%-10s (%5.1f,%5.1f,%5.1f) lum=%6.1f   %-26s %8s %8s"
                  % (n, cb[0], cb[1], cb[2], s["bright_lum"], "-", "-", "-"))
            continue
        cd = s["dark_rgb"]
        print("%-10s (%5.1f,%5.1f,%5.1f) lum=%6.1f   (%5.1f,%5.1f,%5.1f) lum=%6.1f   %7.3fx %7.3fx"
              % (n, cb[0], cb[1], cb[2], s["bright_lum"], cd[0], cd[1], cd[2], s["dark_lum"],
                 s["bright_over_dark_lum"], s["bright_over_dark_lum"]))

    if args.rgb:
        print("\nper-frame mean RGB per region:")
        print("%-3s %-12s %-9s %18s" % ("#", "time(mtime)", "region", "mean RGB"))
        for i, f in enumerate(frames, 1):
            for n in names:
                r, g, b = f["regions"][n]["rgb"]
                print("%-3d %-12s %-9s (%6.1f,%6.1f,%6.1f) lum=%6.1f"
                      % (i, f["mtime"], n, r, g, b, f["regions"][n]["lum"]))

    if args.sheet is not None:
        sheet_path = write_sheet(frames, args, Image, ImageDraw)
        print("\ncontact sheet: %s" % sheet_path)
        out["sheet"] = sheet_path
    if args.out:
        with open(args.out, "w", encoding="utf-8") as fh:
            fh.write(json.dumps(out, indent=2))
        print("json: %s" % args.out)
    return 0


def write_sheet(frames, args, Image, ImageDraw):
    """Contact sheet of the CJ crops; writes ONLY to the sheet path."""
    cols = 4
    cw, ch = 240, 368  # cell image size (CJ crop 320x490 scaled)
    lab = 16
    rows = (len(frames) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * (cw + 8) + 8, rows * (ch + lab + 8) + 8), (24, 24, 24))
    dr = ImageDraw.Draw(sheet)
    for i, f in enumerate(frames):
        try:
            im = Image.open(f["path"]).convert("RGB").crop(tuple(f["crop"]))
            im = im.resize((cw, ch))
        except Exception:  # noqa: BLE001
            continue
        x = 8 + (i % cols) * (cw + 8)
        y = 8 + (i // cols) * (ch + lab + 8)
        sheet.paste(im, (x, y))
        col = (255, 90, 90) if f["cls"] == "DARK" else (120, 255, 120)
        dr.rectangle([x, y, x + cw - 1, y + ch - 1], outline=col, width=2)
        dr.text((x + 2, y + ch + 2), "%02d %s %s lum=%.1f" % (i + 1, f["name"][:12], f["cls"], f["cj_lum"]),
                fill=col)
    path = args.sheet
    if path is True or path == "":
        path = os.path.join(tempfile.gettempdir(), "cj_flicker_sheet.png")
    d = os.path.dirname(os.path.abspath(path))
    if d and not os.path.isdir(d):
        os.makedirs(d, exist_ok=True)
    sheet.save(path)
    return path


# ---------------------------------------------------------------------------
# Log mode
# ---------------------------------------------------------------------------
LOG_LINE_RE = re.compile(r"^\[(\d{2}:\d{2}:\d{2}(?:\.\d+)?)\]\s+\[[^\]]*\]\s+.*? - (.*)$")
LOG_TAG_RE = re.compile(r"^\[([A-Za-z0-9_][A-Za-z0-9_.-]*)\]")
LOG_TAG2_RE = re.compile(r"^([A-Za-z][A-Za-z0-9_.-]{1,28}):")
NUM_RE = re.compile(r"-?\d+(?:\.\d+)?")
HEX_RE = re.compile(r"0x[0-9A-Fa-f]+")
# log payload tokenizer for per-field alternation (identifiers, numbers, punctuation)
TOKEN_RE = re.compile(r"-?\d+\.\d+|-?\d+|0[xX][0-9A-Fa-f]+|[A-Za-z_][A-Za-z0-9_]*|[^\s]")


def norm_ts(s):
    """Pad HH:MM:SS(.mmm) to sortable HH:MM:SS.mmm."""
    m = re.match(r"^(\d{1,2}):(\d{2}):(\d{2})(?:\.(\d+))?$", s.strip())
    if not m:
        return None
    frac = (m.group(4) or "0")[:3].ljust(3, "0")
    return "%02d:%s:%s.%s" % (int(m.group(1)), m.group(2), m.group(3), frac)


def payload_shape(payload):
    s = HEX_RE.sub("H", payload)
    s = NUM_RE.sub("N", s)
    return s


def run_log_mode(args):
    try:
        fh = open(args.log, "r", encoding="utf-8", errors="replace")
    except OSError as e:
        print("ERROR: cannot open log %s: %s" % (args.log, e), file=sys.stderr)
        return 2
    t_from = norm_ts(args.from_ts) if args.from_ts else "00:00:00.000"
    t_to = norm_ts(args.to_ts) if args.to_ts else "99:99:99.999"
    if t_from is None or t_to is None:
        print("ERROR: --from/--to must be HH:MM:SS[.mmm]", file=sys.stderr)
        return 2
    tag_filter = set(x.strip() for x in args.tags.split(",") if x.strip()) if args.tags else None

    tags = {}            # tag -> dict(n, distinct{raw: [count, first_ts]}, seq[(ts, shape)], overflow)
    n_seen = n_win = 0
    printed = 0
    print_list = []
    with fh:
        for line in fh:
            n_seen += 1
            if args.max_lines and n_seen > args.max_lines:
                print("WARN: --max-lines %d reached; stopping parse" % args.max_lines, file=sys.stderr)
                break
            m = LOG_LINE_RE.match(line.rstrip("\r\n"))
            if not m:
                continue
            ts, body = norm_ts(m.group(1)), m.group(2)
            if ts is None or ts < t_from or ts > t_to:
                continue
            tm = LOG_TAG_RE.match(body) or LOG_TAG2_RE.match(body)
            tag = tm.group(1) if tm else "(other)"
            if tag_filter is not None and tag not in tag_filter:
                continue
            n_win += 1
            d = tags.get(tag)
            if d is None:
                d = tags[tag] = {"n": 0, "distinct": {}, "overflow": 0,
                                 "bodies": [], "first": ts, "last": ts, "sample": body}
            d["n"] += 1
            d["last"] = ts
            if body not in d["distinct"]:
                if len(d["distinct"]) < 400:
                    d["distinct"][body] = [1, ts]
                else:
                    d["overflow"] += 1
            else:
                d["distinct"][body][0] += 1
            # keep (ts, raw body) sequence for alternation analysis (bounded)
            if len(d["bodies"]) < args.seq_max:
                d["bodies"].append((ts, body))
            if args.list_lines and len(print_list) < args.max_print:
                print_list.append((ts, body))

    if args.json:
        res = {"mode": "log", "file": args.log, "from": t_from, "to": t_to,
               "lines_seen": n_seen, "lines_in_window": n_win, "tags": {}}
        for tag, d in sorted(tags.items(), key=lambda kv: -kv[1]["n"]):
            res["tags"][tag] = {"n": d["n"], "first": d["first"], "last": d["last"],
                                "distinct": len(d["distinct"]) + d["overflow"]}
        print(json.dumps(res, indent=2))
        return 0

    print("LOG: %s" % args.log)
    print("window: %s .. %s   lines parsed=%d   receipts in window=%d   tags=%d"
          % (t_from, t_to, n_seen, n_win, len(tags)))
    if not tags:
        return 0

    # ---- tag table ----
    print("\n== receipts per tag (window) ==")
    print("%-20s %6s %8s %9s  %-12s %-12s" % ("tag", "n", "shapes", "distinct", "first", "last"))
    for tag, d in sorted(tags.items(), key=lambda kv: (-kv[1]["n"], kv[0])):
        shapes = len(set(payload_shape(b) for _, b in d["bodies"])) if d["bodies"] else 0
        print("%-20s %6d %8d %9d  %-12s %-12s"
              % (tag, d["n"], shapes, len(d["distinct"]) + d["overflow"], d["first"][:12], d["last"][:12]))

    # ---- distinct values per tag (bounded) ----
    print("\n== distinct values per tag (top %d; tags with 2..%d distinct) =="
          % (args.top, args.distinct_limit))
    shown = 0
    for tag, d in sorted(tags.items(), key=lambda kv: (-kv[1]["n"], kv[0])):
        dv = d["distinct"]
        nd = len(dv) + d["overflow"]
        if d["n"] < 2 or nd < 2 or nd > args.distinct_limit:
            continue
        shown += 1
        print("  [%s] %d receipts, %d distinct:" % (tag, d["n"], nd))
        for body, (cnt, first) in sorted(dv.items(), key=lambda kv: kv[1][1])[:args.top]:
            print("     x%-5d first=%s  %s" % (cnt, first[:12], body[:150]))
    if not shown:
        print("  (none in range)")

    # ---- alternation flags ----
    # (a) whole-payload A-B-A-B (numbers preserved): payload[i] == payload[i-2]
    #     != payload[i-1]; (b) per-field (token position) A-B-A-B over the
    #     fields of a fixed-structure receipt (2 distinct token values).
    print("\n== alternating (A-B-A-B) receipts: alt>=%d (payload or single field) ==" % args.alt_min)
    flagged = 0
    for tag, d in sorted(tags.items(), key=lambda kv: (-kv[1]["n"], kv[0])):
        bodies = d["bodies"]
        if len(bodies) < 3:
            continue
        fps = [re.sub(r"\s+", " ", HEX_RE.sub("H", b)).strip() for _, b in bodies]
        alt = sum(1 for i in range(2, len(fps)) if fps[i] == fps[i - 2] and fps[i] != fps[i - 1])
        flips = sum(1 for i in range(1, len(fps)) if fps[i] != fps[i - 1])
        if alt >= args.alt_min and flips > 0 and alt >= 0.20 * flips:
            flagged += 1
            print("  FLAG [%s] payload n=%d distinct=%d flips=%d alt=%d (%.0f%% of flips)"
                  % (tag, d["n"], len(set(fps)), flips, alt, 100.0 * alt / flips))
            hits = [bodies[i][0][:12] for i in range(2, len(fps))
                    if fps[i] == fps[i - 2] and fps[i] != fps[i - 1]]
            print("        first alt at: %s" % ", ".join(hits[:8]))
        # (b) per-field
        toks = [TOKEN_RE.findall(b) for _, b in bodies]
        lens = sorted(set(len(t) for t in toks))
        if len(lens) != 1 or lens[0] == 0:
            continue
        ntok = lens[0]
        names = toks[0]
        fields = 0
        for k in range(ntok):
            col = [t[k] for t in toks]
            vals = set(col)
            if len(vals) != 2 or len(col) < 3:
                continue
            f_flips = sum(1 for i in range(1, len(col)) if col[i] != col[i - 1])
            f_alt = sum(1 for i in range(2, len(col)) if col[i] == col[i - 2] and col[i] != col[i - 1])
            if f_alt >= args.alt_min and f_flips > 0 and f_alt >= 0.6 * f_flips:
                fields += 1
                hits = [bodies[i][0][:12] for i in range(2, len(col))
                        if col[i] == col[i - 2] and col[i] != col[i - 1]]
                print("  FLAG [%s] field#%d '%.24s' -> 2 values {%s} flips=%d alt=%d (%.0f%%)"
                      % (tag, k, names[k], ", ".join(sorted(vals))[:48], f_flips, f_alt,
                         100.0 * f_alt / f_flips))
                print("        first alt at: %s" % ", ".join(hits[:8]))
        if fields:
            flagged += 1
    if not flagged:
        print("  (no receipt alternates A-B-A-B at or above the threshold)")

    # ---- receipts whose payload changes at all (numeric-aware) ----
    print("\n== receipts with varying values (top 25 by payload changes) ==")
    rows = []
    for tag, d in tags.items():
        bodies = d["bodies"]
        if len(bodies) < 2:
            continue
        fps = [re.sub(r"\s+", " ", b).strip() for _, b in bodies]
        flips = sum(1 for i in range(1, len(fps)) if fps[i] != fps[i - 1])
        if flips > 0:
            rows.append((flips, tag, len(bodies)))
    rows.sort(reverse=True)
    if rows:
        for flips, tag, nseq in rows[:25]:
            print("  %-20s %5d value changes over %d samples" % (tag, flips, nseq))
    else:
        print("  (all receipts constant in window)")

    if args.list_lines and print_list:
        print("\n== raw receipts (first %d) ==" % len(print_list))
        for ts, body in print_list:
            print("[%s] %s" % (ts, body[:300]))
    return 0


# ---------------------------------------------------------------------------
def main(argv=None):
    # Windows consoles default to cp1252; dbg payloads may contain unicode arrows.
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except Exception:  # noqa: BLE001 - older/odd streams
            pass
    ap = argparse.ArgumentParser(
        description="CJ flicker analysis: screenshot region diff + skygfx_dbg.log receipt miner",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__.split("Examples")[-1])
    # image mode
    ap.add_argument("paths", nargs="*", help="images, directories, or globs (default: the 11 ShareX shots)")
    ap.add_argument("--pattern", default="*.jpg,*.jpeg,*.png", help="glob(s) used for directory inputs")
    ap.add_argument("--order", help="comma list of file stems forcing chronological order")
    ap.add_argument("--crop", help="override full CJ crop X0,Y0,X1,Y1 (1920x1080 ref px)")
    ap.add_argument("--dark-thresh", type=float, default=0.94,
                    help="DARK if cj_lum < thresh * brightest frame (default 0.94)")
    ap.add_argument("--limit", type=int, default=60, help="max images (default 60)")
    ap.add_argument("--sheet", nargs="?", const="", default=None, metavar="PATH",
                    help="write CJ contact sheet PNG (default: <temp>/cj_flicker_sheet.png)")
    ap.add_argument("--rgb", action="store_true", help="print per-frame mean RGB per region")
    ap.add_argument("--out", help="also write JSON result to this file")
    # log mode
    ap.add_argument("--log", help="skygfx_dbg.log to mine")
    ap.add_argument("--from", dest="from_ts", help="window start HH:MM:SS[.mmm]")
    ap.add_argument("--to", dest="to_ts", help="window end HH:MM:SS[.mmm]")
    ap.add_argument("--tags", help="comma list of receipt tags to keep")
    ap.add_argument("--alt-min", type=int, default=2, help="min A-B-A-B count to flag (default 2)")
    ap.add_argument("--top", type=int, default=8, help="max distinct values printed per tag (default 8)")
    ap.add_argument("--distinct-limit", type=int, default=24,
                    help="only expand tags with at most this many distinct values (default 24)")
    ap.add_argument("--seq-max", type=int, default=4000,
                    help="max samples kept per tag for alternation analysis (default 4000)")
    ap.add_argument("--max-lines", type=int, default=2000000, help="parse cap (default 2,000,000 lines)")
    ap.add_argument("--list-lines", action="store_true", help="print raw receipts in window")
    ap.add_argument("--max-print", type=int, default=80, help="cap on --list-lines output")
    ap.add_argument("--json", action="store_true", help="JSON output")
    args = ap.parse_args(argv)

    rc = 0
    did = False
    if args.log:
        did = True
        rc = run_log_mode(args) or rc
    if args.paths or not args.log:
        did = True
        rc = run_image_mode(args) or rc
    if not did:
        ap.print_help()
    return rc


if __name__ == "__main__":
    sys.exit(main())
