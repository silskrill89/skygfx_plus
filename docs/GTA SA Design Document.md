---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# GTA: San Andreas — Engine Design Document
## (Reconstructed from Reverse Engineering & Leaked Sources)

> This document reconstructs what Rockstar North's internal design documentation
> would have looked like for GTA:SA's engine, based on:
> - GTASource leaked/decompiled code
> - gta-reversed project (79% complete)
> - DK22Pac Plugin-SDK struct layouts
> - RenderWare SDK documentation
> - Public GDC talks and postmortems

---

## 1. Executive Summary

**Project**: Grand Theft Auto: San Andreas
**Engine**: RenderWare 3.6 + Custom Extensions
**Platform**: PS2 (primary), Xbox, PC
**Release**: October 2004
**Team Size**: ~50 programmers (estimate)

### Design Goals
- Seamless open world across 3 cities + rural areas
- Vehicle variety (bikes, boats, planes, helicopters)
- Character customization (clothing, tattoos, muscle/fat)
- Gang territory system
- RPG elements (stats, skills, driving/flying/shooting)
- PS2 memory constraints (32MB RAM)

---

## 2. Memory Architecture

### PS2 Memory Map (32MB)
```
0x00000000 - 0x00003FFF  Kernel/Exception vectors
0x00004000 - 0x000FFFFF  Main RAM (game code + data)
0x01000000 - 0x01FFFFFF  Extended RAM (2MB)
0x02000000 - 0x021FFFFF  VRAM (4MB)
```

### PC Memory Layout (from reversed addresses)
```
0x00400000+    Game executable (.text)
0x008E0000+    .data section (globals, config)
0x00B00000+    .bss section (uninitialized)
0x00C00000+    RenderWare globals
0x00C80000+    Game state (weather, camera, etc)
0x00D00000+    Pools (peds, vehicles, objects)
0x01000000+    Stack
```

### Key Global Addresses (PC v1.0 US)
| Address | Type | Purpose |
|---------|------|---------|
| `0x58FFC0` | `void**` | RwEngineInstance |
| `0xC97C28` | `IDirect3DDevice9*` | D3D9 Device |
| `0xC17038` | `GlobalScene` | Render scene |
| `0xB6F028` | `CCamera` | Main camera |
| `0xC81320` | `int16` | Old weather type |
| `0xC8131C` | `int16` | New weather type |
| `0xB7CB5C` | `float` | Time step |
| `0xB70150` | `int16` | Game clock seconds |

---

## 3. Entity System

### Class Hierarchy
```
CPlaceable
├── CEntity
│   ├── CBuilding
│   ├── CDummy
│   ├── CPhysical
│   │   ├── CPed
│   │   │   ├── CPlayerPed
│   │   │   ├── CPedIntelligence
│   │   │   └── CPlayerData
│   │   ├── CVehicle
│   │   │   ├── CAutomobile
│   │   │   ├── CBike
│   │   │   ├── CBoat
│   │   │   ├── CTrain
│   │   │   └── CHeli
│   │   └── CObject
│   └── CCutsceneObject
```

### Entity Sizes (PC v1.0)
| Class | Size | Key Fields |
|-------|------|------------|
| CPlaceable | 0x14 | Matrix pointer |
| CEntity | 0x50 | Type, status, render CB |
| CPhysical | 0x138 | Physics, collision |
| CPed | 0x7C0 | Health, armor, weapons |
| CVehicle | 0xA18 | Engine health, handling |
| CAutomobile | 0xA18+ | Damage model, doors |

### Object Pools
```cpp
// Pool system for all entity types:
CPool<CPed>*       pedPool;          // 0xBA18F0
CPool<CVehicle>*   vehiclePool;      // 0xBA18FC
CPool<CObject>*    objectPool;       // 0xBA1900
CPool<CBuilding>*  buildingPool;     // 0xBA18F4
CPool<CDummy>*     dummyPool;        // 0xBA18F8
```

---

## 4. RenderWare Integration

### RW Version: 3.6 (PC), 3.5 (PS2), 3.4 (Xbox)

### Pipeline System
```
RxPipeline
├── Node: CustomPipeNodeSetup (setup constants)
├── Node: CustomPipeNodeRender (actual drawing)
└── Callback: rxD3D9DefaultRenderCallback (D3D9 specific)
```

### Custom Pipelines (SA-specific)
| Pipeline | Address | Purpose |
|----------|---------|---------|
| `CCustomCarEnvMapPipeline` | `0x5D9880` | Vehicle rendering |
| `CCustomBuildingDNPipeline` | `0x5D6E70` | Building day/night |
| `CCustomBuildingPipeline` | `0x5D6A20` | Simple buildings |
| `CCarFXRenderer` | `0x5D5BD0` | Vehicle effects |
| `CGrassRenderer` | `0x5DC0A0` | Grass rendering |

### Render Callbacks
```cpp
// Each pipeline has a render callback:
void rxD3D9DefaultRenderCallback(RwResEntry* entry, void* object, RwUInt8 type) {
    // 1. Lock vertex buffer
    // 2. Set stream source
    // 3. Set vertex declaration
    // 4. Set pixel shader
    // 5. Set constants (c0-c20)
    // 6. Draw indexed primitive
}
```

