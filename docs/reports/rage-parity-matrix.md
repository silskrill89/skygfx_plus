# RAGE parity matrix — what we have vs RAGE, area by area

Scope: feature-area map of skygfx_plus against RAGE (GTA V) equivalents. Read-only lane;
every claim on our side is anchored to a file:line. This is the routing map the port lanes
will use.

Verification tags (same convention as `docs/reports/rage-shadow-model.md`):

- **[V-IV]** verified in real RAGE shader source present locally, GTA IV: `E:/SDKs/GTAIV.EFLC.FusionShaders` (RAGE, D3D9, SM3.0). This is the closest RAGE title with readable shaders.
- **[V-PROJ]** verified in this project's source.
- **[U]** unverified for GTA V: no GTA V RAGE shader source, RDR source or RAGE V decompilation exists in `E:/SDKs` (checked directory listing). Treat as a hypothesis, not a fact.

> GTA V is the stated target, but the only readable RAGE code locally is GTA IV. Every
> GTA V-specific behaviour below is marked **[U]**; do not port against it without a
> reference capture or a source dump.

## 0. Source inventory

| Source | Engine / title | What it gives | Status |
|---|---|---|---|
| `E:/SDKs/GTAIV.EFLC.FusionShaders/win32_30_nv8` | RAGE, GTA IV, D3D9 SM3.0 | 206 effects with real `.asm` shader bodies: `water/`, `gta_vehicle_*`, `gta_trees`, `gta_parallax`, `shadowZ`, `rage_postfx`, `gpuptfx_*`, `gta_rmptfx_*` | **[V-IV]** |
| `E:/SDKs/fivem` | RAGE, GTA V | Game/client framework and native declarations only; no rendering shaders | GTA V behaviour **[U]** |
| `E:/SDKs/GTAIV.EFLC.FusionFix` | RAGE, GTA IV | Fixes/readme; no renderer source | Context |
| `E:/SDKs/RW36_031126`, `E:/SDKs/Renderware 3.7 SDK (For Windows) Full` | RenderWare | RW 3.6/3.7 API our hooks sit on | Context |
| `docs/plans/dx9-sm30-limits.md`, `docs/SM3.0 D3D9 Limits and Restrictions.md` | — | ps_3_0/vs_3_0 budgets | Project reference |

## 1. Summary matrix

| Area | Verdict | One-line recommendation |
|---|---|---|
| Vehicle PBR (env/IBL/clearcoat/specular) | DIFFERENT-APPROACH | Keep; validate clearcoat/IBL against GTA V captures, port RAGE's per-material env-map gating only if needed. |
| Building PBR (wet roads, material profiles, tree alpha) | DIFFERENT-APPROACH | Keep the profile table; add RAGE-style height-map parallax to the building PS before chasing wetness. |
| Water (parallax, foam, caustics, refraction, reflection) | DIFFERENT-APPROACH | Add a planar water reflection capture (RAGE has one); keep our caustics/foam, they exceed the GTA IV shader. |
| Shadows (stencil, contract) | RAGE-BETTER | RAGE runs cascaded shadow maps; our next real step is a single-cascade sun shadow map, not more stencil tuning. |
| PostFX (SMAA, tonemap, grain, CA, DOF/bloom) | PARITY | DOF/bloom are not stubs — they are implemented but default-off; only the defaults need a decision. |
| Timecycle lighting | DIFFERENT-APPROACH | Keep the SA 184-entry timecyc override; RAGE's modifier stack is unverified here, do not port blind. |
| Particles | RAGE-BETTER | Ours is inert phase 1 (no hook, no draw); finish the render body before comparing. |

---

## 2. Vehicle PBR (env / IBL / clearcoat / specular)

### What our code does **[V-PROJ]**

