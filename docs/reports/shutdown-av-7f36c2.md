# Shutdown AV at 0x007F36C2 (`gta_sa.exe+0x3F36C2`) — disassembly, object, cause, mitigation

_2026-12-23 · read-only forensics lane · sources: `E:\games\gtasa_skygfx_plus\gta_sa.exe` (v1.0 US, image base 0x400000), `E:\games\gtasa_skygfx_plus\skygfx_dbg_*.log`, `src/extras/texdb_detail.cpp`, `src/extras/texdb.cpp`, `src/core/main.cpp`, `.serena/memories/debugging.md`. Cross-ref: `docs/reports/veh-av-dump-parse.md`, `docs/reports/run-1636-triage.md`._

## Verdict (TL;DR)

- **The faulting function is `RwTexDictionaryDestroy` at VA `0x007F36A0` (RVA `0x3F36A0`).** `0x007F36C2` is the first dereference of its `txd` argument: `mov eax,[ebx+8]` where `ebx = arg1 = RwTexDictionary*` and `[txd+8]` is the dictionary's embedded texture-list head (`RwLinkList`).
- **`ebx = 0x07F3D8B8` (1636 run) is our own `detailTxd` pointer**, not a "garbage list head": `fault = ebx+8`. In the 01:40 run `ebx = 0x0864D8B8`; in both runs `ebx − pRasFB = 0xCD78` exactly (`07F3D8B8−07F30B40`, `0864D8B8−08640B40`), i.e. the deterministic `detailTxd` allocation made by `initTexDB()` in the same RW/CRT heap region as the front-buffer raster. At detach the page is unmapped (READ AV at `txd+8`) → dangling pointer into freed/torn-down RW memory.
- **Top cause [PROVEN — skygfx teardown]: `DllMain(DLL_PROCESS_DETACH)` still makes a game-exe RenderWare call.** `main.cpp:832 shutdownTexDB()` → `texdb.cpp:244 releaseDetailResources()` → `texdb_detail.cpp:240 destroyTexDictionary(detailTxd)` → `(RwTexDictionaryDestroy_t)0x7F36A0(detailTxd)`. The game has already torn down RW before our `DLL_PROCESS_DETACH` (documented in `.serena/memories/debugging.md:104` and in `main.cpp:825-830` itself); the previous detach fix removed all RW calls for exactly this reason, but the new `detailTxd` teardown (untracked `src/extras/texdb_detail.cpp`) reintroduced one and `main.cpp:829`'s comment ("no RW/D3D9 calls") is now false.
- **Not fatal but 4/4 on clean exit of the current binary.** The fault is caught by the `__try/__except` in `releaseDetailResources()` and logged as `texdb: releasing detail resources crashed during shutdown`. It is the *same* exception as the VEH line (proved by `coincidence`: every log with the texdb receipt has exactly one shutdown VEH entry in the same block, and `0x7F36C2/0x7F36CC` are only reachable there).
- **Independent of the 50 Renewed120 AVs and of IV mode.** All four affected runs are PBR default (`pipeline=0`, `ivMode=0`); two of them have **zero** gameplay AVs and still hit it.
- **Mitigation:** remove the `RwTexDictionaryDestroy` call from the detach path — drop the pointer/latch and let the OS reclaim (same policy as `ReleaseDefaultPoolResources`, `DepthHook_ReleaseResources`, `ForwardPlus_ReleaseResources`). Expected fix: 2 lines in `src/extras/texdb_detail.cpp` (owned by another lane; no code modified here).

## 1. Disassembly evidence (`gta_sa.exe` v1.0 US on disk)

PE mapping: image base `0x400000`; `.text` RVA `0x1000` → file `0x400` (so `file = VA − 0x400C00`). Capstone 5.0.1 x86-32. `0x7F36C2` → RVA `0x3F36C2` → file `0x3F2AC2`; bytes `8B 43 08 8D 7B 08 3B C7` match the log's `8B 43 08`.

### 1.1 `RwTexDictionaryDestroy` — VA 0x007F36A0 (RVA 0x003F36A0)

