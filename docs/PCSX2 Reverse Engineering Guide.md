---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - pcsx2
  - reverse-engineering
  - debugging
  - gs-dump
  - vu-trace
  - ps2
---

# PCSX2 Reverse Engineering Guide for GTA SA

## Overview

PCSX2 is the primary tool for reverse engineering GTA SA's PS2 rendering pipeline. This guide covers the debugger, GS dump system, VU trace tools, and specific techniques for extracting rendering state from the PS2 version.

## PCSX2 Setup for RE

### Recommended Versions
- **PCSX2 Stable** (latest release): For general gameplay and GS dumps
- **PCSX2 XP Fork**: For advanced debugging features and compatibility patches
- Both support GS dump creation and the debugger

### Configuration for RE
1. Enable **Advanced Settings** in Tools menu
2. Use **Software rendering** for accurate GS state inspection
3. Set **EE/VU clamping** to "Full" for accurate register values
4. Enable **MTVU (Multi-Threaded microVU)** for performance during debugging

## Debugger

### Access
- **Debug -> Open Debugger** (requires Advanced Settings)

### Dock Windows
| Window | Purpose |
|--------|---------|
| Disassembly | MIPS R5900 instruction view with stepping/breakpoints |
| Registers | View/modify GPR, FPR, CP0, VU0f, VU0i, **GS registers** |
| Memory | Hex viewer/editor for EE RAM, VU data memory, GS VRAM |
| Memory Search | Find values in memory (game variables) |
| Call Stack | Function call history |
| Breakpoints | Data/instruction breakpoints with conditions |

### Register Tabs
| Tab | Contents |
|-----|----------|
| GPR | General purpose registers (128-bit) |
| CP0 | System control coprocessor |
| FPR | Floating point registers |
| FCR | FPU control registers |
| VU0f | VU0 vector float registers |
| VU0i | VU0 integer registers |
| **GS** | **Graphics Synthesizer register state** |

The **GS tab** shows all current GS register values (PRIM, TEX0, ALPHA, TEST, FRAME, ZBUF, SCISSOR, etc.) at the current instruction pointer. This is the most valuable tool for understanding rendering state.

## GS Dumps

### What
A GS dump captures all GIF commands sent to the GS for one or more frames. Records the exact sequence of register writes, vertex data, and texture uploads.

### Creation
- **Single frame**: `Shift+F8` or `Tools -> Save Single Frame GS Dump`
- **Multi-frame**: `Ctrl+Shift+F8` (hold to capture duration)

### Output
Files saved in `/snaps` folder:
- `.gs` file: The GS command stream
- `.png` file: Screenshot of the frame

### Key Properties
- **Independent of renderer settings** (HW/SW, resolution, etc.)
- Captures the **input** to the GS, not the output
- Can be replayed in PCSX2 or on real PS2 (via `gs4ps2` tool)
- Useful for reproducing graphics bugs without owning the game

### GS Dump File Format
Records:
- GIF tag headers with register addresses
- All GS register state changes (PRIM, TEX0, ALPHA, TEST, etc.)
- Vertex data (RGBAQ, XYZ2, ST, UV)
- Texture upload commands (BITBLTBUF, TRXPOS, TRXREG, TRXDIR + image data)
- Privileged register writes (PMODE, DISPFB, DISPLAY, SMODE)

## VU Trace (vutrace)

### Purpose
Traces VU1 microprogram execution instruction-by-instruction. Essential for understanding how GTA SA transforms vertices on PS2.

### Setup
1. Apply the vutrace PCSX2 patch (from github.com/chaoticgd/vutrace)
2. Run GTA SA with VU1 in **Interpreter mode** (not recompiler)
3. Create `vutrace_output` directory in PCSX2 folder
4. Start trace: `System -> Begin VU trace...`
5. Open trace with the vutrace application

### What vutrace Shows
- Every VU1 instruction executed with timestamp
- All 32 vector registers (vf00-vf31), 16 integer registers (vi00-vi15)
- Memory state after each instruction
- **XGKICK transfers**: GIF packets sent to GS (the actual vertex data)

### VU1 Trace Analysis Workflow
1. Find the frame you want to analyze
2. Locate XGKICK transfers in the trace
3. Decode the GIF tag to identify register layout
4. Read vertex data from VU1 memory at the XGKICK source address
5. This reveals the exact vertex format, transformation, and GS state used

## GTA SA PS2 RE Techniques

### Finding Rendering Callbacks
1. Set breakpoint on VU1 start address
2. Trace when GTA SA starts rendering world/vehicles/peds
3. Note the VU1 program address and data layout
4. Map VU1 microprograms to specific object types

### Extracting GS Render States
For each object type (buildings, vehicles, peds, particles):
1. Pause during rendering of that object
2. Check GS tab in debugger
3. Record all register values (TEX0, ALPHA, TEST, FRAME, ZBUF, etc.)
4. Note the PRIM type (triangle, strip, fan)
5. Record the GIF tag format (packed vs reglist)

