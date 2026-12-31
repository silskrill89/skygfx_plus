---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - pipeline
  - rxpipeline
  - render-callback
  - custom-pipes
---

# RenderWare Pipeline Architecture

## Overview
RenderWare uses a node-based rendering pipeline called **PowerPipe** (`RxPipeline`). Each geometry type (atomic, world sector) has a chain of nodes that process vertices, apply materials, and submit draw calls.

## Core Concepts

### RxPipeline
- Container for a chain of rendering nodes
- Created via `RxPipelineCreate()`
- Locked, nodes added, then unlocked
- Assigned to atomics or world sectors via plugin data

### RxNodeDefinition
Pre-built nodes for specific operations:
| Node | Purpose |
|------|---------|
| `RxNodeDefinitionGetD3D9AtomicAllInOne()` | Atomic rendering with instancing |
| `RxNodeDefinitionGetD3D9WorldSectorAllInOne()` | World sector rendering |
| `RxNodeDefinitionGetD3D9SkinAtomicAllInOne()` | Skinned atomic rendering |

### RxD3D9AllInOne Callbacks
| Callback | Purpose |
|----------|---------|
| `RxD3D9AllInOneSetInstanceCallBack()` | Geometry instancing (VB creation) |
| `RxD3D9AllInOneSetReinstanceCallBack()` | Geometry update/reinstance |
| `RxD3D9AllInOneSetRenderCallBack()` | Per-instance render callback |
| `RxD3D9AllInOneSetLightingCallBack()` | Lighting computation |

## GTA SA Pipeline IDs

### Rockstar Custom Pipelines
| ID | Pipeline |
|----|----------|
| `0x53F2009A` | Custom Building Pipeline |
| `0x53F2009C` | Custom Building DN Pipeline |
| `0x53F20098` | Skinned mesh (player) |
| `0x53F2009A` | Vehicle pipeline |

### Pipeline Selection
```
Atomic → GetPipelineID()
  → 0x53F2009A: Building pipeline
  → 0x53F2009C: DN building pipeline
  → 0x53F20098: Skinned mesh
  → 0xC02D24: Default vehicle pipe
  → NULL: Check GetExtraVertColourPtr()
```

## Building Pipeline

### Pipeline Creation
```c
CCustomBuildingPipeline__CreateCustomObjPipe_PS2() {
    pipeline = RxPipelineCreate();
    node = RxNodeDefinitionGetD3D9AtomicAllInOne();
    lockedpipe = RxPipelineLock(pipeline);
    RxLockedPipeAddFragment(lockedpipe, NULL, node, NULL);
    RxLockedPipeUnlock(lockedpipe);
    
    node = RxPipelineFindNodeByName(pipeline, node->name, NULL, NULL);
    RxD3D9AllInOneSetInstanceCallBack(node, DNInstance_PS2);
    RxD3D9AllInOneSetReinstanceCallBack(node, reinstance);
    RxD3D9AllInOneSetRenderCallBack(node, RenderCB_Switch);
    
    pipeline->pluginId = RSPIPE_PC_CustomBuilding_PipeID;
}
```

### Render Callback
The building render callback handles:
1. Day/night prelighting interpolation
2. Wet road alpha blending
3. Environment map application
4. UV animation

## Vehicle Pipeline

### Pipeline Creation
```c
CCustomCarEnvMapPipeline__CreateCustomObjPipe() {
    pipeline = RxPipelineCreate();
    node = RxNodeDefinitionGetD3D9AtomicAllInOne();
    // ... similar setup ...
    
    RxD3D9AllInOneSetRenderCallBack(node, CCustomCarEnvMapPipeline__CustomPipeRenderCB);
    pipeline->pluginId = RSPIPE_PC_CustomCar_PipeID;
}
```

### Render Callback
The vehicle render callback handles:
1. Diffuse lighting (ambient + directional)
2. Environment map 1 (standard)
3. Environment map 2 (per-vertex)
4. Specular highlights (dot texture or computed)
5. Dual pass for alpha

## Normal Map Pipeline Integration

### How RpNormMap Hooks In
1. Creates new RxPipeline with normal map node
2. Intercepts render callback via `RxD3D9AllInOneSetRenderCallBack()`
3. Wraps callback to set up tangent-space lighting
4. Generates tangents during instancing

### Pipeline Override Pattern
```c
// Original callback
NormalMapRenderCallBack = originalCallback;

// New callback
RxD3D9AllInOneSetRenderCallBack(node, MyNormalMapRenderCallBack);

// MyNormalMapRenderCallBack:
//   1. Set up lights
//   2. Call NormalMapRenderCallBack(...)
//   3. Unset lights
```

## skygfx Pipeline Architecture

### Pipeline Types
| Type | PS2 | Xbox | GTAIV | Purpose |
|------|-----|------|-------|---------|
| Building | Day/night interpolation | Smooth interpolation | Forward+ | World geometry |
| Vehicle | EnvMap1+2+specular | EnvMap1+2 averaged | Forward+ | Vehicles |
| Grass | Alpha+wind | Alpha+wind | N/A | Vegetation |

### Shader Loading
Shaders are compiled HLSL embedded as RCDATA resources:
```c
makePS(IDR_PS2BUILDINGVS, &ps2BuildingVS);  // Resource ID 102
makeVS(IDR_XBOXBUILDINGVS, &xboxBuildingVS); // Resource ID 123
```

## Render State Management

### Key Render States
| State | Purpose |
|-------|---------|
| `D3DRS_ALPHABLENDENABLE` | Alpha blending |
| `D3DRS_ALPHATESTENABLE` | Alpha testing |
| `D3DRS_ZWRITEENABLE` | Z-buffer writing |
| `D3DRS_ZENABLE` | Z-buffer testing |
| `D3DRS_CULLMODE` | Face culling |

### Texture Stage States
| Stage | Purpose |
|-------|---------|
| 0 | Diffuse texture |
| 1 | Normal map / env map |
| 2 | Lightmap / detail |

## See Also
- [[RenderWare SDK Notes]]
- [[RenderWare Normal Map Plugin]]
- [[RenderWare/RpGeometry and RpAtomic]] — Geometry and atomic data structures
- [[RenderWare/RpMaterial and MatFX]] — Material system and custom plugins
- [[RenderWare/Plugin System]] — Extension data and plugin registration
- [[RenderWare/RwRaster and Textures]] — Texture objects used as pipeline resources
- [[RenderWare/RwFrame and Coordinate Spaces]] — Frame hierarchy for LTM in render callbacks
- [[RenderWare/RwCamera and RpWorld]] — Camera setup and world sector rendering
