---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - version-history
  - rw3
  - rw4
  - api-changes
---

# RenderWare Version History

## Overview
RenderWare Graphics was developed by Criterion Software from 1993 to 2006. Each GTA game used a specific version, with significant API changes between major versions.

## Version Table (GTA Games)

| Game | PS2 | PC | Xbox | Android |
|------|-----|-----|------|---------|
| GTA III | 3.1.0.0 | 3.3.0.2 | 3.5.0.0 | 3.4.0.5 |
| Vice City | 3.3.0.2 | 3.4.0.3 | 3.5.0.0 | 3.4.0.5 |
| San Andreas | **3.6.0.3** | **3.6.0.3** | **3.6.0.3** | **3.6.0.3** |

> [!note]
> Japanese PC GTA III uses RW 3.4.0.3 (same as VC)

## Binary Stream Encoding

Library ID stamp format: `0xVJNBB`
- V (3 bits): RenderWare major version
- J (4 bits): Major revision
- N (4 bits): Minor revision
- B (6 bits): Binary revision (0xFFFF for all GTA)
- Build: 0xFFFF

### Encoding Examples
```
3.0.0.3 → 0x0003FFFF
3.1.0.0 → 0x00000310 (no 0x30000 subtracted in old format)
3.1.0.1 → 0x0401FFFF (some GTA III files)
3.3.0.2 → 0x0C02FFFF
3.4.0.3 → 0x1003FFFF
3.6.0.3 → 0x1803FFFF
```

### Reading Version
```c
// Check upper 16 bits: if zero, use old format (pre-3.1)
if(libid & 0xFFFF0000) {
    version = (libid>>14 & 0x3FF00) + 0x30000 | (libid>>16 & 0x3F);
} else {
    version = libid << 8;
}
```

## Version-Specific Changes

### 3.0.x (GTA III PS2)
- Initial RenderWare 3.x release
- Basic BSP world rendering
- No binary revision/build numbers in stream
- Simple material system

### 3.1.0.0 (GTA III PS2)
- Added library ID stamp with build number
- Improved streaming format
- First version with full binary stream support

### 3.3.0.2 (GTA III PC, VC PS2)
- Major revision for PC support
- D3D8 backend added
- Improved material effects (MatFX)
- Better texture compression support

### 3.4.0.3 (VC PC, III Android)
- Enhanced exporter tools
- Improved instancing system
- Better geometry conditioning
- Added Rt2d for 2D rendering

### 3.5.0.0 (Xbox)
- Xbox-specific optimizations
- Write-combining memory support
- Improved skinning pipeline
- Enhanced lightmap system

### 3.6.0.3 (SA - All Platforms)
- **Final version used by Rockstar**
- Added normal map plugin (`rpnormmap`)
- UV animation dictionary support
- Improved compressed texture streaming
- Enhanced world sector rendering
- Added RpLtMap (lightmap) improvements

## Key API Differences

### Streaming
| Feature | 3.1 | 3.3+ | 3.6 |
|---------|-----|------|-----|
| Library ID format | Old (no build) | New (with build) | New |
| Binary revision | None | Optional | Required |
| Stream version | 0x31000 | 0x33002 | 0x36003 |

### Plugins
| Plugin | First Version | Purpose |
|--------|---------------|---------|
| RpMatFX | 3.0 | Material effects (env map, bump) |
| RpSkin | 3.1 | Skeletal animation |
| RpHAnim | 3.0 | Hierarchical animation |
| RpNormMap | 3.4 | Normal mapping |
| RpLtMap | 3.3 | Lightmaps |
| RpToon | 3.4 | Cel-shading |

### D3D9 Support
| Version | Status |
|---------|--------|
| 3.3 | Initial D3D9 support |
| 3.4 | Improved D3D9 |
| 3.5 | D3D9 stable |
| 3.6 | D3D9 final (used in SA) |

## GTA SA Specific (RW 3.6.0.3)

### Rockstar Custom Plugins
| Plugin ID | Purpose |
|-----------|---------|
| `0x0253F2F3` | Pipeline Set |
| `0x0253F2F5` | TexDictionary Link |
| `0x0253F2F6` | Specular Material |
| `0x0253F2F8` | 2D Effect |
| `0x0253F2F9` | Extra Vert Colour |
| `0x0253F2FA` | Collision Model |
| `0x0253F2FB` | GTA HAnim |
| `0x0253F2FC` | Reflection Material |
| `0x0253F2FD` | Breakable |
| `0x0253F2FE` | Frame (name storage) |

### Custom Section IDs
| ID | Section |
|----|---------|
| `0xF200` | Atomic Visibility Distance |
| `0xF201` | Clump Visibility Distance |
| `0xF202` | Frame Visibility Distance |

## See Also
- [[RenderWare SDK Notes]]
- [[RenderWare Normal Map Plugin]]
