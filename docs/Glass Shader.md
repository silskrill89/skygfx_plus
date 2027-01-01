# Glass Shader

#shaders #vehicles #glass

## Overview
Vehicle glass rendering with physically-based Fresnel reflections and per-vehicle tint system.

**File**: `shaders/ps/Glass_Vehicle.hlsl`
**Profile**: ps_3_0

## Features
- **Schlick Fresnel** with glass IOR 1.5 → F0 = 0.04
- **Sphere env mapping** (no pole pinching) via `SphereEnvMapUV()`
- **Sun lighting** — sunspot + broad highlight + Fresnel hotspot via `ComputeSunContribution()`
- **Per-vehicle tint** from C++ classification
- **Edge alpha thickening** at grazing angles (alpha increases, not darkening)

## Fresnel Model
```
F = F0 + (1 - F0) * (1 - cosθ)^5
```

## Per-Vehicle Tint System
Computed in C++ (`vehiclePipe.cpp`), passed as constants:
- **c22** = `{ tintR, tintG, tintB, opacity }` — glassParams
- **c23** = `{ isLight, lightBoost, tintStrength, 0 }` — lightParams

**Full register map (added 2026-12-31 — this doc previously listed only c22/c23):**
`Glass_Vehicle.hlsl:29-37` declares and reads `c1` fxParams (`.xy` = tanHalfFovX/Y),
`c12` directDir (world-space sun), `c22` glassParams, `c23` lightParams, `c25-c27`
view basis (viewRight/viewUp/viewFwd), `c28` skyParams {skyTop rgb, skyReflect}, and
`c46` layerCfg (`.z` = env cube snapshot bound on s6). See
`docs/reports/spec-docs-correlation.md` RS3.

### Detection Logic
1. Glass: `hasAlpha && alpha < 255 && texture NOT "vehiclelights"`
2. Light: `hasAlpha && alpha < 255 && texture IS "vehiclelights"`

### Tint Profiles by Vehicle Class
| Class | Model IDs | Tint |
|-------|-----------|------|
| Taxi | 420, 438 | Dark black (0.05, 0.05, 0.08) |
| Cop | 596-598, 427, 490, 528 | Dark black |
| Gang | 402, 467, 474, 478, 567, etc. | Dark black |
| Lowrider | 534-536, 575, 576 | Clear (0, 0, 0) |
| Casual | All others | Blue/turquoise (hash-based) |

## Blend Modes
- **Glass**: `SRCALPHA / INVSRCALPHA` (standard alpha)
- **Light**: `SRCALPHA / ONE` (additive glow)

## Rendering Paths
The shader has two distinct code paths:
1. **Light path** (`isLight > 0.5`): Nearly transparent, interior texture visible, subtle Fresnel glow at edges
2. **Glass path** (`isLight <= 0.5`): Dark base (RGB 68,68,68), Fresnel-blended env reflection, tint overlay, alpha thickened at grazing angles

## See Also
- [[VehiclePBR Modern]] — Main vehicle paint shader
- [[Vehicle Classification]] — How meshes are detected
- [[Vehicle Pipeline]] — How glass is routed
- [[PBR Common]] — Shared SphereEnvMapUV and F_Schlick functions
