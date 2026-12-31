# FusionFix shader modes → enable plan for skygfx_plus

Lane: IV5. Read-only analysis of the GTA IV FusionFix/FusionShaders sources against
this project. Question: "we want to have those modes enabled."

Sources:

- `E:/SDKs/GTAIV.EFLC.FusionFix` @ `ec05048` (2026-06-30), shader submodule pinned at
  `E:/SDKs/GTAIV.EFLC.FusionFix/shaders/GTAIV.EFLC.FusionShaders`
- `E:/SDKs/GTAIV.EFLC.FusionShaders` @ `a851405` (2026-04-06, `main`)
- Our tree: `C:/Dev/shaisse_hub/skygfx_plus` (skygfx_plus, SA / RenderWare 3.6 / D3D9)

## 0. TL;DR

1. **The standalone FusionShaders copy is not older.** Both copies are commit
   `a8514056` and `diff -rq --exclude=.git` between them is empty: identical files.
   It is a *source-only* repo (`.asm` shader bodies + `.sps/.dcl` definitions + snippets);
   it has no compiled `.fxc` and no FusionFix-side shaders.
2. **What the standalone copy does NOT contain:** every shader FusionFix itself owns -
   SMAA, FXAA3, AO (`AO.fx`), SunShafts, the gamma blit, RefMipBlur, CascadeAtlasGen,
   DeferredShadow passes, snow. Those live in `GTAIV.EFLC.FusionFix/source/resources/`
   (see §3). So "present in standalone?" is **Yes** for RAGE effect work and **No** for
   FusionFix's own postfx shaders.
3. The inventory below is 37 modes, but ~19 are real user toggles; the rest are
   always-on shader-overhaul behaviour (the whole `win32_30_nv8` set was rebuilt:
   1649 of 1743 vanilla shader files have a different size, only 2 are byte-identical).
4. In *our* tree the highest-value, lowest-effort enables are the passes that are
   already wired: SMAA, SSAO, god rays, height fog, motion blur, water IV style,
   reflection supersampling. The IV presets currently switch SSAO/SMAA **off**
   (`src/core/presets.cpp:61-64`), so the cheapest win is flipping those.
5. Six of our postfx modes (bloom, LUT tonemap, DOF, sun shafts, grain, CA) have pass
   code but **no shader resource in this tree** (`IDR_*` 261-274 are not in
   `resources/resource.h`, and no matching `.hlsl`/`.cso` exists), so their toggles are
   no-ops today. Fixing that one hole unlocks six modes at once.
6. The shadow-filter family (Sharp/Soft/CHSS), cascade blending, high-res shadows and
   extra dynamic shadows are **blocked on us having no shadow-map renderer at all** -
   we only have stencil shadow volumes. That is the big, slow port.

---

## 1. Source & version check

| Check | Result |
|---|---|
| FusionFix shader submodule commit | `a8514056` (2026-04-06) |
| Standalone `GTAIV.EFLC.FusionShaders` commit | `a8514056` (2026-04-06) |
| Recursive diff (excluding `.git`) | **empty** → identical |
| Shader repo contents | `win32_30_nv8/` (103 effect families, `.asm` bodies + `.fxc.xml`), `resources/common/shaders/{db,dcl}` (`*.sps/*.dcl`), `snippets/`, `external/`, `assets/luts/`, `buildshaders.bat` |
| Build | `RageShaderEditor.exe` per `.fxc.xml`, then copies `*.fxc` to `update/common/shaders/win32_30` (standalone has no `update/` output tree) |
| Vanilla reference | `snippets/reference_shaders.7z` = stock 1.0.4.0 shader set (2024-07-10) |

Consequence: any claim about "the standalone is older" is false; the only difference
between the two checkouts is ownership of the FusionFix-side shaders in §3.

---

## 2. Mode inventory

Legend for **Standalone?** (means: present in `E:/SDKs/GTAIV.EFLC.FusionShaders`):

- **Yes** - the shader/snippet implementing the mode is in the standalone repo.
- **No** - it exists only in `GTAIV.EFLC.FusionFix/source/resources` (standalone lacks it).
- **Code only** - implemented in FusionFix C++ with no shader file of its own.

### A. Post-processing / screen-space

