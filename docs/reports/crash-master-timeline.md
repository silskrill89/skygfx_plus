# Crash master timeline (consolidated)

Lane: docs. Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-21.
Consolidates `crash-dump-signatures.md`, `crash-location-history.md`, `crash-window-logs.md`,
`shadow-contract-review.md`, `docs/plans/2026-11-09-crash-forensics.md`,
`docs/plans/crash-recon-2026-12-20.md` and `docs/DEBUG_PROTOCOL.md` §9.

Method for the dump rows: every `skygfx_crash_*.dmp` / `EarshotCrash_*.dmp` in
`E:\games\gtasa_skygfx_plus` (147 files, plus `skygfx_dbg_crash.dmp`) was read with a
MINIDUMP parser: ExceptionStream for code + exception address, ModuleListStream for
module+offset, MiscInfo stream for ProcessId. Signature = (`exception code`, `module+offset`).
For rows that a prior report already investigated, the prior verdict is carried; for all
others the signature is from this parse and **the cause is unknown** - these rows are
marked `?` and are not findings. Header timestamps match the file names
(`crash-dump-signatures.md:32-33`).

Legend for the **Fixed?** column:
`A` = 0x7F9A3C family - one instance fixed (`fix-21`, retest confirmed), post-HEAD recurrence **open**;
`B` = 0x465F3F - **open**, CLEO-side attribution;
`G1` = NULL window/media global class (0x746929 / 0x3480DB) - **open**;
`G3` = 0x348E90 runtime-patched site - **open, unproven**;
`-` = closed / not ours; `3P` = third-party module (not skygfx);
`?` = never investigated (no signature analysis on record).

---

## 1. Master timeline

