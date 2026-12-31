# UI Look U1 — Radar byte-verify (P0 lock)

Status: docs-only. No source edits, no build run.  
Snapshot: 2026-12-25 (UTC).  
Lane: U1 (P0 byte-verify).  
Scope: `docs/plans/ui-look-preset-plan.md` (P0 lock addendum) + this report.

## 1) Target exe (on-disk)

Path: `E:\games\gtasa_skygfx_plus\gta_sa.exe`  
Size: 14,383,616 bytes.

PE (pefile):
- Timestamp: `0x427101ca`
- ImageBase: `0x400000` (expected)
- EntryPoint RVA: `0x424570`

Sections (notable / honesty):

| Name | VAddr | VSize | RawPtr | RawSize | Chars |
|---|---:|---:|---:|---:|---:|
| .text | 0x1000 | 0x456000 | 0x400 | 0x455E00 | 0x60000020 |
| _rwcseg | 0x457000 | 0x1000 | 0x456200 | 0x600 | 0x60000020 |
| .rdata | 0x458000 | 0x4C000 | 0x456800 | 0x4B400 | 0x40000040 |
| .data | 0x4A4000 | 0x3FA000 | 0x4A1C00 | 0x40000 | 0xC0000040 |
| _TEXT_HA | 0x89E000 | 0x11000 | 0x4E1C00 | 0x10C00 | 0xC0000040 |
| _rwdseg | 0x8AF000 | 0x1000 | 0x4F2800 | 0x200 | 0xC0000040 |
| .rsrc | 0x8B0000 | 0x1000 | 0x4F2A00 | 0x600 | 0x40000040 |
| .text | 0x8B1000 | 0x64A000 | 0x4F3000 | 0x649C00 | 0xE0000020 |
| .init | 0xEFB000 | 0x6000 | 0xB3CC00 | 0x5A00 | 0xE0000020 |
| .data | 0xF01000 | 0x255000 | 0xB42600 | 0x254400 | 0xE0000040 |
| .HOODLUM | 0x1156000 | 0x21000 | 0xD96A00 | 0x21000 | 0xE0000020 |

**Honesty / verdict on "vanilla":** this is **not a clean vanilla SA 1.0 US exe**. Evidence: `.HOODLUM` section present; duplicate `.text`/`.data` sections; unusual high/exec section flags; non-standard entrypoint. This is consistent with a Hoodlum-repacked/protected image. However, the target radar/HUD VAs all resolve into the **first** `.text` section and the on-disk bytes at those VAs decode as plausible, self-consistent SA 1.0 US code (see §2). That means the original code bytes appear present on-disk at the expected RVAs, but **runtime memory may still differ** (unpack/patch) and the exe cannot be treated as vanilla for byte-signature provenance.

## 2) VA→file offset mapping

Formula (ImageBase `0x400000`): `RVA = VA - 0x400000`; find section where `section.VAddr <= RVA < VAddr + max(VSize, RawSize)`; `fileoff = RawPtr + (RVA - VAddr)`.

All six targets map to the first `.text` (`VAddr 0x1000`, `RawPtr 0x400`):

| Symbol | VA | RVA | File offset | Section |
|---|---:|---:|---:|---|
| CRadar::DrawRadarMask | 0x585700 | 0x185700 | 0x184B00 | .text |
| CRadar::DrawRadarSection | 0x586110 | 0x186110 | 0x185510 | .text |
| CRadar::TransformRadarPointToScreenSpace | 0x583480 | 0x183480 | 0x182880 | .text |
| CHud::DrawRadar | 0x58A330 | 0x18A330 | 0x189730 | .text |
| CRadar::DrawRadarSectionMap | 0x586520 | 0x186520 | 0x185920 | .text |
| CRadar::DrawRadarSprite | 0x585FF0 | 0x185FF0 | 0x1853F0 | .text |
| CRadar::DrawRadarMap (extra, confirms call chain) | 0x586880 | 0x186880 | 0x185C80 | .text |

## 3) On-disk bytes + disassembly (capstone 5.0.1, x86/32)

### CRadar::DrawRadarMask @ 0x585700 (primary hook candidate)

Bytes (32): `55 8B EC 83 E4 F8 83 EC 6C A1 24 7B C9 00 53 56 57 6A 00 6A 01 C7 44 24 20 00 00 80 BF C7 44 24`

```
0x585700: push ebp
0x585701: mov  ebp, esp
0x585703: and  esp, 0xfffffff8
0x585706: sub  esp, 0x6c
0x585709: mov  eax, dword ptr [0xc97b24]
0x58570E: push ebx
0x58570F: push esi
0x585710: push edi
0x585711: push 0
0x585713: push 1
0x585715: mov  dword ptr [esp+0x20], 0xbf800000  ; -1.0f
```