| # | Mode | FusionFix file(s) | Standalone? | Our equivalent | Gap |
|---|---|---|---|---|---|
| M1 | Bloom (global toggle) | `source/timecyc.ixx:92` (zeroes `mBloomIntensity`); `win32_30_nv8/rage_postfx/rage_postfxPS6-8.asm`, `snippets/Bloom.asm` | Yes | `bloomEnable` (`src/skygfx.h:907`), pass `src/render/postfx.cpp:4539-4620`; IV-grade `ivBloomIntensity` (`:496`) | Pass code exists but `IDR_BLOOM_*` (270-273) and its HLSL are absent in this tree → toggle is a no-op |
| M2 | Bloom threshold / no colour shift | `source/shaders.ixx:446` (c217.w), `MISC/NoBloomColorShift` | Yes (`rage_postfxPS26.asm`) | `bloomThreshold` (`:909`) | We have a threshold but no colour-shift-free variant tied to tonemapping |
| M3 | Tone mapping | `source/shaders.ixx:443-444` (c217.z); `snippets/rage_postfxPS26.asm` | Yes | `tonemapOperator` (`:906`), `src/render/postfx.cpp:2404-2444` (adaptive Hable/Uncharted2) | Parity; ours is timecycle-adaptive |
| M4 | Tone mapping LUT operators | `assets/luts/utils/LUTBaker.hlsl`, `assets/luts/samples/*.dds` | Yes | `tonemapOperator` 1-5 = ACES 1.3 / ACES 2.0 / AgX / Frostbite / GT7 (`src/render/postfx.cpp:2787-2804`) | Same operator set, but `IDR_TONEMAPLUT` (269) + HLSL are missing → falls back to filmic |
| M5 | Console gamma | `source/consolegamma.ixx`, `source/shaders.ixx:300-308`; `source/resources/PS_BlitGamma.asm`, `VS_BlitGamma.asm` | No | `unifiedEnableGamma` (`:632`), `ivGamma` (`:490`), `COLORFILTER_PC` gamma 2.2 | No RAGE console-gamma curve / contrast-tick behaviour |
| M6 | Console auto exposure | `source/shaders.ixx:529-531` (c222.x) | Yes (`rage_postfx` AdapLum) | Adaptive exposure in tonemap (`LuminanceAdapt.cso`, `LuminanceReduce.cso`), `tonemapMinExposure/MaxExposure` (`:782-783`) | Parity, different implementation |
| M7 | Antialiasing - FXAA | `source/postfx.ixx:349`; `source/resources/FXAA3_11.h` | No | `fxaaEnable` (`:914`), `FXAA3.cso` (IDR 260), `postfx.cpp:4695` | Parity |
| M8 | Antialiasing - SMAA | `source/postfx.ixx:363-452`; `source/resources/SMAA.hlsl`, `AreaTexDX9.dds`, `SearchTex.dds` | No | `smaaEnable` (`:439`), `CPostEffects::DrawSMAA` (`postfx.cpp:8333`), `SMAA_*.cso` | Parity or better (we add temporal + depth/normal edges) |
| M9 | Depth of field (6 levels) | `source/postfx.ixx:1219-1253`, `source/timecyc.ixx:98-120`; `external/dof_blur.asm`, `dof_coc.asm`, `dof_tent.asm` | Yes (in `external/`) | `dofEnable` (`:901`), `postfx.cpp:4459-4529` | One quality tier vs six; no cutscene-only; `IDR_DOF_*` (265-268) missing here |
| M10 | Motion blur (5 levels) | `source/shaders.ixx:528-545` (c222.w) | Yes | `motionBlurEnable/Strength/Radial/SpeedFactor/CameraAware` (`:445-449`), `MotionBlur_Burnout.cso` | Different model (Burnout radial vs RAGE accumulation); no per-level menu |
| M11 | Sun shafts | `source/postfx.ixx:1255-1305`; `source/resources/SunShafts_PS.hlsl`; `source/shaders.ixx:182,601-607` (c208) | No | `sunShaftsEnable` (`:911`) + `godRaysEnable` (`:659`); `GodRays.cso` (IDR 251) | God rays are wired; `IDR_SUNSHAFTS` (274) is missing, so `sunShaftsEnable` does nothing |
| M12 | SSAO / ambient obscurance | `source/postfx.ixx:1498`, `source/resources/AO.fx` | No | `ssaoEnable` (`:421`), `DrawSSAO_Overhaul` (`postfx.cpp:6522`), `SSAO*.cso` | Parity or better (quarter-res temporal, bilateral blur, upsample) |
| M13 | Stipple filter / screen-door alpha | `source/postfx.ixx:1209`; `external/stipple_filter.asm`, `resources/pc/textures/stipple.wtd` | Yes (`external/` + `resources/`) | None (closest: alpha test / `TreeAlpha` ALPHAREF) | Missing; SA has no screen-door transparency stage |
| M14 | Pre-alpha depth | `source/postfx.ixx` (`EnablePreAlphaDepth`, `[POSTFX]`) | Code only | None | Missing; needed for clean DOF/sun shafts through transparents |
| M15 | Screen filter (IV/TLaD/TBoGT/OFF) | `source/timecyc.ixx:187,346` | Code only (timecyc tables) | `colorFilter` (`:358`, enum `:981-989`) incl. `COLORFILTER_GTAIV`; timecyc override in `src/core/weather.cpp` | Partial: no per-episode filter tables |
| M16 | Definition (console fuzzy look) | `source/shaders.ixx` (c221.x, c223.z); `gta_defaultPS1.asm:364` | Yes | None | Missing |
| M17 | Film noise / grain | `win32_30_nv8/rage_postfx` noise | Yes | `grainEnable` (`:644`), `grainIntensity` (`:915`), `postfx.cpp:4658-4690` + legacy `:3162-3206` | New grain pass has no CSO here (`IDR_GRAIN` 261); legacy grain works |

