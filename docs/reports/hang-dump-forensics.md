# Hang dump forensics - 4 hang minidumps (2026-12-22 .. 2026-12-23)

Lane: read-only forensics of the hang dumps in `E:\games\gtasa_skygfx_plus`,
plus this one report write. No code was changed.

## TL;DR

- **There is no repeating stuck render pass.** The four dumps split into three
  distinct stuck states:
  1. **Post-crash WER wait (2 of 4)** - the render thread crashed with an
     access violation, the skygfx filter chained to Windows Error Reporting,
     and the process froze inside `WerpLaunchAeDebug` waiting on
     `ntdll!NtWaitForSingleObject`. This is the only state that repeats.
  2. **Infinite condition-variable wait inside the Vulkan D3D9 wrapper
     (1 of 4)**, entered from `CPostEffects::DrawFinalEffects` (postfx).
  3. **Synchronous file read that never completes (1 of 4)** -
     `ntdll!NtReadFile` on the render thread, called from the GTA file-read
     wrapper at `gta_sa.exe+0x42B44A` (`KERNEL32!ReadFile`).
- In **all three** dumps that still have a `[HANG]` line in the rotated logs,
  the pass tag was `pass=""` with `sinceHb=0`: the render thread was **not**
  inside any SMAA-tagged pass (`g_renderPhase` is only ever set by the SMAA
  stages in `postfx.cpp`). The SMAA passes are ruled out as the stuck pass.
- The four dumps come from **four different `skygfx.asi` builds**
  (`skygfx.asi` GUID/age differs in every dump), so this is not one build's
  regression.

## Method

- Custom inline Python minidump parser (MDMP header, stream directory,
  ModuleList, ThreadList, MemoryList/Memory64List, Exception stream), then
  x86 `CONTEXT` decoding (`Eip@0xB8`, `Esp@0xC4`, `Ebp@0xB4`).
- The hang dumps have **no Exception stream** (`crashWriteDumpTo(prefix,
  NULL)`); they are `MiniDumpWithIndirectlyReferencedMemory |
  MiniDumpWithThreadInfo`. Thread contexts *are* present (0x2CC-byte x86
  CONTEXT per thread).
- The hung thread is the **first thread entry** in each dump: its stack is the
  main thread stack at `0x0177xxxx`, its TEB is the lowest one, and for the two
  dumps that have a paired crash dump the thread id matches the exception
  thread exactly (`31724`, `14320`).
- Exact backtraces were recovered by walking the saved EBP chain
  (`[ebp]` = next frame, `[ebp+4]` = return address) from the context.
- Return addresses were validated against the on-disk images
  (call-preceded test). System DLL frames were named with the export tables of
  the local `C:\Windows\System32` DLLs; game-exe data references (IAT slots)
  were resolved through the exe import table.
