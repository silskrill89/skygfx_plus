---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# RenderWare Plugin Patterns from re3/reVC

## Overview
The re3 (GTA III) and reVC (GTA Vice City) projects provide fully reversed RenderWare plugin implementations. These patterns are directly applicable to GTA:SA normal mapping integration.

## Key Projects

### re3/reVC (GTAmodding)
- **Repo**: github.com/GTAmodding/re3 (master=re3, miami=reVC)
- **Status**: Fully reversed GTA III and Vice City source code
- **Rendering**: Either original RW (D3D8) or librw (D3D9/OpenGL/GLES)
- **Audio**: MSS (original DLLs) or OpenAL
- **Architecture**: Complete standalone executables (not DLL injection)

### librw (aap)
- **Repo**: github.com/aap/librw
- **Purpose**: Homebrew RenderWare replacement engine
- **Supports**: D3D9, OpenGL 2.1+, OpenGL ES 2.0+
- **Used by**: re3, reVC as rendering backend
- **Key insight**: RW plugins are implemented as shared libraries with standard entry points

### gta-reversed (GTA Hackers)
- **Repo**: github.com/gta-reversed/gta-reversed
- **Status**: ~79% reversed GTA:SA (556/700 classes, 7965 functions)
- **Architecture**: DLL injection replacing functions via hooking
- **Build**: CMake, C++23, MSVC
- **Key insight**: Shows how to hook RW functions in SA specifically

## RenderWare Plugin Architecture

### Plugin Registration Pattern
```cpp
// RW plugins follow this pattern:
RpWorldPlugin* RpWorldPluginInit(void) {
    // Register plugin with RW
    // Return plugin structure
}

// Plugin is registered during RwEngineInit
// via the plugin offset system:
RwInt32 pluginOffset = RpWorldPluginRegister();
```

### Plugin Offset System
RW uses offset-based plugin data storage:
```cpp
// Each plugin gets an offset in the object's extra data
RwInt32 pluginOffset = RpWorldPluginRegister();

// Access plugin data via offset:
MyPluginData* data = RWPLUGINOFFSET(MyPluginData, object, pluginOffset);

// Or with the macro:
RpAtomicGetPluginData(atomic, MyPluginData);
```

### SA Plugin Addresses (v1.0 US)
| Plugin | Register Function | Offset Variable |
|--------|-------------------|-----------------|
| Breakable | `0x5DA0A0` | `0xC97B48` |
| Collision | `0x5DA1E0` | `0xC97B4C` |
| Pipeline | `0x5D9880` | `0xC97B3C` |
| AnimBlend | `0x5D6380` | `0xC97B38` |
| NormMap | Not in SA | External DLL |

### Normal Map Plugin (Not Native to SA)
The normal map plugin (rpnormmap) is NOT part of GTA:SA's RenderWare. It was added by DK22Pac's normalmap_byDK.asi as a separate RW plugin. Key facts:
- Functions are in a separate DLL, not in gta_sa.exe
- Cannot use EAXJMP wrappers without runtime address discovery
- Must find addresses at runtime (Cheat Engine / IDA)

## Rendering Pipeline Patterns

### Default Render Callback
```cpp
// SA's default D3D9 render callback:
void rxD3D9DefaultRenderCallback(RwResEntry* entry, void* object, RwUInt8 type) {
    // 1. Set vertex/pixel shaders
    // 2. Set textures
    // 3. Set constants (WVP, lighting, material)
    // 4. Draw mesh
}
```

### Custom Pipeline Registration
```cpp
// SA's custom car pipeline:
RxPipeline* CCustomCarEnvMapPipeline::CreatePipeline(void) {
    RxPipeline* pipe = RxPipelineCreate();
    // Set node structure
    // Add render callback
    return pipe;
}
```

### Shader Constant Layout (SA)
| Register | Content | Set By |
|----------|---------|--------|
| c0 | Combined WVP matrix | `rxD3D9DefaultRenderCallback` |
| c4 | Ambient light color | `CCustomCarEnvMapPipeline` |
| c5-c11 | Direct light colors | `CCustomCarEnvMapPipeline` |
| c12-c18 | Direct light directions | `CCustomCarEnvMapPipeline` |
| c19 | Material diffuse color | `CCustomCarEnvMapPipeline` |
| c20 | Surface properties | `CCustomCarEnvMapPipeline` |

## Code Patterns for SA Integration

### Pattern 1: Hooking RW Functions
```cpp
// Use WRAPPER macro for known addresses:
WRAPPER RpAtomic* CCustomCarEnvMapPipeline__CustomPipeAtomicSetup(RpAtomic* atomic) {
    EAXJMP(0x5DA610);
}

// Use InjectHook for mid-function hooks:
InjectHook(0x5DA610, MyHook, PATCH_JUMP);
```

### Pattern 2: InterceptCall Pattern
```cpp
// Intercept function calls at call sites:
void (*OriginalFunc)(void);
InterceptCall(&OriginalFunc, MyFunc, 0xADDRESS);

// OriginalFunc is set to the original function pointer
// MyFunc receives control, can call OriginalFunc
```

### Pattern 3: Memory Patching
```cpp
// Patch constants in game code:
Patch<float>(0xADDRESS+1, 78.0f);

// Patch function pointers:
*(void**)0xADDRESS = (void*)MyFunction;

// NOP instructions:
Nop(0xADDRESS, 2);
```

### Pattern 4: EAXJMP (Direct Jump)
```cpp
// Jump directly to game function (no hook):
WRAPPER ReturnType FunctionName(Params) {
    EAXJMP(0xADDRESS);
}

// WARNING: If this address is hooked, creates infinite loop!
// Must use trampoline (MinHook) if hooking same address
```

## Lessons for SA Normal Map Integration

### What re3/reVC Teaches Us
1. **RW plugins are modular** — each plugin registers itself and gets an offset
2. **Plugin data is stored inline** — extra data appended to RW objects
3. **librw provides a clean reference** — shows how RW internals work
4. **Cross-platform is possible** — re3/reVC run on Windows/Linux/Mac/Android

### What gta-reversed Teaches Us
1. **SA's RW is version 3.6** — slightly different from VC's 3.4
2. **Plugin offsets are global variables** — stored at known addresses
3. **Render callbacks are the hook point** — intercept drawing, not data
4. **SEH is used for crash recovery** — can catch and continue

### What We Need for SA Normal Maps
1. **Runtime address discovery** — find rpnormmap functions at startup
2. **Proper trampolines** — MinHook for instruction-length-aware hooks
3. **Config struct discipline** — never shift existing fields
4. **No extern "C" exports** — avoid symbol conflicts with SilentPatch
