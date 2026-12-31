---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# Crysis 1 Feature Parity Roadmap

## Goal
Bring the GTA:SA engine mod codebase to feature parity with Crysis 1 (2007, CryEngine 2).
This serves as the long-term development roadmap for OpenSA.

## Crysis 1 Feature Matrix vs GTA:SA Current State

### Phase 1: Foundational Rendering (Months 1-3)

| Feature | Crysis 1 | GTA:SA Current | Priority | Notes |
|---------|----------|----------------|----------|-------|
| HDR Rendering | 64-bit FP16 throughout | None | **CRITICAL** | Foundational for all post-FX |
| Tone Mapping | Eye adaptation (auto-exposure) | None | **CRITICAL** | Required for HDR |
| Deferred Shadows | CSM + VSM + per-object | Simple projected | **CRITICAL** | Highest visual impact |
| Dynamic Lighting | 4 lights/pass, fully dynamic | Vertex lighting, mostly static | **CRITICAL** | Core rendering upgrade |

**Implementation Order:**
1. FP16 render targets (D3D9 FLOAT16 textures)
2. Luminance computation + eye adaptation
3. Reinhard/ACES tone mapping shader
4. Cascaded shadow map generation
5. Per-pixel lighting framework

### Phase 2: Water and Vegetation (Months 3-6)

| Feature | Crysis 1 | GTA:SA Current | Priority | Notes |
|---------|----------|----------------|----------|-------|
| Water Rendering | FFT ocean, caustics, refraction | Flat textured plane | **CRITICAL** | Signature visual feature |
| Vegetation | Procedural bending, per-pixel | Static billboards | **CRITICAL** | Wind interaction |
| Terrain | 16km heightmap + voxel caves | 2D heightmap | LARGE | LOD system |
| Clouds | 3D volumetric, time-of-day | Sky dome textures | MEDIUM | Weather integration |

**Implementation Order:**
1. Gerstner wave water shader (simpler than FFT)
2. Screen-space refraction + foam
3. Underwater caustics
4. Vegetation vertex bending (wind)
5. Per-pixel vegetation shading
6. Height-blended terrain textures

### Phase 3: Post-Processing Pipeline (Months 6-9)

| Feature | Crysis 1 | GTA:SA Current | Priority | Notes |
|---------|----------|----------------|----------|-------|
| Motion Blur | Per-object velocity + camera | None | **HIGH** | DX9 velocity mask |
| Depth of Field | Camera DOF + bokeh | None | **HIGH** | DX9 variable blur |
| Bloom | Screen-space glow | None | **HIGH** | HDR-dependent |
| God Rays | Volumetric light shafts | None | **HIGH** | Noise projection |
| Color Grading | 3D LUT | None | MEDIUM | Film look |
| Film Grain | Adjustable overlay | None | LOW | Polish |

**Implementation Order:**
1. Velocity buffer generation
2. Camera motion blur shader
3. Gaussian DOF shader
4. Dual-filter bloom
5. Radial god rays
6. 3D LUT color grading

### Phase 4: Material System (Months 9-12)

| Feature | Crysis 1 | GTA:SA Current | Priority | Notes |
|---------|----------|----------------|----------|-------|
| Parallax Mapping | Full POM + self-shadowing | None | **HIGH** | Depth illusion |
| Subsurface Scattering | Skin, vegetation, cloth | None | **HIGH** | Organic materials |
| Normal Mapping | Per-pixel normals | None (in progress) | **HIGH** | Already researching |
| Detail Maps | Secondary normal layer | None | MEDIUM | Surface detail |
| Anisotropic | Ward, Kajiya-Kay | None | LOW | Hair/cloth |

**Implementation Order:**
1. Normal map pipeline (in progress via DK22Pac plugin)
2. Parallax occlusion mapping shader
3. SSS approximation (screen-space)
4. Detail normal map blending
5. Anisotropic highlight model

### Phase 5: Physics and Destruction (Months 12-18)

