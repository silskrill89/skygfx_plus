---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# GTASource Rendering Code Analysis

Source: `E:\dev(dave)\Sa_dev\GTASource\gtasa_src-main\`
This is Rockstar's actual GTA SA source code (partial — rendering, PS2 platform, model info, pipelines).

---

## Pipes Folder Structure

| Folder | Platform | API | Purpose |
|--------|----------|-----|---------|
| `pipes/` (root) | Shared | N/A | CarFXRenderer, CustomBuildingRenderer, Plants/Grass |
| `pipes/PC/` | PC | D3D9 | CustomPipelinesCommon, CarEnvMap, BuildingDN, Building |
| `pipes/Xbox/` | Xbox | D3D8 | Same pipelines but Xbox NV2A path |
| `pipes/MBR/` | PC | D3D9 | Multi-Building Renderer variant (separate pipeline IDs) |

---

## Pipeline Type System

Three custom RW pipelines with vendor IDs:

```cpp
#define PDSPC_CBuildingDNEnvMap_AtmID   (rpPDSPC_MAKEPIPEID(rwVENDORID_ROCKSTAR, rwCUSTPDSPC_CBDNENVMAP_ATM_PIPE_ID))
#define PDSPC_CBuildingEnvMap_AtmID     (rpPDSPC_MAKEPIPEID(rwVENDORID_ROCKSTAR, rwCUSTPDSPC_CBENVMAP_ATM_PIPE_ID))
#define PDSPC_CCarEnvMap_AtmID          (rpPDSPC_MAKEPIPEID(rwVENDORID_ROCKSTAR, rwCUSTPDSPC_CCENVMAP_ATM_PIPE_ID))
```

1. **CCustomBuildingDNPipeline** — Buildings with day/night interpolation (vertex shader)
2. **CCustomBuildingPipeline** — Buildings with envmap only (no DN)
3. **CCustomCarEnvMapPipeline** — Vehicles with environment/specular maps

---

## Day/Night Interpolation Architecture

### PC Approach (CPU-side)
- `CDNGeomExtension` attached to `RpGeometry` via plugin
- Stores `m_pNightColTable` and `m_pDayColTable` (RwRGBA per vertex)
- `m_fCurrentDNValue` interpolation factor (0=day, 1=night)
- CPU lerps between day/night color tables → writes to vertex colors
- **VS 1.1 was attempted but DISABLED** due to ATI driver issues (`#define GTA_PC_USE_DN_VS` commented out)

### Xbox Approach (GPU-side)
- Day color stored in **vertex color** channel
- Night color stored in **normal** channel
- Vertex shader interpolates: `lerp(dayColor, nightColor, dnBalance)`
- Much faster — no CPU vertex color update needed
- This is what skygfx should emulate for PS2-like behavior

### PS2 Approach (VU1)
- Similar to Xbox — colors packed into vertex streams
- VU1 microprogram handles interpolation
- Additional precision from 16-bit fixed-point

---

## Key Data Structures

### CDNGeomExtension
```cpp
struct CDNGeomExtension {
    RwRGBA*  m_pNightColTable;    // Night color lookup per vertex
    RwRGBA*  m_pDayColTable;      // Day color lookup per vertex
    float    m_fCurrentDNValue;   // 0.0 = day, 1.0 = night
};
```

### Car FX Material Data
- Stored in `CustomEnvMapPipeMaterialDataPool` / `CustomEnvMapPipeAtomicDataPool` / `CustomSpecMapPipeMaterialDataPool`
- **Pass bits** stored in `RpMaterial->surfaceProps.specular` (cast to uint32):
  - **bit0**: envmap1 (base environment map)
  - **bit1**: envmap2 (secondary environment map)
  - **bit2**: specular map
  - Values 0-7 for each

### Building FX Material Data
- Same approach via `CBMATFX_GET_PASS_CFG`/`SET_PASS_CFG` macros in `surfaceProps.specular`

---

## Vertex Shader Register Layout (PC)

From `pipes/PC/skindefs.h`:

### Vertex Inputs
| Register | Content |
|----------|---------|
| v0 | Position |
| v1 | Weights (skinning) |
| v2 | Indices (skinning) |
| v3 | Normal |
| v4 | Color (vertex color) |
| v5 | Texcoord0 |
| v6 | Texcoord1 |
| v7 | Texcoord2 |
| v8 | Texcoord3 |
| v9 | Tangent |
| v10 | Binormal |

### Constant Registers
| Register | Content |
|----------|---------|
| c0-c3 | World-View-Projection matrix |
| c4-c7 | World matrix (rows) |
| c80-c83 | World matrix transpose |
| c84 | Day/night interpolation weight |

### Temp Registers
| Register | Purpose |
|----------|---------|
| VS_TEMPREG_POSNORMAL | Position/normal transform |
| VS_TEMPREG_LIGHTDIR | Light direction |
| VS_TEMPREG_LIGHTDIFFUSE | Light diffuse color |
| VS_TEMPREG_MATCOLOR | Material color |

---

## Environment Mapping

