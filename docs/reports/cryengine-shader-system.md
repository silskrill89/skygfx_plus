# CryEngine shader system → SkyGFX+ mapping

Read-only survey of the CryEngine shader stack: source model, parser/compiler,
permutations, techniques, material system and parameter delivery, followed by a
mapping to our FXC + CSO + INI approach and a ranked adoption list for the
SM3.0 / D3D9 constraint.

## 0. Trees inspected (version caveat)

- `E:/SDKs/CRYENGINE-1` — CRYENGINE source checkout (2016 fork). Contains
  `Code/CryEngine/RenderDll` but **no `Engine/Shaders` directory**, so it has the
  renderer/material code but not the shader sources.
- `E:/dev(dave)/releases/GTASource/CRYENGINE-release` — the tree used for this
  report. `README.md:1-3` says: *"THIS IS AN OLD FORK OF CRYENGINE … a fork
  from 2016"*. It carries both `Engine/Shaders` and `Code/CryEngine/RenderDll`.

Caveat: this is a 2016 CE 5-lineage fork (it has DX12/DXGL directories,
`D3DCompile`, constant buffers), **not literally CE 3.8**. The shader authoring
model, however, is the CryFX lineage inherited from CE 3.x and is unchanged in
the places that matter here: `.ext` / `.cfx` / `.cfi` sources, `%FLAG`
generation masks, `SShaderItem` + `CShaderResources`, technique/pass trees and
the material XML. All page references below are to that tree unless prefixed
with `skygfx_plus:`.

## 1. Architecture in one paragraph

A material (`.mtl` XML) names a **shader template** (`Shader="Glass"`), a
**generation mask** (`GenMask` / `StringGenMask`) and a set of **public
parameters** + textures. The template (`.cfx`) is preprocessed together with its
includes (`.cfi`); `%FLAG` tokens are preprocessor symbols whose numeric value is
the flag's bit **Mask**, declared in `.ext` property schemas. The unique
combination `(shader name, global mask, runtime mask, light mask, MD/MDV mask,
pipeline state)` is the permutation key. Each permutation is compiled once,
cached (memory + `lookupdata.bin` on disk) and shared by every material that
resolves to the same key. Inside a compiled shader, techniques (Z-pass, shadow,
water reflection, …) and passes (VS/PS plus render state) are selected by index,
not by string. Parameters reach the shader three ways: compile-time macros
(permutation), per-material constants (public params + fixed `PM` register
block), and texture/sampler slots.

## 2. Shader source model

| File type | Role | Examples |
|---|---|---|
| `.cfx` | Shader **template**: includes, parameter declarations, functions, `technique`/`pass` blocks | `Glass.cfx`, `Water.cfx` |
| `.cfi` | Shared **include**: defines, register layout, helper functions | `Common.cfi`, `FXConstantDefs.cfi`, `ShadeLib.cfi` |
| `.ext` | **Property schema** for the editor / generation flags (Name, Mask, DependencySet/Reset, Precache) | `Water.ext`, `Eye.ext`, `DistanceClouds.ext` |

- `Common.cfi` is the root include for every shader:
  `Engine/Shaders/HWScripts/CryFX/Common.cfi:43-47` pulls in
  `FXStreamDefs.cfi`, `FXConstantDefs.cfi`, `FXSamplerDefs.cfi`.
- `Water.ext:11-13` describes itself as *"Water extension used by the editor for
  automatic shader generation (based on 'Water' shader template)"*.
- Shader metadata is a pseudo-variable annotated `STANDARDSGLOBAL`:
  `Glass.cfx:8-23` declares `SupportsAttrInstancing`, `ShaderDrawType = Light`,
  `VertexColors`, `AlphaBlendShadows`, `Refractive`, and `ShaderType = Glass`;
  `Water.cfx:13-20` declares `ShaderDrawType = General`, `ShaderType = Water`,
  `PreprType = ScanWater`.
- The parser turns those strings into render types: `EShaderDrawType`
  (`Code/CryEngine/RenderDll/Common/Shaders/Shader.h:1158-1170`) and
  `EShaderType` (`ShaderFXParseBin.cpp:1520-1590`, e.g. `eST_Water` at 1573,
  `eST_Glass` at 1585).

## 3. Parser and compiler pipeline

