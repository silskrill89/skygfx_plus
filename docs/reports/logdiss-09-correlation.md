# LD09 - Log correlation: the 10 logs of 2026-12-21 21:33-21:34

Read-only lane (LD09). Source logs: `E:\games\gtasa_skygfx_plus`.
All times are local, one machine, one clock. skygfx timestamps are `HH:MM:SS.mmm`;
the content carries no date (only the `[SESSION]` header does).

## Verdict up front

- **Run count: 3 skygfx runs are preserved across the 3 skygfx logs - not 2.** The two archives are
  rotations taken at 21:33:14 and 21:34:18; `_213314` happens to contain an *older, undated*
  17:50:50-17:53:23 session, while `_213418` contains the 21:33:14 session and the live file the
  21:34:18 session. The archive name is the **rotation time, not the run start**.
- **No fatal crash in the last session.** Earshot's `CRASH[n]` lines are all
  `code=0x40010006` at `0x7552B702` - that is `DBG_PRINTEXCEPTION_C` raised by
  `kernelbase!OutputDebugString*`, i.e. first-chance debug-print exceptions, not faults.
  20 of them per run, non-fatal, in both 21:33 and 21:34 runs.
- **All 3 runs end abruptly**: no `DLL_PROCESS_DETACH` block in any skygfx log, no
  `[PROBE] TERM` line, no `[HANG]` line, no dump newer than 15:06 today. The last session was
  **not a clean quit**: it was most likely killed from outside at ~21:34:53.7 (see section 7).

## 1. Per-file spans

| # | File | Producer | First timestamp | Last timestamp | mtime | Belongs to |
|---|------|----------|-----------------|----------------|-------|------------|
| 1 | `skygfx_dbg_2026-12-21_213314.log` | skygfx | 17:50:50.488 | 17:53:23.626 | 21:33:14.348 (rotation) | run **A** (undated) |
| 2 | `skygfx_dbg_2026-12-21_213418.log` | skygfx | 21:33:14.363 | 21:33:56.353 | 21:34:18.266 (rotation) | run **B** (pid 13484) |
| 3 | `skygfx_dbg.log` | skygfx | 21:34:18.282 | 21:34:53.699 | 21:34:53.699 | run **C** (pid 28708) |
| 4 | `EarshotReminid_dbg.prev.log` | EarShot | 21:33:09.942 | 21:33:39.244 | 21:33:39.272 | run **B** |
| 5 | `EarshotReminid_dbg.log` | EarShot | 21:34:16.139 | 21:34:37.531 | 21:34:37.551 | run **C** |
| 6 | `EarshotReminid.prev.log` | EarShot | 21:33:19 (single line) | 21:33:19 | 21:33:19.601 | run **B** |
| 7 | `EarshotReminid.log` | EarShot | 21:34:21 (single line) | 21:34:21 | 21:34:21.887 | run **C** |
| 8 | `Renewed120.log` | Renewed120 | (no timestamps) | (no timestamps) | 21:34:38.619 | run **C** |
| 9 | `gta_sa_d3d9.log` | DXVK | (no timestamps) | (no timestamps) | 21:34:38.641 | run **C** |
| 10 | `cleo.log` | CLEO 5.4.0 | 21:34:15.804 | 21:34:35.565 | 21:34:35.565 | run **C** |

Notes:

- The user-facing mtimes are all 21:33-21:34, but log **#1's content is a 17:50 session**.
  It has no date anywhere in it, so the day is unconfirmed; only the time-of-day is known.
- #1 also has **no `[SESSION]` header** (no date, no pid), although it prints the same build
  string as #2/#3 (`skygfx build DrawSMAA-hoist d0886dd+1 ...`). Same commit string does not
  prove the same binary (uncommitted changes keep it identical), so this is an anomaly, not a
  contradiction.
