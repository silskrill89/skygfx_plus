# VEH AV root cause — `Renewed120.asi+0xD41D` (CCutsceneObject tail read on a non-cutscene object)

_Generated 2026-12-23 · read-only forensics lane · sources: `E:\games\gtasa_skygfx_plus\Renewed120.asi`, `Renewed120.ini`, `Renewed120.log`, `gta_sa.exe`, `skygfx_dbg_2026-12-23_*.log`, `docs/reports/veh-av-dump-parse.md`, `E:\SDKs\plugin-sdk-master`, `E:\SDKs\gta-reversed`_

## Verdict (TL;DR)

- **Binary found.** `E:\games\gtasa_skygfx_plus\Renewed120.asi` — 227,328 bytes, SHA-256 `531ef03feb4bd18edb24c2b70124ec316063018b4e2921f4ee36e86d744b36ff`, PE image base `0x10000000`, PE timestamp `2026-11-15 19:33:46 UTC`. Self-identified in its own INI header as **"Renewed120 v0.81 for GTA San Andreas 1.0 US"**.
- **What the faulting function is.** `Renewed120.asi+0xD3E0` is Renewed's copy of the *cutscene-object bone-attach* logic that the game itself runs in `CCutsceneObject::ProcessControl` / `CCutsceneObject::PreRender` (gta_sa `0x5B1B90` / `0x5B1E00`). It takes a `CEntity*` argument, reads `arg->m_pRwObject` (`+0x18`), requires `RwObjectGetType()==rpCLUMP` (byte == 2), then calls `gta_sa 0x734A40` = `GetAnimHierarchyFromSkinClump(RpClump*)` and returns the hierarchy's node-count / node-info array.
- **What the bad pointer is.** The caller (`Renewed120.asi+0xD1E0`, calling `0xD3E0` at `+0xD288`, return address `+0xD28D` in every dump) runs over a 48-slot table of **object-pool entities** and reads two fields that exist **only on `CCutsceneObject`**, i.e. *past the end of a plain `CObject`*:
  - `entity+0x17C` — `CCutsceneObject::m_pAttachToFrame` / union `m_nAttachBone`
  - `entity+0x180` — `CCutsceneObject::m_pAttachmentObject` (`CObject*`)
  It does **not** check that the entity is a `CCutsceneObject` (its one vtable test, `[entity]==0x868A64` at `+0xE010`, is 4 bytes off the real `CCutsceneObject` vtable `0x868A60`, so it never matches anyway), nor that `m_pAttachmentObject` is a pointer.
  `[entity+0x180]` is **`0x11`** (16:38/05:11 batches → fault `0x29`) or **`0x0B`** (06:17/06:28 batches → fault `0x23`) — a small integer, not an address. `mov eax,[eax+0x18]` at `+0xD41D` dereferences `0x11+0x18 = 0x29` / `0x0B+0x18 = 0x23`.
- **Why it's garbage.** The game's object pool uses element stride **`0x19C`** (confirmed in `gta_sa.exe` at `0x409E00`: `imul ebx, ebx, 0x19c`; because `CPool<CObject, CCutsceneObject>` stores `sizeof(CCutsceneObject)`), while `sizeof(CObject)` is `0x17C`. Plain `CObject` ctor (`gta_sa 0x5A1D10`) never writes `+0x17C..+0x19B`; only `CCutsceneObject` ctor (`gta_sa 0x5B19D0`, writes `[esi+0x17c]=0`, `[esi+0x180]=0`, vtable `0x868a60`) does. A non-cutscene `CObject` admitted into Renewed's 48-slot table therefore exposes **stale/uninitialized pool-slot tail bytes** as `m_pAttachmentObject` → AV.
- **Top cause:** `Renewed120.asi` bug — unvalidated read of `CCutsceneObject`-only fields (`+0x17C`/`+0x180`) and unvalidated `m_pAttachmentObject` dereference on entities it tracked via generic anim-clump predicates. **Skygfx is not in the call chain and does not touch the object pool / `CCutsceneObject`; it only logs the first-chance AV.** The feature is gated by `Renewed120.ini` → **`CutsceneSkeleton=1`** (live flag `Renewed120.asi+0x100360C2`, checked at `+0x100063`; menu label "Cutscene skeletons", wide key string `0x1002931C`).
- **Non-fatal** (as in `veh-av-dump-parse.md`): the AV fires ~every 30–90 frame-counter ticks, is caught (`EXCEPTION_CONTINUE_SEARCH`), and the process survives. Dumps are second-chance deliveries only.