Function boundary confirmed by `90` (NOP) padding at `0x7F3698–0x7F369F`. This is the exact address `src/extras/texdb_detail.cpp:18-21` casts to `RwTexDictionaryDestroy_t`.

```
007F36A0  A1 4C 7B C9 00        mov  eax, [0x00C97B4C]        ; txd module offset within engine globals
007F36A5  8B 0D 24 7B C9 00     mov  ecx, [0x00C97B24]        ; RwEngineInstance
007F36AB  53                    push ebx
007F36AC  8B 5C 24 08           mov  ebx, [esp+8]             ; arg1 = RwTexDictionary* txd
007F36B0  8B 54 08 10           mov  edx, [eax+ecx+0x10]      ; globals->currentTxd
007F36B4  56                    push esi
007F36B5  3B D3                 cmp  edx, ebx
007F36B7  57                    push edi
007F36B8  75 08                 jne  0x7F36C2
007F36BA  C7 44 08 10 00 00 00 00  mov dword [eax+ecx+0x10], 0 ; clear currentTxd if it was this one
007F36C2  8B 43 08              mov  eax, [ebx+8]             ; <== VEH[51] EIP; first read of the txd object
007F36C5  8D 7B 08              lea  edi, [ebx+8]             ; sentinel = &txd->textureList
007F36C8  3B C7                 cmp  eax, edi
007F36CA  74 1A                 je   0x7F36E6                 ; empty list
007F36CC  8B 30                 mov  esi, [eax]               ; <== EIP in 00:43 / 00:50 runs; walk next link
007F36CE  83 C0 F8              add  eax, -8                  ; node → texture (RwTexture*)
007F36D1  6A 00                 push 0
007F36D3  50                    push eax
007F36D4  E8 47 01 00 00        call 0x7F3820                 ; RwTextureDestroy(texture)
007F36D9  83 C4 08              add  esp, 8
007F36DC  85 C0                 test eax, eax
007F36DE  74 06                 je   0x7F36E6
007F36E0  3B F7                 cmp  esi, edi
007F36E2  8B C6                 mov  eax, esi
007F36E4  75 E6                 jne  0x7F36CC
007F36E6  53                    push ebx
007F36E7  68 E4 23 8E 00        push 0x008E23E4
007F36EC  E8 4F 01 00 00        call 0x808740                 ; remove txd from the global dictionary list
007F36F1  8B 43 14              mov  eax, [ebx+0x14]          ; list prev/next unlink of the dictionary node
007F36F4  8B 4B 10              mov  ecx, [ebx+0x10]
007F36F7  53                    push ebx
007F36F8  89 08                 mov  [eax], ecx
007F36FA  8B 53 10              mov  edx, [ebx+0x10]
007F36FD  8B 43 14              mov  eax, [ebx+0x14]
007F3700  89 42 04              mov  [edx+4], eax
007F3703  A1 24 7B C9 00        mov  eax, [0x00C97B24]
007F3708  8B 0D 4C 7B C9 00     mov  ecx, [0x00C97B4C]
007F370E  8B 54 01 0C           mov  edx, [ecx+eax+0x0C]
007F3712  52                    push edx
007F3713  FF 90 48 01 00 00     call dword [eax+0x148]        ; RwEngineInstance->free(txd)
007F3719  83 C4 10              add  esp, 0x10
007F371C  B8 01 00 00 00        mov  eax, 1
007F3721  5F 5E 5B C3           pop edi / pop esi / pop ebx / ret
```

`RwTexDictionary` layout used here (RW 3.6, 32-bit):

| Offset | Field | Evidence |
|---|---|---|
| +0x08 / +0x0C | embedded texture-list `RwLinkList` (head/tail links, node at link+8) | `[ebx+8]` compared with sentinel `ebx+8`, node `−8` passed to `RwTextureDestroy` |
| +0x10 / +0x14 | global TXD list links | unlinked at `0x7F36F1-0x7F3700` |
| +0x00..0x07 | header (type byte 6, flags, refcount) | see `RwTexDictionaryCreate` at `0x7F3600` (`mov byte [esi],6` at `0x7F3629`) |

`0x7F3820` = `RwTextureDestroy` (cast at `src/rw/normmap_stubs.cpp:18`).

