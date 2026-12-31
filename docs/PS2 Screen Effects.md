---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# PS2 Screen Effects and Post-Processing (from GTASource)

Extracted from `ScreenFX.cpp` — 8311 lines of Rockstar's PS2 post-processing code.

---

## Post-Effects Categories

### Screen Filters
- Color balance
- Vignette
- Radiosity
- Speed FX
- Water FX

### Vision Modes
- Night vision (green tint + grain)
- Infrared vision (blue tint + heat objects in red)

### Blur Effects
- Motion blur (MBLUR)
- Screen blur (radial blur)

### Environmental
- Heat haze
- Rain
- Sun rays

---

## Platform Differences

### Screen Z Values
| Platform | screenZ | recipCameraZ |
|----------|---------|--------------|
| PS2 | 3276 (integer) | 1.0/6.0 |
| Xbox | 0.0f (special case) | — |
| PC | `RwIm2DGetNearScreenZ()` | 1.0/nearClipPlane |

### Grain Strength
| Effect | PS2 | PC | Xbox |
|--------|-----|----|---- |
| Night vision | 16 | 48 | 8 |
| Infrared | 24 | 64 | 10 |

### Speed FX Alpha
| PS2 | PC/Xbox |
|-----|---------|
| 48 | 36 |

### Screen Buffer Copy
| Platform | Method |
|----------|--------|
| PS2 | DMA copy via `m_pDmaPkt` |
| PC | `pRasterFrontBuffer` with Im2D quads |
| Xbox | Offscreen buffer (`pRasterFrontBuffer2`) via D3D surface |

### JPeg Screenshots
| Platform | Method | Max Size |
|----------|--------|----------|
| PS2/Xbox | `JPegCompressScreenToBuffer()` (memory) | 80KB PS2 |
| PC | `JPegCompressScreenToFile()` (disk) | 200KB |

---

## GS Setup for Post-Effects

### Standard GTA SA Post-Effect GS Init
```cpp
ADDTOPKT(SCE_GS_TEST_1,    SCE_GS_SET_TEST(0,0,0,0,0,0,1,ZALWAYS));
ADDTOPKT(SCE_GS_ZBUF_1,    skyZbuf_1 | (1L << 32));          // zbuf write disabled
ADDTOPKT(SCE_GS_XYOFFSET_1, SCE_GS_SET_XYOFFSET(0,0));
ADDTOPKT(SCE_GS_PABE,      SCE_GS_SET_PABE(0));               // post alpha blend OFF
ADDTOPKT(SCE_GS_COLCLAMP,  SCE_GS_SET_COLCLAMP(1));           // color clamping ON
ADDTOPKT(SCE_GS_FRAME_1,   SCE_GS_SET_FRAME(addr>>5, w>>6, psm, mask));
ADDTOPKT(SCE_GS_TEXFLUSH,  0);
```

### Texture Setup for Screen Copy
```cpp
ADDTOPKT(SCE_GS_TEX0_1, SCE_GS_SET_TEX0(
    addr,           // TBP0: texture base pointer
    width>>6,       // TBW: texture buffer width (in 64-pixel units)
    psm,            // PSM: pixel storage mode
    10, 10,         // TWA, TCC: wrap/filter
    0,              // LCM: LOD mode
    DECAL,          // MMTBA: alpha blending mode
    0,              // MTEXTINFO
    0,              // L
    0, 0            // MSLC, MSA1
));
ADDTOPKT(SCE_GS_TEX1_1, SCE_GS_SET_TEX1(
    0,              // LCM (LOD calc: 0=triangle, 1=mipmap)
    0,              // MZBA
    NEAREST,        // MIN (minification: NEAREST, LINEAR, etc.)
    NEAREST,        // MAG (magnification: NEAREST, LINEAR)
    0, 0, 0         // MMUL, L, K (LOD params)
));
ADDTOPKT(SCE_GS_PRIM, SCE_GS_SET_PRIM(
    PRIM_SPRITE,    // PRIM: primitive type
    0,              // IIP: shading (0=flat, 1=gouraud)
    1,              // TME: texture mapping enable
    0,              // FGE: fog enable
    0,              // ABE: alpha blending enable
    0,              // AA1: antialiasing
    1,              // PACC: primitive context
    0,              // FST: texture coord (0=stq, 1=uvw)
    0               // PRMODECONT
));
ADDTOPKT(SCE_GS_RGBAQ, SCE_GS_SET_RGBAQ(128,128,128,128,0)); // white, full alpha
```

