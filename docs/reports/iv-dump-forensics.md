# IV-mode silent-death dump forensics

_Generated 2026-12-23 · read-only forensics lane · source: `E:\games\gtasa_skygfx_plus`_

## Verdict (TL;DR)

- **The 47 new `skygfx_veh_*.dmp` are not skygfx code faults.** The faulting EIP `0x5CC3D41D` lies inside `Renewed120.asi` (loaded at `0x5CC30000`), a third-party ASI with no PDB. `skygfx.asi` appears on the stack only as the crash handler that produced the dumps (`crashVehFilter` -> `vehAppendLog` -> `crashUnhandledFilter`).
- **Fault:** `mov eax,[eax+0x18]` at `Renewed120.asi+0xD41D` inside the function at `Renewed120.asi+0xD3E0`; `EAX=0x11` was loaded from `[EBP+8]` (first argument), so the instruction reads `[0x29]`. Registers are identical in all 47 dumps (only `ESI`, a heap pointer, varies: 3 distinct values).
- **Call path (EBP unwind):** `Renewed+0xD41D` -> `Renewed+0xD28D` -> `Renewed+0x10294` -> `Renewed+0xBA23` -> `Renewed+0x4D9C` -> `gta_sa.exe+0x13EA08` -> `modloader.asi` -> `gta_sa.exe+0x13ECC2`. Both game frames are inside the function that starts at `0x53E7A8` - the same function that contains the known `DrawFinalEffects` hook at `0x53EBE9` (PostFX path).
- **IV mode was active** when this happened: `[PostFX] IVGrade GATE: ivMode=1 pipeline=4 buildingPipe=2 vehiclePipe=9 cfEnable=1 -> RUN`, `[Config] pipeline re-derived 0 -> 4`.
- **The AVs are caught, not fatal.** The VEH counter reached 306 by 05:14:41 (~2 AVs/frame, fault addresses `0x23` and `0x29`), but only 47 dumps were written (dump writing is throttled). The log continues to `05:17:27.964` and then stops mid-frame with no fatal marker, so the *silent death* is the abrupt process end ~3 min after the AV burst, not the AV itself.
- **The hang dump** (`skygfx_hang_2026-12-23_014520.dmp`) is a separate, inconclusive event: no exception stream, 40 threads all parked in `ntdll`/`win32u` waits, captured stacks too shallow to name a game-side blocker. It predates the current `skygfx.asi` build (04:54).

## Method / toolchain

- Inline Python minidump parser (`MDMP` header, stream directory, module/thread/exception/system-info streams, x86 CONTEXT at the documented offsets).
- Unwinding: x86 EBP frame chain read from the captured stack memory (no unwind data needed). Raw stack-word scan used only as a cross-check.
- `gta_sa.exe`: capstone 5.0.1 (x86-32) against the PE on disk (image base `0x400000`, section-mapped RVA->file offset); function starts found by backward scan for `55 8B EC` / `55 89 E5` / `8B FF 55 8B` and `INT3` padding.
- `skygfx.asi`: `llvm-symbolizer` (`C:\Program Files\LLVM\bin`) with `--obj=E:/games/gtasa_skygfx_plus/skygfx.asi`, addresses as `0x10000000 + RVA` (PE preferred base). The deployed `skygfx.pdb` (2026-12-23 04:54:17) matches the deployed `skygfx.asi` (04:54:15) and resolves cleanly.
- `Renewed120.asi`: no PDB; capstone against the on-disk PE (preferred base `0x10000000`, relocated to `0x5CC30000` at runtime).
- Caveat: the hang dump (01:45) predates the current `skygfx.asi`/PDB (04:54), so any skygfx symbol from it is approximate. No skygfx code frames were found in it anyway.

## 1. Dump inventory (all 204, newest first)

`NEW` = mtime on/after 2026-12-23 00:00. Format: `time | size | code | EIP | owner | flag | file`.