### 1.2 Callers of `RwTexDictionaryDestroy` in the exe (raw `E8` rel32 scan, both `.text` sections)

| Call site (VA) | Context (correctly decoded) |
|---|---|
| `0x73105A`, `0x731137`, `0x7311BD` | `CTxdStore` load-failure cleanup: `RwTexDictionaryCreate` (0x7F3600) succeeded, texture load failed → destroy the half-built dict |
| `0x731CF8` | `CTxdStore::RemoveTxd(slot)`: reads slot's txd from the CTxdStore array at `0xC8800C`, destroys it, marks slot free |
| `0x731EC6` | `CTxdStore` slot teardown (slot index arg): destroys `slot->txd` then releases the slot |
| `0x5B911E` | loading-screen/directory TXD load failure path (`0x5B9030…`) |
| `0x804DB1`, `0x804DCF` | `RwTexDictionaryStreamRead` internal cleanup on failed stream read |
| **our code** | `texdb_detail.cpp:240 destroyTexDictionary(detailTxd)` → direct call to `0x7F36A0`; **not present anywhere else in skygfx** |

Note: the game-side callers all pass a dictionary owned by a `CTxdStore` slot or a just-created stream dict; `detailTxd` (created by `RwTexDictionaryStreamRead` at `texdb.cpp:56-57` and **not** registered in any CTxdStore slot, comment at `texdb.cpp:64-66`) is only ever destroyed by our detach call.

## 2. Identified object and teardown path

`detailTxd` (`src/extras/texdb_detail.cpp:4`, defined in `texdb.cpp:57`):
- created once in `initTexDB()` via `RwTexDictionaryStreamRead(stream)` on `models\Mobile_details.txd`;
- owns all `detailTextures[100]` (and `TexInfo::detail`);
- destroyed at shutdown in `releaseDetailResources()` (`texdb_detail.cpp:224-246`), called from `shutdownTexDB()` (`texdb.cpp:244`), called from `DllMain(DLL_PROCESS_DETACH)` (`main.cpp:831-835`).

Exact call path of the AV:

```
DllMain(DLL_PROCESS_DETACH)                main.cpp:824
 └─ __try { shutdownTexDB(); }             main.cpp:831-833
     ├─ teardown pure-CPU state / free txdnames / delete TexInfo   texdb.cpp:216-242
     └─ releaseDetailResources()            texdb.cpp:244 / texdb_detail.cpp:224
         ├─ detailPoolAlive = false; detailTextures[] = nil
         └─ destroyTexDictionary(detailTxd) texdb_detail.cpp:240
             └─ ((RwTexDictionaryDestroy_t)0x7F36A0)(detailTxd)
                 └─ 0x7F36C2 mov eax,[ebx+8]      <== AV, ebx = detailTxd
```

`releaseDetailResources()`'s `__except` catches the AV and emits the receipt `texdb: releasing detail resources crashed during shutdown` (`texdb_detail.cpp:243-245`). This is why the game continues to `DLL_DETACH complete`.

Stale assumptions in-tree:
- `main.cpp:829`: "`shutdownTexDB` is safe (frees strdup'd strings, no RW/D3D9 calls)" — **false since `releaseDetailResources()` was added**; `shutdownTexDB()` now reaches game-exe RW code (`0x7F36A0`) and, inside it, `0x7F3820` (`RwTextureDestroy`) and `[RwEngineInstance+0x148]` (free).
- `.serena/memories/debugging.md:104` (2026-08-31, "Exit crash 0x4CBB2F — SOLVED"): "DLL_PROCESS_DETACH called ReleaseDefaultPoolResources → RwRasterDestroy on game-owned rasters AFTER the game tore down RW → crash in game-exe code. Fix: removed all RW/D3D9 releases from detach (OS reclaims); only pure-CPU cleanup (shutdownTexDB strings, Bullet world) in __try/__except." — `texdb_detail.cpp` reintroduces exactly the removed pattern.
- `texdb_detail.cpp:226-227` comment itself acknowledges "At DLL_PROCESS_DETACH where the RW engine may already be torn down" — the `__except` only hides the crash; the pointer is already dead.

## 3. Correlation across logs

