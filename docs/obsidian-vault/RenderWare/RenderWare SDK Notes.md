---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - sdk
  - binary-stream
  - plugin-system
  - section-ids
---

# RenderWare SDK Notes

## RW Version Table
| Platform | GTA III | Vice City | San Andreas |
|----------|---------|-----------|-------------|
| PS2 | 3.1.0.0 | 3.3.0.2 | 3.6.0.3 |
| PC | 3.3.0.2 | 3.4.0.3 | **3.6.0.3** |
| Xbox | 3.5.0.0 | 3.5.0.0 | 3.6.0.3 |
| Android | 3.4.0.5 | 3.4.0.5 | 3.6.0.3 |

## SDK Path
- **Path:** `E:\SDKs\Renderware 3.7 SDK (For Windows) Full\RWSDK37`
- Headers: `...\Graphics\rwsdk\include\d3d9`
- Libs: `...\Graphics\rwsdk\lib\d3d9\release`

## Library ID Stamp Encoding
- Format: `0xVJNBB` where V=version(3 bits), J=major(4 bits), N=minor(4 bits), B=binary(6 bits)
- Library build = `0xFFFF` for all GTA versions
- To create stamp: subtract `0x30000` from version, then pack
- Version `0x36003` build `0xFFFF` → encoded as `0x1803FFFF`

```c
RwUInt32 libraryIDPack(RwUInt32 version, RwUInt32 build) {
    if(version <= 0x31000) return version>>8;
    return (version-0x30000 & 0x3FF00) << 14 | (version & 0x3F) << 16 | (build & 0xFFFF);
}
RwUInt32 libraryIDUnpackVersion(RwUInt32 libid) {
    if(libid & 0xFFFF0000) return (libid>>14 & 0x3FF00) + 0x30000 | (libid>>16 & 0x3F);
    return libid<<8;
}
```

## Binary Stream Format
- Sections: 12-byte header (`uint32 type`, `uint32 size`, `uint32 libraryID`)
- DFF = model files, TXD = texture archives

## Core Section IDs
| ID | Section | Description |
|----|---------|-------------|
| `0x01` | Struct | Generic data for parent |
| `0x02` | String | 4-byte aligned ASCII string |
| `0x03` | Extension | Non-standard extensions container |
| `0x06` | Texture | Texture sampler state |
| `0x07` | Material | Material definition |
| `0x08` | Material List | List of materials |
| `0x0E` | Frame List | List of frames with transforms |
| `0x0F` | Geometry | Platform-independent mesh container |
| `0x10` | Clump | Root section for 3D model |
| `0x12` | Light | Dynamic lights |
| `0x14` | Atomic | Basic render pipeline unit |
| `0x15` | Raster | Platform-dependent texture image |
| `0x16` | Texture Dictionary | Container for texture images |
| `0x1A` | Geometry List | List of geometries |
| `0x1B` | Anim Animation | Animation data |
| `0x1F` | Right To Render | Render pipeline for atomic/material |
| `0x2B` | UV Animation Dictionary | UV animation data |
| `0x2C` | Coll Tree | Collision tree |

## Toolkit Sections (Vendor 0x000002)
| ID | Section |
|----|---------|
| `0x116` | Skin PLG |
| `0x11D` | Collision PLG |
| `0x11E` | HAnim PLG |
| `0x11F` | User Data PLG |
| `0x120` | Material Effects PLG |
| `0x135` | UV Animation PLG |

## World Sections (Vendor 0x000005)
| ID | Section |
|----|---------|
| `0x50E` | Bin Mesh PLG |
| `0x510` | Native Data PLG |

## Rockstar Custom Sections (Vendor 0x0253F2)
| ID | Section |
|----|---------|
| `0xF200` | Atomic Visibility Distance |
| `0xF201` | Clump Visibility Distance |
| `0xF202` | Frame Visibility Distance |
| `0xF2F3` | Pipeline Set |
| `0xF2F5` | TexDictionary Link |
| `0xF2F6` | Specular Material |
| `0xF2F8` | 2d Effect |
| `0xF2F9` | Extra Vert Colour |
| `0xF2FA` | Collision Model |
| `0xF2FB` | GTA HAnim |
| `0xF2FC` | Reflection Material |
| `0xF2FD` | Breakable |
| `0xF2FE` | Frame (name storage) |

## DFF Structure
```
Clump
  ├─ Struct (Clump)
  ├─ Frame List
  │   ├─ Struct (Frame List)
  │   └─ Extension
  ├─ Geometry List
  │   ├─ Struct (Geometry List)
  │   └─ Geometry *
  │       ├─ Struct (Geometry)
  │       └─ Material List
  │           ├─ Struct (Material List)
  │           └─ Material *
  │               ├─ Struct (Material)
  │               ├─ Texture (optional)
  │               │   ├─ Struct (Texture)
  │               │   ├─ String (texture name)
  │               │   ├─ String (mask name)
  │               │   └─ Extension
  │               └─ Extension
  ├─ Atomic *    (draw call)
  ├─ Light *     (dynamic lights)
  ├─ Camera *    (unused in GTA)
  └─ Extension
```

## TXD Structure
```
Texture Dictionary
  ├─ Struct (Texture Dictionary)
  ├─ Raster *
  │   ├─ Struct (Raster)
  │   └─ Extension
  └─ Extension
```

## Key Structure Sizes
- **CVector**: 12 bytes (3 × float)
- **CVector2D**: 8 bytes (2 × float)
- **CWeapon**: 28 bytes
- **CPed**: `0x7C4` (1988) bytes
- **CVehicle**: `0xA18` (2584) bytes

## Env Variables
| Variable | Value |
|---|---|
| `RWSDK36` | `...\include\d3d9` (for GTA SA projects) |
| `RWG36SDK` | `...\rwsdk` (for SilentPatch) |

## See Also
- [[GTA SA Key Addresses]]
- [[SilentPatch Analysis]]
- [[RenderWare/RpGeometry and RpAtomic]] — Geometry binary stream details
- [[RenderWare/RpMaterial and MatFX]] — Material and MatFX stream chunks
- [[RenderWare/Plugin System]] — Plugin stream callbacks
- [[RenderWare/RwRaster and Textures]] — TXD stream structure and raster native data