```
2026-12-23 05:14:41 |   139944 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051441.dmp
2026-12-23 05:14:40 |   137748 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051440.dmp
2026-12-23 05:14:39 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051439.dmp
2026-12-23 05:14:39 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051438.dmp
2026-12-23 05:14:38 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051437.dmp
2026-12-23 05:14:37 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051436.dmp
2026-12-23 05:14:36 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051435.dmp
2026-12-23 05:14:19 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051419.dmp
2026-12-23 05:14:19 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051418.dmp
2026-12-23 05:14:17 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051417.dmp
2026-12-23 05:14:16 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051416.dmp
2026-12-23 05:14:16 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051415.dmp
2026-12-23 05:14:15 |   122664 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051414.dmp
2026-12-23 05:14:13 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051413.dmp
2026-12-23 05:14:12 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051412.dmp
2026-12-23 05:14:11 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051411.dmp
2026-12-23 05:14:10 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051410.dmp
2026-12-23 05:14:10 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051409.dmp
2026-12-23 05:14:09 |   142400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051408.dmp
2026-12-23 05:14:08 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051407.dmp
2026-12-23 05:14:07 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051406.dmp
2026-12-23 05:14:06 |   150844 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051405.dmp
2026-12-23 05:14:04 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051404.dmp
2026-12-23 05:14:03 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051403.dmp
2026-12-23 05:14:02 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051402.dmp
2026-12-23 05:14:01 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051401.dmp
2026-12-23 05:14:01 |   122892 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051400.dmp
2026-12-23 05:14:00 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051359.dmp
2026-12-23 05:13:59 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051358.dmp
2026-12-23 05:13:57 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051357.dmp
2026-12-23 05:13:56 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051356.dmp
2026-12-23 05:13:55 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051355.dmp
2026-12-23 05:13:55 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051354.dmp
2026-12-23 05:13:54 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051353.dmp
2026-12-23 05:11:47 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051147.dmp
2026-12-23 05:11:46 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051146.dmp
2026-12-23 05:11:46 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051145.dmp
2026-12-23 05:11:44 |   142424 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051144.dmp
2026-12-23 05:11:44 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051143.dmp
2026-12-23 05:11:43 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051142.dmp
2026-12-23 05:11:42 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051141.dmp
2026-12-23 05:11:41 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051140.dmp
2026-12-23 05:11:39 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051139.dmp
2026-12-23 05:11:38 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051138.dmp
2026-12-23 05:11:37 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051137.dmp
2026-12-23 05:11:37 |   122400 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051136.dmp
2026-12-23 05:11:36 |   122784 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d        | NEW | skygfx_veh_2026-12-23_051135.dmp
2026-12-23 01:45:22 |   436527 | hang      | -          | (no exception stream)        | NEW | skygfx_hang_2026-12-23_014520.dmp
2026-12-22 11:38:18 |   410049 | hang      | -          | (no exception stream)        |     | skygfx_hang_2026-12-22_113818.dmp
2026-12-22 11:38:07 |   404469 | 0xc0000005 | 0x810cb2   | gta_sa.exe+0x410cb2          |     | EarshotCrash_2026-12-22_113807.dmp
2026-12-22 11:38:07 |   404571 | 0xc0000005 | 0x810cb2   | gta_sa.exe+0x410cb2          |     | skygfx_crash_2026-12-22_113807.dmp
2026-12-22 05:19:43 |   516149 | hang      | -          | (no exception stream)        |     | skygfx_hang_2026-12-22_051943.dmp
2026-12-22 05:19:30 |   522508 | 0xc0000005 | 0x748e90   | gta_sa.exe+0x348e90          |     | EarshotCrash_2026-12-22_051929.dmp
2026-12-22 05:19:29 |   521716 | 0xc0000005 | 0x748e90   | gta_sa.exe+0x348e90          |     | skygfx_crash_2026-12-22_051929.dmp
2026-12-22 02:26:19 |   440753 | hang      | -          | (no exception stream)        |     | skygfx_hang_2026-12-22_022619.dmp
2026-12-22 00:29:50 |   149873 | 0xc0000005 | 0x746929   | gta_sa.exe+0x346929          |     | EarshotCrash_2026-12-22_002950.dmp
2026-12-22 00:29:50 |   149505 | 0xc0000005 | 0x746929   | gta_sa.exe+0x346929          |     | skygfx_crash_2026-12-22_002949.dmp
2026-12-21 15:06:29 |   148871 | 0xc0000005 | 0x746929   | gta_sa.exe+0x346929          |     | EarshotCrash_2026-12-21_150628.dmp
2026-12-21 15:06:28 |   140781 | 0xc0000005 | 0x746929   | gta_sa.exe+0x346929          |     | skygfx_crash_2026-12-21_150626.dmp
2026-12-21 14:12:13 |   326241 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-12-21_141213.dmp
2026-12-21 14:12:13 |   328456 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-12-21_141213.dmp
2026-12-21 14:12:01 |   141778 | 0xc0000005 | 0x5fba9ce3 | modloader.asi+0x9ce3         |     | EarshotCrash_2026-12-21_141200.dmp
2026-12-21 14:12:00 |   141089 | 0xc0000005 | 0x5fba9ce3 | modloader.asi+0x9ce3         |     | skygfx_crash_2026-12-21_141200.dmp
2026-12-21 01:09:53 |   496779 | 0xc0000005 | 0x748e90   | gta_sa.exe+0x348e90          |     | EarshotCrash_2026-12-21_010953.dmp
2026-12-21 01:09:53 |   495316 | 0xc0000005 | 0x748e90   | gta_sa.exe+0x348e90          |     | skygfx_crash_2026-12-21_010953.dmp
2026-12-20 23:50:53 |   393899 | 0xc0000005 | 0x5d95ce   | gta_sa.exe+0x1d95ce          |     | EarshotCrash_2026-12-20_235053.dmp
2026-12-20 23:50:53 |   394635 | 0xc0000005 | 0x5d95ce   | gta_sa.exe+0x1d95ce          |     | skygfx_crash_2026-12-20_235053.dmp
2026-12-20 23:19:10 |   408919 | 0xc0000005 | 0x706ae0   | gta_sa.exe+0x306ae0          |     | EarshotCrash_2026-12-20_231910.dmp
2026-12-20 23:19:10 |   411485 | 0xc0000005 | 0x706ae0   | gta_sa.exe+0x306ae0          |     | skygfx_crash_2026-12-20_231910.dmp
2026-12-20 22:56:34 |   411066 | 0xc0000005 | 0x706ae0   | gta_sa.exe+0x306ae0          |     | EarshotCrash_2026-12-20_225634.dmp
2026-12-20 22:56:34 |   412873 | 0xc0000005 | 0x706ae0   | gta_sa.exe+0x306ae0          |     | skygfx_crash_2026-12-20_225634.dmp
2026-12-20 22:38:51 |   405768 | 0xc0000005 | 0x706ae0   | gta_sa.exe+0x306ae0          |     | EarshotCrash_2026-12-20_223850.dmp
2026-12-20 22:38:50 |   407058 | 0xc0000005 | 0x706ae0   | gta_sa.exe+0x306ae0          |     | skygfx_crash_2026-12-20_223850.dmp
2026-12-20 19:10:35 |   382601 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | EarshotCrash_2026-12-20_191035.dmp
2026-12-20 19:10:35 |   386372 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | skygfx_crash_2026-12-20_191035.dmp
2026-12-20 18:57:12 |   447161 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | EarshotCrash_2026-12-20_185712.dmp
2026-12-20 18:57:12 |   451331 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | skygfx_crash_2026-12-20_185712.dmp
2026-12-20 07:04:11 |   340187 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-12-20_070410.dmp
2026-12-20 07:04:10 |   339371 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-12-20_070410.dmp
2026-12-20 07:03:54 |   144656 | 0xc0000005 | 0x60829ce3 | modloader.asi+0x9ce3         |     | EarshotCrash_2026-12-20_070354.dmp
2026-12-20 07:03:54 |   145296 | 0xc0000005 | 0x60829ce3 | modloader.asi+0x9ce3         |     | skygfx_crash_2026-12-20_070354.dmp
2026-12-20 06:32:28 |   140505 | 0xc0000005 | 0x60829ce3 | modloader.asi+0x9ce3         |     | EarshotCrash_2026-12-20_063228.dmp
2026-12-20 06:32:28 |   139481 | 0xc0000005 | 0x60829ce3 | modloader.asi+0x9ce3         |     | skygfx_crash_2026-12-20_063227.dmp
2026-12-19 23:17:08 |   387421 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | EarshotCrash_2026-12-19_231708.dmp
2026-12-19 23:17:08 |   384209 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | skygfx_crash_2026-12-19_231707.dmp
2026-12-19 23:07:03 |   402823 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | EarshotCrash_2026-12-19_230703.dmp
2026-12-19 23:07:03 |   397457 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | skygfx_crash_2026-12-19_230703.dmp
2026-12-19 22:53:10 |   390312 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | EarshotCrash_2026-12-19_225310.dmp
2026-12-19 22:53:10 |   393434 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | skygfx_crash_2026-12-19_225310.dmp
2026-12-18 04:29:12 |   400219 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | EarshotCrash_2026-12-18_042912.dmp
2026-12-18 04:29:12 |   400509 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | skygfx_crash_2026-12-18_042912.dmp
2026-12-18 01:45:01 |   384418 | 0xc0000005 | 0x465f3f   | gta_sa.exe+0x65f3f           |     | EarshotCrash_2026-12-18_014501.dmp
2026-12-18 01:45:01 |   385678 | 0xc0000005 | 0x465f3f   | gta_sa.exe+0x65f3f           |     | skygfx_crash_2026-12-18_014501.dmp
2026-12-10 03:14:52 |   524256 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | EarshotCrash_2026-12-10_031452.dmp
2026-12-10 03:14:52 |   524950 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | skygfx_crash_2026-12-10_031452.dmp
2026-12-06 15:56:58 |   403224 | 0xc0000005 | 0x74e19c   | gta_sa.exe+0x34e19c          |     | EarshotCrash_2026-12-06_155658.dmp
2026-12-06 15:56:58 |   409960 | 0xc0000005 | 0x74e19c   | gta_sa.exe+0x34e19c          |     | skygfx_crash_2026-12-06_155658.dmp
2026-12-05 21:09:41 |   111010 | 0xc0000005 | 0x776bef03 | ntdll.dll+0x8ef03            |     | EarshotCrash_2026-12-05_210941.dmp
2026-12-05 21:09:41 |   112011 | 0xc0000005 | 0x776bef03 | ntdll.dll+0x8ef03            |     | skygfx_crash_2026-12-05_210941.dmp
2026-12-05 21:08:45 |   140604 | 0xc0000005 | 0x746929   | gta_sa.exe+0x346929          |     | EarshotCrash_2026-12-05_210845.dmp
2026-12-05 21:08:45 |   141717 | 0xc0000005 | 0x746929   | gta_sa.exe+0x346929          |     | skygfx_crash_2026-12-05_210844.dmp
2026-12-05 20:58:46 |   389756 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | EarshotCrash_2026-12-05_205846.dmp
2026-12-05 20:58:46 |   393817 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | skygfx_crash_2026-12-05_205846.dmp
2026-12-05 20:02:09 |   394932 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | EarshotCrash_2026-12-05_200209.dmp
2026-12-05 20:02:09 |   395350 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | skygfx_crash_2026-12-05_200209.dmp
2026-12-05 19:15:50 |   410597 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | EarshotCrash_2026-12-05_191550.dmp
2026-12-05 19:15:50 |   413168 | 0xc0000005 | 0x7f9a3c   | gta_sa.exe+0x3f9a3c          |     | skygfx_crash_2026-12-05_191549.dmp
2026-12-05 17:02:51 |   385438 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | EarshotCrash_2026-12-05_170251.dmp
2026-12-05 17:02:51 |   383975 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | skygfx_crash_2026-12-05_170251.dmp
2026-12-05 11:50:52 |   425960 | 0xc0000005 | 0x4a981e   | gta_sa.exe+0xa981e           |     | EarshotCrash_2026-12-05_115052.dmp
2026-12-05 11:50:52 |   430173 | 0xc0000005 | 0x4a981e   | gta_sa.exe+0xa981e           |     | skygfx_crash_2026-12-05_115052.dmp
2026-12-05 09:52:15 |   383298 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | EarshotCrash_2026-12-05_095215.dmp
2026-12-05 09:52:15 |   388684 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | skygfx_crash_2026-12-05_095214.dmp
2026-12-04 14:32:14 |   345572 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | EarshotCrash_2026-12-04_143214.dmp
2026-12-04 14:32:14 |   343276 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | skygfx_crash_2026-12-04_143213.dmp
2026-12-04 14:00:10 |   395788 | 0xc0000005 | 0x465f3f   | gta_sa.exe+0x65f3f           |     | EarshotCrash_2026-12-04_140009.dmp
2026-12-04 14:00:09 |   402942 | 0xc0000005 | 0x465f3f   | gta_sa.exe+0x65f3f           |     | skygfx_crash_2026-12-04_140009.dmp
2026-12-04 13:59:17 |   391564 | 0xc0000005 | 0x465f3f   | gta_sa.exe+0x65f3f           |     | EarshotCrash_2026-12-04_135916.dmp
2026-12-04 13:59:16 |   390424 | 0xc0000005 | 0x465f3f   | gta_sa.exe+0x65f3f           |     | skygfx_crash_2026-12-04_135916.dmp
2026-12-04 13:28:13 |   494965 | 0xc0000005 | 0x5db2bb06 | VertexPhysics.asi+0x3ebb06   |     | EarshotCrash_2026-12-04_132813.dmp
2026-12-04 13:28:13 |   500547 | 0xc0000005 | 0x5db2bb06 | VertexPhysics.asi+0x3ebb06   |     | skygfx_crash_2026-12-04_132813.dmp
2026-12-04 13:21:30 |   385436 | 0xc0000005 | 0x77b500d5 | ntdll.dll+0x400d5            |     | EarshotCrash_2026-12-04_132129.dmp
2026-12-04 13:21:29 |   427501 | 0xc0000005 | 0x77b500d5 | ntdll.dll+0x400d5            |     | skygfx_crash_2026-12-04_132129.dmp
2026-11-28 10:09:57 |   353262 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | EarshotCrash_2026-11-28_100956.dmp
2026-11-28 10:09:56 |   380311 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | skygfx_crash_2026-11-28_100955.dmp
2026-11-28 10:05:22 |   336229 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-11-28_100522.dmp
2026-11-28 10:05:22 |   336562 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-11-28_100521.dmp
2026-11-28 10:05:05 |   144829 | 0xc0000005 | 0x77b26095 | ntdll.dll+0x46095            |     | EarshotCrash_2026-11-28_100505.dmp
2026-11-28 10:05:05 |   145046 | 0xc0000005 | 0x77b26095 | ntdll.dll+0x46095            |     | skygfx_crash_2026-11-28_100503.dmp
2026-11-28 09:48:19 |   376750 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | EarshotCrash_2026-11-28_094819.dmp
2026-11-28 09:48:19 |   376470 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | skygfx_crash_2026-11-28_094819.dmp
2026-11-28 09:44:44 |   319145 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-11-28_094444.dmp
2026-11-28 09:44:44 |   318762 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-11-28_094444.dmp
2026-11-28 09:44:35 |   130425 | 0xc0000005 | 0x693d9ce3 | modloader.asi+0x9ce3         |     | EarshotCrash_2026-11-28_094435.dmp
2026-11-28 09:44:35 |   131732 | 0xc0000005 | 0x693d9ce3 | modloader.asi+0x9ce3         |     | skygfx_crash_2026-11-28_094434.dmp
2026-11-28 08:03:37 |   321037 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-11-28_080337.dmp
2026-11-28 08:03:36 |   322619 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-11-28_080336.dmp
2026-11-28 07:53:08 |   332673 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-11-28_075307.dmp
2026-11-28 07:53:07 |   333033 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-11-28_075307.dmp
2026-11-28 07:40:48 |   367857 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | EarshotCrash_2026-11-28_074047.dmp
2026-11-28 07:40:47 |   372746 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | skygfx_crash_2026-11-28_074047.dmp
2026-11-28 07:12:41 |   504317 | 0xc0000005 | 0x4a981e   | gta_sa.exe+0xa981e           |     | EarshotCrash_2026-11-28_071241.dmp
2026-11-28 07:12:41 |   467280 | 0xc0000005 | 0x4a981e   | gta_sa.exe+0xa981e           |     | skygfx_crash_2026-11-28_071240.dmp
2026-11-28 07:03:27 |   403266 | 0xc0000005 | 0x4a981e   | gta_sa.exe+0xa981e           |     | EarshotCrash_2026-11-28_070327.dmp
2026-11-28 07:03:27 |   405805 | 0xc0000005 | 0x4a981e   | gta_sa.exe+0xa981e           |     | skygfx_crash_2026-11-28_070326.dmp
2026-11-28 06:32:59 |   405032 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | EarshotCrash_2026-11-28_063259.dmp
2026-11-28 06:32:59 |   411920 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | skygfx_crash_2026-11-28_063258.dmp
2026-11-28 06:11:24 |   412282 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | EarshotCrash_2026-11-28_061124.dmp
2026-11-28 06:11:24 |   415329 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | skygfx_crash_2026-11-28_061124.dmp
2026-11-28 05:35:43 |   378250 | 0xc0000005 | 0x801d58   | gta_sa.exe+0x401d58          |     | EarshotCrash_2026-11-28_053543.dmp
2026-11-28 05:35:43 |   384006 | 0xc0000005 | 0x801d58   | gta_sa.exe+0x401d58          |     | skygfx_crash_2026-11-28_053542.dmp
2026-11-28 05:25:01 |   379670 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | EarshotCrash_2026-11-28_052501.dmp
2026-11-28 05:25:01 |   385030 | 0xc0000005 | 0x74e190   | gta_sa.exe+0x34e190          |     | skygfx_crash_2026-11-28_052500.dmp
2026-11-28 03:43:05 |   399212 | 0xc0000005 | 0x810cd6   | gta_sa.exe+0x410cd6          |     | EarshotCrash_2026-11-28_034305.dmp
2026-11-28 03:43:05 |   404270 | 0xc0000005 | 0x810cd6   | gta_sa.exe+0x410cd6          |     | skygfx_crash_2026-11-28_034304.dmp
2026-11-27 11:45:07 |   472012 | 0xc0000005 | 0x77b07517 | ntdll.dll+0x27517            |     | EarshotCrash_2026-11-27_114506.dmp
2026-11-27 11:45:06 |   481449 | 0xc0000005 | 0x77b07517 | ntdll.dll+0x27517            |     | skygfx_crash_2026-11-27_114506.dmp
2026-11-26 22:54:01 |   387813 | 0xc0000005 | 0x810cb2   | gta_sa.exe+0x410cb2          |     | EarshotCrash_2026-11-26_225401.dmp
2026-11-26 22:54:01 |   392733 | 0xc0000005 | 0x810cb2   | gta_sa.exe+0x410cb2          |     | skygfx_crash_2026-11-26_225401.dmp
2026-11-25 14:56:08 |   394430 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | EarshotCrash_2026-11-25_145608.dmp
2026-11-25 14:56:08 |   396020 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | skygfx_crash_2026-11-25_145608.dmp
2026-11-25 12:08:23 |   388113 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | EarshotCrash_2026-11-25_120823.dmp
2026-11-25 12:08:23 |   390601 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | skygfx_crash_2026-11-25_120822.dmp
2026-11-25 02:43:08 |   381178 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | EarshotCrash_2026-11-25_024308.dmp
2026-11-25 02:43:08 |   385660 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | skygfx_crash_2026-11-25_024307.dmp
2026-11-25 01:05:13 |   379871 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | EarshotCrash_2026-11-25_010513.dmp
2026-11-25 01:05:13 |   384933 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | skygfx_crash_2026-11-25_010513.dmp
2026-11-17 08:38:52 |   394528 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | EarshotCrash_2026-11-17_083851.dmp
2026-11-17 08:38:51 |   393821 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | skygfx_crash_2026-11-17_083851.dmp
2026-11-17 02:21:00 |   359144 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | EarshotCrash_2026-11-17_022100.dmp
2026-11-17 02:21:00 |   359842 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | skygfx_crash_2026-11-17_022059.dmp
2026-11-17 00:33:29 |   361887 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | EarshotCrash_2026-11-17_003329.dmp
2026-11-17 00:33:29 |   366903 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | skygfx_crash_2026-11-17_003328.dmp
2026-11-16 22:03:31 |   463476 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | EarshotCrash_2026-11-16_220331.dmp
2026-11-16 22:03:31 |   466624 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | skygfx_crash_2026-11-16_220331.dmp
2026-11-16 01:45:48 |   307564 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-11-16_014548.dmp
2026-11-16 01:45:48 |   309627 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-11-16_014548.dmp
2026-11-16 01:42:24 |   315693 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-11-16_014224.dmp
2026-11-16 01:42:24 |   312997 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-11-16_014224.dmp
2026-11-16 01:38:08 |   322074 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-11-16_013808.dmp
2026-11-16 01:38:08 |   322939 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-11-16_013808.dmp
2026-11-16 01:08:00 |   326005 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-11-16_010800.dmp
2026-11-16 01:08:00 |   327849 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-11-16_010759.dmp
2026-11-16 00:45:50 |   374139 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | EarshotCrash_2026-11-16_004550.dmp
2026-11-16 00:45:50 |   380742 | 0xc0000005 | 0x5d97e6   | gta_sa.exe+0x1d97e6          |     | skygfx_crash_2026-11-16_004550.dmp
2026-11-16 00:01:48 |   358690 | 0xc0000005 | 0x5d95ce   | gta_sa.exe+0x1d95ce          |     | EarshotCrash_2026-11-16_000148.dmp
2026-11-15 23:51:38 |   371342 | 0xc0000005 | 0x5d95ce   | gta_sa.exe+0x1d95ce          |     | EarshotCrash_2026-11-15_235138.dmp
2026-11-15 23:48:53 |   362017 | 0xc0000005 | 0x5d95ce   | gta_sa.exe+0x1d95ce          |     | EarshotCrash_2026-11-15_234853.dmp
2026-11-15 22:43:31 |   405666 | 0xc0000005 | 0x4c5448   | gta_sa.exe+0xc5448           |     | EarshotCrash_2026-11-15_224330.dmp
2026-11-15 06:30:19 |   306573 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-11-15_063019.dmp
2026-11-15 06:30:19 |   306085 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | skygfx_crash_2026-11-15_063018.dmp
2026-11-15 06:15:06 |   432068 | 0xc0000005 | 0x4c5448   | gta_sa.exe+0xc5448           |     | EarshotCrash_2026-11-15_061506.dmp
2026-11-15 06:15:06 |   467079 | 0xc0000005 | 0x4c5448   | gta_sa.exe+0xc5448           |     | skygfx_crash_2026-11-15_061506.dmp
2026-11-15 06:04:08 |   388838 | 0xc0000005 | 0x486ddf   | gta_sa.exe+0x86ddf           |     | EarshotCrash_2026-11-15_060408.dmp
2026-11-15 06:04:08 |   391428 | 0xc0000005 | 0x486ddf   | gta_sa.exe+0x86ddf           |     | skygfx_crash_2026-11-15_060408.dmp
2026-11-15 05:52:04 |   388033 | 0xc0000005 | 0x486ddf   | gta_sa.exe+0x86ddf           |     | EarshotCrash_2026-11-15_055204.dmp
2026-11-15 05:48:29 |   386524 | 0xc0000005 | 0x486ddf   | gta_sa.exe+0x86ddf           |     | EarshotCrash_2026-11-15_054828.dmp
2026-11-09 16:00:06 |   420499 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | EarshotCrash_2026-11-09_160006.dmp
2026-11-09 16:00:06 |   426100 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | skygfx_crash_2026-11-09_160006.dmp
2026-11-09 04:59:17 |   419218 | 0xc0000005 | 0x42480000 | -                            |     | EarshotCrash_2026-11-09_045917.dmp
2026-11-09 04:59:17 |   423061 | 0xc0000005 | 0x42480000 | -                            |     | skygfx_crash_2026-11-09_045917.dmp
2026-10-20 20:12:10 |   335544 | 0xc0000005 | 0x7480db   | gta_sa.exe+0x3480db          |     | EarshotCrash_2026-10-20_201210.dmp
2026-10-16 00:09:46 |   447769 | 0xc0000005 | 0x4a8e49   | gta_sa.exe+0xa8e49           |     | EarshotCrash_2026-10-16_000945.dmp
2026-07-21 00:48:42 | 27604802 | 0xc0000005 | 0x7f39fb   | gta_sa.exe+0x3f39fb          |     | skygfx_dbg_crash.dmp
```

