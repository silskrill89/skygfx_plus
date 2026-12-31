# Renewed120 crash surface - every plausible way the silent death involves it

Lane: forensics. Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-21.
Read-only analysis of `Renewed120.asi` / `.log` / `.ini`, the skygfx and DXVK logs, the dumps
and the prior reports. Only write: this file.

Sources read: `E:\games\gtasa_skygfx_plus\Renewed120.log` (37 lines), `Renewed120.ini` (74
lines), `Renewed120.asi` (PE, strings, imports, exports, disassembly), `skygfx_dbg*.log`
(5 runs), `gta_sa_d3d9.log` (DXVK), `EarshotReminid_dbg.log`, today's `.dmp` module lists and
stacks, `docs/reports/crash-master-timeline.md`, `logdiss-07-renewed.md`,
`crash-window-logs.md`, `src/core/crashhandler.cpp`, `src/core/diagnostics.cpp`,
`src/render/postfx.cpp`, `src/rw/MemoryMgr.h`, `src/core/main.cpp`, `src/render/envmap.cpp`,
`src/render/pipeline_transform.cpp`, `src/render/interiorShadows.cpp`.

Marking: **[fact]** = read from the binary or a log line; **[inference]** = reasoned from
those facts; **[hypothesis]** = not yet proven.

---

## 1. What Renewed120.asi is (binary facts)

