# VehiclePBR Modern

#shaders #pbr #vehicles

> **⚠️ Register-map correction (2026-12-31, render/shader lane) — `shaders/ps/VehiclePBR_Modern.hlsl`
> is the source of truth** (register decls `:54-102`; deletion note `:104-111`):
> - **c0 `surfProps`, c2 `eyePos`, c4 `cloudShadow` no longer exist** — whole registers deleted
>   (no reader); the table rows below are struck.
> - **Profile**: all 7 entries compile **`ps_3_0`** (`tools/fast_build.py` multi_entry) — the old
>   "ps_2_0 legacy entries" split is gone.
> - Features **"Cloud shadow FBM noise"** and **"Normal buffer blending (stereo disparity)"** are
>   retired (c4 deleted; `s4` unread by every entry — `:44-46`).
> - `c22.w` = **metallicness** (`:61`, `:501-521`, contract `pipelinecommon.cpp:54-56`), not
>   `envFresnel`; the `metallicFactor = saturate((specF0-0.5)*2)` formula below is the old design.
> - Registers live but missing from the table: c20, c25-c28, c43, c44, c45, c46, c47, c48-c111
>   (cluster lights), c112 — current full map: `docs/reports/q29-shader-bounds-proof.md:65`.

## Overview
The unified vehicle pixel shader. **7 entry points** in one HLSL file, covering every vehicle rendering path from PS2 classics to full PBR.

**File**: `shaders/ps/VehiclePBR_Modern.hlsl`
**Profile**: ps_3_0 — **all 7 entries** (fixed 2026-12-31: the old "ps_2_0 legacy entry points compiled separately" split no longer exists; `fast_build.py` multi_entry compiles every entry `ps_3_0`)

## Entry Points

### `main` — PBR Vehicle
Full PBR rendering with GGX/Smith/Schlick specular BRDF. Uses glossiness workflow with metallic energy conservation.

**Features**:
- ~~Metallic energy conservation: `metallicFactor = saturate((specF0 - 0.5) * 2.0)` — near-zero diffuse when specF0 > 0.5~~ *(stale formula — metallicness rides `c22.w` directly, `:521`)*
- Clearcoat Fresnel: F0=0.04 dielectric base, drives env reflection visibility (3% → 25% at grazing)
- Paint-tinted reflections: tinted at normal, white at grazing (clearcoat model)
- Burley/Disney diffuse (non-metals)
- Energy conservation: `kD = 1 - kS`
- Sphere env mapping (no pole pinching) via `SphereEnvMapUV()`
- Multi-light support (sun + 6 point lights, plus up to 32 Forward+ cluster lights via c48-c111)
- IBL ambient fill from IBL buffer
- ~~Cloud shadow FBM noise~~ *(retired — c4 deleted, `:104-107`)*
- Surface noise for reflection breakup
- Wheel metallic white noise
- ~~Normal buffer blending (stereo disparity)~~ *(retired — s4 unread by every entry, `:44-46`)*
- Paint tint from carcols
- Direct light: raw timecycle directCol.rgb, NO floor clamp
- Ambient: ambientObj from timecycle via PS c24, full strength
- Output: linear HDR → PostFX TonemapPass handles tonemapping

**Constants**:
| Register | Content |
|----------|---------|
| ~~c0~~ | ~~surfProps~~ **deleted** (no reader — `VehiclePBR_Modern.hlsl:104-107`) |
| c1 | fxParams (.z = envIntensity) |
| ~~c2~~ | ~~eyePos~~ **deleted** (no reader — `:104-107`; view basis now c25-c27) |
| c3 | iblParams |
| ~~c4~~ | ~~cloudShadow~~ **deleted** (no reader — `:104-107`) |
| c5 | directCol (raw timecycle, no floor clamp) |
| c6-c11 | lightCol[6] |
| c12 | directDir |
| c13-c18 | lightDir[6] |
| c19 | matCol |
| c22 | pbrParams = {glossiness, specularF0, specTint, envFresnel} |
| c23 | paintNoise = {wheel, noiseScale, edgeBlend, 0} |
| c24 | ambientColor = {ambientR, ambientG, ambientB, normalBufEnable} |

**Textures**: s0=diffuse, s1=envMap, s2=mask, s3=IBL, s4=normalBuffer

### `main_rubber` — PBR Rubber/Tire
Simplified pure diffuse wrap lighting. No specular or Fresnel — rubber is fully rough.

**Constants**: c22 = {roughness, rubberF0, tintR, tintG}, c23 = {tintB, dirtLevel, wearFactor, 0}

### `main_ps2EnvSpecFx` — PS2 Env+Spec Dual-Layer
Two-layer env map + specular texture blend. Compiled as ps_2_0.

### `main_specCarFx` — Specular Car FX
Env map * envcolor + speccolor. Compiled as ps_2_0.

### `main_mobileVehicle` — Mobile Vehicle
Env lerp with shininess control + specular add. Compiled as ps_2_0.

### `main_normMapVehicle` — Normal-Mapped Vehicle
Env blend with normal map detail.

### `main_building` — PBR Building
Material-driven PBR building shader. Uses BRDF material properties from the material library. Supports day/night blending via vertex alpha.

**Constants**: c22 = {glossiness, reflectance, clearcoat, subsurface}, c23 = {specularInt, metalness, 0, 0}

## Glossiness Workflow
The main PBR entry point uses **glossiness** (not roughness):
```hlsl
float roughness = 1.0 - glossiness;
```
- glossiness = 1.0 → smooth/shiny surface
- glossiness = 0.0 → rough/matte surface

## F0 Calculation
```hlsl
float3 F0 = lerp(float3(specularF0), paintTint * specularF0, specTint);
```
- `specTint = 0`: F0 = specular reflectance scalar (default ~0.04 for dielectrics)
- `specTint = 1`: F0 = paint color * specularF0 (tinted by car color)

## See Also
- [[PBR Common]] — Shared GGX/Smith/Schlick functions
- [[Vehicle Pipeline]] — How each entry point is selected
- [[Glass Shader]] — Separate glass rendering
- [[Shader Architecture]] — Compilation and loading
