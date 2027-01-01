# Building Pipeline

#buildings #pipeline

> **⚠️ Correlation fixes (2026-12-31, render/shader lane):**
> - **PBR VS corrected below**: the PBR path binds **`buildingPBRVS`** first
>   (`pipeline_shaders.cpp:551` `ownVS(IDR_BUILDINGPBRVS…)`, bound at `buildingPipe.cpp:4325`);
>   `xboxBuildingVS`/`xboxBuildingWindVS` are only the **load-failure fallback**
>   (`buildingPipe.cpp:4318` `fallbackSelected = (buildingPBRVS == NULL)` → binds `:4326`/`:4328`).
> - `buildingPipePS.hlsl` has **6** entry points (adds `main_terrainSplat` → `terrainSplatPS.cso`,
>   `IDR_TERRAINSPLATPS`, consumed by `bld_variants.cpp:272`); `fast_build.py` compiles **only**
>   `main_terrainSplat` from the root file — the other five compile from the `ps/` copies.
> - `stochasticBuildingPS.hlsl` is a **dead source** (no build rule, never embedded —
>   `dead-shader-resources.md` §C); live stochastic PS are `ps/simpleDetailStochasticPS.hlsl` and
>   `ps/xbox/xboxBuildingStochasticPS.hlsl`. Full findings: `docs/reports/spec-docs-correlation.md`.

## Overview

Building rendering supports PS2, Xbox, GTA IV, and PBR modes. Selected via `buildingPipe=` in INI. All modes route through `CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch`.

## Pipeline Modes

| INI Value | Enum | VS Used | PS Used | Description |
|-----------|------|---------|---------|-------------|
| `PS2` | `BUILDING_PS2` | `ps2BuildingVS` / `ps2BuildingWindVS` | `simplePS` / `simpleDetailPS` / `simpleDetailStochasticPS` | Classic PS2 building rendering with day/night blending |
| `Xbox` | `BUILDING_XBOX` | `xboxBuildingVS` / `xboxBuildingWindVS` | `xboxBuildingPS` / `xboxBuildingStochasticPS` | Xbox/PC enhanced with env maps and stochastic sampling |
| `GTAIV` | `BUILDING_GTAIV` | `gtaivBuildingVS` | `gtaivBuildingPS` | GTA IV forward pass (swapped via `ivMode` flag in PS2 path) |
| `PBR` | `BUILDING_PBR` | `buildingPBRVS` (primary; `xboxBuildingVS`/`xboxBuildingWindVS` only if it failed to load) | `VehiclePBR_Modern` (`main_building`) | PBR rendering: buildingPBRVS + BuildingPBR PS (headroom-blended prelight) |

**Note**: `BUILDING_GTAIV` is a shader swap within the PS2 callback — when `config->ivMode` is set, the PS2 path swaps to `gtaivBuildingVS`/`gtaivBuildingPS`.

## Merged Building Shaders

### `buildingPipePS.hlsl` — 6 entry points (only `main_terrainSplat` compiled from this root file)

| Entry Point | Original File | Description |
|-------------|---------------|-------------|
| `main_simple` | simplePS | Basic texture × color × colorscale |
| `main_simpleDetail` | simpleDetailPS | Texture × color × detailmap × 2 |
| `main_simpleFog` | simpleFogPS | Distance fog blending |
| `main_xboxBuilding` | xboxBuildingPS | Dual-layer env + diffuse |
| `main_normMapBuilding` | normMapBuildingPS | Normal-mapped lighting |
| `main_terrainSplat` | (new) | Terrain splat PS → `terrainSplatPS.cso` (`IDR_TERRAINSPLATPS`, `bld_variants.cpp:272`) |

### `stochasticBuildingPS.hlsl` — 3 entry points (**DEAD SOURCE — never compiled, never embedded**)

| Entry Point | Original File | Description |
|-------------|---------------|-------------|
| `main_simpleStochastic` | simpleStochasticPS | Stochastic sampling variant |
| `main_simpleDetailStochastic` | simpleDetailStochasticPS | Stochastic + detail |
| `main_xboxBuildingStochastic` | xboxBuildingStochasticPS | Stochastic Xbox env |

No external dependencies — inline hash-based jitter, no `StochasticSamplerPS.hlsl` include.

## Render Flow

```
buildingPipe.cpp
├── PS2 path   → ps2BuildingVS + simplePS/simpleDetailPS/simpleDetailStochasticPS
├── Xbox path  → xboxBuildingVS + xboxBuildingPS/xboxBuildingStochasticPS
├── PBR path   → buildingPBRVS + VehiclePBR_Modern (main_building); xboxBuildingVS only as load-failure fallback
└── GTAIV path → gtaivBuildingVS + gtaivBuildingPS (via ivMode flag)
```

All paths support:
- Day/night vertex color blending (`setDnParams`)
- Wind animation (`setWindParams`) for vegetation
- UV transform support (MatFX)
- Tag rendering (`TagRenderCB`)
- Stochastic sampling when `config->stochastic` is enabled and material has stochastic flag

## Dual-Pass Support

Buildings support alpha-tested dual-pass rendering via `dualPassBuilding` config. First pass writes depth with alpha test, second pass renders transparent.

## See Also

- [[Shader Architecture]] — How shaders compile and load
- [[Vehicle Pipeline]] — Vehicle rendering for comparison
- [[Backwards Compatibility]] — All INI settings verified
