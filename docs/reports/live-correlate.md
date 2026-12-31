# Live screenshot/log correlator (`tools/live_correlate.py`)

## What it does
- Watches ShareX screenshots (`gta_sa_*` jpg/png) and correlates each new shot with `skygfx_dbg.log` by local wall-clock time.
- Per screenshot computes global luma/RGB stats + region stats (sky strip, center gameplay, CJ/player box, HUD TL/BR, left/right thirds). Regions are fractional so they work at any resolution.
- Compares each shot to the previous shot in the same burst (<=6s gap): reports CJ/global/center/sky deltas and ratios, flags CJ flicker and global jumps/contrast shifts.
- Parses log lines in a time window around screenshot mtime (`[HH:MM:SS.mmm]`), keeps rolling latest-per-tag subsystem state, extracts changed `key=value` fields between shots, and emits correlation notes.
- Handles log rotation/session reset (`[SESSION] === skygfx run ...` header or file shrink) by resetting parse offset/state.
- Writes atomically-updated Markdown report + append-safe JSONL + optional contact sheet.

## Files
- Tool: `tools/live_correlate.py` (new)
- Default report: `docs/reports/live-capture.md`
- Default JSONL: `docs/reports/live/correlate.jsonl`
- Default contact sheet: `docs/reports/live/latest_sheet.jpg`

## How to run live
```bash
# from C:\Dev\shaisse_hub\skygfx_plus
python tools/live_correlate.py --watch

# common options
python tools/live_correlate.py --watch --poll 2 --window-ms 1500
python tools/live_correlate.py --watch --window-before-ms 2000 --window-after-ms 500
python tools/live_correlate.py --once --since-minutes 10
python tools/live_correlate.py --once --all
python tools/live_correlate.py --once --since-minutes 30 --screens-dir "C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12" --log "E:\games\gtasa_skygfx_plus\skygfx_dbg.log"
```

Notes:
- `--once` defaults to last 10 minutes (`--since-minutes 10`); use `--all` for whole folder.
- `--window-ms` defaults to 1500ms before/after screenshot mtime (also accepts `before,after`).
- `--no-sheet` skips contact sheet. `--quiet` for scripted use.
- Exit 0 on success; exit 1 on fatal config/dependency error (missing dirs/log, missing Pillow/numpy).

## Validation

### Compile
```bash
$ python -m py_compile tools/live_correlate.py && echo COMPILE_OK
COMPILE_OK
```

### Live run (read-only inputs)
Command:
```bash
python tools/live_correlate.py --once --since-minutes 30
```

Key output:
```text
log: E:\games\gtasa_skygfx_plus\skygfx_dbg.log (116801 lines parsed, session=2026-12-26 pid=9572)
screens: C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12
01:20:34.915  gta_sa_SBGzpdtfSO.jpg  lum=84.0  cj=92.0  ...
01:20:35.861  gta_sa_mDPCUbN7tC.jpg  lum=84.0  cj=91.9  dCJ=-0.07  rCJ=1.001  dCen=+0.13
01:20:37.337  gta_sa_GvTVIyon1f.jpg  lum=84.0  cj=92.0  dCJ=+0.08  rCJ=1.001  dCen=+0.01
01:20:38.937  gta_sa_7ME0xKxgal.jpg  lum=83.9  cj=92.0  dCJ=-0.02  rCJ=1.000  dCen=-0.14
01:20:39.750  gta_sa_52vNAEfZle.jpg  lum=81.1  cj=80.3  dCJ=-11.64  rCJ=1.145  dCen=-2.63  FLAGS=FLICKER_CJ ratio=1.145 dCJ=-11.64 dCenter=-2.63 dSky=-0.41
01:20:40.448  gta_sa_LVd6MI9zUo.jpg  lum=84.0  cj=92.0  dCJ=+11.66  rCJ=1.145  dCen=+2.64  FLAGS=FLICKER_CJ ratio=1.145 dCJ=+11.66 dCenter=+2.64 dSky=+0.47
01:20:41.511  gta_sa_zSoUVoxMtM.jpg  lum=81.1  cj=80.4  dCJ=-11.57  rCJ=1.144  dCen=-2.76  FLAGS=FLICKER_CJ ratio=1.144 dCJ=-11.57 dCenter=-2.76 dSky=-0.49
01:20:42.051  gta_sa_R8XPkh1dFq.jpg  lum=81.1  cj=80.4  dCJ=-0.05  rCJ=1.001  dCen=+0.10
01:20:42.843  gta_sa_x3XitA3giL.jpg  lum=84.0  cj=92.1  dCJ=+11.73  rCJ=1.146  dCen=+2.70  FLAGS=FLICKER_CJ ratio=1.146 dCJ=+11.73 dCenter=+2.70 dSky=+0.56
...
01:33:55.551  gta_sa_bcMZXziW04.png  lum=83.1  cj=66.2  dCJ=+6.34  rCJ=1.106  dCen=+8.22  FLAGS=GLOBAL_JUMP ratio=1.127 dGlobal=+9.38  chg=Tonemap(ct:1.10->1.13,exp:0.47->0.44,curve:0.37->0.38); ...
01:34:00.130  gta_sa_G5CFwFSYYD.jpg  lum=92.8  cj=101.4 dCJ=+35.18 rCJ=1.531  dCen=+8.36  FLAGS=GLOBAL_JUMP ratio=1.117 dGlobal=+9.69 | CONTRAST_SHIFT ...
...
done: processed=49 total_session=49 report=docs\reports\live-capture.md
```