| When | Verdict | Attributed module+offset | Fixed? | Evidence file(s) |
|---|---|---|---|---|
| 2026-10-16 00:09 | AV | `gta_sa.exe+0xA8E49` | ? | `EarshotCrash_2026-10-16_000945.dmp` |
| 2026-10-20 20:12 | AV | `gta_sa.exe+0x3480DB` | G1 | `EarshotCrash_2026-10-20_201210.dmp` |
| 2026-11-09 04:59 | AV | UNMAPPED `0x42480000` - control transfer, caller `gta_sa.exe+0x163289` (`call [eax+0Ch]`, stale pool object) | - | `skygfx_crash_2026-11-09_045917.dmp`, `EarshotCrash_2026-11-09_045917.dmp`; `docs/plans/2026-11-09-crash-forensics.md` |
| 2026-11-09 16:00 | AV | `gta_sa.exe+0xA8E49` | ? | `skygfx_crash_2026-11-09_160006.dmp`, `EarshotCrash_2026-11-09_160006.dmp` |
| 2026-11-15 05:48 | AV | `gta_sa.exe+0x86DDF` | ? | `EarshotCrash_2026-11-15_054828.dmp` |
| 2026-11-15 05:52 | AV | `gta_sa.exe+0x86DDF` | ? | `EarshotCrash_2026-11-15_055204.dmp` |
| 2026-11-15 06:04 | AV | `gta_sa.exe+0x86DDF` | ? | `skygfx_crash_2026-11-15_060408.dmp`, `EarshotCrash_2026-11-15_060408.dmp` |
| 2026-11-15 06:15 | AV | `gta_sa.exe+0xC5448` | ? | `skygfx_crash_2026-11-15_061506.dmp`, `EarshotCrash_2026-11-15_061506.dmp` |
| 2026-11-15 06:30 | AV | `gta_sa.exe+0x3480DB` | G1 | `skygfx_crash_2026-11-15_063018.dmp`, `EarshotCrash_2026-11-15_063019.dmp` |
| 2026-11-15 22:43 | AV | `gta_sa.exe+0xC5448` | ? | `EarshotCrash_2026-11-15_224330.dmp` |
| 2026-11-15 23:48 | AV | `gta_sa.exe+0x1D95CE` | ? | `EarshotCrash_2026-11-15_234853.dmp` |
| 2026-11-15 23:51 | AV | `gta_sa.exe+0x1D95CE` | ? | `EarshotCrash_2026-11-15_235138.dmp` |
| 2026-11-16 00:01 | AV | `gta_sa.exe+0x1D95CE` | ? | `EarshotCrash_2026-11-16_000148.dmp` |
| 2026-11-16 00:45 | AV | `gta_sa.exe+0x1D97E6` | ? | `skygfx_crash_2026-11-16_004550.dmp`, `EarshotCrash_2026-11-16_004550.dmp` |
| 2026-11-16 01:07 | AV | `gta_sa.exe+0x3480DB` | G1 | `skygfx_crash_2026-11-16_010759.dmp` |
| 2026-11-16 01:08 | AV | `gta_sa.exe+0x3480DB` | G1 | `EarshotCrash_2026-11-16_010800.dmp` |
| 2026-11-16 01:38 | AV | `gta_sa.exe+0x3480DB` | G1 | `skygfx_crash_2026-11-16_013808.dmp`, `EarshotCrash_2026-11-16_013808.dmp` |
| 2026-11-16 01:42 | AV | `gta_sa.exe+0x3480DB` | G1 | `skygfx_crash_2026-11-16_014224.dmp`, `EarshotCrash_2026-11-16_014224.dmp` |
| 2026-11-16 01:45 | AV | `gta_sa.exe+0x3480DB` | G1 | `skygfx_crash_2026-11-16_014548.dmp`, `EarshotCrash_2026-11-16_014548.dmp` |
| 2026-11-16 22:03 | AV | `gta_sa.exe+0xA8E49` | ? | `skygfx_crash_2026-11-16_220331.dmp`, `EarshotCrash_2026-11-16_220331.dmp` |
| 2026-11-17 00:33 | AV | `gta_sa.exe+0x1D97E6` | ? | `skygfx_crash_2026-11-17_003328.dmp`, `EarshotCrash_2026-11-17_003329.dmp` |
| 2026-11-17 02:20 | AV | `gta_sa.exe+0x1D97E6` | ? | `skygfx_crash_2026-11-17_022059.dmp` |
| 2026-11-17 02:21 | AV | `gta_sa.exe+0x1D97E6` | ? | `EarshotCrash_2026-11-17_022100.dmp` |
| 2026-11-17 08:38 | AV | `gta_sa.exe+0x1D97E6` | ? | `skygfx_crash_2026-11-17_083851.dmp`, `EarshotCrash_2026-11-17_083851.dmp` |
| 2026-11-25 01:05 | AV | `gta_sa.exe+0x1D97E6` | ? | `skygfx_crash_2026-11-25_010513.dmp`, `EarshotCrash_2026-11-25_010513.dmp` |
| 2026-11-25 02:43 | AV | `gta_sa.exe+0x1D97E6` | ? | `skygfx_crash_2026-11-25_024307.dmp`, `EarshotCrash_2026-11-25_024308.dmp` |
| 2026-11-25 12:08 | AV | `gta_sa.exe+0x1D97E6` | ? | `skygfx_crash_2026-11-25_120822.dmp`, `EarshotCrash_2026-11-25_120823.dmp` |
| 2026-11-25 14:56 | AV | `gta_sa.exe+0x1D97E6` | ? | `skygfx_crash_2026-11-25_145608.dmp`, `EarshotCrash_2026-11-25_145608.dmp` |
| 2026-11-26 22:54 | AV | `gta_sa.exe+0x410CB2` | ? | `skygfx_crash_2026-11-26_225401.dmp`, `EarshotCrash_2026-11-26_225401.dmp` |
| 2026-11-27 11:45 | AV | `ntdll.dll+0x27517` | 3P | `skygfx_crash_2026-11-27_114506.dmp`, `EarshotCrash_2026-11-27_114506.dmp` |
| 2026-11-28 03:43 | AV | `gta_sa.exe+0x410CD6` | ? | `skygfx_crash_2026-11-28_034304.dmp`, `EarshotCrash_2026-11-28_034305.dmp` |
| 2026-11-28 05:25 | AV | `gta_sa.exe+0x34E190` | ? | `skygfx_crash_2026-11-28_052500.dmp`, `EarshotCrash_2026-11-28_052501.dmp` |
| 2026-11-28 05:35 | AV | `gta_sa.exe+0x401D58` | ? | `skygfx_crash_2026-11-28_053542.dmp`, `EarshotCrash_2026-11-28_053543.dmp` |
| 2026-11-28 06:11 | AV | `gta_sa.exe+0xA8E49` | ? | `skygfx_crash_2026-11-28_061124.dmp`, `EarshotCrash_2026-11-28_061124.dmp` |
| 2026-11-28 06:32 | AV | `gta_sa.exe+0xA8E49` | ? | `skygfx_crash_2026-11-28_063258.dmp`, `EarshotCrash_2026-11-28_063259.dmp` |
| 2026-11-28 07:03 | AV | `gta_sa.exe+0xA981E` | ? | `skygfx_crash_2026-11-28_070326.dmp`, `EarshotCrash_2026-11-28_070327.dmp` |
| 2026-11-28 07:12 | AV | `gta_sa.exe+0xA981E` | ? | `skygfx_crash_2026-11-28_071240.dmp`, `EarshotCrash_2026-11-28_071241.dmp` |
| 2026-11-28 07:40 | AV | `gta_sa.exe+0x34E190` | ? | `skygfx_crash_2026-11-28_074047.dmp`, `EarshotCrash_2026-11-28_074047.dmp` |
| 2026-11-28 07:53 | AV | `gta_sa.exe+0x3480DB` | G1 | `skygfx_crash_2026-11-28_075307.dmp`, `EarshotCrash_2026-11-28_075307.dmp` |
| 2026-11-28 08:03 | AV | `gta_sa.exe+0x3480DB` | G1 | `skygfx_crash_2026-11-28_080336.dmp`, `EarshotCrash_2026-11-28_080337.dmp` |
| 2026-11-28 09:44 | AV x2 (2 processes) | `gta_sa.exe+0x3480DB` + `modloader.asi+0x9CE3` | G1 / 3P | `skygfx_crash_2026-11-28_094434.dmp`, `skygfx_crash_2026-11-28_094444.dmp`, `EarshotCrash_2026-11-28_094435.dmp`, `EarshotCrash_2026-11-28_094444.dmp` |
| 2026-11-28 09:48 | AV | `gta_sa.exe+0x34E190` | ? | `skygfx_crash_2026-11-28_094819.dmp`, `EarshotCrash_2026-11-28_094819.dmp` |
| 2026-11-28 10:05 | AV x2 (2 processes) | `gta_sa.exe+0x3480DB` + `ntdll.dll+0x46095` | G1 / 3P | `skygfx_crash_2026-11-28_100503.dmp`, `skygfx_crash_2026-11-28_100521.dmp`, `EarshotCrash_2026-11-28_100505.dmp`, `EarshotCrash_2026-11-28_100522.dmp` |
| 2026-11-28 10:09 | AV | `gta_sa.exe+0x34E190` | ? | `skygfx_crash_2026-11-28_100955.dmp`, `EarshotCrash_2026-11-28_100956.dmp` |
| 2026-12-04 13:21 | AV | `ntdll.dll+0x400D5` | 3P | `skygfx_crash_2026-12-04_132129.dmp`, `EarshotCrash_2026-12-04_132129.dmp` |
| 2026-12-04 13:28 | AV | `VertexPhysics.asi+0x3EBB06` | 3P | `skygfx_crash_2026-12-04_132813.dmp`, `EarshotCrash_2026-12-04_132813.dmp` |
| 2026-12-04 13:59 | AV | `gta_sa.exe+0x65F3F` | B | `skygfx_crash_2026-12-04_135916.dmp`, `EarshotCrash_2026-12-04_135916.dmp` |
| 2026-12-04 14:00 | AV | `gta_sa.exe+0x65F3F` | B | `skygfx_crash_2026-12-04_140009.dmp`, `EarshotCrash_2026-12-04_140009.dmp` |
| 2026-12-04 14:32 | AV | `gta_sa.exe+0x34E190` | ? | `skygfx_crash_2026-12-04_143213.dmp`, `EarshotCrash_2026-12-04_143214.dmp` |
| 2026-12-05 09:52 | AV | `gta_sa.exe+0x34E190` | ? | `skygfx_crash_2026-12-05_095214.dmp`, `EarshotCrash_2026-12-05_095215.dmp` |
| 2026-12-05 11:50 | AV | `gta_sa.exe+0xA981E` | ? | `skygfx_crash_2026-12-05_115052.dmp`, `EarshotCrash_2026-12-05_115052.dmp` |
| 2026-12-05 17:02 | AV | `gta_sa.exe+0x34E190` | ? | `skygfx_crash_2026-12-05_170251.dmp`, `EarshotCrash_2026-12-05_170251.dmp` |
| 2026-12-05 19:15 | AV | `gta_sa.exe+0x3F9A3C` | A | `skygfx_crash_2026-12-05_191549.dmp`, `EarshotCrash_2026-12-05_191550.dmp`; `docs/plans/crash-recon-2026-12-20.md:41-51` |
| 2026-12-05 20:02 | AV | `gta_sa.exe+0x3F9A3C` | A | `skygfx_crash_2026-12-05_200209.dmp`, `EarshotCrash_2026-12-05_200209.dmp`; `crash-recon-2026-12-20.md:41-51` |
| 2026-12-05 20:58 | AV | `gta_sa.exe+0x34E190` | ? | `skygfx_crash_2026-12-05_205846.dmp`, `EarshotCrash_2026-12-05_205846.dmp` |
| 2026-12-05 21:08 | AV | `gta_sa.exe+0x346929` | G1 | `skygfx_crash_2026-12-05_210844.dmp`, `EarshotCrash_2026-12-05_210845.dmp` |
| 2026-12-05 21:09 | AV | `ntdll.dll+0x8EF03` | 3P | `skygfx_crash_2026-12-05_210941.dmp`, `EarshotCrash_2026-12-05_210941.dmp` |
| 2026-12-06 15:56 | AV | `gta_sa.exe+0x34E19C` | ? | `skygfx_crash_2026-12-06_155658.dmp`, `EarshotCrash_2026-12-06_155658.dmp` |
| 2026-12-10 03:14 | AV | `gta_sa.exe+0xA8E49` | ? | `skygfx_crash_2026-12-10_031452.dmp`, `EarshotCrash_2026-12-10_031452.dmp` |
| 2026-12-18 01:45 | AV | `gta_sa.exe+0x65F3F` | B | `skygfx_crash_2026-12-18_014501.dmp`, `EarshotCrash_2026-12-18_014501.dmp` |
| 2026-12-18 04:29 | AV | `gta_sa.exe+0x3F9A3C` | A | `skygfx_crash_2026-12-18_042912.dmp`, `EarshotCrash_2026-12-18_042912.dmp`; `crash-recon-2026-12-20.md:41-51` |
| 2026-12-19 22:53 | AV | `gta_sa.exe+0x3F9A3C` | A | `skygfx_crash_2026-12-19_225310.dmp`, `EarshotCrash_2026-12-19_225310.dmp`; `crash-recon-2026-12-20.md:41-51` |
| 2026-12-19 23:07 | AV | `gta_sa.exe+0x3F9A3C` | A | `skygfx_crash_2026-12-19_230703.dmp`, `EarshotCrash_2026-12-19_230703.dmp`; `crash-recon-2026-12-20.md:41-51` |
| 2026-12-19 23:17 | AV | `gta_sa.exe+0x3F9A3C` | A | `skygfx_crash_2026-12-19_231707.dmp`, `EarshotCrash_2026-12-19_231708.dmp`; `crash-recon-2026-12-20.md:41-51` |
| 2026-12-20 06:32 | AV | `modloader.asi+0x9CE3` | 3P | `skygfx_crash_2026-12-20_063227.dmp`, `EarshotCrash_2026-12-20_063228.dmp` |
| 2026-12-20 07:03 | AV | `modloader.asi+0x9CE3` | 3P | `skygfx_crash_2026-12-20_070354.dmp`, `EarshotCrash_2026-12-20_070354.dmp` |
| 2026-12-20 07:04 | AV | `gta_sa.exe+0x3480DB` | G1 | `skygfx_crash_2026-12-20_070410.dmp`, `EarshotCrash_2026-12-20_070410.dmp` |
| 2026-12-20 18:57 | AV | `gta_sa.exe+0x3F9A3C` | A | `skygfx_crash_2026-12-20_185712.dmp`, `EarshotCrash_2026-12-20_185712.dmp` |
| 2026-12-20 19:10 | AV | `gta_sa.exe+0x3F9A3C` | A | `skygfx_crash_2026-12-20_191035.dmp`, `EarshotCrash_2026-12-20_191035.dmp` |
| 2026-12-20 22:38 | AV | `gta_sa.exe+0x306AE0` | ? | `skygfx_crash_2026-12-20_223850.dmp`, `EarshotCrash_2026-12-20_223850.dmp` |
| 2026-12-20 22:56 | AV | `gta_sa.exe+0x306AE0` | ? | `skygfx_crash_2026-12-20_225634.dmp`, `EarshotCrash_2026-12-20_225634.dmp` |
| 2026-12-20 23:19 | AV | `gta_sa.exe+0x306AE0` | ? | `skygfx_crash_2026-12-20_231910.dmp`, `EarshotCrash_2026-12-20_231910.dmp` |
| 2026-12-20 23:50 | AV | `gta_sa.exe+0x1D95CE` | ? | `skygfx_crash_2026-12-20_235053.dmp`, `EarshotCrash_2026-12-20_235053.dmp` |
| 2026-12-21 01:09 | AV | `gta_sa.exe+0x348E90` - READ @ 0xFFFFFFFF, EAX=EIP, site runtime-patched, `skygfx.asi` frames below | G3 | `skygfx_crash_2026-12-21_010953.dmp`, `EarshotCrash_2026-12-21_010953.dmp`; `crash-dump-signatures.md:81-94` |
| 2026-12-21 14:12 | AV x2 (2 processes) | `modloader.asi+0x9CE3` (14:12:00) + `gta_sa.exe+0x3480DB` (14:12:13) | 3P / G1 | `skygfx_crash_2026-12-21_141200.dmp`, `skygfx_crash_2026-12-21_141213.dmp`, `EarshotCrash_2026-12-21_141200.dmp`, `EarshotCrash_2026-12-21_141213.dmp`; `crash-dump-signatures.md:24-29` |
| 2026-12-21 15:06 | AV | `gta_sa.exe+0x346929` - READ @ 0x0, `[0xC17054]` (main-window HWND) NULL | G1 | `skygfx_crash_2026-12-21_150626.dmp`, `EarshotCrash_2026-12-21_150628.dmp`; `crash-dump-signatures.md:26`; `crash-window-logs.md:108-127` |
| 2026-12-21 15:09:23.786 | **silent vanish** | none - no dump, no surviving log | n/a | HUD capture `gta_sa_u5O5pt7Zku.jpg`; `crash-location-history.md:15`; `crash-window-logs.md:19-21` |
| 2026-12-21 17:53:23.546 | **silent vanish** (suspected reset-time hang / kill - unproven) | none - no dump, no `[HANG]`; DXVK log ends mid `ResetSwapChain`, skygfx log ends mid-frame | n/a | HUD capture `gta_sa_S8TTCmJUnh.jpg`; `crash-dump-signatures.md:106-171`; `crash-window-logs.md:25-104` |
| undated (`skygfx_dbg_crash.dmp`) | AV | `gta_sa.exe+0x3F39FB` (RW D3D9 region) | ? | `skygfx_dbg_crash.dmp`; log line `skygfx_CURRENT_BACKUP_dbg.log:134` (no date in log; file mtime 2026-07-21) |
| undated (`skygfx_dbg.crash` receipt) | AV | UNMAPPED `0x04CD4769` | ? | `skygfx_dbg.crash` (Code 0xC0000005, Time 44408328; log it pointed at has been overwritten) |