### Shader System
- **Vertex Shaders**: SM 2.0, 53 instructions max
- **Pixel Shaders**: SM 2.0, 32 instructions max
- **Constants**: c0-c20 (shared across all pipelines)
- **Textures**: Up to 8 stages (PS2 limited to 4)

### Material Properties
```cpp
struct RpMaterial {
    RwTexture* texture;        // Diffuse texture
    RwRGBA color;              // Diffuse color
    RwUInt32 flags;            // Sort flags
    float ambient;             // Ambient coefficient
    float specular;            // Specular coefficient
    float reflectivity;        // Environment map strength
};
```

---

## 5. Vehicle System

### Vehicle Model Info
```cpp
struct CVehicleModelInfo : CBaseModelInfo {
    // Handling data reference
    int handlingId;
    // Game object type
    int vehicleType;
    // Wheel model
    int wheelModelId;
    // Wheel upgrade class
    int wheelUpgradeClass;
    // Handling flags
    uint32 handlingFlags;
    // Damage flags
    uint32 damageFlags;
    // Component data
    uint16 upgdSpeed;          // Speed upgrade factor
    // Door offsets
    CVector doorOffset[6];
};
```

### Vehicle Rendering
- Environment map on body panels
- Specular highlights (car paint)
- Transparent windows
- Headlight/taillight corona
- Damage deformation (vertex displacement)
- Wheel rotation animation

### Handling Data
```cpp
struct tHandlingData {
    float fMass;
    float fTurnMass;
    float fDragMult;
    CVectorCentreOfMass;
    uint nPercentSubmerged;
    float fTractionMultiplier;
    // ... 50+ more fields
};
```

---

## 6. Pedestrian System

### Ped States
```
PED_IDLE
PED_LOOK_ENTITY
PED_LOOK_HEADING
PED_WANDER_RANGE
PED_WANDER_PATH
PED_SEEK_POS
PED_SEEK_ENTITY
PED_FLEE_POS
PED_FLEE_ENTITY
PED_PURSUE
PED_FOLLOW_PATH
PED_SNIPER_MODE
PED_ROCKETLAUNCHER_MODE
PED_DUMMY
PED_PAUSE
PED_ATTACK
PED_FIGHT
PED_FACE_PHONE
PED_MAKE_CALL
PED_CHAT
PED_MUG
PED_AIMGUN
PED_AI_CONTROL
PED_SEEK_CAR
PED_SEEK_BOAT
PED_FOLLOW_ROUTE
PED_CPR
PED_SOLICIT
PED_BUY_ICE_CREAM
PED_INVESTIGATE
PED_STEP_AWAY
PED_ON_FIRE
PED_CARJACK
PED_CAR_DRIVING
PED_SWIMMING
PED_IN_CAR
PED_PASSENGER
PED_TAXI_PASSENGER
PED_CHASE
PED_THROWING
PED_JETPACK
PED_MANNING
PED_DIE
PED_DEAD
PED_DWELL
PED_PARACHUTE
PED_UNPARACHUTE
PED_FOLLOW
```

### Ped Rendering
- Skin shader with bones
- Blend shapes for face (limited)
- Clothing system (textures)
- Tattoo overlays
- Muscle/fat deformation (vertex scaling)

---

## 7. World System

### Streaming
```cpp
// World is divided into sectors:
// 6000x6000 unit world
// Sectors: 200x200 units each
// Each sector has buildings, vehicles, peds

struct CWorld {
    // Sector grid
    CPtrList* buildingSector[16][16];
    CPtrList* vehicleSector[16][16];
    CPtrList* pedSector[16][16];
    CPtrList* objectSector[16][16];
};
```

### Zones
```cpp
// 3 cities + rural areas:
// Los Santos (south)
// San Fierco (north-west)
// Las Venturas (north-east)
// Blaine County (rural)

struct CZone {
    char name[8];
    float minx, miny, minz;
    float maxx, maxy, maxz;
    int zoneType;          // 0=zone, 1=info, 2=block
    int group;             // gang group
    int gang[6];           // gang density
    int crime[6];          // crime rates
};
```

### Timecycle
```cpp
// 24-hour day/night cycle:
// - Ambient color interpolation
// - Directional light color/direction
// - Fog color/density
// - Sky colors
// - Post-FX parameters

struct CTimecycle {
    int currentHour;
    float interpolation;
    CRGBA ambientColor;
    CRGBA directColor;
    CVector directDir;
    float fogStart;
    float fogRange;
    CRGBA fogColor;
};
```

---

## 8. Audio System

### Audio Architecture
- **Miles Sound System (MSS)**: 3D positional audio
- **Streaming audio**: Music, radio stations
- **SFX**: 3D positioned sound effects
- **Voice**: Ped dialogue, cutscene audio

### Audio Addresses
| Address | Purpose |
|---------|---------|
| `0x8E4AA0` | Audio engine |
| `0x8E4AB0` | 3D audio params |
| `0x8E4AC0` | Music stream |

---

