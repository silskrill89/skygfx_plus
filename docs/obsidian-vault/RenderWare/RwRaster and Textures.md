---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - raster
  - texture
  - txd
  - pixel-format
  - d3d9
---

# RwRaster and Textures

## RwRaster

The raster is the fundamental image container in RW. It holds pixel data in a platform-specific format, supporting both system memory and GPU (texture) memory.

### Struct Layout (RW 3.6)

```cpp
struct RwRaster {
    RwRaster    *parent;      // Parent raster (for sub-rasters, mip chains)
    RwUInt8     *cpPixels;    // Pixel data pointer (system memory)
    RwUInt8     *palette;     // Palette data pointer (for palletized formats)
    RwInt32      width;       // Raster width in pixels
    RwInt32      height;      // Raster height in pixels
    RwInt32      depth;       // Bits per pixel (8, 16, 24, 32)
    RwInt32      stride;      // Stride in bytes (width × depth / 8, aligned)
    RwUInt16     nOffsetX;    // X offset (for sub-rasters)
    RwUInt16     nOffsetY;    // Y offset (for sub-rasters)
    RwUInt8      cType;       // Raster type (see below)
    RwUInt8      cFlags;      // Raster flags (see below)
    RwUInt8      privateFlags;// Internal flags
    RwUInt8      cFormat;     // Platform-specific format hint
    RwUInt8      cUsage;      // Platform-specific usage hint
    RwBool       isClipped;   // Clipped/empty raster flag
    void        *privateData; // Platform-specific texture object
};
```

### Raster Types (cType)

| Type | Value | Description |
|------|-------|-------------|
| `rwRASTERTYPENORMAL` | 0 | Standard texture |
| `rwRASTERTYPEZBUFFER` | 1 | Depth buffer |
| `rwRASTERTYPECAMERA` | 2 | Camera framebuffer |
| `rwRASTERTYPETEXTURE` | 3 | Texture raster |
| `rwRASTERTYPECAMERATEXTURE` | 4 | Camera + texture (render target) |
| `rwRASTERTYPEMASK` | 5 | Mask raster |

### Raster Flags (cFlags)

| Flag | Value | Meaning |
|------|-------|---------|
| `rwRASTERPIXELLOCKED` | 0x01 | Pixels are locked |
| `rwRASTERPIXELLOCKEDREAD` | 0x02 | Pixels locked for reading |
| `rwRASTERPIXELLOCKEDWRITE` | 0x04 | Pixels locked for writing |
| `rwRASTERPIXELLOCKEDFULLWIDTH` | 0x10 | Lock covers full width (no stride padding) |

### Private Flags (privateFlags)

| Flag | Value | Meaning |
|------|-------|---------|
| `rwRASTERPRIVATEFLAGSALLOCATED` | 0x01 | Raster owns pixel memory |
| `rwRASTERPRIVATEFLAGSUSEROWNED` | 0x02 | User owns pixel memory |
| `rwRASTERPRIVATEFLAGSFORMATMIP` | 0x04 | Raster has mip maps |
| `rwRASTERPRIVATEFLAGSFORMATCUBEMAP` | 0x10 | Cube map raster |
| `rwRASTERPRIVATEFLAGSFORMATAUTOMIPMAP` | 0x20 | Auto-generate mip maps |

### Platform-Specific Format (cFormat)

In D3D9, `cFormat` stores the `D3DFORMAT` enum value (e.g., `D3DFMT_A8R8G8B8 = 21`, `D3DFMT_DXT1 = 827611204`).

The `cUsage` field stores `D3DUSAGE` flags (e.g., `D3DUSAGE_RENDERTARGET = 0x01`, `D3DUSAGE_AUTOGENMIPMAP = 0x400`).

### D3D9 Private Data

In the D3D9 driver, `privateData` points to:

```cpp
struct RwD3D9Raster {
    IDirect3DTexture9 *texture;  // D3D9 texture object
    IDirect3DSurface9 *surface;  // Surface (for render targets, depth buffers)
    D3DFORMAT          format;   // D3D9 pixel format
    D3DPOOL            pool;     // Memory pool (D3DPOOL_MANAGED, D3DPOOL_DEFAULT)
    RwUInt32           usage;    // D3DUSAGE flags
};
```

## RwTexture

The texture wraps a raster with sampler state and naming.

```cpp
struct RwTexture {
    RwRaster    *raster;       // The raster containing pixel data
    RwTexture   *next;         // Next texture in dictionary linked list
    RwTexture   *prev;         // Previous texture in dictionary linked list
    RwChar       name[32];     // Texture name (null-terminated)
    RwChar       maskName[32]; // Alpha mask texture name
    RwInt32      refCount;     // Reference count
    RwBool       isRasterLocked; // Raster lock state
};
```

### Sampler State (Stored Elsewhere)

RW stores texture addressing and filtering state separately from the texture object. In GTA SA, sampler state is set via:

```cpp
// Texture addressing
RwD3D9SetTextureAddressMode(0, D3DTADDRESS_WRAP);  // s0: wrap

// Texture filtering
RwD3D9SetTextureFilterMode(0, RwTextureFilterMode::FILTER_LINEAR);

// Border color (for clamp modes)
RwD3D9SetTextureBorderColor(0, D3DCOLOR_RGBA(0,0,0,0));
```

The D3D9 driver reads these from global state, not from the texture object.

## RwTexDictionary

A texture dictionary is a container of textures, serialized as a TXD file.

```cpp
struct RwTexDictionary {
    RwTexture *textures;      // Linked list of textures
    RwLLLink   lInInstance;   // Instance list link
    void      *privateData;   // Plugin extension data
};
```

### TXD Stream Layout

```
Texture Dictionary (0x16)
  ├── Struct (Texture Dictionary)
  └── Raster (0x15) × N
      ├── Struct (Raster)
      │   ├── platformFlags (RwUInt32)
      │   ├── width, height, depth (RwUInt32)
      │   └── format (platform-specific)
      ├── String (texture name)
      ├── String (mask name)
      └── Extension
          └── Raster Data (native pixel data)
```

### Raster Data (Native Data)

The `Raster` chunk's native data stores platform-specific pixel encoding:

**PC (D3D9):**
- Uncompressed: Raw RGBA/ARGB/565 data with row stride
- Compressed: DXT1, DXT3, or DXT5 blocks
- Format type encoded in `Struct.platformFlags`

**PS2:**
- Swizzled texture data (page-ordered)
- GS pixel storage format (CT32, CT16, IDTEX4, IDTEX8)
- CLUT data follows texel data

**Xbox:**
- Xbox-specific DXT variants (Xbox DXT1/3/5 with pre-multiplied alpha)
- YUV surfaces for video
- Swizzled formats for EDRAM access

## Pixel Format Conversion (PS2 → PC)

When SkyGFX loads PS2 TXDs, it must convert:

| PS2 PSM | D3D9 Format | Conversion |
|---------|-------------|------------|
| CT32 (0) | A8R8G8B8 | Byte swap RGBA → ARGB |
| CT16 (2) | R5G6B5 or A4R4G4B4 | Expand to 32-bit |
| IDTEX8 (20) | A8R8G8B8 | CLUT lookup per texel → full RGBA |
| IDTEX4 (19) | A8R8G8B8 | CLUT lookup × 16 → full RGBA |

The swizzle must also be reversed — PS2 textures are page-swizzled, PC textures are linear.

## Texture Management in GTA SA

### Texture Loading Flow

```
TXD file read → RwTexDictionaryStream → RwTexDictionary
  → For each Raster chunk:
    → RasterStreamReadNativeData → platform decoder
    → Create RwRaster (sys mem)
    → If GPU: D3D9RasterCreateTexture → IDirect3DTexture9
```

### Texture Dictionary Pool (TxdStore)