## 1. Binary identification

| Field | Value |
|---|---|
| Path | `E:\games\gtasa_skygfx_plus\Renewed120.asi` |
| Size | 227,328 bytes |
| SHA-256 | `531ef03feb4bd18edb24c2b70124ec316063018b4e2921f4ee36e86d744b36ff` |
| PE image base | `0x10000000` (relocatable; `.reloc` present — base varies per run in dumps: 0x5CC30000 / 0x5B7A0000 / 0x5B940000 / 0x5ECF0000) |
| PE TimeDateStamp | `0x6AF9...` → `2026-11-15 19:33:46 UTC` (file mtime Nov 15 20:33) |
| Sections | `.text` VA 0x1000 size 0x288D6; `.rdata` 0x2A000; `.data` 0x36000 VSize 0xF01E7C; `.fptable` 0xF38000; `.rsrc` 0xF39000; `.reloc` 0xF3A000 |
| Companion files | `Renewed120.ini` (3,582 B, Nov 15 22:41, `[Renewed120] ; Renewed120 v0.81 for GTA San Andreas 1.0 US`), `Renewed120.log` (1,394 B, rewritten per session) |
| Strings | `"Renewed120.asi"` @0x100337A2, `"Renewed120 ready (RefreshRateFix=%d ForceHz=%d Telemetry=%d)"` @0x1002A1C0, `"a ped, vehicle or object pool is larger than the blend tables (limit adjuster)..."` @0x10029770, wide config keys `"Interpolate"` @0x100292D0, `"VehicleParts"` @0x100292E8, `"PedSkeleton"` @0x10029304, `"CutsceneSkeleton"` @0x1002931C |

No PDB. Function/symbol names below are inferred from the mirrored game functions: `gta_sa.exe` has HEAP-style symbols we cross-checked in `E:\SDKs\plugin-sdk-master\plugin_sa\game_sa` (address→name conversions in `RenderWare.cpp`, `common.cpp`) and `E:\SDKs\gta-reversed\source\game_sa`.

## 2. Disassembly (Capstone x86-32 on the on-disk PE, RVA→file offset `0x400+(rva-0x1000)`)

### 2.1 `+0xD3E0` — "get anim hierarchy info from attached entity" (fault site `+0xD41D`)