No hang event has any receipt: no `[HANG]` line and no `skygfx_hang_*.dmp` exists
(`crash-window-logs.md:76-78`).

---

## 2. Signature rollup (147 dumps, 25 signatures)

Counts are dump files, not events; a `skygfx_crash_*` + `EarshotCrash_*` pair is one crash
written by two handlers (`crash-dump-signatures.md:184-185`; confirmed: the pair shares one
ProcessId in 61 of 64 paired events).

| Signature | Dumps | Events | First - last | Status |
|---|---|---|---|---|
| `gta_sa.exe+0x3480DB` (`[0xC920D8]` pvMediaControl NULL deref) | 23 | 13 | 2026-10-20 - 2026-12-21 | G1, open; guard in source `main.cpp:5842` |
| `gta_sa.exe+0x1D97E6` | 16 | 9 | 2026-11-16 - 2026-11-25 | ? |
| `gta_sa.exe+0x34E190` | 16 | 8 | 2026-11-28 - 2026-12-05 | ? |
| `gta_sa.exe+0x3F9A3C` (signature A, RW `RwD3D9RasterShowRaster`) | 16 | 8 | 2026-12-05 - 2026-12-20 | A, recurrence open |
| `gta_sa.exe+0xA8E49` | 11 | 6 | 2026-10-16 - 2026-12-10 | ? |
| `modloader.asi+0x9CE3` | 8 | 4 | 2026-11-28 - 2026-12-21 | 3P |
| `gta_sa.exe+0xA981E` | 6 | 3 | 2026-11-28 - 2026-12-05 | ? |
| `gta_sa.exe+0x65F3F` (signature B, script `SET_VAR_INT` WRITE@0) | 6 | 3 | 2026-12-04 - 2026-12-18 | B, open |
| `gta_sa.exe+0x306AE0` | 6 | 3 | 2026-12-20 | ? |
| `gta_sa.exe+0x1D95CE` | 5 | 4 | 2026-11-15 - 2026-12-20 | ? |
| `gta_sa.exe+0x86DDF` | 4 | 3 | 2026-11-15 | ? |
| `gta_sa.exe+0x346929` (`[0xC17054]` HWND NULL) | 4 | 2 | 2026-12-05 - 2026-12-21 | G1, open |
| `gta_sa.exe+0xC5448` | 3 | 2 | 2026-11-15 | ? |
| UNMAPPED `0x42480000` (control transfer via `gta_sa.exe+0x163289`) | 2 | 1 | 2026-11-09 | -, not ours on current evidence |
| `gta_sa.exe+0x410CB2` | 2 | 1 | 2026-11-26 | ? |
| `ntdll.dll+0x27517` | 2 | 1 | 2026-11-27 | 3P |
| `gta_sa.exe+0x410CD6` | 2 | 1 | 2026-11-28 | ? |
| `gta_sa.exe+0x401D58` | 2 | 1 | 2026-11-28 | ? |
| `ntdll.dll+0x46095` | 2 | 1 | 2026-11-28 | 3P |
| `ntdll.dll+0x400D5` | 2 | 1 | 2026-12-04 | 3P |
| `VertexPhysics.asi+0x3EBB06` | 2 | 1 | 2026-12-04 | 3P |
| `ntdll.dll+0x8EF03` | 2 | 1 | 2026-12-05 | 3P |
| `gta_sa.exe+0x34E19C` | 2 | 1 | 2026-12-06 | ? |
| `gta_sa.exe+0x348E90` (runtime-patched site) | 2 | 1 | 2026-12-21 | G3, open/unproven |
| `gta_sa.exe+0x3F39FB` | 1 | 1 | undated | ? |

