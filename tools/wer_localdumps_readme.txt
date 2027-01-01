WER LocalDumps for gta_sa.exe  (crash-proofing C4)
==================================================
Files:  tools\wer_localdumps.reg         machine-wide (HKLM) key, DumpType=2, DumpCount=5
        tools\set_wer_localdumps.reg    pre-existing per-user (HKCU) variant, DumpType=2, DumpCount=20

WHY
---
skygfx's own crash handling (src/core/crashhandler.cpp) covers SEH faults
(unhandled filter + VEH), hangs (watchdog) and in-process kills
(NtTerminateProcess / RaiseFailFastException probes). It CANNOT see a fastfail
(int 29h: heap-corruption abort, /GS, CFG), a CRT abort()/terminate, or a kill
issued by another process - in those cases no handler of ours runs at all.
Windows Error Reporting does see most of them; LocalDumps makes WER write a
dump we can open instead of an event log entry we never read.

APPLY  (no build, no game files touched - registry only)
  1. Create the dump folder if it does not exist:
       mkdir "E:\games\gtasa_skygfx_plus\dumps"
     (WER does not create a missing DumpFolder.)
  2. Open an ELEVATED command prompt (Run as administrator) and run, from the
     project root:
       reg import tools\wer_localdumps.reg
     (or double-click the .reg from an admin account and confirm the merge.)
  3. Start the game once more: WER reads the key per process start.
  4. Nothing else to do. Dumps appear as
       E:\games\gtasa_skygfx_plus\dumps\gta_sa.exe.<pid>.dmp

VERIFY
  reg query "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\gta_sa.exe"
  expected: DumpFolder = E:\games\gtasa_skygfx_plus\dumps (REG_EXPAND_SZ)
            DumpType   = 0x2
            DumpCount  = 0x5

REVERT
  reg delete "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\gta_sa.exe" /f

INTERACTIONS ON THIS MACHINE  (read before applying)
----------------------------------------------------
1. The machine-wide key ALREADY EXISTS and points at an unrelated MTA install
   (noted in tools\set_wer_localdumps.reg). Importing wer_localdumps.reg
   OVERWRITES that DumpFolder. If MTA dumps still matter, save the old value
   first:  reg query "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\gta_sa.exe"
2. A per-user key HKCU\Software\Microsoft\Windows\Windows Error Reporting\
   LocalDumps\gta_sa.exe (from tools\set_wer_localdumps.reg) takes PRECEDENCE
   for this user. Its DumpFolder is the same (E:\games\gtasa_skygfx_plus\dumps),
   its DumpType the same (2), but its DumpCount is 20 - so on THIS account the
   effective count is 20, not 5. Both files agree on folder and dump type, so
   importing either (or both) works; the HKCU one alone is enough for this user
   and needs no admin rights.
3. src/core/crashhandler.cpp "crashInstallWerBackup()" (section 4, ~line 362)
   writes HKLM ...\LocalDumps\gta_sa.exe at EVERY launch with
   DumpType=1 (mini) + DumpMonitored=1 - but only if the process has admin
   rights; launched normally it fails on KEY_WRITE and changes nothing.
   Consequence: start the game ELEVATED and the DumpType=2 from this file is
   silently downgraded to mini (stacks only, no heap). If a full dump is
   needed for a specific repro, run the game non-elevated (the normal case) or
   re-import this .reg while the game is closed.
   Follow-up (report-only for this lane): make crashInstallWerBackup respect an
   existing DumpType value instead of overwriting it.

NOT COVERED BY WER
  - Hangs: covered by the skygfx watchdog, not by WER.
  - Kills by another process (TerminateProcess from outside): no dump anywhere;
    the skygfx log's missing [EXIT] line is the discriminator.

Related evidence in skygfx_dbg.log (see docs\reports\crash-proofing.md)
  [Modules] ... base/size/name/path   loaded module map, session start
  [EXIT]    code=... reason=clean     orderly end (atexit marker)
  [PROBE]   NtTerminateProcess/...    in-process kill or fastfail attempt
  [LogVol]  capped ... rotated=1      ring log rotation (16 MB segment)