```
+00D3E0: 55                   push ebp
+00D3E1: 8bec                 mov ebp, esp
+00D3E3: 6afe                 push -2                  ; MSVC SEH prologue (scope tab 0x100340C8)
+00D3E5: 68c8400310           push 0x100340c8
+00D3EA: 6860190110           push 0x10011960          ; __except handler
...
+00D41A: 8b4508               mov  eax, [ebp+8]        ; arg1 = candidate CCutsceneObject::m_pAttachmentObject
+00D41D: 8b4018               mov  eax, [eax+0x18]     ; <== EIP in all 80 dumps: CEntity::m_pRwObject
                                                        ;     EAX = 0x11 -> fault 0x29; EAX = 0xB -> fault 0x23
+00D420: 85c0                 test eax, eax
+00D422: 7476                 je   0xD49A              ; return false
+00D424: 803802               cmp  byte ptr [eax], 2   ; RwObjectGetType(m_pRwObject) == rpCLUMP (2)
+00D427: 7571                 jne  0xD49A              ; return false
+00D429: 50                   push eax                 ; RpClump*
+00D42A: b8404a7300           mov  eax, 0x734A40       ; gta_sa: GetAnimHierarchyFromSkinClump(RpClump*)
+00D42F: ffd0                 call eax
+00D431: 83c404               add esp, 4
+00D434: 8b550c               mov  edx, [ebp+0xc]      ; out arg: RpHAnimHierarchy*
+00D437: 8902                 mov  [edx], eax
+00D439: 85c0                 test eax, eax
+00D43B: 745d                 je   0xD49A              ; return false
+00D43D: 8b4004               mov  eax, [eax+4]        ; hierarchy->m_nNumNodes? ([hier+4])
+00D440: 8b4d14               mov  ecx, [ebp+0x14]
+00D443: 8901                 mov  [ecx], eax          ; *out14 = node count
+00D445: 8b02                 mov  eax, [edx]
+00D447: 8b5008               mov  edx, [eax+8]        ; hierarchy->pNodeInfo ([hier+8])
+00D44A: 8b4510               mov  eax, [ebp+0x10]
+00D44D: 8910                 mov  [eax], edx          ; *out10 = node info array
+00D44F: 8b01                 mov  eax, [ecx]
+00D451: 48                   dec  eax
+00D452: 83f83f               cmp  eax, 0x3f           ; node count in 1..64
+00D455: 771f                 ja   0xD476              ; return false
+00D457: 85d2                 test edx, edx
+00D459: 741b                 je   0xD476              ; return false
+00D45B: b001                 mov  al, 1               ; return true
```

Cross-reference for the two game callees (from `E:\SDKs\plugin-sdk-master\plugin_sa\game_sa`):
`common.cpp:176-178` — `GetAnimHierarchyFromSkinClump(RpClump*)` = `0x734A40`; `RenderWare.cpp:1389-1391` — `RwFrameGetLTM(RwFrame*)` = `0x7F0990`; `common.cpp:507-509` — `RpAnimBlendClumpIsInitialized(RpClump*)` = `0x4D6760`; `rpworld.h:2479` — `#define rpCLUMP 2`.

### 2.2 `+0xD1E0` — caller (`+0xD288` call → return address `+0xD28D` in every dump)

Iterates the 48-slot table at `0x10BDAB00` (stride `0x56A8`) that Renewed fills with tracked **object-pool** entities:

```
+00D1E0: 55                   push ebp                 ; function start
+00D1E1: 8bec                 mov ebp, esp
... SEH prologue ...
+00D213: bf00abbd10           mov edi, 0x10bdab00      ; 48 slots * 0x56A8 -> end 0x10cdea80
+00D218: bb80eacd10           mov ebx, 0x10cdea80
+00D220: b990097f00           mov ecx, 0x7f0990        ; gta_sa: RwFrameGetLTM(RwFrame*)
...
+00D228: 3bfb                 cmp edi, ebx
+00D22A: 0f84ea000000         je  0xD31A
+00D230: 803f00               cmp byte ptr [edi], 0    ; slot active?
+00D233: 0f84d6000000         je  0xD30F
+00D240: 8b4708               mov eax, [edi+8]         ; entity = slot->entity (CObject* from ms_pObjectPool)
+00D243: 8bb07c010000         mov esi, [eax+0x17c]     ; read BEYOND CObject: CCutsceneObject::m_pAttachToFrame / m_nAttachBone
+00D249: 85f6                 test esi, esi
+00D24B: 750f                 jne 0xD25C
...
+00D25C: 8b8080010000         mov eax, [eax+0x180]     ; read BEYOND CObject: CCutsceneObject::m_pAttachmentObject
+00D262: 85c0                 test eax, eax
+00D264: 743b                 je  0xD2A1               ; NULL -> treat +0x17C as RwFrame*
+00D266: c745d800000000       mov dword ptr [ebp-0x28], 0   ; out hierarchy = 0
+00D26D: c745e000000000       mov dword ptr [ebp-0x20], 0   ; out nodeInfo = 0
+00D274: c745e400000000       mov dword ptr [ebp-0x1c], 0   ; out nodeCount = 0
+00D27B: 8d4de4               lea ecx, [ebp-0x1c]
+00D27E: 51                   push ecx
+00D27F: 8d4de0               lea ecx, [ebp-0x20]
+00D282: 51                   push ecx
+00D283: 8d4dd8               lea ecx, [ebp-0x28]
+00D286: 51                   push ecx
+00D287: 50                   push eax                 ; arg1 = [entity+0x180]  (0x11 / 0xB in dumps)
+00D288: e853010000           call 0xD3E0              ; <== return address 0xD28D (dump EBP frame 2)
+00D28D: 83c410               add esp, 0x10
+00D290: 84c0                 test al, al
+00D292: 7419                 je  0xD2AD
+00D294: 3b75e4               cmp esi, [ebp-0x1c]      ; esi = m_nAttachBone < nodeCount ?
+00D297: 7314                 jae 0xD2AD
+00D299: c1e606               shl esi, 6               ; matrix = nodeInfo + bone*0x40
+00D29C: 0375e0               add esi, [ebp-0x20]
+00D29F: eb08                 jmp 0xD2A9
+00D2A1: 56                   push esi
+00D2A2: ffd1                 call ecx                 ; RwFrameGetLTM(m_pAttachToFrame)
+00D2A4: 83c404               add esp, 4
+00D2A7: 8bf0                 mov esi, eax
+00D2A9: 85f6                 test esi, esi
+00D2AB: 7517                 jne 0xD2C4
...
+00D2C4..+00D2D5: call 0xEB60 (read pose), call 0xE930 (blend pose onto entity)
```

