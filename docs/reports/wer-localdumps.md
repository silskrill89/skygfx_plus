# WER LocalDumps for gta_sa.exe - user-scope registry file

Lane: docs/registry only. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
File written: `tools/set_wer_localdumps.reg` (nothing was applied - the user must choose to import it).

## TL;DR

- One `.reg` file sets `HKCU\Software\Microsoft\Windows\Windows Error Reporting\LocalDumps\gta_sa.exe`
  with `DumpFolder = E:\games\gtasa_skygfx_plus\dumps`, `DumpType = 2` (full), `DumpCount = 20`.
- Per-user scope: no admin, no machine-wide change, and it overrides the stale machine-wide entry
  that currently points at `C:\games\MTA San Andreas 1.6`.
- It only helps for deaths WER actually handles (unhandled AV, fail-fast/`__fastfail`, stack overflow).
  Hangs and kills by another module via `TerminateProcess` still produce no dump.

## What it does

`[HKEY_CURRENT_USER\Software\Microsoft\Windows\Windows Error Reporting\LocalDumps\gta_sa.exe]`

| Value | Type | Data | Meaning |
|---|---|---|---|
| `DumpFolder` | `REG_EXPAND_SZ` | `E:\games\gtasa_skygfx_plus\dumps` | Where WER writes `<image>.<pid>.dmp` |
| `DumpType` | `REG_DWORD` | `2` | Full memory dump (`0` custom, `1` mini, `2` full) |
| `DumpCount` | `REG_DWORD` | `20` | Keep the newest 20 per process, delete older |

The folder must already exist - WER does not create it. Full dumps are large (hundreds of MB up to
the 32-bit address-space limit), so 20 of them can be tens of GB; lower `DumpCount` if disk is tight.

## Why

Two independent dump writers exist, and both have blind spots:

1. **skygfx's own crash handler** (`src/core/crashhandler.cpp`) writes `skygfx_crash_*` / `skygfx_hang_*`
   minidumps and a `[PROBE]` log line. It only sees unhandled SEH exceptions and the hang watchdog.
2. **WER** is the OS path that still runs when the process dies through a route the in-process code
   cannot observe - the "silent turn-off" class documented at `src/core/crashhandler.cpp:345+`:
   fail-fast (`NtRaiseFailFastException`: heap corruption, `/GS`, CFG), `int 29h` `__fastfail`,
   stack overflow, or an unhandled exception after our filter already ran. These vanish with no
   `[CRASH]` line and no skygfx dump; WER is the only writer that sees them.

`crashhandler.cpp` already tries to set up a WER backup itself, but it writes `HKLM` with
`DumpType = 1` (mini) and `DumpMonitored = 1` (`src/core/crashhandler.cpp:302-314`), and that write
is documented to fail silently without admin rights. The machine-wide `gta_sa.exe` key is currently
owned by an unrelated MTA install (`C:\games\MTA San Andreas 1.6`), which is why no dump appears
where we look. The per-user `HKCU` key applies to this user's processes, takes precedence over the
machine-wide settings, and needs no elevation.

This is the same gap the silent vanishes at 15:09 / 17:53 fall into
(`docs/reports/crash-dump-signatures.md` - no dump could be tied to them; the best-supported
explanation was a reset-time hang or a non-SEH termination).

## Apply

- Double-click `tools\set_wer_localdumps.reg` and confirm the merge prompt, **or**
- `reg import tools\set_wer_localdumps.reg`

Then create the target folder once:

```bash
mkdir -p E:/games/gtasa_skygfx_plus/dumps
```

Verify:

```bash
reg query "HKCU\Software\Microsoft\Windows\Windows Error Reporting\LocalDumps\gta_sa.exe"
```

## Revert

Delete the per-user key (WER falls back to the machine-wide settings):

```bash
reg delete "HKCU\Software\Microsoft\Windows\Windows Error Reporting\LocalDumps\gta_sa.exe" /f
```

If nothing else needs the per-user WER dump settings:

```bash
reg delete "HKCU\Software\Microsoft\Windows\Windows Error Reporting\LocalDumps" /f
```

## Where dumps land

`E:\games\gtasa_skygfx_plus\dumps\gta_sa.exe.<pid>.dmp` (one file per WER-handled death, newest 20 kept).
This is separate from the existing dump streams in `E:\games\gtasa_skygfx_plus`:
`skygfx_crash_*.dmp`, `skygfx_hang_*.dmp` (ours) and `EarshotCrash_*.dmp` (another mod's writer).

## What WER will and will not capture

| Death path | WER LocalDumps dump? |
|---|---|
| Unhandled access violation / SEH exception | Yes |
| Fail-fast: heap corruption, `/GS`, CFG, `int 29h` `__fastfail` | Yes |
| Stack overflow | Yes (WER handles `EXCEPTION_STACK_OVERFLOW`) |
| Hang / deadlock | No - only the skygfx hang watchdog dumps those |
| Killed by another module or the OS via `TerminateProcess` | No |
| Clean exit / quit | No |

## Reading the dumps with existing tooling

- **WinDbg / cdb** with the matching PDB. `skygfx.pdb` is deployed at
  `E:\games\gtasa_skygfx_plus\skygfx.pdb`, but it only symbolizes a dump whose `skygfx.asi`
  module identity (PDB GUID + age) matches - see the build-identity table in
  `docs/reports/hang-dump-forensics.md`. Archive the PDB with each deploy.
  Example: `cdb -z gta_sa.exe.1234.dmp -y E:\games\gtasa_skygfx_plus -c ".ecxr; kb; q"`.
- **Inline Python minidump parser** - the method used by `docs/reports/crash-dump-signatures.md`
  and `docs/reports/hang-dump-forensics.md`: read the MDMP header and stream directory
  (ExceptionStream, ModuleList, ThreadList, MemoryList/Memory64List), decode the x86 `CONTEXT`
  (`Eip` at `0xB8`, `Ebp` at `0xB4`, `Esp` at `0xC4`), resolve addresses against the module list,
  and validate frames against the on-disk images. WER dumps are standard full dumps, so the
  stream set is richer than our own writer's.
- **Caveats** from `docs/DEBUG_PROTOCOL.md`: minidump `CONTEXT` offsets are not always reliable -
  cross-check EIP/ESP against the log `REGS` around the death - and skygfx offsets are not
  transferable across builds; re-derive them from the current exe/`skygfx.map`.
- Pair a WER dump with `skygfx_dbg.log` (search the last `[CRASH]`, `[PROBE]`, `[HANG]` lines) and
  the nearest `[RESET]` triplet before trusting any hypothesis; a full dump also lets you inspect
  the NULL global/object that caused a fault, which the minidumps often cannot.
