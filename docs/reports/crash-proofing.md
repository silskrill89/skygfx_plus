# Crash-proofing C1–C4 — implementation report (2027-01-01)

> Executes `docs/reports/final-fixes-approval.md` §5b (GO-approved). Context: a session ended
> silently (no SEH, no dump, no WER, our handler never fired) and the 16 MB log cap blinded the
> final 29 minutes. Goal: any future fault is attributed within seconds — never blind again.

Lane: IMPLEMENTATION. Files touched (only these four):

| File | Change |
|---|---|
| `src/core/diagnostics.cpp` | C1 ring log + C2 `[Modules]` inventory (+ stale `.1` archiving at startup) |
| `src/core/crashhandler.cpp` | C3 `[EXIT]` clean-exit marker (`atexit`, direct write) |
| `tools/wer_localdumps.reg` (new) | C4 machine-wide WER LocalDumps key |
| `tools/wer_localdumps_readme.txt` (new) | C4 apply/verify/revert + interactions |

No build, no INI/GTA write, no shader touched (so `--check-shaders` not run).

---

## C1 — ring log (16 MB latch → size-triggered rotation)

**Where:** `src/core/diagnostics.cpp:88-106` (constants/state), `:218-300` (`diag_logRotateLocked`),
`:302-341` (`diag_logWrite`), `:1679` (init reset), `:1693-1718` (startup archive of the prev run's
`.1`).

**Removed:** `s_logCapped` (the hard per-run latch), the early-return in `diag_logWrite`, and the
`if(s_logVolBytes >= CAP)` latch branch. Telemetry never goes silent mid-session any more.

**Rotation semantics**
1. Trigger: bytes in the **active segment** (`s_logSegBytes`, reset at init and at each rotation) reach
   `DIAG_LOG_SIZE_CAP` (16 MiB). `s_logVolBytes` stays the cumulative since-init counter the
   `[LogVol]` receipt already reports, so no existing receipt field changes meaning.
2. Under the writer lock (`s_diagThrottleLock.cs`, we are already inside `diag_logWrite`):
   `FlushFileBuffers` → `CloseHandle` → `MoveFileExA(skygfx_dbg.log, skygfx_dbg.log.1, MOVEFILE_REPLACE_EXISTING)`
   → reopen `skygfx_dbg.log` with `OPEN_ALWAYS|FILE_APPEND_DATA` → reset `s_logSegBytes = 0`,
   `s_logRotations++`.
3. Rename fallback: if `MoveFileEx` fails (a tail/editor holding `.1`), `DeleteFileA(.1)` +
   `MoveFileA`; if that fails too the SAME file keeps being appended and the receipt says
   `rotated=0 renameErr=<n>`. No latch, no blind window — disk keeps growing rather than the log
   stopping.
4. Reopen failure: `s_logHandle` stays `INVALID_HANDLE_VALUE`; the lazy open at the top of
   `diag_logWrite` retries on the next line (`:315-319`). A transient error costs nothing permanent.
5. **Disk bound is 2× cap (32 MB)**: exactly ONE backup (`.1`) is kept — every rotation replaces it.
   No rotation counter limit, by design (a limit would be a new latch).
6. `diag_ringPersistTry` (VEH durable `[SEQ]` lines) also charges `s_logSegBytes` (`:480`) so the
   trigger accounts for those bytes; it never rotates itself (it is the never-block path).

**Receipt (first line of the NEW segment, so a reader of the current file sees history continues):**

```
[LogVol] capped bytes=<segBytes> cap=16777216 rotated=1 seg=<n> total=<sinceInitBytes> next=<...>\skygfx_dbg.log.1
[LogVol] capped bytes=<segBytes> cap=16777216 rotated=0 seg=<n> total=<sinceInitBytes> renameErr=<winerr>
```
The old prefix `[LogVol] capped bytes=… cap=…` is kept verbatim so existing greps still match;
`rotated=1|0`, `seg=` and `total=` are the new ring fields (documented choice per the brief).