---

## 3. Consolidation findings (from re-reading the dumps)

These are derived from the dump files themselves in this lane, not from a prior report:

- **Process identity per event.** MINIDUMP_MISC_INFO ProcessId shows that all paired
  `skygfx_crash_*` / `EarshotCrash_*` dumps at the same timestamp come from one process,
  except three events with two processes each: 2026-11-28 09:44, 2026-11-28 10:05 and
  2026-12-21 14:12. This settles the caveat in `crash-dump-signatures.md:186-188`:
  **141200 and 141213 are two different process instances** (pid 6096 vs 2036, process
  create time 15 s apart), not two threads of one dying process.
- **Signature A has 8 events, not 6.** `crash-recon-2026-12-20.md:41-51` lists 6; the dumps
  add 2026-12-20 18:57 and 19:10 (both `skygfx_crash_2026-12-20_185712.dmp` /
  `_191035.dmp` + Earshot pairs), written after that report.
- **The 0x3480DB class is the oldest recurring family** (first at 2026-10-20 20:12, 23
  dumps over 13 events), older than the 0x7F9A3C family (first 2026-12-05).
- **Older dumps are missing.** `2026-11-09-crash-forensics.md:158-175` records Oct 21 (x2),
  Oct 26, Oct 31 (x2) and Nov 1 events that no longer exist in the game dir; the timeline
  above therefore starts at 2026-10-16 and is not the full history.

