---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - rw4
  - burnout
  - ea-acquisition
  - shader-system
  - community
---

# RenderWare 4 and Burnout Community

## RenderWare 4 Overview

### Announcement (GDC 2004)
RenderWare 4 was announced at GDC 2004 as a ground-up rewrite for next-generation consoles (PS3, Xbox 360). Key features:
- **Ultra-lightweight core** with redesigned architecture
- **Asset Conditioning Pipeline (ACP)** for offline distributed asset processing
- **Multi-processor support** for parallel architectures
- **New physics system** (RenderWare Dynamics)
- **RenderWare Studio 2** game authoring framework

### Key Personnel
- **Adam Billyard** (CTO): Led RW4 architecture design
- **David Lau-Kee** (CEO): Oversaw EA acquisition

### Timeline
| Date | Event |
|------|-------|
| March 2004 | RW4 announced at GDC |
| July 2004 | EA acquires Criterion (~£48M) |
| 2005 | RW4 development continues internally |
| 2006 | Burnout Paradise ships (uses RW4-derived tech) |
| 2007+ | RW4 never released as third-party middleware |

### Architecture Changes (vs RW3)
| Feature | RW3 | RW4 |
|---------|-----|-----|
| Pipeline | PowerPipe nodes | Redesigned |
| Threading | Single-threaded | Multi-threaded |
| Asset Processing | Runtime | Offline ACP |
| Shader System | Fixed-function + plugins | Programmable shaders |
| Memory Management | Per-platform | Unified with pools |

## EA Acquisition Impact

### What Happened
- EA bought Criterion for ~£48M in July 2004
- Competitors lost access to middleware they depended on
- RW4 development redirected to Burnout franchise
- Third-party studios forced to migrate to Unreal Engine or proprietary solutions

### Affected Games
Games that were mid-development when EA acquired Criterion:
- Various PS2/Xbox titles using RW3
- Future projects that planned to use RW4

### EA's Usage
- Burnout Paradise (2008) - RW4-derived engine
- Need for Speed series - some RW4 tech
- Criterion continued internal development

## Burnout Community Reverse Engineering

### Burnout Wiki (burnout.wiki)
Community-maintained documentation of Burnout file formats and engine internals.

### Key Resource Types
| ID | Name | Description |
|----|------|-------------|
| 0x1 | Texture | RwRaster data |
| 0x2 | Material | GtMaterial |
| 0x3 | VertexDescriptor | RwVertexDesc |
| 0x5 | Renderable | RwRenderable |
| 0x8 | ShaderProgramBuffer | Compiled shaders |
| 0xD | MaterialTechnique | PS3/X360 only |
| 0x32 | Shader/ShaderTechnique | Runtime shaders |

### Shader System (Burnout Paradise)

#### PS3 Shaders
- Compiled with NVIDIA Cg compiler
- Uses Cg structures with Criterion extensions
- Profiles: `CG_PROFILE_VPRSX` (vertex), `CG_PROFILE_FPRSX` (pixel)
- Secondary buffer for pixel shaders (same size as program)

#### Xbox 360 / PC Shaders
- Standard ps_3_0 / vs_3_0 bytecode
- PC: Runtime compilation from HLSL 9.2 source
- Cached in `%LOCALAPPDATA%/Criterion Games/Burnout Paradise/ShaderCache`

#### Remastered (PS4/XB1/Switch)
- Compiled with HLSL 10.1 (DXBC format)
- Switch: Proprietary NVIDIA format with uncompiled assembly
- PC Remastered: Runtime-optimized (no cache)

### Shader Technique Structure
```c
struct ShaderTechnique {
    ProgramBuffer* mpVertexProgramBuffer;    // 0x00
    ProgramBuffer* mpPixelProgramBuffer;     // 0x04
    ShaderConstantsInternal mInternalVertexShaderConstants;  // 0x08
    ShaderConstantsExternal mExternalObjectVertexShaderConstants;  // 0x1C
    ShaderConstantsExternal mExternalGlobalVertexShaderConstants;  // 0x2C
    ShaderConstantsInternal mInternalPixelShaderConstants;   // 0x3C
    ShaderConstantsExternal mExternalObjectPixelShaderConstants;   // 0x50
    ShaderConstantsExternal mExternalGlobalPixelShaderConstants;   // 0x60
    ShaderConstantsCPU mCPUShaderConstants;   // 0x70
    ShaderConstantHashTable mShaderConstantHashTable;  // 0x80
    ShaderSampler* mpaSamplers;              // 0x8C
    int8_t miNumSamplers;                    // 0x90
    char* mpacName;                          // 0x94
};
```

### Bundle System
Burnout Paradise uses `.BUNDLE` files containing multiple resources:
- **Main Memory**: Headers and CPU-accessible data
- **Graphics Local** (PS3) / **Physical** (X360): GPU data
- **Graphics System** (PS3): Some pixel shader buffers

Bundle flags:
- `0x1`: Zlib compressed
- `0x2`: Main memory optimized
- `0x4`: Graphics memory optimized
- `0x8`: Contains debug data

## Lessons for skygfx

### What RW3 → RW4 Changed
1. **Threading**: RW4 was designed for multi-core; RW3 is single-threaded
2. **Shaders**: RW4 moved to fully programmable pipeline
3. **Assets**: Offline conditioning vs runtime processing
4. **Memory**: Unified pool system vs platform-specific

### What stayed the same
- Core math (RwMatrix, RwV3d)
- Basic structure (Clump, Atomic, Geometry)
- Stream format concept (binary chunks)
- Plugin architecture concept

### Implications for Normal Mapping
- RW3's normal map plugin uses fixed-function + vertex shaders
- RW4 would have used full pixel shaders
- skygfx bridges this gap with HLSL shaders on RW3's D3D9 backend

## Community Resources

### Active Projects
- **burnout.wiki**: Comprehensive format documentation
- **sigmaco/rwsdk-v37-pc**: RW3.7 SDK source (partial)
- **sigmaco/rwsdk-v35-ps2**: RW3.5 PS2 SDK
- **aap/rwtools**: RW file reading tools (obsolete but useful)

### Key Repositories
| Repository | Contents |
|------------|----------|
| sigmaco/rwsdk-v37-pc | RW 3.7.0.2 Windows PC (partial source) |
| sigmaco/rwsrc-v37-pc | RW 3.7.0.2 source compilation |
| sigmaco/rwstudio-v201 | RW Studio 2.0.1 |
| aap/rwtools | RW file format tools |

## See Also
- [[RenderWare Version History]]
- [[RenderWare SDK Notes]]
- [[RenderWare Normal Map Plugin]]
