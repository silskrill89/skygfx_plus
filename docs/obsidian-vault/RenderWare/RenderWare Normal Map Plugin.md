---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - normal-map
  - tangent-space
  - lighting
  - plugin
---

# RenderWare Normal Map Plugin (RpNormMap)

## Overview
The RpNormMap plugin provides tangent-space normal mapping support for RenderWare Graphics 3.6+. It creates custom RxPipeline instances that handle tangent-space lighting with per-pixel normal perturbation.

## Plugin Attachment
```c
RpNormMapPluginAttach()  // Must be called during plugin initialization
```
- Registers extension data on RpGeometry, RpMaterial, RpAtomic, RpWorld, RpWorldSector
- Creates two RxPipeline instances: static atomics and skinned atomics
- Registers stream callbacks for binary serialization (section ID `0x133`)

## Key API Functions

### Atomic Pipeline
| Function | Purpose |
|----------|---------|
| `RpNormMapAtomicInitialize(atomic, pipeline)` | Attach normal map pipeline to an atomic |
| `RpNormMapAtomicIsInitialized(atomic)` | Check if atomic has normal map pipeline |
| `RpNormMapGetAtomicPipeline(type)` | Get pipeline (0=static, 1=skinned) |

### Material Textures
| Function | Purpose |
|----------|---------|
| `RpNormMapMaterialSetNormMapTexture(material, tex)` | Set normal map texture |
| `RpNormMapMaterialGetNormMapTexture(material)` | Get normal map texture |
| `RpNormMapMaterialSetEnvMapTexture(material, tex)` | Set env map texture |
| `RpNormMapMaterialSetEnvMapCoefficient(material, coef)` | Set env map blend coefficient |
| `RpNormMapMaterialSetEnvMapFrame(material, frame)` | Set env map frame |
| `RpNormMapMaterialModulateEnvMap(material, modulate)` | Enable env map modulation |

### World
| Function | Purpose |
|----------|---------|
| `RpNormMapWorldEnable(world)` | Enable normal mapping for a world |
| `RpNormMapWorldIsEnabled(world)` | Check if world has normal mapping |

### Lighting
| Function | Purpose |
|----------|---------|
| `RpNormMapSetActiveLights(mainLight, ambientLight)` | Set lights for normal map rendering |

## Pipeline Architecture

### Pipeline IDs
- `rpNORMMAPATOMICSTATICPIPELINE` = 1 (static atomics)
- `rpNORMMAPATOMICSKINNEDPIPELINE` = 2 (skinned atomics)

### Render Callback Chain
The plugin intercepts the default D3D9 render callback:
1. `MyNormalMapRenderCallBack` wraps the original callback
2. Sets up directional light via `SetupDirectionalLight()`
3. Calls `RpNormMapSetActiveLights(directional, NULL)`
4. Invokes original render callback
5. Unsets directional light

### Tangent Space Generation
- Tangents are generated during geometry instancing at `0x754E20`
- Uses texture coordinates from `geometry->texCoords[0]`
- Stored in D3D9 vertex buffer alongside position/normal

### Vertex Shader Constants
| Register | Content |
|----------|---------|
| c0-c3 | World-View-Projection matrix |
| c4-c7 | World matrix |
| c8-c11 | View matrix (transpose) |
| c12-c15 | World-View matrix |
| c16 | Light direction (object space) |
| c17 | Light color |
| c18 | Ambient color |
| c19 | Normal map intensity |

### Pixel Shader
- Samples diffuse texture (stage 0)
- Samples normal map texture (stage 1)
- Unpacks normal from [0,1] to [-1,1]
- Computes N·L per-pixel with tangent-space light direction
- Modulates diffuse color by lighting result

## GTA SA Integration

### Memory Addresses
| Address | Variable |
|---------|----------|
| `0xC886E8` | Ambient light (RpLight*) |
| `0xC886F0` | Extra directional lights array |
| `0xC88708` | numExtraDirectionalLights |
| `0xB7CA50` | VectorToSun[3] (time-of-day sun direction) |
| `0xB79FD0` | CurrentTimecycValue |
| `0x8D12C0` | gfNightState (0=day, 1=night) |
| `0xC8867C` | Extra light intensities |

### DK22Pac Plugin Hooks
| Address | Hook | Purpose |
|---------|------|---------|
| `0x5DA610` | `CustomPipeAtomicSetup` | Vehicle atomic setup |
| `0x5D7F40` | `IsCBPCPipelineAttached` | Building pipeline check |
| `0x5D5B80` | `IsCCPCPipelineAttached` | Custom pipeline check |
| `0x5A6B24` | `BuildPlayerTextures` | Player texture composition |
| `0x5A6B30` | `StoreMaterialId` | Material ID tracking |
| `0x5A6D30` | `SetupAtomic` | Player atomic initialization |

### Player Normal Map Texture Composition
Player textures are composed from TXDs in `normalmap_player\` directory:
1. Load TXD by hash (body part ID)
2. Find `_n` suffixed textures (normal maps)
3. Blend torso/legs/face textures by body fat/fitness
4. Compose final normal map texture
5. Set via `RpNormMapMaterialSetNormMapTexture()`

### Lighting Setup
```
Directional Light:
  - Day: directionalMult × (1 - sunColorsContribution) + ambient × sunColorsContribution
  - Night: directionalMult × moonIntensity × nightState
  - Direction: -VectorToSun[timecyc] (day) or fixed moon direction

Ambient Light:
  - Base: 0xC886E8->color × ambientMult
```

## INI Settings (normalmap_byDK.ini)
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

## Limitations
- Only works with skinned atomics (player models) in DK22Pac's implementation
- Buildings and vehicles need custom pipeline integration
- Normal map textures must follow `_n` naming convention
- Environment map settings stored in separate `normalmap_env_settings.dat`

## See Also
- [[RenderWare SDK Notes]]
- [[skygfx Project Status]]