| Feature | Where |
|---|---|
| Main PBR vehicle callback (EnvPBR): draw, material promotion, constant upload | `src/render/vehiclePipe.cpp:2957` (body through :4222) |
| GGX/Smith/Schlick BRDF, IBL, cloud shadows entry point | `shaders/ps/VehiclePBR_Modern.hlsl:5` (`main`), specular lobes `:345`, `:598-673` |
| Clearcoat Fresnel + clearcoat specular lobe | `shaders/ps/VehiclePBR_Modern.hlsl:557`, `:607` |
| Clearcoat strength knob / reflection profile field | `src/render/vehiclePipe.cpp:2613`, `:2644`, `:2734` |
| Sphere env-map capture (world re-render into env camera) | `src/render/envmap.cpp:535` (`RenderReflectionScene`), `:856` (`RenderReflectionMap_leeds`) |
| Env-map update cadence (every 2nd frame, consumer-aware) | `src/render/envmap.cpp:28-52`, `:784-854` |
| IBL capture texture (quarter-res dynamic sky) | `src/render/postfx.cpp:7035-7083` (`GetIBLTexture`), once-per-frame gate `src/render/pipelinecommon.cpp:1284-1300` |
| IBL + env-map binding on stages s3/s1 | `src/render/vehiclePipe.cpp:3446-3463`, `:3856-3898` |
| c22/c23 single upload point (gloss/spec/tint/metalness) | `src/render/pipelinecommon.cpp:1163` (`pipeUploadPBR`), consumed at `src/render/vehiclePipe.cpp:1204`, `:3844-3848` |
| Reflection model presets OFF/SPECULAR/BALANCED/FULL | `src/render/vehiclePipe.cpp:2591-2697`, resolution `:2745-2900` |

The shader is a specular-glossiness PBR (`KHR_materials_pbrSpecularGlossiness` workflow,
`VehiclePBR_Modern.hlsl:405-416`) layered on top of the game's vertex-lit base
(`:397`, `:485`). Env reflection and IBL are separate inputs: sphere map on s1,
dynamic-sky capture on s3 (`:471-535`). Clearcoat is an extra white dielectric lobe
(`:557`, `:607`).

### What RAGE does differently **[V-IV]**

GTA IV RAGE vehicle shaders (real asm present):

- Paint PS (`gta_vehicle_paint1/gta_vehicle_paint1PS2.asm` header) samples
  `TextureSampler s0`, `DirtSampler s1`, `SpecSampler s2`, `gShadowZSamplerDir s15`:
  texture + dirt + specular + **shadow-map receive**. Its constants are
  `gDirectionalColour`, `gLightAmbient0/1` and a full bank of point-light
  position/colour/falloff vectors (`gLightPointPosX` …): RAGE IV lights vehicles with
  many named lights, not a single sun.
- `EnvironmentSampler` is declared only by `gta_vehicle_vehglassPS2.asm`,
  `gta_vehicle_badgesPS2.asm` and `gta_vehicle_lightsemissivePS2.asm` (grep of
  `gta_vehicle_*/*.asm`). Paint itself has no env-map sampler in this dump.
- No clearcoat/coat parameter exists anywhere in the GTA IV vehicle asm
  (`grep -il "clearcoat\|coat"` returns nothing).

GTA V clearcoat, IBL and paint-layer behaviour: **[U]** (no GTA V source locally).

### Verdict: DIFFERENT-APPROACH

We add clearcoat and a dynamic-sky IBL that GTA IV RAGE does not show, and we use a
rendered sphere map where RAGE binds a per-material env texture. RAGE IV instead has
shadow-map receiving and a richer per-light bank.

**Recommendation:** keep the pipeline; the next parity work should be a GTA V reference
capture for clearcoat/IBL response, not a blind port. If anything is ported, port the
shadow-map receive into the vehicle PS (see §5), not the material model.

---

## 3. Building PBR (wet roads, material profiles, tree alpha)

### What our code does **[V-PROJ]**