### Sphere Map UVs
- Calculated from `normal × view` vector
- Scale factors stored as compressed floats in material plugin data
- PS2 used sphere mapping; PC used slightly different approach

### 3-Pass Vehicle Rendering
1. **Pass 0**: Base texture with lighting (diffuse + ambient)
2. **Pass 1**: Environment map (sphere map UVs)
3. **Pass 2**: Specular map (fShininess-driven specular highlight)

---

## Light System

From `lights.c`:

### Global Lights
- `pAmbient` — Ambient light (RpLight*)
- `pDirect` — Main directional/sun light (RpLight*)
- `pExtraDirectionals[6]` — Extra directional lights (point light approximation)

### Light Color Variables
- `AmbientLightColourForFrame` — Scene ambient (roads, buildings)
- `AmbientLightColourForFrame_PedsCarsAndObjects` — Separate ambient for entities
- `DirectionalLightColourForFrame` — Sun directional colour

### Key Constants
- `OBJECTCARANDPEDLIGHTMULTIPLIER = 1.3f` — Objects/cars/peds rendered 30% brighter
- Separate ambient colours for scene vs. objects/peds/cars

### Extra Directional Light System
- `AddAnExtraDirectionalLight()` — Adds point light as directional (strength-based slot replacement)
- Fewer allowed in interior areas
- Weakest light gets evicted when slots full

---

## Lighting DMA Upload (PS2)

From `ps2all.cpp` — per-atomic lighting data uploaded via DMA to VU1:

```
[16 floats] Inverse world matrix (4x4, transposed right/up/at/pos with w=1.0)
[4 floats]  Ambient light: {R, G, B, type=rpLIGHTAMBIENT}
[8 floats]  Directional light: {R, G, B, type=rpLIGHTDIRECTIONAL, at.x, at.y, at.z, 0.0}
[8 floats]  Extra directional 1: same format as directional
... up to 6 extra directionals
```

This maps directly to skygfx's register layout:
- c4 = ambient (4 floats)
- c5-c7 = directCol[0] (3 directionals × 4 floats each = 12)
- c8-c10 = directCol[1]
- c11-c13 = directCol[2]
- c14-c18 = directDir[0-2] (direction vectors)

---

## Pipeline Selection

From `GtaPlugins.cpp`:

### LOD Distances (Vehicles)
- `HIER_LOD_DIST0 = 70.0f * GenerationDistMultiplier` — Full detail
- `HIER_LOD_DIST1 = 150.0f * GenerationDistMultiplier` — LOD
- `HIER_LOD_DIST0_RMP = 45.0f` — Render multi-pass LOD
- `HIER_DIST_CULL_COMPS = 20.0f * LODDistMultiplier` — Component cull

### Pipeline Plugin
- 4-byte plugin stored per-atomic in DFF files
- Chunk ID: `MAKECHUNKID(rwVENDORID_ROCKSTAR, rwPIPELINE_ID)`
- DFF exporter tags which pipeline each atomic should use

---

## PS2 Rendering Order (VIF Marks)

From `CPS2Peek.h` — complete PS2 rendering pass order:

1. STARTOFFRAME
2. RENDERCLOUDS
3. RENDERROADS
4. REFLECTIONS
5. EVERYTHINGBUTROADS
6. HELISEARCHLIGHTS
7. RENDERTWISTER
8. RENDERFADING
9. RENDERRAINANDSUN
10. RENDERBTMFRHEIGHT
11. GRASS
12. WATER
13. SPRITE_2D3D
14. SPRITE_PRTCLE
15. SPRITE_PRTCLEUV
16. SPRITE_TRI3D
17. CARENVMAP
18. MBLUR
19. RENDER2DSTUFF
20. BREAKMGR
21. INTERIORS
22. GLASS
23. WATERCANNONS
24. SPECIALFX
25. STATICSHADOWS
26. STOREDSHADOWS
27. SKIDMARKSSTUNTS
28. ANTENNAS
29. RUBBISH
30. CCORONAS
31. PACMANPICKUPS
32. WEAPONEFFECTS
33. RENDERFOGEFFECT
34. MOVINGTHINGS
35. CLIGHTING
36. FXSYSTEM
37. SMOGEFFECT
38. RENDERMENUS
39. DOFADE
40. 2DSTUFFAFTERFADE

---

## Grass/Plants System

### PC_PlantsMgr
- Plant management around camera
- Surface property lookup tables
- Entity caching system
- Collision-based seeding

### PC_GrassRenderer
- Wind bending animation
- Alpha fading by distance
- `DrawTriPlants()` — triangle-based plants
- Compressed vertex format for performance
- Atlas textures (4×64×64 in one 64×256)

---

## MBR (Multi-Building Renderer)

- Near-identical copies of PC building/car pipelines
- Different pipeline ID constants
- Allows separate pipeline configurations for same geometry types
- Useful for skygfx to swap rendering without affecting other systems

---

## Skin Pipeline Interaction

- Xbox had critical bug: skin pipeline corrupted shader constants
- `xboxallinone.c` fixes by restoring constants after skin rendering
- skygfx may need similar constant restoration when mixing custom pipelines with skinned geometry