### B. Shadows

| # | Mode | FusionFix file(s) | Standalone? | Our equivalent | Gap |
|---|---|---|---|---|---|
| M18 | Shadow filter: Sharp / Soft / CHSS (PCSS) | `source/shaders.ixx:408-451` (c217/c218); `snippets/Original_Shadow_Filter.asm`, `Custom_Shadow_Filter.asm`, `Contact_Hardening_Shadows.asm`, `Receiver_Plane_Depth_Bias.asm`; branch `gta_defaultPS1.asm:235` | Yes | Stencil shadow volumes only: `stencilShadows` (`:304`), `pedShadows` (`:303`), `src/render/shadowContract.cpp` | Missing: no shadow map, no PCF/PCSS at all |
| M19 | Cascade blending | `source/shaders.ixx:436` (c218.w); `source/shadows.ixx:271-303` | Yes (`cascadeGen`, `cascadeConvert`) | None | Missing (no CSM) |
| M20 | High-resolution shadows | `source/shadows.ixx:96,227-263` | Code only | None | Missing |
| M21 | Extra dynamic shadows (1/2/3) | `source/shadows.ixx:94,111-212` | Code only | None | Missing (SA has a fixed static-shadow pass only) |
| M22 | Extra night shadows (0-3) + night-shadow resolution | `source/nightshadows.ixx:69-135`, `source/fixes.ixx` | Code only | `pedShadows` (`:303`), `stencilShadows` (`:304`) | Partial: we have SA night/ped shadows, no resolution tiering, no headlight shadows |
| M23 | Reflection MSAA + mip blur | `source/reflectionmsaa.ixx`; `source/resources/RefMipBlur_{VS,PS}.asm`, `RefMipBlurBlend_PS.asm` | No | `reflectionMsaaLevel` (`:868`), `src/render/envmap.cpp:208-224` | Ours is *supersampling* clamped to 1-2x, not MSAA; no mip blur/blend pass |
| M24 | Shadow atlas R32F + `shadowSmartBlit` | `source/shadows.ixx:214-227`; `win32_30_nv8/shadowSmartBlit` | Yes | None | Missing |

### C. World / materials / lighting