| dump family | total | new |
|---|---|---|
| EarshotCrash | 80 | 0 |
| skygfx_crash | 72 | 0 |
| skygfx_veh | 47 | 47 |
| skygfx_hang | 4 | 1 |
| skygfx_dbg_crash | 1 | 0 |
| **all** | **204** | **48** |

No `dumps/` subdirectory exists. `skygfx_dbg_crash.dmp` (27.6 MB, 2026-07-21) is the only oversized dump and is unrelated to this event.

## 2. New dumps since 2026-12-23 00:00 - detail

| time | code | EIP | resolved function | top frames |
|---|---|---|---|---|
| 2026-12-23 05:14:41.229205 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:40.927152 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:39.887469 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:39.207849 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:38.071649 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:37.132483 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:36.089300 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:19.371856 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:19.094307 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:17.922601 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:16.909422 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:16.168293 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:15.057098 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:13.999411 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:12.894715 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:11.907542 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:10.883362 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:10.160734 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:09.226573 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:08.109873 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:07.138202 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:06.175032 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:04.865302 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:03.889130 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:02.945964 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:01.924786 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:01.121142 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:14:00.082460 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:13:59.161797 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:13:57.987091 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:13:56.973912 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:13:55.846714 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:13:55.137589 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:13:54.143414 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:47.371263 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:46.953191 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:46.072035 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:44.936835 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:44.002170 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:43.095510 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:42.092834 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:41.103028 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:39.933165 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:38.936883 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:37.988862 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:37.026511 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 05:11:36.020998 | 0xC0000005 (AV read @0x29) | 0x5CC3D41D | Renewed120.asi+0xD41D (sub_5CC3D3E0) | +0xD28D <- +0x10294 <- +0xBA23 <- gta_sa+0x13EA08 |
| 2026-12-23 01:45:22.781860 | hang (no exception) | - | - | 40 threads in ntdll/win32u waits |