1. **Preprocess** (`Parser.cpp`): directives containing `%_` are treated as
   "second pass" (runtime) flags, everything else as first pass
   (`Parser.cpp:71-78`, `fxIsFirstPass`). `fxAddMacro` stores a `%FLAG` macro
   with its numeric mask parsed as hex (`Parser.cpp:82-100`).
2. **Gen-flag declaration parsing** (`ShaderParse.cpp:30-200`): each
   `Property { Name = %X; Mask = 0x…; DependencySet = …; }` block becomes an
   `SShaderGenBit`. `Name` becomes a CRC32 token (`ShaderParse.cpp:69`), `Mask`
   is a 64-bit bit value, `DependencySet/Reset` map texture slots and `$HW_*` /
   `$UserEnabled` names to `SHGD_*` bits (`ShaderParse.cpp:118-177`), and
   `Precache` names are collected for precompilation.
3. **Compile**: the preprocessed HLSL is compiled with `D3DCompile`
   (`Code/CryEngine/RenderDll/XRenderD3D9/D3DHWShaderCompiling.cpp:3531`),
   asynchronously (`:4267`), or through a **remote compiler server**
   (`:3471`, `ShaderResources`/`RemoteCompiler.cpp`). The result is cached in a
   binary shader cache; `lookupdata.bin` maps names to entries
   (`ShaderCore.cpp:900-910`).
4. **Quality profiles**: `Shaders/ShaderProfiles.txt:1-11` defines `Low` /
   `High`; `CShaderMan::ParseShaderProfiles` (`ShaderCore.cpp:1269-1369`) loads
   them into `SShaderProfile`, driven by `EShaderQuality`
   (`IShader.h:1883-1890`, `eSQ_Low … eSQ_VeryHigh`).

## 4. Permutations: the core idea

### 4.1 Mask model

- `SShaderGenBit` (`IShader.h:1793-1827`): `m_ParamName`, `m_Mask` (uint64),
  `m_dwToken` (CRC32), `m_nDependencySet/Reset`, `m_PrecacheNames`.
- `SShaderGen` (`IShader.h:1828-1855`): an array of bits per shader/template.
- Global runtime flags `%_RT_*` are bound to `g_HWSR_MaskBit[HWSR_*]` once at
  init (`ShaderCore.cpp:940-1010`), e.g. `%_RT_FOG → HWSR_FOG`,
  `%_RT_ALPHATEST → HWSR_ALPHATEST`, `%_RT_DISSOLVE → HWSR_DISSOLVE`.

### 4.2 Permutation key and cache

- `SShaderCombIdent` (`ShaderCache.h:143-191`) is the key:
  `m_RTMask` (runtime), `m_GLMask` (global/static), `m_LightMask`,
  `m_MDMask` (texture-coordinate modifiers), `m_MDVMask` (vertex modifiers |
  platform), plus `UPipelineState`.
- Equality and hashing are cheap: field compares (`ShaderCache.cpp:15-23`) and
  a djb2-style hash over the mask words (`ShaderCache.cpp:24-40`).
- Combinations live in `FXShaderCacheCombinations` maps keyed by shader name
  (`ShaderCache.h:375-450`), serialized as `<ver>name(GLMask)(RTMask)(LT)(MD)(MDV)(PS)` strings
  (`ShaderCache.cpp:1010-1080`).

### 4.3 Where masks come from

- **Material**: `GenMask` / `StringGenMask` in the `.mtl` XML
  (`MatMan.cpp:456-483`).
- **Textures / engine state**: `mfModifyGenFlags` (`ShaderScript.cpp:341-460`)
  first strips bits the shader does not use, then applies DependencySet/Reset
  (normal map present → `%NORMAL_MAP`, env map → `%ENVIRONMENT_MAP`, …) and
  hardware/quality bits (`ShaderScript.cpp:497-520` for water tessellation and
  silhouette POM).
- **Per draw**: `m_RP.m_FlagsShader_RT` is set/cleared around passes
  (e.g. `D3DDeferredPasses.cpp:25-160`, `Renderer.cpp:2031-2051`).

### 4.4 Why it is cheap at runtime

- The shader source is preprocessed per permutation and the dead `#if` branches
  disappear entirely: `Common.cfi:49` (`#if %_RT_FOG`),
  `CommonTessellation.cfi:187` (composite of many flags).