This is byte-for-byte the game's `CCutsceneObject::ProcessControl`/`PreRender` attach branch, minus the type guard:

- game (`E:\SDKs\gta-reversed\source\game_sa\Entity\Object\CutsceneObject.cpp:89-99`):
  ```cpp
  if (m_pAttachToFrame) {
      if (m_pAttachmentObject) {
          auto* hierarchy = GetAnimHierarchyFromClump(m_pAttachmentObject->m_pRwClump);
          auto* matArr = RpHAnimHierarchyGetMatrixArray(hierarchy);
          const auto boneMat = CMatrix(&matArr[m_nAttachBone], false);
          *static_cast<CMatrix*>(m_matrix) = boneMat;
      } else {
          auto* pLtm = RwFrameGetLTM(m_pAttachToFrame); ...
  ```
- `CCutsceneObject` ctor (`CutsceneObject.cpp:24-42`, exe `0x5B19D0`): sets vtable `0x868a60`, `m_nAttachBone = 0` (`+0x17C`), `m_pAttachmentObject = nullptr` (`+0x180`), `m_vWorldPosition` `+0x184`, `m_vForce` `+0x190`. Only `CutsceneMgr` ever writes a real pointer to `m_pAttachmentObject` (`CutsceneMgr.cpp:46`). By construction a live `CCutsceneObject` cannot hold `0x11`/`0xB` there.

### 2.3 How entities are admitted into the 48-slot table (the missing type check)

`Renewed120.asi+0x10010050` (called once per frame from `+0xBA1E`, return `+0xBA23`) walks the Renewed *object* blend-record table at `0x108AB898` (1024 × `0x9C`, record+4 = `CObject*`) and puts an entity in `0x10BDAB00` if **any** of:

1. `0xD3E0(entity)` true — clump has an `RpHAnimHierarchy` with 1..64 nodes (`+0x1015D` call),
2. `[entity] == 0x868A64` (`fn 0xE010`: `cmp dword ptr [eax], 0x868a64; sete al`) — **vtable check is off by 4**: `CCutsceneObject` ctor writes vptr `0x868A60` (`gta_sa 0x5B19F4: mov dword ptr [esi], 0x868a60`; `gta-reversed CutsceneObject.cpp:14 RH_ScopedVirtualClass(CCutsceneObject, 0x868A60, 23)`), so this predicate never matches a real cutscene object; `CObject`'s vptr is `0x866F60` (`0x5A1D3C`),
3. `RpAnimBlendClumpIsInitialized(entity->m_pRwObject)` (`fn 0xDF70` → `gta_sa 0x4D6760`).