---

## 4. Closed / characterised items

- **0x7F9A3C at the loading→game transition - fixed.** Root-caused and fixed (`fix-21`),
  user retest confirmed no crash (`crash-location-history.md:29-34`). It is not
  location-specific; the post-HEAD 0x7F9A3C recurrence (2026-12-18 onward) is a separate,
  still-open instance (`MASTER-TODO.md:33`).
- **0x42480000 (2026-11-09 04:59) - not ours on current evidence.** `EIP == fault address`,
  a control transfer into a float that ships inside `gta_sa.exe`; the defect is a stale pool
  object's vptr one level up, executing frame is game code, no `skygfx.asi` frame in
  `ESP..ESP+0x300` (`2026-11-09-crash-forensics.md:9-18,69-116`).
- **`modloader.asi+0x9CE3` - third-party.** modloader-internal stack, unrelated to the
  render/device path (`crash-dump-signatures.md:74-79`).
- **`CRASH[n] code=0x40010006` in `EarshotReminid_dbg.prev.log` - noise.** DBG_PRINTEXCEPTION_C
  from OutputDebugString at `ntdll 0x7552B702`, not a fault (`DEBUG_PROTOCOL.md:9`;
  `crash-window-logs.md:28-32`).

---

## 5. Open questions and the exact next test for each