- #8, #9 are overwritten per launch and contain only the last run's start-up output (DXVK has a
  single `Game: gta_sa.exe` header). #10 is also per-launch - it covers only run C.

## 2. Run model: how the archives map to runs

`diagnostics.cpp` rotates at skygfx start-up: `MoveFileA(skygfx_dbg.log -> skygfx_dbg_<date>_<HHMMSS>.log)`,
then truncates the live file and writes the `[SESSION]` header. The name is therefore the
**rotation time** (= start of the *next* run).

Cross-check with the termination probe (`crashhandler.cpp:319-411`): its install receipt
`[PROBE] probe-install TERM only ... caller=0x...` is written at CRT init, **before** DllMain rotates
the log - so it lands at the tail of the *previous* run's file and its caller is an address in the
*next* run's module:

| Archive | Tail `[PROBE]` caller | Next run `dllModule` | caller - base | Archive mtime = probe write time |
|---|---|---|---|---|
| `_213314` | `0x5F19FB1C` | run B: `0x5F030000` | `0x16FB1C` | 21:33:14.348 |
| `_213418` | `0x5F29FB1C` | run C: `0x5F130000` | `0x16FB1C` | 21:34:18.266 |

Same offset, two runs, and the `[SESSION]` lines follow 15 ms later - the mapping is proven.
**The `[PROBE]` line at the end of an archive belongs to the run after it**; do not read it as that
run's last action.

| Run | Process | skygfx pid | skygfx `dllModule` | Window (from surviving logs) |
|---|---|---|---|---|
| A | earlier, undated | (no header) | `0x5D650000` | 17:50:50.488 - 17:53:23.626 (2m33s) |
| B | 21:33 | 13484 | `0x5F030000` | 21:33:09.942 - 21:33:56.353 (46s) |
| C | 21:34 (last) | 28708 | `0x5F130000` | 21:34:15.804 - 21:34:53.699 (38s) |

## 3. Interleaved timeline

### Run A (undated, 17:50)
No other log survives from this run (Earshot/CLEO files were rotated/overwritten later).

| Time | Source | Event |
|---|---|---|
| 17:50:50.488 | skygfx | log starts (`SEQ 0 FRAME 0`, MemPress), no `[SESSION]` header |
| 17:50:50.489 | skygfx | VEH + watchdog installed, `skygfx loading`, `dllModule=5D650000` |
| 17:50:50.565 | skygfx | `DllMain complete, all hooks applied` |
| 17:53:23.626 | skygfx | last line: `[VehIV] frame=5936 ...` (mid-frame) - **no detach** |

### Runs B and C (21:33-21:34)