| Feature | Where |
|---|---|
| Building PBR callback (material lookup, c112-c116 upload, mesh loop) | `src/render/buildingPipe.cpp:2102` (body through :2869) |
| Material/FX profile table (17 classes, embedded defaults + `skygfx_materials.ini`) | `src/render/building_materials.h:46-107` (`BuildingMaterialProfile`, defaults `:88-107`), INI parse `:198` |
| Material constant layout c112-c116 | `src/render/buildingPipe.cpp:2430-2479` (layout doc `:2441-2446`) |
| Wet-road state from the game (`CWeather::WetRoads`) | `src/render/buildingPipe.cpp:34`, `:402-427` (`setDnParams`, wetness `:412-414`) |
| Wetness response in the building PS (roughness/F0/darken/gloss) | `shaders/ps/VehiclePBR_Modern.hlsl:836-850` (`main_building`) |
| Material table gated by `buildingPBRWetGGX` (default 1) | `src/render/buildingPipe.cpp:2194-2201`; `src/core/main.cpp:4256-4258` |
| Tree alpha: FusionFix OverrideTreeAlpha profiles, ALPHAREF push/restore | `src/render/treeWind.cpp:1-16`, `:31-78`, PS `shaders/ps/TreeAlpha.hlsl:122` |
| Tree PS bind in the building pipe | `src/render/buildingPipe.cpp:691-710` (`buildingPipe_bindTreeAlpha`), tree state log `:716-771` |

The profile table is CPU-side only: all tiling/noise/bump/wet/FX shading runs in
`main_building` (`buildingPipe.cpp:2185-2192`).

### What RAGE does differently **[V-IV]**