## 9. Scripting System (SCM)

### SCM Architecture
```
SCM (Script Machine)
├── Main thread
├── Mission threads (up to 96)
├── External scripts
└── Local/global variables
```

### Opcode Dispatch Table
```cpp
// Table at 0x8A5A00 (PC v1.0):
// Each entry: { opcode, handler, paramCount }
// opcode: uint16
// handler: function pointer
// paramCount: uint8

// Example opcodes:
// 0x00A5: CREATE_CAR
// 0x00A6: DELETE_CAR
// 0x00D6: SET_COORDINATES
// 0x03C0: PLAY_SOUND
```

### Script Variables
- Global variables: 0x1000+
- Local variables: 32 per mission
- Arrays supported

---

## 10. Collision System

### Collision Data
```cpp
struct CColModel {
    CBox boundingBox;
    CSphere boundingSphere;
    int numSpheres;
    CSphere* spheres;
    int numLines;
    CLine* lines;
    int numBoxes;
    CBox* boxes;
    int numTriangles;
    CColTriangle* triangles;
    int numVertices;
    CVector* vertices;
};
```

### Collision Flags
```
COLFLAG_WEAPON           0x0001
COLFLAG_VEHICLE          0x0002
COLFLAG_OBJECT           0x0004
COLFLAG_BUILDING         0x0008
COLFLAG_BOUND            0x0010
COLFLAG_CAMERA           0x0020
COLFLAG_PED              0x0040
COLFLAG_STAIRS           0x0080
COLFLAG_TREES            0x0100
COLFLAG_OBJECT_DAMAGABLE 0x0200
```

---

## 11. Optimization Techniques

### PS2 Specific
- **Strip rendering**: 32-pixel-wide strips for GS efficiency
- **Dithering**: 4x4 matrix for color banding
- **Frame buffer tricks**: Interlace, half-resolution
- **VU1 microprograms**: Custom vertex processing

### PC Specific
- **LOD system**: 3-4 detail levels per model
- **Occlusion culling**: Portal-based
- **Distance culling**: Sector-based visibility
- **Texture streaming**: Priority-based loading
- **Vertex buffer caching**: ResEntry system

### Memory Management
```
Pool system for all entities:
- Fixed-size pools
- No fragmentation
- Fast allocation/deallocation
- Iteration via index
```

---

## 12. File Formats

### DFF (RenderWare Model)
```
Structure:
├── Texture Dictionary
├── Geometry List
│   └── Geometry (vertices, normals, UVs, material list)
├── Atomic (geometry + frame + pipeline)
└── Frame Hierarchy
```

### TXD (Texture Dictionary)
```
Structure:
├── Texture List
│   └── Texture (raster data, mipmap levels)
└── Native textures (platform-specific)
```

### IMG (Archive)
```
Structure:
├── Directory (2400 entries max)
│   └── Entry (name, offset, size)
└── File data (sector-aligned)
```

### IPL (Instance Pool)
```
Structure:
├── Objects (position, rotation, model ID)
├── Cars (position, rotation, model ID, color)
├── Pickups
└── Zones
```

### IDE (Item Definition)
```
Structure:
├── OBJS (object definitions)
├── TOBJ (timed objects)
├── PATH (path nodes)
├── TXDT (texture dictionaries)
└── CULL (cull zones)
```

---

## 13. Modding Implications

### What Can Be Modified
1. **Models** (DFF) — geometry, materials, bones
2. **Textures** (TXD) — diffuse, normal, specular
3. **Handling** — vehicle physics data
4. **Scripts** (SCM) — mission logic
5. **World** (IPL/IDE) — object placement
6. **Timecycle** — lighting/weather
7. **Audio** — sounds, music

### What Requires Engine Modification
1. **Shaders** — new rendering techniques
2. **Post-FX** — HDR, bloom, DOF
3. **Normal mapping** — requires RW plugin
4. **New entity types** — C++ class extension
5. **Physics** — CryEngine-level destruction

### Hook Points for Graphics Mods
| Address | Purpose | Hook Type |
|---------|---------|-----------|
| `0x5BCF14` | After RwEngine init | InterceptCall |
| `0x5DA610` | Vehicle atomic setup | InjectHook |
| `0x5D7F40` | Building pipe check | InjectHook |
| `0x5D5B80` | Car pipe check | InjectHook |
| `0x756DFE` | D3D9 render callback | InjectHook |
| `0x748CFB` | CGame::Initialise | InterceptCall |

---

## Appendix A: Build Configuration

### PC Build
- **Compiler**: MSVC 6.0 (original), VS 2022 (modern)
- **Target**: x86 (32-bit) PE executable
- **Dependencies**: RenderWare 3.6, D3D9, MSS
- **Memory model**: Flat 32-bit, no ASLR

### PS2 Build
- **Compiler**: EE GCC
- **Target**: MIPS R5900 (Emotion Engine)
- **Dependencies**: RenderWare 3.5, GS (Graphics Synthesizer)
- **Memory model**: 32MB main + 2MB extended

---

*Document reconstructed from reverse engineering efforts.*
*Original Rockstar internal docs are not publicly available.*
