# Crash-dump signatures - 2026-12-21 minidumps vs the 15:09 / 17:53 silent vanishes

Lane: DP1 (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Date: 2026-12-21.
Inputs (all in `E:\games\gtasa_skygfx_plus`):

- `skygfx_crash_2026-12-21_150626.dmp`
- `skygfx_crash_2026-12-21_141213.dmp`
- `skygfx_crash_2026-12-21_141200.dmp`
- `skygfx_crash_2026-12-21_010953.dmp`
- `gta_sa_d3d9.log` (DXVK log, mtime 17:53), `skygfx_dbg.log` (mtime 17:53)

Method: inline Python minidump parser (stream directory, ExceptionStream, x86
`CONTEXT` at Eip/Esp/Ebp offsets 184/196/180, ModuleListStream, MemoryListStream),
module-range resolution, and a stack scan that keeps module-mapped dwords from
`ESP` upward (a *heuristic* return chain - no PDBs, no unwind info). The faulting
code in `gta_sa.exe` was disassembled with capstone against the on-disk exe
(mtime Jun 27, so the file predates every dump).

---

## 1. Per-dump results

| Dump | Header time | Exception | EIP | Module+offset | Fault detail | Stack top (heuristic) |
|---|---|---|---|---|---|---|
| `..._150626.dmp` | 2026-12-21 15:06:28 | 0xC0000005 AV | 0x00746929 | `gta_sa.exe+0x346929` | READ @ 0x0; EAX=0 (from global `[0xC17054]`) | SilentPatchSA.asi+0x1158F, SilentPatchSA.asi+0x506A0, uxtheme.dll+0x2ADF7 |
| `..._141213.dmp` | 2026-12-21 14:12:13 | 0xC0000005 AV | 0x007480DB | `gta_sa.exe+0x3480DB` | READ @ 0x0; EAX=0 (from global `[0xC920D8]`) | gta_sa.exe+0x310842, CLEO.asi+0x1E470, user32.dll+0x380DE |
| `..._141200.dmp` | 2026-12-21 14:12:00 | 0xC0000005 AV | 0x005FBA9CE3 | `modloader.asi+0x9CE3` | READ @ 0x07970624; ESI=0x07970624 | gta_sa.exe+0x773174, modloader.asi+0x6EDFE, modloader.asi+0xD38F |
| `..._010953.dmp` | 2026-12-21 01:09:53 | 0xC0000005 AV | 0x00748E90 | `gta_sa.exe+0x348E90` | READ @ 0xFFFFFFFF; EAX=EIP=0x748E90 | skygfx.asi+0x8BA4F, skygfx.asi+0x8B9F0, gta_sa.exe+0x3FE9EA, skygfx.asi+0x568E8 |

All four are access violations in a 32-bit user context (`cs=0x23`,
`ContextFlags=0x0001007F`). The dump header timestamps match the file names exactly
(the machine's local time is UTC).

### Module environment (from each dump's module list)

| Dump | `gta_sa.exe` | `skygfx.asi` | `d3d9.dll` (DXVK) |
|---|---|---|---|
| 150626 | 0x00400000 sz 0x1177000 | 0x5DF70000 sz 0x3BD000 | 0x61250000 sz 0x1A000 |
| 141213 | 0x00400000 sz 0x1177000 | 0x5F520000 sz 0x3BC000 | 0x61250000 sz 0x1A000 |
| 141200 | 0x00400000 sz 0x1177000 | 0x5F520000 sz 0x3BC000 | 0x61250000 sz 0x1A000 |
| 010953 | 0x00400000 sz 0x1177000 | 0x5E560000 sz 0x3AB000 | 0x62B10000 sz 0x1A000 |

`skygfx.asi` has a different size in each session group (0x3BD000 / 0x3BC000 / 0x3AB000),
i.e. different builds were running at 01:09, 14:12 and 15:06. Many third-party ASIs sit at
identical preferred bases across dumps (no ASLR on those images), so equal bases across
dumps do not mean the same process; `vorbis.dll` differs between 141200 (0x033B0000) and
141213 (0x018F0000).

---

## 2. Signature groups

### G1 - NULL global-object dereference in `gta_sa.exe` window/device-management code (2 dumps)

Members: **150626** (EIP 0x746929) and **141213** (EIP 0x7480DB).

- Both fault on the same instruction pattern `8B 08` = `mov ecx, dword ptr [eax]` with
  `EAX=0`, after `mov eax, [global]`; the globals are `0xC17054` and `0xC920D8`.
  Fault detail is identical: READ @ 0x0.
- Both EIPs are in one code region, 0x7468E0-0x7481xx of `gta_sa.exe`.
- Disassembly at 0x7468E0 (dump 150626) resolves the IAT and shows window/focus code:
  `CreateEventA` (0x7468EC), `GetLastError` compared with `0xB7` =
  `ERROR_ALREADY_EXISTS` (0x7468F2-0x7468FD), `FindWindowA` (0x74690D),
  `SetForegroundWindow` (0x746918 and 0x74692C). When `FindWindowA` returns NULL the
  code at 0x746924 does `mov eax, [0xC17054]; mov ecx, [eax]` and dies - the global
  HWND/object pointer was NULL.
- Disassembly at 0x748054 (dump 141213) is the same family: switch on `[0xC8D4C0]`,
  then `mov eax, [0xC920D8]; mov ecx, [eax]; ... call [ecx+0x28]` - an indirect
  (vtable-style) call through a NULL global object.
- Stack top of 150626 is under SilentPatchSA frames; 141213 is under
  `gta_sa.exe+0x310842` / CLEO frames. Both chains include `user32.dll`.

### G2 - `modloader.asi` internal bad pointer (1 dump)

Member: **141200**, EIP `modloader.asi+0x9CE3`, READ @ 0x07970624 (`ESI` = the same
0x07970624, so the fault is a load through ESI). The stack below is almost entirely
`modloader.asi` frames (0x6EDFE, 0xD38F, 0x9FE60, 0x5C68B, 0x6C49A, ...), i.e. a
modloader-internal fault, not a skygfx/game-render path. Distinct signature.

### G3 - patched code at `gta_sa.exe+0x348E90` with `skygfx.asi` frames below (1 dump)

Member: **010953**, EIP 0x748E90, READ @ 0xFFFFFFFF, EAX=EIP=0x748E90.
Two findings:

- In the on-disk exe, **0x748E90 is not an instruction boundary** (the instruction
  stream around it is valid: `0x748E87: mov edx,[0xC17054]`, `0x748E8D: mov eax,[edx]`,
  `0x748E8F: add esp,8`, `0x748E92: push eax`). A brute-force resync over 0x500 bytes
  of starts finds no alignment that puts a boundary at 0x748E90, so the code at that
  site was **patched at runtime** in the 01:09 session (hook/trampoline) - the dump
  cannot be attributed to a stock instruction.
- The stock code at 0x748E87 reads the **same global `0xC17054`** as G1's 150626 dump,
  and the stack has `skygfx.asi+0x8BA4F` / `+0x8B9F0` directly below it. So G3 is in
  the same function family as G1, but EIP/AV address differ and the code was patched.

### Group summary

| Group | Dumps | Faulting module | Fault op | Identical? |
|---|---|---|---|---|
| G1 | 150626, 141213 | gta_sa.exe | `mov ecx,[eax]`, EAX=0, READ@0 | Same instruction + same null-global mechanism, different sites |
| G2 | 141200 | modloader.asi | load through ESI=0x07970624 | Unique |
| G3 | 010953 | gta_sa.exe (patched site) | READ@0xFFFFFFFF, EAX=EIP | Unique; G1 family by global |

---

## 3. Do any of them match the silent crashes at 15:09 and 17:53?

The silent crashes left no dump, so identity can never be proven from a dump; the
question is whether a signature is compatible. Facts available about the silent cases:

- HUD captures taken at the moment of the vanishes: `T 17:53:23.546` and
  `T 15:09:23.786`, both at the Los Santos airport arrivals-hall interior
  (`docs/reports/crash-location-history.md:14-15`).
- For the **17:53** case only, logs survive:
  - `gta_sa_d3d9.log` (368 lines, mtime 17:53): no `Device lost`, no error/warning
    about a failed reset. It contains two `Device reset` events - line 336 (startup,
    followed by the `Presenter: Actual swapchain properties` line at 348 and the frame
    limiter) and line 357 near the end. The second reset starts a
    `D3D9DeviceEx::ResetSwapChain` block (line 358) with the same 1920x1080 fullscreen
    parameters, then the log **ends mid-block** at line 368 (`Setting display mode:
    1920x1080@0`, no `Presenter` line). The process ended while a device reset was
    in progress.
  - `skygfx_dbg.log` (start 17:50:50, end 17:53:23.626): VEH handler + watchdog
    installed (`skygfx_dbg.log:3`), skygfx's D3D9 Reset hook installed
    (`skygfx_dbg.log:484`, `dev=0C87FF00 orig=75322C90`), imgui init at 17:53:08,
    then the last line is a `[VehIV] frame=5936` vehicle-render log
    (`skygfx_dbg.log:45898`). There is **no exception, VEH, `[PROBE] TERM` or
    FASTFAIL line** anywhere in the file (`grep PROBE` = 0 hits) - nothing recorded a
    crash or a termination.
- For **15:09** no log survives: `skygfx_dbg.log` was truncated by the 17:50 session
  and its `.prev` rotation is already from 16:36.

Comparison with the groups:

- No dump contains a `d3d9.dll` / DXVK / Vulkan frame at the fault, no dump is in a
  Reset path, and none of the EIPs is anywhere near the Reset hook or the D3D
  restore path. The 17:53 event profile (device reset in flight, then silence) is
  **not represented by any of the four dumps**.
- G1/G3 is the only group in the same subsystem (window/device-management globals).
  Its mechanism - dereferencing a NULL global object pointer - is exactly what a
  failed Reset can produce (the repo's known 0x7F9A3C family: "A failed Reset leaves
  the game's restore path to Release NULL RT/DS - instant 0x7F9A3C crash",
  `docs/DEBUG_PROTOCOL.md:37`; still open, `docs/MASTER-TODO.md:33`,
  `docs/MASTER-TODO.md:80`). But every captured instance of G1 produced a dump, so
  G1 alone does not explain a no-dump vanish.
- G2 (modloader) is a loading/mod-management path, unrelated to the render/device
  evidence; least likely.

### Which group could explain a mid-frame vanish with no dump?

Ranked:

1. **None of the four directly; the best-supported explanation is a reset-time hang
   or non-SEH termination.** The 17:53 evidence (`gta_sa_d3d9.log:357-368` ending
   inside a reset, no device-lost line, `skygfx_dbg.log` ending mid-frame with no
   exception) fits a hang during/after the device reset (process later killed), or a
   fail-fast/stack-overflow style death that bypasses user-mode handlers - the exact
   no-dump categories documented in `src/core/crashhandler.cpp:322-332`. A hang or a
   hard kill cannot produce a minidump.
2. **G1/G3 family (NULL global object in window/device-management code)** - the only
   group with a plausible causal link to a failed reset/device-loss path, if the
   fault were swallowed by an SEH guard or turned into a hang instead of an unhandled
   exception. Supporting: shared global 0xC17054, skygfx Reset hook installed
   (`skygfx_dbg.log:484`), and the repo's known Reset-crash family
   (`docs/DEBUG_PROTOCOL.md:37`). Not proven: no dump captures it, and D's site is
   runtime-patched.
3. **G2 (modloader)** - no link to the device/render evidence.

The nearest dump in time to the 15:09 vanish is 150626 (15:06:28, ~3 min earlier, G1);
the nearest to 17:53 is the same dump, 2h47m earlier. Neither is close enough to tie
the events together.

---

## 4. Caveats

- Stack chains are heuristic scans of module-mapped dwords from ESP, not unwound
  frames; only the top few entries should be trusted.
- `gta_sa.exe` disassembly is against the on-disk exe (mtime Jun 27). Dump G3's EIP
  falls mid-instruction there, so that session had runtime code patching; G3's
  attribution is therefore weaker than G1's.
- `gta_sa_d3d9.log` has no timestamps; the 17:53 anchor is the file mtime (the log
  ends mid-reset, so the last flush coincides with process death).
- Two dump writers exist (each crash appears as both `skygfx_crash_*` and
  `EarshotCrash_*`, e.g. 150626/150628), so "no dump" means neither writer ran.
- The 141200 and 141213 dumps are 13 s apart with different faulting modules; whether
  they are two threads of one dying process or two process instances cannot be
  settled from the dumps (module bases are mixed: most match, `vorbis.dll` differs).

## 5. Verdict

- Signature groups: **G1** (150626 + 141213: `mov ecx,[eax]`, EAX=0, NULL global object
  in gta_sa.exe window/device code), **G2** (141200: modloader.asi+0x9CE3), **G3**
  (010953: gta_sa.exe+0x348E90, runtime-patched, skygfx frames below).
- **No**: none of the four dumps can be shown to share a signature with the 15:09 /
  17:53 silent vanishes. The closest family is G1/G3, but the documented evidence for
  the 17:53 event points to a device-reset-time hang/termination that no dump
  captures (and 15:09 has no logs at all).
