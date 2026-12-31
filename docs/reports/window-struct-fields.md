# Window struct (0xC8CF88) field audit - post-init `[0xC17054]` sites

Target: `gta_sa.exe` v1.0 US, PE image base `0x400000`, `.text` at `0x401000`
size `0x455E00`. Static disassembly with capstone 5.0.1 (x86-32), all 32-bit
references located by byte pattern and validated as instruction operands.

## The global itself

- `[0xC17054]` has exactly **72** references in `.text`:
  - **1 writer**: `0x747461  C7 05 54 70 C1 00 88 CF C8 00  mov dword ptr [0xC17054], 0xC8CF88`
  - **46 loads before** the writer
  - **25 loads after** the writer (this audit)
- No site resets it. Post-init it is always `0xC8CF88`, the static `.data`
  struct, which is never freed. So at all 25 sites the *global* is valid; only
  the struct **fields** can be invalid.
- File content at `0xC8CF88` is zero-filled (BSS-like), so every field starts
  as 0 when the writer runs.

## Field map (derived from code, not from a header)

| Offset | Role | Evidence |
|---|---|---|
| `+0x00` | main window HWND | `UpdateWindow` 0x74766E, DInput `SetCooperativeLevel` 0x74775A/0x74778D, `SetFocus` 0x7477B0/0x74815E, `ShowWindow` 0x748980, `DestroyWindow` 0x74885B/0x748E93 |
| `+0x04` | unknown scalar | written `0x7487CC mov [eax+4], esi`; no post-init reader in the 25 |
| `+0x08` | flag / scalar | written `0x746346 mov [ecx+8], edi`; tested `0x748174`, compared `0x748888` |
| `+0x0C`,`+0x10` | float state | written by pre-writer sites `0x57C5C7`, `0x745454` etc. |
| `+0x18` | `IDirectInput8*` | `EnumDevices` `call [ecx+0x10]` 0x7477D6; `CreateDevice` `call [edx+0x0C]` 0x7469C5; released+zeroed 0x747000-0x747018 |
| `+0x1C` | `IDirectInputDevice8*` | `call [ecx+0x24]` 0x746F07; released+zeroed 0x746F70-0x746F97 |
| `+0x20` | `IDirectInputDevice8*` | `GetCapabilities` `call [ecx+0x0C]` 0x74860E; released+zeroed 0x746FA0-0x746FC7 |
| `+0x24` | `IDirectInputDevice8*` | `GetProperty` `call [edx+0x14]` 0x748676; released+zeroed 0x746FD0-0x746FF5 |
| `+0x28`..`+0x3C` | floats | direct accesses `0xC8CFB0`..`0xC8CFBC` |

The four COM fields are explicitly set to NULL after `Release` by the release
functions at `0x746F70` (`+0x1C`), `0x746FA0` (`+0x20`), `0x746FD0` (`+0x24`),
`0x747000` (`+0x18`). They can therefore be NULL at any later point.

## The 25 post-init sites

"Can be invalid" = after window destroy / device (input) release. "Existing
check" is what the stock exe does at or before the site.

