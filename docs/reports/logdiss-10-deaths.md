# LD10 - Silent-death dissection (skygfx logs, 2026-12-21)

Read-only lane. Sources: everything in `E:\games\gtasa_skygfx_plus` -
`skygfx_dbg_2026-12-21_213314.log` (8.45 MB), `skygfx_dbg_2026-12-21_213418.log` (8.91 MB),
live `skygfx_dbg.log` (8.81 MB), `EarshotReminid_dbg[.prev].log`, `EarshotReminid[.prev].log`,
`Renewed120.log`, `gta_sa_d3d9.log`, `cleo.log`, and every `*.dmp` in the folder.

## Headline

- **3 skygfx runs, 0 clean exits, 0 watchdog hangs, 0 recorded crashes. All 3 vanished silently.**
- **No `[HANG]` line exists in any log, and no `skygfx_hang_*.dmp` exists on disk.**
- **No `[PROBE] TERM` / `[PROBE] FAILFAST` line exists anywhere.** The only `[PROBE]` lines are
  `probe-install ...`, and each one belongs to the *next* run, not the run it trails (proof below).
- **No dump of any kind was written after 2026-12-21 15:06:28.** The last real crash (15:06) is
  outside the three runs in scope.

## How runs were delimited

Each skygfx log file is one process run: the diag logger starts a fresh file at launch
(`[SEQ 0 ...]` at the top, `[SESSION]` header, one `dllModule=` line), and rotates the previous
file to `skygfx_dbg_<rotation time>.log` at the next launch. `[SEQ n FRAME f]` lines are the
durable-ring mirror of the normal log lines; **SEQ restarts at 0 in every file**, so the ring is
not replayed from the previous run (no cross-run persistence in these logs).

| Run | File | Start | End (last own line) | Duration | dllModule |
|-----|------|-------|---------------------|----------|-----------|
| S1 | skygfx_dbg_2026-12-21_213314.log | 17:50:50.488 | 17:53:23.626 | 2m33s | 5D650000 |
| S2 | skygfx_dbg_2026-12-21_213418.log | 21:33:14.363 | 21:33:56.353 | 42s | 5F030000 |
| S3 | skygfx_dbg.log (live) | 21:34:18.282 | 21:34:53.699 | 35s | 5F130000 |

Note: S1 has **no `[SESSION]` header** (S2/S3 do), even though all three report the same build
string `DrawSMAA-hoist d0886dd+1`. Either the header instrumentation postdates that deploy or the
header was lost; it is the one structural inconsistency between the three files.

## Per-run end state

| Run | Start | End | Last tag | End state | Evidence | Matching dmp |
|-----|-------|-----|----------|-----------|----------|--------------|
| S1 | 17:50:50 | 17:53:23 | `[VehIV] frame=5936` | **VANISHED (silent)** | Tail is mid-render (`VehIV`); no shutdown/detach lines, no `[PROBE] TERM/FAILFAST`, no `[HANG]`, no `CRASH`; trailing `probe-install` line is S2's | none (nearest `skygfx_crash_2026-12-21_150626.dmp`, 2h27m earlier) |
| S2 | 21:33:14 | 21:33:56 | `[VehIV] frame=15543` | **VANISHED (silent)** | Same pattern; trailing `probe-install` line is S3's | none |
| S3 | 21:34:18 | 21:34:53 | `[VehIV] frame=54428` | **VANISHED (silent)** | Same pattern, no successor run yet; log frozen at 21:34, `gta_sa.exe` absent from `tasklist` at 21:40 | none |
| E-prev | 21:33:09 | 21:33:39 | `CRASH[20]` (0x40010006) | stops silently (companion of S2) | Earshot VEH caught `DBG_PRINTEXCEPTION_C` storms, no dump | none |
| E-cur | 21:34:16 | 21:34:37 | `CRASH[20]` (0x40010006) | stops silently (companion of S3) | same | none |
| R120 | ~21:34 | - | `...pool is larger than the blend tables` | startup banner only, no end marker (companion of S3) | 37 lines | - |
| DXVK | ~21:34 | - | `Setting display mode: 1920x1080@0` | startup/device-reset only, no destroy (companion of S3) | 365 lines | - |
| CLEO | 21:34:15 | 21:34:35 | `Listing CLEO scripts: - nothing found` | no shutdown (companion of S3) | 624 lines | none |

Companion logs only exist for S2 (Earshot prev) and S3 (everything else, mtime 21:34); S1's
companions were rotated away.

## Ring persistence tails (last ring entries per run)