| # | Open question | Exact next test | Source |
|---|---|---|---|
| 1 | **Signature A (0x7F9A3C): does `Reset` fail because a live `D3DPOOL_DEFAULT` resource is still alive?** | The `[RESET]` instrumentation lived in the depthhook Reset vtable hook, which was removed 2026-12-20. Re-instrument `hook_Reset` (HRESULT + TestCooperativeLevel + alive DEFAULT-pool pointers) in a non-deferred module, reproduce via alt-tab/resolution change, then `grep -n "\[RESET\]" "E:/games/gtasa_skygfx_plus/skygfx_dbg.log" \| tail -40`; a non-zero `post: hr=` or non-NULL `pre-call alive:` answers it. In parallel: `grep -in "reset\|losable\|DEVICE_LOST\|OUTOFVIDEOMEMORY" "E:/games/gtasa_skygfx_plus/gta_sa_d3d9.log" \| tail -60`. | `crash-recon-2026-12-20.md:53-106`; `MASTER-TODO.md:80`; `backlog-100.md:178,183` |
| 2 | **Signature B (0x465F3F): is it purely CLEO/script-side?** | `grep -rn "RegisterOpcode\|CLEO" src \| head` (expect no registration), then reproduce the same save with the CLEO script set disabled and compare. | `crash-recon-2026-12-20.md:108-117` |
| 3 | **15:09 / 17:53 silent vanishes: hang/kill, fail-fast, or a fault outside the handlers?** | Relaunch with `DXVK_LOG_LEVEL=debug` and the hang watchdog on, replay the airport-interior path, then check for a `skygfx_hang_*.dmp` and `grep -n "\[HANG\]\|\[PROBE\] TERM\|FASTFAIL" "E:/games/gtasa_skygfx_plus/skygfx_dbg.log"`. Confirm the handler coverage of the no-dump categories in `src/core/crashhandler.cpp:322-332`. | `crash-dump-signatures.md:149-171`; `crash-window-logs.md:76-96,143-149` |
| 4 | **G1: why are `[0xC17054]` (HWND) and `[0xC920D8]` (pvMediaControl) NULL?** | Install the media-control guard (`main.cpp:5842`) in a build that actually ships it, log the HWND global on WndProc entry, and reproduce the exit/alt-tab path. Bisect without CLEO/SilentPatch, whose frames appear under the 15:06/14:12 dumps. | `crash-window-logs.md:98-104,120-127`; `crash-dump-signatures.md:54-73`; `main.cpp:5798-5855` |
| 5 | **G3 (0x348E90): which hook patched that code site?** | In a live session, dump 32 bytes at `0x748E80` and diff against the on-disk `gta_sa.exe`; list installed hooks whose ranges cover the site. | `crash-dump-signatures.md:81-94` |
| 6 | **Unanalysed recurring families (0x1D97E6, 0x34E190, 0xA8E49, 0x306AE0, ...): one regression each, or different causes?** | Run the `crash-dump-signatures.md` method (ExceptionStream + ModuleListStream + ESP-up stack scan) on one representative dump of each family and compare module lists/build sizes. | this file §2; `crash-dump-signatures.md:13-18` |
| 7 | **Shadow contract: does enabling `shadowContractEnable=1` crash or lose shadows?** | The §8 test plan in `shadow-contract-review.md:244-280` (runs A / B / B2; log filters `ShadowContract\|state_\|ShadowState`; abort on `shadowcontract_*_fault`). No crash has been demonstrated with it on - the review is risk, not proof. | `shadow-contract-review.md:20-38,82-97,224-280` |
| 8 | **0x04CD4769 (`skygfx_dbg.crash`) and 0x3F39FB (`skygfx_dbg_crash.dmp`): what were they?** | Not recoverable from the current logs (both receipts are older than every surviving log rotation); treat as unproven unless a matching PDB-era build is rebuilt. | this file §1; `crash-window-logs.md:7-21` |

