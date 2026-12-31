# Hang family D4 (CV wait) / D1 (NtReadFile) triage

Row 8 of `docs/plans/next-lanes.md`; reads `launch-failure-master.md` §2.2 and
`hang-dump-forensics.md`. Re-parsed the four `skygfx_hang_*.dmp` from the raw
MINIDUMP streams (ThreadList, ModuleList, MemoryList, saved x86 `CONTEXT`, EBP
chains, stdcall args on the stack) and checked every system frame against the
local `C:\Windows\SysWOW64` DLL whose timestamp equals the dump module
timestamp. No code was changed; this report is the only write.

Evidence tags: `[V]` verified this pass from a dump, log, exe, PE or live
system query; `[INF]` inference; `[U]` unverified / needs the probe.

## TL;DR

- Inventory (`E:\games\gtasa_skygfx_plus`, 2026-12-23 19:00 UTC): **4 hang
  dumps** (`skygfx_hang_*`: 3 on 2026-12-22, 1 on 2026-12-23) and **72 crash
  dumps** (`skygfx_crash_*`, 2026-11-09 .. 2026-12-22). No `skygfx_hang_*.txt`
  reports survive.
- **D4 = 1/4** (2026-12-22 02:26:19): main thread tid 15628 in
  `KERNELBASE!SleepConditionVariableSRW+0x23`, `CV=0x0779C8B4`,
  `SRW=0x0779C8B0`, timeout `0` (INFINITE), flags `0`. Callers are
  `vulkan.dll` (DXVK v3.0.2, `gta_sa_d3d9.log:2`). The D3D9 call at the head
  of the chain is **`IDirect3DDevice9::BeginStateBlock`** (`call [edx+0x44]` on
  `[0xC97C28]`), reached from the game function that carries skygfx's
  `DrawFinalEffects` hook (`0x53EBE9`, `main.cpp:713`) after that hook
  returned, through four `modloader.asi` frames. No `skygfx.asi` frame is on
  the stuck chain.
- **D1 = 1/4** (2026-12-23 01:45:20): main thread tid 15196 in
  `ntdll!NtReadFile+0xC`, `FileHandle 0xBC4`, `Length 0x1000`,
  `Buffer 0x193F4B18`, via `KERNEL32!ReadFile` (IAT `0x858098`) from the game
  file wrapper (`gta_sa+0x42B44A`, return `0x42B4C5`). It **recovered**: last
  log line 01:45:04.725, `[HANG]` at 01:45:20.277, log resumes 01:45:25.714,
  `DLL_DETACH complete` 01:45:35.280 (`skygfx_dbg_2026-12-23_020418.log`, lines
  18423-18439 and tail). D1 is a transient ~20 s read stall, not a deadlock.
- **E: is unhealthy and dirty `[V]`**: `Get-Volume E` -> `HealthStatus Warning`,
  `OperationalStatus Full Repair Needed`; `fsutil dirty query E:` -> `Volume -
  E: is Dirty`; System log NTFS 98 -> "Volume E: needs to be taken offline to
  perform a Full Chkdsk. Please run CHKDSK /F"; NTFS 140 -> "failed to flush
  data to the transaction log ... A device which does not exist was
  specified" and `disk 153` / `disk 158` at 2026-12-22 13:11 and 2026-12-23
  08:29 and 18:41. E: is **USB** (Disk 4, "JMicron Tech", serial
  `K94PT9325BHV`, MBR, NTFS, label "dev drive"), **1,309,384,704 B free of
  119,473,664,000 B**. Pagefile is on C: (`C:\pagefile.sys`, 49,074 MB), not E:.
- **Skygfx holds no CV/SRW**: its only lock is `s_diagThrottleLock`, a
  `CRITICAL_SECTION` (`diagnostics.cpp:32`), held only around log
  `WriteFile`/`FlushFileBuffers` (`diagnostics.cpp:74-96`). The D4 CV is a DXVK
  object; the holder is a DXVK thread or the NVIDIA driver, not skygfx code.

## 1. Dump inventory

Hang dumps (timestamps are the dump filename / local clock, same as the `[HANG]` line):

