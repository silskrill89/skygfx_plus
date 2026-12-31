---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# Source Code Reference

## Architecture Overview

SkyGFX Plus is a DLL plugin (`skygfx.dll` → `skygfx.asi`) that hooks into GTA SA's RenderWare-based rendering pipeline. It replaces rendering callbacks, shader programs, and post-processing effects.

```
DllMain (main.cpp)
  ├─ Crash handler installation
  ├─ Version check (0x94BF at 0x82457C)
  ├─ Hook installation
  │   ├─ Building pipeline hooks
  │   ├─ Vehicle pipeline hooks
  │   ├─ PostFX hooks
  │   ├─ Grass hooks
  │   └─ Normal map plugin
  ├─ Shader compilation (pipelinecommon.cpp)
  ├─ Config loading (config.cpp)
  └─ Debug menu installation (debugmenu_ui.cpp)
```

## File Map

### Core Files

| File | Lines | Purpose |
|------|-------|---------|
| `main.cpp` | 2280 | DllMain, hooks, crash handler, game init |
| `config.cpp` | 390 | INI reading, config management |
| `skygfx.h` | 510 | Config struct, CPostEffects, enums |
| `pipelinecommon.cpp` | 434 | Shader loading, matrix math, light upload |
| `debugmenu_ui.cpp` | 563 | Debug menu (F4), unified pipeline ImGui |

### Rendering Pipelines

| File | Lines | Purpose |
|------|-------|---------|
| `buildingPipe.cpp` | 940 | PS2/Xbox building rendering |
| `vehiclePipe.cpp` | 1500 | PS2/PC/Xbox/Spec/Env vehicle rendering |
| `neoCarpipe.cpp` | 300 | Neo (Xbox III/VC) vehicle reflections |
| `envmap.cpp` | 483 | Environment map rendering (all pipelines) |

### Post Effects

| File | Lines | Purpose |
|------|-------|---------|
| `postfx.cpp` | 1900 | Colour filter, radiosity, SSAO, SMAA, GTA IV |

### Grass

| File | Lines | Purpose |
|------|-------|---------|
| `PC_GrassRenderer.cpp` | 550 | PS2-style grass rendering |

### Utilities

| File | Lines | Purpose |
|------|-------|---------|
| `gta.cpp` | 150 | GTA SA function wrappers |
| `gta.h` | 356 | GTA SA class definitions |
| `texdb.cpp` | 200 | Texture database for TXD lookup |
| `neo.cpp` | 200 | Neo pipeline utilities |

### Normal Mapping

| File | Lines | Purpose |
|------|-------|---------|
| `normalmap_plugin.cpp` | 1327 | DK22Pac's standalone NM plugin (reference) |

## Key Hook Points

### Building Pipeline

| Address | Hook | Purpose |
|---------|------|---------|
| `0x53C15E` | `InterceptCall` | CustomBuildingPipeline__Update |
| `0x5D7100` | `InjectHook` | DN pipeline creation |
| `0x5D7D90` | `InjectHook` | Obj pipeline creation |
| `0x5D7F40` | `InjectHook` | IsCBPCPipelineAttached |
| `0x5D7200` | `Patch` | Disable interpolation |

### Vehicle Pipeline

| Address | Hook | Purpose |
|---------|------|---------|
| `0x5DA610` | `InjectHook` | CustomPipeAtomicSetup |
| `0x5DAE61` | `InjectHook` | saveIntensity |
| `0x5DAEC8` | `Patch` | setTextureAndColor |
| `0x5D9EEB` | `InjectHook` | D3D9RenderDefault_DUAL |
| `0x5D9EFB` | `InjectHook` | D3D9RenderBlack_DUAL |
| `0x4C88F0` | `InjectHook` | Give vehicle pipe to upgrades |

### Post Effects

| Address | Hook | Purpose |
|---------|------|---------|
| `0x704D1E` | `InjectHook` | ColourFilter_switch |
| `0x704D5D` | `InjectHook` | Radiosity |
| `0x704FB3` | `InjectHook` | Radiosity (second call) |
| `0x704D48` | `InjectHook` | DarknessFilter_fix |
| `0x704F4B` | `InjectHook` | InfraredVision_PS2 |
| `0x704F59` | `InjectHook` | Grain_PS2 |

### Scene

| Address | Hook | Purpose |
|---------|------|---------|
| `0x5BCF14` | `InjectHook` | afterStreamIni |
| `0x7491C0` | `InjectHook` | myDefaultCallback |
| `0x5BF8EA` | `InjectHook` | CPlantMgr_Initialise |
| `0x756DFE` | `InjectHook` | rxD3D9DefaultRenderCallback_Hook |
| `0x5DADB7` | `InjectHook` | fixSeed |

### Normal Mapping

| Address | Hook | Purpose |
|---------|------|---------|
| `0x5DA610` | `InjectHook` | CustomPipeAtomicSetup_Hook |
| `0x5A6B24` | `RedirectCall` | BuildPlayerTextures |
| `0x5A6B77` | `RedirectCall` | SetupMaterial |
| `0x5A6B30` | `RedirectJump` | StoreMaterialId |
| `0x5A6D30` | `RedirectCall` | SetupAtomic |