| # | VA | Field | Can be invalid | Existing check | Verdict | Note |
|---|---|---|---|---|---|---|
| 1 | `0x747660` | `+0x00` | yes - stale / NULL | none | **SAFE** | `UpdateWindow(hwnd)`; opaque handle |
| 2 | `0x747749` | `+0x00` | yes - stale / NULL | none | **SAFE** | hwnd to DInput `SetCooperativeLevel` via `[0xC920E0]+0x74` |
| 3 | `0x747775` | `+0x00` | yes - stale / NULL | none | **SAFE** | hwnd to DInput `SetCooperativeLevel` via `[0xC920DC]+0x34` |
| 4 | `0x7477A8` | `+0x00` | yes - stale / NULL | none | **SAFE** | `SetFocus(hwnd)` |
| 5 | `0x7477C0` | `+0x18` | **yes - NULL after release** | none | **GUARD** | `mov eax,[eax+0x18]; mov ecx,[eax]` - vtable deref |
| 6 | `0x7477DD` | `+0x20` | yes - NULL | `test eax,eax / je` after load | **SAFE** | NULL skips `Release` |
| 7 | `0x7477F2` | `+0x24` | yes - NULL | `test eax,eax / je` after load | **SAFE** | NULL skips `Release` |
| 8 | `0x748153` | `+0x00` | yes - stale / NULL | none | **SAFE** | `SetFocus(hwnd)` |
| 9 | `0x74816B` | `+0x08` | yes - can be 0 | `test eax,eax / je` after load | **SAFE** | flag, never used as pointer |
| 10 | `0x7485EA` | `+0x20` | yes - NULL | `cmp [eax+0x20],ebx / je` before deref | **SAFE** | `ebx=0` proven at 0x7485C9 |
| 11 | `0x748611` | `+0x20` | yes - NULL | indirect: 0x7485EA check dominates | **SAFE** | no xref into 0x748611 (no jump table entry either) |
| 12 | `0x74865F` | `+0x24` | yes - NULL | `cmp eax,ebx / je` | **SAFE** | `ebx=0` from 0x7485C9 / 0x748719 |
| 13 | `0x7487AD` | `+0x00` | write only | n/a | **SAFE** | stores `CreateWindowExA` result; can plant NULL |
| 14 | `0x7487B5` | `+0x00` | yes - stale / NULL | `cmp ecx,ebx / je` (hwnd != 0) | **SAFE** | zero hwnd returns at 0x74886C |
| 15 | `0x7487DE` | `+0x18` | yes - NULL | `cmp ecx,ebx / jne` | **SAFE** | NULL path only takes `&field` for module lookup |
| 16 | `0x74883C` | `+0x00` | yes - stale / NULL | none | **SAFE** | hwnd to `0x619B60(0x15, hwnd)`; later `DestroyWindow` |
| 17 | `0x748853` | `+0x00` | yes - stale / NULL | none | **SAFE** | `DestroyWindow(hwnd)` |
| 18 | `0x748883` | `+0x08` then `+0x00` | yes | `+8`: `cmp [eax+8],ebx / je`; hwnd: none | **SAFE** | `SetWindowLongA` / `SetWindowPos` |
| 19 | `0x74889D` | `+0x00` | yes - stale / NULL | none | **SAFE** | `SetWindowPos` |
| 20 | `0x7488AD` | `+0x00` | yes - stale / NULL | none | **SAFE** | `SetWindowLongA` / `SetWindowPos` |
| 21 | `0x7488C4` | `+0x00` | yes - stale / NULL | none | **SAFE** | `SetWindowPos` |
| 22 | `0x748976` | `+0x00` | yes - stale / NULL | none | **SAFE** | `ShowWindow` |
| 23 | `0x748986` | `+0x00` | yes - stale / NULL | none | **SAFE** | `UpdateWindow` |
| 24 | `0x748CA4` | `+0x00` | yes - stale / NULL | none | **SAFE** | `GetWindowPlacement` |
| 25 | `0x748E87` | `+0x00` | yes - stale / NULL | skygfx hook (existing) | **GUARD** | `DestroyWindow`; stock exe unchecked |

**Counts: 25 rows - GUARD 2, SAFE 23, NEEDS-RUN 0.**
Field reads across the rows: `+0x00` 17, `+0x08` 2 (row 18 reads `+8` then `+0`),
`+0x18` 2, `+0x20` 3, `+0x24` 2 (26 field reads on 25 sites).

## GUARD details

### 1. `0x7477C0` - `+0x18` (`IDirectInput8*`) dereferenced unchecked

Stock code:

```
7477C0  A1 54 70 C1 00   mov eax, [0xC17054]
7477C5  8B 40 18         mov eax, [eax+0x18]    ; IDirectInput8*
7477C8  8B 08            mov ecx, [eax]         ; <- AV if +0x18 == NULL
7477CA  6A 01            push 1
...
7477D6  FF 51 10         call [ecx+0x10]        ; IDirectInput8::EnumDevices
```