Observed:
- Parsed session header/date/pid from log (`[SESSION] === skygfx run 2026-12-26 01:20:06 pid=9572 ...`).
- Processed 49 screenshots (>=11), including the 01:20:34-44 burst and 01:33-01:34 shots.
- Detected 01:20 CJ flicker burst (dark/bright alternation): dark CJ means ~80.3-80.4 vs bright ~92.0 (CJ-box mean-luma ratio ~1.145, delta ~11.6). Center/sky deltas stayed small (~2.6 / ~0.5), so flicker rule fired. Pixel-level CJ-region max deltas reach ~134 luma in the 0.50-0.67 y band (gx=3) between dark/bright pair, consistent with a strong localized CJ brightness change.
- Correlation notes: "CJ flicker with ambient changed -> ambient/light state may explain brightness delta" for 52vNAEfZle (PedAmb changed in window) and "ambient unchanged..." for LVd6MI9zUo (no ambient tag change, but PostFX/SunBasis/WVP changed) — gives a concrete next place to inspect (ped/draw path vs state changes).

### Idempotency / dedupe
```bash
$ python tools/live_correlate.py --once --since-minutes 30
log: E:\games\gtasa_skygfx_plus\skygfx_dbg.log (119279 lines parsed, session=2026-12-26 pid=9572)
screens: C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12
done: processed=0 total_session=0 report=docs\reports\live-capture.md
```
Second run processed 0 new shots (JSONL dedupe by normalized path). Existing report/JSONL preserved.

### Outputs confirmed
- `docs/reports/live-capture.md` (auto-updated summary/table/state/events/flicker candidates)
- `docs/reports/live/correlate.jsonl` (49 records)
- `docs/reports/live/latest_sheet.jpg` (contact sheet)

## JSONL record sample (flicker)
`gta_sa_52vNAEfZle.jpg` (01:20:39.750): `flags=["FLICKER_CJ ratio=1.145 dCJ=-11.64 dCenter=-2.63 dSky=-0.41"]`, `prev.same_burst=true`, window `01:20:38.251..01:20:41.251` (88 lines), top tags include `ShadowState/MirrorPass/PostFX/PostFX-REPORT`, state includes `PedAmb/PedAmbientSum/PostFX-REPORT/Tonemap/IVGrade/VehRefl...`, changed includes `PedAmb tick/frame`, `PostFX-REPORT frame`, `PostFX new(...)`.

## Limitations
- Screenshot/log alignment uses local wall-clock seconds (screenshot mtime vs log `[HH:MM:SS.mmm]` on session date). Clock skew/drift between capture time and log time can misalign windows; adjust `--window-ms`.
- CJ/player ROI is fixed fractional box (`x 0.43..0.57, y 0.42..0.95`) tuned for third-person CJ framing at 1920x1080 reference; camera/cutscene/menu framing can make it miss the player (tool still reports global/center/sky stats and flags).
- Flicker detector is heuristic (CJ mean-luma ratio/delta with stable center/sky). It catches the validated burst but is not a full semantic classifier.
- Log parsing is tag/`key=value` oriented; unusual line formats may land under `misc` but remain in window text.
- Correlation is "nearby in time/window", not causal proof; use changed-tags + notes as investigation leads.
- Requires Python + Pillow + numpy. No network calls. Read-only for log/screens; writes only report/out-dir.

## Next integration
- When in-ASI `[SysDump]` lines are added, they will be picked up automatically as a tag in the same window/latest-state machinery (no tool change needed). Next step: add a small `[SysDump]` parser preference/summary block and correlate its fields directly to flicker/grade anomalies.

Fix type: tooling | Duration: 2026-12-26 01:37 - 2026-12-26 01:45 (UTC) | Files: tools/live_correlate.py, docs/reports/live-correlate.md, docs/reports/live-capture.md, docs/reports/live/correlate.jsonl, docs/reports/live/latest_sheet.jpg