| # | Mode | FusionFix file(s) | Standalone? | Our equivalent | Gap |
|---|---|---|---|---|---|
| M25 | Volumetric fog | `source/shaders.ixx:571-608` (c210/211/235/236/237), `source/timecyc.ixx:95,286,318`; `gta_defaultPS1.asm:1` ("added volumetric fog") | Yes | `heightFogEnable` (`:651`), `HeightFog.cso` (IDR 250), `postfx.cpp` height-fog pass | Ours is analytic exponential height fog; no timecyc-driven volumetric density/falloff/power/altitude |
| M26 | Tree lighting (PC / PC+ / Console) | `source/shaders.ixx:559-567` (c223.x) | Yes (`gta_trees`) | `treeFx` (`:891`) alpha profiles, `treeWind` (`:890`), `src/render/treeWind.cpp` | Partial: we have alpha profiles, not RAGE's lighting modes |
| M27 | Tree alpha (PC / PC+ / Console) + `OverrideTreeAlpha` | `source/shaders.ixx:489-522` (c221.w) | Yes | `treeFx` (`:891`), `treeWind.cpp:36-135`, `TreeAlpha.cso`, `shaders/ps/TreeAlpha.hlsl` | Close; we already copied the FusionFix profile multipliers |
| M28 | Unclamp lighting ("Extended Sunlight Reach") | `source/shaders.ixx:478-483` (c220.z/w); `gta_defaultPS1.asm:164` | Yes | None | Missing (shader-only change) |
| M29 | Water fixes (foam, shorelines, 256² RT, reflection offset) | `source/shaders.ixx:310-325`; `win32_30_nv8/water/waterPS1-3.asm` | Yes | `waterStyle` (`:592`, 0 Xbox / 1 IV / 2 V), `waterQuality` (`:593`), `Water_IV.cso`, `Water_V.cso` | Partial: no planar reflection capture, no height-map parallax (see parity matrix §4) |
| M30 | Distant lights (integrated Project2DFX) | `source/lodlights.ixx`; `data/update/.../IVLodLights.dat`, `VCLodLights.dat` | No (data in FusionFix) | None; only `coronaZtest` (`:392`) and sun-corona knobs (`:398-401`) | Missing |
| M31 | Seasonal events (snow / halloween) | `source/seasonal/snow.ixx`, `halloween.ixx`; `source/resources/snow/*.ps/.vs` | No | None | Missing |
| M32 | Mirror fixes | `source/shaders.ixx:293-298`; `win32_30_nv8/mirror` | Yes | `Mirror_Composite.cso`, `shaders/ps/Mirror_Composite.hlsl` | Partial |
| M33 | Z-fighting fix (log-depth constants) | `source/shaders.ixx:327-363` (c227/c209) | Yes (asm consumes) | `zwriteThreshold` (`:380-382`) | Partial, different mechanism |
| M33b | Reflection overhaul (console intensity, anisotropic filtering, mip quality, corona depth/fade) | `source/shaders.ixx:277-298`; `win32_30_nv8/gta_*_reflect*`, `gta_cubemap_reflect`, `mirror` | Yes | Env-map capture `src/render/envmap.cpp`, IBL `GetIBLTexture` (`postfx.cpp:7035-7083`), `envMapSize` (`:388`) | Partial: our reflection path is our own; the RAGE filtering fixes do not map 1:1 |

### D. Pipeline-level

| # | Mode | FusionFix file(s) | Standalone? | Our equivalent | Gap |
|---|---|---|---|---|---|
| M34 | Graphics API D3D9 / Vulkan | `source/fusiondxhook.ixx`, `source/d3d9/` | No | N/A (SA is D3D9; DXVK external, `docs/DXVK Compatibility.md`) | N/A for SA |
| M35 | Dynamic shader preload entries | `source/preloadlist.ixx` | Yes (`preload.list`) | N/A | N/A |
| M36 | Deferred-lighting/GBuffer overhaul | `source/resources/deferred_lighting_PS1/2.asm`; `win32_30_nv8/deferred_lighting` | Yes | Our own forward PBR (`VehiclePBR_Modern.hlsl`) | Different approach; do not port |

---

## 3. Where the shaders actually live (ownership map)

Same commit, two owners:

**In the standalone FusionShaders repo**

- All `win32_30_nv8/<effect>/*.asm` bodies (103 families): `gta_default`, `gta_normal*`,
  `gta_vehicle_*`, `gta_trees`, `gta_parallax*`, `gta_terrain_va_*`, `gta_ped*`,
  `gta_glass*`, `gta_rmptfx_*`, `gpuptfx_*`, `deferred_lighting`, `cascadeGen`,
  `cascadeConvert`, `shadowZ`, `shadowZDir`, `shadowSmartBlit`, `water`, `waterTex`,
  `mirror`, `rage_postfx`, `rage_atmoscatt_clouds`, `gta_atmoscatt_clouds`,
  `rage_default`, `rage_bink`, `rage_im`, `rage_fastmipmap`, `rage_perlinnoise`,
  `rmptfx_*`, `gta_trees_extended` (new effect, not in vanilla)