**[fact]** PE32 DLL, no EXE header, one export `InitializeASI`, image base `0x10000000`,
`SizeOfImage 0xF3D000`, timestamp 2026-11-15 19:33 UTC, version string "Renewed120 v0.81
for GTA San Andreas 1.0 US" (`Renewed120.ini:2`). Sections: `.text 0x288D6`, `.rdata
0xB2B4`, `.data` raw `0xC00` but **virtual `0xF01E7C` (~15.7 MB of zero-filled tables)**,
`.fptable 0x80`, `.reloc 0x25B8` (ASLR-capable - and the dumps show it loaded at
`0x5C8C0000`, `0x5D4F0000`, `0x5CF20000`, `0x5B7C0000` on different runs).

**[fact]** Imports that matter here:
- `USER32`: `EnumDisplaySettingsW`, `MonitorFromWindow`, `GetMonitorInfoW`, `SetWindowPos`,
  `SetWindowLongW`, `GetWindowLongW`, `GetWindowRect`, `SetForegroundWindow`,
  `SetActiveWindow`, `SetFocus`, `GetAsyncKeyState`.
- `KERNEL32` (mostly static-CRT): `VirtualAlloc`, `VirtualProtect`, `FlushInstructionCache`,
  `SetUnhandledExceptionFilter`, `UnhandledExceptionFilter`, `RaiseException`,
  `TerminateProcess`, `ExitProcess`.
- `WINMM`: `timeBeginPeriod`.
- **No `AddVectoredExceptionHandler`** - Renewed installs no VEH of its own.

**[fact]** Its INI enables, among others: `WindowMode=1` (borderless), `DesktopResolution=1`,
`RefreshRateFix=1`, `ForceHz=0`, `FpsCap=-1`, `VSync=0`, `NoFrameLimiter=1`,
`LogicHz=30`, `FixedStep=1`, `Interpolate=1`, plus 4 shadow features
(`StaticShadowFix`, `SmoothCarShadows`, `CarStencilEachFrame`, `LightsEveryFrame`,
`Renewed120.ini:7-66`).

### 1.1 Hooks it installs (disassembled, not guessed)

**[fact]** Its `HookCall(callSite, hookFn, origOut, expectedTarget)` at `0x10002D30`:
requires `byte[callSite]==0xE8`, resolves the current rel32, logs a mismatch
(`HookCall %08X: target is %08X, expected %08X (another mod hooked it, chaining)`,
string `0x1002A3D0`), stores the **current** target in `origOut`, `VirtualProtect`s and
rewrites the rel32 to its own hook. It chains by design.

**[fact]** Device hooks:
- `IDirect3D9::CreateDevice` (vtable slot 16) replaced at `0x10007159-0x1000719C`
  (saved original at `0x10036AC4`).
- Inside its CreateDevice hook: `IDirect3DDevice9::Reset` (slot 16) -> `0x10005520`,
  `Present` (slot 17) -> `0x10005040` (`0x10003CC2`, `0x10003CF7`; saved at
  `0x10036AC8`, `0x10036ACC`).

**[fact]** Its Reset hook `0x10005520` first calls the pp-preparer `0x10002A80(pp, "Reset")`,
then the original Reset, then - if the original returned 0 and `pp != NULL` - calls
`0x100011E0(hwnd, pp)`.

**[fact]** `0x10002A80` with `WindowMode==1` (`[0x10036008]==1`) writes
`pp.Windowed=1` (`[esi+0x20]`), `pp.FullScreen_RefreshRateInHz=0` (`[esi+0x30]`), forces
`pp.BackBufferFormat=22` if zero, and logs `"%s: %ux%u -> borderless windowed"`
(string `0x1002A2F0`). With `WindowMode==0` and `RefreshRateFix=1` it enumerates display
modes (`EnumDisplaySettingsW`) to pick a refresh rate and writes it into
`pp.FullScreen_RefreshRateInHz` (`0x10002C18-0x10002CB0`, strings `0x1002A314`,
`0x1002A2B4`).

**[fact]** `0x100011E0` calls `MonitorFromWindow`, `GetMonitorInfoW`, `SetWindowLongW`
(strips `WS_CAPTION`-class bits: `and eax, 0xFFFDFCFE`), `SetWindowPos(SWP flags 0x60)`,
`SetForegroundWindow`, `SetActiveWindow`, `SetFocus` on the game window, then logs
`"borderless window %dx%d at %d,%d (monitor %dx%d)"` and calls `0x10001330` again.
It runs **after** a successful Reset.

**[fact]** Game call sites it patches (each `HookCall(site, hook, orig, expected)`), from
the immediates in `.text`:

| Site | Renewed hook | Expected original | Note |
|---|---|---|---|
| `0x53DDD6` | `0x100058F0` | `0x707F40` | **also hooked by skygfx** (`main.cpp:6110`) |
| `0x53E0BE` | `0x10005920` | `0x707F40` | **also hooked by skygfx** (`main.cpp:6111`) |
| `0x53E981` | `0x10003DB0` | `0x53BEE0` | logged as chained over another mod |
| `0x53E98B` | `0x10003110` | `0x507750` | logged as chained over another mod |
| `0x53E997` | `0x100055F0` | `0x7354E0` | 6 bytes after `0x53E98B` |
| `0x53E9F9` | `0x10003610` | `0x5556E0` | **also hooked by skygfx** (`envmap.cpp:2122`) |
| `0x53EA0D` | `0x10005590` | `0x706AB0` | shadow array walker |
| `0x53EA7E` | `0x100032C0` | `0x53D7A0` | |
| `0x53DD31`, `0x53E004`, `0x53E142` | `0x10005460` | `0x6EF650` | |
| `0x726AE4` | `0x100042E0` | `0x725040` | |
| `0x745AF0` | `0x10005A40` | `0x74629C` | display path |
| `0x745252` | (byte patch) | - | VSync stub, logs "VSync: off" |

**[fact]** `Renewed120.log:2,32` - at run time `0x53E981` already pointed at `0x60AB7570`
and `0x53E98B` at `0x60F94A00`, i.e. **two other ASI-module trampolines are already in
those chains** before Renewed.

**[fact]** The two `0x60xxxxxx` owners are **not identified**: module bases are randomised
per process (Renewed itself moves: `0x5C8C0000` / `0x5D4F0000` / `0x5CF20000`), no
same-run module list survives, and the 15:06 dump's map cannot be carried to the 22:43
run. In that dump `0x60AB7570` happened to fall inside `BulletWorks.asi`
(`0x609B0000+0x114000`) but that is a different process load. `skygfx.asi` is
`0x5FBC0000` in run E and `SilentPatchSA` `0x602F0000`, so neither target is ours or
SilentPatch's in run E.

---

## 2. Run-by-run log comparison (all recent runs)

Archive filenames are rotation times (the next run's start), per `logdiss-09-correlation`.

| Run | Log file | Session start | Last line | Duration | pid | skygfx base | Last 3 events | Clean exit? |
|---|---|---|---|---|---|---|---|---|
| A | `skygfx_dbg_2026-12-21_213314.log` | 17:50:50.488 | 17:53:23.626 | 2m33s | - | `0x5D650000` | CamSwap(type2), WVP repair, VehIV | **no** |
| B | `skygfx_dbg_2026-12-21_213418.log` | 21:33:14.363 | 21:33:56.353 | 42s | 13484 | `0x5F030000` | PS2Building, VehIV | **no** |
| C | `skygfx_dbg_2026-12-21_222332.log` | 21:34:18.282 | 21:34:53.699 | 35s | 28708 | `0x5F130000` | CamSwap(type2), WVP repair, VehIV | **no** |
| D | `skygfx_dbg_2026-12-21_224311.log` | 22:23:32.826 | 22:24:27.380 | 55s | 10256 | `0x5BFC0000` | CamSwap(type2), WVP repair, VehIV | **no** |
| E | `skygfx_dbg.log` (live) | 22:43:11.471 | 22:44:53.365 | 1m42s | 29264 | `0x5FBC0000` | CamSwap(type2), WVP repair, VehIV | **no** |

**[fact]** None of the five has `DLL_PROCESS_DETACH`, a `[HANG]` line, a `[PROBE] TERM`
line, a `[CRASH]` line, or a dump written at its end (the newest `skygfx_crash_*` is
15:06; there is no `skygfx_hang_*.dmp`).

**[fact]** Run E: `CamSwap` occurs only 3 times - twice type=1 early, then exactly one
type=2 (parallel/ortho, `n=0.0032 f=6.3284`) at `22:44:53.364`, one millisecond before the
last line (`[VehIV]` `22:44:53.365`). Runs A, C and D end with the same triple.

**[fact]** Run E device timeline: `[RESET] enter gen=1` at 22:44:17.470, `hr=0`,
`recreate gen=1 ok=1`, `exit`; `[RESET] enter gen=2` at 22:44:37.795, `hr=0`,
`recreate gen=2 ok=1`, `exit`; **no third Reset**, and the process kept rendering until
22:44:53.

**[fact]** DXVK (`gta_sa_d3d9.log`) has three `ResetSwapChain` blocks = initial creation
plus the two resets above. All three request `Windowed: false` and print
`Setting display mode: 1920x1080@0`. The third block ends at EOF with no `Presenter:`
line. DXVK writes no timestamps.

**[fact]** `Renewed120.log` has **no timestamps**; it is config/init output (mtime 22:44,
same run as E). It cannot be placed relative to our lines except by module load order
(dumps list `Renewed120.asi` before `skygfx.asi`).

---

## 3. What the death mode can and cannot be (receipts)

**[fact]** Every first-chance exception is seen by the VEH chain. In run E, Earshot's VEH
logged **125 exceptions, all `0x40010006`** (`DBG_PRINTEXCEPTION_C`, OutputDebugString) and
nothing else (`EarshotReminid_dbg.log`). Our VEH logs nothing to disk, but it sits in the
same chain. So **no AV, no stack overflow and no breakpoint reached user-mode dispatch in
run E before the process vanished**. (Caveat: a fault inside a VEH, with a corrupted
stack, or in kernel mode would not be recorded.)

**[fact]** Our termination probe in run E is `probe-install TERM only` (the line at the end
of archive `..._224311.log`, `caller=0x5FD30CFC`). The `NtRaiseFailFastException` hook
**did not install** (`crashhandler.cpp:443` requires the ntdll stub to start with `0xB8`;
on this system it does not).

**[fact]** Our unhandled filter (`crashhandler.cpp:241-264`, installed at CRT init) would
write `[CRASH] ...` plus a minidump for any exception that reaches it. Nothing was written.
The WER LocalDumps backup also produced nothing; there are **no Application Error events
for gta_sa.exe** in the last 7 days even though the handler has written many dumps in that
period, so the event log cannot discriminate here.

**Death modes consistent with all receipts:** (a) an `int 29h` / `NtRaiseFailFastException`
fail-fast, (b) a hang followed by an external kill, (c) process termination from outside
(`TerminateProcess` in another process), (d) a fault whose dispatch itself failed.
**Inconsistent:** a normal unhandled AV (our filter would dump), a self `ExitProcess`
(the TERM probe would log), a >15 s render-thread hang while the process stayed alive
(the hang watchdog would dump), a clean quit (no DETACH block).

---

## 4. Mechanisms, ranked

Ranking = how well each mechanism explains "silent death" *and* implicates Renewed.

### M1 - Shared shadow/render call sites between Renewed and skygfx  (rank 1)

**[fact]** Renewed and skygfx hook the **same three call sites**: `0x53DDD6`, `0x53E0BE`
(both -> `0x707F40`) and `0x53E9F9` (-> `0x5556E0`), and work in adjacent bytes
(`0x53E981/0x53E98B/0x53E997` vs our `0x53E9F9`; `0x53EA0D/0x706AB0` vs the sites
`interiorShadows.cpp:32-34` deliberately avoids). Both mods chain (`MemoryMgr.h:275-284`
extracts the *current* target; Renewed's `HookCall` does the same), so each wraps the
other in some order.

**[fact]** Renewed keeps four shadow features on every frame (`Renewed120.log:17-20`),
and every recent run dies right after the RW current camera becomes the ortho camera
(`[CamSwap] ... type=2`, `n=0.0032 f=6.3284`) - the shape of a shadow/2D pass - followed by
one IV vehicle draw.

**Signature if true:** death (hang or fail-fast) immediately after an ortho `[CamSwap]` +
`[WVP] ortho projection repaired`, with `[VehIV]` as the last line; Renewed's log unchanged
(it writes nothing per frame); no AV record.
**Evidence for:** the address overlaps, the per-frame shadow patches, 5/5 runs ending at the
same observable point.
**Evidence against:** no Renewed address appears on any recorded stack (only one pointer
into Renewed's `.data` in the 2026-12-20 dump), and no AV is recorded - so a plain bad
pointer in the chain is not shown.
**How to test (user action):** temporarily rename `Renewed120.asi` and replay the same spot.
Then, if it stops, re-enable one feature at a time: `CarStencilEachFrame=0`, then
`SmoothCarShadows=0`, then `StaticShadowFix=0`, then `LightsEveryFrame=0`.

### M2 - Fail-fast from Renewed's CRT or heap corruption, invisible to every probe  (rank 2)

**[fact]** Renewed's static CRT contains the fail-fast paths: `IsProcessorFeaturePresent(0x17)`
then **`int 0x29`** at `0x100104F9`, and another `int 0x29` at `0x1001B0F7` (invalid
parameter, `0xC0000417` path), plus `TerminateProcess` at `0x100104D9` / `0x1001A411` and
`UnhandledExceptionFilter` at `0x100104C7`. A `/GS` cookie failure, `_invalid_parameter`,
purecall or a corrupted heap inside Renewed ends in exactly this path.
**[fact]** `int 29h` and `NtRaiseFailFastException` bypass VEH and SEH, and our FAILFAST
probe is not installed in this run (M above).

**Signature if true:** process disappears instantly; no `[PROBE] TERM`, no `[PROBE]
FAILFAST`, no dump, no `[HANG]`, no VEH record; the last skygfx line is arbitrary.
**Evidence for:** it is the only death mode that leaves *exactly* this empty trace while
still being an in-process event; Renewed has the machinery; a 15.7 MB table region indexed
from enlarged pools is a realistic corruption source.
**Evidence against:** nothing proves Renewed actually tripped a check; an external kill
produces the same trace.
**How to test:** run under a debugger with `sxe 0xC0000409` (or fix the FAILFAST probe so it
logs the stub bytes and installs); read the process exit code (`0xC0000409` = fail-fast).
User action: A/B without Renewed to see whether the death mode changes.

### M3 - Hang (deadlock) in Renewed or in the shared render path, then external kill  (rank 3)

**Signature:** log stops mid-frame; process gone; no HANG dump because the render thread
stopped but the process was killed before the 15 s watchdog (`crashhandler.cpp:524,642`),
or the hang was in a non-render thread while the render thread kept ticking; no TERM line
because the kill happens in the killer's process.

**Evidence for:** a `Kernel-Power` event 41 exists at **15:14:12**, minutes after the 15:09
silent vanish - a machine that had to be reset is consistent with a hard hang (but also
with a power event); the death gap to the HUD capture in window A was ~7 s, shorter than
the watchdog; Renewed runs game logic at 30 Hz with a render split, a classic place for a
lock inversion.
**Evidence against:** for runs B-E the machine stayed up; if the user killed a frozen game
they would likely describe a freeze, not a crash. Not proven either way.
**How to test (user action):** when it happens, wait 30-60 s before killing. A
`skygfx_hang_*.dmp` + `[HANG]` line then proves hang; their continued absence after a
long wait points to fail-fast. Also note whether the window is frozen or gone.

### M4 - Hook chaining over another mod (`0x53E981`/`0x53E98B`) or over us  (rank 4)

**[fact]** Renewed chains over `0x60AB7570` and `0x60F94A00` (`Renewed120.log:2,32`) and its
`HookCall` calls whatever it found. If the wrapped hook breaks the callee's ABI
(naked hook, wrong calling convention, register clobber) or if two mods ever wrap each
other in a cycle, the result is stack corruption, infinite recursion or a wild return.

**Signature:** immediate AV in an ASI module (would be VEH-logged), stack-overflow
`0xC00000FD`, or `/GS` fail-fast (invisible). Renewed's log gains no line.
**Evidence for:** the chain is real and its outer targets are unknown third-party code;
renewed's own message says it is the second hook.
**Evidence against:** no AV or stack record in any silent-death run.
**How to test:** identify the two owner modules in a live run (module list while the game
runs), then A/B each. User action: remove the other mod first, Renewed second.

### M5 - Display-mode / refresh-rate changes feeding device Reset  (rank 5)

**[fact]** Renewed hooks Reset/Present/CreateDevice (section 1.1), edits
`D3DPRESENT_PARAMETERS` before Reset (`Windowed`, `FullScreen_RefreshRateInHz`,
back-buffer format) and after a successful Reset calls `SetWindowPos` /
`SetForegroundWindow` / `SetActiveWindow` / `SetFocus` on the game window from inside the
Reset hook. `SetWindowPos` synchronously delivers `WM_SIZE`/`WM_WINDOWPOSCHANGED`, which in
GTA/RW commonly calls back into the device pool/reset path - re-entrancy is possible.
`RefreshRateFix` can also select a refresh rate the monitor does not offer (it logs a
fallback) and D3D9 `Reset` then fails with `D3DERR_*`, which the game's present path
**discards** (`postfx.cpp:5350-5356`).

**Signature:** DXVK `ResetSwapChain` lines repeating with changing refresh/params,
`Setting display mode: <w>x<h>@<hz>` with a new Hz, a `[RESET] enter` with no `exit`, or a
skygfx frame log stopping immediately after a reset. A failed Reset with discarded HRESULT
gives a "device lost but game keeps drawing" state -> later silent death.
**Evidence for:** the code does exactly this on every Reset; our and its hooks share
`vtable[16]`; the DXVK log has 3 reset blocks in run E.
**Evidence against [fact]:** in run E DXVK requests `Windowed: false` and `@0 Hz` in all
three blocks, i.e. Renewed's `pp` edits were **not** in effect for those calls, and both
`[RESET]` receipts return `hr=0` and `exit`, with death 16 s later. So as configured and
observed, this mechanism was **latent, not active** in run E (it could still hang in the
post-Reset `SetWindowPos` if that branch ran; the `[0x10036AD2]` guard would suppress it
when `pp.Windowed` edits did not happen).
**How to test:** user: set `WindowMode=0` (exclusive) and check whether DXVK's
`display mode ...@Hz` changes from `@0` to a real refresh; watch for a `[RESET] enter`
without `exit`. Then A/B.

### M6 - Our hooks changed ordering, Renewed uses a resource after we released it  (rank 6)

**[fact]** `PostFX_DeviceResetHook` (`postfx.cpp:5374-5422`) releases every DEFAULT-pool
resource before calling the original Reset; Renwed's Reset hook calls the original first
and then touches the window. Depending on which hook is outer, Renewed's post-Reset window
code or Present hook can run while our resources are gone, or our release can run between
Renewed's pp edits and the actual `Reset`.

**Signature:** AV inside d3d9/Renewed during or just after a Reset; `[RESET]` line without
a following frame; DXVK error lines.
**Evidence for:** the two hooks demonstrably share one vtable slot; ordering is not logged.
**Evidence against:** `hr=0` on both resets and 16 s of healthy frames afterwards.
**How to test:** add an order receipt (which hook ran first) or A/B Renewed.

### M7 - Renewed's shadow walker reached from a shifted stack, interacting with our frames  (rank 7)

**[fact]** Renewed patches `0x53EA0D` -> `0x10005590` chaining to the walker `0x706AB0`
(`Renewed120.log` does not name it, but the disassembly does), and our
`interiorShadows.cpp:32-34` / `interiorShadows.h:27-29` record that Renewed reaches that
walker from a shifted stack, which is why we avoid patching it.
**Signature:** AV/corruption in `CShadows`/interior shadow code with a Renewed frame below.
**Evidence for:** documented in our own source; Renewed does hook the walker.
**Evidence against:** we do not patch the walker; no dump shows this stack.
**How to test:** A/B, and enable interior shadows to widen the window.

### M8 - Blend-table capacity with enlarged pools  (rank 8)

**[fact]** Renewed's warning (`Renewed120.log:37`) fires once (`0x1000423B`) when a pool
exceeds its tables. The capacity check `0x1000E430` compares `CPools` entries
`0xB74490` (peds, count `0x7C4`), `0xB74494` (vehicles, `0xA18`), `0xB7449C` (objects,
`0x19C`) against tables at `0x10884898` (cap `0x200`), `0x10898098` (`0x200`),
`0x108AB898` (`0x400`). So this install has vehicles/peds beyond the interpolation
capacity; the documented behaviour is a fallback to 30 Hz logic for those entities.
**Signature if it overruns:** corruption inside Renewed's 15.7 MB `.data` -> later `/GS`
fail-fast (M2) or an AV in Renewed.
**Evidence for:** a pool really is over capacity; `.data` is a huge unguarded table region.
**Evidence against:** the check exists and is explicit; no direct overrun was found. It is
a degradation warning, not an error.
**How to test:** user: lower the LimitAdjuster pool sizes (or raise Renewed's tables if
configurable) until the warning disappears, then replay. A/B.

### M9 - Address-space / heap exhaustion  (rank 9)

**[fact]** In window A `[MemPress]` peaked at priv 320 MB, VA 746 MB of 2 GB, min free
~930 MB, texture budget ~4.1 GB; Run E shows a 15.7 MB image for Renewed. Nothing is near
exhaustion. **Refuted** as a primary cause on current receipts (a leak would still be
worth watching over longer runs).

### M10 - "Renewed's own unhandled exception swallowed by a VEH"  (rank 10 - refuted)

**[fact]** Renewed imports no `AddVectoredExceptionHandler`, so it installs no VEH. Our VEH
(`diagnostics.cpp:540-583`) filters only `0xE06D7363`, `0x40010006`, `0x4001000A`,
`0x406D1388`, `0x80000003`; it records everything else in a memory ring and always returns
`EXCEPTION_CONTINUE_SEARCH` - it never suppresses. Earshot's VEH logged every
`0x40010006` it saw. So a fault in Renewed would be *seen and passed on*, not swallowed by
a VEH. The realistic variants are Renewed's own SEH (`__try/__except`) swallowing a fault
and continuing with bad state, or the CRT fail-fast (M2).

---

## 5. The two direct questions

**Would our VEH log a fault originating inside Renewed?**
No - not to disk. `diag_crashHandler` (`diagnostics.cpp:540-583`) has no module filter, so
it *would* record an AV/fault at any Renewed address as a ring entry, then pass it on. The
ring is only persisted when our unhandled filter runs (a later hard crash) or the hang
watchdog dumps. In a silent death the ring dies with the process. In run E neither our VEH
nor Earshot's wrote any fault, so no first-chance AV was dispatched at all.

**Would a fastfail from Renewed be invisible?**
Yes, completely, in this configuration. `int 29h` / `NtRaiseFailFastException` bypass VEH
and SEH; our FAILFAST probe did not install (`probe-install TERM only`), so nothing writes
`[PROBE] FAILFAST`; and no WER/Application-Error event exists for gta_sa.exe. The only
remaining receipt would be the process exit code (`0xC0000409`), which is not logged
anywhere. That is why M2 cannot currently be confirmed or excluded.

---

## 6. Verdict

1. **Most likely involvement:** the shared CShadows/Renderer hook region (M1/M7). Both
   mods are installed at `0x53DDD6`, `0x53E0BE` and `0x53E9F9`, Renewed runs 4 shadow
   features every frame, and every recent run ends immediately after the ortho shadow
   camera swap.
2. **Most likely reason the death is silent:** Renewed-class fail-fast (M2), then hang +
   external kill (M3). All receipts exclude a normal unhandled AV, a self-exit and a
   long-live hang.
3. **Least supported:** VEH swallowing (M10, refuted), memory exhaustion (M9, refuted),
   and - for run E as configured - the display/refresh path (M5), because DXVK saw
   `Windowed: false @0 Hz` despite `WindowMode=1/RefreshRateFix=1`, and both resets
   returned `hr=0`.

The cheapest discriminating tests, in order: (i) wait 60 s before killing the next death
to let the hang watchdog dump; (ii) repair/enable the FAILFAST probe or run under a
debugger to read the exit code; (iii) user A/B with `Renewed120.asi` renamed. Those three
separate M1/M2/M3 without any code change in the shadow path.