### Analyzing PS2 Texture Formats
1. Set breakpoint on BITBLTBUF writes (texture uploads)
2. Check TRXREG for texture dimensions
3. Check TRXPOS for destination in VRAM
4. Use GS VRAM viewer to inspect texture data
5. Note PSM (pixel format) from TEX0

### PS2 Alpha Test Analysis
For each object type, determine:
1. ATE (alpha test enable) from TEST register
2. ATST (test method) - typically GREATER
3. AREF (reference value) - varies by object
4. AFAIL (failure action) - determines dual-pass behavior

### PS2 Alpha Blending Analysis
For each blend mode:
1. Read ALPHA register values (Spec A, B, C, D, FIX)
2. Map to the formula: `((A - B) * C) >> 7 + D`
3. Note common PS2 patterns:
   - Standard transparency: Src, Dst, SrcA, Dst
   - Additive: Src, 0, SrcA, Dst
   - Replace: Src, Src, FIX, Src

## GIF Packet Decoding

### GIF Tag Structure (128-bit)
```
Bits 0-14:    NLOOP - Number of data units
Bit 15:       EOP   - End of packet (1=last)
Bit 46:       PRE   - PRIM enable (1=write PRIM to GS)
Bits 47-57:   PRIM  - PRIM register data
Bits 58-59:   FLG   - Format (0=PACKED, 1=REGLIST, 2/3=IMAGE)
Bits 60-63:   NREG  - Number of registers (0=16)
Bits 64-127:  REGS  - Register descriptors (4 bits each)
```

### PACKED Mode
Each 128-bit quadword = 64 bits data + 64 bits register address.
Most common for vertex data: RGBAQ + XYZ2 pairs.

### REGLIST Mode
Data arranged in fixed register order. Used for state setup.

### IMAGE Mode
Raw pixel data for texture/framebuffer transfers.

### Common GIF Register Addresses
| Address | Register | Purpose |
|---------|----------|---------|
| 0x3F | A+D | Address + Data (PACKED mode) |
| 0x00 | PRIM | Primitive type |
| 0x01 | RGBAQ | Vertex color + Q |
| 0x02 | ST | Texture coordinates |
| 0x05 | XYZ2 | Vertex position (triggers draw) |
| 0x06 | TEX0_1 | Texture setup (context 1) |
| 0x42 | ALPHA_1 | Alpha blending (context 1) |
| 0x47 | TEST_1 | Per-pixel tests (context 1) |
| 0x4C | FRAME_1 | Framebuffer (context 1) |
| 0x4E | ZBUF_1 | Z-buffer (context 1) |

## Practical RE Workflow for skygfx

### Step 1: Capture Frame
1. Boot GTA SA PS2 in PCSX2
2. Navigate to a specific scene (e.g., Los Santos sunset)
3. Press Shift+F8 to capture GS dump
4. Note the visual differences from PC

### Step 2: Analyze GS State
1. Open debugger, pause during the scene
2. Check GS tab for all active registers
3. Record TEX0, ALPHA, TEST, FRAME values
4. Compare with PC skygfx's current state

### Step 3: Identify Differences
1. Compare PS2 ALPHA register with PC blend state
2. Compare PS2 TEST register with PC alpha test
3. Compare PS2 TEX0 TFX with PC texture stage state
4. Note any dithering, color clamping, or interlace effects

### Step 4: Implement in skygfx
1. Modify the relevant shader or C++ rendering callback
2. Add config option for the PS2 behavior
3. Test against PS2 screenshots

### Step 5: Validate
1. Capture side-by-side screenshots (PS2 vs skygfx)
2. Compare specific pixels (use PCSX2's pixel inspector)
3. Adjust shader constants or blend states to match

## Common PS2 Rendering Patterns in GTA SA

### Building Rendering
- PRIM: TriangleList, Gouraud, Texture, Fog
- TEX0: TFX=MODULATE, bilinear filtering
- TEST: AlphaTest=GREATER 0x60 (foliage) or ALWAYS (opaque)
- ALPHA: Standard blend for transparent parts
- **Dual-pass**: Alpha test pass + alpha blend pass for cutout materials

### Vehicle Rendering
- PRIM: TriangleList, Gouraud, Texture, Fog
- TEX0: TFX=MODULATE, bilinear
- TEST: AlphaTest=GREATER 0x20
- ALPHA: Standard blend
- **Environment pass**: Sphere-mapped reflection blended over diffuse

### Sky Rendering
- PRIM: TriangleList, Gouraud, Texture
- TEX0: TFX=MODULATE
- TEST: AlphaTest=ALWAYS
- ALPHA: Additive blend for color filter
- **Full-screen sprite** with time-of-day color

### Particle Rendering
- PRIM: TriangleList/TriangleStrip, Gouraud, Texture
- TEST: AlphaTest=LESS 0x80 (soft particles)
- ALPHA: Additive or standard blend

## Related
- [[PS2 Rendering Pipeline]]
- [[Xbox NV2A Rendering Architecture]]
- [[PS2 to PC Porting Techniques]]
- [[Debugging Guide]]
