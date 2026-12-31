# Crash 2026-12-27 04:20:08 forensics (dump + log) — plus brightness-flicker correlation

Lane: READ-ONLY dump/log forensics. Only file written: this report.
Inputs (read-only): `E:\games\gtasa_skygfx_plus\skygfx_crash_2026-12-27_042008.dmp`,
`E:\games\gtasa_skygfx_plus\EarshotCrash_2026-12-27_042008.dmp`,
`E:\games\gtasa_skygfx_plus\skygfx_crash_2026-12-27_040253.dmp` (+ its Earshot twin),
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session 04:14:54, pid 8556, 13,097 lines),
`E:\games\gtasa_skygfx_plus\skygfx.pdb` (04:10 build), on-disk ntdll/KERNELBASE/z_SADestruction for disassembly.

## 0. Verdict (one paragraph)

The Windows dialog is exact: `EIP=0x76F47517` is **ntdll.dll+0x27517** (`cmp dword ptr [edi+8], 0xddeeddee`,
`edi=0x31D70000` → READ AV at `0x31D70008`). It is **not** gdi32/user32/win32u: ntdll is mapped at
`0x76F20000`–`0x770C4000`, so the previous "win32u+0x3F517" was arithmetic landing inside ntdll (the
module table was mis-strided at 72 B; correct MINIDUMP_MODULE stride is 108 B). The faulting thread
(tid 8264) is inside **`ntdll!RtlValidateHeap`** called from **`KERNELBASE!HeapValidate`** (via the
`kernel32!HeapValidate` thunk) called from **`z_SADestruction.asi+0x944F`** — that mod's heap-integrity
self-check (`GetProcessHeaps` → `HeapValidate(heap,0,0)` loop, 11 heaps, crashed on the 11th/index 10
after heaps 0..9 validated). The caller is its own "damage detected at START of the mod's turn" branch
(string at z_SAD RVA 0x5FD66). **No skygfx.asi frame exists in the faulting call chain**; every skygfx
address on the stack (and the log's `[PROBE]` chain) is the post-fault crash handler
(`crashUnhandledFilter` → `crashWriteDumpEx`) or the `NtTerminateProcess` probe's raw stack scan.
Immediate root cause: a process-heap block pointer (`0x31D70000`) that ntdll's heap walk cannot read
(heap metadata inconsistent / block page not committed); the crashing code is a third-party diagnostic
(`z_SADestruction.asi`) validating heaps. The corruptor of that heap is **not identifiable from the
dump** (no heap pages captured; z_SAD writes no log).

---

## 1. Exception record (ExceptionStream, type 6, rva 0x654, size 168)

| Field | Value |
|---|---|
| Dump header | `MDMP`, version `0xA061A793`, 14 streams, TimeDateStamp `0x...` = 2026-12-27 04:20:08 UTC, Flags 0x1040 |
| File size | `skygfx_crash_..._042008.dmp` 469,683 B; `EarshotCrash_..._042008.dmp` 472,155 B — **same** tid/code/addr/context |
| ExceptionThreadId | **8264** |
| ExceptionCode | **0xC0000005** (ACCESS_VIOLATION) |
| ExceptionFlags | 0x0 |
| ExceptionAddress | **0x76F47517** = `ntdll.dll+0x27517` |
| NumberParameters | 2 |
| ExceptionInformation[0] | **0x0 = READ** |
| ExceptionInformation[1] | **0x31D70008** (faulting address) |
| ThreadContext | DataSize 716 (0x2CC), Rva 0x7DFC, `ContextFlags=0x0001007F` |

Streams present: 3 ThreadList(1972 = 4+41×48), 4 ModuleList(14044 = 4+130×108), 5 MemoryList(5220 =
4+326×16), 6 Exception(168), 7 SystemInfo(56), 15 MiscInfo(1364), 17 ThreadInfo(2636), 21 SystemMemoryInfo(492),
22 VmCounters(152), 24 ThreadNames(160). Dump type: MiniDumpWithFullMemory? **No** — only selected
ranges (see §2.3); 326 ranges, almost all thread stacks (32–17 KB each) plus 9 code pages
(`0x76F47497+0x100`, `0x76F9318C+0x100`, …) and the TEB/PEB pages. **No heap pages at all.**

## 2. Parser facts (corrections vs the earlier failed attempts)

### 2.1 x86 CONTEXT inside the dump (standard layout, verified by Eip)
| Reg | Offset | Value |
|---|---|---|
| Edi | 0x9C | **0x31D70000** |
| Esi | 0xA0 | 0x590EFD66 (`z_SADestruction.asi+0x5FD66`, a string pointer) |
| Ebx | 0xA4 | 0x0000000B (=11, heap count) |
| Edx | 0xA8 | 0x2B030001 |
| Ecx | 0xAC | 0xA9E78A83 (stack cookie) |
| Eax | 0xB0 | 0x00000000 |
| **Ebp** | **0xB4** | **0x0177EA58** |
| **Eip** | **0xB8** | **0x76F47517** |
| EFlags / SegCs | 0xC0 / 0xBC | 0x00210246 / 0x23 |
| **Esp** | **0xC4** | **0x0177EA20** |

(Eip@0xD0 / Ebp@0xC4 / Esp@0xC0 are wrong: 0xD0 is inside ExtendedRegisters and read 0. With the standard
offsets Eip reads exactly 0x76F47517.)

### 2.2 Thread list
`MINIDUMP_THREAD` = 48 B: ThreadId@0, Suspend@4, PriorityClass@8, Priority@12, Teb@16,
Stack MEMRANGE (StartOfMemoryRange u64@24, DataSize@32, Rva@36), ThreadContext LOCDESC
(**DataSize@40, Rva@44** — the earlier note had these two swapped), 41 threads.
Crashed thread: tid 8264, stack 0x0177CEBC + 0x3144 (range ends 0x01780000), ContextRva 0x7DFC (size 716).

### 2.3 Module list / size sanity
`MINIDUMP_MODULE` = 108 B (BaseOfImage u64@0, SizeOfImage@8, CheckSum@12, TimeDateStamp@16, NameRva@20,
VersionInfo@24..75, CvRecord@76..83, MiscRecord@84..91, Reserved@92/100); 130 modules, no drift.
**No implausible sizes.** The earlier "setupapi 0x430000 / z_SA 0x16E3000" flags were artefacts of the
72-byte stride: `setupapi.dll` on disk is 4,459,040 B (image 0x43A000 is correct for Win10 19041),
`z_SADestruction.asi` PE `SizeOfImage` is literally `0x16E3000` (its `.data` VirtualSize is 0x167C4F4,
file is only 409,088 B), `nvoglv32`/`nvgpucomp32` match the DriverStore files. Timestamps of
ntdll/KERNELBASE/z_SADestruction/skygfx in the dump equal the on-disk PE TimeDateStamps, so the
disassembly below is of the loaded binaries.

## 3. Fault module

| | |
|---|---|
| Fault address | 0x76F47517 |
| Module | **`C:\Windows\System32\ntdll.dll`** |
| Base / size / end | 0x76F20000 / 0x1A4000 / 0x770C4000 |
| Offset | **0x27517** → nearest export `RtlValidateHeap+0x17` |
| Instruction bytes (dump copy at 0x76F47497+0x100, identical to disk) | `81 7F 08 EE DD EE DD` = `cmp dword ptr [edi+8], 0xddeeddee` |
| Fault | READ of `[edi+8]` = `0x31D70008` (page unmapped/uncommitted; not in the dump's MemoryList) |

Context around the fault (ntdll rva 0x27500, on-disk disassembly, capstone):

```
0x27500  push 0x18
0x27502  push 0x4b38ba70
0x27507  call 0x88584            ; __SEH_prolog4-style frame
0x2750C  mov edi, [ebp+8]        ; edi = arena/heap-block pointer argument
...
0x27517  cmp dword ptr [edi+8], 0xddeeddee   <<< FAULT (edi = 0x31D70000)
0x2751E  je 0x8b579
```

## 4. Correct module table (130 modules, sorted by base)

All rows parsed with the 108-byte stride. None flagged implausible (see §2.3).

| # | Base | Size | End | Module |
|---|------|------|-----|--------|
| 1 | 0x00400000 | 0x1177000 | 0x01577000 | E:\games\gtasa_skygfx_plus\gta_sa.exe |
| 2 | 0x017C0000 | 0x11000 | 0x017D1000 | E:\games\gtasa_skygfx_plus\vorbisHooked.dll |
| 3 | 0x017E0000 | 0x9000 | 0x017E9000 | E:\games\gtasa_skygfx_plus\ogg.dll |
| 4 | 0x032C0000 | 0x108000 | 0x033C8000 | E:\games\gtasa_skygfx_plus\vorbis.dll |
| 5 | 0x10000000 | 0x30000 | 0x10030000 | E:\games\gtasa_skygfx_plus\eax.dll |
| 6 | 0x58380000 | 0x34000 | 0x583B4000 | C:\Windows\System32\mlang.dll |
| 7 | 0x583C0000 | 0x106000 | 0x584C6000 | C:\Windows\System32\mfperfhelper.dll |
| 8 | 0x584D0000 | 0x3D000 | 0x5850D000 | C:\Windows\System32\WMASF.DLL |
| 9 | 0x58510000 | 0x20D000 | 0x5871D000 | C:\Windows\System32\WMVCORE.DLL |
| 10 | 0x58720000 | 0x73000 | 0x58793000 | C:\Windows\System32\WindowManagementAPI.dll |
| 11 | 0x587A0000 | 0xF3000 | 0x58893000 | C:\Windows\System32\Windows.UI.dll |
| 12 | 0x588A0000 | 0xDF000 | 0x5897F000 | ...\nv_dispi.inf_amd64_5714f0dca6485379\nvppe.dll |
| 13 | 0x58980000 | 0xC4000 | 0x58A44000 | C:\Windows\System32\AppXDeploymentClient.dll |
| 14 | 0x58A50000 | 0x3F000 | 0x58A8F000 | C:\Windows\System32\glu32.dll |
| 15 | 0x58A90000 | 0x5FD000 | 0x5908D000 | C:\Windows\System32\nvapi.dll |
| 16 | 0x59090000 | 0x16E3000 | 0x5A773000 | **E:\games\gtasa_skygfx_plus\z_SADestruction.asi** (caller of the fault, see §5) |
| 17 | 0x5A780000 | 0x177B000 | 0x5BEFB000 | ...\nv_dispi...\nvoglv32.dll |
| 18 | 0x5BF00000 | 0xF3D000 | 0x5CE3D000 | E:\games\gtasa_skygfx_plus\Renewed120.asi |
| 19 | 0x5E2D0000 | 0xD000 | 0x5E2DD000 | C:\Windows\System32\xinput1_4.dll |
| 20 | 0x5E2E0000 | 0x106000 | 0x5E3E6000 | C:\Windows\System32\opengl32.dll |
| 21 | 0x5E3F0000 | 0x19A000 | 0x5E58A000 | C:\Windows\System32\quartz.dll |
| 22 | 0x5E590000 | 0xED000 | 0x5E67D000 | C:\Windows\System32\inputhost.dll |
| 23 | 0x5E680000 | 0x136000 | 0x5E7B6000 | C:\Windows\System32\AudioSes.dll |
| 24 | 0x5E7C0000 | 0xDA000 | 0x5E89A000 | E:\games\gtasa_skygfx_plus\VehIK.asi |
| 25 | 0x5E8A0000 | 0xC6000 | 0x5E966000 | E:\games\gtasa_skygfx_plus\VehDeform.SA.asi |
| 26 | 0x5EAE0000 | 0x8000 | 0x5EAE8000 | C:\Windows\System32\avrt.dll |
| 27 | 0x5EAF0000 | 0x7F000 | 0x5EB6F000 | C:\Windows\System32\dsound.dll |
| 28 | 0x5EB70000 | 0x1FF000 | 0x5ED6F000 | E:\games\gtasa_skygfx_plus\d3dx9_43.dll |
| 29 | 0x5ED70000 | 0x4CC000 | 0x5F23C000 | **E:\games\gtasa_skygfx_plus\skygfx.asi** (ASI base = 0x5ED70000) |
| 30 | 0x5F240000 | 0xF6000 | 0x5F336000 | E:\games\gtasa_skygfx_plus\SALodLights.asi |
| 31 | 0x5F340000 | 0x13E000 | 0x5F47E000 | C:\Windows\System32\vulkan-1.dll |
| 32 | 0x5F4A0000 | 0xA000 | 0x5F4AA000 | C:\Windows\System32\hid.dll |
| 33 | 0x5F4B0000 | 0x37000 | 0x5F4E7000 | C:\Windows\System32\dinput8.dll |
| 34 | 0x5F4F0000 | 0xF000 | 0x5F4FF000 | C:\Windows\System32\resourcepolicyclient.dll |
| 35 | 0x5F590000 | 0x6B000 | 0x5F5FB000 | C:\Windows\System32\MMDevAPI.dll |
| 36 | 0x5F600000 | 0x6F000 | 0x5F66F000 | E:\games\gtasa_skygfx_plus\SilentPatchSA.asi |
| 37 | 0x5F670000 | 0xC000 | 0x5F67C000 | C:\Windows\System32\windows.staterepositorycore.dll |
| 38 | 0x5F680000 | 0xAA000 | 0x5F72A000 | E:\games\gtasa_skygfx_plus\modloader.asi |
| 39 | 0x5F730000 | 0x5CD000 | 0x5FCFD000 | E:\games\gtasa_skygfx_plus\LivelyVehiclePhysics.asi |
| 40 | 0x5FD00000 | 0x68000 | 0x5FD68000 | E:\games\gtasa_skygfx_plus\III.VC.SA.LimitAdjuster.asi |
| 41 | 0x5FD70000 | 0x2E6000 | 0x60056000 | E:\games\gtasa_skygfx_plus\earshot_reminid.asi |
| 42 | 0x60060000 | 0x1D000 | 0x6007D000 | C:\Windows\System32\winmmbase.dll |
| 43 | 0x60080000 | 0x4D000 | 0x600CD000 | E:\games\gtasa_skygfx_plus\bass.dll |
| 44 | 0x600D0000 | 0x3B000 | 0x6010B000 | E:\games\gtasa_skygfx_plus\CLEO\cleo_plugins\SA.Audio.cleo |
| 45 | 0x60110000 | 0x6B000 | 0x6017B000 | E:\games\gtasa_skygfx_plus\CLEO\cleo_plugins\SA.DebugUtils.cleo |
| 46 | 0x60180000 | 0x41000 | 0x601C1000 | E:\games\gtasa_skygfx_plus\CLEO\cleo_plugins\SA.FileSystemOperations.cleo |
| 47 | 0x601D0000 | 0x2A000 | 0x601FA000 | E:\games\gtasa_skygfx_plus\CLEO\cleo_plugins\SA.GameEntities.cleo |
| 48 | 0x60200000 | 0x2E000 | 0x6022E000 | E:\games\gtasa_skygfx_plus\CLEO\cleo_plugins\SA.IniFiles.cleo |
| 49 | 0x60230000 | 0x29000 | 0x60259000 | E:\games\gtasa_skygfx_plus\CLEO\cleo_plugins\SA.Input.cleo |
| 50 | 0x60260000 | 0x31000 | 0x60291000 | E:\games\gtasa_skygfx_plus\CLEO\cleo_plugins\SA.Math.cleo |
| 51 | 0x602A0000 | 0x34000 | 0x602D4000 | E:\games\gtasa_skygfx_plus\CLEO\cleo_plugins\SA.MemoryOperations.cleo |
| 52 | 0x602E0000 | 0x59000 | 0x60339000 | E:\games\gtasa_skygfx_plus\CLEO\cleo_plugins\SA.Text.cleo |
| 53 | 0x60340000 | 0xA3000 | 0x603E3000 | E:\games\gtasa_skygfx_plus\CLEO\CLEO+.cleo |
| 54 | 0x603F0000 | 0xA4000 | 0x60494000 | E:\games\gtasa_skygfx_plus\CLEO.asi |
| 55 | 0x604A0000 | 0x77D000 | 0x60C1D000 | E:\games\gtasa_skygfx_plus\vulkan.dll |
| 56 | 0x60C20000 | 0x2E0000 | 0x60F00000 | E:\games\gtasa_skygfx_plus\vorbisfile.dll |
| 57 | 0x60F00000 | 0x285000 | 0x61185000 | C:\Windows\System32\AcLayers.dll |
| 58 | 0x61420000 | 0x19000 | 0x61439000 | C:\Windows\System32\msacm32.dll |
| 59 | 0x61440000 | 0x114000 | 0x61554000 | E:\games\gtasa_skygfx_plus\BulletWorks.asi |
| 60 | 0x61560000 | 0x1A000 | 0x6157A000 | E:\games\gtasa_skygfx_plus\d3d9.dll |
| 61 | 0x61580000 | 0xF000 | 0x6158F000 | C:\Windows\System32\sfc_os.dll |
| 62 | 0x62170000 | 0x211000 | 0x62381000 | ...\comctl32.dll (WinSxS 6.0.19041.6456) |
| 63 | 0x62630000 | 0xDD000 | 0x6270D000 | C:\Windows\System32\WinTypes.dll |
| 64 | 0x62710000 | 0x9B000 | 0x627AB000 | C:\Windows\System32\CoreMessaging.dll |
| 65 | 0x627B0000 | 0x27F000 | 0x62A2F000 | C:\Windows\System32\CoreUIComponents.dll |
| 66 | 0x62A30000 | 0xB9000 | 0x62AE9000 | C:\Windows\System32\textinputframework.dll |
| 67 | 0x62AF0000 | 0x2C000 | 0x62B1C000 | C:\Windows\System32\DXCore.dll |
| 68 | 0x62B20000 | 0x229000 | 0x62D49000 | C:\Windows\System32\nvspcap.dll |
| 69 | 0x62D50000 | 0x191000 | 0x62EE1000 | C:\Windows\System32\twinapi.appcore.dll |
| 70 | 0x62EF0000 | 0xC0000 | 0x62FB0000 | C:\Windows\System32\propsys.dll |
| 71 | 0x62FB0000 | 0xC5000 | 0x63075000 | C:\Windows\System32\dxgi.dll |
| 72 | 0x634C0000 | 0x2B000 | 0x634EB000 | C:\Windows\System32\dbgcore.dll |
| 73 | 0x66680000 | 0x3000 | 0x66683000 | C:\Windows\System32\sfc.dll |
| 74 | 0x667D0000 | 0x190E000 | 0x680DE000 | ...\nv_dispi...\nvgpucomp32.dll |
| 75 | 0x680E0000 | 0x29000 | 0x68109000 | C:\Windows\System32\devobj.dll |
| 76 | 0x68110000 | 0x100000 | 0x68210000 | C:\Windows\System32\drvstore.dll |
| 77 | 0x68210000 | 0x26000 | 0x68236000 | C:\Windows\System32\cryptnet.dll |
| 78 | 0x68480000 | 0x26000 | 0x684A6000 | C:\Windows\System32\dwmapi.dll |
| 79 | 0x6E180000 | 0x31000 | 0x6E1B1000 | C:\Windows\System32\rsaenh.dll |
| 80 | 0x6E1C0000 | 0x13000 | 0x6E1D3000 | C:\Windows\System32\cryptsp.dll |
| 81 | 0x6E1E0000 | 0x74000 | 0x6E254000 | C:\Windows\System32\uxtheme.dll |
| 82 | 0x6EA60000 | 0x4D000 | 0x6EAAD000 | C:\Windows\System32\winsta.dll |
| 83 | 0x6F6A0000 | 0x29000 | 0x6F6C9000 | C:\Windows\System32\ntmarta.dll |
| 84 | 0x713F0000 | 0x1B000 | 0x7140B000 | C:\Windows\System32\profapi.dll |
| 85 | 0x71410000 | 0xE000 | 0x7141E000 | C:\Windows\System32\msasn1.dll |
| 86 | 0x71420000 | 0xD000 | 0x7142D000 | C:\Windows\System32\umpdc.dll |
| 87 | 0x71510000 | 0x44000 | 0x71554000 | C:\Windows\System32\powrprof.dll |
| 88 | 0x71560000 | 0x7D000 | 0x715DD000 | C:\Windows\System32\winspool.drv |
| 89 | 0x715E0000 | 0x25000 | 0x71605000 | C:\Windows\System32\wldp.dll |
| 90 | 0x71E00000 | 0xF000 | 0x71E0F000 | C:\Windows\System32\kernel.appcore.dll |
| 91 | 0x71E80000 | 0x19000 | 0x71E99000 | C:\Windows\System32\mpr.dll |
| 92 | 0x71F70000 | 0x619000 | 0x72589000 | C:\Windows\System32\windows.storage.dll |
| 93 | 0x731D0000 | 0x8000 | 0x731D8000 | C:\Windows\System32\version.dll |
| 94 | 0x735F0000 | 0x28000 | 0x73618000 | C:\Windows\System32\winmm.dll |
| 95 | 0x73740000 | 0xA000 | 0x7374A000 | C:\Windows\System32\CRYPTBASE.DLL |
| 96 | 0x74290000 | 0xF000 | 0x7429F000 | C:\Windows\System32\wtsapi32.dll |
| 97 | 0x74710000 | 0x1AB000 | 0x748BB000 | C:\Windows\System32\dbghelp.dll |
| 98 | 0x74C80000 | 0xA4000 | 0x74D24000 | C:\Windows\System32\apphelp.dll |
| 99 | 0x74D90000 | 0x3B000 | 0x74DCB000 | C:\Windows\System32\cfgmgr32.dll |
| 100 | 0x74DD0000 | 0x7E000 | 0x74E4E000 | C:\Windows\System32\clbcatq.dll |
| 101 | 0x74E50000 | 0x87000 | 0x74ED7000 | C:\Windows\System32\SHCore.dll |
| 102 | 0x74FA0000 | 0x63000 | 0x75003000 | C:\Windows\System32\ws2_32.dll |
| 103 | 0x75010000 | 0x7D000 | 0x7508D000 | C:\Windows\System32\advapi32.dll |
| 104 | 0x75090000 | 0x25000 | 0x750B5000 | C:\Windows\System32\imm32.dll |
| 105 | 0x750C0000 | 0x120000 | 0x751E0000 | C:\Windows\System32\ucrtbase.dll |
| 106 | 0x751E0000 | 0xFF000 | 0x752DF000 | C:\Windows\System32\crypt32.dll |
| 107 | 0x752E0000 | 0x19D000 | 0x7547D000 | C:\Windows\System32\user32.dll |
| 108 | 0x75480000 | 0xB9000 | 0x75539000 | C:\Windows\System32\rpcrt4.dll |
| 109 | 0x75540000 | 0x19000 | 0x75559000 | C:\Windows\System32\bcrypt.dll |
| 110 | 0x75610000 | 0x5DB000 | 0x75BEB000 | C:\Windows\System32\shell32.dll |
| 111 | 0x75BF0000 | 0x23000 | 0x75C13000 | C:\Windows\System32\gdi32.dll |
| 112 | 0x75C20000 | 0x239000 | 0x75E59000 | C:\Windows\System32\KERNELBASE.dll |
| 113 | 0x75E60000 | 0xE7000 | 0x75F47000 | C:\Windows\System32\gdi32full.dll |
| 114 | 0x75FB0000 | 0x77000 | 0x76027000 | C:\Windows\System32\sechost.dll |
| 115 | 0x76030000 | 0xD4000 | 0x76104000 | C:\Windows\System32\msctf.dll |
| 116 | 0x76280000 | 0x7B000 | 0x762FB000 | C:\Windows\System32\msvcp_win.dll |
| 117 | 0x76300000 | 0xF0000 | 0x763F0000 | C:\Windows\System32\kernel32.dll |
| 118 | 0x763F0000 | 0xBF000 | 0x764AF000 | C:\Windows\System32\msvcrt.dll |
| 119 | 0x764B0000 | 0x6000 | 0x764B6000 | C:\Windows\SysWOW64\psapi.dll |
| 120 | 0x76550000 | 0x19000 | 0x76569000 | C:\Windows\System32\imagehlp.dll |
| 121 | 0x76570000 | 0x5F000 | 0x765CF000 | C:\Windows\System32\bcryptPrimitives.dll |
| 122 | 0x765D0000 | 0x280000 | 0x76850000 | C:\Windows\System32\combase.dll |
| 123 | 0x76850000 | 0x96000 | 0x768E6000 | C:\Windows\System32\oleaut32.dll |
| 124 | 0x768F0000 | 0x59000 | 0x76949000 | C:\Windows\System32\wintrust.dll |
| 125 | 0x76960000 | 0xE3000 | 0x76A43000 | C:\Windows\System32\ole32.dll |
| 126 | 0x76A50000 | 0x43A000 | 0x76E8A000 | C:\Windows\System32\setupapi.dll |
| 127 | 0x76EA0000 | 0x49000 | 0x76EE9000 | C:\Windows\System32\shlwapi.dll |
| 128 | 0x76EF0000 | 0x18000 | 0x76F08000 | C:\Windows\System32\win32u.dll |
| 129 | 0x76F10000 | 0xA000 | 0x76F1A000 | C:\Windows\System32\wow64cpu.dll |
| 130 | 0x76F20000 | 0x1A4000 | 0x770C4000 | C:\Windows\System32\ntdll.dll |

Implication for the user dialog address: `0x76F47517` ∈ row 130 (ntdll). It is 0x3F517 bytes past the
end of `win32u.dll` (0x76F08000), i.e. past the `wow64cpu` page — arithmetic that only "belongs" to
win32u if you stop at the win32u row.

## 5. Real call stack of thread 8264 (Ebp walk + stack-resolved caller)

Walk from `ebp=0x0177EA58` (each frame: `prev=*ebp`, `ret=*(ebp+4)`), then continue with the stack word
that is the next caller's return slot (the caller uses `ebp` as a loop counter, so the frame chain
ends):

| Frame | EBP | `[ebp]` (prev) | `[ebp+4]` (ret) | Resolved |
|---|---|---|---|---|
| 0 | 0x0177EA58 | 0x0177EA6C | 0x75D241A4 | `KERNELBASE.dll+0x1041A4` = **HeapValidate+0x14** |
| 1 | 0x0177EA6C | 0x0000000A | 0x5909944F | **`z_SADestruction.asi+0x944F`** (after `call edi` at +0x944D) |
| (2) | — | — | word @ 0x0177EB94 = 0x59094F8E | **`z_SADestruction.asi+0x4F8E`** (after `call 0x93E0` at +0x4F89) |
| 3 | — | — | — | no frame pointer (caller's ebp = 0x0A, a loop counter) |

Faulting chain in words:

```
ntdll.dll!RtlValidateHeap+0x17        ; cmp [edi+8],0xddeeddee ; edi=0x31D70000 ; READ AV @0x31D70008
  ← KERNELBASE.dll!HeapValidate+0x14   ; 0x75C20000+0x1041A4 (call [0x101ffa60] → ntdll!RtlValidateHeap)
    ← kernel32.dll!HeapValidate thunk  ; 0x76315100 (push [ebp+8]; jmp [iat]) — return slot 0x177EA70 = 0x5909944F
      ← z_SADestruction.asi+0x944F      ; call edi  (edi = [0x100605c8] = kernel32!HeapValidate) at +0x944D
        ← z_SADestruction.asi+0x4F8E    ; call 0x93E0 with ecx = 0x590EFD66 at +0x4F89
```

Note the saved-ebp value `0x0000000A` in frame 1: z_SADestruction's routine at RVA 0x93E0 uses `ebp`
as the heap loop index → the last active index was **10** (of 11 heaps, `ebx=0xB`).

### 5.1 What z_SADestruction.asi is doing (RVA + string evidence)

`z_SADestruction.asi+0x93E0` (disassembly, on-disk file, imagebase 0x10000000 → in process
0x59090000):

```
0x93E0  cmp dword ptr [0x1006115c], 0        ; gate: integrity monitor armed?
0x93E7  je  0x94cc
0x93ED  test byte ptr [0x10062d88], 1        ; "heap already flagged bad"
0x93F4  jne 0x94cc
0x93FA  push ebp / push ebx / push edi / push esi ; sub esp,0x104
0x9404  mov esi, ecx                          ; esi = attribution string passed by caller
0x9418  lea eax,[esp+4]; push eax; push 0x40; call [0x100605c0]   ; GetProcessHeaps(64, buf)
0x9425  cmp eax,0x40 ; mov ebx,0x40 ; cmovb ebx,eax               ; ebx = min(64, n)  → 11 here
0x9434  xor ebp,ebp                           ; ebp = heap index
0x9436  mov edi,[0x100605c8]                  ; edi = kernel32!HeapValidate
0x9445  push 0; push 0; push [esp+ebp*4+0xc]  ; HeapValidate(heaps[ebp], 0, NULL) — whole heap
0x944D  call edi
0x944F  test eax,eax ; jne 0x9440 (inc ebp / next heap)          ; success → next heap
        (repeat up to 3× per heap; 3 failures for one heap → mov byte [0x10062d88],1)
```

Caller branch at 0x4F84..0x4F8E:

```
0x4F84  mov ecx, 0x1005fd66        ; attribution string (see below)
0x4F89  call 0x93e0
0x4F8E  cmp byte ptr [0x10061140], 1
```

Strings (`.rdata`):
- 0x5FD66 (the one in `ecx`/`esi` at the crash): `"at the START of the mod's turn - the damage was done while the game itself ran (or a driver, or another mod)"`
- 0x5EBEF (the other branch at 0x4F4D..0x4F52, **not** taken): `"while the mod was PASSIVE (it changed nothing): the game, a driver or another mod did it"`

So the sequence is: z_SADestruction's own memory-checksum monitor tripped its "damage detected at the
start of the mod's turn" branch (conditions at 0x4EEC–0x4F2C: `[0x10062d90]!=[0x10062d94]`,
`[0x10061240]!=0`, `[0x10062d98]!=0`, `[0x10062d9c]|esi != 0`, or `ecx%60==0` — exact one unknowable),
which called its diagnostic 0x93E0 with that message; 0x93E0 enumerated **11** process heaps, validated
heaps 0..9 fine (`HeapValidate` returned TRUE), and crashed on the **11th (index 10)** inside ntdll's
heap walk at block `0x31D70000`.

Heap pages are not in the dump (MemoryList has 326 ranges: thread stacks + 9 code pages, no
`0x31D7xxxx` range; nearest range is a thread stack at 0x31B8FCCC), so the block header and the
neighbouring metadata cannot be read: we cannot tell whether the pointer came from a corrupted size
field or from a valid-but-decommitted block. Either way **heap metadata was not walkable** for that
one heap.

### 5.2 The log's `[PROBE]` "chain" is NOT a call stack — REJECTED

`[PROBE] TERM code=0xC0000005 extra=0x00000000 caller=0x76F7DBBD 5ED8ABA5 5EF1CC28 76F7DBBD 77045B60 5EEE78D0 76F7DBBD 76FA8244 76F6C9BA`
is produced by `probeAppendLog()` (src/core/crashhandler.cpp:459-474) from inside our
`NtTerminateProcess_probe` hook during WER/teardown: it scans 64 dwords starting at
`_AddressOfReturnAddress()` and prints **any** value that is MEM_IMAGE. Resolution (dbghelp
`SymFromAddr` against `skygfx.pdb`, 04:10 build, GLE=0):

| Value | Symbol | Kind |
|---|---|---|
| 0x76F7DBBD | `ntdll.dll!RtlExitUserProcess+0x6D` | ntdll exit path calling NtTerminateProcess (caller slot) |
| 0x5ED8ABA5 | `` `anonymous namespace'::NtTerminateProcess_probe+0x65 `` | **our hook's own frame** (the function doing the scan) |
| 0x5EF1CC28 | `` `string' `` (RTTI data) | data, not code |
| 0x5EEE78D0 | `_except_handler4` (CRT) | SEH handler pointer, not a call return |
| 0x77045B60 | `ntdll.dll+0x125B60` (0x2218 past `NlsAnsiCodePage`) | stale stack value, not a plausible return address |
| 0x76FA8244 | `ntdll.dll+0x88244` (0x7B4 past `RtlGetNtGlobalFlags`) | stale stack value |
| 0x76F6C9BA | `ntdll.dll+0x4C9BA` (`RtlAnsiStringToUnicodeString+0x16A`) | stale stack value |

The same constants sit in the crash thread's stack as *stale data* (0x0177E000=5EEE78D0,
0x0177F35C=76FA8244, 0x0177F55C=77045B60) — exactly what a blind scan would pick. So the PROBE list
**must not** be read as ASI→DLL→ASI call chain; it only proves the process was finally ended through
`NtTerminateProcess(…, 0xC0000005)` (and a second call with `extra=0xFFFFFFFF`).