None of these predicates establishes `vtable == CCutsceneObject`; (1) and (3) are true for **any plainer `CObject` whose model clump carries anim/skin data** (or an object whose pool slot previously held such data), and even a matching vtable test would not fix `+0xD1E0`, which reads `+0x17C`/`+0x180` unconditionally.

Object-pool facts verified in `gta_sa.exe`:
- `CPools::ms_pPedPool` `0xB74490` (stride `0x7C4`, 0x200 slots), `ms_pVehiclePool` `0xB74494` (stride `0xA18`), `ms_pObjectPool` `0xB7449C` (stride `0x19C`) — see `0x409D89-0x409E3E` (`imul ebx, ebx, 0x19c` at `0x409E00`), and Renewed's own pool-sync strides pushed at `+0xE430..+0xE47D` (`0x7C4`, `0xA18`, `0x19C`) and `+0xCF50..+0xCFAD`.
- `sizeof(CObject) = 0x17C` (`plugin-sdk CObject.h:160`, `gta-reversed Object.h:172`, MTA `CObjectSA.h` static_assert); `sizeof(CCutsceneObject) = 0x19C` (`plugin-sdk CCutsceneObject.h:27`, `gta-reversed CutsceneObject.h:...`). The pool allocates `sizeof(CCutsceneObject)` per object slot; `CObject` ctor `0x5A1D10` never initialises `+0x17C..+0x19B` (it only sets `[esi+0x170]=0`, `[esi+0x13c]=0`, vtable `0x866F60`).

### 2.4 Call chain (matches `veh-av-dump-parse.md` §2)

```
gta_sa.exe CGame::Idle 0x53E920 (gta-reversed app_game.cpp:47 RH_ScopedGlobalInstall(Idle,0x53E920))
  -> return site 0x53EA08 (after call 0x53EA03)        [dump frame: gta_sa+0x13EA08]
  -> modloader.asi hooks/chaining (+0x1EC69 ...)        [dump frames]
  -> Renewed frame hook: 0x4D9C (call 0xB800 at 0x4D97) [Renewed120.log: HookCall 0053E981/0053E98B chaining]
  -> Renewed 0xBA23 (call 0x10010050 at 0xBA1E)
  -> Renewed 0x10294 (call 0xD1E0 at 0x1028F)
  -> Renewed 0xD28D (call 0xD3E0 at 0xD288, arg = [entity+0x180] = 0x11 / 0xB)
  -> Renewed 0xD41D: mov eax,[eax+0x18] -> AV READ 0x29 / 0x23
```

`Renewed120.log` (session rewritten each launch, lines 2 and 32) confirms the hook chaining at the `CGame::Idle` call sites:
`HookCall 0053E981: target is 60407570, expected 0053BEE0 (another mod hooked it, chaining)` (expected = `CGame::Process`), `HookCall 0053E98B: target is 618E4A00, expected 00507750 (another mod hooked it, chaining)`.

## 3. Field semantics

| Address | Struct field | Meaning in this code |
|---|---|---|
| `entity+0x00` | vptr | `0x866F60` = `CObject` (gta `0x5A1D3C`), `0x868A60` = `CCutsceneObject` (gta `0x5B19F4`) |
| `entity+0x18` | `CEntity::m_pRwObject` / `m_pRwClump` (`plugin-sdk CEntity.h:153-155`) | `CEntity` offset read by `0xD3E0`; type byte must be `rpCLUMP` (2) |
| `entity+0x17C` | `CCutsceneObject::m_pAttachToFrame` ∪ `m_nAttachBone` (`plugin-sdk CCutsceneObject.h:22-23`) | **out of bounds for `CObject`** (size 0x17C). Used as `RwFrame*` if `+0x180==0`, else as bone index into the hierarchy node array (×0x40) |
| `entity+0x180` | `CCutsceneObject::m_pAttachmentObject` (`plugin-sdk CCutsceneObject.h:24`) | **out of bounds for `CObject`**; expected `CObject*` of the entity whose skeleton the bone index refers to. Observed `0x11` / `0xB` = junk bytes → fault at `+0x18` |
| `entity+0x184` / `+0x190` | `m_vWorldPosition` / `m_vForce` | not touched by faulting path |