### Finish Rendering (Texture Cache Flush)
```cpp
MAKE128(ltmp, GS_TEXFLUSH, 0x0L);
RWDMA_ADD_TO_PKT(ltmp);
```

### Restore RW State After Post-Effects
```cpp
ADDTOPKT(SCE_GS_TEST_1,  skyTest_1);
ADDTOPKT(GS_ALPHA_1,     skyAlpha_1);
ADDTOPKT(GS_FOGCOL,      skyFogcol);
ADDTOPKT(SCE_GS_ZBUF_1,  skyZbuf_1);
```

---

## 32-Pixel Strip Rendering

Full-screen effects rendered in 32-pixel-wide vertical strips:
- Maintains texture cache locality
- Standard PS2 optimization for full-screen post-effects
- Each strip is a sprite primitive with texture coords

---

## Interlace Handling

### Display Configuration
```cpp
// DISPLAY1
tGS_DISPLAY1 {
    DH = screenHeight - 1,
    DW = width * (MAGH+1) - 1,
    DX = 636 + (2560 - (DW+1)),  // horizontal centering
    DY = 50,                       // vertical position
    MAGH = (832px) ? 2 : 3,       // horizontal magnification
    MAGV = 0,                      // vertical magnification
    MODE = 0,                      // interlace mode
    PFF = 0,                       // frame format
    DPMS = 0                       // power management
};

// DISPFB1
tGS_DISPFB1 {
    FBP = addr >> 5,               // frame buffer pointer
    FBW = width >> 6,              // frame buffer width
    PSM = 0,                       // pixel storage (32-bit)
    FBMSK = 0,                     // mask
    DAH = 0,                       // display area height offset
    DAH2 = 1                       // double-buffer field offset
};
```

### PMODE
```cpp
tGS_PMODE {
    EN1 = 1,        // display channel 1 enable
    EN2 = 2,        // display channel 2 enable
    CRTMD = 0,      // CRT mode
    MMOD = 0,       // blending mode
    AMOD = 0,       // alpha mode
    SLBG = 0,       // background color blend
    ALP = 0x80      // alpha blending value (128 = 1.0)
};
```

---

## Heat Haze FX (PS2-specific)

- Scan size: 24×24 pixels
- Render size: 24×24 pixels
- Scaled by HUD_MULT on other platforms
- Uses texture coordinate offset animation

---

## Radiosity (PS2)

- `m_RadiosityPixelsX = SCREEN_DRAW_WIDTH` (PS2)
- Uses screen buffer copy for feedback
- Iterative blur/add for ambient occlusion-like effect

---

## Common GS Register Patterns

### Enable Dithering
```cpp
ADDTOPKT(SCE_GS_DTHE, 1);  // dither enable
ADDTOPKT(SCE_GS_DIMX, ditherMatrix);  // 4x4 dither matrix
```

### Disable Depth Write
```cpp
ADDTOPKT(SCE_GS_ZBUF_1, zbuf | (1L << 32));  // write disabled
```

### Set Alpha Blend
```cpp
ADDTOPKT(SCE_GS_ALPHA_1, SCE_GS_SET_ALPHA(
    A,      // A factor: 0=Cd, 1=Cs, 2=0
    B,      // B factor
    C,      // C factor
    D,      // D factor
    FIX     // FIX value (0-255)
));
```