Other our-DLL stack words in the dump (symbolized, all post-fault or stale):
0x0177DEAC `skygfx+0x1B691` = `crashWriteDumpEx+0xE1`; 0x0177E010 `skygfx+0x1B1B0` =
`crashUnhandledFilter+0xD0`; 0x0177E040 `skygfx+0x1B0E0` = `crashUnhandledFilter`; 0x0177E3C8
`skygfx+0x1D56D` = `diag_crashHandler+0x1BD`; 0x0177E014 `skygfx+0x1ACB68` = `string` data.
0x0177F710 = `win32u.dll+0x144C` (`NtUserGetAsyncKeyState+0xC`), 0x0177F714 = `user32.dll+0x3B6FD`
(`GetWindowThreadProcessId+0x5D`) and 0x0177F6B8 = `Renewed120.asi+0x4291` are stale stack words
(old frame region below the current ESP's caller chain), not part of the fault.

## 6. Cross-dump comparison (same machine, earlier session)

| Dump | tid | EIP | Top frames (correct parse) | Verdict |
|---|---|---|---|---|
| `..._040253.dmp` / `EarshotCrash_..._040253.dmp` | 9936 | 0x76FAEF03 = `ntdll+0x8EF03`, `mov ebx,[ebx]` with ebx=0 (params 0,0) | `KERNELBASE!HeapDestroy+0xE` ← `modloader.asi+0x6EFAF` ← `modloader.asi+0x5BB59` ← `modloader.asi+0x5BBA7` ← … ← `ExitProcess` → gta_sa.exe+0x423B2D | **Different crash**: null-deref in a heap-destroy called from modloader's shutdown path. Not the same signature. |
| `..._042008.dmp` / `EarshotCrash_..._042008.dmp` | 8264 | 0x76F47517 = `ntdll!RtlValidateHeap+0x17` | `KERNELBASE!HeapValidate+0x14` ← `z_SADestruction.asi+0x944F` | This report. |

The Earshot twin dumps (`earshot_reminid.asi` writer) are byte-for-byte the same exception record and
context for each timestamp; no independent signal there. A quick scan of all 48 Dec-20..27 crash/earshot
dumps shows **no earlier instance** of the `ntdll+0x27517` + z_SADestruction signature — the nearest
shapes are modloader (many), gta_sa.exe 0x7480DB/0x746929/0x706AE0, the Renewed120 null-read
(0x4AA4FA with edi in Renewed120), and modloader-backed `HeapDestroy`.

## 7. Session-log correlation (`skygfx_dbg.log`, pid 8556, 04:14:54.876 → 04:20:08, 13,097 lines)

Session covers only this one run (the log is reset at start; older rotated logs
`skygfx_dbg_2026-12-27_041454.log` etc. predate the `[Contrast]` receipt and are from builds before
the 04:10:51 one).

**Crash-adjacent sequence**
```
04:19:39.127 [SMAA] SKIP: paused/menu (cutscene=0) — scene copy + passes skipped
04:19:42.101 last normal render receipt (MirrorState …)
04:19:57.900 [HANG] suppressed reason=focus eip=ntdll.dll+0x7352C (ZwDelayExecution+0xC) age=15796
04:20:03.978 [SMAA] SKIP: paused/menu … [PostFX] UpdateFrontBuffer: 0 copies
04:20:04.564-04:20:06.981 normal gameplay receipts: [PBR-Ambient], [SysDump] frame=54782, [PostFx] …, [SkyRT] sphere.entry, [NeoRender] RenderReflectionScene, [EnvCube] capture frame=54601
04:20:08.369 [SEQ 13080 FRAME 54934] VEH[223] AV READ eip=76F47517 fault=31D70008   (ring line written by our VEH, then dumped)
04:20:08.369 [CRASH] code=0xC0000005 addr=0x76F47517 op=0(READ) fault=0x31D70008
04:20:22.681 [HANG] suppressed reason=fault eip=ntdll.dll+0x7320C (ZwWaitForSingleObject+0xC) age=15610
04:20:25.888 [PROBE] TERM … then shutdown lines (TexdbDetail/EnvMap/LDLL_DETACH)
```
The game was paused / unfocused ~04:19:39 → 04:20:04 (~24 s; `[HANG] suppressed reason=focus`), then
4.4 s of normal gameplay receipts, then the AV. Nothing unusual in the last 2 s of receipts.

**Keyword sweep for the whole 04:15:00–04:20:08 window (== whole session)**
| Probe | Count | Detail |
|---|---|---|
| `Debug menu` | 0 | — |
| `ImGui` | 2 | `[ImGuiReset] created=0` at 04:14:59.895 and 04:15:15.464 only. No font atlas, no backend init, no menu frames |
| `[ovl]` | 2 | `wndproc guard installed at class registration (0x007486C1: 0x00747EB0 -> 5EE6C470)` 04:14:54.877; `correlation overlay init: enabled=0 (F9 toggles; INI debugOverlay)` 04:15:15.450. Overlay never enabled |
| `[UISkin]` | 10 | hooks installed 04:14:54.881 (radar 0x585700, drawmap 0x586B00, radar overlay 0x728350, compass 0x585FF0; ring-plane skipped); cfg 04:15:07.232; **one** radar draw receipt 04:18:29.976 (`mode=square src=mask zw=0 zt=0 atest=5 … overlay=off compass=off`) |
| `IVGrade` | 50 | `[PostFX] DrawIVGrade: desat=0.00 gamma=1.00 exposure=1.00 vig=(0.08,0.72,1.25) bloom=0.04` receipts + `IVGrade GATE: … -> RUN`; constant, no anomaly |
| `SkyRT` | 27 | `[SkyRT] sphere.entry: cam=050CC09C camRas=050CF0C8 1920x1080 …` normal, last 04:20:04.612 |
| `FlushDraw` | many | routine `[FlushDraw]`/`[FlushDraw3L]` receipts until 04:20:06.581; no new/odd caller |
| `[SpriteQuad]`/`[CoronaFlush]` | routine | last at 04:20:06.581–6.582 (`[SpriteWin] ev=open kind=flush`, `[CoronaFlush]` …) |
| VEH ring | 223 | VEH[1..222] = `AV READ eip=5BF0D41D fault=00000023/00000029` = **Renewed120.asi+0xD41D** (`mov eax,[eax+0x18]`, eax=0xB/0x11; same pattern already characterised in `reports/run-1636-triage.md`), frames 62156→64576 = one ~2 s burst at 04:17:31.5–04:17:33.7 (2 per frame). **Nothing between 04:17:33.7 and VEH[223] at 04:20:08.369.** VEH[223] is the fatal AV. |
| our crash handler in log | 1 crash | only `VEH[223]`, `[CRASH]`, `[HANG] suppressed`, `[PROBE]` — all after the fault |

**Did z_SADestruction log anything?** No z_SAD file exists in the game dir; our log never mentions it
(`grep -i sadestruct` = 0). The only trace of its activity is the crash itself.

## 8. Hypothesis verdicts

| # | Hypothesis | Verdict | Evidence |
|---|---|---|---|
| H1 | Debug-menu ImGui Win32 backend (WndProc subclass / font-atlas / destroyed context) | **REJECTED** | No ImGui backend activity in the session (`[ImGuiReset] created=0` only; overlay disabled; no menu frames/draws). No user32/windowproc frame in the faulting chain. The two `[ovl]` lines are install-time only. The stack words near user32/win32u (0x0177F710/14) are stale and belong to an unrelated old frame (Renewed120+0x4291 sits between them). |
| H2 | Radar UISkin hook | **REJECTED** | UISkin did one radar draw at 04:18:29.976 (1.5 min before crash, normal `mode=square`, receipt only); `radar overlay=off compass=off`; no UISkin address on the faulting stack; fault chain is z_SADestruction→HeapValidate→ntdll. |
| H3 | Our crashhandler/VEH interacting with user32 during prior Renewed120 storms | **REJECTED** | (a) VEH is pass-through by design: `diag_crashHandler` (src/core/diagnostics.cpp:1311-1356) only appends one ring entry and returns `EXCEPTION_CONTINUE_SEARCH`; (b) the Renewed120 storm is one 2 s burst 2.5 min before the crash (VEH[1..222], 04:17:31–33), independent of z_SADestruction; (c) skygfx frames in the dump are the *post-fault* unhandled filter (`crashUnhandledFilter`/`crashWriteDumpEx`), i.e. consequence not cause; (d) `[PROBE]` is NtTerminateProcess probe's own scan (§5.2). |
| H4 | Third-party ASI (Renewed120 / LivelyVehiclePhysics / modloader / …) | **SUPPORTED (refined)** | Direct fault chain is entirely outside skygfx: `z_SADestruction.asi+0x944F` → `KERNELBASE!HeapValidate` → `ntdll!RtlValidateHeap`. Renewed120/LivelyVehiclePhysics/modloader do **not** appear in the chain. The fault is in z_SADestruction's heap-integrity diagnostic; what corrupted that one heap (or made 0x31D70000 unwalkable) is not attributable from the retained dump (heap pages not captured, z_SAD writes no log). |
| — | "Freed/invalid heap object at 0x31D70008" | **REFINE** | 0x31D70000 is not the object being freed: it is the **heap block pointer the validator walked to** (`edi` arg of `RtlValidateHeap`'s walk) and the page is uncommitted/unreadable. No `HeapFree` in the chain (previous "HeapFree" guess came from the 0x1041A4 return address that is actually `HeapValidate+0x14`). |

## 9. Root cause + proposed fix

**Root cause (as evidenced):**
1. A process-heap metadata inconsistency in one of the 11 heaps enumerated by `GetProcessHeaps` for this
   process: `ntdll!RtlValidateHeap` walking it reads a block header at `0x31D70000` → page not
   committed → AV READ at `0x31D70008`.
2. The code that performs that walk is **`z_SADestruction.asi`**, from its periodic integrity diagnostic
   (`RVA 0x93E0`, `HeapValidate(heap,0,0)` per heap; crashed at ebp index 10, the last heap) which it
   entered from its own "damage detected at the START of the mod's turn" branch (RVA 0x4F84, string
   `0x5FD66`) because its own memory-checksum watch tripped.
3. skygfx.asi is **not** in the faulting chain. Its only role is post-fault: VEH recorded `VEH[223]`,
   the unhandled filter wrote the dump/log; `[PROBE]` is the NtTerminateProcess probe.
4. What modified that heap (our mod? Renewed120? LivelyVehiclePhysics? the game? z_SAD itself? a false
   positive of z_SAD's checksum watch?) **cannot be determined from the dump** (no heap pages, no
   z_SAD log).

**Proposed fix / next action (no code change made here):**
- **Owner: `z_SADestruction.asi`** (third-party, `E:\games\gtasa_skygfx_plus\z_SADestruction.asi`,
  file dated Nov 15 23:16). Its "heap validation" runs `HeapValidate(h,0,NULL)` over every process heap
  and lets the AV escape when a heap is corrupt (or its bookkeeping bad). Mitigation outside our code:
  update/remove that ASI, or make it guard the walk (`__try/__except` around `HeapValidate`, or
  `WriteProcessMemory` probe of the block header first). Do not change skygfx for this crash.
- **If we want to catch the next occurrence:** the dump is missing heap pages because it was written
  with the limited range set (326 ranges). A future option (not done here) is to add
  `MiniDumpWithFullMemory` or to add the faulting pointer's page to the MemoryList for
  `0x31D70000`-style faults; and/or start logging when our VEH sees the *first* AV that is not
  Renewed120's `+0xD41D` probe (it already rings, but the ring only prints at crash).
- **Our side, purely cautious:** none of our code is implicated; no skygfx file:line change is proposed
  for Task A.

---

## 10. TASK B — brightness-flicker correlation (receipts only, RECOMMENDATION ONLY)

### 10.1 `[Contrast]` count (whole session, confirmed)
```
[04:15:18.778] [Contrast] range amt=0.00 bp=0.000 gain=1.000 window=[0.28..0.46] lift=0.012 ct=1.15 sceneLuma=0.000
[04:15:42.604] [Contrast] range amt=1.00 bp=0.050 gain=1.450 window=[0.28..0.46] lift=0.025 ct=1.11 sceneLuma=0.543
```
**2 lines total** — exactly one `amt=0.00` (04:15:18.778, cutscene/interior, timecycle zeroed) and one
`amt=1.00` (04:15:42.604, sceneLuma 0.543). Receipt is change-only per 0.1 bucket of
`rangeAmt = (sceneLuma-0.28)/0.18` (src/render/postfx_colourfilter_modern.cpp:805-818). **No bucket
change after 04:15:42.604** — for the following 4 m 26 s / ~12,800 log lines the bucket stayed at 10
(amt=1.00). So the levels stretch did **not** flap in this session.

### 10.2 Tonemap / VAL / EyeAdapt / PBR-Ambient numbers in the same session
| Receipt | Count | Values |
|---|---|---|
| `[Tonemap] TC` | 6 | sceneLuma 0.000 ×3 (cutscene+interior, 04:15:18 / 27 / 40, wOld=1 wNew=1), then **0.546** (04:16:20, cutscene=1 interior=0), **0.546** (04:17:37, cutscene=0), **0.524** (04:19:25, `wOld=14 wNew=2 wInterp=0.70`, hour 7) |
| `[Tonemap] VAL` | 6 | cutscene: exp 0.797, toe 0.280, ct 1.15, br 0.070, lift 0.012, curve 0.20. Gameplay: exp 0.382→0.396, toe 0.550, ct 1.11→1.10, br 0.000, lift 0.025→0.026, curve 0.36 |
| `[Tonemap] cutscene exposure pinned` | 2 | 04:15:18.778 and 04:15:42.640 (exp=0.797 base=0.797) |
| `[Tonemap-L1]` | 6 | `auto=0` in gameplay (`baseExp=0.80 carcols≈0.97 sunDamp=0.920 garage=1.000 sceneExp 0.536→0.552 exp 0.38→0.40`, `minE=0.15 maxE=1.00 key=1.00`); cutscene `sceneExp=1.000 exp=0.80` |
| `[EyeAdapt]` | 1 | 04:15:42.604 `mode=exterior int=0 shl=0 intBlend=1.000 shlBlend=0.000 sceneExp=0.539 ext=0.539 intClamp=0.539 garage=1.000 exp=0.385 settled=1` (no oscillation; single receipt) |
| `[CutsceneGate]` | 4 | engage 04:15:18.736 (raw=1) → **release 04:15:42.574 (raw=0)** → **engage 04:15:42.640 (raw=1, 66 ms later)** → release 04:17:03.726 (stays gameplay) |
| `[PBR-Ambient]` | 73 | 45 `raw/final/game/frozen` + 28 `src`. **final == game in all 45 paired lines** (our chain outputs exactly the frozen game ambient). `game/final` values across the session: 0.824,0.761,0.714 (interior start) → 0.221,0.219,0.217 (interior) → 0.737 → **0.664 / 0.698 / 0.737 / 0.776 / 0.751 / 0.753 / 0.759 / 0.780 / 0.784 / 0.788 / 0.796 / 0.804 / 0.812 / 0.816 / 0.820**, with reversals at ~5 s cadence 04:17:05–04:18:30 (e.g. 0.664 → 0.698 (04:17:07) → 0.776 (04:17:12) → 0.737 (04:17:17) → 0.664 (04:17:22) → 0.737 (04:17:27) → 0.776 (04:17:36) → 0.737 (04:17:41) → 0.776 (04:17:46) → 0.737 (04:17:51) → 0.776 (04:17:56) → 0.737 (04:18:01) … → 0.664 (04:18:26) → 0.737 (04:18:31)). `src` lines show why: `lightsMult` toggles 1.00 / 0.90 / 0.86 / 0.82 within seconds and `obj=(0.737→0.776→0.796)` moves with the weather blend `wOld=14→wNew=2` (`wInterp` 0.50 at 04:16:20 → 0.93 at 04:20:04) |
| `[Overcast]` | 2 | A1 sky lift gate=0.00 (04:15:42); A4 CF tint gate=0.00 cutscene=1 (04:15:18) → **overcast cap gate never engaged** |

### 10.3 Ranked flicker suspects (with session evidence)

| Rank | Suspect | Evidence for | Evidence against / caveat | Our-side location |
|---|---|---|---|---|
| 1 | **Cutscene exposure pin flip**: pinned `exp=0.797` (cutscene: `exposure = baseExposure` only) vs gameplay `exp=0.382–0.396` (product incl. sceneExp 0.536–0.552) = **2.0–2.1× step** | `[CutsceneGate]` release **04:15:42.574** and re-engage **04:15:42.640** — 66 ms apart, i.e. at least one gameplay-policy exposure frame (0.38) between two cutscene frames (0.797) → whole-frame brightness flash; also a clean step at 04:15:18.7 (0.38→0.80) and 04:17:03.7 (0.80→0.38); `[Tonemap] cutscene exposure pinned` ×2 | Happens only at cutscene boundaries; the user says "random … camera differs" (not only cutscenes). Tonemap covers the full front buffer, so the sky is graded too, though the sky is already bright/saturated. | `src/render/postfx_state.cpp:106-126` (latch, `kPostFxCsGateHoldMs=750`), `postfx_colourfilter_modern.cpp:359-363` (`autoExposureOn=false`), `:486-492` (`exposure=baseExposure` vs product) |
| 2 | **PBR ambient follows the game ambient latch**: `final==game` in every receipt; the frozen game ambient (`ambientObj*CCoronas__LightsMult` + observed pAmbient) **oscillates 0.664↔0.776 (≈−10%/+5% around 0.737) every few seconds** at 04:17:05–04:18:30 while the sky (`tcSkyTop/Bot`) does not change; only PBR geometry (buildings/vehicles/peds) reads it → "sky unchanged, camera differs" fits (how much PBR geometry vs sky is in view) | 45 paired `[PBR-Ambient]` receipts: all `final==game`; `src` lines show `lightsMult` 0.82–1.00 quickly toggling + `ambientObj` ramping 0.737→0.796 under `wOld=14→wNew=2 wInterp 0.50→0.93`; reversal count ≥6 in 85 s | Same value is what the game itself uses (`pAmbient`/ambientObj); if the game ambient itself wobbles, vanilla rendering would wobble too. This is a *game* value entering through VanillaGuard, not an own-side derivation error. | `src/render/pipeline_ambient.cpp:602-624` (`GameAmbientRaiseToObjectAmbient`: live `tc.ambientObj*CCoronas__LightsMult` per frame), `:627-656` (`GameAmbientAccumulate`), `:706-830` (`GameAmbientServe` roll/raise), `:1083-1093` (stage 5) |
| 3 | **`[Contrast]` levels-stretch step** (new): `rangeAmt = saturate((sceneLuma-0.28)/0.18)`, gain `1+0.45*amt`, black `0.05*amt` | Session has only 2 receipts (0→1.00 at 04:15:42.604, sceneLuma 0.000→0.543 = cutscene→gameplay); after that sceneLuma 0.546→0.524 and the weather blend is still moving (`wInterp 0.70→0.93`); the 0.46 knee is only **0.064** above the 04:19:25 sample | In this session amt never flapped (continuous function of sceneLuma; no bucket change for 4m26s). No evidence of a *step* in sceneLuma during gameplay. Would matter in other hours/weather (dusk, weather change, interior boundary) when sceneLuma crosses 0.28/0.46. | `shaders/include/Tonemap.hlsli:328-331` constants, `:393-394` stage; receipt mirror `src/render/postfx_colourfilter_modern.cpp:805-818`; sceneLuma derivation `:371-393` |
| 4 | Historical auto-exposure (histogram) flicker | `[EyeAdapt]`/`auto=` plumbing exists | In this session `auto=0` in every `[Tonemap-L1]`; `[EyeAdapt]` single line, `settled=1`; no `[WhiteFrame]` lines at all → not this session | `postfx_colourfilter_modern.cpp:362-363,478-492` |
| 5 | Overcast A2 ambient cap (`g_bldSkyGate`) | A2 cap can lower ambient below vanilla when the gate is on | `[Overcast]` receipts: gate=0.00 the whole session (blue sky `tcSkyTop=(90,193,255)`), so the cap never ran | `src/render/pipeline_ambient.cpp:226-254`, gate in `src/core/weather.cpp:122,219,243` |
| 6 | `[PBR-Ambient]` / `AmbFrozen` latch churn (`AmbFrozen` → 0.66…0.82 sequence, `AmbEase` interior blend at 04:15:17.6) | `[AmbFrozen]` receipts 04:15:15–04:18 (draining 0.824→0.214 during the cutscene; `AmbEase side=interior blend=0.330`) | Those are the interior/cutscene transitions themselves (bounded receipt caps stop at 64 lines); nothing in gameplay after 04:17:03 except rank-2 | `pipeline_ambient.cpp:706-830` |

### 10.4 Minimal fix recommendation (RECOMMENDATION ONLY — no code edits)

1. **Low-pass `sceneLuma` before the range stage (highest leverage, tiny change).** Compute the
   smoothed value once in C++ (it is the one uploaded in `c5.z` and mirrored by the `[Contrast]`
   receipt), e.g. exponential filter with τ ≈ 0.3–0.5 s (`sceneLumaS += (sceneLuma - sceneLumaS) *
   (1 - exp(-dt/τ))`) or a slew limit of ~0.10–0.15/s, used for **both** `rangeAmt` and the tonemap
   upload so HLSL (`Tonemap.hlsli:393-394`) and the receipt stay one contract. This removes any step in
   `amt` if timecycle `ambient/dir` jumps (cutscene end, interior↔exterior, weather switch) while
   preserving the steady-state grading (daytime sceneLuma ~0.52–0.55 sits above the knee).
   - Optionally also widen the knee (`kTonemapRangeLo/Hi`, `Tonemap.hlsli:328-331` + the `kRangeLoC/
     kRangeHiC` mirror at `postfx_colourfilter_modern.cpp:806-807`, "one contract in two languages")
     from 0.28..0.46 to e.g. 0.24..0.50 so normal gameplay (0.52–0.55) keeps ≈0.06 margin at dusk.
2. **Cutscene gate: debounce the release→re-engage pair.** In `PostFxCutsceneActive()`
   (`src/render/postfx_state.cpp:111-126`) the latch releases after `kPostFxCsGateHoldMs=750` ms of
   raw=0; a re-engage 66 ms later (04:15:42.574/.640) lets ≥1 gameplay-exposure frame slip in. Minimal:
   after release, keep a short grace window (e.g. 250–500 ms) during which a new raw=1 re-engages the
   *previous* pin without ever emitting an unpinned tonemap frame: e.g. store `s_csGateLastReleaseTick`
   and in the tonemap (`postfx_colourfilter_modern.cpp:359`) treat `isCutscene = PostFxCutsceneActive()
   || (now - lastRelease < 500)`. This kills the 0.797↔0.38 flash at subscene boundaries without
   changing steady-state.
3. **Ambient wobble (rank 2): treat as game-driven until proven otherwise.** `final==game` in all 45
   receipts means the chain is not inventing the 0.664↔0.776 swing; it enters via
   `GameAmbientRaiseToObjectAmbient()` (`pipeline_ambient.cpp:602-624`) reading the live
   `CCoronas__LightsMult` (0.82–1.00 flapping) and the weather-blended `tc.ambientObj` each frame. If
   the user's flicker matches rank 2 (geometry only, sky steady), the minimal *own-side* smoothing is
   to low-pass `mult` there (same τ) or to snapshot `lightsMult`/`ambientObj` per game tick in the
   existing frame-frozen ambient path (`GameAmbientServe`, `:706-830`) so mid-tick changes cannot
   reach the served value; do **not** change `VanillaGuard` itself. But verify against the scenario
   first: this is the game's own ambient value, so vanilla would likely move too.

---

## 11. Flicker debounce fix (2026-12-27)

*(New section. The previous `## 11. Validation notes` is renumbered `## 12`
below it to keep the numbering unique; its content is unchanged. Note for the
record: the dispatch cites "§6.3" of this file, but §6 here is the cross-dump
comparison — the ranked flicker evidence lives in §10.1–§10.4, which is what
this fix implements.)*

### 11.1 Root cause recap (both causes, as proven in §10)

- **Cause 1 (primary) — cutscene exposure pin flips on a 66 ms gate blip.**
  `[CutsceneGate]` release 04:15:42.574 → re-engage 04:15:42.640, 66 ms apart,
  while `[Tonemap] cutscene exposure pinned` shows exp 0.797 (pinned
  `exposure = baseExposure`) vs gameplay exp 0.382–0.396 (product incl.
  sceneExp) — a **2.0–2.1× whole-frame brightness step one frame wide**. The
  latch (`src/render/postfx_state.cpp:106-126`) had hold-hysteresis on the
  engage→gap direction (`kPostFxCsGateHoldMs=750`) but published its state
  *immediately*, so a candidate that lived only 66 ms passed straight through
  to the pin application (`postfx_colourfilter_modern.cpp:359` → `:486-492`).
- **Cause 2 (secondary) — game ambient latch oscillates and is served raw.**
  `[PBR-Ambient]`: `final == game` in 45/45 paired receipts, `game` swinging
  0.664 ↔ 0.776 at ~5 s cadence 04:17:05–04:18:30 while the sky is constant;
  `src` lines show `lightsMult` toggling 0.82–1.00 and `ambientObj` moving with
  the weather blend `wOld=14→wNew=2`. `GameAmbientServe`
  (`pipeline_ambient.cpp:706-830`) forwarded those jumps frame-to-frame with no
  low-pass → PBR geometry luminance steps while the sky (graded from the
  timecycle sky colours) does not move — exactly the user's "sky is the same,
  it just flickers".
- **Ruled out / untouched (per §10.3):** levels-stretch/`[Contrast]`
  (`Tonemap.hlsli`, out of scope), auto-exposure (`auto=0` all session),
  overcast cap (`gate=0.00` all session).

### 11.2 Exact edits

| File | Lines | Change |
|---|---|---|
| `src/render/postfx_state.cpp` | 111-127 | New debounce constants/state: `kPostFxCsGateDebounceMs=300`, `s_csGateCandidate`, `s_csGateOut`, `s_csGateStableTick`, `s_csGateDebPending` + rationale comment. |
| `src/render/postfx_state.cpp` | 143-157 | `PostFxCutsceneActive()` now runs a second stage: the existing latch produces the *candidate*; the *published* state (`s_csGateOut`, what every consumer returns) follows it only after it has been stable ≥300 ms of wall-clock. Wrap-safe, idempotent for any number of calls per frame. |
| `src/render/postfx_state.cpp` | 168-170 | `edge` captured **before** the engage/release receipts mutate `s_csGateReceipted`. |
| `src/render/postfx_state.cpp` | 183-202 | New bounded change-only receipts: `[CutsceneGate] debounce held …` (throttled, tag `csgate_deb`) while a switch waits out the window; `[CutsceneGate] debounce dropped …` when the candidate returns before the window expires (the 66 ms blip). |
| `src/render/postfx_colourfilter_modern.cpp` | 356-363 | Comment only at the pin site: documents that `isCutscene` now reads the 300 ms-debounced gate output, so `:486-492` can never flip exposure for a single frame. **No behaviour change in this file** — the pin inherits the debounced gate from the single source of truth. |
| `src/render/pipeline_ambient.cpp` | 421-495 | New slew block: constants + `GameAmbientSlew()` (exponential low-pass, cutscene/legacyFaithful bypass with state resync, gap resync, receipt). |
| `src/render/pipeline_ambient.cpp` | 868-871 | `GameAmbientServe()` calls `served = GameAmbientSlew(served, nowMs)` after the zone ease, before `s_ambZoneOut`/the change receipt/the tick freeze — one slew update per game frame. |

Nothing else touched: no INI/menu/shader/preset/GTA-settings file, no
`Tonemap.hlsli`, no `VanillaGuard`/dwell/roll logic, no other postfx file.

### 11.3 Debounce constants chosen + rationale

- **`kPostFxCsGateDebounceMs = 300`** (dispatched band 250–400 ms):
  - ~4.5× the measured 66 ms blip → a blip of that class can never reach the
    published state, so no unpinned tonemap frame exists to flicker;
  - it applies to the *candidate*, which itself only goes false after
    `kPostFxCsGateHoldMs = 750` ms of raw-false → a **true** cutscene end now
    needs 1050 ms raw-false (hold + debounce), unchanged hold semantics;
  - a **true** cutscene-enter still pins within one debounce window (one
    300 ms-late pin step at cutscene start, never a flash), which is the
    "pins within one debounce window" requirement;
  - GetTickCount subtraction is wrap-safe and the stage is idempotent per
    frame, so the existing "frame-time hysteresis" property of the latch is
    preserved.
- **`kAmbSlewTauSec = 0.35`** (dispatched band 0.25–0.5 s): time-based
  exponential, `k = 1 − e^(−dt/τ)`; `dt` clamped to 250 ms (wall-clock jumps),
  gap >1000 ms (pause/load) resyncs instead of animating; one update per game
  frame via the existing tick freeze. `kAmbSlewLogEps = 0.01` gates the
  receipt, throttled on the `amb_slew` tag (global 2 s).

### 11.4 Steady-state night-identity argument

The slew is an exponential **toward exactly the value the pre-fix code
served** — it never changes the target, only the transition:

- constant target ⇒ error shrinks as `e^(−t/0.35)`: after ~2.3 s the residual
  is <0.001, i.e. below the `[PBR-Ambient]` change threshold → steady-state
  receipts are numerically identical to pre-fix, and the night values
  (0.737/0.776/0.824 …) converge to the same look, not a dimmer one;
- `legacyFaithful`: the call site sits inside the existing non-legacy branch
  **and** the function itself passes the target through unchanged → served
  value byte-identical;
- cutscene: `s_cutAmbGate` (the same per-frame sample the roll uses) passes
  the canonical value through untouched and resyncs the filter state, so the
  canonical light pin path is unchanged and gameplay resumes by *easing* from
  the cutscene value (never a jump);
- everything upstream is untouched: `GameAmbientRaiseToObjectAmbient` floor,
  `kGameAmbDipHoldTicks`/`kGameplayAmbDipHoldMs`/`kCutsceneAmbDipHoldMs` dwell,
  the monotonic `frozen` latch, rule-2 unconfirmed-drop hold, rule-3 tick
  freeze, and the interior/exterior side tracking — the slew only sees their
  output. `s_ambZoneOut` now stores the post-slew value so a later side flip
  ramps from what was actually served (no from-value mismatch jump).
- `final` still equals the served `game` at steady state because stages 4b/5
  are raise-only `max` against it; during a ramp `final ≥ game`, so geometry
  can never go black mid-transition.

### 11.5 Expected receipts on the next run

- `[CutsceneGate] debounce held cand=0 out=1 stableMs=<n>/300 (policy switch deferred)`
  — throttled (`csgate_deb`) while a switch is being waited out.
- `[CutsceneGate] debounce dropped cand=0 out=1 (candidate blip shorter than 300 ms, exposure policy never flipped)`
  — the receipt that proves the 04:15:42.574/.640 class blip was absorbed.
- `[CutsceneGate] engage`/`release` stay edge-exact on the **published**
  state: a dropped blip prints **no** release/engage pair at all (that absence
  is the fix); the `hold` line is unchanged.
- `[AmbSlew] tau=350ms dtMs=<n> target=(…) out=(…) err=<n>` — throttled 2 s,
  only while `err > 0.01` (filter still converging); silent at steady state.
- `[PBR-Ambient] game/final` ramp over ~0.4–1 s instead of stepping between
  0.664/0.776 (receipt cadence unchanged: first 8, then ≥5 s on change, then
  60 s summary); `[AmbFrozen]` prints the smoothed served value (still capped
  at 32 lines).

### 11.6 Residual risks

1. **300 ms late pin at a true cutscene start** (gameplay exposure policy runs
   the first 300 ms of a cutscene) and a **1050 ms** true release — accepted
   by the spec ("pins within one debounce window"); watch the intro for a
   start-of-cutscene step on the next run.
2. The slew **ramps** the 0.664↔0.776 swing rather than removing it: a side
   that dwells ≳1.5 s still converges toward it, so a *slow* (~5 s period)
   brightness breathing could remain. If the user still reports that, the
   next lever is the game-side source (`CCoronas__LightsMult` / weather blend)
   — deliberately untouched here (`VanillaGuard`/INI out of scope).
3. `postfx_internal.h:54` still documents "latches on the raw flag and holds
   ~750 ms" — the file is outside this lane's write scope, so the comment
   there is now slightly stale (docs drift only, no code impact).
4. No build/deploy/game run was performed (game closed, lane rules): the fix
   is proven by `cl /Zs` only; behavioural proof needs the build gate + a
   session-log run.

### 11.7 Validation (run this session; no build/deploy/taskkill/E:\games)

```
$ cl /nologo /Zs /EHsc /std:c++17 /MT /W3 /DNDEBUG /D_CRT_NONSTDC_NO_WARNINGS
     /D_CRT_SECURE_NO_WARNINGS <Release|Win32 include set from build\skygfx.vcxproj>
     (VS2022 Enterprise vcvars32, cwd = build\)
postfx_state.cpp               -> exit 0 (only pre-existing skygfx.h:2 C4005)
postfx_colourfilter_modern.cpp -> exit 0 (only pre-existing skygfx.h:2 C4005)
pipeline_ambient.cpp           -> exit 0 (only pre-existing skygfx.h:2 C4005)
```

Not run (out of scope / not applicable): `--check-shaders` (no shader edits),
`fast_build.py`, any MSBuild, game launch, taskkill.

Footer: Fix type: bugfix (brightness flicker debounce + ambient slew) | Duration: ~20 min | Files: src/render/postfx_state.cpp, src/render/postfx_colourfilter_modern.cpp, src/render/pipeline_ambient.cpp, docs/reports/crash-042008-forensics.md

---

## 12. Validation notes

- Done: read-only Python 3.10.11 (32-bit) + `struct` dump parse (streams, ExceptionStream, x86
  CONTEXT, 48-B threads, 108-B modules, 16-B memory descriptors); ebp-chain walk; stack word scan;
  `capstone 5.0.1` disassembly of ntdll/KERNELBASE/kernel32 (SysWOW64 on-disk, timestamp-matched to the
  dump), `z_SADestruction.asi` (PE parse: SizeOfImage 0x16E3000, imagebase 0x10000000, imports
  `GetProcessHeaps`/`HeapValidate`), `dbghelp!SymFromAddr` against `E:\games\gtasa_skygfx_plus\skygfx.pdb`
  (matching the 04:10 build's RSDS GUID 48414d18…age 82; note `build/obj/Release/vc143.pdb` is a stale
  PDB, GUID 34550b67…age 181, do not use it); bulk parse of 48 Dec-20..27 dumps for signature
  comparison; log greps over the whole session and 4 rotated logs (previous builds — no `[Contrast]`
  receipt there).
- Verification anchors: dump bytes at 0x76F47517 (`81 7F 08 EE DD EE DD`) == on-disk ntdll; module
  timestamps ntdll 0x701FA718 / KERNELBASE 0xBF208242 / z_SAD 0x6ACAC67A / skygfx 0x6B308FCA equal on
  disk; thread 8264 stack 0x0177CEBC+0x3144 contains ESP 0x0177EA20/EBP 0x0177EA58; fault address
  0x31D70008 is inside no MemoryList range (so its page bytes are not in the dump).
- Not done (out of scope): no source/shader/INI edits, no build, no process kill, no E:\ writes other
  than reading dumps/logs; no attempt to symbolise third-party ASIs (no PDBs); no heap-page inspection
  (not in dump); the `[Contrast]`/tonemap fixes are recommendations only.
- Caveats: `RtlValidateHeap+0x17` is the nearest-export label (the walking routine is internal);
  nearest-export labels for several stale ntdll stack words are for orientation only; `GetProcessHeaps`
  order is unspecified so "the 11th heap = index 10" does not identify which heap (typically the
  process heap is first, so it is likely not the process heap).

Footer: Fix type: analysis (dump+log forensics) | Duration: ~35 min | Files: docs/reports/crash-042008-forensics.md