- **Symbol caveat:** for `skygfx.asi` there is **no matching PDB** for any of
  the four dumps (see build identity table). The only PDB on disk
  (`E:\games\gtasa_skygfx_plus\skygfx.pdb`) belongs to a later link of the
  same PDB family (`{2592D299-16CA-4565-8FFF-96FF757E6DB7}`, age 28, while the
  newest dump's module is age 2). Skygfx frames are therefore reported by RVA
  only; no skygfx name in this report is claimed as exact.

## Dump inventory

Common modules in all four dumps (32-bit game, no ASLR on the exe):

| module | base | identity |
|---|---|---|
| gta_sa.exe | `00400000` | ts `427101CA`, size `01177000` (matches `E:\games\gtasa_skygfx_plus\gta_sa.exe` exactly) |
| ntdll.dll | `77550000` | ts `701FA718` |
| KERNELBASE.dll | `753F0000` | ts `BF208242` |
| kernel32.dll | `75DF0000` | |
| win32u.dll | `75FB0000` | |

Per-dump `skygfx.asi` build identity (from the module CV record) and other ASIs:

| dump | threads / mem ranges | skygfx.asi base | size | timestamp | PDB GUID / age | d3d9.dll | vulkan.dll | earshot | modloader |
|---|---|---|---|---|---|---|---|---|---|
| `skygfx_hang_2026-12-23_014520.dmp` | 40 / 298 | `5EB80000` | `3DB000` | `6B2B2000` | `2592D299-16CA-4565-8FFF-96FF757E6DB7` / 2 | `61DE0000` | `60580000` | `5FC60000` | `5F3B0000` |
| `skygfx_hang_2026-12-22_113818.dmp` | 36 / 290 | `5CFC0000` | `3CB000` | `6B2A4F42` | `3189A77B-...` / 28 | `63140000` | `60B10000` | `603F0000` | `5FD00000` |
| `skygfx_hang_2026-12-22_051943.dmp` | 41 / 365 | `5F400000` | `3C7000` | `6B2A0660` | `3189A77B-...` / 2 | `61550000` | `60A80000` | `60280000` | `5FB90000` |
| `skygfx_hang_2026-12-22_022619.dmp` | 43 / 303 | `5CE80000` | `3C2000` | `6B29C560` | `1AF8B2A1-...` / 23 | `61270000` | `60AF0000` | `602B0000` | `5FBC0000` |

All four: no Exception stream, exception info `None`, all thread contexts
present. Every sampled thread EIP (main thread included) sits in an ntdll or
win32u syscall stub - i.e. in a wait state (`ZwWaitForSingleObject`,
`ZwWaitForAlertByThreadId`, `ZwWaitForMultipleObjects`,
`NtUserMsgWaitForMultipleObjectsEx`, ...). No thread was spinning in user code
at dump time.

## Per-dump analysis

### D1 - `skygfx_hang_2026-12-23_014520.dmp` (newest)

Main thread **tid 15196**, TEB `00213000`, `Eip=775C322C`, `Esp=0177EE34`,
`Ebp=0177EE94`.

- `Eip = ntdll+0x7322C` = `ZwReadFile+0xC` (syscall stub `mov eax,0x1A0006; call
  edx; ret 0x24` - 9 arguments, i.e. `NtReadFile`).
- From the raw stack at `ESP`: stack slots consistent with the pending
  `NtReadFile(FileHandle 0xBC4, Event 0, ApcRoutine 0, ApcContext 0,
  IoStatusBlock 0177EE74, Buffer 193F4B18, Length 0x1000, ...)`.
- EBP chain (all call-preceded):

| # | frame | return address | what |
|---|---|---|---|
| 0 | `ebp=0177EE94` | `0082B4C5` gta_sa+`42B4C5` | inside `0x42B44A` - the file-read wrapper: file table `0xC9C300`, `call [0x858098]` |
| 1 | `0177EEC8` | `0082B66E` gta_sa+`82B66E` | caller in the file/streaming code |
| 2 | `0177EF04` | `0082AF87` gta_sa+`82AF87` | |
| 3 | `0177EF38` | `0082354B` gta_sa+`82354B` | |
| 4 | `0177EF78` | `007ECA0E` gta_sa+`7ECA0E` | chain breaks here (frame pointer omitted above) |

- Verified in `gta_sa.exe`: IAT slot `0x858098` = `KERNEL32!ReadFile`
  (`0x458098` in the file), and the enclosing function at `0x42B44A` reads the
  file-handle table at `0xC9C300`, calls `ReadFile`, translates newlines.
- `[HANG]` line (from the rotated log): `no heartbeat for 15688 ms
  (count=393) pass="" passId=1 hbPassId=1 sinceHb=0 cutscene=0 menu=0`
  -> no tagged pass, and no pass transition since the last heartbeat.
- Last log lines before the freeze (01:45:04): the postfx PERF block up to
  `PERF [GodRays]`, then `texdb: ped texture 'SBFYPRO'/'SBMOTR2'/'sbmycr'/
  'SBMYTR3' ... has no TexInfo entry` - i.e. the frame was streaming ped
  textures when it stopped.
- **Verdict:** render thread blocked in a synchronous file read
  (`NtReadFile`), not a render-pass deadlock. No user-mode loop or lock wait is
  visible on this thread; the blocker is below the syscall (disk/volume or a
  file-system filter).
- **Pass:** `""` (untagged; outside SMAA).

### D2 - `skygfx_hang_2026-12-22_113818.dmp`

Main thread **tid 14320**, `Eip=775C320C`, `Esp=0177E510`, `Ebp=0177E558`.

- `Eip = ntdll+0x7320C` = `ZwWaitForSingleObject+0xC` (stub SSN 4, 3 args).
- EBP chain:

| # | frame | return address | what |
|---|---|---|---|
| 0 | `ebp=0177E558` | `7760AC9D` ntdll+`0xBAC9D` | `RtlWerpReportException+0x7D`* |
| 1 | `0177E5E8` | `7760A57F` ntdll+`0xBA57F` | WER report helper* |
| 2 | `0177F0DC` | `7760AC3C` ntdll+`0xBAC3C` | `RtlWerpReportException+0x1C`* |
| 3 | `0177F0F4` | `75E57F00` kernel32+`67F00` | `WerpLaunchAeDebug+0x2890`* |
| 4 | `0177F1A8` | `75E57C3C` kernel32+`67C3C` | `WerpLaunchAeDebug+0x25CC`* |
| 5 | `0177F1C4` | `75E2D2D9` kernel32+`2D2D9` | `BasepReportFault+0x19`* |
| 6 | `0177F1CC` | `755D17D0` KERNELBASE+`1E17D0` | `UnhandledExceptionFilter+0x290`* |
| 7 | `0177F26C` | `0082D885` gta_sa+`82D885` | game top-level exception path |
| 8 | `0177F288` | `00824719` gta_sa+`824719` | |
| 9 | `0177FF70` | `75E0FCC9` kernel32+`1FCC9` | `BaseThreadInitThunk+0x19` |
| 10 | `0177FF80` | `775B82AE` ntdll+`682AE` | `RtlUserThreadStart` region* |

  (*) names from nearest exported symbol - exact function not guaranteed for
  non-exported internals; the WER chain is unambiguous as a whole.

- `[HANG]`: `no heartbeat for 15344 ms (count=22101) pass="" passId=3
  hbPassId=3 sinceHb=0 cutscene=0 menu=0`.
- Paired crash dump `skygfx_crash_2026-12-22_113807.dmp`: exception thread
  `14320` (same thread), `0xC0000005`, address `0x00810CB2`, read of
  `0x2156EFCC`.
- **Verdict:** the render thread had already crashed and the process was stuck
  in the WER "launch debugger" path. The hang is a symptom; the AV at
  `0x00810CB2` is the bug.
- **Pass:** `""` (untagged; outside SMAA, inside the exception path).

### D3 - `skygfx_hang_2026-12-22_051943.dmp`

Main thread **tid 31724**, `Eip=775C320C` (`ZwWaitForSingleObject+0xC`),
`Esp=0177D748`, `Ebp=0177D790`. EBP chain is the **same WER chain** as D2
(`RtlWerpReportException` -> `WerpLaunchAeDebug` -> `BasepReportFault` ->
`UnhandledExceptionFilter` -> gta_sa `82D885` -> gta_sa `824719` ->
`BaseThreadInitThunk`).

- `[HANG]`: `no heartbeat for 15281 ms (count=20196) pass="" passId=3
  hbPassId=3 sinceHb=0 cutscene=0 menu=0`.
- Paired crash dump `skygfx_crash_2026-12-22_051929.dmp`: exception thread
  `31724` (same thread), `0xC0000005`, address `0x00748E90`, read of
  `0xFFFFFFFF`.
- The AV address `0x748E90` sits in `WinMain`'s window-destroy block that
  `src/core/main_guards.cpp` documents at `0x748E87`
  (`mov edx,[0xC17054]; mov eax,[edx]; add esp,8; push eax; call DestroyWindow`).
- **Verdict:** post-crash WER wait, same class as D2, different AV.
- **Pass:** `""` (untagged).

### D4 - `skygfx_hang_2026-12-22_022619.dmp` (oldest)

Main thread **tid 15628**, `Eip=775C4F0C`, `Esp=0177F424`, `Ebp=0177F47C`.

- `Eip = ntdll+0x74F0C` = `ZwWaitForAlertByThreadId+0xC`.
- EBP chain:

| # | frame | return address | what |
|---|---|---|---|
| 0 | `ebp=0177F47C` | `755255A3` KERNELBASE+`1355A3` | `SleepConditionVariableSRW+0x23`* - args `CondVar=0779C8B4`, `SRWLock=0779C8B0`, `Timeout=0` (**INFINITE**), `Flags=0` |
| 1 | `0177F4A0` | `60B2F19B` vulkan+`3F19B` | |
| 2 | `0177F4E0` | `60B311D7` vulkan+`411D7` | |
| 3 | `0177F648` | `60B34C8B` vulkan+`44C8B` | |
| 4 | `0177F6B0` | `60B2A35A` vulkan+`3A35A` | |
| 5 | `0177F6F0` | `007F9B12` gta_sa+`7F9B12` | |
| 6 | `0177F790` | `5FBDEC69` modloader+`1EC69` | |
| 7 | `0177F7DC` | `5FBDD382` modloader+`1D382` | |
| 8 | `0177F7F8` | `5FBDF446` modloader+`1F446` | |
| 9 | `0177F968` | `5FBDF33C` modloader+`1F33C` | |
| 10 | `0177F974` | `0053ECC2` gta_sa+`13ECC2` | `CPostEffects::DrawFinalEffects+0xD9` (function hooked at `0x53EBE9`, `src/core/main.cpp:631`) |

- No `[HANG]` line survives for this dump, and there is no paired crash dump
  (no `[CRASH]` line for 02:26 either).
- **Verdict:** the render thread waits forever on a condition variable inside
  the Vulkan-based D3D9 wrapper, called from the final-effects (postfx) step.
  All other threads are idle in waits, so it is a lost wake-up / deadlock in
  the wrapper or a wait for a GPU event that never signals - not a CPU spin.
- **Pass:** inferred `postfx` (`CPostEffects::DrawFinalEffects`); no SMAA tag
  was observable (no `[HANG]` line in this session's log).

## Ranked conclusion

| rank | stuck state | dumps | blocking call | evidence |
|---|---|---|---|---|
| 1 | **Post-crash WER wait** | D2, D3 (2/4) | `ntdll!NtWaitForSingleObject` inside `WerpLaunchAeDebug` after `UnhandledExceptionFilter` | EBP chains in both dumps; paired crash dumps `skygfx_crash_2026-12-22_113807.dmp` (AV `0x00810CB2`, read `0x2156EFCC`) and `skygfx_crash_2026-12-22_051929.dmp` (AV `0x00748E90`, read `0xFFFFFFFF`) |
| 2 | **Condition-variable wait in vulkan.dll from `DrawFinalEffects`** | D4 (1/4) | `ntdll!NtWaitForAlertByThreadId` via `KERNELBASE!SleepConditionVariableSRW(CV 0x0779C8B4, SRW 0x0779C8B0, INFINITE)` | D4 EBP chain, `Eip=775C4F0C` |
| 3 | **Synchronous file read** | D1 (1/4) | `ntdll!NtReadFile` (handle `0xBC4`, 0x1000 bytes) via `KERNEL32!ReadFile` from `gta_sa+0x42B44A` | D1 context `Eip=775C322C`, EBP chain, IAT `0x858098` |

Recurring characteristic across all dumps with a `[HANG]` line (3/3):
`pass=""`, `sinceHb=0` - **no SMAA-tagged pass was active**; the stuck pass is
not `smaa_*`.

The source line that turns each of these into a dump is
`src/core/crashhandler.cpp:623` (`hangWatchdogThread` -> `hangWriteDumpSafe`
at `:669`, `[HANG]` line format at `:587`); it cannot distinguish a render
deadlock from a post-crash WER wait or a disk stall, which is exactly what the
four dumps show.

## Next fix

1. **Crashes first (D2/D3, the only repeat).** Both hangs are WER waiting on a
   dead debugger after an AV. The paired crash dumps carry full exception
   contexts: fix (a) the `READ@0xFFFFFFFF` at `0x748E90` in `WinMain`'s window
   destroy block (the guard in `src/core/main_guards.cpp:203+` covers
   `0x748E87`, but the runtime code at the crash showed the *original*
   instructions, i.e. the guard was not active on that path), and (b) the
   `READ@0x2156EFCC` at `0x00810CB2`. Also make the crash path terminate the
   process (or set WER to not launch AeDebug) so a crash can never masquerade
   as a 15 s render hang.
2. **Vulkan CV wait (D4).** Needs a full-memory dump and symbols for
   `vulkan.dll`; the wait is INFINITE on `CV 0x0779C8B4`, with every worker
   thread idle - look for a lost wake-up in the wrapper's fence/present path.
3. **File read (D1).** Log the file name at the read wrapper
   (`gta_sa+0x42B44A`, handle `0xBC4`) and check the health of the `E:` volume;
   a 4 KiB synchronous read must not take 15 s.
4. **Symbols.** Keep the `.pdb` that matches each deployed `skygfx.asi`
   (archive by GUID/age) - every dump here predates the current PDB, so
   skygfx frames could not be symbolized.
