---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# PS2 GS Register Reference (from GTASource)

Extracted from `ScreenFX.cpp`, `dither.cpp`, `ps2all.cpp` — actual Rockstar PS2 code.

---

## GS Registers Used by GTA SA

### Frame Buffer Control
| Register | Address | Purpose |
|----------|---------|---------|
| `GS_FRAME_1` | 0x4E | Frame buffer base address, width, PSM (pixel storage mode), mask |
| `GS_FRAME_2` | 0x4F | Second frame buffer (double buffering) |
| `GS_DISPFB1` | 0x37 | Display frame buffer 1 (which buffer to display) |
| `GS_DISPFB2` | 0x38 | Display frame buffer 2 |
| `GS_DISPLAY1` | 0x39 | Display mode 1 (position, size, magnification) |
| `GS_DISPLAY2` | 0x3A | Display mode 2 |
| `GS_PMODE` | 0x00 | Output mode (EN1, EN2, alpha blending value ALP) |

### Depth Buffer
| Register | Address | Purpose |
|----------|---------|---------|
| `GS_ZBUF_1` | 0x4E | Z buffer base, format, draw test |
| `GS_ZBUF_2` | 0x4F | Second Z buffer |

### Texture State
| Register | Address | Purpose |
|----------|---------|---------|
| `GS_TEX0_1` | 0x06 | Texture 0: base address, width, PSM, CLUT info, filtering |
| `GS_TEX0_2` | 0x3F | Texture 0 (second context) |
| `GS_TEX1_1` | 0x14 | Texture 1: LOD control, min/mag filter, LOD params |
| `GS_TEX1_2` | 0x35 | Texture 1 (second context) |
| `GS_TEXFLUSH` | 0x3F | Flush texture cache |

### Rendering State
| Register | Address | Purpose |
|----------|---------|---------|
| `GS_PRIM` | 0x00 | Primitive type, mapping, lighting, fog, alpha |
| `GS_RGBAQ` | 0x01 | RGBA color + Q factor |
| `GS_UV` | 0x03 | Texture coordinates |
| `GS_XYZ2` | 0x04 | Screen coordinates (with depth) |
| `GS_XYZF2` | 0x0A | Screen coordinates (with fog flag) |

### Test/Clipping
| Register | Address | Purpose |
|----------|---------|---------|
| `GS_TEST_1` | 0x47 | Alpha test, depth test, destination alpha test, scissor |
| `GS_TEST_2` | 0x3E | Test (second context) |
| `GS_SCISSOR_1` | 0x40 | Scissor rectangle (clip to region) |
| `GS_SCISSOR_2` | 0x41 | Scissor (second context) |
| `GS_XYOFFSET_1` | 0x3C | Screen origin offset (X, Y) |
| `GS_XYOFFSET_2` | 0x3D | Offset (second context) |
| `GS_CLAMP_1` | 0x08 | Texture clamp mode (wrap/mirror/clamp) |
| `GS_CLAMP_2` | 0x36 | Clamp (second context) |

### Alpha Blending
| Register | Address | Purpose |
|----------|---------|---------|
| `GS_ALPHA_1` | 0x42 | Alpha blending: A×B + C×D + F formula |
| `GS_ALPHA_2` | 0x43 | Alpha (second context) |
| `GS_PABE` | 0x49 | Post-Alpha Blend Enable (0=off, 1=on) |
| `GS_COLCLAMP` | 0x4A | Color clamping (0=0-127, 1=0-255) |

### Dithering
| Register | Address | Purpose |
|----------|---------|---------|
| `GS_DIMX` | 0x44 | 4×4 dither matrix (twos complement, 4-bit per cell) |
| `GS_DTHE` | 0x45 | Dither enable (0=off, 1=on) |

### Fog
| Register | Address | Purpose |
|----------|---------|---------|
| `GS_FOGCOL` | 0x3D | Fog color (RGBA) |
| `GS_FOG` | — | Fog parameters (min/max density, fog curve) |

### Other
| Register | Address | Purpose |
|----------|---------|---------|
| `GS_TEXA` | 0x3B | Texture alpha (TA0, TA1, AEM) |
| `GS_SCANMSK` | 0x22 | Scan mask (interlace field/progressive) |

---

## GS_ALPHA Blending Formula

`Result = A × B + C × D + F`

Where:
- 0 = Cd (destination color)
- 1 = Cs (source color)
- 2 = 0 (zero)

### Common Blending Modes
| Name | Formula | Use Case |
|------|---------|----------|
| No Blend | 0,2,2,2,128 | `Cd + 0*0 = Cd` — output unchanged |
| Modulate | 0,1,0,1,0 | `Cs*Cd + 0*0 = Cs*Cd` — multiply source × dest |
| Additive | 0,2,0,1,0 | `Cd + Cs*0 = Cd+Cs` — add source to dest |
| Mod+Fix | 0,1,2,1,a | `Cs*Cd + Cs*a` — modulate + fixed alpha |
| Add+Fix | 0,2,2,1,a | `Cd + Cs*a` — additive + fixed alpha |
| Standard Alpha | 0,2,1,2,0 | `Cd*1 + Cs*0 = Cd+Cs` — simple overlay |

---

## Dither Matrix (DIMX)

Standard PS2 4×4 ordered dither matrix from `dither.cpp`:

| Row\Col | 0 | 1 | 2 | 3 |
|---------|---|---|---|---|
| 0 | -4 | 2 | -3 | 3 |
| 1 | 0 | -2 | 1 | -1 |
| 2 | -3 | 3 | -4 | 2 |
| 3 | 1 | -1 | 0 | -2 |

Twos complement encoding (4-bit):
- -4 = 4 (unsigned)
- -3 = 5
- -2 = 6
- -1 = 7
- 0 = 0
- 1 = 1
- 2 = 2
- 3 = 3

GIF tag: NLOOP=1, EOP=1, PRE=0, FLG=0 (Packed), NREG=1, Format=A+D (0xe)

---

## GS Test Register Setup Pattern

Common GTA SA test register configuration:

```cpp
GS_TEST = SCE_GS_SET_TEST(
    0,          // ATE (alpha test enable)
    0,          // ATST (alpha test mode)
    0,          // AREF (alpha reference)
    0,          // AFAIL (alpha fail action)
    0,          // DATE (destination alpha test enable)
    0,          // DATM (destination alpha test mode)
    1,          // ZTE (depth test enable)
    ZALWAYS     // ZTST (depth test mode)
);
```

- `ZALWAYS` = always pass depth test
- `AFAIL_KEEP` = keep frame buffer on alpha fail

---

## DMA Packet Construction

### GIF Tag Format (Packed Mode)
```
Bit 0-14:   NLOOP (number of QWords)
Bit 15:     EOP (end of packet)
Bit 26:     PRE (enable PRIM field)
Bit 27-30:  FLG (0=Packed, 1=RegList, 2=Image, 3=Disable)
Bit 58-59:  NREG (number of register fields)
Bit 60-63:  REGS (register format: A+D=0xe)
```

### Typical GS Write Sequence
```cpp
// Open VIF packet
_rwDMAOpenVIFPkt(RWDMA_FIXUP, numQWords);
RWDMA_LOCAL_BLOCK_BEGIN();
{
    // GIF tag
    ADDTOPKT(SCE_GIF_PACKED_AD, SCE_GIF_SET_TAG(numGifQWords, 1, 0, 0, SCE_GIF_PACKED, 1));
    // GS register writes (each is 2 QWords: address + data)
    ADDTOPKT(SCE_GS_TEST_1, SCE_GS_SET_TEST(...));
    ADDTOPKT(SCE_GS_ZBUF_1, skyZbuf_1 | (1L << 32));
    ADDTOPKT(SCE_GS_ALPHA_1, SCE_GS_SET_ALPHA(...));
    // ... more register writes
}
RWDMA_LOCAL_BLOCK_END();
```

---

## Screen Effects GS Setup Pattern

From `ScreenFX.cpp` — standard GTA SA post-effects GS initialization:

```cpp
ADDTOPKT(SCE_GS_TEST_1,   SCE_GS_SET_TEST(0,0,0,0,0,0,1,ZALWAYS));
ADDTOPKT(SCE_GS_ZBUF_1,   skyZbuf_1 | (1L << 32));          // zbuf write disabled
ADDTOPKT(SCE_GS_XYOFFSET_1, SCE_GS_SET_XYOFFSET(0,0));
ADDTOPKT(SCE_GS_PABE,     SCE_GS_SET_PABE(0));               // post alpha blend OFF
ADDTOPKT(SCE_GS_COLCLAMP, SCE_GS_SET_COLCLAMP(1));           // color clamping ON
ADDTOPKT(SCE_GS_FRAME_1,  SCE_GS_SET_FRAME(addr>>5, w>>6, psm, mask));
ADDTOPKT(SCE_GS_TEXFLUSH, 0);
```

### 32-Pixel Strip Rendering
Full-screen effects rendered in 32-pixel-wide vertical strips to maintain texture cache locality. This is the standard PS2 optimization for full-screen post-effects.

---

## Display Configuration

### Interlace Handling
- `DISPLAY1.DBY = 1` — field offset for interlace
- `PMODE.ALP = 0x80` — alpha blending value
- `PMODE.EN1 = 1, PMODE.EN2 = 2` — both display channels enabled
- `MAGH` field: 2 for 832px width, 3 for 640px width
- `DW = width × (MAGH+1) - 1`
- `DX = 636 + (2560 - (DW+1))` — horizontal centering

---

## Texture Format (PSM)

| PSM | Bits | Format |
|-----|------|--------|
| 0 | 32 | RGBA32 |
| 1 | 24 | RGB24 |
| 2 | 16 | RGBA16 |
| 10 | 16 | RGB16 (5-6-5) |
| 19 | 4 | Indexed 4-bit |
| 20 | 8 | Indexed 8-bit |
| 21 | 8 | Indexed 4-bit (HL) |

---

## Color Clamping (COLCLAMP)

- `COLCLAMP = 0`: Clamp to 0-127 (signed range)
- `COLCLAMP = 1`: Clamp to 0-255 (unsigned range)

PS2 color values are 0-255 unsigned, but some calculations can produce negative values. COLCLAMP=1 ensures proper clamping to visible range. GTA SA always enables this.

---

## PABE (Post Alpha Blend)

- `PABE = 0`: Post alpha blending disabled (standard alpha blend formula used)
- `PABE = 1`: Post alpha blending enabled (skips alpha blend when source alpha < 128)

GTA SA generally keeps PABE=0 (disabled) for most rendering passes.
