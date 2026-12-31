# logdiss-04 — EarshotReminid_dbg.log

## File facts

| Item | Value |
|------|-------|
| Path | `E:\games\gtasa_skygfx_plus\EarshotReminid_dbg.log` |
| Size / lines | 29 KB / 713 lines (read in full) |
| Producer | `EshCrashHandler.cpp` (Earshot crash handler, earshot_reminid / Premake-Reminid mod) |
| Date | none logged — time-of-day timestamps only |
| Time span | `21:34:16.139` (first line) → `21:34:37.531` (last line) ≈ 21.4 s |
| Session header | L1–L3: exe-version check, then `=== earshot_reminid loading ===` |

Header detail (L1–L2):
```
ver check: 0x82457C=000094BF, 0x8245BC=8300C9AC (expect 0x94BF)
host exe is not SA 1.0 US (0x000094BF/0x8300C9AC, expect 0x94BF) — continuing
```
The handler says the host exe does not match its SA 1.0 US signature but continues anyway.

Log structure: for each event the handler prints a `CRASH[n]` block, then a `--- LAST LOG ENTRIES ---` dump of the tail (newest ~7 entries) of its own log. That re-print makes every entry appear up to 7 times: **125 `CRASH[` lines total for 20 distinct events** (CRASH[1] ×7 … CRASH[15] ×7, CRASH[16] ×6, [17] ×5, [18] ×4, [19] ×3, [20] ×2). There is no stack trace, no module list and no symbol line anywhere in the file.

## Exception table

| Code | Address | Module | Count | Interpretation |
|------|---------|--------|-------|----------------|
| `0x40010006` | `0x7552B702` | unowned by handler (zone=`HEAP/DLL`); address space is consistent with a system DLL (kernel32) on WOW64 | 20 distinct events (125 logged lines) | `DBG_PRINTEXCEPTION_C` — raised by `OutputDebugString` for the debugger/debug-print channel. Harmless, not a fault. |

No other codes are present: no `0xC0000005` (access violation), `0x80000003` (breakpoint), `0xE06D7363` (C++ throw), `0xC0000409` (stack buffer overrun) or any second-chance exception record.

## Newest real fault

**None.** The newest entry is `CRASH[20]` at `[21:34:37.452]` (its tail dump ends `37.531`), and it is still `0x40010006`:

```
CRASH[20]: code=0x40010006 at 0x7552B702 (zone=HEAP/DLL)
  REGS: EAX=0177EFF0 EBX=00000000 ECX=00000002 EDX=00000000 ESI=60BC8E1D EDI=75E09350
  STACK: EBP=0177F048 ESP=0177EFF0
  STACK[0-7]: 40010006 00000000 00000000 7552B702 00000002 0000001B 60BC8E1C 754FED91
```

Register/stack evidence:
- `EAX=ESP=0177EFF0` and `EBP=0177F048` are 32-bit stack addresses (WOW64 32-bit process); `ECX=00000002` matches the exception's `NumParameters=2`; `EBX=EDX=0`.
- `STACK[0-7]` matches the exception-record parameters at the raise point: code `40010006`, flags `0`, record/nested `0`, exception address `7552B702`, `NumParameters=2`, then param1 = string length `0x1B` and param2 = string pointer `60BC8E1C`, followed by return address `754FED91` (system DLL).
- `ESI=60BC8E1D` = string pointer `60BC8E1C` + 1 (the pointer is always odd-offset from `ESI` in every entry).
- `EDI=75E09350` in the newest entries is another system-DLL address (same family as `754FED91`).

## What it attributes

- **Handler attribution: nothing.** Every single entry ends with `EARSHOT SCOPE: (none matched within 0x400)` — the handler found no Earshot function within 0x400 bytes of `0x7552B702`.
- **Where the prints come from (inference):** the string pointers in `STACK[6]` (`60BD8594`, `60BC51C0`, `60BC5204`, … `60BC8E1C`) and `ESI` all sit in the `0x60A6xxxx–0x60CExxxx` range, i.e. the Earshot/Reminid module's own address space. So the debug strings are emitted by the Earshot DLL's `OutputDebugString` calls; the exception is raised inside the system debug-print path (`0x7552B702`), not in the mod's code. One return address `0x00705ED9` (game-exe range) appears in CRASH[13]; others are `754FED91` (system DLL), `52E7CB62`, `02000002` etc., which are just stack residue.
- **Module of `0x7552B702`:** the handler's own classifier could not map it (it labelled the zone `HEAP/DLL`). The address is in the same region as the return address `754FED91` and is consistent with kernel32 on this 64-bit Windows host; this is an inference, not something the log confirms.
- **Conclusion:** this log contains no real fault at all. All 20 events are `DBG_PRINTEXCEPTION_C` debug prints that the handler logged as `CRASH[n]` because it treats any first-chance exception generically. If a genuine crash happened, it is not recorded in this file — the log simply ends after CRASH[20] with no fault record. The only actionable hint in the file is the exe-version mismatch warning in the header.
