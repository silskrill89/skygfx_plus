---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - xbox
  - nv2a
  - rendering
  - vertex-shader
  - register-combiners
  - renderware
---

# Xbox NV2A Rendering Architecture - GTA San Andreas

## Overview

The Xbox version of GTA SA uses the NV2A GPU (modified GeForce 3) with RenderWare's Xbox backend. Understanding the NV2A pipeline is essential for skygfx's Xbox pipeline emulation.

## NV2A GPU Specifications
- **GPU**: Custom NVIDIA NV2A ASIC, 233 MHz
- **Architecture basis**: GeForce 3 (NV20) with UMA modifications
- **Memory**: 64 MB DDR shared with CPU (UMA), 6.4 GB/s
- **Pipelines**: 4 pipelines, each with 2 TMUs + 1 ROP
- **Fill rate**: 932 Mpixels/s, 1864 Mtexels/s
- **Geometry**: 115M vertices/sec, 29M 32-pixel triangles/sec
- **Filtering**: Bilinear, trilinear, anisotropic up to 16x
- **AA**: 2x/4x MSAA, Quincunx
- **Resolution**: Up to 1920x1080i
- **API**: DirectX 8.1 compliant with programmable vertex/pixel shaders

## NV2A Vertex Shader (VSH)

### Operating Modes
- Fixed/Programmable T&L
- Writeable/Read-Only constants
- Low-constants (first 96) / All 192 constants
- Vertex processing / State programs

### Register Layout

#### Input Registers (Read-Only)
- **16 registers**: v[0] to v[15]
- Map to vertex attributes (position, normal, color, texcoords)
- In state programs, v[0] = LAUNCH_DATA

#### Output Registers (Write-Only) - 11 total
| Index | GL Name | D3D Name | Meaning |
|-------|---------|----------|---------|
| 0 | HPOS | oPos | Clip-space position |
| 3 | COL0 | oD0 | Primary color |
| 4 | COL1 | oD1 | Secondary color |
| 5 | FOGC | oFog | Fog coordinate |
| 6 | PSIZ | oPts | Point size |
| 7 | BFC0 | oB0 | Back-facing primary color |
| 8 | BFC1 | oB1 | Back-facing secondary color |
| 9 | TEX0 | oT0 | Texture coord set 0 |
| 10 | TEX1 | oT1 | Texture coord set 1 |
| 11 | TEX2 | oT2 | Texture coord set 2 |
| 12 | TEX3 | oT3 | Texture coord set 3 |

#### Temporary Registers
- **12 temporaries**: R0 to R11 (init to 0)
- **R12** aliased to oPos (can read as source)

#### Constant Registers
- **192 constants** in two blocks of 96
- c[0]-c[95]: Standard block
- c[96]-c[191]: Second block (D3D c[-96] to c[-1])
- Each: 4-component float32 vector
- Uploaded via PGRAPH methods (4x DWORD)

#### Address Register
- **A0.x**: Scalar for indirect/relative constant addressing
- Write-only via MOV instruction

### Instruction Encoding
- **136 instruction slots**
- Each instruction: **16 bytes** (4x DWORD)
- **Dual-issue**: MAC + ILU operations execute in parallel

#### MAC Operations (14)
| Op | Mnemonic | Operation |
|----|----------|-----------|
| 0x0 | MOV | dst = src |
| 0x1 | MUL | dst = src1 * src2 |
| 0x2 | ADD | dst = src1 + src2 |
| 0x3 | MAD | dst = src1 * src2 + src3 |
| 0x4 | DP3 | dst = dot3(src1, src2) |
| 0x5 | DP4 | dst = dot4(src1, src2) |
| 0x6 | DPH | dst = src1.x*src2.x + ... + src2.w |
| 0x7 | DST | dst = (1, src1.y*src2.y, src1.z, src2.w) |
| 0x8 | MIN | dst = min(src1, src2) |
| 0x9 | MAX | dst = max(src1, src2) |
| 0xA | SLT | dst = (src1 < src2) ? 1.0 : 0.0 |
| 0xB | SGE | dst = (src1 >= src2) ? 1.0 : 0.0 |
| 0xC | ARL | a0 = floor(src) |

#### ILU Operations (8)
| Op | Mnemonic | Operation |
|----|----------|-----------|
| 0x0 | NOP | No operation |
| 0x1 | MOV | dst = src |
| 0x2 | RCP | dst = 1.0 / src.x |
| 0x3 | RCC | dst = 1.0 / clamp(src.x) |
| 0x4 | RSQ | dst = 1.0 / sqrt(|src.x|) |
| 0x5 | EXP | dst = (2^floor(x), frac(x), 2^x, 1.0) |
| 0x6 | LOG | dst = (floor(log2(x)), frac(x), log2(x), 1.0) |
| 0x7 | LIT | dst = lighting coefficients |

## NV2A Register Combiners (Pixel Pipeline)

### Architecture
- **NOT traditional pixel shaders** (not SM2.0+)
- NVIDIA Register Combiners: configurable fixed-function mechanism
- OpenGL extensions `NV_register_combiners` and `NV_register_combiners2`
- **8 general combiner stages** + **1 final combiner stage**

### Data Types
| Type | Range | Notes |
|------|-------|-------|
| 8-bit fixed | [-128, 127] -> [-1.0, 0.992] | Signed |
| 9-bit fixed | [-256, 255] -> [-1.004, 1.0] | Combiner computation |
| 16-bit fixed | [-32768, 32767] -> [-1.0, 0.99996] | Signed |
| 32-bit float | Full IEEE 754 | Vertex shaders |