- Hook site: `0x7477C0`, 5 bytes `A1 54 70 C1 00`.
- Resume, normal: `0x7477C8` with `eax = [eax+0x18]` (stub must perform the
  `8B 40 18` load itself).
- Resume, skip: `0x7477DD` (continue with the `+0x20` / `+0x24` cleanup checks).
- Only caller: `0x7485E5`, inside `0x7485C0`, called from `0x748813` in
  `0x748710` (startup chain `0x8246EC -> 0x748710`). Reachability with
  `+0x18 == NULL` needs runtime proof; the guard is cheap.

Proposed stub (5-byte `E9` at 0x7477C0):

```
mov  eax, 0C17054h
mov  eax, [eax]
cmp  eax, 10000h
jbe  bad
cmp  eax, 0FFFFFFFFh
je   bad
mov  eax, [eax+18h]
cmp  eax, 10000h
jbe  bad
cmp  eax, 0FFFFFFFFh
je   bad
jmp  7477C8h
bad:
jmp  7477DDh
```

### 2. `0x748E87` - `+0x00` (HWND) dereferenced unchecked in stock exe

Stock code:

```
748E87  8B 15 54 70 C1 00   mov edx, [0xC17054]
748E8D  8B 02               mov eax, [edx]      ; hwnd
748E8F  83 C4 08            add esp, 8
748E92  50                  push eax
748E93  FF 15 70 82 85 00   call [DestroyWindow]
```

- Hook site: `0x748E87`, 6 bytes `8B 15 54 70 C1 00`.
- Resume, normal: `0x748E93` (after replaying `83 C4 08; 50`).
- Resume, skip: `0x748E99`.
- Already guarded in this repo: `main.cpp` `WindowDestroy_748E87_NullGuard`,
  installer `InstallWindowDestroyGuard_748E87` (`0x748E87`). The existing stub
  validates both `[0xC17054]` and `[edx]` against `0`/small/`0xFFFFFFFF`.

## Why the HWND rows are SAFE, not GUARD

- `+0x00` has exactly one writer, `0x7487AD`, which stores the result of
  `CreateWindowExA` (`0x745560`). That is a valid HWND or NULL - never
  `0xFFFFFFFF`. `0xFFFFFFFF` checks in the guards therefore target the
  *global pointer*, not the hwnd field.
- Every HWND use in the 25 sites is either a plain field read or an argument to
  USER32 / DirectInput. USER32 validates handles (`ValidateHwnd`) and returns
  `FALSE` / `ERROR_INVALID_WINDOW_HANDLE`; it does not dereference the handle
  value. No post-init site uses hwnd as a memory base (verified by register
  tracking over all 25 windows).
- Residual risk is logical, not an AV: after `DestroyWindow` (0x748853,
  0x748E87) the field keeps the dead handle, so later `ShowWindow` /
  `SetWindowPos` / `SetFocus` calls silently fail or could hit a recycled
  handle. If the goal is correct window behaviour, clear `+0x00` after
  destroy instead of adding guards.

## Caveats / open items

- `0x748611` is SAFE only because `0x7485EA`'s NULL check dominates it. If a
  future patch adds a branch into `0x748611`, it becomes GUARD.
- The COM fields become stale (not NULL) only if a `Release` is skipped or
  fails; the release functions zero them after a successful release.
- Two pre-writer sites already hooked in `main.cpp` are outside this table:
  `0x746924` (already-running focus path) and `0x746960` (`+0x18` module lookup).

## Receipts

- Exe: `E:\games\gtasa_skygfx_plus\gta_sa.exe`, PE image base `0x400000`.
- Reference extraction: byte pattern `54 70 C1 00` (72 hits), each validated by
  decoding candidate instruction starts with capstone and checking the operand
  (`mem.disp == 0xC17054` or `imm == 0xC17054`).
- IAT names resolved from the exe's own import directory (`USER32`,
  `KERNEL32`, `ole32`).
- Struct base `0xC8CF88` in `.data`; only absolute reference in `.text` is the
  writer at `0x747461` (field accesses go through `[0xC17054]`).