47 rows are byte-identical in signature (`skygfx_veh_*`, 05:11:36-05:14:41); the single hang row is `skygfx_hang_2026-12-23_014520.dmp`.

## 3. Resolution

### 3.1 Fault site - `Renewed120.asi+0xD41D` (capstone)

Function prologue to fault (runtime VA = `0x5CC30000 + RVA`):

```
  5CC3D3E0  55                   push ebp
  5CC3D3E1  8b ec                mov ebp, esp
  5CC3D3E3  6a fe                push -2
  5CC3D3E5  68 c8 40 03 10       push 0x100340c8
  5CC3D3EA  68 60 19 01 10       push 0x10011960
  5CC3D3EF  64 a1 00 00 00 00    mov eax, dword ptr fs:[0]
  5CC3D3F5  50                   push eax
  5CC3D3F6  83 ec 08             sub esp, 8
  5CC3D3F9  53                   push ebx
  5CC3D3FA  56                   push esi
  5CC3D3FB  57                   push edi
  5CC3D3FC  a1 00 61 03 10       mov eax, dword ptr [0x10036100]
  5CC3D401  31 45 f8             xor dword ptr [ebp - 8], eax
  5CC3D404  33 c5                xor eax, ebp
  5CC3D406  50                   push eax
  5CC3D407  8d 45 f0             lea eax, [ebp - 0x10]
  5CC3D40A  64 a3 00 00 00 00    mov dword ptr fs:[0], eax
  5CC3D410  89 65 e8             mov dword ptr [ebp - 0x18], esp
  5CC3D413  c7 45 fc 00 00 00 00 mov dword ptr [ebp - 4], 0
  5CC3D41A  8b 45 08             mov eax, dword ptr [ebp + 8]      ; arg0 = 0x11
  5CC3D41D  8b 40 18             mov eax, dword ptr [eax + 0x18]   ; <== FAULT, [0x11+0x18]=[0x29]

```

