# logdiss-06 — EarshotReminid.log / EarshotReminid.prev.log

## File facts

| Item | `EarshotReminid.log` | `EarshotReminid.prev.log` |
|------|----------------------|--------------------------|
| Path | `E:\games\gtasa_skygfx_plus\EarshotReminid.log` | `E:\games\gtasa_skygfx_plus\EarshotReminid.prev.log` |
| Size / lines | 71 B / 1 line (read in full) | 71 B / 1 line (read in full) |
| mtime | Dec 21 21:34 | Dec 21 21:33 |
| Encoding | ASCII, CRLF (`...file...\r\n`), no BOM | same |
| Producer | `earshot_reminid.asi` (Earshot Reminid, Premake-Reminid) — format string found in the binary | same |
| Content | `[21/12/2026 21:34:21] [LOG]: Logging is disabled. Closing log file...` | `[21/12/2026 21:33:19] [LOG]: Logging is disabled. Closing log file...` |

Both files are byte-identical except for the timestamp digits (`21:33:19` vs `21:34:21`);
every field has the same width, which is why both are exactly 71 B.

## Line-by-line interpretation

The single line in each file is the *only* non-boilerplate content, and it is a
finalizer line, not a record of anything that happened in the game:

`[DD/MM/YYYY HH:MM:SS] [LOG]: Logging is disabled. Closing log file...`

- **Timestamp format**: the ASI contains the literal
  `[%02d/%02d/%d %02d:%02d:%02d] [LOG]: Logging is disabled. Closing log file...`,
  i.e. **day/month/year** (21 December 2026), local time, second resolution. The
  file mtime matches the logged second in both cases, so the timestamp is the
  moment of the write.
- **Why the line exists**: `EarShot.ini` has `Logging = false` (line 13) /
  `logging.enabled=0` (line 156), with `Max bytes in log = 9000000`. The plain
  logger is opened, sees that logging is disabled, emits this line and closes.
  Nothing else is ever written to this file in this configuration.
- **What is absent**: no init/banner, no version or module list, no session
  header, no summary, no crash record, no exception, no exit code. Unlike
  `EarshotReminid_dbg.log` (lane logdiss-04), this file carries no forensic
  payload at all.

There is no other line to classify as boilerplate vs. meaningful.

## What they prove about run lifecycle

Proven:

1. **Two consecutive runs of the game/mods, ~62 s apart**, one logging at
   21:33:19 and the next at 21:34:21 on 21 Dec 2026.
2. **The `.prev.log` is the previous run's file**, not a separate stream: it has
   the earlier mtime and the rotation is a rename (mtime preserved). The pair
   therefore always shows the last two runs' close lines only.
3. Each run **reached the plain logger's close path** at least once. That path
   ran in-process (the file was written by the ASI), so the ASI was loaded and
   executing in both runs.

Inferred (not proven by these two files):

4. The line **does not mark process termination**. The sibling
   `EarshotReminid_dbg.log` for the same run spans `21:34:16.139` →
   `21:34:37.531` (lane logdiss-04), i.e. it starts ~5 s before the close line
   and continues ~16 s after it; `EarshotReminid_dbg.prev.log` behaves the same
   around 21:33:19. So the plain logger's lifetime is a short window inside a
   longer session (most plausibly opened lazily / at config read, then closed),
   rather than a shutdown hook at exit. Confidence: medium (based on the paired
   rotation and matching mtimes, not on a shared session ID).
5. They say **nothing** about whether a run crashed or exited cleanly. The line
   would look identical in both cases.

## Cross-lane notes

- `docs/reports/crash-window-logs.md:17` listed these files as "Logging is
  disabled", 71 B. The content is still that, but the files have since been
  **rewritten** by the 21:33/21:34 runs (mtimes), so any timestamps recorded in
  older reports for these paths are stale. Nothing in them relates to the
  17:53 or 15:09 crash windows.
- For lifecycle evidence use the `_dbg.log`/`.prev.log` pair (logdiss-04/05) and
  the crash dumps; for these two files only the run timestamps are usable.
