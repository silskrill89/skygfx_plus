# VEH AV dump parse — 2026-12-23 16:38–16:39 batch (`skygfx_veh_*.dmp`)

_Generated 2026-12-23 · read-only forensics lane · sources: `E:\games\gtasa_skygfx_plus\skygfx_veh_*.dmp`, `skygfx_dbg_2026-12-23_163638.log`, `Renewed120.asi`, `gta_sa.exe`_

## Verdict (TL;DR)

- **80 `skygfx_veh_*.dmp` exist in total**, in **four** batch windows. Only **10** fall in 16:38:54–16:39:03 (not 47: the 47 are the earlier 05:11–05:14 batch, see `iv-dump-forensics.md`).
- **All 10 dumps in the 16:38 batch (and all 80 overall) are the same fault**: `0xC0000005` READ at `Renewed120.asi+0xD41D`, instruction `8B 40 18` = `mov eax,[eax+0x18]`, fault address `0x29`. First argument `[ebp+8] = 0x11`; `0x11 + 0x18 = 0x29`.
- **Module attribution of the log's `eip=5B94D41D`:** `0x5B94D41D - 0xD41D = 0x5B940000`, which is exactly the `Renewed120.asi` base recorded in the **06:28** dumps (`Renewed120_base=0x5B940000`, `eaddr=0x5B94D41D`, `fault=0x23`). The **16:38** dumps are a *later run* where `Renewed120.asi` mapped at `0x5ECF0000` (ASLR/load-order rebase varies per run: 0x5CC30000, 0x5B7A0000, 0x5B940000, 0x5ECF0000 across the four batches) — same `+0xD41D`, fault `0x29`. **No retained log has a clock in 16:38:5x**; the supplied `163638` log's 50 AVs match the 06:28 batch, not the 16:38 one.
- **`0x007F36C2` = `gta_sa.exe+0x3F36C2`** (`8B 43 08` = `mov eax,[ebx+8]`, list-unlink code in the game exe, not Renewed). **No dump exists for that shutdown AV** — the newest `skygfx_veh_*.dmp` is 16:39:03 and nothing was written at shutdown.
- **The AVs are caught, not fatal.** `VEH[n]` lines come from the first-chance diag handler (`src/core/diagnostics.cpp:688`), which always returns `EXCEPTION_CONTINUE_SEARCH`. The game kept running: 50 AVs across FRAME 54939→57126 (~7.2 s), then ~20 s later `FRAME 38753` (frame counter reset) closes with `DLL_DETACH complete`. Only the separate `VEH[51]` shutdown AV at `0x007F36C2` coincides with teardown (`texdb: releasing detail resources crashed during shutdown`).

## 1. Dump inventory

`E:\games\gtasa_skygfx_plus\skygfx_veh_*.dmp` — **80 files**. `*.dmp` in the folder total 237 (rest are `EarshotCrash_*`, `skygfx_crash_*`, `skygfx_hang_*`, `skygfx_dbg_crash.dmp`; none of those are newer than 2026-12-22).

| Batch (mtime) | Count | `Renewed120.asi` base | EIP | fault | module+offset |
|---|---|---|---|---|---|
| 2026-12-23 05:11:35–05:14:41 | 47 | `0x5CC30000` | `0x5CC3D41D` | `0x29` | `Renewed120.asi+0xD41D` |
| 2026-12-23 06:17:14–06:17:24 | 11 | `0x5B7A0000` | `0x5B7AD41D` | `0x23` | `Renewed120.asi+0xD41D` |
| 2026-12-23 06:28:46–06:28:59 | 12 | `0x5B940000` | `0x5B94D41D` | `0x23` | `Renewed120.asi+0xD41D` |
| **2026-12-23 16:38:54–16:39:03** | **10** | `0x5ECF0000` | `0x5ECFD41D` | `0x29` | `Renewed120.asi+0xD41D` |

The 06:28 batch is the one whose EIP/fault pair (`5B94D41D` / `00000023`) is printed 50× in the supplied log. The 16:38 batch is the same code location in a different process; its log was not retained.

### 16:38–16:39 batch (all 10, mtime UTC)

| File | mtime | Size | Code | EIP | Owner | Fault |
|---|---|---|---|---|---|---|
| `skygfx_veh_2026-12-23_163854.dmp` | 16:38:54.997 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |
| `skygfx_veh_2026-12-23_163855.dmp` | 16:38:55.958 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |
| `skygfx_veh_2026-12-23_163856.dmp` | 16:38:57.070 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |
| `skygfx_veh_2026-12-23_163857.dmp` | 16:38:58.018 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |
| `skygfx_veh_2026-12-23_163858.dmp` | 16:38:58.975 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |
| `skygfx_veh_2026-12-23_163859.dmp` | 16:39:00.064 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |
| `skygfx_veh_2026-12-23_163900.dmp` | 16:39:00.970 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |
| `skygfx_veh_2026-12-23_163901.dmp` | 16:39:02.081 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |
| `skygfx_veh_2026-12-23_163902.dmp` | 16:39:03.008 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |
| `skygfx_veh_2026-12-23_163903.dmp` | 16:39:03.962 | 120,964 | `0xC0000005` | `0x5ECFD41D` | `Renewed120.asi+0xD41D` | `0x29` |