**Startup session** (`:1693-1721`): the previous run's leftover `skygfx_dbg.log.1` is archived as
`skygfx_dbg_<lastwrite>_seg1.log` **before** the existing newest-4 archive cap runs, so (a) a
rotated run keeps BOTH halves after a silent death and (b) the new run's `skygfx_dbg.log.1` is never
a mix of two sessions. Name collision → the stale `.1` is deleted (it is not this run's data).

**`[LogVol]` receipt (existing 60 s line)**: two fields appended at the END so existing positions are
unchanged — `seg=<bytes in the current segment> rot=<rotations this run>`. `bytes=` stays cumulative
across segments, so `bytes` vs `seg` is how a reader knows the current file holds only the tail
(`src/core/diagnostics.cpp:756-760, 826-830`).

**crashAppendLog / probeAppendLog / `[EXIT]` compatibility:** all of them resolve
`<dll dir>\skygfx_dbg.log` and open **by path per line** (`crashhandler.cpp:127-190, 543-590`), never
through `s_logHandle` — verified, no change needed: they land in whatever segment is current after a
rotation. `diag_ringDump`/`diag_writeMinidump` likewise use `s_logPath`/own handles.

---

## C2 — `[Modules]` session inventory

**Where:** `src/core/diagnostics.cpp:1603-1650` (`diag_logModules`), called at `:1812` right after the
`[SESSION]` header in `diag_init`.

**Mechanism:** `CreateToolhelp32Snapshot(TH32CS_SNAPMODULE)` / `Module32First|Next` — kernel32 only,
**no `psapi.lib` link change** (avoided `EnumProcessModules` deliberately; no build file touched).
Bounded by the existing `DIAG_MODULE_CAP`(512) walk guard and `DIAG_SESSION_MODULES`(64) printed lines.

**Receipt format** (one line per module, then one summary):
```
[Modules] 00 base=0x00400000 size=0x00A00000 name=gta_sa.exe path=E:\games\gtasa_skygfx_plus\gta_sa.exe
[Modules] 01 base=0x10000000 size=0x0002C000 name=skygfx.asi path=E:\games\gtasa_skygfx_plus\skygfx.asi
...
[Modules] done total=<n> listed=<n> cap=64 overflow=<n> pid=<pid>
```
`path` is truncated to 112 chars. Failure path: `[Modules] enumerate failed err=<n> pid=<pid>`.
Attribution is arithmetic: owner = the module with `base <= EIP < base+size`, offset = `EIP-base`
(resolves e.g. the recurring `0x5FBCD41D` without symbols, even when only a third-party logger
caught the AV).

---

## C3 — `[EXIT]` clean-exit marker

**Where:** `src/core/crashhandler.cpp:390-477` (`crashAppendRawLine`, `crashExitMarker`), registered
at `:502` inside `CrashHandlerInstaller::CrashHandlerInstaller()` (the existing CRT static
initializer, `:495-503`) with `atexit(crashExitMarker)`; `#include <stdlib.h>` added at `:39`.

**Why atexit and not a main.cpp hook:** the DLL is static-CRT (`/MT`), so its atexit table runs from
`__crt_deinitialize` during `DLL_PROCESS_DETACH` — on `exit()`/`ExitProcess` (orderly quit) and on
`FreeLibrary`. That means no `main.cpp` edit was needed (out of this lane's file list), and it covers
termination orders where main.cpp's own detach teardown did not run to completion. It runs AFTER
main.cpp's `diag_shutdown()` closed the shared writer handle, hence the **direct independent-handle
write** (`CreateFileA(FILE_APPEND_DATA)` + `WriteFile` + `FlushFileBuffers`, `__try/__finally` close),
same contract as `crashAppendLog`.

**Receipt format:**
```
[YYYY-MM-DD HH:MM:SS.mmm] [EXIT] code=pending(0x00000103) reason=clean pid=<pid>
[YYYY-MM-DD HH:MM:SS.mmm] [EXIT] code=0x%08X reason=clean pid=<pid>
```
`code=pending` is the normal case: a CRT terminator cannot read the real exit code
(`GetExitCodeProcess` returns `STILL_ACTIVE` while the teardown is still running). **The real code
is in the section-5 `[PROBE] TERM code=…` line**, which already fires on `NtTerminateProcess`
(also the path taken by `ExitProcess`) — the two lines are read together.

**Evidence decision table** (also written into the source at `:402-415`):
| Tail of `skygfx_dbg.log` | Meaning |
|---|---|
| `[PROBE] TERM code=0x00000000` + `[EXIT] reason=clean` | orderly quit, exit code 0 |
| `[PROBE] TERM code≠0` + `[EXIT] reason=clean` | orderly teardown, non-zero exit code |
| `[PROBE] TERM`, no `[EXIT]` | `TerminateProcess` on the current process — CRT atexit never ran |
| `[PROBE] FAILFAST` | `RaiseFailFastException` path |
| neither `[PROBE]` nor `[EXIT]` (log just stops) | `int 29h` fastfail (heap corruption, /GS, CFG) or an EXTERNAL kill — WER LocalDumps (C4) + `[Modules]` (C2) are the evidence |

No VEH / unhandled-filter / hang-watchdog logic was modified.

### C3 audit (report-only): VEH + UEF coverage vs fastfail / `abort` / `TerminateProcess`

| Path | Reaches our code? | Covered by |
|---|---|---|
| AV / illegal instruction / stack overflow in our or the game's code, unhandled | yes | UEF `crashUnhandledFilter` (`:315-357`) → `[CRASH]` + `skygfx_crash_*.dmp`; VEH (`:1417-1790`) for stack overflow (`0xC00000FD`) and second-chance AVs |
| Guarded (first-chance) AVs | yes, ignored by design | 2nd-chance detection + 1 s/10 s repeat throttles (`VEH_REPEAT_*`) |
| `ExitProcess` / in-process `TerminateProcess` / `ExitProcess(n)` | yes | `[PROBE] TERM` stub hook (`:596-613`) + C3 `[EXIT]` |
| `RaiseFailFastException` (kernelbase/kernel32) | yes | `[PROBE] FAILFAST` hook (`:615-641`) |
| `int 29h` `__fastfail` — heap corruption (`RtlReportFatalFailure`), `/GS`, CFG, `__fastfail(FAST_FAIL_*)` | **NO** | no user-mode hook of ours can run (kernel terminates in the same syscall). WER handles the report → **C4 LocalDumps** is the only dump source |
| MSVC UCRT `abort()` / `std::terminate` / `_invalid_parameter` | partial | UCRT calls `_invoke_watson` → WER (fastfail/Watson depending on version). Some builds route via `RaiseFailFastException` (then the `[PROBE] FAILFAST` line fires); the pure `int 29h` tail is covered by C4 only |
| external `TerminateProcess` (another process, task manager, ASI loader) | **NO** | out of process by definition; evidence = `[EXIT]` absent + C4 dump if WER catches it |
| hang (frames stop, audio continues) | yes | watchdog (`:772-1110`, 15 s gameplay / 20 s cutscene) → `skygfx_hang_*.dmp` + `skygfx_hang_*.txt` + `diag_ringDump` |
| corrupt-heap crash *while* our handler unwinds | mitigated | handler is lock-free/direct-write; the log is in the OS cache before return; C1 keeps the file unbounded |

Findings worth knowing (no code changed):
1. **The existing `crashInstallWerBackup()` (`crashhandler.cpp:362-387`) downgrades C4.** It writes
   `DumpType=1` (mini) + `DumpMonitored=1` to the SAME HKLM key at every launch **when the game runs
   elevated**; launched normally the `KEY_WRITE` fails and nothing changes. Recommended follow-up
   (not done — outside this lane's mandate): read the existing `DumpType` and keep it when present.
2. A machine-wide `…\LocalDumps\gta_sa.exe` key already exists on this machine and reportedly points
   at an MTA install (`tools/set_wer_localdumps.reg` header) → importing C4 overwrites it (readme
   says how to capture the old value first).
3. A per-user HKCU LocalDumps key already exists (`tools/set_wer_localdumps.reg`, same folder,
   `DumpType=2`, `DumpCount=20`). Per-user takes precedence → on this account the effective
   `DumpCount` is 20, not 5. Both agree on folder/type.
4. `abort()` path has no skygfx-side hook; the C4 dump plus the absence of `[EXIT]` is the
   discriminator.
5. Hang watchdog's own `skygfx_hang_*.dmp` naming is independent of the log rotation — unaffected
   (verified: names come from `exeDir` in `crashFormatStampPath`, not from `s_logPath`).

---

## C4 — WER LocalDumps deliverable

- `tools/wer_localdumps.reg` — `HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows\Windows Error
  Reporting\LocalDumps\gta_sa.exe`; `DumpFolder` = `E:\games\gtasa_skygfx_plus\dumps`
  (`REG_EXPAND_SZ`, `hex(2)`, verified to decode to exactly that string + NUL, 66 bytes),
  `DumpType` = 2 (full), `DumpCount` = 5. Comment header with why/apply/revert/warnings.
- `tools/wer_localdumps_readme.txt` — apply steps (mkdir `dumps`, elevated `reg import`, one game
  start), verify (`reg query`), revert, and the three interactions listed in the audit above
  (existing HKLM value, HKCU precedence, `crashInstallWerBackup` DumpType downgrade when elevated).
- **Not applied to this machine** — no `regedit`/`reg import` was executed (as instructed).

---

## Validation

Command (bat pattern `%TEMP%\opencode\zs_crashproof.bat`, VS2022 Enterprise x86 `vcvarsall`,
vcxproj include list, `/Zs /W3 /MT /Zc:threadSafeInit- …`):

```
cl /Zs ..\src\core\diagnostics.cpp   -> EXIT=0  (only pre-existing: skygfx.h(2) C4005 _CRT_SECURE_NO_WARNINGS)
cl /Zs ..\src\core\crashhandler.cpp  -> EXIT=0  (clean, 0 warnings)
```
Both re-run after the final (comment-only) edit → still EXIT=0.

Skips (by instruction / out of lane):
- No build / deploy, no game launch → the runtime checks in §5b (rotation receipt past 16 MB,
  `[Modules]` line count on next session, `[EXIT]` on clean quit, forced-fault self-test) are
  **pending on the next build window**.
- `--check-shaders` not run (no HLSL touched).
- `reg import tools\wer_localdumps.reg` NOT executed (deliverable only).

Per-TU compile-clean, logic reviewed by reading the diff. Not yet proven by a live session.

---

*Fix type: crash-proofing C1-C4 | Duration: ~1 lane session | Files: src/core/diagnostics.cpp, src/core/crashhandler.cpp, tools/wer_localdumps.reg, tools/wer_localdumps_readme.txt, docs/reports/crash-proofing.md*