Plausibility: **MATCHES expected prologue**. Standard MSVC aligned-frame prologue (`push ebp; mov ebp,esp; and esp,-8; sub esp,imm8`) + callee-saved regs + immediate stores (-1.0f corner seed) consistent with `DrawRadarMask` building 4 quarter-circle fans in local `out[8]`/corners. Also cross-confirmed by caller: `CRadar::DrawRadarMap` @ 0x586880 contains `call 0x585700` (`E8 74 EE FF FF`), exact match.

### CRadar::DrawRadarSection @ 0x586110

Bytes (32): `81 EC 30 01 00 00 53 55 8B AC 24 40 01 00 00 56 8B B4 24 40 01 00 00 8D 44 24 3C 50 55 56 33 DB`

```
0x586110: sub  esp, 0x130
0x586116: push ebx
0x586117: push ebp
0x586118: mov  ebp, dword ptr [esp+0x140]
0x58611F: push esi
0x586120: mov  esi, dword ptr [esp+0x140]
0x586127: lea  eax, [esp+0x3c]
0x58612B: push eax
```

Plausibility: **MATCHES expected prologue/shape**. Large stack frame (`0x130`) + arg loads + `lea` for local struct pointer fits `DrawRadarSection` (builds radar poly vertices/texcoords, clips/rotates). Consistent with gta-reversed `CRadar::DrawRadarSection`.

### CRadar::TransformRadarPointToScreenSpace @ 0x583480

Bytes (32): `A0 A1 67 BA 00 8B 4C 24 04 84 C0 8B 44 24 08 74 23 D9 05 AC 67 BA 00 D8 08 D8 05 B0 67 BA 00 D9`

```
0x583480: mov  al,  byte ptr [0xBA67A1]   ; FrontEndMenuManager.m_bDrawingMap
0x583485: mov  ecx, dword ptr [esp+4]
0x583489: test al, al
0x58348B: mov  eax, dword ptr [esp+8]
0x58348F: je   0x5834B4
0x583491: fld  dword ptr [0xBA67AC]
0x583497: fmul dword ptr [eax]
0x583499: fadd dword ptr [0xBA67B0]
```

Plausibility: **MATCHES expected prologue/semantics**. Reads `FrontEndMenuManager.m_bDrawingMap` (`0xBA67A1`, confirmed by gta-reversed usage) and branches for menu-map vs HUD-radar transform. Strong semantic match.

### CHud::DrawRadar @ 0x58A330

Bytes (32): `A1 CC A7 96 00 83 EC 34 83 F8 01 0F 84 F1 06 00 00 83 F8 02 0F 84 E8 06 00 00 83 3D 6C 67 BA 00`

```
0x58A330: mov  eax, dword ptr [0x96A7CC]   ; CGame::currArea
0x58A335: sub  esp, 0x34
0x58A338: cmp  eax, 1
0x58A33B: je   0x58AA32
0x58A341: cmp  eax, 2
0x58A344: je   0x58AA32
```

Plausibility: **MATCHES expected HUD orchestrator guard**. Checks `CGame::currArea` (0x96A7CC) for interior/area 1/2 early-return path — matches real exe guard shape (gta-reversed source shows related but not byte-identical guard form; on-disk bytes are authoritative for this exe).

### CRadar::DrawRadarSectionMap @ 0x586520

Bytes (32): `8B 54 24 04 83 EC 08 32 C9 85 D2 7C 05 83 FA 0B 7E 02 B1 01 8B 44 24 10 85 C0 0F 8C 00 01 00 00`

```
0x586520: mov  edx, dword ptr [esp+4]
0x586524: sub  esp, 8
0x586527: xor  cl, cl
0x586529: test edx, edx
0x58652B: jl   0x586532
0x58652D: cmp  edx, 0xB
0x586530: jle  0x586534
0x586532: mov  cl, 1
...
```

Plausibility: **MATCHES expected prologue**. Bounds-check shape for radar section index (`0..11`) fits rectangular menu-map section draw.

### CRadar::DrawRadarSprite @ 0x585FF0

Bytes (32): `A0 A1 67 BA 00 83 EC 10 84 C0 74 3A DB 05 44 70 C1 00 8D 44 24 1C 50 8D 4C 24 1C D8 0D 20 95 85`

```
0x585FF0: mov  al,  byte ptr [0xBA67A1]   ; FrontEndMenuManager.m_bDrawingMap
0x585FF5: sub  esp, 0x10
0x585FF8: test al, al
0x585FFA: je   0x586036
0x585FFC: fild dword ptr [0xC17044]
...
```