- Only set bits are defined as macros when compiling:
  `CShaderManBin::AddGenMacroses` (`ShaderFXParseBin.cpp:1245-1258`), plus
  `mfFillGenMacroses` (`ShaderScript.cpp:296-320`) which emits
  `#define %FLAG 0xMASK`. Unset flags evaluate to 0 in `#if`.
- A compiled permutation is shared by all materials with the same key:
  resource lookup is by `name(mask)` (`ShaderScript.cpp:645-668`).
- Unused bits are pruned before the key is formed (`ShaderScript.cpp:341-360`),
  so mask aliasing is high.
- Precache + binary cache avoid compile hitches (`.ext` `Precache` lists,
  `SShaderGenBit::m_PrecacheNames`; `ShaderCache.cpp`).

## 5. Techniques and passes

- `SShaderTechnique` (`Shader.h:1057-1068`): name CRC, `m_Passes`,
  `m_nTechnique[TTYPE_MAX]` chain, preprocess flags, render targets.
- `SShaderPass` (`Shader.h:975-989`): render-state dword, cull, alpha ref, and
  pointers to VS/PS/GS/HS/DS/CS.
- Technique slots are a fixed enum (`IShader.h:1934-1950`):
  `TTYPE_Z`, `TTYPE_SHADOWGEN`, `TTYPE_GLOWPASS`, `TTYPE_MOTIONBLURPASS`,
  `TTYPE_EFFECTLAYER`, `TTYPE_SOFTALPHATESTPASS`, `TTYPE_WATERREFLPASS`,
  `TTYPE_WATERCAUSTICPASS`, `TTYPE_ZPREPASS`, …
- A `.cfx` declares techniques and their render states inline
  (`Glass.cfx:673-700`: `technique General`, `VertexShader = GlassVS() GlassVS`,
  `ZWriteEnable = false`, `SrcBlend = SRC_ALPHA`, …) and wires engine passes via
  the technique `Script` string (`TechniqueMotionBlur=MotionBlurPass`,
  `TechniqueShadowGen=ShadowGen`).
- Technique lookup is by CRC and index, not string, at draw time
  (`ShaderCore.cpp:383-390`).

## 6. Material system and how a material selects a shader item

- Material XML is parsed by `CMatMan::MakeMaterialFromXml`
  (`MatMan.cpp:419-490`): `Shader`, `GenMask`, `StringGenMask`, `MtlFlags`,
  `SurfaceType`, `MatTemplate`, textures, and the `<PublicParams>` child
  (`MatMan.cpp:541`).
- `CMatMan::LoadMaterialShader` (`MatMan.cpp:664-687`):
  `ParsePublicParams` (`:675`, implementation `:815-834`) fills
  `SInputShaderResources::m_ShaderParams`; then
  `gEnv->pRenderer->EF_LoadShaderItem(sShader, …, &sr, nShaderGenMask, &args)`
  (`:680`); then `pMtl->AssignShaderItem(shaderItem)` (`:687`).
- `CRenderer::EF_LoadShaderItem` (`Renderer.cpp:1458-1465`) forwards to
  `CShaderMan::mfShaderItemForName` (`ShaderScript.cpp:562-619`):
  - splits `"Shader.Technique"` at the dot (`:577-587`),
  - creates `CShaderResources` from the input resources and copies
    `m_ShaderParams` (`:569-574`),
  - resolves the shader with mask: `mfForName(shadName, …, nMaskGen)` (`:598`),
  - resolves the technique by CRC, postponing if not loaded yet (`:600-611`).
- `SShaderItem` (`IShader.h:2125-2210`) = `{ m_pShader, m_pShaderResources,
  m_nTechnique, m_nPreprocessFlags }`. It is the draw-time handle.
- `CShaderResources` (`IShader.h:1630-1697`) holds the material constants,
  textures (`m_Textures[EFTT_MAX]`), light material and `m_ShaderParams`.
- Reference-counted assignment and renderer notification:
  `CMatInfo::SetShaderItem` / `AssignShaderItem` (`Material.cpp:278-316`).
  Recreating a material variant preserves the generation mask:
  `EF_LoadShaderItem(..., siSrc.m_pShader->GetGenerationMask())`
  (`Material.cpp:608`).
- Material layers are extra shader items composited on top of the base:
  `LoadMaterialLayerSlot` (`MatMan.cpp:692-790`), loading the layer shader by
  name at `:733`.

## 7. How parameters reach shaders

Three distinct channels:

### 7.1 Compile-time (permutation macros)
`%FLAG` → `#define %FLAG 0xMASK` → `#if` in `.cfi/.cfx`. Zero runtime cost.

### 7.2 Per-material constants (public params + fixed PM block)
- Fixed layout is declared once in `FXConstantDefs.cfi:11-48`:
  semantic prefixes `PF/PB/PI/PM` (`:11-15`), `REG_PM_DIFFUSE_COL c28` …
  `REG_PM_SILPOM_DETAIL_PARAMS c37` (`:19-25`), tweakables
  `REG_PM_PARAM_INCL_0..3 c38-41` (`:28-31`) and `REG_PM_PARAM_0..7 c42-49`
  (`:34-41`), each bound to a named uniform (`:43-48`). The file even notes a
  TODO about moving to an explicit cbuffer.
- A tunable is an annotated uniform, e.g. `Water.cfx:54-62`:
  `float SoftIntersectionFactor < register = REG_PM_PARAM_0.x; UIName = …;
  UIWidget = "slider"; UIMin/UIMax/UIStep … >`.
- `SShaderParam` (`IShader.h:175-215`): `{ m_Name[32], m_Type, UParamVal
  m_Value, m_Script, m_eSemantic }`; the union covers bool/int/float/string/
  color/vector/camera.
- Annotations become **public params** in
  `CShaderManBin::mfGeneratePublicFXParams` (`ShaderFXParseBin.cpp:545-630`):
  every `PF_TWEAKABLE_MASK` uniform is added once by name, typed by
  `UIWidget` (`color` → `eType_FCOLOR`, else float).
- At bind time `CShaderResources::UpdateConstants` (`ShaderResources.cpp:423`)
  copies material tweakables over the shader's public params by name
  (`:674-690`, expression evaluator at `:429-500`), packs them into
  `m_Constants` at their declared register slots (`:750-790`), then creates and
  uploads a per-material constant buffer (`:763-790`).
- `SFXParam` (`Shader.h:224-247`) carries `m_nRegister[eHWSC_Num]`, so the same
  parameter can occupy different slots per shader stage class.

### 7.3 Textures / samplers
`FXSamplerDefs.cfi:8`:
`#define NORMALMAP Texture2D normalsTex : register(t1) <UIName = "Normalmap"> = TM_Normals;`
Textures are named slots (`EFTT_*` / `TM_*`), filled from material XML.

## 8. Mapping to SkyGFX+

| CryEngine | SkyGFX+ (anchors in `C:\Dev\shaisse_hub\skygfx_plus`) |
|---|---|
| `.cfx` template + `.cfi` includes | `shaders/ps/*.hlsl`, `shaders/vs/*.hlsl`, `shaders/include/*.hlsl` |
| `technique`/`pass` + render state | one CSO per entry + state set in callbacks (`waterPipe_setRenderState`, `src/render/waterPipe.cpp`) |
| `#if %FLAG` permutations | `#if`/`#ifdef` inside entries and **separate entry points per style** (`main_xbox`, `main_iv`, `main_v`), compiled by `tools/fast_build.py:443-483` |
| `SShaderGenBit::m_Mask` (uint64) | implicit: numeric `IDR_*` ids (`resources/resource.h:51-69`) + the CSO set; no runtime mask |
| `g_HWSR_MaskBit[HWSR_*]` runtime mask | C++ enums/INI (`waterStyle`, `waterQuality`, pipeline switch) resolved **before** selecting a CSO |
| material `Shader` + `GenMask` | `gamePreset`/pipeline config + `configs[]` INI fields (`src/core/main.cpp:4129-4170`) |
| material `<PublicParams>` | INI keys + `WaterProfile`/`ReflectionProfile` fields |
| `REG_PM_*` + `PM_*` semantics | hardcoded `c19-c22` in `Water_Parallax.hlsl`; `c22/c23` via `pipeUploadPBR()` for vehicle PBR |
| `SShaderParam` name→value list | `WaterProfile` (`src/render/waterPipe.h:71-120`), `ReflectionProfile` (`src/render/vehiclePipe.cpp:2619-2645`) |
| `CShaderResources::UpdateConstants` + PM cbuffer | `WaterSetPS(19..22, …)` (`src/render/waterPipe.cpp:1990-2010`), `pipeUploadPBR` |
| `.ext` `Property` UI schema | INI docs in `src/skygfx.h` + debug menu rows (`src/core/debugmenu_ui.cpp`) |
| `EShaderQuality` + `ShaderProfiles.txt` | `waterQuality` 0-3 (`src/core/main.cpp:4169`) + in-shader quality gates |
| `Precache` + binary shader cache | build-time FXC compile of every entry, CSO embedded via `resources/Resource.rc`, loaded by `makePS/makeVS` (`src/render/pipelinecommon.cpp:992-1063`) |
| Remote compiler server | local `fxc.exe` subprocess (`tools/fast_build.py:352-400`) |
| `TTYPE_*` technique chain | engine-pass callbacks (`buildingPipe`, `vehiclePipe`, `postfx`) and task-specific CSOs (`normMapVehiclePS`, `specCarFxPS`, …) |

