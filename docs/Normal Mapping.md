---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# Normal Mapping

## Overview

SkyGFX Plus integrates DK22Pac's normal map plugin for player models and provides hooks for building/vehicle normal mapping using RenderWare's RpNormMap plugin.

## Architecture

### RpNormMap Plugin
RenderWare's built-in normal mapping plugin creates custom RxPipeline instances that handle tangent-space lighting.

```c
RpNormMapPluginAttach()  // Called during initialization
```

- Creates two pipelines: static atomics (1) and skinned atomics (2)
- Generates tangent vectors during geometry instancing
- Uses vertex shader constants for light direction/color
- Pixel shader samples normal map and computes per-pixel lighting

### Pipeline Flow
```
Atomic Rendering:
  ├─ GetPipelineID()
  │   ├─ Normal Map Pipeline (0x133 section ID)
  │   │   ├─ SetupDirectionalLight()
  │   │   ├─ RpNormMapSetActiveLights()
  │   │   ├─ Render with normal map shader
  │   │   └─ UnsetDirectionalLight()
  │   └─ Default Pipeline (PS2/Xbox/GTAIV)
  └─ Draw call
```

## Player Normal Maps

### Source
Normal map textures are loaded from `normalmap_player\` directory:
- TXD files named by body part hash
- Textures suffixed with `_n` (e.g., `torso_n`)
- Blended by body fat/fitness/ripped parameters

### Texture Composition
```
1. Load TXD by hash (body part ID)
2. Find _n suffixed textures
3. Blend torso/legs/face by body parameters
4. Compose final normal map
5. Set via RpNormMapMaterialSetNormMapTexture()
```

### Body Parts
| Part | Hash Range | Textures |
|------|------------|----------|
| Torso | 4-12 | torso_n, torso_fat_n, torso_ripped_n |
| Legs | 0,2 | legs_n, legs_fat_n, legs_ripped_n |
| Head | 1 | face_n, face_fat_n |
| Feet | 3 | feet_n |
| Extra | 13-17 | necklace_n, watch_n, glasses_n, hat_n |

### Lighting
Directional light setup:
- **Day**: `directionalMult × (1 - sunColorsContribution) + ambient × sunColorsContribution`
- **Night**: `directionalMult × moonIntensity × nightState`
- **Direction**: `-VectorToSun[timecyc]` (day) or fixed moon direction

Ambient light:
- Base: `0xC886E8->color × ambientMult`

## Building Normal Maps

### Status
Building normal mapping is **not yet implemented** in skygfx_plus.

### Planned Integration
Would hook into existing building pipeline:
```c
// In buildingPipe.cpp render callback:
if(iCanHasBuildingNormalMap && hasNormalMap(atomic)) {
    // Set up tangent-space lighting
    // Sample normal map texture
    // Apply to diffuse lighting
}
```

### Requirements
1. Normal map textures in TXD files (convention: `texture_n`)
2. Tangent vector generation (already in RW3.6)
3. Custom pixel shader for per-pixel normal perturbation

## Vehicle Normal Maps

### Status
Vehicle normal mapping is **not yet implemented** in skygfx_plus.

### Planned Integration
Would hook into vehicle pipeline:
```c
// In vehiclePipe.cpp render callback:
if(iCanHasVehicleNormalMap && hasNormalMap(atomic)) {
    // Set up tangent-space lighting
    // Sample normal map texture
    // Apply to diffuse + env map lighting
}
```

### Requirements
1. Normal map textures in vehicle TXDs
2. Integration with existing env map system
3. Dual-pass support for alpha

## Configuration

### skygfx.ini
```ini
[SkyGfx]
enableNormalMaps=1          ; Master enable
normalMapIntensity=1.0      ; Normal map strength
normalMapPlayerOnly=1       ; Only apply to player
normalMapBuilding=1         ; Enable for buildings
normalMapVehicle=1          ; Enable for vehicles
normalMapDebug=0            ; Debug visualization
normalMapDebugMode=0        ; Debug mode (0=normal, 1= tangent, 2=binormal)
```

### normalmap_byDK.ini
```ini
[GENERAL]
UpdateSettingsEachFrame=0

[AMBIENT]
AmbientMultR=1.0
AmbientMultG=1.0
AmbientMultB=1.0

[DIRECTIONAL]
DirectionalMultR=0.5
DirectionalMultG=0.5
DirectionalMultB=0.5
UseSunColors=1
SunColorsContribution=0.3
MoonIntensity=0.2
```

## Debug Menu

### Controls
| Control | Purpose |
|---------|---------|
| Normal Mapping Enable | Toggle all normal mapping |
| Normal Map Intensity | Adjust strength (0.0-2.0) |
| Player Only | Restrict to player models |
| Building Normal Maps | Toggle building NM |
| Vehicle Normal Maps | Toggle vehicle NM |
| Debug Mode | Visualize normals/tangents |

### Debug Visualization
| Mode | Output |
|------|--------|
| 0 | Final lit result |
| 1 | Normal vectors (RGB) |
| 2 | Tangent vectors (RGB) |
| 3 | Binormal vectors (RGB) |

## Known Limitations
1. Player normal maps require `normalmap_player\` directory with TXD files
2. Building/vehicle normal maps not yet implemented
3. Normal map textures must follow `_n` naming convention
4. Environment map settings stored in separate file
5. Only works with skinned atomics (player) in current implementation

## See Also
- Pipelines/Overview (SKYGFXPLUS_DOCS)
- [[Vehicle Pipeline]]
- [[Building Pipeline]]