---

## 6. Gaps

- 15:09 has **no log at all**: `skygfx_dbg.log` was truncated by the 17:50 session and its
  `.prev` rotation is from 16:36 (`crash-window-logs.md:19-21`).
- The 17:53 window has logs but **no exception record, no `[HANG]`, no dump**; the crash
  handler and hang watchdog were both silent (`crash-window-logs.md:76-78,98-104`).
- Only a minority of the 25 signatures has ever been investigated; the rest are inventory
  rows with a parsed fault address and nothing else.

## 7. Sources

- `docs/reports/crash-dump-signatures.md` (4 dumps of 2026-12-21, grouped G1/G2/G3, silent-vanish comparison)
- `docs/reports/crash-location-history.md` (airport/alley scene history, `fix-21` closure)
- `docs/reports/crash-window-logs.md` (log inventory for the 15:09 / 17:53 windows, 15:06 dump pair)
- `docs/reports/shadow-contract-review.md` (crash-risk surface of the shadow contract)
- `docs/plans/2026-11-09-crash-forensics.md` (0x42480000 forensics)
- `docs/plans/crash-recon-2026-12-20.md` (signature A and B evidence chains)
- `docs/DEBUG_PROTOCOL.md` §9, `docs/MASTER-TODO.md:33-35,80`
- Dump files in `E:\games\gtasa_skygfx_plus` (147 MDMP + `skygfx_dbg_crash.dmp`), `skygfx_dbg.crash`,
  `skygfx_CURRENT_BACKUP_dbg.log`, `EarshotReminid_dbg.prev.log`

---

## Log-dissection wave 2026-12-21 (runs A/B/C)

Append-only consolidation of the `logdiss-*` reports. No rows were added to §1: none of the
three runs produced a dump (`logdiss-10-deaths.md:10-15`). Run letters follow
`logdiss-09-correlation.md:67-71`; the archive filename is the rotation time, not the run start
(`logdiss-09-correlation.md:9-12,47-51`).

| Run | skygfx window | pid | dllModule | Source |
|---|---|---|---|---|
| A (undated, no `[SESSION]` header) | 17:50:50.488 - 17:53:23.626 | - | `0x5D650000` | `logdiss-09-correlation.md:25,69`; `logdiss-10-deaths.md:27` |
| B | 21:33:14.363 - 21:33:56.353 | 13484 | `0x5F030000` | `logdiss-09-correlation.md:26,70` |
| C (last) | 21:34:18.282 - 21:34:53.699 | 28708 | `0x5F130000` | `logdiss-09-correlation.md:27,71` |

- **2026-12-21 - runs A, B and C all ended abruptly.** No `DLL_PROCESS_DETACH` block, no
  `[PROBE] TERM`, no `[HANG]`, no dump newer than 15:06. An outside kill at ~21:34:53.7 is the
  one explanation that fits all three facts; a fail-fast death is the alternative (its hook is
  not installed - `TERM only`). Source: `logdiss-09-correlation.md:9-19,143-185`;
  `logdiss-10-deaths.md:8-15,35-46`. Status: **open** (no receipt proves which path).
- **2026-12-21 - Earshot `CRASH[1..20]` lines are not crashes.** All 250 `code=` occurrences
  are `DBG_PRINTEXCEPTION_C` (`0x40010006` at `0x7552B702`, `kernelbase!OutputDebugString`),
  first-chance and non-fatal, 20 per run in both B and C; no `0xC0000005`, no dump, and the
  game kept rendering 16-17 s after the last burst. Source: `logdiss-09-correlation.md:13-16,129-141`;
  `logdiss-04-earshot-dbg.md:33`. Status: **cleared** (noise, not a fault).
