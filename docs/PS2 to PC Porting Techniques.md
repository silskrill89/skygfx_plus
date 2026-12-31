---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - ps2
  - pc
  - porting
  - emulation
  - rendering
  - shaders
---

# PS2 to PC Porting Techniques

## Overview

Porting PS2 rendering to PC requires understanding and emulating the Graphics Synthesizer's fixed-function pipeline using programmable shaders. This guide documents established techniques for each GS feature.

## Feature Emulation Matrix

| PS2 Feature | PC Emulation | Difficulty | Accuracy |
|-------------|-------------|------------|----------|
| GS Color Clamping (COLCLAMP) | HLSL saturate() / manual fmod | Easy | High |
| 4x4 Dither Matrix (DTHE+DIMX) | Screen-space hash + offset in PS | Medium | High |
| Dual-Pass Alpha Test | Two draw calls per atomic | Medium | Medium |
| Texture Modulation (TFX) | Switch on shader constant | Easy | High |
| Interlacing | Half-res + offset sampling | Medium | Medium |
| Framebuffer Recursive Draw | Separate RT + copy | Hard | Low |
| Texture Swizzling | Pre-process on load | Medium | Exact |
| Per-Vertex Fog | VS fog coord output | Easy | High |
| 32-Pixel Strip Rendering | Not needed (full-screen quad) | N/A | N/A |

## COLCLAMP Emulation

The PS2 GS computes blending at 9-bit precision. The COLCLAMP register controls clamping behavior:

```hlsl
// COLCLAMP=1: clamp to [0, 255]
result = saturate(result);

// COLCLAMP=0: wrap at 0xFF (AND)
result = frac(result); // GLSL fmod(result, 1.0)
```

**Note**: This must be applied per-pixel after the blend calculation, which requires either:
- A separate post-process pass (most accurate)
- Per-draw blend-state modification (approximate)

## Dither Matrix Emulation

```hlsl
// PS2 default 4x4 dither matrix (3-bit signed, -4 to +3)
static const int ditherMatrix[4][4] = {
    { -4,  0, -3,  1 },
    {  2, -2,  3, -1 },
    { -3,  1, -4,  0 },
    {  3, -1,  2, -2 }
};

float ps2Dither(float2 screenPos, float bitDepth) {
    int x = (int)screenPos.x & 3;
    int y = (int)screenPos.y & 3;
    return (float)ditherMatrix[y][x] / (pow(2.0, bitDepth));
}

// Apply before final output
output.rgb += ps2Dither(screenPos, 8.0);
```

**Configurable via**: `ps2Dither` INI option. DIMX register can load custom matrices.

## Dual-Pass Alpha Test

The PS2 GS can write color but discard depth when a pixel fails alpha test. PC can't do this per-pixel, so we render twice:

```cpp
// Pass 1: Z-write ON, blend OFF (opaque pixels)
device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
device->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
device->SetRenderState(D3DRS_ALPHAREF, 0x60);
RenderAtomic(atomic);

// Pass 2: Z-write OFF, blend ON (transparent pixels)
device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
RenderAtomic(atomic);
```

**Cost**: 2x draw calls for transparent geometry. Cull non-transparent atomics early.

## TFX Texture Modulation

The PS2 TEX0 register's TFX field controls texture*color combination:

```hlsl
switch (tfxMode) {
    case 0: // MODULATE: tex * vert_color
        return texColor * vertColor;
    case 1: // DECAL: tex replaces vert_color
        return float4(lerp(vertColor.rgb, texColor.rgb, texColor.a), vertColor.a);
    case 2: // HIGHLIGHT: tex + vert_color
        return min(texColor * vertColor + vertColor, 1.0);
    case 3: // HIGHLIGHT2: tex + vert_color, replace alpha
        return float4(min(texColor.rgb * vertColor.rgb + vertColor.rgb, 1.0), vertColor.a);
}
```

**Per-pipeline mapping:**
- Pass TFX mode as shader constant c19.x
- Modify existing building/vehicle shaders to check this constant
- Default (PC): MODULATE. Override per-draw via material config

## Interlace Emulation

```hlsl
// Screen-space interlace with half-pixel offset
float2 offset = float2(0, 0.5 / resolution.y);
float field = fmod(frameCount, 2.0);
float2 uv = texCoord + (field == 0 ? offset : -offset) * (1.0 - fmod(texCoord.y * resolution.y, 2.0));

// Or simpler: just blend alternating scanlines
float line = texCoord.y * resolution.y;
if (fmod(line, 2.0) != field) uv += offset;
```

## GS Framebuffer Effects

### Recursive Drawing
PS2 can render-to-texture without explicit RT management. On PC:
1. Create a separate render target
2. Copy screen → RT texture
3. Render new geometry using RT as texture input
4. Repeat for feedback passes

### Fast Screen Draw (32-pixel strips)
PS2 uses 32-pixel vertical strips for cache locality. On PC this is unnecessary — GPUs handle full-screen quads efficiently via texture cache hardware.

### Double Half Clear
PS2 can clear color and Z simultaneously by writing to both framebuffer and Z-buffer in one pass. On PC, use `Clear(true, true, ...)` for the same effect.

## Practical Implementation Strategy

### High Priority (Biggest Visual Impact)
1. **Dual-pass alpha test** — vegetation, fences, windscreens
2. **PS2 texture modulation** (MODULATE2X) — building/grass brightness
3. **GS color clamping** — highlight handling

### Medium Priority
4. **Dither matrix** — sky/fog banding reduction
5. **Per-vertex fog** — distance haze accuracy

### Low Priority
6. **Interlace emulation** — subtle softness (mostly nostalgic)
7. **Framebuffer effects** — heat haze, motion blur (different approach on PC)

## Verification Methodology

1. Capture PS2 GS dump (Shift+F8 in PCSX2)
2. Replay in PCSX2 software renderer (ground truth)
3. Side-by-side comparison with SkyGFX output
4. Check specific registers: TEX0, ALPHA, TEST, COLCLAMP, DTHE
5. Validate per-pixel colour values at known test points

## See Also

- [[PS2 Rendering Pipeline]]
- [[PCSX2 Reverse Engineering Guide]]
- [[Hardware Differences]]