- `resources/common/shaders/db/*.sps`, `dcl/*.dcl` (global shader definitions)
- `snippets/`: `Original_Shadow_Filter.asm`, `Custom_Shadow_Filter.asm`,
  `Contact_Hardening_Shadows.asm`, `Receiver_Plane_Depth_Bias.asm`, `Bloom.asm`,
  `rage_postfxPS26.asm`, `ShaderManager.xml`, `Render_States.txt`
- `external/`: `dof_blur.asm`, `dof_coc.asm`, `dof_tent.asm`, `stipple_filter.asm`
- `assets/luts/`: LUT samples + `LUTBaker.hlsl` and operator sources
- `resources/pc/textures/stipple.wtd`

**Only in `GTAIV.EFLC.FusionFix/source/resources`** (standalone does not have these)

- `SMAA.hlsl`, `FXAA3_11.h`, `AreaTexDX9.dds`, `SearchTex.dds`
- `AO.fx`, `bluenoisevolumeL8.dds`
- `SunShafts_PS.hlsl`
- `PS_BlitGamma.asm`, `VS_BlitGamma.asm`, `Blit_PS.asm`
- `RefMipBlur_VS.asm`, `RefMipBlur_PS.asm`, `RefMipBlurBlend_PS.asm`
- `CascadeAtlasGen.asm`, `DeferredShadow1.asm`, `DeferredShadow2.asm`,
  `DeferredShadowGen.asm`, `DeferredShadowGen3.asm`, `DeferredShadowBlur.hlsl`
- `deferred_lighting_PS1.asm`, `deferred_lighting_PS2.asm`, `SSAO_ps.asm`, `SSAO_ps2.asm`,
  `SSAO_vs.asm`, `SSAO3_ps.hlsl`
- `snow/*.ps`, `snow/*.vs`, `snow.dds`

So if the goal is "every mode FusionFix provides", the standalone copy gives you the
RAGE effect work but **not** half of the postfx modes (SMAA/FXAA/AO/sun shafts/gamma/
reflection blur/snow). Those must be taken from the FusionFix repo.

---

## 4. Ranked enable list

Ranking = value (how visible in the IV look) ÷ effort (what has to be built in our tree).
All paths are ours unless stated.

### Tier 1 - flip existing switches (minutes)

**1. SMAA in the IV preset.** `src/core/presets.cpp:61-64` sets `smaaEnable = 0` for
"IV Xbox 360"/"IV PC"; `src/render/iv_mode.cpp` iv_preset does the same.
Steps: set `smaaEnable = 1` in both IV rows and in `iv_preset`. The live SMAA
preset is an internal constant now (`_reserved_smaaPreset` is padding,
`skygfx.h:439-440`), so only the enable bit matters. SMAA is fully wired
(`SMAA*.cso`, `postfx.cpp:8333`).