Registers at fault (identical in all 47 dumps except ESI): `EAX=0x11 EBX=0x5D90EA80 ECX=0x177F2AC EDX=0 ESI=heap ptr EDI=0x5D8101A8 EBP=0x177F250 ESP=0x177F228 EIP=0x5CC3D41D EFLAGS=0x210206`.

### 3.2 EBP-unwound chain (representative dump `skygfx_veh_2026-12-23_051441.dmp`)

```
  #00 5CC3D41D  Renewed120.asi+0xD41D   <== fault (mov eax,[eax+0x18], eax=0x11)
  #01 5CC3D28D  Renewed120.asi+0xD28D
  #02 5CC40294  Renewed120.asi+0x10294
  #03 5CC3BA23  Renewed120.asi+0xBA23
  #04 5CC34D9C  Renewed120.asi+0x4D9C
  #05 0053EA08  gta_sa.exe+0x13EA08     (inside function @0x53E7A8, DrawFinalEffects region)
  #06 5FA2EC69  modloader.asi+0x1EC69
  #07 5FA2D382  modloader.asi+0x1D382
  #08 5FA2F446  modloader.asi+0x1F446
  #09 5FA2F33C  modloader.asi+0x1F33C
  #10 0053ECC2  gta_sa.exe+0x13ECC2     (same function @0x53E7A8)
  (chain ends: EBP 0x76038900 not in captured stack)

```