Plausibility: **MATCHES expected prologue/semantics**. Also branches on `m_bDrawingMap` (0xBA67A1), consistent with sprite placement differing for menu map vs HUD radar.

## 4) Hook strategy for DrawRadarMask (0x585700)

### 4.1 5-byte relative JMP safety — **NOT SAFE at 0x585700**

Instruction boundaries at 0x585700 (decoded):

| Offset | Bytes | Instruction | Boundary |
|---:|---|---|---:|
| +0 | 55 | push ebp | 1 |
| +1 | 8B EC | mov ebp, esp | 3 |
| +3 | 83 E4 F8 | and esp, 0xFFFFFFF8 | **6** |
| +6 | 83 EC 6C | sub esp, 0x6C | 9 |

A 5-byte `E9 rel32` at 0x585700 would overwrite `55 8B EC 83 E4` and **split** `and esp, 0xFFFFFFF8` (leaving orphan `F8`). This is unsafe.

**Minimum safe overwrite is 6 bytes** (covers the first 3 instructions exactly, boundary at +6) or 9 bytes (covers through `sub esp,0x6C`). Recommended: **6-byte detour**.

### 4.2 Recommended hook strategy (byte-verified, fail-closed)

1. **Runtime byte-verify** (required, fail closed): use `VerifySiteBytes` (see §5) to confirm the first 6 bytes at `0x585700` are exactly `55 8B EC 83 E4 F8 83` (or the full expected prologue prefix) in memory before patching. On mismatch: skip hook, emit one-shot receipt `reason=prologue_mismatch` and keep vanilla circle mask.
2. **Install 6-byte detour** at `0x585700`: write `E9 <rel32> 90` (JMP rel32 + NOP pad) = 6 bytes, instruction-boundary safe. Do **not** use a blind 5-byte patch. If using plugin-sdk `InjectHook(PATCH_JUMP)`, only do so with an instruction-aware trampoline sized for >=6 bytes; otherwise use a manual detour/trampoline that steals 6 bytes.
3. **Hook body (DrawRadarMask replacement):**
   - Read active preset (canonical `ui_preset=="V"`) and HUD-only guard (§6). If not V / not HUD context: execute trampoline (stolen 6 bytes + `JMP 0x585706`) to run original vanilla mask.
   - If V + HUD context: draw an **axis-aligned rectangular mask** in radar screen space (replicate the original render-state setup, but emit a rect mask primitive instead of 4 quarter-circle triangle fans), restore the ending state the original leaves (`ALPHATESTFUNCTIONGREATER`), then `ret`. No heap, no per-frame log; SEH-fence the body.
4. **No-call-original for V path is fine** because DrawRadarMask is a self-contained leaf-style mask draw (sets states, draws mask, restores alpha-test func) and has one known caller (`CRadar::DrawRadarMap` only; §6). For SA path, trampoline preserves exact original behavior.
5. **v1.1 fallback (only if artifacts):** if rect mask causes clipping artifacts (disc-clip/rotated sections/gang overlay/blips), add a guarded rect-clip fixup in `ClipRadarPoly`/section path after byte-verifying those sites. Do not start with `DrawRadarSection` rewrite.
6. **Install point:** only after config/preset is readable; install once, branch per call on preset (cheap). One-shot install receipt.

### 4.3 Known expected bytes (runtime verify constants)

Use these as the **expected** runtime bytes for `VerifySiteBytes` (minimum 6 for the detour boundary; 7 also matches `sub esp,...` opcode start but 6 is the safe boundary):

- `0x585700` (DrawRadarMask, 6 bytes): `55 8B EC 83 E4 F8 83`
- `0x585700` (DrawRadarMask, 9 bytes, fuller context): `55 8B EC 83 E4 F8 83 EC 6C`

(Also record 0x586880 call-site confirms target: `E8 74 EE FF FF` at 0x586887 is a rel32 call to 0x585700.)

## 5) Runtime byte-verify method in this project (for U7)

Project already uses runtime byte verification (not blind patching):