So `0x11` / `0xB` is **not a "null or small type" marker**; it is simply *whatever bytes sit in the unused 0x20-byte tail of an object-pool slot holding a non-cutscene `CObject`* (heap/pool residue; the two values differ between runs and even within the 06:04 log, where both `0x29` and `0x23` faults interleave: 153 each).

Renewed's own tables (for reference):
- `0x10884898` ped blend records (512 × `0x9C`), `0x10898098` vehicle blend records (512 × `0x9C`), `0x108AB898` object blend records (1024 × `0x9C`; `+0x00` active, `+0x04` entity ptr, `+0x08` pool slot-state byte, `+0x60..` pose matrices). Filled by `0xFA00` using the pool base + `index*stride`.
- `0x10BDAB00` 48 "skeleton-blend" slots (stride `0x56A8`; `+0x00` active, `+0x04` index into object records, `+0x08` entity ptr, `+0x0C` "has anim hierarchy" flag). Only `0x10010050` writes it and only `0xD1E0` iterates it.

## 4. Correlation timeline / logs

- **Renewed build/install:** PE timestamp 2026-11-15 19:33:46 UTC; `Renewed120.ini` mtime 2026-11-15 22:41 (all options on: `Interpolate=1`, `LogicHz=30`, `VehicleParts=1`, `PedSkeleton=1`, `CutsceneSkeleton=1`, `StreamEveryFrame=1`, ...).
- **AV batches (mtime, from `veh-av-dump-parse.md`):** 05:11–05:14 47 dumps (base `0x5CC30000`, fault `0x29`); 06:17 11 dumps (base `0x5B7A0000`, fault `0x23`); 06:28 12 dumps (base `0x5B940000`, fault `0x23`); 16:38–16:39 10 dumps (base `0x5ECF0000`, fault `0x29`). Same `+0xD41D`, same EBP chain in all.
- **VEH AV lines in retained logs** (this lane grepped all `skygfx_dbg_2026-12-23_*.log` for `VEH[`):
  - `_004315.log`: 318 lines — 317 × `AV READ eip=5EDCD41D fault=00000023` (base 0x5EDC0000) + 1 unrelated `eip=00810CB2`.
  - `_060424.log`: 306 lines — 153 × `fault=00000029` + 153 × `fault=00000023`, all `eip=5CC3D41D`.
  - `_062625.log`: 62 lines — all `eip=5B7AD41D fault=00000023`.
  - `_163638.log`: 51 lines — 50 × `eip=5B94D41D fault=00000023` (FRAME 54939→57126) + 1 shutdown `eip=007F36C2 fault=07F3D8C0`.
  So across four independent launches the *only* changing datum is the junk value at `[entity+0x180]` (`0x0B` vs `0x11`) and the requestor base.
- **Renewed120.log (last session, 18:24):** shows all features installed, `interpolation hooks installed (enabled=1)`, `skeletons blended before the ped shadows`, `skeletons blended before the held props are placed`, `Renewed120 ready`. No error/disable lines — the cutscene-skeleton path is active.
- **Process survives:** AVs are logged by skygfx's first-chance handler (`src/core/diagnostics.cpp:688`, `EXCEPTION_CONTINUE_SEARCH`); dumps are written on second-chance delivery only (`src/core/crashhandler.cpp:1009/1080`). In `_163638.log` the game continues ~20 s past the burst and reaches `DLL_DETACH complete`.

## 5. Can skygfx influence the bad pointer? No evidence; it is Renewed120 (this build)