- **2026-12-21 - the trailing `[PROBE]` line in each archive belongs to the NEXT run.**
  `probe-install` is written at CRT init before DllMain rotates the log; caller RVA `0x16FB1C`
  under both ASLR bases (`0x5F19FB1C` - B, `0x5F29FB1C` - C) proves it. It is not the archive's
  end marker. Source: `logdiss-09-correlation.md:53-65,191`; `logdiss-10-deaths.md:66-90`;
  `logdiss-02-run213418.md:52-63`; `logdiss-03-run213314.md:31`. Status: **cleared**.
- **2026-12-21 - shadow contract installed but never entered.** `[SV-SUM] sessOff=1 entered=0`
  on every frame (945/945 in B, 1,370 in C, 1,787 in A); the gate reads `cfg=1 active=0 auto=0
  latch=-1` while `s_mode` stayed `SHADOW_MODE_LEGACY`; site `0x53E0C3` is owned by
  SilentPatchSA at runtime, so only 3/4 sites hooked. The INI->`Shadows_Configure` wiring was a
  TODO at run time. Source: `logdiss-01-live.md:103-121`; `logdiss-02-run213418.md:102-103`;
  `logdiss-03-run213314.md:68-73`. Status: **fixed** for the wiring (`Shadows_ConfigureFromIni`,
  `src/render/shadows.cpp:515-539`), **open** for the runtime proof (re-run needed to see `applied=1`).
- **2026-12-21 - `IDR_TONEMAPLUT` (269) is requested but never built.** `makePS(269):
  FindResource FAILED` at the first real frame; `s_fx.tonemapLUT` stays NULL and that pass
  silently no-ops. `resources/resource.h:166` still declares 269 reserved and `resource.rc` has
  no entry. Source: `logdiss-01-live.md:123-133`; `logdiss-02-run213418.md:101`;
  `logdiss-03-run213314.md:73-75`. Status: **open**.
- **2026-12-21 - driver projection desync / ortho projection leak, repaired per draw.** The
  device carried a 2D/ortho near window (`0.05/10` or `0.0032/6.33`) that did not belong to the
  active 3D camera; skygfx repairs it before drawing (4 `[WVP]` receipts in C, one with
  `cam=NULL` and `n=-1 f=-1`). Which module leaves it is unknown. Source:
  `logdiss-01-live.md:135-147`; `logdiss-03-run213314.md:30,85,112`. Status: **probed**
  (repair works; leak source open).
- **2026-12-21 - SMAA temporal pass never runs.** `velocityTex=00000000` and `[SMAA] Pass3
  skipped: motion vectors unavailable` on every sampled frame; SMAA is spatial-only. The
  `[SMAA-DIAG]` "1920x1080" is the camera size printed beside the 2048x2048 front-buffer
  pointer, not the raster's size. Source: `logdiss-01-live.md:149-160,225`. Status: **open**.
- **2026-12-21 - night ambient is genuinely 0.** Raw timecycle ambient is `(0.000,0.000,0.000)`
  at 21:34; the 0.202/0.25 values the shaders see come entirely from the mod's floor, and all
  8,477 `[BldBlack]` receipts show `c24=-` (never uploaded). Any path that misses the floor has
  nothing left for baked-prelight assets. Source: `logdiss-01-live.md:162-176`. Status: **probed**.
- **2026-12-21 - 2,568 building draws with no texture raster.** `[BldBlack]` `tex='(none)'
  ras=00000000 d3d=00000000`; not yet proof that stage 0 is empty (the receipt prints the
  material raster, and `bldTexBindsNull` may accept the white fallback). Source:
  `logdiss-01-live.md:162-176` (line 168). Status: **open** (needs a bound-texture receipt).
- **2026-12-21 - 3,721 interior draws with no shader bound.** `pipe=interior` with both
  `vs=00000000` and `ps=00000000` - those draws run on whatever shader the device still had.
  Source: `logdiss-01-live.md:168,173`. Status: **open**.
- **2026-12-21 - RESET receipts: release order verified correct; still-bound probe added.**
  `OnDeviceReset()` releases all DEFAULT-pool resources before the original `Reset` in
  `PostFX_DeviceResetHook`; a read-only probe now logs `tex0-7/rt0/ds` still bound immediately
  before Reset (probe references released, nothing unbound), so a live binding that keeps a
  device reference shows up in the log. Source: `src/render/postfx.cpp` Reset hook (stillbound
  receipt `:5416-5418`); `docs/DEBUG_PROTOCOL.md:35,99`. Status: **probed** (no dedicated
  `logdiss-*` report; the next Reset log carries the receipt).

No new dump signature, no `[HANG]` and no clean-exit baseline came out of this wave. The next
discriminating test for the abrupt endings is still §5 row 3: relaunch with the hang watchdog
and `DXVK_LOG_LEVEL=debug` (`logdiss-09-correlation.md:143-185`).