**2. SSAO in the IV preset.** Same rows, `ssaoEnable = 0` → `1`. Fully wired
(`DrawSSAO_Overhaul`, `postfx.cpp:6522`), and it is the single biggest look change
(IV's contact shadows in corners).

**3. God rays / sun shafts in IV mode.** `godRaysEnable = 1` (`skygfx.h:659`) is wired
(`GodRays.cso`, IDR 251). Leave `sunShaftsEnable` off until item 8 (its CSO is missing).

**4. Height fog in IV mode.** `heightFogEnable = 1` (`:651`) is wired (`HeightFog.cso`,
IDR 250). Tune `heightFogDensity/Falloff` against IV's fog instead of SA's.

**5. Motion blur.** `motionBlurEnable = 1` (`:445`) is wired
(`MotionBlur_Burnout.cso`, IDR 140).

**6. Water IV style.** `waterStyle = 1` (`:592`) selects `Water_IV.cso` (IDR 241),
which is already built. Then, per `docs/reports/rage-parity-matrix.md` §4, the real
parity work is the planar reflection capture + height-map parallax from
`win32_30_nv8/water/waterPS1.asm:46-86`.

**7. Reflection supersampling.** `reflectionMsaaLevel = 2` already works; to allow 4
remove the `level > 2 → 2` clamp in `src/render/envmap.cpp:221-222` (memory cost is the
reason for the clamp: colour+Z is 4x at level 2).

### Tier 2 - one build-system hole unlocks six modes (hours)

**8. Restore the missing postfx shader resources.** In this tree,
`IDR_DOF_COC/BOKEH/TENT/COMBINE` (265-268), `IDR_TONEMAPLUT` (269),
`IDR_BLOOM_EXTRACT/DOWNSAMPLE/UPSAMPLE/COMPOSITE` (270-273), `IDR_SUNSHAFTS` (274),
`IDR_GRAIN` (261), `IDR_CA` (262) are declared only as `#ifndef` fallbacks in
`src/render/postfx.cpp:3835-3860`; `resources/resource.h`/`Resource.rc` do not define
them and `resources/cso/` has no matching file, and the HLSL sources are also absent
from `shaders/ps/`. Every consumer self-gates on a null shader
(`postfx.cpp:4399, 4462, 4542, 4626, 4665`), so the toggles silently do nothing.
Steps: (a) author/port the HLSL for DOF CoC/bokeh/tent/combine, bloom extract/
down/up/composite, sun shafts, grain, CA, and the LUT tonemap - the FusionShaders
`external/dof_*.asm` and `snippets/rage_postfxPS26.asm` are working references;
(b) compile to `resources/cso/`; (c) add `IDR_*` defines to `resources/resource.h`
and `RCDATA` lines to `resources/Resource.rc`; (d) rebuild and confirm the
`[FX] shaders:` log line shows non-null pointers.

**9. LUT tonemap operators from the standalone copy.** We already implement the same
five operators as the FusionShaders LUT samples (ACES 1.3 / ACES 2.0 / AgX /
Frostbite / GT7 → `tonemapOperator` 1-5, `postfx.cpp:2787-2804`). Once item 8 exists,
bake the `assets/luts/samples/*.dds` with `assets/luts/utils/LUTBaker.hlsl` and expose
them as the operator LUTs. This is the only place where the standalone repo directly
gives us art assets.

### Tier 3 - small self-contained ports (days)

**10. Pre-alpha depth copy** (FusionFix `[POSTFX] EnablePreAlphaDepth`). Add a depth
copy before transparents and bind it where DOF/sun shafts read depth
(`postfx.cpp:1243-1244` in FusionFix is the reference). Prerequisite for items 8-9
looking right through windows.

**11. RefMipBlur pass for reflections** (FusionFix `ReflectionMSAAQuality`). Port
`RefMipBlur_VS/PS`, `RefMipBlurBlend_PS` (FusionFix resources) and run them over our env
map after capture (`src/render/envmap.cpp`), replacing the pure supersample approach.

**12. Console gamma blit** (`PS_BlitGamma.asm` / `VS_BlitGamma.asm`). Add a full-screen
gamma pass at the end of the chain, gated by a new `consoleGammaEnable`, and port the
contrast one-tick rule (`FusionFix/source/shaders.ixx:300-308`). Our `unifiedEnableGamma`
(`:632`) is a plain gamma knob, not the console curve.

**13. Unclamp lighting / "Extended Sunlight Reach".** Shader-only: in our deferred/
PBR lighting accumulation, remove the 4/3 clamp exactly as `gta_defaultPS1.asm:164`
does with `mad_sat r1.w, r1.w, c220.z, c220.w`. Add a config toggle defaulting off.

**14. Tree lighting modes.** We already have `treeFx` alpha profiles (M27); add the
lighting-mode half by mapping RAGE's PC/PC+/Console lighting to our tree vertex/translucency
path (FusionFix uploads the mode at `shaders.ixx:563`, consumed in `gta_trees`).

### Tier 4 - large ports (weeks+)

**15. Shadow-map family** (M18-M21, M24): shadow filter Sharp/Soft/CHSS, cascade
blending, high-res shadows, extra dynamic shadows. **Blocked**: we have no shadow map
at all, only stencil volumes. Steps, in order: (a) render a single-cascade sun depth map
from the existing depth prepass infrastructure (`depthPrepassEnable`, `DepthPrepass.cso`);
(b) add a PCF receive to the building/vehicle PS; (c) only then port the CHSS snippet
(`snippets/Contact_Hardening_Shadows.asm`) and the cascade atlas
(`cascadeGen`, `cascadeConvert`, `shadowSmartBlit`). See
`docs/reports/rage-shadow-model.md` §3-§4 for the SM3.0 budget analysis.

**16. Distant lights / coronas** (M30). Port FusionFix's integrated Project2DFX
(`source/lodlights.ixx`, `IVLodLights.dat`) as a LOD-light draw; our `coronaShield.cpp`
and `coronaZtest` (`:392`) are the only related pieces today.

**17. Night-shadow resolution tiers** (M22). Map `PREF_SHADOW_DENSITY` 0-3 → 256/512/1024
to our shadow-decal raster size; we already have the SA night/ped shadow passes.

**18. Seasonal snow** (M31). Port `snow.ps/vs` + snow textures and a `snowext.dat`
timecyc extension. Low value for the IV look; do last.

### Do not port

- **M34 Graphics API** - SA is RenderWare/D3D9; DXVK already works externally
  (`docs/DXVK Compatibility.md`).
- **M36 deferred-lighting overhaul** - we have our own forward PBR path; the RAGE
  GBuffer register layout does not apply.
- **M13 stipple filter** - SA has no screen-door transparency stage; only worth it if
  we deliberately add stippled alpha for trees (a style choice, not parity).
- **M16 Definition** - a console-fuzz toggle; low value once SSAO/SMAA are on.

---

## 5. Mapping summary: FusionFix mode → our toggle/pipe

| FusionFix mode | Our toggle / pipe | State |
|---|---|---|
| Bloom | `bloomEnable`, `ivBloomIntensity` | code yes, shader missing |
| Tonemap (+LUT) | `tonemapOperator` | filmic yes, LUT missing |
| Console gamma | `unifiedEnableGamma`, `ivGamma` | partial |
| Auto exposure | adaptive tonemap exposure | yes |
| FXAA / SMAA | `fxaaEnable` / `smaaEnable` | yes |
| DOF | `dofEnable` | code yes, shader missing |
| Motion blur | `motionBlurEnable` | yes |
| Sun shafts | `sunShaftsEnable`, `godRaysEnable` | god rays yes, sun shafts missing |
| SSAO | `ssaoEnable` | yes |
| Shadow filter / cascades / hi-res / extra dynamic | `stencilShadows`, `pedShadows` | no (stencil only) |
| Extra night shadows | `pedShadows`, `stencilShadows` | partial |
| Reflection MSAA | `reflectionMsaaLevel` | partial (supersample, clamp 2) |
| Volumetric fog | `heightFogEnable` | partial (analytic height fog) |
| Tree lighting / alpha | `treeFx`, `treeWind` | partial |
| Unclamp lighting | — | missing |
| Water | `waterStyle`, `waterQuality` | partial |
| Distant lights | `coronaZtest` only | missing |
| Seasonal | — | missing |
| Mirror | `Mirror_Composite` | partial |
| IV screen filter | `colorFilter = COLORFILTER_GTAIV`, `ivMode` | partial |
| Graphics API | N/A (DXVK external) | N/A |

---

## 6. Verification notes

- Both shader checkouts verified identical by recursive diff; commit hashes from
  `git log -1`.
- Vanilla-vs-current comparison done read-only against `snippets/reference_shaders.7z`
  by comparing archived sizes with on-disk sizes: 1649 changed, 2 identical, 92 vanilla
  files no longer present as compiled `.fxc` (the repo ships `.asm` sources instead).
- FusionFix toggle inventory taken from `data/plugins/GTAIV.EFLC.FusionFix.ini` and the
  full `mFusionPrefs` table in `source/settings.ixx:286-345`.
- Our-side line numbers are from `src/skygfx.h`, `src/render/postfx.cpp`,
  `src/render/envmap.cpp`, `src/core/presets.cpp` at the time of writing.
- Not verified on hardware: whether the missing postfx resources exist in a release
  build outside this tree. If they do, Tier 2 collapses to Tier 1.