| Run | Last `[SEQ]` entries |
|-----|----------------------|
| S1 | `[SEQ 30099 FRAME 5936] [CamSwap] 0804C09C -> 195A892C ...` (preceded by `SEQ 30098 FRAME 5936 PERF [GodRays]`, `SEQ 30097 ... HeightFog`, `SEQ 30096 ... MotionBlur`, `SEQ 30095 ... IVGrade`) |
| S2 | `[SEQ 20457 FRAME 15543] [BldIblSamp] sidewgrass1 s1 was min=2 mag=2 mip=2 addr=3/3 -> ... wrote=0` (preceded by `SEQ 20456/20455/20454/20453` `[BldBlack] pipe=iv why=probe ...`) |
| S3 | `[SEQ 26908 FRAME 54423] PERF [CopyNormal] 0.00 ms` (preceded by `SEQ 26907 CopyDepth`, `26906 SSAO`, `26905 Velocity`, `26904 [SV-CMP]`) |

The last ring entry is the last thing the render path wrote before the process disappeared:
S1 `[CamSwap]`, S2 `[BldIblSamp]`/`[BldBlack]` probe, S3 `PERF` block. All three stop
mid-frame with no unwind, no detach, no dump.

`FRAME` is a **wrapping 16-bit counter**: S1 reaches 65533 and wraps (e.g. `FRAME 63208` at
`SEQ 25812`, then `FRAME 1714` at `SEQ 27904`). Do not use the raw max FRAME as progress.

## PROBE lines - attribution (important)

Found, and only these:

```
skygfx_dbg_2026-12-21_213314.log:45899  [PROBE] probe-install TERM only code=0x00000000 extra=0x00000000 caller=0x5F19FB1C
skygfx_dbg_2026-12-21_213418.log:37028  [PROBE] probe-install TERM only code=0x00000000 extra=0x00000000 caller=0x5F29FB1C
```

`probe-install` is emitted at `TerminationProbeInstaller` construction during CRT init
(`src/core/crashhandler.cpp:478`), before the diag logger rotates the file at the next launch.
Caller RVA proof:

- `0x5F19FB1C - 0x5F030000` (S2 base, from its own `dllModule=` line) = **0x16FB1C**
- `0x5F29FB1C - 0x5F130000` (S3 base) = **0x16FB1C**

Same RVA, different ASLR base => each trailing `probe-install` line was written by the *next*
process. Consequences:

1. The last line of an archive is **not** an end-of-run marker for that run.
2. **No run in the set wrote a `[PROBE] TERM` or `[PROBE] FAILFAST` line**, i.e. none of S1-S3
   ended through its own `NtTerminateProcess` stub (that covers ExitProcess, TerminateProcess,
   the ASI loader, and a watchdog) or `NtRaiseFailFastException` stub.
3. `TERM only` means the fail-fast hook **failed to install** in S2/S3 - a fail-fast death
   (`NtRaiseFailFastException`, heap corruption, `/GS`, CFG) would be invisible by design.

## DMP cross-reference (by time)

- `skygfx_hang_*.dmp`: **none** (`find -iname "*hang*"` finds no dump).
- Latest any dump: `skygfx_crash_2026-12-21_150626.dmp` + `EarshotCrash_2026-12-21_150628.dmp`
  (both dumpers on the same 15:06 event) - not covered by S1-S3.
- `skygfx_dbg_crash.dmp` (27.6 MB) is stale (Jul 21).
- No `*.dmp` has an mtime after 2026-12-21 16:00. So **S1, S2, S3 each have no matching dump** -
  neither crash nor hang.

## Earshot "CRASH[n]" is a false positive

`EarshotReminid_dbg[.prev].log` contain ~20 `CRASH[n]: code=0x40010006 at 0x7552B702
(zone=HEAP/DLL)` per process. `0x40010006` is `DBG_PRINTEXCEPTION_C` (OutputDebugString) and
`0x7552B702` is the `RaiseException` site - every debug string is logged as a "crash" by
Earshot's VEH. No Earshot dump was written for any of them (latest Earshot dmp is 15:06). These
are **not** crash evidence.

## End-state ranking (as seen in this log set)

1. **Silent vanish** - 3/3 skygfx runs (plus all companion logs stop without an end marker).
   No dump, no `TERM`/`FAILFAST`, no `[HANG]`, no shutdown/detach.
2. **Benign debug-print exception storm** mislabeled `CRASH[n]` - 2/2 Earshot logs, ~20/process, none dumped.
3. Clean exit - 0.
4. Watchdog hang - 0.
5. Recorded crash with dump - 0 within these runs (last real crash 15:06, outside).

## Which run crashed?

None of the three produced a recorded crash. All three died abnormally and silently, and the
evidence cannot separate **external kill** (a kernel-mode `TerminateProcess` from another process
never executes the target's ntdll stub, so the probe stays silent) from a **handler-bypassing
death** (int 29h / stack overflow / fail-fast - the fail-fast hook was not even installed here).
The watchdog also stayed silent, so this was not a render-thread hang it could see.

Open question for the next lane: S1-S3 all stop right after the first `[VehIV]` vehicle line of
the session (`VehIV` appears exactly once per run, as the last own line). That is the one
reproducible correlation in the tails; it may be coincidence (the line is one-shot, fired when the
first IV-pipe vehicle is drawn) or it may locate the death in the vehicle-render path.