All matching logs (`E:\games\gtasa_skygfx_plus`):

| Log (session start) | pid | Binary | Config | Gameplay AVs | Shutdown VEH line | Fault address | `texdb: releasing detail… crashed` | Detach |
|---|---|---|---|---|---|---|---|---|
| `skygfx_dbg_2026-12-23_005040.log` (`00:43:15`) | 16224 | `d0886dd+1`, new `texdb_detail` (??) | `pipeline=0 bp=3 vp=10 cf=8`, ivMode=0 | 0 | `VEH[1] READ eip=007F36CC fault=081EB6B8` (L1043240) | in `[eax]` walk | yes, 00:49:27.543 | `DLL_DETACH complete` 00:49:27.550 |
| `skygfx_dbg_2026-12-23_014037.log` (`00:50:40`) | 9680 | same | `pipeline=0`, ivMode=0 | 0 | `VEH[1] READ eip=007F36CC fault=0839B6B8` (L82986) | in `[eax]` walk | yes, 00:51:36.791 | complete 00:51:36.792 |
| `skygfx_dbg_2026-12-23_020418.log` (`01:40:37`) | 34764 | same | `pipeline=0`, ivMode=0 | 0 | `VEH[1] READ eip=007F36C2 fault=0864D8C0` (L24700) | `txd+8` (unmapped) | yes, 01:45:35.214 | complete 01:45:35.280 |
| `skygfx_dbg_2026-12-23_163638.log` (`06:26:25`) | 36812 | same | `pipeline=0`, ivMode=0 | 50 (`Renewed120.asi+0xD41D`, unrelated) | `VEH[51] READ eip=007F36C2 fault=07F3D8C0` (L470847) | `txd+8` (unmapped) | yes, 06:29:20.389 | complete 06:29:20.401 |
| `skygfx_dbg_2026-12-23_004315.log` (old session) | 11384 | Dec-22 binary (pre-`releaseDetailResources` at detach) | — | (not in this lane) | 0 | — | `texdb shutdown complete` only, **no** crash receipt | complete 11:38:40.973 |
| `skygfx_dbg_2026-12-22_112645.log` (old) | 25048 | Dec-22 binary | — | — | 0 | — | `texdb shutdown complete` only, **no** crash receipt | complete 05:19:48.349 |
| All other `skygfx_dbg_*.log` | — | — | — | — | 0 occurrences of `007F36C2` / `007F36CC` | — | — | — |

Findings:
- **4/4 runs of the current (Dec-23) binary that reached a clean exit hit this AV**, and each shows the `texdb: releasing detail resources crashed during shutdown` receipt (printed twice per log: direct writer + ring copy).
- **No correlation with the 50 Renewed120 AV burst**: 00:43, 00:50 and 01:40 runs have *zero* gameplay AVs and still hit it; the 06:26 run's 50 AVs (`eip=5B94D41D`, `Renewed120.asi+0xD41D`) stop ~20 s before and are a different site.
- **No correlation with IV mode**: all four runs logged `[IVMode] init active=0`, `IVGrade GATE … -> SKIP`, `ivMode=0`, `pipeline=0 buildingPipe=3 vehiclePipe=10 colorFilter=8`.
- **Two fault shapes, same function/block**:
  - `007F36C2` — `[detailTxd+8]` faults directly (page unmapped/freed). `detailTxd = fault−8` = `07F3D8B8` (1636) / `0864D8B8` (01:40).
  - `007F36CC` — `[detailTxd+8]` was readable but stale/garbage; the walk then faults on that garbage head (`fault = 081EB6B8` / `0839B6B8`). Still the same dangling `detailTxd` object (freed memory still committed in that run).
- **Independent-process pointer proof**: in the two `0x7F36C2` runs the object is at the same deterministic offset from the front-buffer raster allocated just before it:

| Run | `pRasFB` (log `PostFX-REPORT`/`[Dump]`) | derived `detailTxd` (`fault−8`) | `detailTxd − pRasFB` |
|---|---|---|---|
| 06:26 (`163638`) | `0x07F30B40` | `0x07F3D8B8` | `0xCD78` |
| 01:40 (`020418`) | `0x08640B40` | `0x0864D8B8` | `0xCD78` |

  Same delta across two processes with different heap bases → not a garbage pointer, it is the `detailTxd` heap allocation from `initTexDB()` (`camRas`/`pRasFB`/`detailTxd` all in one RW/CRT allocation region). At detach that region is dead.

