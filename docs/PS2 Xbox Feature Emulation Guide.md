---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# PS2/Xbox Feature Emulation Guide for SkyGFX

## Overview

This document catalogs every PS2 and Xbox rendering feature that differs from the PC version, and provides concrete HLSL/C++ implementation approaches for emulating each one in skygfx.

## Priority Features to Emulate

### HIGH PRIORITY - Visible in Most Screenshots

#### 1. GS Color Clamping (PS2)
**What it is**: PS2 computes alpha blending at 9-bit internal precision per channel. COLCLAMP register controls whether results are clamped [0,255] (COLCLAMP=1) or ANDed with 0xFF (COLCLAMP=0, allows wraparound).

**Why it matters**: Causes subtle color differences at extreme brightness values. Over-bright highlights clip differently on PS2 vs PC.

**Emulation approach**:
```hlsl
// In pixel shader post-blend emulation:
float3 result = srcBlend.rgb + dstBlend.rgb;
// PS2 COLCLAMP=1 behavior (default):
result = saturate(result);  // clamp to [0,1]
// PS2 COLCLAMP=0 behavior:
// result = fmod(result, 1.0);  // wrap around (rarely used)
```

**Implementation location**: Post-FX pass or per-draw-state in C++ code. Can be added as a global shader constant that controls clamping behavior.

**skygfx integration**: Add `ps2ColorClamp` config option. Apply in the rendering callback after blend calculation, or in a post-process shader that reads from the previous frame.

#### 2. Hardware Dither Matrix (PS2)
**What it is**: PS2 has a configurable 4x4 dither matrix (3-bit signed, -4 to +3). Applied per-pixel based on screen position (x%4, y%4). Reduces banding in gradients.

**Why it matters**: PS2 skies, fog, and distance haze have visible dithering patterns. PC version shows clean gradients but with color banding artifacts.

**Emulation approach**:
```hlsl
// Dither matrix (PS2 default pattern)
static const float ditherMatrix[4][4] = {
    -4,  0, -3,  1,
     2, -2,  3, -1,
    -3,  1, -4,  0,
     3, -1,  2, -2
};

float ditherPS2(float2 screenPos) {
    int x = (int)screenPos.x % 4;
    int y = (int)screenPos.y % 4;
    return ditherMatrix[y][x] / 128.0;  // Normalize to [-0.03125, 0.0234]
}

// Apply in post-FX or per-pixel
float3 applyPS2Dither(float3 color, float2 screenPos) {
    float d = ditherPS2(screenPos);
    return color + d;
}
```

**Implementation location**: Post-FX shader pass. Apply after all rendering, before final output.

**skygfx integration**: Add `ps2Dither` config option. Create a new `ps2Dither.hlsl` shader that applies the dither pattern. Load as a post-FX pass in the rendering pipeline.

#### 3. Dual-Pass Alpha Test (PS2)
**What it is**: PS2 GS alpha test failure options are limited. RW uses two passes:
1. Pass 1: Draw with alpha test (reject transparent pixels)
2. Pass 2: Draw same geometry with alpha blending (blend semi-transparent pixels)

**Why it matters**: Foliage, fences, chain-link, and vegetation look wrong on PC without this. PC either shows hard alpha edges or incorrect blending.

**Emulation approach**:
```cpp
// In custom rendering callback:
void DualPassRender(RpAtomic* atomic) {
    // Pass 1: Alpha test only (no blend)
    SetAlphaTest(true, GREATER, 0x60);
    SetAlphaBlend(false);
    RenderAtomic(atomic);

    // Pass 2: Alpha blend only (no test)
    SetAlphaTest(false);
    SetAlphaBlend(true, SRC_ALPHA, ONE_MINUS_SRC_ALPHA);
    RenderAtomic(atomic);
}
```

**Implementation location**: `buildingPipe.cpp` and `vehiclePipe.cpp` render callbacks. The `dualPassWorld` config option already exists but needs refinement.

**skygfx integration**: Already partially implemented. Verify the alpha test reference value matches PS2 behavior (typically 0x60 for foliage).

#### 4. PS2 Texture Modulation (TFX)
**What it is**: PS2 TEX0 register's TFX field controls how texture color combines with vertex color:
- **MODULATE (0)**: tex * vert_color (default)
- **DECAL (1)**: tex replaces vert_color
- **HIGHLIGHT (2)**: tex + vert_color
- **HIGHLIGHT2 (3)**: tex + vert_color, replace alpha

**Why it matters**: PC RenderWare uses D3D texture stage states that produce slightly different results. The difference is visible in how lit surfaces look.

**Emulation approach**:
```hlsl
// In pixel shader:
float4 texColor = tex2D(diffuseSampler, texCoord);
float4 vertColor = input.color;

switch (tfxMode) {
    case 0: // MODULATE
        result = texColor * vertColor;
        break;
    case 1: // DECAL
        result = float4(vertColor.rgb * (1 - texColor.a) + texColor.rgb * texColor.a, vertColor.a);
        break;
    case 2: // HIGHLIGHT
        result = min(texColor * vertColor + vertColor, 1.0);
        break;
    case 3: // HIGHLIGHT2
        result = float4(min(texColor.rgb * vertColor.rgb + vertColor.rgb, 1.0), vertColor.a);
        break;
}
```

**Implementation location**: All building and vehicle pixel shaders (normMapBuildingPS, GTAIVBuilding_ps, etc.)

**skygfx integration**: Add TFX mode as a shader constant (c19.w or similar). Modify existing shaders to switch modulation modes.

