---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - material
  - matfx
  - texture
  - specular
  - reflection
---

# RpMaterial and Material Effects (MatFX)

## RpMaterial

The material struct defines surface appearance — color, texture, and surface properties.

### Struct Layout (RW 3.6)

```cpp
struct RpMaterial {
    RwTexture    *texture;       // Primary diffuse texture
    RwRGBA        color;         // Material color (RGBA)
    RwSurfaceProperties surfProps; // Ambient/specular/diffuse coefficients
    RwBool        isTextured;    // Whether texture is present
    void         *privateData;  // Plugin extension data
    RwInt32       refCount;     // Reference count
};
```

Total size: 36 bytes (RW 3.6 x86).

### RwRGBA Color

```cpp
struct RwRGBA {
    RwUInt8 red;
    RwUInt8 green;
    RwUInt8 blue;
    RwUInt8 alpha;
};
```

GTA SA uses `color.alpha` as opacity. Setting `alpha < 255` enables alpha blending for transparent geometry (glass, foliage, fences).

### RwSurfaceProperties

```cpp
struct RwSurfaceProperties {
    float ambient;    // Ambient coefficient (typically 0.0-1.0)
    float specular;   // Specular coefficient (typically 0.0-100.0)
    float diffuse;    // Diffuse coefficient (typically 0.0-1.0)
};
```

**GTA SA abuse**: R\* stores custom pipeline configuration data by reinterpreting `specular` as a `RwUInt32` bitfield:

```cpp
// Building pipeline pass configuration
#define CBMATFX_GET_PASS_CFG(spec)  ((spec) & 7)
#define CBMATFX_SET_PASS_CFG(spec, cfg)  ((spec) = ((spec) & ~7) | (cfg))

// Vehicle pipeline pass configuration  
#define GET_PASS_CFG(spec)  ((spec) & 7)
#define SET_PASS_CFG(spec, cfg)  ((spec) = ((spec) & ~7) | (cfg))
```

Pass configuration bits:
| Value | Building Pipe | Vehicle Pipe |
|-------|--------------|--------------|
| 0 | Base diffuse | Base diffuse |
| 1 | Env map 1 | Env map 1 |
| 2 | Env map 2 | Env map 2 |
| 3 | Specular map | Specular map |
| 4+ | Reserved | Reserved |

## RpMaterialList

```cpp
struct RpMaterialList {
    RpMaterial **materials;   // Material pointer array
    RwInt32      numMaterials; // Material count
    RwInt32      space;       // Allocated space
};
```

Stored in `RpGeometry.matList`. Meshes reference materials by index into this array.

## Material Effects Plugin (MatFX)

The standard RW material effects plugin (`rpmatfx`) provides additional texture layers and effects:

### MatFX Types

```cpp
enum RpMatFXType {
    rpMATFXTYPENONE,        // 0: No effect
    rpMATFXTYPENULL,        // 1: Null effect
    rpMATFXTYPEBUMPMAP,     // 2: Bump mapping
    rpMATFXTYPEENVMAP,      // 3: Environment mapping
    rpMATFXTYPEDUALPASS,    // 4: Dual-pass (2 textures)
    rpMATFXTYPEUVTRANSFORM, // 5: UV animation
    rpMATFXTYPEMAX
};
```

### MatFX Data per Material

```cpp
struct RpMatFXMaterialData {
    RpMatFXType   effectType;    // Active effect type
    RwTexture    *texture1;      // Effect texture layer 1 (env map / bump / dual)
    RwTexture    *texture2;      // Effect texture layer 2 (dual pass / bump detail)
    void         *effectData;    // Type-specific parameters
};
```

### Type-Specific Parameters

**Bump Map:**
```cpp
struct RpMatFXBumpMapData {
    float   bumpCoefficient;  // Bump intensity
    float   bumpHeight;       // Height scale
    RwFrame *bumpFrame;       // Frame for UV perturbation
};
```

**Environment Map:**
```cpp
struct RpMatFXEnvMapData {
    float   envCoefficient;  // Blend intensity (0-1)
    RwFrame *envFrame;       // Frame for reflection vector
};
```

**Dual Pass:**
```cpp
struct RpMatFXDualPassData {
    float   blendCoefficient; // Blend factor between passes
    RwBlendMode srcBlend;      // Source blend mode
    RwBlendMode destBlend;     // Dest blend mode
};
```