- **Tree alpha:** `gta_trees/gta_treesPS1.asm:35` does
  `mul_sat r0.w, r0.w, c221_abs.w` then `:45` `texkill` on a screen-space stipple mask
  (`gta_treesPS1.asm` header: "fixed pop-in/added stippled transparency + stipple mask +
  alpha threshold + added alpha multiplier"). RAGE uses stippled alpha-test rather than
  a straight ALPHAREF override; the tree lighting and wind constants are per-shader
  (`globalScalars`, `gDayNightEffects`, `colorize`).
- **Building surface detail:** `gta_parallax/gta_parallaxPS1.asm` samples
  `TextureSampler s0` + `BumpSampler s1` + `gShadowZSamplerDir s15`: RAGE IV does
  parallax mapping with shadow receive. `gta_terrain_va_2lyr/gta_terrain_va_2lyrPS1.asm`
  samples `TextureSampler_layer0` (layered terrain material variants exist for 2/3/4 layers).
- **Wet roads:** no wet-road constant is visible in the GTA IV building shader asm;
  it is likely a global/timecycle effect, but this is **[U]**. GTA V material profiles
  and wet-road response are **[U]**.

### Verdict: DIFFERENT-APPROACH

Our per-texture profile table with wetness is a different mechanism from RAGE's
per-effect material variants; our tree alpha is an ALPHAREF/profile override where RAGE
uses stipple + texkill.

**Recommendation:** keep the profile table. The highest-value verified port is
height-map parallax in the building PS (RAGE does it, we do not), followed by a
GTA V-capture check of the wetness curve. Tree alpha stipple is a visual-style choice,
not a parity gap.

---

## 4. Water (parallax, foam, caustics, refraction, reflection)

### What our code does **[V-PROJ]**

| Feature | Where |
|---|---|
| Water draw hook (takes over `CWaterLevel::RenderAndEmptyRenderBuffer`) | `src/core/main.cpp:3051-3102` |
| Water state setup / restore (constants, textures, tiers) | `src/render/waterPipe.cpp:1984` (`waterPipe_setRenderState`), `:2181` (`waterPipe_restoreRenderState`) |
| Style selection (Xbox/IV/V entry points) | `src/render/waterPipe.cpp:49-59`; shader entries `shaders/ps/Water_Parallax.hlsl:1583-1585` (`main_xbox`, `main_iv`, `main_v`) |
| Quality tiers 0-3 (refraction/depth copy, foam, shore only at 2+) | `src/render/waterPipe.cpp:15-21`, `:2017-2051` |
| Scene colour + depth copies for refraction | `src/render/waterPipe.cpp:503` (`EnsureSceneTexture`), `:530` (`EnsureDepthTexture`), `:547` (`CopySceneToTexture`) |
| Refraction UV + validity gate (`cannotRefract` port) | `shaders/ps/Water_Parallax.hlsl:659-676`, `:1105-1119` |
| Foam texture bake (RAGE foam mask .r, caustic web .gb) | `src/render/waterPipe.cpp:733-873` (`EnsureFoamTex` `:760`) |
| Caustics (CryEngine WaterCaustics port) | `shaders/ps/Water_Parallax.hlsl:691-699`, `:1057-1062` |
| Reflection (timecycle sky tint + analytic sun glint, no planar capture) | `shaders/ps/Water_Parallax.hlsl:472-506` (`SkyReflection`); tint upload `src/render/waterPipe.cpp:1609-1620` |
| Fresnel split composite (reflection + refraction both live) | `shaders/ps/Water_Parallax.hlsl:313-348`, `:605-655` |
| Water profile constants c1-c22 | `src/render/waterPipe.cpp:1743-1861` |

Our water never displaces the plane: waves are shading-only (`waterPipe.cpp:23-24`),
and the file name `Water_Parallax` is legacy — `grep -i parallax` finds only the file
header, there is **no height-map parallax offset**; the UV offset is depth-based
screen-space refraction (`Water_Parallax.hlsl:1105-1119`).

### What RAGE does differently **[V-IV]**

`water/waterPS1.asm` header declares `SurfaceTextureSampler`, `DepthBufferSampler`,
`ReflectTextureSampler`, `waterColour`, `bottomSkyColour`, `waterReflectionScale`,
`viewProj`:

- **Height-map parallax:** `waterPS1.asm:46-61` samples `s0` (surface), takes `.zw`
  (height), scales by depth and offsets the sample UVs before the second tap.
- **Real refraction:** `:84` samples `DepthBufferSampler s2` and uses scene depth to
  drive the offset/attenuation.
- **Planar reflection:** `:86` `texldl r2, r2, s1` samples a rendered reflection
  texture, scaled by `waterReflectionScale`.
- `waterPS2.asm:1` summary: "improved cascaded shadows + fixed water shadows + fixed
  shore outlines + improved water transparency + improved foam texture + fixed offset
  reflections…" — RAGE IV water has foam texture, shore outlines, shadow receive and
  planar reflections. Its header also declares `gShadowMatrix`/`gDirectionalColour`.
- No caustics parameters appear in the GTA IV water asm.

GTA V water (tessellation, depth-based refraction, caustics) is **[U]**.

### Verdict: DIFFERENT-APPROACH

Sub-verdicts: reflection → **RAGE-BETTER** (planar capture vs our sky tint only);
parallax → **RAGE-BETTER** (height-map offset vs none); foam/caustics → **OURS-BETTER**
on the GTA IV evidence (RAGE IV has a foam texture but no caustic path in this dump).
GTA V comparison remains unverified.

**Recommendation:** add a planar water reflection capture and a height-map parallax tap
to `Water_Parallax.hlsl`; keep the caustic/foam tile. Both are self-contained in
`waterPipe.cpp` + the water PS.

---

## 5. Shadows (stencil, contract)

### What our code does **[V-PROJ]**

| Feature | Where |
|---|---|
| Stencil pass trampoline at `0x7113B0`, extended state save/restore | `src/render/shadowContract.cpp:191-262` (hook `:210-229`, install `:231-262`) |
| Shadow state contract around `CShadows::RenderStaticShadows` / `RenderStoredShadows` | `src/render/shadowContract.cpp:156-189`; `SP_ShadowDecal` profile `src/render/statecontract.cpp:189-207` |
| Stencil/ped shadow quality toggles | `src/skygfx.h:303-304`; hooks `src/core/main.cpp:5418-5420`; `src/core/main.cpp:1481-1500` |
| Contract default OFF | `src/core/main.cpp:4278-4280` |
| Static z-offset/z-hack shadow fix | `src/core/main.cpp:5481-5511` |

SA draws stencil shadow volumes and projected decals; our "contract" is render-state
hygiene around those passes, not a shadow algorithm. Full detail:
`docs/reports/rage-shadow-model.md` §2.

### What RAGE does differently **[V-IV]**

RAGE uses **cascaded shadow maps**, not stencil volumes. Verified in
`docs/reports/rage-shadow-model.md` §1 against `cascadeGen*`, `cascadeConvert*`,
`shadowZ/shadowZVS0.asm`, `gta_defaultPS1.asm:173-215` (4-cascade atlas mask/blend),
`:226-333` (16-tap Vogel PCF), and `snippets/Contact_Hardening_Shadows.asm` (PCSS).
The `shadowSmartBlit` effect also exists for atlas seams. GTA V keeps the CSM family
but its cascade count/splits are **[U]**.

### Verdict: RAGE-BETTER

Our path is a state-hygiene layer on the 2004 stencil algorithm; RAGE's is depth-map
based with PCF/PCSS, bias and cascades.

**Recommendation:** do not grow the stencil path. The next real step is a single-cascade
sun shadow map for building geometry (the depth prepass already proves we can render our
own `R32F` depth target from the building callback), then PCF; see
`rage-shadow-model.md` §3-§4 for feasibility under SM3.0.

---

## 6. PostFX (SMAA, tonemap, grain, CA, DOF/bloom)

### What our code does **[V-PROJ]**

| Feature | Where |
|---|---|
| PostFX chain orchestration | `src/render/postfx.cpp:7715` (`DrawPipeChain`); pre-tonemap group `:5124-5138` |
| SMAA (edge detect → blend weight → neighbourhood, temporal history) | `src/render/postfx.cpp:8333` (`CPostEffects::DrawSMAA`), edge helper `:8207`; shaders `shaders/ps/SMAA_*.hlsl`; temporal framework `src/render/temporal.cpp:1-8` |
| Unified tonemap (Hable/Uncharted2 filmic + sRGB encode + adaptive exposure) | `src/render/postfx.cpp:2404-2444`, constants `:2743-2772`, LUT operator branch `:2796-2808` |
| Chromatic aberration | `src/render/postfx.cpp:4623-4654` |
| Film grain (new FX pass) | `src/render/postfx.cpp:4658-4690`; legacy `CPostEffects::Grain_PS2` `:3162-3206` |
| DOF (CoC → bokeh → tent → combine) | `src/render/postfx.cpp:4459-4529` |
| Bloom (extract → downsample pyramid → upsample → composite) | `src/render/postfx.cpp:4539-4620` |
| FXAA3 late-AA slot (SMAA wins when both on) | `src/render/postfx.cpp:4695`, `:5388-5394` |
| SSAO | `src/render/postfx.cpp:6522` (`DrawSSAO_Overhaul`) |
| SMAA in the final chain | `src/render/postfx.cpp:5383` |

Correction to the brief: DOF and bloom are **not stubs**. They are full pass chains,
but default-off (`src/core/main.cpp:4302`, `:4315`; presets `src/core/presets.cpp:272-273`),
as are grain (`:4331`), CA (`:4334`) and SMAA (`:207`).

### What RAGE does differently **[V-IV]**

GTA IV `rage_postfx` (28 PS) contains the same family: scalable bloom
(`rage_postfxPS6-8.asm`, "Ported XBOX bloom blur/booster", "Scalable bloom"), DOF
(`rage_postfxPS9-10.asm`, `DofBlurWeight`, `dofBlur`), auto exposure
(`rage_postfxPS4-5.asm`, `AdapLumSampler`), motion blur
(`motionBlurMatrix`, `gDirectionalMotionBlurLength`), tonemapping and noise
(`rage_postfxPS26.asm` summary: "moved DOF and stipple filter to dedicated passes +
added tone mapping + bloom threshold toggle + fixed motion blur mask"), and a jittered
TAA-ish composite (`JitterSampler`). RAGE IV does not ship SMAA in this dump.

GTA V's exact AA (FXAA/TAA/MSAA mix) and postfx stack are **[U]**.

### Verdict: PARITY

Both sides have DOF, bloom, tonemap, auto-exposure and colour grading; we have SMAA and
FXAA3, RAGE IV has jitter/motion blur. Ours are optional passes, RAGE's are wired into
its deferred pipeline.

**Recommendation:** no port needed. Decide whether DOF/bloom should ship on by default
(they are the only "missing" postfx in a default install); consider a motion-blur pass
only if GTA V parity actually requires it.

---

## 7. Timecycle lighting

### What our code does **[V-PROJ]**

| Feature | Where |
|---|---|
| Multi-timecyc system (23 weathers × 8 slots = 184 entries) | `src/core/weather.cpp:12-51` (`TimecycEntry` `:19-40`, sets `:47-48`) |
| Per-frame application into `m_CurrentColours` | `src/core/weather.cpp:434` (`Weather_Update`), called from `src/core/main.cpp:1958` |
| Interpolation between slots | `src/core/weather.cpp:330-344`, slot search `:470-476` |
| Dir (sun) column repair + live directional light push | `src/core/weather.cpp:362-386` (`Weather_SyncDirectionalLight`), `:395-432` (`Weather_ApplyDirColumn`) |
| Sun config multipliers | `src/core/weather.cpp:294-328` (`Weather_ApplySunConfig`), called `src/core/main.cpp:1963` |
| Ambient shown to PBR pipes | `src/core/main.cpp:1025-1038` (comment: shared with building/vehicle `GetTimecycleAmbientPBR()`) |

### What RAGE does differently **[V-IV]/[U]**

RAGE feeds a timecycle-driven constant bank into its shaders (e.g. `waterColour`,
`bottomSkyColour`, `gDirectionalColour`, `gLightAmbient0/1` in the GTA IV asm headers).
No timecycle data or code exists in `E:/SDKs`, so the internal model (modifiers,
interpolation, exposure) is **[U]** for GTA V. Our system replaces SA's 8-slot table
with a second 184-entry set (`weathers2.dat`) and patches the Dir column the game never
stores.

### Verdict: DIFFERENT-APPROACH

We are overriding a fixed 184-entry table; RAGE uses a parameterised timecycle with
modifiers. Neither side can be compared honestly without GTA V source.

**Recommendation:** keep. If a port lane wants RAGE-style timecycle control, it needs a
GTA V parameter list first; do not restructure `weather.cpp` on guesses.

---

## 8. Particles

### What our code does **[V-PROJ]**

| Feature | Where |
|---|---|
| Module status: phase 1, inert, no hooks, no shader, nothing drawn | `src/render/particles_gpu.cpp:1-27` (explicit at `:6-7`) |
| Wake-vertex sampling + spawn budget | `src/render/particles_gpu.cpp:218-297` |
| Age/expire/kinematics flush | `src/render/particles_gpu.cpp:300-347` |
| Render body | absent — `BACKPORT-TODO` at `src/render/particles_gpu.cpp:349-351` |
| Call sites | none: `GPUParticles_*` appears only in its own `.cpp/.h` (grep of `src/`) |

### What RAGE does differently **[V-IV]**

GTA IV RAGE has a full GPU particle system: `gpuptfx_update`, `gpuptfx_simplerender`,
and material variants `gta_rmptfx_gpurender`, `gta_rmptfx_litsprite`, `gta_rmptfx_mesh`,
`gta_rmptfx_raindrops` (all present with real asm). GTA V's VFX/ptfx is a later
generation **[U]**.

### Verdict: RAGE-BETTER

Ours simulates a ring pool but draws nothing and is not called anywhere.

**Recommendation:** finish phase 2 in `particles_gpu.cpp` (WakeParticlePS quad batch,
texture harvest from `effectsPC.txd`, state capture/restore) and wire the wake-flush
call site; until then this area must not be reported as implemented.

---

## 9. Cross-cutting notes for the port lanes

1. **No GTA V source exists locally.** Any lane claiming "RAGE does X" for GTA V must
   carry a capture or mark itself **[U]**. GTA IV FusionShaders is the only executable
   RAGE evidence.
2. **Registers are the scarce resource.** The PBR PS already uses c112-c116 for building
   materials and c22-c23 for the PBR tuple (`building_materials.h:10-14`,
   `buildingPipe.cpp:2435-2446`); any RAGE constant port must fit the same budget
   (`docs/plans/dx9-sm30-limits.md`).
3. **State ownership.** Water (scene/depth copies), shadows (stencil block) and SMAA
   (raw geometry state) all save/restore across the RW cache/driver/device layers; new
   passes must use the same contract (`src/render/statecontract.cpp`,
   `src/render/postfx.cpp:535-559`).
4. **Defaults matter.** DOF, bloom, CA, grain, SMAA and the shadow contract all default
   off; a parity claim should state whether it is about capability or shipped default.
