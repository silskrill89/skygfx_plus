---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - ps2
  - rendering
  - graphics-synthesizer
  - emotion-engine
  - vu1
  - renderware
---

# PS2 Rendering Pipeline - GTA San Andreas

## Overview

The PS2 version of GTA SA uses RenderWare's "Sky" backend, which maps RW render calls directly to the Emotion Engine and Graphics Synthesizer. Understanding this pipeline is critical for skygfx's mission to recreate PS2 visuals on PC.

## Hardware Architecture

### Emotion Engine (EE)
- **CPU**: Custom MIPS R5900, 294.912 MHz
- **Pipeline**: 6-stage superscalar, 2 instructions/cycle ideal
- **GPRs**: 32 x 128-bit registers
- **FPRs**: 32 x 32-bit single-precision (no NaN/Inf, no denormals, round-toward-zero)
- **Caches**: 16 KB I-cache (2-way), 8 KB D-cache (2-way)
- **Scratchpad**: 16 KB fast memory
- **Branch penalty**: 3 cycles on mispredict

### VU0 (Vector Unit 0) - Integrated in EE
- **Clock**: 294.912 MHz (same as EE)
- **Dual-mode**: COP2 macro mode (EE issues single VU0 instructions) OR micro mode (independent processor)
- **Instruction memory**: 4 KB (micro mode)
- **Data memory**: 4 KB
- **Registers**: 32 x 128-bit vector (vf00-vf31), 16 x 16-bit integer (vi00-vi15)
- **Pipeline**: VLIW - Upper (FMAC, 4 units) + Lower (integer/control)
- **vf00** hardwired to {0, 0, 0, 1.0}
- **Special regs**: Q (VDIV result, 7-cycle), P (VRSQRT result), R (random), I (immediate)
- **MAC flags**: 16-bit, one per element across 4 operations
- **CLIP flags**: 24-bit (6 planes x 4 elements)
- **Performance**: ~2.4 GFLOPS