**UV Transform:**
```cpp
struct RpMatFXUVTransformData {
    float   uScale, vScale;  // UV scale
    float   uOffset, vOffset; // UV offset
    float   uAngle;           // Rotation in radians
    float   uAnimSpeed, vAnimSpeed; // Animation speed
};
```

### MatFX Functions

| Function | Address | Purpose |
|----------|---------|---------|
| `RpMatFXMaterialSetEffects` | SDK | Set effect type |
| `RpMatFXMaterialSetTexture` | SDK | Set effect texture layer |
| `RpMatFXMaterialSetEnvMapCoefficient` | SDK | Set env map blend |
| `RpMaterialSetTexture` | SDK | Set base diffuse texture |
| `RpMaterialSetColor` | SDK | Set material color |

### GTA SA MatFX Usage

GTA SA does **not** use `rpmatfx` directly for most custom pipeline effects. Instead:

1. **Environment maps**: Stored via the Reflection Material plugin (`0x0253F2FC`) — a custom plugin that stores a texture reference and blend coefficient on `RpMaterial`.
2. **Specular maps**: Stored via the Specular Material plugin (`0x0253F2F6`) — custom plugin.
3. **Dual pass**: Handled entirely in the custom rendering callback, not via MatFX dual pass.

The standard MatFX plugin is present in RW but GTA SA's custom pipelines bypass it for performance and platform-specific behavior.

## R\* Custom Material Plugins

### Specular Material Plugin (0x0253F2F6)

```cpp
struct CustomSpecMapMaterialData {
    RwTexture *specTexture;       // Specular map texture
    float      specIntensity;     // Specular highlight intensity
    float      specPower;         // Specular power (shininess)
    RwUInt32   uvAnimFlags;       // UV animation flags
};
```

Stored on `RpMaterial`. The specular texture is sampled in vehicle and building custom pipe render callbacks.

### Reflection Material Plugin (0x0253F2FC)

```cpp
struct CustomReflectionMaterialData {
    RwTexture *envTexture;        // Environment map texture
    float      envCoefficient;    // Blend coefficient (0.0-1.0)
    float      envShininess;      // Fresnel-like shininess
    RwFrame   *envFrame;          // Frame for cubemap orientation
};
```

### Extra Vertex Color (0x0253F2F9)

Stored on `RpGeometry`. Provides the second vertex color set for day/night interpolation. 4 bytes per vertex (RwRGBA).

## Material Pool

Materials are allocated from a fixed-size pool:

```
Pool:  MaterialPool
Size:  8000 entries (GTA SA default)
Access: RpMaterialCreate() → allocates from pool
        RpMaterialDestroy() → returns to pool
```

`RpMaterialCreate()` creates a material with:
- Color: white (255,255,255,255)
- Texture: NULL
- Surface properties: ambient=0.0, specular=0.0, diffuse=1.0
- Ref count: 1

## Texture Layer Binding

### Standard RW Texture Layer Binding

| Layer | Semantic | GTA SA Usage |
|-------|----------|--------------|
| 0 | Diffuse | Base color texture |
| 1 | Normal/Env | Normal map (normmap plugin) or env map (custom pipes) |
| 2 | Specular | Specular mask |
| 3+ | Reserved | Unused |

### In Custom Pipelines

The vehicle and building render callbacks bind textures per-pass:

```cpp
// Vehicle pipe texture binding order
Pass 0 (diffuse):
  stage 0 → material->texture (diffuse)

Pass 1 (env map 1):
  stage 0 → reflectionMaterial.envTexture

Pass 2 (specular):
  stage 0 → specularMaterial.specTexture
```

## Memory Locations

Key GTA SA material function addresses:

| Address | Function |
|---------|----------|
| `0x5D5B80` | `IsCCPCPipelineAttached()` — check if custom vehicle pipe |
| `0x5D7F40` | `IsCBPCPipelineAttached()` — check if custom building pipe |
| `0x5A6B30` | `StoreMaterialId()` — player material ID tracking |
| `0x5BE3C0` | `RpMaterialCreate()` |
| `0x58FDE0` | `RpMaterialDestroy()` |
| `0x58D050` | `RpMaterialSetTexture()` |
| `0x58D6C0` | `RpMaterialSetColor()` |

## See Also

- [[RenderWare/RpGeometry and RpAtomic]] — Geometry and atomic structures
- [[RenderWare Pipeline Architecture]] — How custom pipes use material data
- [[RenderWare/RwRaster and Textures]] — How textures are stored and loaded
- [[RenderWare SDK Notes]] — Plugin section IDs for serialization
- [[RenderWare Normal Map Plugin]] — RpNormMap material extensions