Water worked example:
- CE: `Water.ext:22-30` declares `%NORMAL_MAP` mask `0x1` with
  `DependencySet = $TEX_Normals`; `Water.cfx:54-62` declares tunables at
  `REG_PM_PARAM_0.x`; the material XML supplies both the GenMask and the
  `<PublicParams>` values; `UpdateConstants` packs them.
- SkyGFX: `waterStyle` picks an entry (`src/render/waterPipe.cpp:60-110`),
  `WaterProfile` holds the per-style values (`src/render/waterPipe.h:71-120`),
  `WaterOverrides` (mask + values, `:270-327`) overlays user INI values,
  `ApplyWaterOverrides` (`src/render/waterPipe.cpp:1508-1560`) resolves them,
  and the resolved profile is uploaded to `c19-c22` (`:1990-2010`). INI load and
  the hidden `waterOverrides=<hex>` key are in `src/core/main.cpp:4129-4210`.

## 9. Ranked adoption list (SM3.0 / D3D9)

Ranked by value / effort. "SM3.0 fit" calls out D3D9 constraints: 256 float
constants per stage, no constant buffers, no compute/geometry/tessellation,
static and dynamic flow control available but dynamic branching is costly.

### 1. A single named register map, shared by HLSL and C++
CE keeps every per-material slot in one header with names and semantics
(`FXConstantDefs.cfi:19-48`). We hardcode `c19-c22` in HLSL and mirror the
numbers in `waterPipe.cpp`.
Adopt: a `shaders/include/Registers.h` with `REG_WATER_PROFILE0 c19` … used by
both the shader and a C++ table (or generated constants). Kills the class of
bugs where an upload slot and a shader read drift apart.
Effort: S. Risk: S. SM3.0 fit: perfect (pure alias layer).

### 2. One declarative parameter schema per shader
CE's annotated uniforms (`Water.cfx:54-62`) generate public params
(`ShaderFXParseBin.cpp:545-630`) and drive editor UI; `.ext` adds a mask and
metadata (`Water.ext:22-30`).
Adopt: a single C++ table per profile `{name, register/slot, INI key, default,
min, max, WaterProfileField}` driving (a) INI read/write, (b) debug-menu row,
(c) `ApplyWaterOverrides`, (d) the `c19-c22` packing. Today these are four
hand-maintained lists (`waterPipe.h:233-327`, `waterPipe.cpp:1515-1560`,
`main.cpp:4188-4210`, `debugmenu_ui.cpp`).
Effort: M. Risk: M (touches INI round-trip). SM3.0 fit: perfect.

### 3. Unify `WaterProfile` and `ReflectionProfile` into one override-mask model
Both already have the same shape: a preset struct, a field enum, an override
mask with values, and a resolve step (`waterPipe.h:71-120, 233-327`;
`vehiclePipe.cpp:2619-2864`). CE generalizes this to one `SShaderParam` list
per shader.
Adopt: a small `ProfileOverrides<TProfile, TField>` template (or X-macro) so
the mask, set/clear, INI round-trip and debug UI are written once.
Effort: M. Risk: M. SM3.0 fit: perfect (host-side only).