### 3.3 skygfx.asi frames (`llvm-symbolizer`, deployed PDB)

| RVA | symbol | source |
|---|---|---|
| 0x143EA | `anonymous namespace'::crashVehFilter | src/core/crashhandler.cpp:1126 |
| 0x1514B | `anonymous namespace'::vehAppendLog | src/core/crashhandler.cpp:960 |
| 0x14190 | `anonymous namespace'::crashUnhandledFilter | src/core/crashhandler.cpp:297 |
| 0x146FE | `anonymous namespace'::hangWatchdogThread | src/core/crashhandler.cpp:833 | (hang dump) |
| 0x14610 | `anonymous namespace'::crashWriteDumpTo | src/core/crashhandler.cpp:268 | (hang dump) |
| 0x144DC | `crashHangHeartbeat | - | (hang dump) |
| 0x25D510 etc. | `g_ragdollMan` (data) | not a frame |

All code frames are the dump writer / watchdog. No skygfx render or vehicle-pipe function is on the fault chain.

### 3.4 gta_sa.exe frames (capstone, no game PDB)

| stack VA | RVA | instructions | nearest function start |
|---|---|---|---|
| 0x0053EA08 | 0x13EA08 | `mov ecx,0xC40350; call 0x706AB0; call 0x727140` | 0x53E7A8 (contains hook 0x53EBE9 DrawFinalEffects) |
| 0x0053ECC2 | 0x13ECC2 | `add esp,4; mov eax,1; ret` | 0x53EA4E (same region) |
| 0x008241AA | 0x4241AA | `call 0x82871B; ret` | 0x824106 |
| 0x00619B71 | 0x219B71 | `add esp,8; cmp edi,0x1E` | 0x6194B3 |
| 0x00748DA0 | 0x348DA0 | `add esp,8; cmp [0xC920EC],ebx` | 0x748B1F |