- **Helper:** `VerifySiteBytes(DWORD site, const BYTE *expect, size_t count, const char *tag)` — defined in `src/core/main_hooks.cpp:339`, declared in `src/core/main_internal.h:168`. It checks readability (`SafeReadableSpan`), `memcmp`s bytes, logs once on drift (`[hooksite] ... drifted (got ...) - patch SKIPPED`) or unreadable, and returns `false` to fail closed.
- **Usage pattern:** guard before patch/hook install (examples: `main_hooks.cpp` site patches at 0x5BBF6F/0x5BBF83/0x5DADB7/0x5DAE61/0x5DAEC8/0x5901BD/0x748AA8; `main_guards.cpp` 0x7480D6/0x7480E5/0x746924/0x747461/0x746960/0x748E87; `menu_native.cpp:5690/5707/5723` verifies `ProcessMenuOptions`/`SwitchToNewScreen`/`DrawStandardMenus` bytes before `InjectHook`).
- **Hook install pattern (native menu):** `VerifySiteBytes(...)` then `InjectHook(site, hook, PATCH_JUMP)` (`src/core/menu_native.cpp:5740/5748`).
- **Related helpers:** `AddressInGameExe`, `CallSiteOwnedByGameExe`, `SafeReadableSpan` in `src/core/main_hooks.cpp`; prologue-boundary audit precedent `AuditCustomPipeSetupPrologue()` (same file) logs decoded boundary and warns when a 5-byte jump may split an unknown prologue.

**U7 recommendation (fail-closed):** use `VerifySiteBytes` at runtime with the known vanilla bytes from §4.3 before installing the DrawRadarMask detour. Because the on-disk exe here is Hoodlum-repacked (not proven-vanilla), do **not** rely on on-disk pre-verification alone; runtime in-memory verify is the real gate. On mismatch/unreadable: log `[UISkin] radar hook skipped reason=prologue_mismatch` (one-shot) and leave vanilla mask untouched. Also record the actual in-memory bytes in the skip log (VerifySiteBytes already does this).

## 6) HUD-only guard point (DrawRadarMask call context)

### Call chain (gta-reversed, verified against on-disk bytes/call)

- `CHud::DrawRadar` (0x58A330) — HUD orchestrator. Guards (real exe bytes): returns early for `CGame::currArea == 1 or 2` (0x96A7CC). gta-reversed also shows guards for exitEnterState/radar-mode-off/flashing; source shape differs slightly from bytes but role is the same: HUD radar draw entry.
- `CRadar::DrawMap` (gta-reversed 0x586B00) — computes range/origin, calls `DrawRadarMap()` only when `mapShouldDrawn = !CGame::currArea && player->GetAreaCode() == AREA_CODE_NORMAL_WORLD && FrontEndMenuManager.m_nRadarMode != 1`.
- `CRadar::DrawRadarMap` (0x586880) — **only caller of DrawRadarMask** (gta-reversed xref: defined 0x586880, calls DrawRadarMask at first statement; only called from DrawMap). On-disk bytes confirm `0x586887: call 0x585700`.
- `CRadar::DrawRadarMask` (0x585700) — draws circular mask (4 quarter fans). No other callers in gta-reversed.

Menu/fullscreen map path uses `CRadar::DrawRadarSectionMap` (0x586520, rectangular, does **not** call DrawRadarMask) and menu-manager map drawing (`m_bDrawingMap` true). Therefore the DrawRadarMask hook point is naturally HUD-radar-path scoped.

### Candidate HUD-only guards (defensive, for hook body)

| Guard | Address (SA 1.0 US) | Evidence | Recommendation |
|---|---:|---|---|
| `FrontEndMenuManager.m_bDrawingMap` == false | `0xBA67A1` (byte, FrontEndMenuManager base 0xBA6748) | Read by on-disk `TransformRadarPointToScreenSpace` (`mov al,[0xBA67A1]`) and `DrawRadarSprite` (`mov al,[0xBA67A1]`); gta-reversed confirms this is `m_bDrawingMap` (`MenuManager.h` field; set true/false in MenuManager_Pages; used throughout Radar.cpp). Menu map drawing sets it true. | **Primary defensive guard.** Apply square mask only when `m_bDrawingMap == false`. |
| `FrontEndMenuManager.m_bMenuActive` == false | `0xBA67A4` (known) | Plan/gta-reversed field (`MenuManager.h`: `m_bMenuActive`). Menu active during pause menu. | Secondary/optional; be careful not to over-block edge states. Prefer `m_bDrawingMap` for map-vs-HUD distinction. |
| `FrontEndMenuManager.m_bMapLoaded` | `0xBA67C0` (known) | Field exists (`MenuManager.h`). Indicates menu map loaded. | Not sufficient alone; informational. |
| Call-chain scope (no guard) | n/a | Only caller is DrawRadarMap (HUD path). | Rely on this for correctness, but keep `m_bDrawingMap==false` as cheap defensive assert/guard. |
| `CGame::currArea == 0` | `0x96A7CC` | CHud::DrawRadar/DrawMap already gate on interior/world state. | Redundant but harmless; not required. |