- **Not in the faulting call chain.** The stack is `CGame::Idle` → modloader call-hook → Renewed frame hook (`0x4D9C`) → all-Renewed frames (`0xBA23` → `0x10294` → `0xD28D` → `0xD41D`). No `skygfx.asi` frame appears.
- **Skygfx does not touch the object pool or cutscene objects.** `grep -niE "B7449C|CutsceneObject|m_pAttachmentObject|ObjectPool" src/` returns only comments in `src/core/main_ped.cpp:87,155` about render-callback receipts; no writes to `0xB7449C` or any `CObject`/`CCutsceneObject` field, no hook of `CGame::Idle` / `0x53E920` / `0x53EA08` / `0x7491C0`-adjacent object tracking.
- **The bad value is a property of the entity, not of a render callback.** `[entity+0x17C]` and `[entity+0x180]` are read from game-owned pool memory before any skygfx call; skygfx only logs the resulting exception. The same site reproduces with identical semantics across 4 loads and 4 module bases.
- **Modloader / Limit Adjuster are not causal either.** `III.VC.SA.LimitAdjuster.asi` (`III.VC.SA.LimitAdjuster.ini`: `Objects=10000`, `Peds=180`, `Vehicles=180`; `fastman92limitAdjuster.log`: 28 memory changes) enlarges pool capacity, not element size; the game still uses stride `0x19C` (`gta_sa 0x409E00`), which Renewed hardcodes correctly, and Renewed bounds its own record table to 1024 object slots (it logs the "pool is larger than the blend tables" warning; objects beyond index 1023 are ignored, not mis-indexed). modloader only chains the `CGame::Idle` call hook and appears in the EBP chain as a pass-through frame.
- **Caveat:** skygfx's own `src/core/main_ped.cpp` installs `myDefaultCallback` on `AtomicDefaultRenderCallBack` (`0x7491C0`) and reads `CCutsceneMgr__ms_running`; that only *renders* atomics. No write to the object pool / `CCutsceneObject` fields exists there. A hypothetical memory-corruption vector from any mod cannot be excluded from a static read alone, but nothing in the data points to it, and the deterministic "CObject tail read" explanation accounts for every observation.

## 6. Ranked causes

1. **Renewed120.asi over-reads `CCutsceneObject` fields on non-cutscene `CObject`s and dereferences the result without validation (top cause).**
   Evidence: `+0xD243 mov esi,[eax+0x17c]` / `+0xD25C mov eax,[eax+0x180]` read beyond `sizeof(CObject)=0x17C`; `+0xD41D` fault at `0x11+0x18`/`0xB+0x18` proves `[entity+0x180]` is a small integer; pool slot stride `0x19C` leaves 0x20 uninitialised bytes on plain `CObject`s; the admission loop (`+0x10010050`) accepts any object with an anim hierarchy / anim-blend clump via `0x1015D`/`0xDF70`, and its only vtable check (`+0xE010 cmp [eax],0x868A64`) is 4 bytes off the real `CCutsceneObject` vtable `0x868A60`. The game's own `CCutsceneObject::ProcessControl/PreRender` only reads those fields on real `CCutsceneObject` instances (whose ctor zeroes them). Every dump's EBP chain identifies the exact call at `+0xD288`.