### 4. Permutation bits via injected `#if %FLAG` defines, with mask-keyed CSO names
CE compiles one source with `#define %FLAG 0xMASK` per combination
(`ShaderScript.cpp:296-320`) instead of writing a variant per style.
Adopt a hybrid: keep the entry-point model (it is simple and FXC-friendly) but
for optional features inside an entry (quality tiers, foam model, fresnel model)
use `#if %FLAG` and compile a enumerated set of masks. Key the CSO by
`entry(mask)` and let the INI/preset select the mask. Auto-scan the source for
`%FLAG` usage and prune combinations no INI preset references (the CE idea in
`ShaderScript.cpp:341-460`).
Effort: L. Risk: M-H (permutation explosion; register pressure). SM3.0 fit:
good, but cap the number of variants: each is a full ps_3_0 program with a
256-constant budget.

### 5. Technique table instead of if/else chains
CE resolves technique slots by enum once per material (`IShader.h:1934-1950`,
`ShaderCore.cpp:383-390`).
Adopt: explicit enums for our passes (water general, water reflection,
caustics, z-pass; vehicle main / norm-map / spec-car-fx) and a table mapping
pass → CSO + render state + constant upload. Makes adding a pass a table row
rather than editing callback branches.
Effort: M. Risk: S-M. SM3.0 fit: perfect.

### 6. Quality tiers as data, plus a build-time instruction budget
CE: `EShaderQuality` + `ShaderProfiles.txt` + `ParseShaderProfiles`
(`IShader.h:1883-1890`, `ShaderCore.cpp:1269-1369`).
Adopt: a `WaterQualityProfile` table (feature gates per tier) consumed by the
shader mask selection, and an FXC reflection step in `fast_build.py` that fails
the build if a ps_3_0 entry exceeds the instruction/constant budget.
Effort: M. Risk: S. SM3.0 fit: high value (SM3.0 limits are the real risk).

### 7. Init-time precache of every style CSO
CE precaches named combinations and keeps a binary cache. We load style
shaders lazily (`waterPipe.cpp:76-93`, `makePS` fallback) and can compile at
first use in-game.
Adopt: load all water/vehicle variants in `CreateShaders`
(`pipelinecommon.cpp:992-1063`) and never call `makePS` from a draw path.
Effort: S. Risk: S. SM3.0 fit: perfect.

### 8. Texture-dependency-driven flags
CE flips `%NORMAL_MAP` / `%ENVIRONMENT_MAP` automatically from bound textures
(`ShaderScript.cpp:370-460`). We mostly know this statically.
Adopt only where a texture is genuinely optional (normal buffer, env cubemap
presence) to derive a variant, rather than adding another INI toggle.
Effort: M. Risk: M. Value: low-medium for us.

### 9. Shader source dependency hash
Already adopted: `fast_build.py:286-330` hashes the entry + transitive includes,
which is the practical equivalent of CE's shader-cache invalidation. Also
already adopted: skipping CSOs with no `IDR_` entry (`fast_build.py:485-515`).
No action beyond keeping it.

### 10. Explicitly do **not** adopt
- **Full `.mtl` XML material system** (`MatMan.cpp:419-790`): we have no
  editor and a fixed game; INI + C++ tables are cheaper.
- **64-bit gen-mask permutation cache with per-combination `CShader` objects**
  (`ShaderCache.h:143-191`): our combinations are known at build time; a
  runtime map adds indirection and memory for no gain.
- **Per-material constant buffers** (`ShaderResources.cpp:763-790`): D3D9 SM3.0
  uses register sets; keep explicit `SetVertexShaderConstantF` /
  `SetPixelShaderConstantF`.
- **Remote compiler server** (`D3DHWShaderCompiling.cpp:3471`): `fast_build.py`
  is our offline compiler.
- **Tessellation / compute / geometry stages** (`SShaderPass` fields in
  `Shader.h:983-988`): absent in D3D9.
- **CryFX's string-based preprocessor** (`Parser.cpp`): native HLSL + FXC is
  simpler and better diagnosed.

## 10. Takeaways

1. CE's cheap permutations come from: compile-time `#if` (dead code removed),
   a compact mask key, aggressive bit pruning, sharing by name+mask, and a
   precache/disk cache. We already share CSOs and have a build cache; the
   missing pieces are the mask-keyed variant naming and the pruning step.
2. CE's parameter model is one schema: declared once (register + UI metadata),
   consumed by the editor, material XML, constant packer and debug UI. Our
   `WaterProfile` is the same idea but the schema is duplicated across four
   files; consolidating it is the highest value/effort win.
3. Everything worth adopting fits SM3.0 because it is host-side organization
   plus preprocessor-level variation; nothing requires CE's D3D11 constant
   buffers, tessellation or compute.