| Time | Run | Source | Event |
|---|---|---|---|
| 21:33:09.942 | B | Earshot | handler loads: `ver check ... host exe is not SA 1.0 US ... continuing` |
| 21:33:10.017 | B | Earshot | `=== earshot_reminid loading ===` |
| 21:33:10.093 | B | Earshot | `CRASH[1]` 0x40010006 @ 0x7552B702 |
| 21:33:14.348 | B | skygfx | `[PROBE] probe-install TERM only` (CRT init, appended to A's file) |
| 21:33:14.363 | B | skygfx | `[SESSION] ... 21:33:14 pid=13484`; A's log rotated to `_213314` |
| 21:33:14.477 | B | skygfx | `DllMain complete, all hooks applied` |
| 21:33:19.601 | B | Earshot | `EarshotReminid.prev.log`: `Logging is disabled. Closing log file...` |
| 21:33:19.743 - 20.788 | B | Earshot | `CRASH[2]` - `CRASH[12]` (11 events) |
| 21:33:38.111 - 39.179 | B | Earshot | `CRASH[13]` - `CRASH[20]` (8 events); Earshot last write 21:33:39.272 |
| 21:33:56.353 | B | skygfx | last line: `[VehIV] frame=15543 ...` (mid-frame) - **process gone, no detach, no TERM** |
| 21:34:15.804 | C | CLEO | `Log started. CLEO v5.4.0` (process start) |
| 21:34:16.139 | C | Earshot | handler loads (same version warning) |
| 21:34:16.210 | C | Earshot | `=== earshot_reminid loading ===` |
| 21:34:16.235 | C | Earshot | `CRASH[1]` 0x40010006 @ 0x7552B702 |
| 21:34:18.266 | C | skygfx | `[PROBE] probe-install TERM only` (CRT init, appended to B's file) |
| 21:34:18.282 | C | skygfx | `[SESSION] ... 21:34:18 pid=28708`; B's log rotated to `_213418` |
| 21:34:18.308 | C | skygfx | `DllMain complete, all hooks applied` |
| 21:34:21.887 | C | Earshot | `EarshotReminid.log`: `Logging is disabled. Closing log file...` |
| 21:34:21.955 - 22.773 | C | Earshot | `CRASH[2]` - `CRASH[12]` (11 events) |
| 21:34:35.485 | C | CLEO | `Starting new game session, save slot: -1`, sound init, script list |
| 21:34:35.565 | C | CLEO | last line: `Listing CLEO scripts: - nothing found` |
| 21:34:36.530 - 37.452 | C | Earshot | `CRASH[13]` - `CRASH[20]` (8 events); Earshot last write 21:34:37.551 |
| 21:34:38.619 | C | Renewed120 | last write (init listing; ends with the pool-size warning) |
| 21:34:38.641 | C | DXVK | last write (device reset / `Setting display mode: 1920x1080@0`) |
| 21:34:53.699 | C | skygfx | last line: `[VehIV] frame=54428 ...` (mid-frame, CJ-house interior) - **process gone, no detach, no TERM** |

## 4. Which skygfx run each Earshot log belongs to

The Earshot handler writes at fault time, and its log is rotated the same way (prev = renamed at
the next process start):

- `EarshotReminid_dbg.prev.log` (21:33:09.9 - 21:33:39.2) overlaps **run B** (skygfx 21:33:14.4 - 21:33:56.4).
  Earshot loads ~4.4 s before skygfx in that process.
- `EarshotReminid_dbg.log` (21:34:16.1 - 21:34:37.5) overlaps **run C** (skygfx 21:34:18.3 - 21:34:53.7),
  loading ~2.1 s before skygfx.
- `EarshotReminid.prev.log` (21:33:19) -> run B; `EarshotReminid.log` (21:34:21) -> run C.

In both runs Earshot stops logging 16-17 s before skygfx's last line - because it only logs events
(none after the last exception burst), not because it died first.

## 5. What Earshot's "CRASH" lines actually are

- All 250 `code=` occurrences (20 top-level events per run, dumps cumulative) are
  `0x40010006` at `0x7552B702` = `DBG_PRINTEXCEPTION_C` raised inside `kernelbase!OutputDebugString`.
  This is a first-chance, non-fatal exception that normally nobody sees; Earshot's VEH logs it
  and labels it `CRASH`.
- No other exception code appears in either file - no `0xC0000005`, no fail-fast.
- No dump was written for them (`EarshotCrash_*.dmp` / `skygfx_crash_*.dmp` newest is 15:06 today),
  the game kept rendering for 16-17 s after the last one, and the pattern is identical in both
  runs (bursts: 1 at load, 11 about 6-10 s later, 8 about 15-18 s after that).
- The dump registers point into one module based near `0x60A40000` in run B, shifted by
  `+0x20000` in run C (ASLR). I cannot resolve which module from the logs alone - most plausibly
  the EarShot module itself printing debug output that its own VEH catches, but that is inference.

## 6. Per-run verdict

| Run | skygfx end | `DLL_PROCESS_DETACH` block | `[PROBE] TERM` | dump / `[HANG]` / `FAILFAST` | Verdict |
|---|---|---|---|---|---|
| A (17:50) | mid-frame, 17:53:23.626 | absent | n/a (probe evidence not preserved) | none | **abrupt** |
| B (21:33) | mid-frame, 21:33:56.353 | absent | absent (probe installed at 21:33:14.348) | none | **abrupt** - not a clean quit |
| C (21:34, last) | mid-frame, 21:34:53.699 | absent | absent (probe installed at 21:34:18.266) | none | **abrupt** - not a clean quit |

Why this is decisive for skygfx: the current detach path logs `texdb shutdown complete`,
`envmap shutdown complete`, ... and finally `DLL_DETACH complete` (`src/core/main.cpp:6425-6498`).
None of those lines exists in any of the three logs. The probe (`crashhandler.cpp:319-411`) would
append `[PROBE] TERM code=... caller=...` for an in-process `ExitProcess`/`NtTerminateProcess`;
none exists either. The logger keeps the file open with `FILE_SHARE_READ|FILE_SHARE_WRITE`
(`diagnostics.cpp:833-838`), so the probe's append can normally succeed - the missing TERM line is
meaningful, not an I/O artifact.

Non-fatal state of the other logs at the end: CLEO's last line is a normal script-list message,
DXVK and Renewed120 have no shutdown messages at all, Earshot's dbg log ends with its last dump and
`--- END LOG ENTRIES ---`, its normal log with `Logging is disabled`. None of them records an unload.

## 7. Most likely sequence of events - last session (run C)

1. ~21:34:15.8 - `gta_sa.exe` starts; CLEO 5.4.0 initializes (log truncated per launch).
2. 21:34:16.1-16.2 - EarShot.asi loads; exe version check warns (`host exe is not SA 1.0 US`);
   `earshot_reminid` loads; its VEH logs the first `0x40010006` debug-print exception at 21:34:16.235.
3. 21:34:18.266 - skygfx.asi CRT init appends the probe-install receipt to the previous run's
   still-present log; DllMain rotates it to `_213418` and starts the new session
   (21:34:18.282, pid 28708); hooks complete at 21:34:18.308; rendering proceeds normally
   (building/vehicle PBR paths, interior CJ-house textures).
4. 21:34:21.9-22.8 - a burst of 11 more debug-print exceptions; at 21:34:21.887 Earshot closes its
   normal log (`Logging is disabled`).
5. 21:34:35.5 - CLEO starts a new game session (save slot -1), initializes sound, lists scripts
   (none); last CLEO write 21:34:35.565.
6. 21:34:36.5-37.45 - a second burst of 8 exceptions; Earshot stops writing at 21:34:37.5.
7. 21:34:38.6 - Renewed120 and DXVK write their last lines (DXVK after a device reset).
8. 21:34:53.699 - skygfx writes its last line mid-frame (`[VehIV] frame=54428`). The process then
   disappears **without** the detach block and **without** the terminate probe firing.

Most likely: the game was **terminated from outside (killed)** at ~21:34:53.7. That is the only
path that explains all three facts at once - no detach lines, no `[PROBE] TERM`, no dump. A
handler-bypassing fault (stack overflow, `int 29h` fastfail) is the alternative that would also
log nothing, but no dump and no `FAILFAST` line (that stub is hooked too) argue against it. The
logs cannot exclude that the game was paused/menu-suppressed at that point and killed later.

## 8. Caveats

- Run A's date is unknown (no `[SESSION]` header, no date in content). Only its time-of-day exists.
- Archive filenames are rotation times; use the `[SESSION]` lines (or content spans) to date runs.
- `[PROBE]` lines at archive tails belong to the following run (section 2).
- Earshot's "CRASH" label is a misnomer for first-chance `0x40010006` exceptions; no fatal
  exception was recorded in either run.
- DXVK / Renewed120 / CLEO logs have no shutdown marker, so they cannot independently prove
  clean vs abrupt endings; the verdict rests on skygfx's detach block and the termination probe.