| id | file | size (B) | threads / mem ranges | skygfx.asi build (base, size, ts, RSDS age) | stuck state | `[HANG]` line |
|---|---|---|---|---|---|---|
| D1 | `skygfx_hang_2026-12-23_014520.dmp` | 436,527 | 40 / 298 | `0x5EB80000`, `0x3DB000`, `0x6B2B2000`, age 2 | `NtReadFile` (handle `0xBC4`, `0x1000` B) | present: `skygfx_dbg_2026-12-23_020418.log:18435` |
| D4 | `skygfx_hang_2026-12-22_022619.dmp` | 440,753 | 43 / 303 | `0x5CE80000`, `0x3C2000`, `0x6B29C560`, age 23 | `SleepConditionVariableSRW` (INFINITE) | none survives (earliest rotated log is `skygfx_dbg_2026-12-22_112645.log`) |
| D3 | `skygfx_hang_2026-12-22_051943.dmp` | 516,149 | 41 / 365 | `0x5F400000`, `0x3C7000`, `0x6B2A0660`, age 2 | WER wait (`ZwWaitForSingleObject`) | paired crash `skygfx_crash_2026-12-22_051929.dmp` |
| D2 | `skygfx_hang_2026-12-22_113818.dmp` | 410,049 | 36 / 290 | `0x5CFC0000`, `0x3CB000`, `0x6B2A4F42`, age 28 | WER wait (`ZwWaitForSingleObject`) | paired crash `skygfx_crash_2026-12-22_113807.dmp` |

Counts by family:

| family | count | dates |
|---|---|---|
| `skygfx_hang_*` | 4 | 2026-12-22 x3, 2026-12-23 x1 |
| `skygfx_crash_*` | 72 | 2026-11-09 .. 2026-12-22: 11-09 2, 11-15 3, 11-16 6, 11-17 3, 11-25 4, 11-26 1, 11-27 1, 11-28 16, 12-04 5, 12-05 8, 12-06 1, 12-10 1, 12-18 2, 12-19 3, 12-20 9, 12-21 4, 12-22 3 |

Paired crash dumps re-parsed (Exception stream) `[V]`: `2026-12-22_051929` tid
31724 AV `0xC0000005` at `0x748E90` reading `0xFFFFFFFF`; `2026-12-22_113807`
tid 14320 AV at `0x810CB2` reading `0x2156EFCC`. Another unpaired crash dump
sits in the same window: `2026-12-22_002949` tid 14500 AV at `0x746929`
(G1-b class, no hang dump).

Symbols `[V]`: no PDB matches any dump. The on-disk `skygfx.asi` + `skygfx.pdb`
(ts `0x6B2C148D`, RSDS `2592D299-16CA-4565-8FFF-96FF757E6DB7` age 94, written
2026-12-23 17:34) postdates every dump (ages 2 / 23 / 28 / 2). Skygfx frames
below are RVAs only.

Common modules (all four dumps): `gta_sa.exe` base `0x00400000`, size
`0x1177000`, ts `0x427101CA`; `ntdll.dll` base `0x77550000`, ts `0x701FA718`;
`KERNELBASE.dll` base `0x753F0000`, ts `0xBF208242`; `kernel32.dll` base
`0x75DF0000`; `vulkan.dll` size `0x77D000`, ts `0x6A5AAE4B`; `d3d9.dll` size
`0x1A000`, ts `0x6A8CEC67`; `nvoglv32.dll` ts `0x667A39A2`;
`vulkan-1.dll` ts `0x65A5943E`.

## 2. Wait-site evidence

### D4 - condition-variable wait

Main thread tid 15628, TEB `0x0027A000`, `Eip=775C4F0C`, `Esp=0x0177F424`,
`Ebp=0x0177F47C`. EBP chain (each frame from `[ebp]`/`[ebp+4]` in captured stack memory):

| # | ebp | return | frame |
|---|---|---|---|
| 0 | `0177F47C` | `755255A3` = KERNELBASE+`0x1355A3` | `SleepConditionVariableSRW+0x23` |
| 1 | `0177F4A0` | `60B2F19B` = vulkan+`0x3F19B` | DXVK |
| 2 | `0177F4E0` | `60B311D7` = vulkan+`0x411D7` | DXVK |
| 3 | `0177F648` | `60B34C8B` = vulkan+`0x44C8B` | DXVK |
| 4 | `0177F6B0` | `60B2A35A` = vulkan+`0x3A35A` | DXVK |
| 5 | `0177F6F0` | `007F9B12` = gta_sa+`0x3F9B12` | return after device call (below) |
| 6 | `0177F790` | `5FBDEC69` = modloader+`0x1EC69` | modloader |
| 7 | `0177F7DC` | `5FBDD382` = modloader+`0x1D382` | modloader |
| 8 | `0177F7F8` | `5FBDF446` = modloader+`0x1F446` | modloader |
| 9 | `0177F968` | `5FBDF33C` = modloader+`0x1F33C` | modloader |
| 10 | `0177F974` | `0053ECC2` = gta_sa+`0x13ECC2` | return after `call 0x53E920` in wrapper `0x53ECB8` |