## 4. Timeline (06:26 run, the one with the 50 AVs)

| Time (log) | Event |
|---|---|
| 06:26:25.469 | `[SESSION]` pid 36812, build `d0886dd+1`; `initTexDB` creates `detailTxd` (L~633+); config `pipeline=0` |
| 06:26:58 | first `[PostFX-REPORT]` → `pRasFB=07F30B40`; `detailTxd` sits at `07F3D8B8` |
| 06:28:46–06:28:59 | 50 first-chance AVs `eip=5B94D41D fault=0x23` (Renewed120+0xD41D, handled/continued; unrelated) |
| 06:29:19.666 | last `PERF`/`MemPress` before exit; ~20 s of normal frames after the burst |
| ~06:29:20.3 | `[PROBE] TERM code=0x0 extra=0x0 caller=0x775ADBBD` (exit sequence begins) |
| 06:29:20.389 | `DllMain(DLL_PROCESS_DETACH)` → `shutdownTexDB` → `releaseDetailResources` → `RwTexDictionaryDestroy(0x07F3D8B8)` → **`0x7F36C2` READ AV at `0x07F3D8C0`**; ring entry `VEH[51]`; caught by `__except` → `texdb: releasing detail resources crashed during shutdown` |
| 06:29:20.389–20.400 | remaining shutdown calls (`envmap`, water skip, `Dismember_Shutdown`, `Ragdoll_Shutdown`, `Shadows_Shutdown`, `IVMode`) — none crash |
| 06:29:20.401 | `DLL_DETACH complete`; `[PROBE] TERM` #2 (`hProcess=0xFFFFFFFF`) |

The ring `VEH[51]` line and the direct `texdb … crashed` receipt are the same exception: the VEH handler (`src/core/diagnostics.cpp:777-830`) logs every first-chance AV and returns `EXCEPTION_CONTINUE_SEARCH`; the `__try` in `releaseDetailResources()` then catches it. In the ring, the entry is ordered at the flush frame (`FRAME 38753`, `uint16` wrap per `run-1636-triage.md` §3), which is why it appears next to the last rendered frame.

## 5. Ranked causes

1. **[PROVEN — skygfx teardown, high confidence] `releaseDetailResources()` calls game-exe `RwTexDictionaryDestroy` on `detailTxd` during `DLL_PROCESS_DETACH`, after the game has already torn down RenderWare.**
   - Faulting site is the first dereference of `arg1` inside `0x7F36A0`; the only skygfx call to `0x7F36A0` is `texdb_detail.cpp:240`, reached only from `DLL_PROCESS_DETACH` → `shutdownTexDB()`.
   - Every clean-exit log of this binary (4/4) has both the VEH entry in that block and the `releaseDetailResources` catch receipt; the pre-change binary had neither.
   - The pattern is already documented as a solved crash class (`debugging.md:104`: RW calls at detach after game RW teardown); `main.cpp:825-830` explicitly says not to call Rw* there.
2. **[INF] Why `detailTxd` memory is dead:** the game's exit path (`CGame::Shutdown`/RW engine close before `ExitProcess` → `DllMain(PROCESS_DETACH)`) freed the RW/TXD allocation space; `detailTxd` was created by `RwTexDictionaryStreamRead` and linked into RW's global dictionary list, so engine-shutdown TXD/list/heap teardown can free it even though it is not in a `CTxdStore` slot. Alternative: another ASI (`Renewed120`, `modloader`, `z_SADestruction`) frees/overwrites TXDs at exit. Both are moot: skygfx must not touch a game-heap pointer at detach. No dump/stack exists for this AV (the VEH dump writer is disabled/device-lost at teardown), so the exact freer is not provable from retained artefacts.
3. **[INF/low] Vanilla shutdown / CTxdStore:** `RwTexDictionaryDestroy` is called by `CTxdStore::RemoveTxd` (`0x731CF8`) and slot teardown (`0x731EC6`), but those only destroy slot-owned dictionaries (`[0xC8800C]` array). `detailTxd` is not registered in a slot. The in-game game-owned TXD teardown uses valid slot pointers; no evidence of a vanilla fault, and the faulting call is ours.
4. **Third-party Renewed120:** not causal for this site — its AVs are `Renewed120.asi+0xD41D` (`mov eax,[eax+0x18]`, arg `0xB`/`0x11`), logged separately before detach; runs with zero such AVs still hit `0x7F36C2/0x7F36CC`. `modloader`/`Renewed` could at most contribute via cause 2 [INF].