**Recommended guard in U7 hook body:** `if (FrontEndMenuManager.m_bDrawingMap) return trampoline/original;` plus preset==V check. This directly distinguishes menu-map drawing from HUD radar drawing and matches existing engine semantics.

## 7) D1–D6 status (recommendation / lock)

| Decision | Status | Recommendation (evidence) |
|---|---|---|
| D1 Scope of "pause menu functions like GTA V" | **Recommend lock (plan default)** | v1 = V-style nav/function inside SkyGFX native settings menu + SA theme, plus square radar HUD; do NOT rewrite SA global pause menu. Evidence: companion §1/§3/§4 shows GTA V is Scaleform + menucept/depth model not portable to SA; SA menu is native CFont/12-slot. |
| D2 "Themed like San Andreas" for V look | **Recommend lock (plan default)** | V layout/navigation model + SA colour/font/copy skin. User follow-up explicitly says "themed like San Andreas". |
| D3 Radar sub-toggle | **Recommend lock (plan default)** | No separate row in v1; radar square implied by `ui_preset=="V"`. Internal guard `UiSkin_WantsSquareRadar()`. Keeps preset simple. |
| D4 Controller tab cycling | **Recommend keep partially open (input-conflict check still needed)** | Q/E + mouse tab click in v1; L1/R1 shoulder only after confirming no SA-menu conflict. Evidence: GTA V uses `PAD_LEFTSHOULDER1/RIGHTSHOULDER1 -> TriggerSwitchPane` (companion §1.2) but menucepting gates are not portable to SA; SA action/input hooks must be checked before enabling L1/R1. |
| D5 ImGui 7-tab structural change | **Recommend lock (plan default)** | None; palette follows ui_preset only. Low risk, matches plan. |
| D6 Row label / binding | **Recommend lock (plan default)** | Row label `UI look`, enum `San Andreas (SA)` / `GTA V (V)`, bound via int proxy synced to `config->uiPreset` string (PresetChoice-sync pattern), key `ui_preset`. Matches follow-up and config design. |

D4 remains the only decision needing a concrete input-binding conflict check during P4 (can be resolved by code inspection of menu input/action handling at implementation time).

## 8) P0 lock summary / fail-closed recommendation

- On-disk exe at the target VAs contains bytes that **plausibly match vanilla SA 1.0 US** function prologues/semantics for all requested radar/HUD addresses, and DrawRadarMap->DrawRadarMask call-chain is confirmed. **But the exe is not a clean vanilla image (Hoodlum/packed/repacked section layout).**
- **Do not trust on-disk-only verification as proof of runtime bytes.** U7 must perform runtime `VerifySiteBytes` against the expected 6-byte prologue (`55 8B EC 83 E4 F8 83`) before installing any detour. On mismatch: fail closed, no hook, one-shot receipt.
- **5-byte JMP at 0x585700 is NOT instruction-boundary safe** (splits 3-byte `and esp,-8`). Use a 6-byte detour (`E9 rel32 90`) or equivalent instruction-aware trampoline.
- Primary hook: `CRadar::DrawRadarMask` 0x585700 (only caller = `CRadar::DrawRadarMap` 0x586880, HUD map path). Defensive guard: skip when `FrontEndMenuManager.m_bDrawingMap` (0xBA67A1) is true.
- D1-D3,D5-D6 can be locked to plan recommendations; D4 stays open pending SA input-conflict check for L1/R1.

## Evidence sources

- On-disk PE/bytes: `pefile` over `E:\games\gtasa_skygfx_plus\gta_sa.exe`; disassembly: `capstone 5.0.1` (x86/32).
- gta-reversed (local): `E:/SDKs/gta-reversed/source/game_sa/Radar.cpp` (DrawRadarMask 0x585700, DrawRadarMap 0x586880, DrawMap 0x586B00, DrawRadarSection 0x586110, DrawRadarSectionMap 0x586520, DrawRadarSprite 0x585FF0), `source/game_sa/Radar.h`, `source/game_sa/Hud.cpp` (CHud::DrawRadar 0x58A330), `source/game_sa/MenuManager.h` (`m_bDrawingMap`, `m_bMenuActive`, `m_bMapLoaded`).
- Project hook pattern: `src/core/main_hooks.cpp` (`VerifySiteBytes`/`SafeReadableSpan`/prologue audit), `src/core/main_internal.h`, `src/core/menu_native.cpp` (VerifySiteBytes + InjectHook PATCH_JUMP).

Hardening note: docs-only; no code edits; no build. No destructive commands.