### VU1 (Vector Unit 1) - Connected to GS
- **Clock**: 147.456 MHz (half of EE)
- **Always runs in micro mode** (independent microprocessor)
- **Instruction memory**: 16 KB
- **Data memory**: 16 KB
- **Registers**: Same as VU0
- **FMAC units**: 5 (vs VU0's 4)
- **EFU (Elementary Function Unit)**: Exclusive to VU1
  - ESIN: 29 cycles
  - ESQRT: 12 cycles
  - EATAN: 54 cycles
  - EEXP: 44 cycles
  - ELENG: 18 cycles, ERLENG: 24 cycles
  - ERCPR: 12 cycles, ERSQRT: 18 cycles
  - ESADD: 11 cycles, ERSADD: 18 cycles
  - ESUM: 12 cycles
- **XGKICK**: Exclusive instruction sending data to GS via PATH1
- **Performance**: ~1.2 GFLOPS (vector) + 0.64 GFLOPS (EFU)

## Graphics Synthesizer (GS)

### Specifications
- **Clock**: 147.456 MHz (half of EE)
- **Embedded DRAM**: 4 MB (all framebuffer, texture, Z-buffer storage)
- **Raw fill rate**: 2.4 Gpix/s (flat shaded), 1.2 Gpix/s (textured)
- **Triangle rate**: 75M/s (flat), 37.75M/s (textured), 16M/s (full features)
- **Pipeline**: Fixed-function (Pre-Processing -> Rasterization -> Texturing -> Testing -> Post-Processing)

### VRAM Layout (4 MB)
| Format | Page Size | Bits/Pixel |
|--------|-----------|------------|
| PSMCT32 | 64x64 | 32 (RGBA) |
| PSMCT24 | 64x64 | 24 |
| PSMCT16 | 128x64 | 16 |
| PSMCT16S | 128x64 | 16 (swizzled) |
| PSMZ32 | 64x64 | 32 (depth) |
| PSMZ24 | 64x64 | 24 (depth) |
| PSMZ16 | 128x64 | 16 (depth) |
| PSMZ16S | 128x64 | 16 (depth, swizzled) |

Block size: 256 bytes. 32 blocks per page.

### GIF (Graphics Interface) Data Paths
| Path | Source | Priority | Bandwidth |
|------|--------|----------|-----------|
| PATH1 | VU1 via XGKICK | Highest | Direct |
| PATH2 | VIF1 via DIRECT/DIRECTHL | Medium | DMA |
| PATH3 | GIF DMAC channel 2 | Lowest | DMA |

GIF bus: 64-bit, 150 MHz = 1.2 GB/s theoretical max. Only one PATH active at a time.

### Double Buffering
GS supports **two hardware drawing contexts** (Context 1 and Context 2), each with independent:
- FRAME, ZBUF, TEX0, TEX1, TEX2, ALPHA, TEST, SCISSOR, XYOFFSET registers

`PRMODECONT` (0x1Ah) controls whether rendering bits come from PRIM (per-primitive) or PRMODE (persistent context). PRIM bit 9 selects which context is used.

## GS Registers Reference

### PRIM (00h) - Primitive Type
```
Bits 0-2: Type (0=Point, 1=Line, 2=LineStrip, 3=Triangle, 4=TriStrip, 5=TriFan, 6=Sprite)
Bit 3:    IIP - Gouraud shading (1) / flat (0)
Bit 4:    TME - Texture mapping enable
Bit 5:    FGE - Fog enable
Bit 6:    ABE - Alpha blending enable
Bit 7:    AA1 - Antialiasing enable
Bit 8:    FST - Texture coord mode (1=UV, 0=STQ)
Bit 9:    CTXT - Context select (0=CTX1, 1=CTX2)
Bit 10:   FIX - Fix fragment value
```

### TEX0 (06h/07h) - Texture Setup
```
Bits 0-13:  TBP0 - Texture buffer base pointer (pages)
Bits 14-19: TBW  - Texture buffer width (64-pixel units)
Bits 20-25: PSM  - Pixel format
Bits 26-29: TW   - Texture width (log2)
Bits 30-33: TH   - Texture height (log2)
Bits 34-36: TCC  - Color component (1=RGBA, 0=RGB)
Bits 37-39: TFX  - Texture function:
              0 = MODULATE (tex * vert_color)
              1 = DECAL (replace vert_color with tex)
              2 = HIGHLIGHT (tex + vert_color)
              3 = HIGHLIGHT2 (tex + vert_color, replace alpha)
Bits 40-52: CBP  - CLUT buffer pointer
Bits 53-54: CPM  - CLUT format
Bit 55:     CSM  - CLUT storage mode
Bits 56-58: CSA  - CLUT offset
Bit 59:     CLD  - CLUT load control
```

### ALPHA (42h/43h) - Alpha Blending
```
Bits 0-1:   Spec A (Source A: 0=RGB, 1=FrameRGB, 2=0)
Bits 2-3:   Spec B (Source B)
Bits 4-5:   Spec C (Alpha value: 0=SourceAlpha, 1=FrameAlpha, 2=FIX)
Bits 6-7:   Spec D (Dest: 0=RGB, 1=FrameRGB, 2=0)
Bits 8-15:  FIX (fixed alpha value when Spec C = FIX)

Output = (((A - B) * C) >> 7) + D
```

**Common modes:**
| Mode | Formula | Use |
|------|---------|-----|
| Standard blend | ((Src - Dst) * SrcA) >> 7 + Dst | Transparency |
| Additive | ((Src - 0) * SrcA) >> 7 + Dst | Glow, light |
| Replace | ((Src - Src) * FIX) >> 7 + Src | Opaque with alpha |

### TEST (47h/48h) - Per-Pixel Tests
```
Bit 0:      ATE   - Alpha test enable
Bits 1-3:   ATST  - Method (0=NEVER..7=NEQUAL)
Bits 4-11:  AREF  - Alpha reference (8-bit)
Bits 12-13: AFAIL - Failure action (0=nothing, 1=skip Z, 2=skip FB, 3=skip alpha+Z)
Bit 14:     DATE  - Destination alpha test enable
Bit 15:     DATM  - Dest alpha method (0=pass if == 0, 1=pass if == 1)
Bit 16:     ZTE   - Depth test enable
Bits 17-18: ZTST  - Depth method (0=NEVER, 1=ALWAYS, 2=GEQUAL, 3=GREATER)
```

### Other Key Registers
- **SCISSOR** (40h): Pixel scissor rectangle
- **FRAME** (4Ch): Framebuffer base, width, format, write mask
- **ZBUF** (4Eh): Z-buffer base, format, write mask
- **XYOFFSET** (18h): Coordinate offset (12.4 fixed-point)
- **COLCLAMP** (46h): 0=AND 0xFF (wrap), 1=clamp to [0,255]
- **DTHE** (45h): Dither enable
- **DIMX** (44h): 4x4 dither matrix (3-bit signed entries)
- **FOG** (0Ah): Per-vertex fog value
- **FOGCOL** (3Dh): Fog color (RGB)
- **TEXA** (3Bh): Texture alpha (AEM, TA0, TA1 for 16-bit textures)

## VU1 Microprogram for Triangle Rendering

### Standard VU1 Vertex Pipeline
1. Load 4x4 transformation matrix from VU1 data memory
2. For each vertex:
   - Load position (x, y, z, 1.0), texture coords (S, T, Q), color (RGBA), fog
   - Multiply position by model-view-projection matrix
   - Perspective divide by W
   - Convert to 12.4 fixed-point for GS
   - Pack into GS vertex format (RGBAQ + XYZ2)
3. XGKICK: Send GIF tag + packed vertex data to GS

### VU1 Data Memory Layout
```
Address 0x000-0x003: 4x4 transformation matrix
Address 0x004:       GIF tag header
Address 0x005+:      Vertex data (STQ, RGBA, Position per vertex)
```

### VU1 Assembly Example
```asm
; Load matrix
MatrixLoad fRotMatrix, 0, vi00

loop:
    lq.xyz  fVert, 0(iVertPtr)     ; Load vertex position
    lq      fRGBA, 1(iVertPtr)     ; Load RGBA + Q
    lq      fSTQ, -1(iVertPtr)     ; Load S, T, Q

    MatrixMultiplyVertex fVert, fRotMatrix, fVert  ; MVP transform

    div     Q, vf00w, fVertw       ; 1/w
    waitq
    mul.xyz fVert, fVert, Q        ; Perspective divide

    ftoi4.xyz fVert, fVert         ; Convert to 12.4 fixed-point
    ftoi0.w   fVert, vf00

    sq.xyzw  fVert, 0(iVertPtr)
    sq       fRGBA, 1(iVertPtr)

    iaddiu   iVert, iVert, 1
    ibne     iVert, iNumVerts, loop

    xgkick   iGIFTag              ; Send to GS
```

### Vertex Compression Formats
| Format | Size/vertex | Components |
|--------|-------------|------------|
| 4 QW | 64 bytes | STQ + RGBA + Position + Padding |
| 3 QW | 48 bytes | STQ+RGBA + Position |
| 2 QW | 32 bytes | Interleaved packed |
| 1.25 QW | 20 bytes | VIF unpack (int->float) |

## GTA SA PS2 Rendering Techniques

### Dual-Pass Alpha Test
PS2 GS has limited alpha test failure options. RW uses:
1. **Pass 1**: Draw with alpha test (reject transparent pixels)
2. **Pass 2**: Draw with alpha blending (blend semi-transparent pixels)

Critical for foliage, fences, chain-link textures. skygfx reimplements as `dualPassWorld`.

### PS2 Texture Modulation
- PS2 TEX0 TFX controls texture * vertex color combination
- **MODULATE**: tex * vertex_color (default for most surfaces)
- **DECAL**: tex replaces vertex_color (lightmapped surfaces)
- PC D3D uses different texture stage states producing slightly different results

### PS2 Car Reflections
- Baked environment map stored in VRAM
- Reflection intensity modulated per-vertex based on surface normal vs camera
- PC uses simplified cubemap approach

### Post-Processing Effects
1. **Color filter**: Full-screen sprite with time-of-day color blending
2. **Radiosity**: Simulated GI via blurred framebuffer passes
3. **Night vision**: Green filter + noise texture
4. **Infrared**: Thermal vision
5. **Grain**: Film grain overlay

## PS2-Specific Visual Features (Missing on PC/Xbox)

### GS Color Clamping (COLCLAMP)
- PS2 computes alpha blending at **9-bit internal precision**
- COLCLAMP=1: clamp [0,255]; COLCLAMP=0: AND 0xFF (wraparound)
- Affects over-bright/under-dark pixels after blending
- **PC/D3D has no equivalent** - results differ at extreme values

### Hardware Dither Matrix (DTHE + DIMX)
- 4x4 configurable dither matrix (3-bit signed, -4 to +3)
- Applied per-pixel based on screen position (x%4, y%4)
- Reduces banding in gradients (skies, fog, distance)
- **PC/D3D has no hardware dithering** - banding more visible
- GTA SA PS2 has noticeable dithering in sky gradients and distance fog

### Interlacing
- PS2 outputs 480i (NTSC) / 576i (PAL)
- Context 1 renders even lines, Context 2 renders odd lines
- Half-pixel offset between contexts
- **PC/Xbox render progressive** - no interlace artifacts

### GS Framebuffer Effects
- **Recursive drawing**: Render to same memory used as texture source
  - Used for motion blur, reflections, heat haze
- **Channel shuffle**: 32-bit RGBA channels as 8-bit palette indices
  - For per-channel gamma/brightness effects
  - Requires thousands of 8x2 sprites - expensive on modern GPUs
- **Fast screen draw**: Split full-screen draws into 64x32 sprites for cache locality
- **Double half clear**: Clear framebuffer + Z-buffer simultaneously

### Texture Page Swizzling
- PS2 textures swizzled in non-linear memory layout
- Different formats (PSMCT16 vs PSMCT32) have different swizzle patterns
- GS hardware handles natively; emulators must replicate

## Frame Timing
| Standard | Scanlines | Refresh | Resolution |
|----------|-----------|---------|------------|
| NTSC | 262/field | 59.94 Hz | 640x448 |
| PAL | 312/field | 50 Hz | 640x512 |
| NTSC progressive | 262/frame | 29.97 Hz | 640x448 (480p) |

GTA SA PS2: **30 FPS interlaced** (one frame = two fields)

## GS Render State Examples in GTA SA

### Typical Frame Setup
```
FRAME_1:  FBP=0x0, FBW=10 (640px), PSM=PSMCT32
ZBUF_1:   ZBP=0x11800/8192, PSM=PSMZ32, ZMSK=0
XYOFFSET: OFX=1024.0, OFY=1024.0
SCISSOR:  (0,0) to (639, 447)
PRIM:     Triangle, Gouraud, Texture, Fog, AlphaBlend
TEX0:     TBP0=pages, TBW=10, PSM=PSMCT32, TW=10, TH=9, TFX=MODULATE
TEST_1:   AlphaTest=GREATER 0x60, DepthTest=GEQUAL
COLCLAMP: 1
```

### Per-Object Render States
| Object | TFX | Alpha Test | Alpha Blend | Notes |
|--------|-----|------------|-------------|-------|
| Opaque world | MODULATE | ALWAYS | OFF | No transparency |
| Foliage/fence | MODULATE | GREATER 0x60 | ON | Dual-pass |
| Sky | MODULATE | ALWAYS | ON | Color filter blend |
| Vehicles | MODULATE | GREATER 0x20 | ON | Envmap reflection pass |
| Particles | MODULATE | LESS 0x80 | ON | Additive or standard |
| HUD/Menu | DECAL | ALWAYS | OFF | Direct texture |
| Water | MODULATE | ALWAYS | ON | Multi-pass + reflection |

## Related
- [[Xbox NV2A Rendering Architecture]]
- [[PS2 to PC Porting Techniques]]
- [[RenderWare Shader System Reference]]
- [[Hardware Differences]]