## 6. Concrete mitigations

1. **Stop calling `RwTexDictionaryDestroy` at `DLL_PROCESS_DETACH` (minimal, high confidence).**
   In `src/extras/texdb_detail.cpp` `releaseDetailResources()`, replace the destroy with a pointer drop:
   ```c
   detailPoolAlive = false;
   for(int i = 0; i < NUM_DETAIL_TEXTURES; i++) detailTextures[i] = nil;
   detailTxd = nil;            // owned until process death; OS reclaims the RW heap
   ```
   Rationale: same policy already applied to `ReleaseDefaultPoolResources`, `DepthHook_ReleaseResources`, `ForwardPlus_ReleaseResources` and `waterPipe_shutdown` in `main.cpp:824-911` ("OS reclaims all memory"). No caller can use `detailTxd` after `detailPoolAlive=false` (`findDetailTexture`/`resolveDetail` check it).
2. **If a real destroy is ever wanted on dynamic unload only:** name the 3rd `DllMain` parameter (`LPVOID lpReserved`) and only call `destroyTexDictionary(detailTxd)` when `lpReserved == NULL` (explicit `FreeLibrary` while the process is alive, engine still up); skip when `lpReserved != NULL` (process termination, engine already torn down). Given skygfx is a process-lifetime ASI, option 1 is sufficient and safer.
3. **Fix the stale comment** at `src/core/main.cpp:829` ("shutdownTexDB is safe … no RW/D3D9 calls") — it is no longer true while `releaseDetailResources()` calls `0x7F36A0`; restore the invariant wording.
4. **Receipt (optional, for the next run):** log `detailTxd=%p` at init and, in the detach catch, `eip` via `GetExceptionInformation()->ExceptionRecord->ExceptionAddress` and `lpReserved`; this would close the remaining [INF] in cause 2 if a future change retains the call.
5. **Verification after the fix (one clean exit):** expect `DLL_DETACH complete` with **no** `VEH[n] … 007F36C2/007F36CC` and **no** `texdb: releasing detail resources crashed during shutdown`; VEH count should equal the gameplay AV count only. No gameplay behaviour change (detail pool is already marked dead before the pointer drop).

## 7. Caveats / open items

- No minidump exists for this shutdown AV (newest `skygfx_veh_*.dmp` is 16:39:03; shutdown AV wrote none). Register attribution (`ebx = fault−8`) is from the instruction decode plus the `0xCD78` offset match vs `pRasFB`; it is not from a saved context.
- `run-1636-triage.md` §2 previously described `ebx` as a "garbage list head"; the correct reading is `ebx = detailTxd` (the dictionary object) and `[ebx+8]` is its texture-list head field. The stale-object conclusion is unchanged.
- `src/extras/texdb_detail.cpp` / `texdb_internal.h` are currently untracked (`git status ??`) and `texdb.cpp`/`main.cpp` modified; the Dec-22 logs predate this code, which is consistent with the AV appearing only from the Dec-23 00:43 session onward.
- `0x7F36C2`/`0x7F36CC` appear in exactly 2 + 2 logs (`163638`, `020418` and `014037`, `005040`); no earlier log (`skygfx_dbg_2026-12-22_112645.log`, `skygfx_dbg_2026-12-23_004315.log`, `skygfx_CURRENT_BACKUP_dbg.log`, `skygfx_new_dbg.log`) contains them.

Fix type: docs | Duration: 21:32–21:57 UTC | Files: docs/reports/shutdown-av-7f36c2.md
