# Crash gating: VEH probe islands + FxManager FIX F widening (2026-12-05)

## Trigger

Run of 2026-12-05 11:45-11:52 (build mtime 11:34) crashed with the Windows
dialog:

```
The instruction at 0x00000000004A981E referenced memory at 0x1B.
The memory could not be read.
```

`skygfx_dbg.log` shows two distinct receipts before the dialog:

| id | time | EIP | access | fault addr | registers | module |
|----|------|-----|--------|-----------|-----------|--------|
| CRASH[283] | 11:50:51.061 | 0x5C005FFF | READ | 0x3F6893EB | EAX=0x0177F244, EBX=ECX/ESI=0x3F6893EB/0x3F6893E7, EDI=1, EBP=0x0177EA3C, ESP=0x0177EA08 | skygfx.asi+0x15FFF |
| CRASH[284] | 11:50:51.084 | 0x004A981E | READ | 0x1B | EAX=0, EBX=ECX=0x00A9AE80, EDX=0x0085A788, ESI=EDI=0x2194C4C0, EBP=0x3CD2F97A, ESP=0x0177F5F4 | gta_sa.exe+0xA981E |
| CRASH[285] | 11:50:51.08x | 0x004A981E | READ | 0x1B | same, EBP=0, ESP=0x0177F644 | gta_sa.exe+0xA981E |

Faulting bytes: CRASH[283] `8B 06 89 45 DC 8B 45 DC EB 19 B8 01`
(`mov eax,[esi]`, `mov [ebp-24],eax`, reload, `mov eax,1`); CRASH[284]
`8A 48 1B 33 DB 84 C9 7E 52 55 56 8D` (`mov cl,[eax+1B]`, `xor ebx,ebx`,
`test cl,cl`, `jle +0x52`).

## Root cause 1: CRASH[283] is our own probe, not a real crash

`E:/games/gtasa_skygfx_plus/skygfx.map` (preferred base 0x10000000) places:

- `crashFxListSkipSafe` at section offset 0x14F80 -> RVA 0x15F80,
  span up to `crashMatFx2SkipSafe` at 0x15040 -> RVA 0x16040.
- RVA 0x15FFF therefore lands inside `crashFxListSkipSafe`.

The bytes at that site are exactly the guarded data read

```c
volatile DWORD probe = *(volatile DWORD *)(uintptr_t)faultAddr;
```

on the corrupt FxManager list link `0x3F6893EB` (a float bit pattern,
~0.908f; FIX E's bad-link range 0x3F000000-0x3FFFFFFF).

The diagnostic VEH (`crashUnhandledFilter`) is a vectored handler. Windows
delivery order is: debugger -> VEH -> frame-based SEH -> unhandled filter.
So a fault raised inside a `__try` that is *called from the VEH* is first
delivered to the VEH, logged as a CRASH receipt, and only afterwards
classified by the enclosing `__except`. The in-probe fault is therefore
unavoidable noise: `CRASH[283]` was never a second crash, it was
`crashFxListSkipSafe` probing the bad link.

The real sequence is: FIX E catch at 0x4A8E49 -> VEH calls
`crashFxListSkipSafe` -> probe read faults at 0x15FFF ->
`__except` recovers FIX E -> 23 ms later the game faults again at
0x4A981E (FIX F) and FIX F declines because its stack-frame conjuncts no
longer match.

## Root cause 2: FIX F was pinned to one stack shape

Original FIX F required all of:

- EIP == 0x4A981E, READ, faultAddr == 0x1B, EAX == 0
- `[ESP+0xC] == 0x4A9AD3` (return into FxManager_c::Update)
- `[ESP+4] == [ESP+8] == 0x00A9AE80` (FxManager global twice on stack)
- runtime instruction bytes match `0x481B488A`

The 12-05 recurrence still had EBX == ECX == 0x00A9AE80, but two different
stack frames (ESP 0x0177F5F4 and 0x0177F644, EBP garbage 0x3CD2F97A then 0),
so the stack conjuncts failed and the exception fell through to the OS
dialog.

Instruction identity is the stable discriminator: the EIP, access type,
fault address, EAX value and the four runtime bytes uniquely identify this
NULL dereference in `DestroyFxSystem`. Stack layout is not stable across
call paths.

## Fixes applied

### 1. Probe-island guard (crashhandler.cpp)

- Added `CrashProbeSlot g_probeSlots[4]` (`{ volatile LONG tid; volatile LONG depth; }`)
  and `crashProbeEnter()` / `crashProbeLeave()` / `crashProbeActive()`
  immediately after `kSpecPoolPtr`. Per-thread slot keyed by
  `GetCurrentThreadId()` (no TLS, no C++ objects, C2712-safe).
- Every POD probe island now wraps its whole `__try` body:
  `crashSpecPoolSkipSafe`, `crashMatFxSkipSafe`, `crashMatFx2SkipSafe`,
  `crashFxListSkipSafe`, and the FIX D inline probe.
- `crashUnhandledFilter`, after the `g_inGuardedIm2DPass` block and before
  `s_statVehCatch++`:

```c
if(crashProbeActive())
    return EXCEPTION_CONTINUE_SEARCH;
```

This keeps probe faults out of the receipt, the crash budget and all file
I/O. The enclosing `__except` still classifies the probe result, and the
VEH's only disposition remains `EXCEPTION_CONTINUE_SEARCH` (never a
swallow).

### 2. FIX F widening

Verification now uses only:

- EIP == kFxMgrFault (0x4A981E)
- accessType == READ (0)
- faultAddr == 0x1B
- EAX == 0
- runtime bytes at the fault site == kFxMgrFaultB (0x481B488A)

Removed: `[ESP+0xC] == 0x4A9AD3`, `[ESP+4] == [ESP+8] == 0x00A9AE80`.
Recovery unchanged: EBX = 0, EIP = kFxMgrRecover (0x4A9879; the `cl == 0`
path just before RemoveItem at 0x4A9881).

## Rules for this family (do not regress)

1. Any POD probe island reachable from the crash VEH must be registered
   with `crashProbeEnter()` / `crashProbeLeave()`.
2. The VEH must never log, count or budget a fault whose EIP lies inside a
   probe island; it hands the exception back untouched so frame SEH sees it.
3. The VEH never swallows: it always returns `EXCEPTION_CONTINUE_SEARCH`.
4. Recovery handoffs identify game-code fault sites by runtime instruction
   bytes + EIP + access type + fault address. Never by stack-frame layout
   or ephemeral register conventions.
5. FIX E's bad-link probe must never surface as a `CRASH[n]` receipt; if it
   does, the probe guard is broken.

## Evidence anchors

- `src/core/crashhandler.cpp`: probe functions at 275-507, VEH filter at
  640-849, FIX constants at 308-429.
- `E:/games/gtasa_skygfx_plus/skygfx.map`: symbol -> RVA truth
  (0x15F80 crashFxListSkipSafe, 0x16040 crashMatFx2SkipSafe,
  0x15230 crashProbeEnter, 0x15280 crashProbeLeave after the 12:03 build).
- Build/deploy: `python tools/fast_build.py --fastest`; deployed ASI
  2,606,080 bytes, mtime 2026-12-05 12:03:45.

## Verification plan

- Trigger effects/shutdown as before. In `skygfx_dbg.log`:
  - no `CRASH[n]` line with `mod=skygfx.asi+0x15FFF`;
  - recurrence of 0x4A981E is recovered silently (no Windows dialog);
  - any remaining fault family reports its own EIP/module and is gated on
    its own verified signature.