| Feature | Crysis 1 | GTA:SA Current | Priority | Notes |
|---------|----------|----------------|----------|-------|
| Rigid Body | Full dynamics | Basic collision | LARGE | Integration with existing |
| Destructible Env | Procedural fracture | None | LARGE | Buildings, fences |
| Cloth Simulation | Vertex-driven | None | MEDIUM | Flags, capes |
| Vehicle Damage | Component-based | Basic damage | MEDIUM | Tires, doors |
| Ragdoll | Full impulse response | Basic | LOW | Already partially in SA |

### Phase 6: Animation and AI (Months 18-24)

| Feature | Crysis 1 | GTA:SA Current | Priority | Notes |
|---------|----------|----------------|----------|-------|
| Facial Animation | 98 blendshapes | 0 | MEDIUM | Lip-sync + expressions |
| Procedural Motion | IK terrain alignment | None | MEDIUM | Foot IK |
| Eye Tracking | Procedural look-at | None | LOW | Polish |
| AI Behaviors | Team-based, emergent | Scripted | LOW | GTA-style missions |

## Technical Architecture for Parity

### Shader Pipeline Target
```
Game Geometry
    ↓
Z-PrePass (early depth)
    ↓
G-Buffer Generation (normal, albedo, depth)
    ↓
Lighting Pass (dynamic lights, shadows)
    ↓
Material Pass (SSS, parallax, detail)
    ↓
Transparency Pass
    ↓
Post-FX Chain (HDR → Bloom → DOF → MB → Grading → Tone Map)
    ↓
Final Output
```

### Required New Shaders
| Shader | SM Target | Purpose |
|--------|-----------|---------|
| HDR_Tonemap | ps_3_0 | Eye adaptation + tone mapping |
| CascadedShadow | vs_3_0/ps_3_0 | Shadow map generation |
| ShadowFilter | ps_3_0 | PCF shadow sampling |
| WaterSurface | vs_3_0/ps_3_0 | Gerstner waves + refraction |
| VegetationBend | vs_3_0 | Wind-driven vertex animation |
| ParallaxOcclusion | ps_3_0 | POM with self-shadowing |
| SSS_Approx | ps_3_0 | Screen-space subsurface |
| MotionBlur | ps_3_0 | Velocity-based blur |
| DepthOfField | ps_3_0 | Variable Gaussian blur |
| GodRays | ps_3_0 | Radial light shafts |
| ColorGrade | ps_3_0 | 3D LUT lookup |
| NormalMap_Building | ps_3_0 | Building normal mapping |
| NormalMap_Vehicle | ps_3_0 | Vehicle normal mapping |

### Memory Architecture
```
┌─────────────────────────────────────┐
│  Game Memory (32-bit, 0x00400000+)  │
│  - RenderWare 3.6                   │
│  - D3D9 Device                      │
│  - Game state (peds, vehicles, etc) │
└──────────────┬──────────────────────┘
               │ Hook injection
┌──────────────▼──────────────────────┐
│  skygfx.asi (DLL)                   │
│  - Hooks render pipeline            │
│  - Manages shader state             │
│  - Post-FX chain                    │
└──────────────┬──────────────────────┘
               │ Shared memory
┌──────────────▼──────────────────────┐
│  mta_bridge_native.dll              │
│  - Multiplayer sync                 │
│  - Mod script execution             │
│  - VFS file interception            │
└─────────────────────────────────────┘
```

## Success Metrics

### Phase 1 Complete When:
- [ ] HDR rendering works (bright areas bloom, dark areas adapt)
- [ ] Shadows cascade across terrain
- [ ] 4+ dynamic lights per object

### Phase 2 Complete When:
- [ ] Water has waves, refraction, foam
- [ ] Trees bend in wind
- [ ] Terrain has multiple blended textures

### Phase 3 Complete When:
- [ ] Moving objects have motion blur
- [ ] Camera DOF blurs background
- [ ] Bright scenes bloom
- [ ] Sun has visible rays

### Full Parity When:
- [ ] All Crysis 1 features functional at Medium settings
- [ ] 30+ FPS on mid-range hardware
- [ ] No visual artifacts
- [ ] All features toggleable via INI