Stdcall args at `[ebp+8..]` `[V]`: `CondVar=0x0779C8B4`,
`SRWLock=0x0779C8B0`, `Timeout=0x00000000` (INFINITE), `Flags=0`. EIP check
against the local `ntdll.dll` with the same timestamp (ts `0x701FA718`):
`0x74F0C` = `NtWaitForAlertByThreadId+0xC`, the futex wait that
`SleepConditionVariableSRW` enters. `0x1355A3` against local `KERNELBASE.dll`
(ts `0xBF208242`) = `SleepConditionVariableSRW+0x23`.

Thread population `[V]`: 43 threads, 40 in ntdll syscall stubs, 3 in win32u.
`SleepConditionVariableSRW` appears on 8 distinct CV/lock pairs; the main
thread's `0x0779C8B4/0x0779C8B0` is unique to tid 15628. Other DXVK-originated
CV waiters: 4 threads at `vulkan+0x1F5988` via `+0x1F5BA4`, one at
`vulkan+0x2070C3`, one at `+0x1575DC`, one at `+0x23F5FD`, one at `+0x1FE583`,
plus tid 30880 (EIP `win32u+0x363C`) with stack frames `nvoglv32+0xB9870B` ->
`nvoglv32+0xB98B04` -> `nvoglv32+0xB065AE` -> `vulkan+0x205DB5` ->
`vulkan+0x28F99D` (a DXVK thread inside the NVIDIA Vulkan driver). No thread
is spinning in user code. The only `skygfx.asi` frames anywhere in the dump
are on tid 26980 (`skygfx.asi+0x1379A, +0x13B46, +0x190ECC, +0x15FB60,
+0x13ADC`; EIP `ntdll+0x7411C`), an idle non-render thread.

The game frame at `0x7F9B12` is the return from `call [edx+0x44]` at
`0x7F9B0F` (`[V]`, disassembled from `E:\games\gtasa_skygfx_plus\gta_sa.exe`,
ts `0x427101CA`):

```
007F9B07  a1287cc900  mov eax, dword ptr [0xc97c28]   ; RwD3D9Device (src/rw/gta.cpp:8)
007F9B0C  50          push eax
007F9B0D  8b10        mov edx, dword ptr [eax]
007F9B0F  ff5244      call dword ptr [edx+0x44]       ; IDirect3DDevice9 vtable +0x44 = BeginStateBlock
007F9B12  8bd8        mov ebx, eax
007F9B14  81fb68087688 cmp ebx, 0x88760868             ; D3DERR_DEVICELOST
```

The same routine checks `TestCooperativeLevel` (`[ecx+0xc]`, `0x7F9A95`,
`0x7F9B28`, `0x7F9BC2`), `SetDialogBoxMode` (`[edx+0x40]`, `0x7F9B4B`) and
`EndStateBlock`-family calls; it is the game/RW D3D9 device-lost/state-block
path. Whatever the exact source function, the blocking call DXVK never returns
from is **`BeginStateBlock`**.

Call context `[V]`: `main.cpp:713` installs
`InjectHook(0x53EBE9, CPostEffects::DrawFinalEffects)`. The 5 bytes at
`0x53EBE9` in the on-disk exe are `e8 52 5a 1f 00` (`call 0x734640`); the
function body `0x53E920..0x53EC0C` continues after the hook with
`call 0x7EE180` (`0x53EBF5`) and `call 0x619440` (`0x53EC01`). The dump's
outer return `0x53ECC2` is inside the wrapper `0x53ECB8` (`call 0x53E920`),
and the four modloader frames sit between the game function and the
`BeginStateBlock` site. No `skygfx.asi` frame appears between them, so the
stall is after the skygfx hook code returned, in the game's own continuation.

### D1 - synchronous read

Main thread tid 15196, TEB `0x00213000`, `Eip=775C322C` (`ntdll+0x7322C`,
ts-matched export check: `NtReadFile+0xC`), `Esp=0x0177EE34`,
`Ebp=0x0177EE94`.

Raw stack at ESP (`[V]`, dwords):