All 10: 129 modules, exception parameters `[0]=0` (read), `[1]=0x29`, `EAX=0x11`, `EBP=0x177F250`, `ESP=0x177F228`, `EBX=0x5F9CEA80`.

## 2. Module attribution

Parsed from each dump's `ModuleListStream` (type 4) and `ExceptionStream` (type 6); no `cdb`/`windbg`/`minidump` package on this box, so the parser is inline Python (`MDMP` header → stream directory → `MINIDUMP_MODULE`×N, `MINIDUMP_EXCEPTION` + trailing `ThreadContext`).

- `0x5B94D41D` → not inside any module in the 16:38 dumps (their `Renewed120.asi` sits at `0x5ECF0000`). Sliding by the known `+0xD41D` offset gives base `0x5B940000`, which is the base in the **06:28** dumps (`eaddr=0x5B94D41D`). Both resolve to **`Renewed120.asi+0xD41D`**.
- `0x5ECFD41D` (16:38 dumps) → `E:\games\gtasa_skygfx_plus\Renewed120.asi+0xD41D` (module range `0x5ECF0000`–`0x5FC2D000`, 129 modules loaded).
- `0x007F36C2` → `E:\games\gtasa_skygfx_plus\gta_sa.exe+0x3F36C2` (image base `0x400000`). `0x07F3D8C0` (fault) is in no module — it is the bad pointer read, consistent with `[ebx+8]` where `ebx=0x07F3D8B8`.

EBP unwind of the faulting thread (identical in 16:38 and 06:28 dumps, and identical to `iv-dump-forensics.md`):

```
Renewed120.asi+0xD41D
 -> Renewed120.asi+0xD28D -> +0x10294 -> +0xBA23 -> +0x4D9C
 -> gta_sa.exe+0x13EA08 -> modloader.asi+0x1EC69 -> +0x1D382 -> +0x1F446 -> +0x1F33C
 -> gta_sa.exe+0x13ECC2
```

`[ebp+8]` is `0x11` in the 16:38 batch (fault `0x29`) and `0xB` in the 06:28 batch (fault `0x23`) — the bad argument differs by run, the fault site does not.

## 3. Instruction inference

Capstone (x86-32) against the on-disk PE, section-mapped RVA→file offset (`.text` `va=0x1000`, `ro=0x400`; `0xD41D` → file offset `0xC81D`). The instruction decodes cleanly from the function prologue:

```
Renewed120.asi+0xD3E0   55                 push ebp          ; function start (MSVC __try prologue)
                   +0xD3E1   8BEC               mov  ebp, esp
                   +0xD3E3   6AFE               push -2
                   +0xD3E5   68 C8400310        push 0x100340C8   ; SEH scope table
                   +0xD3EA   68 60190110        push 0x10011960   ; handler
                   ...
                   +0xD410   89 65 E8           mov  [ebp-0x18], esp
                   +0xD413   C7 45 FC 00000000  mov  dword ptr [ebp-4], 0
                   +0xD41A   8B 45 08           mov  eax, [ebp+8]        ; arg1 = 0x11 (16:38) / 0xB (06:28)
                   +0xD41D   8B 40 18           mov  eax, [eax+0x18]     ; <== EIP; reads [0x29] / [0x23]
                   +0xD420   85 C0              test eax, eax
                   +0xD422   74 76              je   0xD49A
                   +0xD424   80 38 02           cmp  byte ptr [eax], 2   ; rwObject-style type byte check
                   +0xD427   75 71              jne  0xD49A
                   +0xD429   50                 push eax
                   +0xD42A   B8 404A7300        mov  eax, 0x734A40       ; indirect call (IAT-resolved game fn)
                   +0xD42F   FF D0              call eax
```

Inference: the function dereferences a pointer member at `arg1+0x18` before any null/validity check, then type-checks the result (`*(uint8*)p == 2`) and passes it to an indirect call; it then writes results through out-parameters `[ebp+0xc]`, `[ebp+0x10]`, `[ebp+0x14]`. The caller passed a tiny non-pointer (`0x11`/`0xB`) as `arg1`, so `[eax+0x18]` faults at `0x29`/`0x23`. Third-party code with no PDB — no symbol name is available; the instruction pattern is a plain missing-validation on argument 1, **not skygfx code**.

`gta_sa.exe+0x3F36C2` (log-only, no dump):

```
+0x3F36B8  75 08        jne  0x3F36C2
+0x3F36BA  C7 44 08 10 00000000  mov dword ptr [eax+ecx+0x10], 0
+0x3F36C2  8B 43 08     mov  eax, [ebx+8]     ; <== EIP; ebx=0x07F3D8B8 -> fault 0x07F3D8C0
+0x3F36C5  8D 7B 08     lea  edi, [ebx+8]
+0x3F36C8  3B C7        cmp  eax, edi
+0x3F36CA  74 1A        je   0x3F36E6
+0x3F36CC  8B 30        mov  esi, [eax]
+0x3F36CE  83 C0 F8     add  eax, -8
```

