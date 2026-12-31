---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# Crash Analysis: 0x4C9FB5 / 0x40890A — normmap_stubs symbol conflicts and config shift

Two crash analysis documents merged from SKYGFXPLUS_DOCS. Covers the dual-crash sequence during CGame::Initialise when skygfx.asi is loaded, root cause in normmap_stubs symbol conflicts, and the config struct shift investigation.

---

# Crash Analysis: 0x4C9FB5 and 0x40890A

## Summary
Two sequential crashes during `CGame::Initialise` when skygfx.asi is loaded. The first crash is caught by skygfx's SEH handler, but the second crash (at 0x40890A) is fatal and kills the process.

## Crash 1: 0x4C9FB5 (Caught by SEH)

### Registers
```
EAX=0x00000034  EBX=0x13DAF3C4  ECX=0x64616F72  EDX=0x0177F688
ESI=0x13DAF390  EDI=0x0177F760  EBP=0x64616F72  ESP=0x0177F61C
```

### Analysis
- **ECX = EBP = 0x64616F72** = ASCII "road" — a corrupted pointer being treated as a struct base
- **vehicleStoreCount = 0** — no vehicles loaded yet, crash during CGame::Initialise vehicle model loading
- **EAX = 0x34 (52)** — likely a struct size or field offset
- The address 0x4C9FB5 is in the vehicle model loading/processing code
- The "road" string in registers suggests a model name pointer was corrupted into a struct base pointer

### Root Cause Chain
1. skygfx hooks `0x5BCF14` → `afterStreamIni` (post-RwEngine init)
2. skygfx hooks `0x7491C0` → `myDefaultCallback` (render callback)
3. skygfx hooks `0x5BF8EA` → `CPlantMgr_Initialise` (vegetation)
4. skygfx hooks `0x756DFE` → `rxD3D9DefaultRenderCallback_Hook` (D3D9 render)
5. skygfx hooks `0x5DADB7` → `fixSeed` (RNG)
6. **One or more of these hooks corrupts state** that manifests during vehicle loading

### Config Struct Shift (Initially Suspected, Later Ruled Out)
The Normal Mapping fields were inserted between `ivExposure` and the weather section in the Config struct, shifting all subsequent fields by 16 bytes. This was fixed by moving them to the end of the struct. However, the crash persisted after this fix, indicating the Config struct shift was NOT the primary cause.

## Crash 2: 0x40890A (Fatal)

### Registers
```
EAX=0x00000100  EBX=0x00000002  ECX=0x00000001  EDX=0x00000502
ESI=0x008E62DC  EDI=0x0000161C  EBP=0x00000000  ESP=0x0177F714
```

### Analysis
- **Reading from 0x000000000000000A** = null pointer + offset 0xA
- **EBP = 0** — base pointer is null, suggesting a failed struct lookup
- **ESI = 0x008E62DC** — in .data section, possibly a global config/handling data
- This crash happens AFTER the first crash is caught by SEH
- The game tries to continue but encounters corrupted state from the first crash

## What Was Tried

### Attempt 1: Disable 0x4C88F0→0x5DA610 hook
- **Result**: Same crash — this hook was NOT the cause

### Attempt 2: Move Normal Mapping fields to END of Config struct
- **Result**: Same crash — Config struct shift was NOT the primary cause

### Attempt 3: Restore backup_original source entirely
- **Result**: Pending testing — this is the most complete revert

## Key Findings

### 1. The backup_original Also Has Issues
The backup_original source references symbols that don't exist without normmap_stubs.cpp:
- `RpNormMapPluginAttach` — not in game exe, was provided by normmap_stubs.cpp
- `RpNormMapAtomicIsInitialized` — not in game exe
- `RpNormMapMaterialGetNormMapTexture` — not in game exe
- `myPluginAttach` — undefined anywhere
- `DrawUnifiedDebugMenu` — in debugmenu_ui.cpp (commented out of vcxproj)

### 2. normmap_stubs.cpp Was the Original Problem
The original normmap_stubs.cpp exported `extern "C"` functions with the same names as the game's internal RW plugin functions. Windows DLL loader treats exports as process-wide, so SilentPatch (which hooks the same addresses) resolved to our stubs instead of the game's code, corrupting the stack.

### 3. The Crash May Be Pre-Existing
If the backup_original source ALSO crashes (which is possible given the undefined symbols), the crash may have been present before any of our changes. The original aap's skygfx may need specific build configurations that the backup_original doesn't match.

## Current Approach
Restored backup_original source files (skygfx.h, main.cpp, gta.cpp, postfx.cpp) with minimal compile fixes. This should match aap's skygfx as closely as possible.

---

# Crash Analysis: 0x4C9FB5 / 0x40890A — normmap_stubs symbol conflicts

## The Crash

```
GTA: San Andreas: gta_sa.exe - Application Error
The instruction at 0x000000000040890A referenced memory at 0x000000000000000A.
The memory could not be read.
```

Two crashes in sequence:
1. **0x4C9FB5** — ACCESS_VIOLATION, EBP=ECX=0x64616F72 ("road" ASCII), caught by SEH handler
2. **0x40890A** — NULL+0xA dereference, fatal (game killed)

---

## Root Cause

**`normmap_stubs.cpp` exports `extern "C"` functions with names that clash with the game's own RW SDK internal functions.**

### How it happens

`normmap_stubs.cpp` defines forwarding stubs like:
```cpp
extern "C" {
    bool RwTextureDestroy(int a1){ ... }
    int RwEngineRegisterPlugin(...){ ... }
    int RpMaterialRegisterPluginStream(...){ ... }
    // ... 50+ functions
}
```