## Shader Resource IDs

### Core (101-131)
| ID | Name | File |
|----|------|------|
| 101 | IDR_GRASSPS | grassPS.cso |
| 102 | IDR_PS2BUILDINGVS | ps2BuildingVS.cso |
| 103 | IDR_VEHICLEVS | vehicleVS.cso |
| 104 | IDR_MOBILEVEHICLEVS | mobileVehicleVS.cso |
| 105 | IDR_MOBILEVEHICLEPS | mobileVehiclePS.cso |
| 111 | IDR_SIMPLEPS | simplePS.cso |
| 112 | IDR_XBOXCARVS | xboxCarVS.cso |
| 113 | IDR_GRADINGPS | gradingPS.cso |
| 114 | IDR_PS2CARFXVS | ps2CarFxVS.cso |
| 115 | IDR_PS2ENVSPECFXPS | ps2EnvSpecFxPS.cso |
| 116 | IDR_SPECCARFXVS | specCarFxVS.cso |
| 117 | IDR_SPECCARFXPS | specCarFxPS.cso |
| 118 | IDR_PS2BUILDINGFXVS | ps2BuildingFxVS.cso |
| 119 | IDR_IIITRAILSPS | iiiTrailsPS.cso |
| 120 | IDR_VCTRAILSPS | vcTrailsPS.cso |
| 121-122 | Neo vehicle | neoVehiclePass1/2VS.cso |
| 123-124 | Xbox building | xboxBuildingVS/PS.cso |
| 125 | Leeds car | leedsCarFxVS.cso |
| 126 | Simple detail | simpleDetailPS.cso |
| 127 | Simple fog | simpleFogPS.cso |
| 128 | Contrast | contrastPS.cso |
| 129 | Sphere building | sphereBuildingVS.cso |
| 130 | Blur | blurPS.cso |
| 131 | Radiosity | radiosityPS.cso |
| 132-133 | Env car | envCarVS/PS.cso |

### Extended (201-214)
| ID | Name | File |
|----|------|------|
| 201 | Stochastic | simpleStochasticPS.cso |
| 202 | Detail stochastic | simpleDetailStochasticPS.cso |
| 203 | Xbox building stochastic | xboxBuildingStochasticPS.cso |
| 204 | Xbox building wind | xboxBuildingWindVS.cso |
| 205 | PS2 building wind | ps2BuildingWindVS.cso |
| 206 | SSAO | SSAO.cso |
| 207 | SMAA | SMAA.cso |
| 208 | GTAIV postfx | GTAIV.cso |
| 209-210 | GTAIV vehicle | GTAIVVehicleVS/PS.cso |
| 211-212 | GTAIV building | GTAIVBuildingVS/PS.cso |
| 213-214 | GTAIV forward+ | GTAIVForwardPlusVS/PS.cso |

## Config Struct Layout

The `Config` struct in `skygfx.h` maps directly to INI fields. Key fields:

### Fixed Offsets (DO NOT MOVE)
```c
int version;           // 0x00 - for other modules
RwBool fixGrassPlacement; // 0x04 - used by fixSeed in main.cpp
RwBool doglare;        // 0x08 - used by doglare in main.cpp
```

### Pipeline Settings
```c
int buildingPipe;      // BUILDING_PS2, BUILDING_XBOX
int tagsBuildingPipe;
RwBool ps2ModulateBuilding;
RwBool dualPassBuilding;
int vehiclePipe;       // CAR_PS2, CAR_PC, CAR_XBOX, etc.
```

### Post FX
```c
int colorFilter;       // COLORFILTER_NONE, _PS2, _PC, etc.
int infraredVision;
int nightVision;
int grainFilter;
RwBool doRadiosity;
int radiosityFilterPasses, radiosityRenderPasses;
int radiosityIntensity;
```

## Adding New Features

### 1. Add Config Field
```c
// In skygfx.h, add to Config struct:
float newFeatureIntensity;
RwBool newFeatureEnable;
```

### 2. Add INI Reading
```c
// In config.cpp, readIni():
c->newFeatureIntensity = readfloat(cfg.get("SkyGfx", "newFeatureIntensity", ""), 1.0f);
c->newFeatureEnable = readint(cfg.get("SkyGfx", "newFeatureEnable", ""), 0) == 1;
```

### 3. Add Debug Menu
```c
// In debugmenu_ui.cpp, installMenu():
menu.newFeatureEnable = DebugMenuAddVarBool32("SkyGFX|New", "Enable", &config->newFeatureEnable, nil);
menu.newFeatureIntensity = DebugMenuAddVar("SkyGFX|New", "Intensity", &config->newFeatureIntensity, nil, 0.1f, 0.0f, 2.0f);
```

### 4. Add Hook
```c
// In main.cpp, DllMain():
InjectHook(0xADDRESS, myNewFunction, PATCH_JUMP);
```

## See Also

- [[Debug Tools]]
- [[INI Configuration]]
- [[Shader Architecture]]
