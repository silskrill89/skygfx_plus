---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# GTA IV Forward+ Rendering

> **Line-cite refresh (2026-12-31, render/shader lane):** the constants moved from
> `forwardplus.cpp` into `fp_internal.h:9-14` (`FP_TILE_SIZE`, `FP_GRID_W/H`, `FP_MAX_LIGHTS`,
> `FP_LIGHTS_PER_TILE`, `FP_MAX_LIGHTS_GPU`), culling into `fp_cull.cpp:13`, and the
> two-nearest-lights resolver into `VehiclePBR_Modern.hlsl:320` — every `forwardplus.cpp:NN` cite
> below has been re-anchored to those lines. `docs/reports/spec-docs-correlation.md` D-R9.

## Overview

SkyGFX Plus implements a Forward+ (tiled forward) renderer for GTA IV-style lighting on buildings and vehicles. This enables per-pixel PBR lighting with up to 4 dynamic lights per tile (verified against fp_internal.h:13), running entirely within the D3D9 SM 3.0 constraint. The pixel shader resolves the two nearest lights of a tile (VehiclePBR_Modern.hlsl:320 (ClusterResolve2)).

## Forward+ Pipeline

### Pass 1: Depth Pre-Pass

Renders all opaque geometry to a depth-only target. This avoids shading invisible fragments in the lighting pass.

**Cost**: ~5-10% additional vertex processing. Eliminates ~30-40% pixel shader work in dense scenes.

### Pass 2: Light Culling (CPU-side)

GTA SA's limited dynamic light count allows CPU-side light culling per tile:

1. Divide screen into 16x16 pixel tiles (verified against fp_internal.h:9)
2. For each light, test its sphere against the tile's view-space AABB (a frustum slab between the near and far planes)
3. Store up to 4 light indices per tile in an RGBA8 tile texture (verified against fp_internal.h:13)
4. Upload per-tile light list as shader constant array

Up to 256 lights are collected per frame (fp_internal.h:12) and at most 32 are published to PS constants (verified against fp_internal.h:14). The tile grid is 128x128, covering up to 2048px (fp_internal.h:10-11).

**Why not compute shader?** D3D9 SM 3.0 has no compute shader support. CPU culling is sufficient at GTA SA's light counts.

### Pass 3: Shaded Render

Geometry is rendered with full PBR:
- GGX normal distribution
- Correlated Smith visibility
- Schlick Fresnel approximation
- Burley diffuse (vehicles and buildings) (verified against VehiclePBR_Modern.hlsl:415-422 (BurleyDiffuse))

## Atom comparison

O3DE Atom's clustered forward+ culling differs from this implementation:

| Aspect | Atom | SkyGFX Plus |
|--------|------|-------------|
| Tile size | 16x16 pixels | 16x16 pixels (fp_internal.h:9) |
| Depth subdivision | Up to 8 depth bins per tile (NVLC) | None — a single view-space frustum slab per tile, near to far (fp_cull.cpp:13 (CullLightsToTiles)) |
| Entries per bin | 256 | 4 lights per tile (fp_internal.h:13) |
| Culling | GPU compute | CPU-side sphere-vs-AABB (fp_cull.cpp:13 (CullLightsToTiles)) |

Atom's per-tile depth bins give finer light lists on scenes with a large depth range. Splitting the slab into depth bins is a possible future optimization here, but the CPU cull is already cheap at GTA SA's light counts.

## PBR Implementation

### BRDF Components

```hlsl
// GGX/Trowbridge-Reitz normal distribution
float GGX(float3 N, float3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / (PI * denom * denom);
}

// Smith correlated visibility (height-correlated)
float Smith(float3 N, float3 V, float3 L, float roughness) {
    float a = roughness * roughness;
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float vis = 0.5 / lerp(NdotL * (1.0 - a) + a, NdotV * (1.0 - a) + a, 0.5);
    return vis;
}

// Schlick Fresnel
float3 Schlick(float3 F0, float3 H, float3 V) {
    float cosTheta = max(dot(H, V), 0.0);
    return F0 + (1.0 - F0) * pow(1.0 - cosTheta, 5.0);
}
```

### Diffuse Models

| Model | Formula | Used For |
|-------|---------|----------|
| Burley | `(1/PI) * (1 + (Fd90-1)*pow(1-NdotL,5)) * (1 + (Fd90-1)*pow(1-NdotV,5))` | Vehicles |
| Burley | same model, sigma = roughness, kD-weighted | Buildings (verified against VehiclePBR_Modern.hlsl:415-422 (BurleyDiffuse)) |

### Light Attenuation

```hlsl
float attenuation = 1.0 / (lightRange * lightRange);
float distSq = dot(lightVec, lightVec);
attenuation *= max(0.0, 1.0 - distSq / (lightRange * lightRange));
attenuation *= attenuation; // Smooth falloff
```

## Light Types

| Type | Source | Max Count |
|------|--------|-----------|
| Directional (Sun) | Timecyc.dat | 1 (always active) |
| Point lights | Dynamic objects, explosions, weapon fire | 4 per tile (verified against fp_internal.h:13); 32 uploaded max (fp_internal.h:14) |
| Ambient | Timecyc.dat | 1 |

### Light Data Upload

Per-frame, the light data is packed into shader constants:

| Constants | Content |
|-----------|---------|
| c25-c32 | Light positions (x, y, z, range) |
| c33-c40 | Light colours (r, g, b, intensity) |
| c41 | Active light count per tile |
| c42 | Per-tile light bitmask |

## Performance

| Scene Complexity | Draw Calls | Pixel Shader | Frame Time |
|-----------------|------------|--------------|------------|
| 0 lights | ~3000 | ~40 instr | +5% |
| 4 lights | ~3000 | ~200 instr | +20% |
| 8 lights | ~3000 | ~360 instr | +35% |

**Tile size**: 16x16 pixels (verified against fp_internal.h:9) over a 128x128 tile grid (fp_internal.h:10-11) — the balance between CPU culling cost and GPU over-shading.

## Limitations

- **No shadow maps**: D3D9 SM 3.0 lacks depth-compare samplers for efficient PCF
- **No compute shaders**: Light culling is CPU-side (adequate for GTA SA's light counts)
- **Transparency**: Forward transparent geometry uses the same light grid but cannot re-cull
- **No IBL**: Image-based lighting is handled separately in the unified pipeline

## See Also

- Pipelines/Overview (SKYGFXPLUS_DOCS)
- [[Shader Architecture]]
- [[INI Configuration]]