### MEDIUM PRIORITY - Noticeable in Specific Scenes

#### 5. PS2 Interlace Emulation
**What it is**: PS2 outputs 480i. Context 1 renders even lines, Context 2 renders odd lines, each at half vertical resolution. Half-pixel offset between contexts.

**Why it matters**: Creates a subtle "softness" on PS2 that's absent on PC. PC renders full progressive frame.

**Emulation approach**:
```hlsl
// Post-process interlace filter
float4 interlacePS(float2 texCoord : TEXCOORD0) : COLOR {
    float4 color = tex2D(backBuffer, texCoord);
    float line = texCoord.y * resolution.y;
    
    // Apply half-pixel vertical offset for odd/even fields
    if (fmod(frameCount, 2) == 0) {
        // Even field: sample even lines
        if (fmod(line, 2) != 0) color = tex2D(backBuffer, texCoord + float2(0, 0.5/resolution.y));
    } else {
        // Odd field: sample odd lines
        if (fmod(line, 2) == 0) color = tex2D(backBuffer, texCoord - float2(0, 0.5/resolution.y));
    }
    
    return color;
}
```

**Implementation location**: Post-FX pass after all rendering.

**skygfx integration**: Add `ps2Interlace` config option. Apply as a final post-process step.

#### 6. PS2 Framebuffer Recursive Drawing
**What it is**: PS2 can render to the same memory used as a texture source. The texture cache reads before the framebuffer write overwrites.

**Why it matters**: Used for motion blur, reflections, heat haze on PS2. PC uses separate render targets.

**Emulation approach**: Already handled by skygfx's existing render-to-texture mechanisms. The PS2 trick is automatic on PC since render targets are separate from texture memory.

**Implementation location**: Already implemented in skygfx's post-FX system.

#### 7. Xbox Per-Pixel Specular
**What it is**: Xbox vehicle pipe uses NV2A register combiners for per-pixel specular highlights on car bodies.

**Why it matters**: Vehicles look flatter on PC without per-pixel specular.

**Emulation approach**:
```hlsl
// In vehicle pixel shader:
float3 viewDir = normalize(cameraPos - worldPos);
float3 halfVec = normalize(lightDir + viewDir);
float spec = pow(saturate(dot(normal, halfVec)), specularPower);
float3 specular = spec * lightColor * specMap;

// Combine with diffuse
result.rgb = diffuse.rgb + specular.rgb;
```

**Implementation location**: `normMapVehiclePS.hlsl` and `GTAIVVehicle_ps.hlsl`

**skygfx integration**: Already partially in normMapVehiclePS. Need to add specular power/intensity as shader constants.

#### 8. Xbox Environment-Mapped Reflections
**What it is**: Xbox uses proper cube map reflections on vehicles (vs PS2's sphere mapping).

**Why it matters**: Vehicle reflections look different between platforms.

**Emulation approach**:
```hlsl
// Cube map reflection
float3 viewDir = normalize(cameraPos - worldPos);
float3 reflectDir = reflect(-viewDir, normal);
float4 envColor = texCUBE(envMapSampler, reflectDir);

// Fresnel-based intensity
float fresnel = pow(1.0 - saturate(dot(viewDir, normal)), fresnelPower);
result.rgb = lerp(diffuse.rgb, envColor.rgb, envColor.a * fresnel);
```

**Implementation location**: Vehicle shaders (GTAIVVehicle_vs/ps, normMapVehiclePS)

### LOW PRIORITY - Subtle Differences

#### 9. PS2 Post-Processing Color Filters
**What it is**: PS2 has specific color filter implementations (orange evening sky in Los Santos) that differ from PC.

**Emulation approach**: Use timecycle-aware color grading in post-FX.

#### 10. PS2 Texture Swizzling
**What it is**: PS2 textures are swizzled in non-linear memory layout.

**Emulation approach**: Not needed on PC - D3D handles texture formats natively. Skygfx already converts PS2 textures via TXD files.

#### 11. GS Per-Vertex Fog
**What it is**: PS2 GS fog operates on per-vertex fog values, interpolated across triangles.

**Emulation approach**: Already handled by vertex shaders outputting fog coordinates.

## Implementation Priority Matrix

| Feature | Impact | Difficulty | Status |
|---------|--------|------------|--------|
| GS Color Clamping | High | Medium | Not started |
| HW Dither Matrix | High | Low | Not started |
| Dual-Pass Alpha | High | Medium | Partial (dualPassWorld) |
| PS2 TFX Modulation | High | Low | Not started |
| Interlace Emulation | Medium | Low | Not started |
| Xbox Per-Pixel Spec | Medium | Medium | Partial (normMap) |
| Xbox Cube Reflections | Medium | Medium | Partial (envMap) |
| PS2 Color Filters | Low | High | Not started |

## Cross-References
- [[PS2 DMA and VU1 System]] — Full PS2 hardware reference
- Hardware Differences (SKYGFXPLUS_DOCS) — Platform comparison
- Hardware/Overview (SKYGFXPLUS_DOCS) — Platform hardware deep-dives
- Hardware/PS2 GS (SKYGFXPLUS_DOCS) — GS pixel pipeline details
- Hardware/Xbox NV2A (SKYGFXPLUS_DOCS) — NV2A register combiner details
- [[Shader Architecture]] — Current shader pipeline
- [[ReVC Shader System Reference]] — D3D9 register layout reference
- [[SkyGFX Source Code Reference]] — Code locations for modifications