```
esp+0x04 = 0x00000BC4   FileHandle
esp+0x08 = 0x00000000   Event
esp+0x14 = 0x0177EE74   IoStatusBlock
esp+0x18 = 0x193F4B18   Buffer
esp+0x1C = 0x00001000   Length
esp+0x2C = 0x00C9C300   game file-handle table
```

EBP chain: `0x42B4C5` (inside the file-read wrapper whose enclosing code is at
`gta_sa+0x42B44A`; IAT slot `0x858098` = `KERNEL32!ReadFile` `[V]`), then
`0x42B66E`, `0x42AF87`, `0x42354B`, `0x3ECA0E`; the chain breaks there. The
`[HANG]` line (`skygfx_dbg_2026-12-23_020418.log:18435`) reads:

```
[2026-12-23 01:45:20.277] [HANG] no heartbeat for 15688 ms (count=393)
  pass="" passId=1 hbPassId=1 sinceHb=0 cutscene=0 menu=0
```

Log around the stall (`[V]`): last line before it is `01:45:04.725 texdb: ped
texture 'SBMYTR3' ... no TexInfo entry` (lines 18423-18434 hold the preceding
frame 30735..30825, including `texdb: ped texture` lookups for `SBFYPRO`,
`SBMOTR2`, `sbmycr`, `SBMYTR3`); the next line is `01:45:25.714 MemPress()`
(line 18438), i.e. the read completed and the frame continued. The process
detached at `01:45:35.280`. Wall-clock stall ~21 s; watchdog dumped at 15.7 s.

## 3. D4 path: where DrawFinalEffects -> Vulkan wrapper waits; what could hold the CV

Stack shape `[V]`:

```
ntdll!NtWaitForAlertByThreadId+0xC
  <- KERNELBASE!SleepConditionVariableSRW+0x23 (CV 0x0779C8B4, SRW 0x0779C8B0, INFINITE)
    <- vulkan.dll+0x3F19B <- +0x411D7 <- +0x44C8B <- +0x3A35A      (DXVK; no symbols on disk)
      <- gta_sa+0x3F9B12  (return of IDirect3DDevice9::BeginStateBlock at 0x7F9B0F)
        <- modloader.asi+0x1EC69 <- +0x1D382 <- +0x1F446 <- +0x1F33C
          <- gta_sa+0x13ECC2  (wrapper 0x53ECB8 -> function 0x53E920; skygfx hook at 0x53EBE9)
```

Who is "the Vulkan wrapper" `[V]`: `E:\games\gtasa_skygfx_plus\d3d9.dll` is a
87,040-byte D3D9 proxy (PDB string
`gta_bridge_launcher\cpp\d3d9_proxy\bin\d3d9.pdb`; exports the D3D9 entry
points; imports `LoadLibraryW`/`GetProcAddress`/`CreateFileW`). It loads
`vulkan.dll` (7,843,854 B, size `0x77D000`), which is **DXVK v3.0.2 x86**
(RTTI strings `dxvk::D3D9DeviceEx`, `DxvkContext`, `DxvkCsThread`; log header
`gta_sa_d3d9.log:1-4`). `gta_sa_d3d9.log:26` reports
`NVIDIA GeForce GTX 1070 (NVIDIA 556.12.0)`. `dxvk.conf` sets
`d3d9.extraFrontbuffer = True`, `d3d9.floatEmulation = Strict`,
`d3d9.presentInterval = -1`, `d3d9.maxFrameLatency = 1`, `d3d9.supportDFFormats
= True`, `d3d9.supportD32 = True`, `d3d9.useD32forD24 = False`,
`d3d9.deviceLossOnFocusLoss = False`.

What the wait means `[INF]`: DXVK keeps its own worker/compute (CS) threads and
condition variables (`std::condition_variable` -> `SleepConditionVariableSRW`).
The render thread has submitted a device call and waits for a DXVK thread to
signal; every other DXVK thread is idle in its own CV wait and at least one
DXVK thread (tid 30880) sits in `nvoglv32.dll` -> `win32u`. No thread waits on
the same CV as the render thread. That is a lost wake-up inside DXVK or a
driver/present side effect, not a user-mode spin.

What could hold the CV **in skygfx** - checked and ruled out as the holder:

| candidate | finding |
|---|---|
| postfx CV | skygfx creates no SRW/CV/event. `postfx.cpp` has no such sync. The hook `CPostEffects::DrawFinalEffects` (`postfx.cpp:6899`) is not even on the wait chain (only the outer game return `0x13ECC2` is). `[V]` |
| log writer lock | only `s_diagThrottleLock` (`diagnostics.cpp:32`, `CRITICAL_SECTION`), held around `WriteFile` + 1 s `FlushFileBuffers` cadence (`diagnostics.cpp:54,74-96`). No DXVK code calls into skygfx, so this lock cannot gate a DXVK CV. `[V]` |
| stateblock | skygfx's only D3D9 state-block call is `dev->CreateStateBlock(D3DSBT_ALL, &txn.block)` + `Capture()` (`state_txn.cpp:99-100`), `Apply()` (`state_txn.cpp:202`), released in `StateContract_ReleaseDeviceBlocks` (`state_txn.cpp:119-137`). Its only caller-capable entry `stateTxnBeginBlock` (`state_txn.cpp:93`) has **no call site** in the tree today. `PipelineState` block cache (`pipeline_state.cpp:170-306`, receipt `[StateBlock] hit/miss/skip` at `pipeline_state.cpp:191-194`) is a shadow cache, not a D3D9 block. So our code adds no `BeginStateBlock`/state-block traffic in the current build - and none of our code sits between `BeginStateBlock` and the CV. `[V]` for "no caller"; linkage to DXVK's hang `[INF]` |
| Reset | `PostFX_DeviceResetHook` (`postfx.cpp:6065`) runs `OnDeviceReset` (`postfx.cpp:7374`), then `StateContract_ReleaseDeviceBlocks` (`postfx.cpp:6138`), `PipelineState_DropStateBlockCache` (`postfx.cpp:6145`), then original `Reset`. It emits `[RESET] enter gen=`, `[ResetChurn] gen=... interval_ms=... same_params=`, `[RESET] stillbound ...`, `[RESET] before Reset hr=pending`, `Reset returned hr=0x...` (`postfx.cpp:6068-6170`). D4's session log did not survive, so whether a Reset preceded the hang cannot be read for D4; a fresh hang with `[RESET]` lines present would show it. The dump chain has no Reset frame. `[V]` |