```cpp
// Per-slot TXD management
struct TxdDef {
    RwTexDictionary *texDict;  // Loaded texture dictionary
    RwChar name[32];           // Slot name
    RwBool hasLoaded;          // Load state
};
```

GTA SA stores up to ~200 TXD slots. Each slot can hold one texture dictionary. Textures are referenced by name string.

### Texture Reference Counting

Textures are reference-counted. When an `RpMaterial` references a texture:
```cpp
RpMaterialSetTexture(material, texture);  // Increments texture->refCount
```

When the material is destroyed:
```cpp
RpMaterialDestroy(material);  // Decrements texture->refCount
```

When `refCount` reaches 0, the texture is destroyed and GPU memory freed.

## Common Raster Operations

### Creating a Raster

```cpp
RwRaster *RwRasterCreate(RwInt32 width, RwInt32 height,
                         RwInt32 depth, RwUInt32 flags);

// Example:
RwRaster *tex = RwRasterCreate(512, 512, 32, rwRASTERTYPETEXTURE);
```

### Locking and Writing Pixels

```cpp
RwUInt8 *RwRasterLock(RwRaster *raster, RwUInt8 lockFlags);
void RwRasterUnlock(RwRaster *raster);

// Example — fill with white:
RwUInt8 *pixels = RwRasterLock(raster, rwRASTERPIXELLOCKEDWRITE);
for (int y = 0; y < raster->height; y++) {
    RwUInt32 *row = (RwUInt32*)(pixels + y * raster->stride);
    for (int x = 0; x < raster->width; x++) {
        row[x] = 0xFFFFFFFF;  // White
    }
}
RwRasterUnlock(raster);
```

### Sub-Rasters

Sub-rasters share pixel data with a parent:
```cpp
RwRaster *sub = RwRasterCreate(64, 64, 32, rwRASTERTYPENORMAL);
sub->parent = parentRaster;  // Shares parent's pixel memory
sub->nOffsetX = 128;         // Offset into parent
sub->nOffsetY = 64;
```

Used for atlas textures where multiple sub-textures live in one image.

## Texture Compression (DXT)

GTA SA PC uses DXT compression for most textures. Format mapping:

| RW Internal Format | D3D9 Format | Compression Ratio |
|-------------------|-------------|-------------------|
| 0x15 (DXT1) | D3DFMT_DXT1 | 6:1 (RGB, 1-bit alpha) |
| 0x16 (DXT3) | D3DFMT_DXT3 | 4:1 (explicit alpha) |
| 0x17 (DXT5) | D3DFMT_DXT5 | 4:1 (interpolated alpha) |

DXT decompression in shaders:
```hlsl
// DXT1 block: 2 colors (16-bit 565 each) + 4×4 index bitmap
// Hardware decodes during texture sample
tex2D(sampler, uv);  // Transparent
```

## Memory Locations

| Address | Function |
|---------|----------|
| `0x58A260` | `RwRasterCreate()` |
| `0x58A660` | `RwRasterDestroy()` |
| `0x58A730` | `RwRasterLock()` |
| `0x58A880` | `RwRasterUnlock()` |
| `0x58A460` | `RwRasterSetFromImage()` |
| `0x5906C0` | `RwTextureCreate()` |
| `0x590720` | `RwTextureDestroy()` |
| `0x590760` | `RwTextureSetName()` |
| `0x58E2C0` | `RwTexDictionaryCreate()` |
| `0x58E400` | `RwTexDictionaryStream()` |

## See Also

- [[RenderWare SDK Notes]] — TXD stream format and section IDs
- [[RenderWare/RpMaterial and MatFX]] — How materials reference textures
- [[RenderWare/RwCamera and RpWorld]] — How rasters serve as framebuffers
- [[RenderWare/Plugin System]] — Texture plugin registration
- [[Hardware/PS2 GS]] — PS2 texture format details (CT32, IDTEX, swizzle)