The two addresses in the EBP chain (`0x53EA08`, `0x53ECC2`) bracket the known `DrawFinalEffects` hook site `0x53EBE9`, i.e. the Renewed call is reached from the PostFX/DrawFinalEffects path, through modloader.

## 4. Grouped signatures (ranked by recency)

| rank | code | EIP | owner | count | newest | oldest | new? |
|---|---|---|---|---|---|---|---|
| 1 | 0xc0000005 | 0x5cc3d41d | Renewed120.asi+0xd41d | 47 | 2026-12-23 05:14:41 | 2026-12-23 05:11:36 | YES |
| 2 | hang (no exception) | - | (no exception stream) | 4 | 2026-12-23 01:45:22 | 2026-12-22 02:26:19 | YES |
| 3 | 0xc0000005 | 0x810cb2 | gta_sa.exe+0x410cb2 | 4 | 2026-12-22 11:38:07 | 2026-11-26 22:54:01 |  |
| 4 | 0xc0000005 | 0x748e90 | gta_sa.exe+0x348e90 | 4 | 2026-12-22 05:19:30 | 2026-12-21 01:09:53 |  |
| 5 | 0xc0000005 | 0x746929 | gta_sa.exe+0x346929 | 6 | 2026-12-22 00:29:50 | 2026-12-05 21:08:45 |  |
| 6 | 0xc0000005 | 0x7480db | gta_sa.exe+0x3480db | 23 | 2026-12-21 14:12:13 | 2026-10-20 20:12:10 |  |
| 7 | 0xc0000005 | 0x5fba9ce3 | modloader.asi+0x9ce3 | 2 | 2026-12-21 14:12:01 | 2026-12-21 14:12:00 |  |
| 8 | 0xc0000005 | 0x5d95ce | gta_sa.exe+0x1d95ce | 5 | 2026-12-20 23:50:53 | 2026-11-15 23:48:53 |  |
| 9 | 0xc0000005 | 0x706ae0 | gta_sa.exe+0x306ae0 | 6 | 2026-12-20 23:19:10 | 2026-12-20 22:38:50 |  |
| 10 | 0xc0000005 | 0x7f9a3c | gta_sa.exe+0x3f9a3c | 16 | 2026-12-20 19:10:35 | 2026-12-05 19:15:50 |  |
| 11 | 0xc0000005 | 0x60829ce3 | modloader.asi+0x9ce3 | 4 | 2026-12-20 07:03:54 | 2026-12-20 06:32:28 |  |
| 12 | 0xc0000005 | 0x465f3f | gta_sa.exe+0x65f3f | 6 | 2026-12-18 01:45:01 | 2026-12-04 13:59:16 |  |