2. **Stale pool-slot tail from prior occupant / heap residue (mechanism, part of #1).** `CObject` ctor `0x5A1D10` never writes `+0x17C..+0x19B`; the 0x20-byte tail can hold bytes from a previously freed `CCutsceneObject` or arbitrary heap data, explaining why the junk value is different per batch (`0x0B` vs `0x11`) and even mixed within one session (`_060424.log`: 153× each).
3. **Stale/freed entity pointer (lower).** The entity pointer itself dereferences cleanly at `+0xD243`/`+0xD25C` (only `[+0x180]` faults), and the record-table sync `0xCF50→0xCFF0` clears records/slots when the pool slot-state byte changes, so a stale slot pointer is unlikely to be the trigger; even if it were, result is the same Renewed bug.
4. **Memory corruption by another mod (unproven).** No write path from skygfx/LimitAdjuster/modloader to `CCutsceneObject` fields was found; LimitAdjuster changes capacity only and the game's stride (`0x19C`) matches Renewed's.
5. **skygfx (not causal).** Only supplies the first-chance logger and the dump writer (`diagnostics.cpp:688`, `crashhandler.cpp:1009/1080`); absent from the fault chain; would have to be a random heap corruptor to be involved, with zero evidence.

## 7. Testable mitigations

1. **`CutsceneSkeleton=0` in `E:\games\gtasa_skygfx_plus\Renewed120.ini`** (or F9 dev menu → "Cutscene skeletons" off → Save; the key is a wide string at `Renewed120.asi+0x1002931C`, setter `+0xF7B0` → live byte `+0x100360C2`). The entire function containing both `+0xD3E0` call sites on this path (`+0x100063: cmp byte [0x100360c2],0; jne ...; call 0xCD80; ret`) is skipped when the flag is 0, so the `+0xD288 → +0xD3E0` call (and the fault at `+0xD41D`) is unreachable from the observed chain. Test: same 10–20 min scenario, grep `skygfx_dbg_*.log` for `VEH[` at `Renewed120.asi+0xD41D` and check for new `skygfx_veh_*.dmp`; expect 0. (Flag is read per call, so a runtime toggle also takes effect immediately.)
2. **Bisect the whole interpolation path:** `Interpolate=0` and `LogicHz=0` in `Renewed120.ini` → `Renewed120.log` should log `logic/render split` off / `interpolation hooks installed (enabled=0)`; all `VEH[` at `Renewed120.asi+0xD41D` must disappear. Then re-enable with only `CutsceneSkeleton=0` (keep `PedSkeleton=1`, `VehicleParts=1`, `CutsceneSkeleton=0`) to isolate the cutscene-skeleton feature; leave the rest on if confirmed.
3. **Confirm skygfx independence:** with `CutsceneSkeleton=1` and `skygfx.asi` moved to `_disabled\` (so skygfx's logger is gone), run under a first-chance debugger / `procdump -e 1` with a breakpoint at `Renewed120.asi+0xD41D` (or inspect `Renewed120.telemetry.csv` with `Telemetry=1`); a read AV at `[0x11+0x18]`/`[0xB+0x18]` with the same stack proves the fault is skygfx-independent.
4. **Upstream fix / local patch (future lane, on a copy only):** report to the Renewed120 author: (a) fix the vtable constant `0x868A64` → `0x868A60` in `fn 0xE010`; (b) in `+0xD1E0`, before reading `+0x17C`/`+0x180`, require `*(u32*)entity == 0x868A60` (CCutsceneObject vtable) and, before calling `0xD3E0` at `+0xD288`, require `[entity+0x180] >= 0x10000` (or in-range game pool pointer / `CEntity` vtable check), falling back to the `RwFrameGetLTM` branch or skipping; alternatively NOP the `+0xD288` call in a private patched copy as a stop-gap. Do **not** try to compensate this in skygfx — the fault is entirely inside Renewed's own feature.

## 8. Limitations

- No PDB for `Renewed120.asi`; function names/field names are inferred by matching instruction sequences with `gta_sa.exe` functions confirmed through `plugin-sdk` and `gta-reversed` (addresses cited inline).
- The 16:38–16:39 dump batch has no retained skygfx log (per `veh-av-dump-parse.md` §4); correlation for that batch uses dump contents only.
- `Renewed120.log` is overwritten per session; only the last session's log (mtime 18:24) is available, so logs for the 05:11/06:17/06:28 runs are not retained.

## Cross-references

- `docs/reports/veh-av-dump-parse.md` — dump inventory, module attribution, instruction inference, non-fatal handling.
- `docs/reports/iv-dump-forensics.md` — same `Renewed120.asi+0xD41D` / `+0xD3E0` finding for the 05:11–05:14 batch.
- `E:\SDKs\gta-reversed\source\game_sa\Entity\Object\CutsceneObject.cpp`, `CutsceneObject.h`; `CutsceneMgr.cpp:46-59`.
- `E:\SDKs\plugin-sdk-master\plugin_sa\game_sa\CCutsceneObject.h`, `CObject.h`, `CEntity.h`, `common.cpp:176-178,507-509`, `RenderWare.cpp:1389-1391`.

Fix type: docs | Duration: 21:32–22:02 UTC | Files: docs/reports/veh-av-renewed-rootcause.md