These are `extern "C"` — they get **exported from the DLL** as named symbols. When `skygfx.asi` is loaded into the game process, the Windows DLL loader adds these exports to the process-wide export symbol table.

**SilentPatchSA.asi** (and potentially other ASI plugins) hooks game functions by resolving them from the process. When SilentPatch looks up `RwTextureDestroy` or `RwEngineRegisterPlugin` by name, it finds **skygfx's forwarding stubs** instead of the game's internal functions.

This causes SilentPatch's hooks to redirect to skygfx's stubs, which then call the game's hardcoded addresses — but SilentPatch has already patched those addresses. The result is:
- Stack corruption (EBP/ECX overwritten with string data like "road")
- Null pointer dereferences downstream

### Why the backup_original seemed to work

The backup_original source does NOT have `normmap_stubs.cpp`. It declares the few rpnormmap functions it needs as local `extern "C"` forward declarations inside function scope:
```cpp
extern "C" bool RpNormMapPluginAttach(void);
extern "C" RwTexture* RpNormMapMaterialGetNormMapTexture(const RpMaterial* material);
```

These are NOT exported from the DLL — they're just local declarations that the linker resolves to the game's own code at the hardcoded addresses. No symbol collision occurs.

### Why `rpnormmap.lib` was also removed

Linking `rpnormmap.lib` into the DLL pulls in the full rpnormmap plugin code. This code references `RwEngineInstance` and other RW globals. Since `main.cpp` defined `extern "C" void *RwEngineInstance = NULL;` to satisfy the linker, the rpnormmap code would use a NULL pointer instead of the game's actual engine pointer.

Additionally, `rpnormmap.lib` may export additional symbols that clash with the game's own code.

---

## What was tried and why it failed

### Attempt 1: Disable trampoline at 0x5DA610
**Why:** The trampoline copied 5 raw bytes from 0x5DA610 but x86 instructions don't align to 5 bytes. The function prologue is `push ebp(1) + mov ebp,esp(2) + sub esp,XX(3) = 6 bytes`. The 5-byte copy splits the `sub esp` instruction, turning JMP offset bytes into garbage code.

**Result:** Still crashed at 0x4C9FB5. The trampoline was NOT the root cause — normmap_stubs symbol conflicts were.

### Attempt 2: Revert to backup_original's direct-call approach
**Why:** The backup_original calls `CCustomCarEnvMapPipeline__CustomPipeAtomicSetup(atomic)` directly (which is `EAXJMP(0x5DA610)` in gta.cpp) instead of using a trampoline.

**Problem discovered:** `EAXJMP(0x5DA610)` jumps to 0x5DA610, which is hooked to `CustomPipeAtomicSetup_Hook`. The hook calls the wrapper which jumps back to 0x5DA610 — **infinite JMP loop**. However, since JMPs don't push to the stack, this is a hang, not a crash. The crash at 0x4C9FB5 is a separate issue caused by the symbol conflicts.

### Attempt 3: Remove normmap_stubs.cpp + rpnormmap.lib (THE FIX)
**Result:** Eliminates all `extern "C"` symbol exports that clash with game/SilentPatch. The game's own rpnormmap plugin handles normal mapping natively — skygfx doesn't need to re-export those functions.

---

## Key lesson

**Never define `extern "C"` functions in an ASI/DLL that share names with the host game's internal functions.** The Windows DLL loader treats exports as process-wide symbols. If another plugin (SilentPatch, modloader, etc.) resolves functions by name, it will find your DLL's exports instead of the game's code.

This applies to ANY game mod DLL that hooks into a game with a large modding ecosystem (GTA SA, GTA IV, etc.).

---

## Lessons Learned

### For GTA SA Graphics Modding
1. **Never add `extern "C"` exports to an ASI/DLL that share names with host game functions** — Windows DLL loader treats all exports as process-wide symbols
2. **Config structs with fixed memory offsets are fragile** — any field insertion shifts all subsequent fields, causing silent memory corruption
3. **RW plugin functions (RpNormMap*) are in separate DLLs** — they're not in gta_sa.exe, can't be called directly without finding their runtime addresses
4. **SilentPatch hooks many of the same addresses** — any hooking must account for SP's hooks to avoid conflicts
5. **The SEH crash handler allows partial game state** — but corrupted state from crash 1 causes crash 2 (fatal)

### For Future Normal Map Integration
1. Find rpnormmap function addresses at runtime (Cheat Engine / IDA on running process)
2. Use MinHook for proper trampolines (instruction-length-aware)
3. Never hook 0x5DA610 without a proper trampoline — the backup's EAXJMP(0x5DA610) creates infinite loop when hooked
4. Normal map fields in Config struct must be at the END to avoid shifting existing fields

## Files involved

| File | Role |
|------|------|
| `normmap_stubs.cpp` | **REMOVED FROM BUILD** — was exporting 50+ `extern "C"` symbols that clashed with game/SilentPatch |
| `main.cpp` line 14 | **REMOVED** — `extern "C" void *RwEngineInstance = NULL;` caused rpnormmap code to use NULL engine pointer |
| `main.cpp` line 13 | **REMOVED** — `#include <rpnormmap.h>` pulled in rpnormmap declarations |
| `skygfx.vcxproj` | `rpnormmap.lib` removed from AdditionalDependencies; `normmap_stubs.cpp` commented out |
| `gta.cpp:137` | `CCustomCarEnvMapPipeline__CustomPipeAtomicSetup` — EAXJMP wrapper to game's CustomPipeAtomicSetup at 0x5DA610 |
| `MemoryMgr.h:6` | `EAXJMP(a)` macro — `mov eax, a; jmp eax` |
