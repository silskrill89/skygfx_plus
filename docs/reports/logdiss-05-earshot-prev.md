# Log Dissection LD05 — EarshotReminid_dbg.prev.log

Read-only dissection of the previous crash-handler log rotation.

## File facts

| Fact | Value |
|------|-------|
| Path | `E:\games\gtasa_skygfx_plus\EarshotReminid_dbg.prev.log` |
| Size | 51 525 B (51 KB) |
| Lines | 713 |
| MD5 | `2a87ab4d4ba19fc1a6ccadd9850591fe` |
| Timestamped entries | 103 (102 INFO, 1 WARN) |
| Session header | `[21:33:09.942]` ver check → WARN host exe mismatch → `[21:33:10.017] === earshot_reminid loading ===` |
| Time span | 21:33:09.942 → 21:33:39.244 (~29.3 s) |
| Unique CRASH events | 20 (`CRASH[1]` … `CRASH[20]`) |
| CRASH header occurrences | 125 (20 live + echoed copies inside `--- LAST LOG ENTRIES ---` blocks) |

The whole file is the crash handler re-entering itself: each new CRASH event dumps the previous entries between
`--- LAST LOG ENTRIES ---` / `--- END LOG ENTRIES ---`, so the same event text repeats many times. That is why
125 header occurrences map to only 20 distinct events.

## Session header

```
[21:33:09.942] EshDiag_CheckExeVersion() - ver check: 0x82457C=000094BF, 0x8245BC=8300C9AC (expect 0x94BF)
[21:33:09.987] [WARN] host exe is not SA 1.0 US (0x000094BF/0x8300C9AC, expect 0x94BF) — continuing
[21:33:10.017] EarshotPlugin::EarshotPlugin() - === earshot_reminid loading ===
```

Exe-version check warns (second signature `0x8300C9AC` instead of `0x94BF`) but continues. No crash is tied to it.

## Exception table

| # | Code | Address | Zone | Real fault? | Notes |
|---|------|---------|------|-------------|-------|
| 1–20 | `0x40010006` | `0x7552B702` | HEAP/DLL | **No** | `DBG_PRINTEXCEPTION_C` — OutputDebugString |
| — | other codes | — | — | none | `grep code=0x` yields only `0x40010006` (250 occurrences incl. echoes) |
| — | EXCEPTION lines | — | — | none | 0 matches |

There are no `EXCEPTION`-tagged entries, no access violations (0xC0000005), no stack-overflow (0xC00000FD) and no
`CRASH[n]` with any code other than `0x40010006`. REGS/STACK blocks exist only as part of the 0x40010006 noise
(125 REGS lines, 139 `STACK[0-7]` lines, all echoes included).

## 0x40010006 = noise, not a fault

`0x40010006` is `DBG_PRINTEXCEPTION_C`, the first-chance exception the OS raises for every `OutputDebugString`
call. It is never a crash: the handler intercepts it, logs it, and execution continues. The stack dump is the
classic OutputDebugString parameter layout:

```
STACK[0-7]: 40010006 00000000 00000000 7552B702 00000002 0000003D 60BB8594 BF800000
            code     flags    record   address   nParams   len=0x3D   str ptr    ...
```

`nParams=2`, param0 = string length, param1 = pointer to the debug string. Address `0x7552B702` is inside the
system DLL (ntdll) that implements the raise path, not game or Earshot code. All 20 events have
`EARSHOT SCOPE: (none matched within 0x400)`.

## Newest entry

`CRASH[20]` at `[21:33:39.179]`, code `0x40010006` at `0x7552B702`, REGS
`EAX=0177EFF0 EBX=00000000 ECX=00000002 EDX=00000000 ESI=60BA8E1D EDI=75E09350`, ESP `0177EFF0`.
Last timestamped line in the file: `[21:33:39.244]`.

## Verdict vs current rotation (`EarshotReminid_dbg.log`)

**Same.** After normalising timestamps and hex values, the two files diff to zero:

- Both 51 525 B, 713 lines, 103 timestamped entries, 20 distinct CRASH events (`CRASH[1]`–`CRASH[20]`),
  125 header occurrences, 139 SCOPE lines.
- Both contain only `0x40010006` at the same address `0x7552B702` (same zone HEAP/DLL).
- Time spans are adjacent rotations: prev 21:33:09–21:33:39, current 21:34:16–21:34:37.
- Only differences are timestamps and module-load addresses (e.g. `ESI=60BB8595` vs `60BD8595`), i.e. ASLR
  of the Earshot module between launches.
- Current file MD5 `5272b1f5978393d6aacd936ccd8dd2e0`.

## Bottom line

- **Real faults: 0** in the previous rotation. All 20 CRASH entries are `DBG_PRINTEXCEPTION_C` noise from the
  OutputDebugString path in ntdll.
- The handler is logging every debug-string exception as `CRASH[n]`, which floods the log and rotates it out
  every ~30 s. Filtering `0x40010006` before logging would keep actual faults visible.
- The same signature is present in the current rotation, so nothing new has appeared between the two files.