Residual skygfx-side hypothesis `[INF]`: our postfx work at `0x53EBE9` runs
just before the game continues into the `BeginStateBlock` path, and DXVK's
state-block implementation is the same subsystem that a heavy per-frame
postfx chain (many RT/state changes, SMAA/FX creates) stresses. Nothing in the
dump connects the two; only 1 of 4 hang dumps shows this state and the four
dumps come from four different builds (and D4's build is the oldest, 23).

## 4. D1 path: what handle `0xBC4` could be; E: volume health

Known `[V]`:

- The blocked call is a **4 KiB synchronous read** (`FileHandle 0xBC4`,
  `Length 0x1000`) issued by the game's own file wrapper on the render thread
  (`gta_sa+0x42B44A`), through `KERNEL32!ReadFile` IAT `0x858098`. The handle
  came from the game file-handle table at `0xC9C300` (value present twice on
  the blocked stack at `esp+0x2C` and `esp+0x7C`).
- Handle-to-name mapping is **not** in the dump: hangs use
  `MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo`
  (`crashhandler.cpp:270`), so heap objects (file objects, names) are not
  captured; the table at `0xC9C300` is not in any captured memory range.
  `[V]` (attempted read -> not captured). Name needs the probe in §5.
- It is **not skygfx's log handle**: skygfx opens `skygfx_dbg.log` with
  `FILE_APPEND_DATA` only (`diagnostics.cpp:77`), writes with `WriteFile`, and
  only ever reads it in `hangWriteDumpSafe` (`crashhandler.cpp:815`,
  `ReadFile(hl, ...)` of the tail) on the hang-watchdog thread - not on the
  render thread through the game wrapper.
- Best candidates `[INF]` (in order): a GTA archive/streaming read on E:
  (the last frame before the stall is `texdb: ped texture ... from TXD ...`
  lookups - ped TXD/IMG streaming is active at that moment), or a loose mod
  file the game opened. `0xBC4` = 3012 is just the next value the game's
  handle allocation happened to assign; it does not encode a file type.

E: volume state `[V]` (live query 2026-12-23 19:00 UTC, after D1):

| check | result |
|---|---|
| `Get-Volume -DriveLetter E` | FileSystemLabel `dev drive`, NTFS, **HealthStatus `Warning`**, **OperationalStatus `Full Repair Needed`**; SizeRemaining `1,309,384,704` B, Size `119,473,664,000` B |
| `fsutil dirty query E:` | `Volume - E: is Dirty` |
| `Get-Partition -DriveLetter E \| Get-Disk` | Disk 4, `JMicron Tech`, serial `K94PT9325BHV`, **BusType USB**, MBR, HealthStatus Healthy, Online |
| System event log | NTFS 98 "Volume E: (\Device\HarddiskVolume7) needs to be taken offline to perform a Full Chkdsk. Please run \"CHKDSK /F\"" (2026-12-23 18:41:40, also 08:29:36); NTFS 140 "failed to flush data to the transaction log ... Failure status: A device which does not exist was specified ... Bus type: USB ... serial K94PT9325BHV" (2026-12-23 08:29:28, 2026-12-22 13:11:20-21, several); `disk 153` (many, 2026-12-22 13:11:16, 2026-12-23 08:29:24); `disk 158` "Disk 4 has the same disk identifiers as one or more disks connected" (both days) |
| page file | `C:\pagefile.sys`, 49,074 MB allocated - **not on E:** |
| disk errors around 2026-12-23 01:45 | none logged in the 2026-12-22 00:00 .. 2026-12-23 04:00 window (73 disk/NTFS warnings total in that window, clustered at 2026-12-22 13:11) |

Contributing load `[V]`/`[INF]`: the game exe, its data, the skygfx log and
all dumps live on E:. skygfx's rotated logs from the same two days are
`skygfx_dbg_2026-12-22_112645.log` 161,988,790 B; `2026-12-23_004315.log`
337,787,102 B; `2026-12-23_005040.log` 141,430,466 B;
`2026-12-23_014037.log` 12,519,220 B; `2026-12-23_020418.log` 4,212,597 B (the
D1 window). `diag_logWrite` pushes every line with `WriteFile` and
`FlushFileBuffers` at most 1 s apart (`diagnostics.cpp:54-96`) on the same
dirty USB volume. That is not the cause of the 15 s read, but a dirty USB
bridge + full volume + heavy synchronous log flushes is the expected shape of
a multi-second I/O stall (`[INF]`).

Verdict D1 `[INF]`: the blocker is below `NtReadFile` - volume health / USB
bridge / filesystem filter on E: - consistent with `hang-dump-forensics.md`
D1 ("not a render-pass deadlock"). Volume health check is the first user-side
action; the name probe distinguishes a game-data read from a mod/loose file.

## 5. Probes

Exact probes, in priority order. Each names where to log and what would prove
the item. None of these are implemented in this lane.

**P1 - D1: file name + duration at the game read wrapper (`gta_sa+0x42B44A`)**
- Hook the two ends of the game read path without touching the game's logic:
  record `name -> handle` in a small ring at `CFileMgr::OpenFile` /
  `CFileMgr::CloseFile` (`0x538900` / `0x5389D0`, already wrapped in
  `postfx.cpp` as `CFileMgr::OpenFile/CloseFile`), or hook the game wrapper
  entry at `gta_sa+0x42B44A` and read the call arguments from the stack
  (`FileHandle` is the value from the table at `0xC9C300`, `Length` at the
  same offset as the `NtReadFile` arg block).
- Emit `[ReadFile] begin name='...' h=0x... len=...` before and
  `[ReadFile] end h=0x... ms=...` after every read, or only when the previous
  read was >50 ms / pending: a `begin` with no `end` in the `[HANG]` log tail
  names the stuck file. Alternative with less hooking: wrap the IAT slot
  `0x858098` (`KERNEL32!ReadFile`) with a pass-through wrapper and match
  `GetFileType(h)==FILE_TYPE_DISK` + length `0x1000`.
- Expected: the stuck read's name (probably a TXD/IMG/streaming file on E:),
  and a millisecond histogram showing whether only this read stalls.
- Optional watchdog receipt: `crashhandler.cpp:720` `[HANG]` line could append
  the last `[ReadFile] begin` name and `h` so a future hang dump names the file
  without the probe output surviving.

**P2 - D1: E: volume health, user-side (no code)**
- Back up `E:\games\gtasa_skygfx_plus` (or at least the INI/logs/dumps), then
  run elevated `chkdsk E: /f` (NTFS 98 itself says "Please run CHKDSK /F";
  `chkdsk E: /scan` first if you want a read-only pass). Expect the dirty bit
  cleared (`fsutil dirty query E:` -> not dirty) and `Get-Volume E` ->
  `Healthy`.
- While the volume is dirty: free space is 1.3 GB of 119 GB; move the rotated
  `skygfx_dbg_*.log` files (161-337 MB each) off E: and check the USB bridge
  (re-seat / different port; event `disk 158` says Disk 4 collides with
  another disk's identifiers).
- After a clean chkdsk, rerun the D1 repro (same corner, ped textures on
  screen) and check whether `[HANG]` still appears; if it does, P1 names the
  file.

**P3 - D4: capture the CV and its holder (dump change, `crashhandler.cpp`)**
- Current hang dump is `MiniDumpWithIndirectlyReferencedMemory |
  MiniDumpWithThreadInfo` (`crashhandler.cpp:270`). That excludes the DXVK
  heap where the CV/SRW (`0x0779C8B0/B4`) lives and excludes the signaler's
  state. For hangs only, add a deep dump: `MiniDumpWithFullMemory` (or a
  second `..._full.dmp` bounded to the DXVK process), plus a `[HANG]` line
  extension with the main thread's EIP module+RVA (e.g.
  `eip=vulkan.dll+0x74F0C`, `top=KERNELBASE!SleepConditionVariableSRW+0x23`)
  and top-4 return addresses, so the wait site is visible without symbols.
- Need matching DXVK symbols/pdb for `vulkan.dll` (ts `0x6A5AAE4B`) to name
  `vulkan.dll+0x3F19B` etc.; archive the PDB per build like `skygfx.pdb` (P7
  below). With a full dump, `~*k` + inspecting the CV at `0x0779C8B4` and the
  CS-thread objects shows which DXVK thread should have signalled it and
  whether it is in `nvoglv32` / `vkQueueSubmit` / `Present`.
- Expected: either a DXVK CS-thread stack inside `nvoglv32`/`vulkan-1` (driver
  side stall) or a DXVK thread idle with the work queue not drained (lost
  wake-up). Either way the finding is outside skygfx.

**P4 - D4: prove where the skygfx hook ends**
- In `CPostEffects::DrawFinalEffects` (`postfx.cpp:6899`) log one line at entry
  and one at exit (e.g. `[PF] done seq=...`) and keep `[StateBlock] hit/miss/skip`
  (`pipeline_state.cpp:191`) plus `[StateTxn] rollback=` visible. On a hang
  dump, a `[HANG]` with the log tail shows whether the last `[PF] done` is
  immediately before the freeze; if the game hangs after our hook returned
  (as D4's stack shows), the `[HANG]` line will have `pass=""` and the last
  `[PF] done` unpaired with the next frame's `[PF] entry`. That splits "hang
  inside skygfx" from "hang in the game/DXVK after skygfx returned".
- If the `[HANG]` line is enhanced (P3), include `lastPass`/`sinceHb` as today
  and add `postfxDoneAgeMs`.

**P5 - D4: state-block / Reset correlation (receipts already exist)**
- On the next hang, keep `[RESET]`/`[ResetChurn]`/`[RESET] stillbound`
  (`postfx.cpp:6068-6170`) and `[StateBlock] hit/miss/skip`
  (`pipeline_state.cpp:191`) in the rotated log; add a
  `[StateBlock] blocks_live=N` count to `StateBlockReceipt` and a
  `[PostFX] BeginStateBlock? n/a` is not needed (skygfx never calls
  `BeginStateBlock`; `CreateStateBlock` only via `stateTxnBeginBlock`, which
  has no caller). Goal: confirm no Reset/pre-Reset resource release happened
  in the minute before the hang, and that skygfx state-block traffic is zero.
- A/B if a correlation appears: run one session with `smaaEnable=0` +
  `fxaaEnable=0` and one with the IV/postfx chain off (`ivMode=0`,
  `colorFilter=...`) on the same spot; if D4 reproduces only with the heavy
  postfx chain, the trigger is load on DXVK, still not a skygfx lock.

**P6 - D4 workaround / user-side (no code)**
- DXVK 3.0.2 + `nvoglv32` 556.12.0 + `dxvk.conf` as above. The D4 dump has a
  DXVK thread inside `nvoglv32`; test with `d3d9.maxFrameLatency = 0` or
  `d3d9.presentInterval = 0` in `dxvk.conf` (one change per run) and with the
  DXVK build matching the proxy (`vulkan.dll` ts `0x6A5AAE4B`); a different
  DXVK/NVIDIA driver pair is the cheapest way to see whether the CV wait
  follows the wrapper. This is a diagnostic, not the fix.

**P7 - symbols (unblocks all four)**
- Keep the `skygfx.pdb` that matches each deployed `skygfx.asi` (force
  `/DEBUG` + archive by RSDS GUID/age). The four hang dumps have ages
  2/23/28/2; the only PDB on disk is age 94 (ts `0x6B2C148D`). A matching PDB
  would name skygfx frames in all dumps and make the D4 stack's `sky+...`
  addresses on the idle thread exact.

## 6. What this changes in the queue row

Row 8 proof asks for "`skygfx_hang_*.dmp` + `[HANG]` with a matching
`skygfx.pdb`; for D1 log the file at the read wrapper and check E: volume
health". Status after this pass:

- D4: dump + stack re-verified (wait is `SleepConditionVariableSRW` in
  `vulkan.dll` from `BeginStateBlock` at `0x7F9B0F`); **not** a skygfx lock.
  Blocked on P3 (full-memory dump + DXVK symbols) and P7 (matching PDB).
- D1: dump + `[HANG]` verified and matched to the D1 log;
  `[HANG]` timestamp 01:45:20.277, stall recovered 01:45:25.714. **E: volume
  check already fails**: dirty / Full Repair Needed / USB JMicron / 1.3 GB
  free. File name still needs P1. User-side action is P2.

## Sources

- `docs/plans/next-lanes.md` row 8.
- `docs/reports/launch-failure-master.md` §2.2, §3.2 #9/#10, §4 #13.
- `docs/reports/hang-dump-forensics.md` (D1-D4 chains; this report re-parses
  the same four dumps from raw streams and adds the `BeginStateBlock` call
  site, the DXVK identity, the `[HANG]` log line location, and the E: volume
  state).
- Files read: `src/core/main.cpp:713`, `src/core/diagnostics.cpp:32-96,54`,
  `src/core/crashhandler.cpp:270,673,720,815,1285`,
  `src/render/postfx.cpp:6012,6065-6170,6899,7049,7374`,
  `src/render/state_txn.cpp:93-137,202`, `src/render/pipeline_state.cpp:170-306`,
  `src/rw/gta.cpp:8`.
- Game dir: `E:\games\gtasa_skygfx_plus\{dxvk.conf, gta_sa_d3d9.log,
  skygfx.asi, skygfx.pdb, skygfx_hang_*.dmp, skygfx_crash_*.dmp,
  skygfx_dbg*.log}`, `gta_sa.exe` (ts `0x427101CA`).
- Live system: `Get-Volume`, `Get-Partition`/`Get-Disk`, `fsutil dirty query`,
  `Get-WinEvent` (System, NTFS/disk), `Win32_PageFileUsage`.

objective | Confirm D4/D1 hang wait sites from the four hang dumps and triage D4 CV holder + D1 handle 0xBC4 | findings: 4 hang / 72 crash dumps; D4 = SleepConditionVariableSRW INFINITE (CV 0x0779C8B4, SRW 0x0779C8B0) in DXVK 3.0.2 via IDirect3DDevice9::BeginStateBlock (gta_sa 0x7F9B0F, [0xC97C28]) from the DrawFinalEffects hook function (0x53EBE9, main.cpp:713), no skygfx frame on the chain, skygfx holds no SRW/CV; D1 = NtReadFile handle 0xBC4 / 0x1000 B from gta_sa+0x42B44A, transient (~20 s, recovered 01:45:25.714); E: is dirty / Full Repair Needed / USB JMicron / 1.3 GB free; no PDB matches any dump; probes P1-P7 listed | file:line evidence: `src/core/main.cpp:713`, `src/render/postfx.cpp:6899,6065-6170,7374`, `src/render/state_txn.cpp:93-99,119-137,202`, `src/core/diagnostics.cpp:32,74-96`, `src/core/crashhandler.cpp:270,720,815`, `src/rw/gta.cpp:8`; dump/log: `skygfx_hang_2026-12-22_022619.dmp` (tid 15628 chain), `skygfx_hang_2026-12-23_014520.dmp` (tid 15196, args), `skygfx_dbg_2026-12-23_020418.log:18423-18439` | status: docs written; no code changed

Fix type: docs | Duration: 17:00-19:06 UTC (first `date -u` 17:00:41, last 19:05:47) | Files: docs/reports/hang-d4-d1-triage.md