Linked-list erase loop (head node at `this+8`) with a garbage list head in `ebx`; inside the game exe, not Renewed. The VEH handler classified it as `VEH[51] AV READ eip=007F36C2 fault=07F3D8C0` at `FRAME 38753`.

## 4. Log around the AVs

Line numbers in `skygfx_dbg_2026-12-23_163638.log`; the AV lines carry only the `[SEQ … FRAME …]` prefix (clock taken from the next timestamped line). 51 `AV READ` lines total (50 + the shutdown one); the 50 gameplay AVs run from `FRAME 54939` (line 375668) to `FRAME 57126` (line 380257), all `eip=5B94D41D fault=00000023`.

Immediate preceding line, tag histogram over the 50: `[BldBlack]` 28, `PERF` 6, `[EnvMap]` 5, `[VehLight]` 5, `[INFO` 3, `[PBRConst]` 2, `[TACveh]` 2. **No single vehicle tag precedes the AVs** — the ring is shared by several emitters, so the predecessor is only whatever was logged last; it is not causal. Samples:

```
375667 [SEQ 247854 FRAME 54939] [BldBlack] pipe=sphere why=probe probe=1 tex='stormdrain_lod' ...
375668 [SEQ 247855 FRAME 54939] VEH[1] AV READ eip=5B94D41D fault=00000023          (~06:28:46.287)

377947 [SEQ 249315 FRAME 55923] [EnvMap] sphere.luma capture luma avg=75 max=113 (64 samples of 1024x1024 fmt=22)
377948 [SEQ 249316 FRAME 55923] VEH[23] AV READ eip=5B94D41D fault=00000023         (~06:28:53.557)

379870 [SEQ 250599 FRAME 56913] [TACveh] cache collision slot=410: evict tex=232999A0 d3d=22CECF80 64x16 fmt=22 OPAQUE ...
379871 [SEQ 250600 FRAME 56913] VEH[45] AV READ eip=5B94D41D fault=00000023         (~06:28:58.081)
```

Shutdown AV:

```
470846 [SEQ 311277 FRAME 38753] PERF [SMAA] 0.05 ms
470847 [SEQ 311278 FRAME 38753] VEH[51] AV READ eip=007F36C2 fault=07F3D8C0
470848 [06:29:20.389] texdb: releasing detail resources crashed during shutdown
...
470864 [06:29:20.401] DLL_DETACH complete
```

Note the frame counter goes backwards between `VEH[50]` (`FRAME 57126`) and `VEH[51]` (`FRAME 38753`) while the `VEH[]` counter keeps climbing — a map/session reload inside the same process, not a new process.

## 5. Does the game continue after the AV?

Yes. Two separate paths produce the two artefacts:

- `VEH[n]` log lines: `diag_crashHandler` in `src/core/diagnostics.cpp` (line 668 comment "forensics only, never suppresses"; line 688 formats `VEH[%ld] AV %s eip=%08X fault=%08X`) runs on the faulting thread for every first-chance exception and returns `EXCEPTION_CONTINUE_SEARCH`; the exception is then handled by an SEH frame in the caller chain.
- `skygfx_veh_*.dmp` dumps: `crashVehFilter` (`src/core/crashhandler.cpp:1080`) passes first-chance AVs, and only on second-chance re-delivery (`vehIsSecondChance`) writes the one-line `skygfx_dbg.log` entry and hands the dump to `vehDumpThread` (`crashWriteDumpEx("skygfx_veh_", …)` at line 1009). That is why 50 AVs in the log produced 12 dumps in the 06:28 window (10 in the 16:38 window) rather than one per AV.

The log continues past the burst for ~20 s of frames, the shutdown sequence runs to `DLL_DETACH complete`, and `skygfx_dbg.log` has a later `[SESSION] === skygfx run 2026-12-23 17:18:39 pid=13924 ===` start — so the process survived both the AV burst and the 16:39 dump batch. The 16:38 batch's 10 dumps are second-chance deliveries of the same non-fatal fault in a later run.

## Cross-references

- `docs/reports/iv-dump-forensics.md` — same `Renewed120.asi+0xD41D` / `+0xD3E0` finding for the 05:11–05:14 batch (47 dumps), same call chain.
- `docs/reports/crash-dump-signatures.md`, `docs/reports/launch-failure-master.md` §4 #5 — signature classes for the `VEH[n]` and `skygfx_veh_*` artefacts.
- Open: the 16:38 batch's owning log is missing; recover `skygfx_dbg_*.log` around 16:38 local to confirm the same 50-count pattern for that run.

Fix type: docs | Duration: 17:28–17:54 UTC (start approximate) | Files: docs/reports/veh-av-dump-parse.md