Signature ownership (top ranks):

- **#1 (47x, NEW):** `sub_5CC3D3E0` in Renewed120.asi (no PDB) - 2026-12-23 05:11:36..2026-12-23 05:14:41.
- **#2 (4x, NEW):** hang capture, no exception stream - 2026-12-22 02:26:19..2026-12-23 01:45:22.
- **#3 (4x):** `gta_sa.exe+0x410CB2` (nearest function start VA `0x810973`) - 2026-11-26 22:54:01..2026-12-22 11:38:07.
- **#4 (4x):** `gta_sa.exe+0x348E90` (nearest function start VA `0x748E7D`) - 2026-12-21 01:09:53..2026-12-22 05:19:30.
- **#5 (6x):** `gta_sa.exe+0x346929` (nearest function start VA `0x7468D4`) - 2026-12-05 21:08:45..2026-12-22 00:29:50.
- **#6 (23x):** `gta_sa.exe+0x3480DB` (nearest function start VA `0x747DB0`) - 2026-10-20 20:12:10..2026-12-21 14:12:13.
- **#7 (2x):** `modloader.asi+0x9ce3` - 2026-12-21 14:12:00..2026-12-21 14:12:01.
- **#8 (5x):** `gta_sa.exe+0x1D95CE` (nearest function start VA `0x5D8DD3`) - 2026-11-15 23:48:53..2026-12-20 23:50:53.

Only the Renewed120 fault signature is new to the collection on 2026-12-23 (the hang family already has older members; its newest capture is the 01:45 dump).

## 5. Evidence chain and ranked hypotheses

### Evidence chain

1. Module list of `skygfx_veh_2026-12-23_051441.dmp`: `EIP 0x5CC3D41D` is inside `Renewed120.asi` (`base 0x5CC30000`, RVA `0xD41D`). It is not inside `gta_sa.exe` (`0x400000..0x1177000`) nor `skygfx.asi` (`0x5B0B0000..0x5B4A3000`).
2. Capstone at `Renewed+0xD41D`: `mov eax,[eax+0x18]`; the exception's information parameter is the read address `0x29` = `0x11+0x18`; `EAX=0x11` came from `[EBP+8]` at `+0xD41A`. All 47 dumps have `EAX=0x11`, `EIP=0x5CC3D41D`, `EDX=0`, same `EBX/ECX/EDI/EBP/ESP/EFLAGS`.
3. EBP unwind: Renewed120 (5 frames) -> `gta_sa+0x13EA08` -> modloader -> `gta_sa+0x13ECC2`; both game frames lie in the function at `0x53E7A8` that contains the `DrawFinalEffects` hook `0x53EBE9`.
4. skygfx PDB resolution: the only skygfx code on the stack is `crashVehFilter`, `vehAppendLog`, `crashUnhandledFilter` - the dump writer.
5. `skygfx_dbg.log`: `[VEH] code=0xC0000005 addr=0x5CC3D41D op=0(READ) fault=0x00000029 tid=28908` repeated; paired `VEH[n] AV READ eip=5CC3D41D fault=00000023/00000029`; VEH counter 306 by 05:14:41. IV mode active: `pipeline=4`, `ivMode=1`, `vehiclePipe=9`.
6. Log ends at `05:17:27.964` mid-frame with no fatal marker (silent death), ~3 minutes after the last dump.

### Ranked hypotheses

1. **(High confidence) Null-ish dereference inside Renewed120.asi.** A Renewed function receives an invalid object pointer (`0x11`) as its first argument and reads `[0x11+0x18]`. This is the direct, reproducible cause of the 47 AVs. It is not skygfx code; skygfx only catches and dumps it.
2. **(Medium) IV-mode vehicle-pipeline data mismatch feeds Renewed the bad pointer.** `ivMode=1 / pipeline=4 / vehiclePipe=9` was active and both mods hook the IV vehicle path. A partially-initialised or repurposed vehicle/entity block under IV mode is a plausible source of the `0x11` argument. Evidence: IV-mode log state at the exact time, crash during the vehicle/PostFX frame. Not proven - Renewed has no PDB and its argument source is outside the captured stack.
3. **(Medium-low) Silent death follows accumulated corruption from repeated caught AVs.** 306 handled AVs (only 47 dumps, throttled) can corrupt Renewed's state; the process then dies silently at 05:17:27 without an exception record. Evidence: AV burst 05:11-05:14, log ends abruptly 3 min later, no fatal dump after 05:14:41.
4. **(Low / refuted by these dumps) A skygfx code fault.** No skygfx code frame other than the crash handler appears on any new dump's stack; the faulting instruction is in another module. If a skygfx interaction is implicated it would be as a data provider, not as the faulting code.

### Hang dump (separate)

`skygfx_hang_2026-12-23_014520.dmp`: 40 threads, no exception stream, every sampled context parked in `ntdll`/`win32u` wait routines (one thread waits in `nvoglv32.dll`, the NVIDIA GL driver). Captured stacks are <= ~0x4K each and EBP chains do not reach game code, so the dump cannot name a blocker. It is a watchdog hang capture, not an access violation, and it predates the current skygfx build. Inconclusive by itself.

### Suggested next step

Disable `Renewed120.asi` (or exclude it from the IV-mode vehicle path) and replay. If the `0x5CC3D41D` AV disappears, hypothesis 1 is confirmed; if the silent death persists without Renewed, re-target the investigation at the skygfx IV vehicle pipe with a fresh dump set.