### Texture Shader Modes (Run BEFORE Combiners)
| ID | Name | Description |
|----|------|-------------|
| 0x00 | NONE | No texture |
| 0x01 | PROJECT2D | 2D texture lookup |
| 0x02 | PROJECT3D | 3D texture lookup |
| 0x03 | CUBEMAP | Cube map lookup |
| 0x04 | PASSTHRU | Pass texture coord through |
| 0x05 | CLIPPLANE | Clip plane test |
| 0x06 | BUMPENVMAP | Environment bump map |
| 0x07 | BUMPENVMAP_LUM | Bump map + luminance |
| 0x08 | BRDF | BRDF lookup (Xbox-specific) |
| 0x09 | DOT_ST | Dot product 2D texture |
| 0x0A | DOT_ZW | Dot product depth |
| 0x0B | DOT_RFLCT_DIFF | Diffuse reflection dot |
| 0x0C | DOT_RFLCT_SPEC | Specular reflection dot |
| 0x0D | DOT_STR_3D | 3D dot product texture |
| 0x0E | DOT_STR_CUBE | Cube dot product |
| 0x0F | DPNDNT_AR | Dependent AR read |
| 0x10 | DPNDNT_GB | Dependent GB read |
| 0x11 | DOTPRODUCT | Texture stage dot product |
| 0x12 | DOT_RFLCT_SPEC_CONST | Const specular reflection |

### General Combiner Stage
Each stage has independent RGB and alpha math:

**RGB Portion:**
- 4 input variables (A, B, C, D) from register set
- Operations: Multiply, Dot Product, or MUX
- Output: (AB op3 CD) with scale/bias

**Input Register Set:**
- Primary (diffuse) color
- Secondary (specular) color
- Texture 0-3 colors
- Spare 0 and Spare 1 (intermediate)
- Constant 0 and Constant 1
- Zero/DISCARD register

**Final Combiner:**
- `RGB = A*B + (1-A)*C + F` (F = fog)
- Unique constant-colors
- Used for specular sum + fog application

### NV2A-Specific Combiner Modifications
- DISCARD and ZERO are the same register
- Input swizzle: single ALPHA flag (0=rgb, 1=aaa) instead of per-component
- Per-stage constants use same const0/const1 (FACTOR mode)
- Final combiner always has unique constants
- Constant encoding: 8-bit unsigned packed as ARGB
- **BLUETOALPHA**: Write RGB blue result to alpha channel
- **MUX modifier**: Switch between MSB/LSB for MUX

## GTA SA Xbox RW Pipelines

### Pipeline Set Section
Rockstar custom pipelines via Pipeline Set (Module: 0x0253F2, ID: 0xF3):
| Pipeline ID | Purpose |
|-------------|---------|
| 0x53F20098 | Building pipe - reflective materials |
| 0x53F2009A | Vehicle pipe - specular, reflections |
| 0x53F2009C | Night vertex colors pipe |

### Vehicle Pipe (Xbox)
- **Environment mapping**: Cube map reflections on car body
- **Specular highlights**: Per-pixel via register combiners
- **Multi-texture**: Diffuse + reflection map + specular map
- **Per-vertex color modulation**

### Building Pipe (Xbox)
- **Reflective materials**: Glossy building surfaces
- **Night vertex colors**: Proper vertex-lit night rendering
- **Dual vertex color sets**: Day/night vertex colors

### Neo Pipe (GTA III/VC Xbox)
- Environment-mapped reflections
- Specular lighting
- Different from PS2's simpler approach

## Xbox-Specific Features vs PC/PS2

### Features Xbox Has Over PC
1. **Specular lighting on vehicles** - Full environment-mapped reflections
2. **Dynamic pedestrian lighting** - Retained from PS2
3. **Higher resolution rendering** - Native up to 1080i
4. **Anisotropic filtering** - Up to 16x
5. **Environment-mapped car reflections** - Proper cubemap
6. **Per-pixel lighting** via register combiners
7. **Improved draw distance**

### Features PS2 Has That Xbox Lacks
1. **Post-processing color filters** - Orange evening sky (PS2 only)
2. **Some PS2-specific dithering effects**
3. **GS-specific framebuffer effects**

### Features PC Lacks vs Xbox
1. **No specular lighting on vehicles** (simpler cubemap)
2. **No dynamic pedestrian lighting**
3. **Different reflection method**
4. **Different timecycle handling**
5. **Texture filtering defaults** differ

## Key Technical Differences Summary

| Feature | PS2 | Xbox | PC |
|---------|-----|------|----|
| Vehicle reflections | Sphere map | Cube map + specular | Simple cubemap |
| Ped lighting | Dynamic | Dynamic | Static |
| Texture filtering | Trilinear | Anisotropic 16x | Configurable |
| Resolution | 480i/480p | 480p-1080i | Any |
| Vertex processing | EE VU0/VU1 | NV2A VSH | GPU-dependent |
| Pixel processing | GS combiners | NV2A 8-stage combiners | GPU-dependent |
| Post-processing | Color filters | Reduced | Different |
| Draw distance | Fixed | Improved | Configurable |

## skygfx Pipeline Options
```
vehiclePipe=PS2 | PC | Xbox | Spec | Neo | LCS | VCS | Mobile | Env
buildingPipe=PS2 | PC | Xbox
```

## Related
- [[PS2 Rendering Pipeline]]
- [[PS2 to PC Porting Techniques]]
- [[ReVC RenderWare Shader System]]
- [[Hardware Differences]]
