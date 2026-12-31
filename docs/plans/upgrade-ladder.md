# Upgrade Ladder — CryEngine → Atom → RAGE

Program: a layered, source-driven upgrade of skygfx_plus. Status: PLANNING (this
document lands no code). Scope of this file: the ladder, ordering rules and milestone
gates.

Source material: the 37 survey reports in `docs/reports/` (`cryengine-*.md`,
`atom-*.md`, `rage-*.md`). Report anchors below drop the `.md`:
`cryengine-lighting §5 #1` = `docs/reports/cryengine-lighting.md`, section 5, ranked
item 1. Every row is a claim already made in a report; this document only sequences
them.

---

## 1. Doctrine

We are upgrading our codebase by following three references in a fixed order, from the
one closest to our constraints to the one furthest from it.

1. **CryEngine first.** CE is the oldest and the only reference that is D3D9-native
   end to end: CE1 shipped on D3D9, and the CE 3.8-era fork on disk still has a
   `RenderDll/XRenderD3D9` path (`cryengine-version-deltas §0`). Its shaders and state
   handling were written for the same fixed-function + SM3.0 world we live in, so its
   ports are the cheapest and the least likely to need a downgrade.
2. **Atom second.** Atom is D3D11/D12-first and modern: it gives us *organization*,
   not implementation. Pass graphs, attachment descriptors, transient-resource
   lifetimes, PSO-like state objects, shader-library taxonomy and quality tiers are
   all CPU-side ideas that survive translation to D3D9 (`atom-02-rpi §5`,
   `atom-03-rhi §6`, `atom-11-shaderlib §4`). What we take is structure and a few
   BRDF corrections, never its architecture.
3. **RAGE last.** RAGE is the top layer: the closest *content* (vehicles, peds, sky,
   water, tonemap, shadow architecture) and the only reference whose subject is a GTA
   game. It assumes SM4+/deferred, so its ports land as full-screen passes and small
   shader changes on top of the D3D9 foundation the first two layers build.

| Layer | What it gives that the others do not |
|---|---|
| CryEngine | D3D9-native state/pass discipline and math written for shader models we actually have. |
| Atom | Modern pass/resource/lifetime organization, shader-library taxonomy and quality tiers — structure, not looks. |
| RAGE | Game-specific behaviour (vehicle shading, lighting, tonemap, shadows, water, sky) that matches SA's content best. |

Working rule: **read CE for how to do it in D3D9, Atom for how to organize it, RAGE
for what the result should look like.**

### Ladder vocabulary

| Verdict | Meaning |
|---|---|
| `PORT` | Adopt; SM3.0/D3D9-feasible as described in the report. |
| `MERGE → ID` | The same work appears in another layer's report; the row with that ID owns it. Not duplicated. |
| `LATER` | Adopt after a prerequisite or in the low-value tail; outside the current milestones. |
| `BLOCKED` | Feasible but needs a data or depth source we do not have yet. |
| `KEEP` | Already implemented or already matching the reference; do not re-port. |
| `REF` | Read-only reference; no code change. |
| `SKIP` | Do not port. Reasons are consolidated once in §3.3. |

Effort is normalized across reports that each use their own scale: `XS` ≤ 1 day,
`S` 1–3 days, `M` 3–10 days, `L` 10–20 days, `XL` > 20 days. Exact day counts quoted
by a report are preserved where they matter.

---

## 2. Layers

Rows carry a milestone tag (`U0`–`U4`, §4). Each table lists the items its layer
**owns**; merged items appear once, at the owner, and are named in the "merged into"
note under each table. IDs are stable handles for lanes and commits.

### 2.1 CryEngine layer (`cryengine-*.md`)

| ID | Item | Report anchor | Verdict | Effort | Target file |
|---|---|---|---|---|---|
| CE-01 | U0 · State-block restore primitive; canonical reset after device reset; pass-boundary receipts | cryengine-d3d9-renderer §3 P1/P9/P10 | PORT | M | `src/render/statecontract.{h,cpp}`, `src/render/postfx.cpp` |
| CE-02 | U0 · RT push/pop stack + fullscreen input-dirty gate | cryengine-d3d9-renderer §3 P2/P7 | PORT | M | `src/render/pipelinecommon.cpp`, `src/render/postfx.cpp` |
| CE-03 | U0 · Ordered pass table (technique enum) driving `ColourFilter_switch` | cryengine-d3d9-renderer §3 P3; cryengine-shader-system §9 #5 | PORT | M | new `src/render/postfx_passes.h`, `src/render/postfx.cpp` |
| CE-04 | U0 · Resource registry with deferred release | cryengine-d3d9-renderer §3 P5 | PORT | M | `src/render/postfx.cpp` |
| CE-05 | U0 · One state chokepoint incl. `SetTexture`/`SetSamplerState` | cryengine-d3d9-renderer §3 P6 | PORT | M | `src/render/pipelinecommon.cpp` |
| CE-06 | U0 · Shader variant key + single constant-upload path | cryengine-d3d9-renderer §3 P8 | PORT | L | `src/render/pipelinecommon.cpp`, `src/skygfx.h` |
| CE-07 | U0 · Named register map shared by HLSL and C++ | cryengine-shader-system §9 #1 | PORT | S | new `shaders/include/Registers.h` |
| CE-08 | U0 · Quality tiers as data + fxc instruction budget | cryengine-shader-system §9 #6 | PORT | M | `tools/fast_build.py`, new `shaders/include/quality.hlsli` |
| CE-09 | U1 · Declarative parameter schema + unified profile-override model | cryengine-shader-system §9 #2/#3 | PORT | M | `src/render/waterPipe.{h,cpp}`, `src/core/main.cpp`, `src/core/debugmenu_ui.cpp` |
| CE-10 | U1 · Init-time CSO precache (no `makePS` from a draw path) | cryengine-shader-system §9 #7 | PORT | S | `src/render/pipelinecommon.cpp` |
| CE-11 | · Permutation-bit hybrid + texture-dependency-driven flags | cryengine-shader-system §9 #4/#8 | LATER | L | `tools/fast_build.py`, `src/render/pipelinecommon.cpp` |
| CE-12 | U1 · AA subpixel history rejection + post-TAA unsharp mask | cryengine-antialiasing §5 #1/#3 | PORT | XS | `shaders/ps/SMAA_Temporal.hlsl` |
| CE-13 | U1 · AA hi/lo-frequency adaptive history length | cryengine-antialiasing §5 #2 | PORT | S | `shaders/ps/SMAA_Temporal.hlsl` |
| CE-14 | U1 · AA ray/AABB history clip | cryengine-antialiasing §5 #4 | PORT | M | `shaders/include/TemporalCommon.hlsli` |
| CE-15 | · AA stencil culling + FXAA 3.9-quality variant + debug zoom | cryengine-antialiasing §5 #5–#7 | LATER | M | `src/render/postfx.cpp`, `shaders/ps/FXAA3.hlsl`, `src/core/debugmenu_ui.cpp` |
| CE-16 | U1 · SSS three-channel two-Gaussian profile + depth-scaled radius | cryengine-characters §5 #1/#2 | PORT | S | `shaders/ps/SSS_Blur.hlsl`, `src/entities/chars.cpp` |
| CE-17 | U1 · Per-pixel skin mask gating SSS strength/profile | cryengine-characters §5 #3 | PORT | M | `src/entities/chars.cpp`, `shaders/ps/SSS_Blur.hlsl` |
| CE-18 | U1 · Thin translucency BRDF | cryengine-characters §5 #4 | PORT | M | `shaders/ps/SkinSSS.hlsl` |
| CE-19 | U1 · Hair two-lobe + soft intersection + coverage alpha | cryengine-characters §5 #6/#7 | PORT | M | `shaders/ps/HairEnhance.hlsl` |
| CE-20 | · Eye shader, sorted hair passes, skin material masks | cryengine-characters §5 #5/#8/#9 | LATER | L | new `shaders/ps/Eye.hlsl`, `src/entities/chars.cpp` |
| CE-21 | U1 · Physical point attenuation + spot cone | cryengine-lighting §5 #1 | PORT | S | `shaders/include/gta5/RageLighting.hlsl`, `shaders/ps/VehiclePBR_Modern.hlsl` |
| CE-22 | U1 · Specular occlusion | cryengine-lighting §5 #2 | PORT | S | `shaders/ps/VehiclePBR_Modern.hlsl` |
| CE-23 | U1 · Area-light sun (sphere representative point) | cryengine-lighting §5 #4 | PORT | M | `shaders/ps/VehiclePBR_Modern.hlsl` |
| CE-24 | · Oren-Nayar diffuse option | cryengine-lighting §5 #6 | LATER | S | `shaders/ps/VehiclePBR_Modern.hlsl` |
| CE-25 | U1 · Material class stored on `TexInfo`, classified at load | cryengine-materials §6 #1 | PORT | M | `src/skygfx.h`, `src/extras/brdfLibrary.h`, `src/render/building_materials.h` |
| CE-26 | U1 · Surface type resolved once per material, passed as int | cryengine-materials §6 #2 | PORT | S | `src/extras/brdfLibrary.h` |
| CE-27 | U1 · Make `c112-c116` honest (consumer or gated upload) | cryengine-materials §6 #3 | PORT | S | `src/render/pipelinecommon.cpp` |
| CE-28 | · Gameplay surface vs visual BRDF split | cryengine-materials §6 #4 | LATER | M | `src/extras/brdfLibrary.h` |
| CE-29 | U1 · Premultiply additive sprites | cryengine-particles-vfx §5 #1 | PORT | S | `src/render/coronaShield.cpp`, `src/core/main.cpp` |
| CE-30 | U1 · Corona depth contract (ZTEST on, LESS-EQUAL, ZWRITE off) | cryengine-particles-vfx §5 #2 | PORT | S | `src/render/coronaShield.cpp` |
| CE-31 | U1 · Screen-fill opacity budget | cryengine-particles-vfx §5 #3 | PORT | S | `src/core/main.cpp` |
| CE-32 | U1 · Per-sprite light-volume accumulation | cryengine-particles-vfx §5 #4 | PORT | M | `src/core/main.cpp` |
| CE-33 | U1 · Corona shaping (cone fade, off-screen skip, z-bias) | cryengine-particles-vfx §5 #5 | PORT | M | `src/core/main.cpp`, `src/render/coronaShield.cpp` |
| CE-34 | U1 · Shader-driven sprite alpha clip | cryengine-particles-vfx §5 #6 | PORT | M | `src/render/spriteFlushShield.cpp`, new `shaders/ps/SpriteAlphaClip.hlsl`, `resources/Resource.rc` |
| CE-35 | U1 · Triangular output dither | cryengine-postfx §5 #1 | PORT | XS | `shaders/ps/TonemapPass.hlsl` |
| CE-36 | U1 · Log-luminance measure + NaN/Inf guards | cryengine-postfx §5 #2 | PORT | XS | `shaders/ps/LuminanceReduce.hlsl`, `shaders/ps/LuminanceAdapt.hlsl` |
| CE-37 | U1 · Analytic height-fog integral + sun lobe | cryengine-postfx §5 #3; cryengine-prior-knowledge §1.4 A | PORT | S | `shaders/ps/HeightFog.hlsl` |
| CE-38 | U1 · Sun-shaft mask + two-pass blur | cryengine-postfx §5 #5 | PORT | S | `shaders/ps/GodRays.hlsl` |
| CE-39 | U1 · One-owner grading stage (chart or parametric) | cryengine-postfx §5 #6 | PORT | M | `shaders/ps/TonemapPass.hlsl`, `src/render/postfx.cpp` |
| CE-40 | · Bloom dual-Gaussian energy mix | cryengine-postfx §5 #9 | LATER | XS | `shaders/ps/BloomPyramid.hlsl` |
| CE-41 | U1 · Shadow state contract enable/stabilise | cryengine-shadows §4 Stage 0 #1 | PORT | S | `src/render/shadowContract.cpp`, `src/core/main.cpp` |
| CE-42 | U1 · Runtime bias model for the stencil path | cryengine-shadows §4 Stage 0 #2 | PORT | S | `src/render/shadowContract.cpp`, `src/core/main.cpp` |
| CE-43 | U1 · Quarter-res depth prepass for all opaque pipes | cryengine-shadows §4 Stage 1 #3 | PORT | M | `src/render/depthPrepass.cpp`, `src/render/vehiclePipe.cpp`, `src/render/buildingPipe.cpp` |
| CE-44 | U4 · Screen-space contact shadows from prepass depth | cryengine-shadows §4 Stage 1 #4 | PORT | M | `src/render/postfx.cpp`, `shaders/ps/SSAO.hlsl` |
| CE-45 | U1 · Wind soft clamp + distance attenuation | cryengine-vegetation-terrain §4 #6 | PORT | S | `src/render/motion_fx.cpp` |
| CE-46 | U1 · Vegetation bundle: tree bend stiffness, height-blended splat, grass sway, leaf translucency, terrain detail normal, macro tint, tree cutout supersampling | cryengine-vegetation-terrain §4 #1–#5/#7/#9 | PORT | M | `shaders/vs/ps2BuildingWindVS.hlsl`, `shaders/buildingPipePS.hlsl`, `src/render/PC_GrassRenderer.cpp`, `shaders/ps/TreeAlpha.hlsl` |
| CE-47 | · 3-4 layer terrain with per-layer projection | cryengine-vegetation-terrain §4 #8 | LATER | M | `shaders/buildingPipePS.hlsl` |
| CE-48 | U1 · Water foam cohesion + crest terms | cryengine-water Ranked #1 | PORT | S | `shaders/ps/Water_Parallax.hlsl` |
| CE-49 | U1 · Water gloss-map breakup | cryengine-water Ranked #2 | PORT | S | `shaders/ps/Water_Parallax.hlsl` |
| CE-50 | U1 · Water dielectric Fresnel (IOR 1.33) | cryengine-water Ranked #3 | PORT | S | `shaders/ps/Water_Parallax.hlsl` |
| CE-51 | U1 · Water chromatic refraction | cryengine-water Ranked #4 | PORT | S | `shaders/ps/Water_Parallax.hlsl` |
| CE-52 | U1 · Water parallax-corrected detail normals | cryengine-water Ranked #5 | PORT | M | `shaders/ps/Water_Parallax.hlsl` |
| CE-53 | U1 · Underwater fog in-scatter | cryengine-water Ranked #7 | PORT | S | `shaders/ps/Water_Parallax.hlsl` |
| CE-54 | U1 · Caustics through the refracted scene sample | cryengine-water Ranked #8; cryengine-prior-knowledge §1.4 B | PORT | M | `shaders/ps/Water_Parallax.hlsl` |
| CE-55 | U4 · SSR-lite water reflection | cryengine-water Ranked #9 | PORT | L | `shaders/ps/Water_Parallax.hlsl` |
| CE-56 | U4 · Planar water reflection RT | cryengine-water Ranked #12 | PORT | L | `src/render/waterPipe.cpp`, `src/render/mirrorPass.cpp` |
| CE-57 | · Flow-map UV warp | cryengine-water Ranked #6 | BLOCKED | M | no flow data in `water.dat` |
| CE-58 | · Rain / interaction ripples | cryengine-water Ranked #11 | LATER | M | `shaders/ps/Water_Parallax.hlsl` |
| CE-59 | U1 · Motion blur before tone mapping | cryengine-d3d9-renderer §3 P4 | PORT | S | `src/render/postfx.cpp` |
| CE-60 | · Soft-particle depth fade | cryengine-particles-vfx §5 #7 | BLOCKED | L | needs a depth source (see CE-43) |
| CE-61 | · Shader source dependency hash | cryengine-shader-system §9 #9 | KEEP | — | `tools/fast_build.py` |

Merged into this table (their rows live here, not in their own layer):
`atom-03-rhi` #2 (deferred release → CE-04), #3 (state blocks → CE-01), #6
(descriptor hash → CE-06); `atom-06-materials` #5 (SSS weights → CE-16), #7
(Marschner R → CE-19); `atom-08-perf` #1/#3/#4 (state hash, variant key, draw
packets → CE-06); `atom-10-idea-pass` #2/#24 (variant key, SRG split → CE-06), #10
(attenuation → CE-21), #22 (water parallax → CE-52), #25 (surface type → CE-26);
`atom-11-shaderlib` #3 (quality layer → CE-08); `rage-source-lighting` #4–5
(point/spot attenuation → CE-21); `rage-source-water` #1 (Fresnel → CE-50), #8
(chromatic refraction → CE-51); `rage-parity-matrix` water (height-map parallax →
CE-52); `rage-peds-vfx` #1 (premultiply → CE-29), #3 (shaping → CE-33), #4 (skin
mask → CE-17), #5/#12 (hair → CE-19); `rage-vegetation-terrain` #1–#7 (vegetation →
CE-46); `rage-shadow-model` #1–#3 (contract/bias/prepass → CE-41/CE-42/CE-43);
`cryengine-prior-knowledge` §1.4 A/B (→ CE-37/CE-54).

`cryengine-source-inventory` and `cryengine-version-deltas` are `REF`: they establish
which CE tree is authoritative (`FarCry-CE1` for CE1, the `CRYENGINE-5` copy for the
CE 3.8-era fork), that the tree labels do not match the disk, and that "100% Crysis 1
coverage" is not achievable from what is installed.

#### Status notes (appended)

- [DONE 2026-12-21] CE-08 quality tiers as data - `shaders/include/quality.hlsli` created: `SKYGFX_QUALITY` tiers (LOW/MEDIUM/HIGH/ULTRA) + the `SFX_*` feature table; the `SFX_LIGHT_*` block is now owned here too (`RageLighting.hlsl` keeps only the compatibility aliases).
- [DONE 2026-12-21] CE-16 SSS profile - `SSS_Blur.hlsl` (and `Water_Parallax.hlsl`, SSS crest) gated on `SFX_SSS`: `SSS_Blur` 341 → 93 instructions at LOW with 38 → 6 `texld`.
- [DONE 2026-12-21] `TonemapPass.hlsl` CE sRGB encode - exact CE sRGB encode adopted, +3 slots, max error 5.548/255 → 0.
- [DONE 2026-12-22] UN4 material classification - one TAC decider in `texalpha.{h,cpp}` replaces the three copied texel-alpha readers (`texalpha.h:5-15`; callers `buildingPipe.cpp:10`, `vehicle_state.h:3`, `treeWind.cpp:20`); the shared ordered name table (`g_brdfNameRules`, `brdfLibrary.h:661`) is now reached through one vehicle adapter (`veh_shaders.cpp:327` → `ClassifyVehicleSurface`); `MaterialRecord` (`skygfx.h:1185`) is the PRIMARY cache behind `GetSurfaceTypeFromMaterial` (`brdfLibrary.h:878`, lookup `TexDbGetMaterialRecord` `texdb.cpp:915`), with the old memo kept as the fallback. Lane result: 69% record hit among named entries, 0 verdict diffs. `TexInfo::alphamode` is gone (`skygfx.h:1202` keeps only the `RS_TEXDB_TXT` comment); `building_materials.h` is archived (`building_materials.h:2`). Spec: `material-classification-unified` §3.4, §4 phases 1-3/5.
- [DONE 2026-12-22] UN6 M1/M2 building variants - `BuildingVariantDesc s_bldVariants[]` with the `BldVariantCaps` mask and `bldCurrentVariant()` (`buildingPipe.cpp:1957-2012`); M2 makes the `selectPS` env branch caps-driven (`buildingPipe.cpp:1736-1746`, `:2012`); `[BldCaps]`/`[BldVariant]` are the table's receipts (`buildingPipe.cpp:2020-2047`). Identity gate per variant: `building-variants-unified` §6 M1/M2. Lane result: identity-proven for all 5 variants (PS2/IV/Xbox/sphere/PBR).
- [DONE 2026-12-22] CE-03 colour-filter descriptor table - `ColourFilterDesc { id, name, psName, pass }` plus `s_colourFilterDescs[]`, one row per `COLORFILTER_*` id with a compile-time coverage `static_assert` (`postfx.cpp:6007-6087`), resolved once per dispatch by `FindColourFilterDesc` (`postfx.cpp:6484`) and self-checked by `ColourFilterDescTableOK` (`postfx.cpp:6101`). This is the `FilterProfile` shape recommended by `variant-inventory` §4 (ranked plan #4).
- [DONE 2026-12-22] CE-09 preset groups on `PresetChoice` - one generic preset adapter (`debugmenu_ui.cpp:1489-1602`: slot count, capture, restore, edit-flips-to-Custom, re-sync) now backs four groups: reflection (`s_reflChoice`), radiosity (`s_radChoice`), IV (`s_ivChoice`) and water (`s_waterChoice`) (`debugmenu_ui.cpp:1648`, `:1872`, `:2026`, `:2178`). `PresetProfile` is the existing pattern named in `variant-inventory` (intro).
- [DONE 2026-12-22] CE-05/CE-06 `pipelinecommon.cpp` split into role TUs - the shared pipeline code now lives in `pipeline_ambient.cpp` (510 lines), `pipeline_ibl.cpp` (47), `pipeline_lights.cpp` (156), `pipeline_shaders.cpp` (321), `pipeline_state.cpp` (1445) and `pipeline_transform.cpp` (444) (+ `pipeline_veg.h`); `pipelinecommon.cpp` is down to 156 lines (`pipeBindNoise` and includes, `pipelinecommon.cpp:1-30`). The TU layout is what `iv-mode-audit` touches (`iv-mode-audit.md:25-26`) and what the crash lanes read (`pipeline_ambient.cpp`/`pipeline_transform.cpp`, `crashbatch-1.md:43`, `:71`).
- [DONE 2026-12-22] Vehicle pipe split - shared infrastructure lives in `vehicle_state.cpp` (state, TAC alpha, blend map, dedupe), `vehicle_env.cpp` (env matrix, `ReflectionProfile`), `vehicle_specular.cpp` and `vehicle_glass.cpp`, leaving `vehiclePipe.cpp` the callbacks and dispatch (`variant-inventory` §1).
- [DONE 2026-12-22] Interior shadows module - `src/render/interior_shadows.{h,cpp}` owns the interior sun bracket (`InteriorShadows_FrameEnter/Leave`, called from `main.cpp:2094`/`:3075` per `interior_shadows.h:74-75`); `shadows-module-design.md` keeps it a module ("`interiorShadows.cpp` - stays a module", line 341) and `interior-shadows.md` documents the behaviour (all 16 `m_VectorToSun` entries forced near-vertical indoors/garages, restored verbatim).

### 2.2 Atom layer (`atom-*.md`)

| ID | Item | Report anchor | Verdict | Effort | Target file |
|---|---|---|---|---|---|
| AT-01 | U0 · Declarative postfx pass list + attachment-derived ordering | atom-02-rpi §5.1 A/B | PORT | M | `src/render/postfx.cpp` |
| AT-02 | U0 · Model D3D9 hazards explicitly (RT vs sampler, depth vs INTZ) | atom-02-rpi §5.1 C | PORT | S | `src/render/postfx.cpp` |
| AT-03 | U0 · Transient RT pool keyed by (w, h, format, usage) | atom-02-rpi §5.1 D; atom-03-rhi §6 #4; atom-08-perf §2 #2 | PORT | M | new `src/render/rtPool.{h,cpp}` |
| AT-04 | U0 · Deferred build/init/remove at frame start | atom-02-rpi §5.1 E | PORT | M | `src/render/postfx.cpp` |
| AT-05 | U0 · Attachment size/format inheritance | atom-02-rpi §5.1 F | PORT | S | `src/render/postfx.cpp` |
| AT-06 | U0 · Frame-graph pass/scope declarations for RT lifetimes | atom-03-rhi §6 #1 | PORT | M | `src/render/postfx.cpp`, `src/render/depthPrepass.cpp` |
| AT-07 | U0 · Occlusion + GPU timestamp queries | atom-08-perf §2 #5 | PORT | S | `src/render/postfx.cpp`, new query helper |
| AT-08 | U0 · Split `PBR_Common.hlsl` into `.hlsli` libraries | atom-11-shaderlib §4.1 | PORT | S | `shaders/include/{microfacet,env,noise_cloud,rage_helpers}.hlsli` |
| AT-09 | U0 · Include taxonomy and include order | atom-11-shaderlib §4.2 | PORT | S | `shaders/include/*` |
| AT-10 | U0 · Section index + contract comments in big includes | atom-11-shaderlib §4.4 | PORT | XS | `shaders/include/PBR_Common.hlsl`, `shaders/include/Noise.hlsl` |
| AT-11 | U2 · Fallback connections for disabled passes | atom-02-rpi §5.1 G | PORT | S | `src/render/postfx.cpp` |
| AT-12 | U2 · Draw-list tags + per-pass sort; hot reload; pass query API | atom-02-rpi §5.2 I/J/K | PORT | S | `src/render/postfx.cpp`, `src/core/debugmenu_ui.cpp` |
| AT-13 | U2 · Attachment usage validation (read vs write overlap) | atom-03-rhi §6 #5 | PORT | S | `src/render/postfx.cpp` |
| AT-14 | U2 · Depth-bin narrowing in the CPU light culler | atom-04-lighting §9 #1 | PORT | S | `src/render/forwardplus.cpp` |
| AT-15 | U2 · SSAO pass shape: half-res AO → depth-aware blur → upsample | atom-04-lighting §9 #4 | PORT | M | `shaders/ps/SSAO.hlsl`, `src/render/postfx.cpp` |
| AT-16 | U2 · Per-tile light index capacity 4 → 8 | atom-04-lighting §9 #6 | PORT | M | `src/render/forwardplus.cpp`, tile texture |
| AT-17 | U2 · Clearcoat energy split | atom-06-materials ranked #1 | PORT | XS | `shaders/ps/VehiclePBR_Modern.hlsl` |
| AT-18 | U2 · Burley `energyBias = 0.5*roughness` | atom-06-materials ranked #2 | PORT | XS | `shaders/ps/VehiclePBR_Modern.hlsl` |
| AT-19 | U2 · Dual-specular skin lobe | atom-06-materials ranked #3 | PORT | M | `shaders/ps/SkinSSS.hlsl` |
| AT-20 | U2 · Geometric specular AA | atom-06-materials ranked #4 | PORT | S | `shaders/include/PBR_Common.hlsl` |
| AT-21 | U2 · Sphere-light intensity normalization | atom-04-lighting §9 #2 | PORT | S | `shaders/ps/VehiclePBR_Modern.hlsl` |
| AT-22 | U2 · Analytic env-BRDF (Lazarov) for specular IBL | atom-04-lighting §9 #3 | PORT | S | `shaders/include/PBR_Common.hlsl` |
| AT-23 | U2 · BRDF LUT for IBL / multi-scatter | atom-06-materials ranked #6 | PORT | M | `shaders/include/PBR_Common.hlsl` |
| AT-24 | U2 · Two-color hemisphere ambient | atom-04-lighting §9 #5 | PORT | S | `shaders/include/PBR_Common.hlsl` |
| AT-25 | U2 · TAA variance clipping + anti-flicker weight | atom-07-postfx §4 #2 | PORT | S | `shaders/ps/SMAA_Temporal.hlsl` |
| AT-26 | U2 · Bloom per-mip separable blur + bicubic upsample | atom-07-postfx §4 #3 | PORT | S | `shaders/ps/BloomPyramid.hlsl` |
| AT-27 | U2 · White balance + shadows/midtones/highlights grading | atom-07-postfx §4 #6 | PORT | S | `shaders/ps/gradingPS.hlsl`, `src/render/postfx.cpp` |
| AT-28 | U2 · SMAA perceptual-space blending | atom-07-postfx §4 #8 | PORT | XS | `shaders/ps/SMAA_BlendNeighbor.hlsl` |
| AT-29 | U2 · Signed DOF CoC + min/max radius clamp | atom-07-postfx §4 #7 | PORT | S | `shaders/ps/DOFChain.hlsl` |
| AT-30 | U2 · Pass merging by shared target (D3D9 subpass substitute) | atom-08-perf §2 #9 | PORT | S | `src/render/postfx.cpp` |
| AT-31 | U2 · PBR Neutral tonemapper as a third operator | atom-07-postfx §4 #4 | PORT | XS | `shaders/ps/TonemapPass.hlsl` |
| AT-32 | U4 · Motion blur depth/spread weighting + tile max | atom-07-postfx §4 #10 | PORT | L | `shaders/ps/MotionBlur_Burnout.hlsl`, `src/render/postfx_temporal.cpp` |
| AT-33 | U4 · 3D LUT grading apply (offline-baked LUT) | atom-07-postfx §4 #5 | PORT | M | `shaders/ps/gradingPS.hlsl` |
| AT-34 | · View objects (postfx view + per-view constants) | atom-02-rpi §5.2 H | LATER | M | `src/render/postfx.cpp` |
| AT-35 | · AgX / ACES ODT as optional display modes | atom-07-postfx §4 #9/#11 | LATER | M | `shaders/ps/TonemapPass.hlsl` |
| AT-36 | · Sparse instance table (CPU stable handles) | atom-08-perf §2 #6 | LATER | M | entity/instance tables |

Merged into this table: `atom-03-rhi` #1 (frame-graph scope → AT-06); `atom-08-perf`
#2 (RT pool → AT-03), #5 (queries → AT-07), #9 (pass merging → AT-30); `atom-10-idea-pass`
#1/#5 (pass graph → AT-01), #4 (pool → AT-03), #7 (timestamps → AT-07), #27 (DOF
tiles → AT-29); `atom-04-lighting` #1 (depth bins → AT-14), #5 (hemisphere → AT-24),
#6 (tile capacity → AT-16); `atom-06-materials` #6 (LUT → AT-23); `atom-07-postfx`
#5 (3D LUT → AT-33), #7 (DOF → AT-29), #10 (MB → AT-32); `rage-renderer-integration`
§3.3 (depth tiles → AT-14), §3.4 (tile capacity → AT-16); `rage-megashader-helpers`
#5 (hemisphere fill → AT-24); `cryengine-lighting` #3 (EnvBRDF LUT → AT-23);
`cryengine-postfx` #7/#8 (DOF/MB → AT-29/AT-32).

Atom's own merge rank is `atom-10-idea-pass §1`: it is the cross-family ordering of
these items and is the tie-breaker when two lanes want the same week.
`atom-01-inventory` is `REF` (module layout; nothing in Atom targets D3D9/SM3.0, so no
code lifts directly).

#### Status notes (appended)

- [DONE 2026-12-21] Quality-tier adoption / `RageLighting.hlsl` - instruction-identical at the default tier: 133 instructions across 5 harness cases.
- [DONE 2026-12-21] Quality-tier adoption / `TreeAlpha.hlsl` - LOW equals the old hard clip exactly.
- [DONE 2026-12-21] Quality-tier adoption / `Water_VS.hlsl` - first Gerstner wave identical; flat identity exact.
- [DONE 2026-12-21] Quality-tier adoption / `VehiclePBR_Modern.hlsl` - all 7 entry points identical; LOW slots: main 293 vs 1032 at HIGH.
- [DONE 2026-12-21] Quality-tier adoption / `CarPaint_Reflections.hlsl` + `VehiclePaint_GTAIV.hlsl` - env/clearcoat gates; GTAIV entry 58/109/118 instructions per tier.
- [DONE 2026-12-21] Quality-tier consumer audit - `quality-tiers.md` §2 maps every `SFX_*` gate: `RageLighting` (specular/spot/cull/cloud/backlight), `TreeAlpha` (soft cutout), `Water_VS` (multi-wave), `VehiclePBR_Modern` (env/IBL + cluster lights across the 7 entry points), `SSS_Blur` + `Water_Parallax` (SSS), `CarPaint_Reflections` + `VehiclePaint_GTAIV` (env/clearcoat); `TonemapPass` exact sRGB is the CE note above. §3 still lists 6 entries off the tier system (`SkinSSS`, `ps2BuildingSSSVS`, `env.hlsli`, `VegBend`, `forwardplus.cpp` CPU side, `VehiclePBR_GTA5`'s local `GTA5_QUALITY`); §4 ranks the next migrations.

### 2.3 RAGE layer (`rage-*.md`)

| ID | Item | Report anchor | Verdict | Effort | Target file |
|---|---|---|---|---|---|
| R-01 | U3 · Filmic T1 curve + toe + white point `1/f(W)` normalization | rage-source-tonemap §5 #1–#4, §6 | PORT | M | `shaders/ps/TonemapPass.hlsl` |
| R-02 | U3 · Exposure target `2^clamp(A·lum^B+Offset+Tweak)` | rage-source-tonemap §5 #11 | PORT | S | `shaders/ps/LuminanceAdapt.hlsl`, `src/render/postfx.cpp` |
| R-03 | U3 · Grade before gamma; exact sRGB OETF; saturate after the curve | rage-source-tonemap §5 #7–#10 | PORT | S | `shaders/ps/TonemapPass.hlsl` |
| R-04 | U3 · Highlight desaturation from timecycle `Desaturate`, after tonemap | rage-source-tonemap §5 #5 | PORT | S | `shaders/ps/TonemapPass.hlsl` |
| R-05 | U3 · History-mean adaptation + min/max step clamp | rage-source-tonemap §5 #12 | PORT | S | `shaders/ps/LuminanceAdapt.hlsl`, `src/render/postfx.cpp` |
| R-06 | U3 · Gloss-driven environment mip | rage-source-vehicles §3 #1 | PORT | S | `shaders/ps/VehiclePBR_Modern.hlsl` |
| R-07 | U3 · Specular map from the second vehicle texture | rage-source-vehicles §3 #2 | PORT | M | `shaders/ps/VehiclePBR_Modern.hlsl`, `src/render/vehiclePipe.cpp` |
| R-08 | U3 · Dirt layer with specular kill + wetness response | rage-source-vehicles §3 #3/#10 | PORT | M | `shaders/ps/VehiclePBR_Modern.hlsl` |
| R-09 | U3 · View-dependent paint ramp | rage-source-vehicles §3 #4 | PORT | M | `shaders/ps/VehiclePBR_Modern.hlsl` |
| R-10 | U3 · Wide second specular lobe | rage-source-vehicles §3 #7 | PORT | S | `shaders/ps/VehiclePBR_Modern.hlsl` |
| R-11 | U3 · Ambient-scaled reflection + exponent softening | rage-source-vehicles §3 #8 | PORT | XS | `shaders/ps/VehiclePBR_Modern.hlsl` |
| R-12 | U3 · Kd/Ks energy split on direct specular | rage-source-vehicles §3 #9 | PORT | S | `shaders/ps/VehiclePBR_Modern.hlsl` |
| R-13 | U3 · Paint output clamp `min(rgb, 240)` | rage-source-vehicles honourable mentions | PORT | XS | `shaders/ps/VehiclePBR_Modern.hlsl` |
| R-14 | U3 · `reflNormalDamp` actually reaches the shader | rage-source-water Top 10 #2 | PORT | S | `shaders/ps/Water_Parallax.hlsl`, `src/render/waterPipe.cpp` |
| R-15 | U3 · V specular intensity / distance fade | rage-source-water Top 10 #3 | PORT | S | `shaders/ps/Water_Parallax.hlsl` |
| R-16 | U3 · Depth-absorption exponent from the profile, not a literal | rage-source-water Top 10 #4 | PORT | XS | `shaders/ps/Water_Parallax.hlsl` |
| R-17 | U3 · Foam slope-driven LUT instead of a shore window | rage-source-water Top 10 #5 | PORT | M | `shaders/ps/Water_Parallax.hlsl` |
| R-18 | U3 · Cell mask selects between two taps | rage-source-water Top 10 #6 | PORT | S | `shaders/ps/Water_Parallax.hlsl` |
| R-19 | U3 · `OceanRippleBumpiness` reaches the shader | rage-source-water Top 10 #7 | PORT | XS | `shaders/ps/Water_Parallax.hlsl` |
| R-20 | U3 · Body colour square + fog-light term | rage-source-water Top 10 #9 | PORT | S | `shaders/ps/Water_Parallax.hlsl` |
| R-21 | U3 · Foam gated by water opacity | rage-source-water Top 10 #10 | PORT | XS | `shaders/ps/Water_Parallax.hlsl` |
| R-22 | U3 · Mie sun lobe + non-additive sky | rage-sky-atmosphere §4 #1 | PORT | S | `shaders/ps/DynamicSky.hlsl` |
| R-23 | U3 · View-direction based sky gradient | rage-sky-atmosphere §4 #2 | PORT | M | `shaders/ps/DynamicSky.hlsl` |
| R-24 | U3 · HDR IBL capture target + dithering | rage-sky-atmosphere §4 #3 | PORT | S | `src/render/postfx.cpp`, `shaders/ps/DynamicSky.hlsl` |
| R-25 | U3 · Cloud dimming → sun/moon scatter | rage-sky-atmosphere §4 #4 | PORT | M | `shaders/ps/DynamicSky.hlsl` |
| R-26 | U3 · Sky-driven ambient ceiling | rage-sky-atmosphere §4 #6 | PORT | M | `src/render/pipelinecommon.cpp` |
| R-27 | U3 · Sky plane / horizon fog fade | rage-sky-atmosphere §4 #7 | PORT | S | `shaders/ps/DynamicSky.hlsl` |
| R-28 | U3 · Tangent frame + normal reconstruction helpers | rage-megashader-helpers §3 #1–#2 | PORT | S | `shaders/include/PBR_Common.hlsl` |
| R-29 | U3 · Parallax-corrected reflection | rage-megashader-helpers §3 #3 | PORT | M | `shaders/include/PBR_Common.hlsl`, `main_building` |
| R-30 | U3 · Roughness-aware environment weight | rage-megashader-helpers §3 #4 | PORT | S | `shaders/include/PBR_Common.hlsl` |
| R-31 | U3 · Filtered abs + octave-fade fBm | rage-megashader-helpers §3 #6 | PORT | S | `shaders/include/Noise.hlsl` |
| R-32 | U3 · Packing helpers, guarded nlerp, bicubic, normal-from-height | rage-megashader-helpers §3 #7–#10 | PORT | XS | `shaders/include/CommonMath.hlsl`, `shaders/include/PBR_Common.hlsl` |
| R-33 | U3 · Directional SSS transport | rage-peds-vfx §4 #7 | PORT | M | `shaders/ps/SSS_Blur.hlsl`, `shaders/ps/SkinSSS.hlsl` |
| R-34 | U3 · Ped rim-light normal bend | rage-peds-vfx §4 #11 | PORT | S | `shaders/ps/SkinEnhance.hlsl`, `shaders/ps/SSS_Blur.hlsl` |
| R-35 | U3 · Importance-sorted, compacted light list with per-light tile stats | rage-renderer-integration §3.2 | PORT | S | `src/render/forwardplus.cpp` |
| R-36 | U3 · Reorder PostFX to the RAGE stage order | rage-renderer-integration §3.5 | PORT | S | `src/render/postfx.cpp` |
| R-37 | U3 · Per-tree global phase shift for the wind VS | rage-vegetation-terrain §3 #4 | PORT | S | `src/render/treeWind.cpp`, `src/render/motion_fx.cpp` |
| R-38 | U3 · DOF/bloom default-on decision (parity matrix says parity) | rage-parity-matrix §1 PostFX | PORT | XS | postfx config/defaults |
| R-39 | U3 · RAGE ambient bundle into `c24` uploads | rage-lighting-model §4 | PORT | M | `src/render/vehiclePipe.cpp`, `src/render/buildingPipe.cpp`, `shaders/vs/pedPBRVS.hlsl` |
| R-40 | U3 · `RAGE_ShadowTerm` selfShadow/shadowFade | rage-source-lighting §1 #26 | PORT | M | `shaders/include/gta5/RageLighting.hlsl` |
| R-41 | U3 · `RAGE_CalculateAmbient` flag handling | rage-source-lighting §1 #20 | PORT | S | `shaders/include/gta5/RageLighting.hlsl` |
| R-42 | U3 · `RAGE_IBLSpecular` Fresnel curve / Ks | rage-source-lighting §1 #24 | PORT | M | `shaders/include/gta5/RageLighting.hlsl` |
| R-43 | U3 · `RAGE_IBLDiffuse` albedo/Kd | rage-source-lighting §1 #25 | PORT | S | `shaders/include/gta5/RageLighting.hlsl` |
| R-44 | U3 · `RAGE_ShadePointLight` / `RAGE_ShadeDirectionalLight` deviations | rage-source-lighting §1 #31–#32 | PORT | M | `shaders/include/gta5/RageLighting.hlsl` |
| R-45 | U3 · `RAGE_BackLightingTint` constants | rage-source-lighting §1 #30 | PORT | S | `shaders/include/gta5/RageLighting.hlsl` |
| R-46 | U3 · Correct the `RAGE_ApplyShadowToMaterial` citation bug | rage-source-lighting §1 #27 | PORT | XS | `docs/reports/rage-source-lighting.md` (doc-correction lane) |
| R-47 | U4 · Single-cascade sun shadow map (depth-only, PCF, A/B constants) | rage-source-shadows §3.1; rage-shadow-model §4 #5 | PORT | L | new `src/render/csm.{h,cpp}`, `src/render/buildingPipe.cpp`, `shaders/ps/VehiclePBR_Modern.hlsl` |
| R-48 | U4 · Second cascade + atlas + selection/fade | rage-source-shadows §3.2 | PORT | M | `src/render/csm.cpp` |
| R-49 | · Dual-paraboloid reflection capture | rage-source-vehicles §3 #5 | LATER | L | `src/render/envmap.cpp` |
| R-50 | · Diffuse2 decal / livery layer | rage-source-vehicles §3 #6 | LATER | M | `shaders/ps/VehiclePBR_Modern.hlsl` |
| R-51 | U4 · Moon phase + star occlusion | rage-sky-atmosphere §4 #5 | PORT | S | `shaders/ps/DynamicSky.hlsl` |
| R-52 | · Per-material env-map gating (vehicle) | rage-parity-matrix §1 Vehicle PBR | LATER | M | `shaders/ps/VehiclePBR_Modern.hlsl` |

Merged into this table: `atom-05-shadows` #1–#4 (sun map M1–M3 → R-47);
`cryengine-shadows` #5 (sun map → R-47); `rage-shadow-model` #5 (→ R-47);
`cryengine-lighting` #5 (box parallax → R-29), #7 (sky phase → R-22), #8 (EV100 →
R-02); `cryengine-postfx` #4 (EV100 → R-02), #10 (exposure speed → R-05);
`atom-07-postfx` #1 (eye adaptation → R-05); `rage-megashader-helpers` #3
(parallax → R-29); `rage-source-lighting` #4–5 (attenuation → CE-21);
`rage-source-water` #1 (Fresnel → CE-50), #8 (chromatic refraction → CE-51).

`rage-renderer-integration` §4 and `rage-parity-matrix` record what is impossible or
not worth comparing; both are cited where they gate a row.

#### Status notes (appended)

- [DONE 2026-12-22] Radiosity rollout - spec `docs/plans/radiosity-rollout.md` (consolidates `rage-radiosity`, `radiosity-port-plan`, `radiosity-port-map`). Landed per its §Status: **M2 partial** - typed menu (`Off / SA classic / SA VCS / RAGE (GTA V) - pending / Custom`) with per-field Custom flip (`debugmenu_ui.cpp:1842-1844`, `:2892-2901`, `:1955-1975`); **M4 step 1** - AO-gated indirect (`radiosityPS.hlsl:2-4`, `postfx.cpp:2518-2530`); **M4 step 4 partial** - RAGE-SS multi-iteration weights + analytic solid-angle mask (`postfx.cpp:2355-2367`, `:2491-2505`, `:2551`, `:2640`; `blurPS.hlsl:19-44`). Open: M5 temporal and the extra RT/knob list in §Status.

---

## 3. Ordering rules

### 3.1 Hard dependencies (must land in this order)

1. **Measure before touching.** GPU timestamps (AT-07), pass receipts (CE-01) and the
   fxc slot budget (CE-08) exist before any shader or pass is added, so every later
   change has a before/after number.
2. **Pass description before pass reordering.** The golden-order test of the current
   `ColourFilter_switch` order (AT-01/CE-03) must exist and pass before the RAGE stage
   reorder (R-36) or the motion-blur move (CE-59).
3. **RT pool and RT stack before new passes.** CE-02 + AT-03 are prerequisites for
   every pass that allocates a target (CE-38, AT-15, AT-25, AT-26, CE-55).
4. **Variant key before shader-library churn.** CE-06 lands before the quality layer
   (CE-08) and the permutation hybrid (CE-11), otherwise CSO names drift while the
   include tree is being split.
5. **Include split before include taxonomy.** AT-08 → AT-09 → CE-07 → AT-10.
6. **Shadow contract before shadow quality.** CE-41 (contract) and CE-42 (bias)
   before any shadow-map work; CE-43 (depth prepass all pipes) before contact shadows
   (CE-44) and before the sun map (R-47); R-47 before R-48.
7. **One tonemap lane.** CE-35/CE-36 → R-01/R-02/R-03/R-04/R-05 → AT-25/AT-31 →
   CE-39. They all edit `TonemapPass.hlsl`/`LuminanceAdapt.hlsl`; no two run in
   parallel.
8. **Water lane in one order.** CE-50 (Fresnel) → CE-51 (refraction) → CE-49 (gloss) →
   CE-48 (foam) → R-16 → R-18 → R-20 → R-17 → R-21 → CE-52 (parallax) → CE-54
   (caustics) → CE-53 (fog) → CE-55/CE-56 (reflection).
9. **Vehicle lane.** R-06 (env mip) before R-30 (roughness weight); R-07 (spec-map
   binding policy) before R-12 (Kd/Ks) and R-08 (dirt); R-08 before the wetness merge
   it already carries.
10. **Material lane.** CE-25 (TexInfo class) before CE-26 (surface type once);
    CE-17 (skin mask) before AT-19/R-33 (skin BRDF/SSS transport).
11. **Light culling lane.** AT-14 (depth bins) before AT-16 (4→8 capacity) before
    R-35 (sorted list) - all edit `forwardplus.cpp`.
12. **Particles lane.** CE-29 (premultiply) before CE-33 (shaping) before CE-31 (fill
    budget) before CE-32 (light accumulation).

### 3.2 Parallel-safe lanes

These touch disjoint files and can run concurrently:

| Lane | Files | Reports |
|---|---|---|
| Architecture / state | `statecontract.*`, `pipelinecommon.cpp` | CE-D3D, AT-RHI, AT-PERF |
| PostFX passes | `postfx.cpp`, `postfx_passes.h` (single writer) | CE-POST, AT7, RG-INTEG |
| Tonemap / exposure | `TonemapPass.hlsl`, `Luminance*` | CE-POST, AT7, RG-SRC-TM |
| Water | `Water_Parallax.hlsl`, `waterPipe.*` | CE-WATER, RG-SRC-WATER |
| Vehicles | `VehiclePBR_Modern.hlsl`, `vehiclePipe.cpp` | CE-LIGHT, AT6, RG-SRC-VEH |
| Buildings / terrain | `buildingPipe.cpp`, `buildingPipePS.hlsl` | CE-VEG, RG-VEG |
| Sky | `DynamicSky.hlsl` + sky upload block | RG-SKY |
| Vegetation wind | `motion_fx.cpp`, `treeWind.cpp`, wind VS | CE-VEG, RG-VEG |
| Peds / VFX | `chars.cpp`, `SSS_Blur.hlsl`, `HairEnhance.hlsl`, `coronaShield.cpp` | CE-CH, CE-PART, AT6, RG-PEDS |
| Shadows | `shadowContract.cpp`, `depthPrepass.cpp`, `csm.*` | CE-SHD, AT5, RG-SRC-SHD |

`postfx.cpp`, `vehiclePipe.cpp`, `buildingPipe.cpp`, `waterPipe.cpp`,
`pipelinecommon.cpp` and `main.cpp` are serialized: one writer per file per wave.

### 3.3 SKIP once (consolidated)

Not re-argued per layer. Each family is skipped for the reason in the last column.

| Family | Anchors | Reason |
|---|---|---|
| Compute/UAV/atomics/tessellation/geometry-stage techniques: LPV/SVO GI, GPU particles + compute grass, tiled compute culling, 3D volumetric fog, virtual texturing, MSAA resolve, full normalized-diffusion SSS, ESM | cryengine-lighting #11/#12; cryengine-postfx §7; cryengine-prior-knowledge §1.2; atom-04 #7; atom-05 #11; atom-07 do-not-port; atom-08 Tier 3; rage-vegetation-terrain #9 | D3D9/SM3.0 lacks compute, UAVs, structured buffers, 3D RTs, HS/DS/GS and MSAA shading frequency. |
| Full CSM (4 cascades), cascade blending, PCSS before casters exist | cryengine-shadows #9; rage-source-shadows §3.2 | Diminishing returns before ped/vehicle casters; constants near budget. |
| 255-light tiled struct port | cryengine-lighting #12 | 224 PS constants cap the light array; the 2D tile + constant array is the SM3.0 ceiling. |
| SMAA 2TX projection jitter, 2-px stride, gamma-2 neighborhood blend | cryengine-antialiasing §5 #8, §6 | Jitter touches the game's camera matrices (culling/pickups/depth hook); the other two are below our current quality. |
| D3D11 PSO/resource-set architecture, render-thread command buffers, shader reflection/remote compiler, texture streaming | cryengine-d3d9-renderer §3 do-not-port; atom-03-rhi §6 #8 | Need a device or API we do not own. |
| XML `.mtl` material system, 64-bit gen-mask permutation cache, per-material constant buffers | cryengine-shader-system §9 #10 | No editor, fixed game; INI + C++ tables are cheaper. |
| Flow-map water warp | cryengine-water #6 | `water.dat` has no flow field; needs a new per-water asset. |
| FFT ocean, tessellated water/terrain, hero bendable foliage | cryengine-water #10; cryengine-vegetation-terrain #10 | Fixed geometry; no hull/domain stages. |
| Blinn-Phong core, `rageGetLitFactors`, unguarded slerp, PS3 integer unpack, NTSC luma, shared-rsqrt tangent frame | rage-megashader-helpers §5 | Regressions against our GGX/Smith path or not SM3.0-safe. |
| ACEScg end-to-end color management | atom-07 do-not-port; rage-source-tonemap Atom xref | 8-bit LDR carrier; heavy for no headroom. |
| Timecycle modifier stack ported blind | rage-parity-matrix §1 | Unverified in the available source; would be guesswork. |
| Hair SSDO, GPU dual-quaternion skinning, half-res additive particles, particle trails | cryengine-characters #10/#11; cryengine-particles-vfx #9/#10 | Missing bent-normal target / SM3 constant limits / fill-rate-only / missing effect class. |

---

## 4. Milestones

Five milestones: a foundation that changes no pixels, three content layers in
CE → Atom → RAGE order, and a cross-layer tail for the shadow stack and expensive
effects. A row tagged `LATER` is outside the five milestones.

| Milestone | Theme | Row counts | Gate in one line |
|---|---|---|---|
| U0 | Foundation: measure, describe, pool, split | 18 (CE 8, Atom 10) | No visual change; the machine that judges every later change exists. |
| U1 | CE layer: D3D9-native math and hygiene | 39 CE | Every port is small, gated and inside the register ledger. |
| U2 | Atom layer: organization + BRDF corrections | 21 Atom | Passes are data-driven; BRDF fixes are physically justified. |
| U3 | RAGE breadth: source-verified game behaviour | 46 RAGE | Every port cites a verified RAGE anchor; unverified stays off. |
| U4 | RAGE top: shadow stack + heavy tail | 8 (CE 3, Atom 2, RAGE 3) | Shadows, reflection capture and the expensive tail land last, behind the same toggles. |
| LATER | Tail outside the ladder | 14 (CE 8, Atom 3, RAGE 3) | Revisit only after U4 ships. |
| BLOCKED / KEEP | Data or depth source missing / already done | 2 / 1 | CE-57 flow data, CE-60 depth source; CE-61 source hash. |

Row totals: **149** (CE 61, Atom 36, RAGE 52).

### U0 - Foundation

Lands: CE-01–CE-08; AT-01–AT-10.

Acceptance criteria:

1. `python tools/fast_build.py` is green and the ASI deploys.
2. **Golden-order test**: the pass table reproduces the current hand-coded
   `ColourFilter_switch` order exactly (printed sequence diff is empty); a
   deliberately swapped entry fails the test.
3. **Zero-pixel-change test**: with every new key at its default, the state trace and
   RT sequence are identical to the pre-U0 build and no draw call is added.
4. The RT-stack imbalance assert fires in a forced test and never in 60 minutes of
   play (city, cutscene, water).
5. Every postfx pass has a GPU timestamp (or the EVENT-query fallback) and a baseline
   ms table is recorded.
6. No numeric register literal outside `Registers.h` in the water upload path.
7. The `PBR_Common.hlsl` split is byte-identical after preprocessing: `fxc /P` output
   before and after the split matches.

### U1 - CE layer

Lands: CE-09, CE-10, CE-12, CE-13, CE-14, CE-16–CE-19, CE-21–CE-23, CE-25–CE-27,
CE-29–CE-39, CE-41–CE-43, CE-45, CE-46, CE-48–CE-54, CE-59.

Acceptance criteria:

1. Each item has its own INI key, default off, plus a debug-menu row.
2. On/off captures at a fixed location/camera differ only in the intended region for
   material-local items (diff mask check), or only in the intended pass for postfx
   items.
3. `fxc /Fc` slot delta per shader is recorded; every port stays inside the register
   ledger (next free world slots `s10`/`c53`; `c22`/`c23` only via `pipeUploadPBR`;
   `s9`/`c49-c52` untouched; `c44`/`c45` never repurposed).
4. With the shadow contract ON: receipts balanced, no black slabs in the
   intro-shadow scene; with it OFF: identical to today.
5. AA: the moving-edge ghost-tail test improves without new shimmer; temporal pass
   cost is measured.
6. 30 minutes with all U1 keys on: no NaN, no black frame, no device-lost.

### U2 - Atom layer

Lands: AT-11–AT-31.

Acceptance criteria:

1. **Pool**: two resizes and one device reset produce exactly one set of transient
   surfaces; the live-surface count log shows no leak.
2. **Pass graph**: one pass can be moved via INI and the golden order updates; a
   declared cycle is rejected with a message, not a hang.
3. **Attachment inheritance**: changing camera resolution re-derives every size; no
   hardcoded screen size remains in the touched passes.
4. **BRDF**: clearcoat on/off shows no additive brightness gain; the Burley
   `energyBias` matches CE and Atom reference renders at rough grazing; dual-spec skin
   is visible only on skin.
5. **Tile 4→8**: a dense night scene shows no candidate overflow with the count
   channel; the old 4 path remains selectable.
6. **SSAO shape**: less noise at equal tap count; the fail-open white contract for a
   missing depth source is preserved.
7. All U2 shader edits are inside the register budget reported by `fxc /Fc`.

### U3 - RAGE breadth

Lands: R-01–R-46.

Acceptance criteria:

1. Every port cites its RAGE anchor in the INI/doc and carries an evidence tag;
   `[IV]`/`[EST]` items default off and never claim parity.
2. **Tonemap**: default parameters reproduce the RAGE T1 curve within 1/255 on a
   256-step ramp; the white point is normalized by `1/f(W)`; grading happens before
   gamma; output saturates.
3. **Sky**: captures at four camera yaws are view-stable; the sun disc is round with
   no smear; stars are gated by cloud dimming and the moon disc.
4. **Water**: grazing incidence → Fresnel ≈ 1, normal incidence → ≈ 0.02; foam gated
   by opacity; no uniform specular sheet at distance.
5. **Vehicles**: env mip follows gloss (matte paint stops mirroring); Kd/Ks does not
   add energy above 1 on the test car.
6. The `rage-source-lighting` verdict table is re-run: the citation BUG row is
   corrected; no `[D]` or UNVERIFIABLE item is wired.

### U4 - RAGE top

Lands: R-47, R-48, R-51; CE-44, CE-55, CE-56; AT-32, AT-33.

Acceptance criteria:

1. **Sun map**: a camera pan shows no texel crawling (snap works); a known world
   point projects to the same screen position in the cascade and the camera matrices.
2. **Composite**: 4-tap PCF edges, no wall acne, no peter-panning beyond N texels;
   attenuation applies only to direct light - ambient is untouched.
3. **Two cascades**: split at the configured planes, no seam without blending, fade
   in `[0.5, 1.0]`.
4. Stencil shadows are unchanged when the shadow stack is off; the black-slab scene is
   clean when it is on.
5. **Water planar reflection**: the mirrored camera clip plane holds (no below-water
   geometry leaks); off returns exactly the old sky tint.
6. Perf: every U4 item's measured ms is recorded against the U0 baseline; anything
   over its gate ships off.
7. Full ladder off → identical to the U0 baseline (the legacy guarantee as referee).

---

## 5. Legacy guarantee

Everything in this ladder is toggleable, and with every toggle off the game renders
exactly as before.

- **One key per item.** Each row has an INI key with default off, a debug-menu row and
  an entry in `docs/INI Configuration.md`. Rows that share a key (merged bundles) are
  listed in that key's doc entry.
- **Vanilla when off.** With all keys off, pass order, render state, constants and the
  draw list are the pre-upgrade ones. The U0 golden-order test and state trace are the
  referee; U4 criterion 7 re-runs it.
- **No contract breaks.** Existing enums are extended, never reordered. `c22`/`c23`
  stay owned by `pipeUploadPBR()`; `s9`/`c49-c52` (noise), `c44` (chrome) and `c45`
  (Forward+ cluster) are never repurposed. The existing pipelines (PBR, PS2, Xbox,
  Mobile, GTA IV) are untouched.
- **Evidence discipline.** Verified ports may be turned on by a preset; unverified
  ones stay off by default and never claim parity. Every row inherits its report's
  evidence tag.
- **Serialized writers.** One lane owns a file at a time (`postfx.cpp` especially);
  `python tools/fast_build.py` is green at every merge.
- **Device reset/resize safe.** Pools flush and canonical state is re-applied on reset
  (CE-01/AT-03); no milestone may regress the reset path.

---

## 6. Cross-reference index

Every source report and what it feeds. `REF` = read-only reference.

### CryEngine (14)

| Report | Feeds |
|---|---|
| `cryengine-antialiasing.md` | CE-12–CE-15; AA lane, U1 |
| `cryengine-characters.md` | CE-16–CE-20; ped lane, U1 |
| `cryengine-d3d9-renderer.md` | CE-01–CE-06, CE-59; architecture, U0/U1 |
| `cryengine-lighting.md` | CE-21–CE-24; merges into AT-23, R-22, R-29, R-02 |
| `cryengine-materials.md` | CE-25–CE-28; material lane, U1 |
| `cryengine-particles-vfx.md` | CE-29–CE-34, CE-60; VFX lane, U1 |
| `cryengine-postfx.md` | CE-35–CE-40; tonemap/postfx lane, U1 |
| `cryengine-prior-knowledge.md` | Register ledger §1.5, do-not-port list §1.2, specified ports §1.4 |
| `cryengine-shader-system.md` | CE-07, CE-08, CE-10, CE-11, CE-61; shader organization, U0 |
| `cryengine-shadows.md` | CE-41–CE-44; shadow stack, U1/U4 |
| `cryengine-source-inventory.md` | REF - which CE trees are authoritative; no CE 3.8 on disk |
| `cryengine-vegetation-terrain.md` | CE-45–CE-47; vegetation/terrain, U1 |
| `cryengine-version-deltas.md` | REF - tree labels vs disk reality; SM4+ skip list |
| `cryengine-water.md` | CE-48–CE-58; water lane, U1/U4 |

### Atom (10)

| Report | Feeds |
|---|---|
| `atom-01-inventory.md` | REF - module layout; no direct code lift |
| `atom-02-rpi.md` | AT-01–AT-05, AT-11, AT-12, AT-34; pass organization, U0/U2 |
| `atom-03-rhi.md` | AT-03, AT-06, AT-13; RHI lifetime/state model, U0/U2 |
| `atom-04-lighting.md` | AT-14–AT-16, AT-21, AT-22, AT-24; culling, SSAO, BRDF, U2 |
| `atom-05-shadows.md` | Sun-map M1–M4 and polish; merges into R-47/R-48 |
| `atom-06-materials.md` | AT-17–AT-20, AT-23; BRDF corrections, U2 |
| `atom-07-postfx.md` | AT-25–AT-29, AT-31–AT-33, AT-35; postfx math, U2/U4 |
| `atom-08-perf.md` | AT-03, AT-07, AT-30, AT-36; state/batching/queries, U0/U2 |
| `atom-10-idea-pass.md` | Master cross-family ranking §1; the merge index for every lane |
| `atom-11-shaderlib.md` | AT-08–AT-10; include taxonomy, U0 |

### RAGE (13)

| Report | Feeds |
|---|---|
| `rage-source-lighting.md` | R-40–R-46; lighting include, U3 |
| `rage-source-shadows.md` | R-47, R-48; shadow stack, U4 |
| `rage-source-tonemap.md` | R-01–R-05; tonemap/exposure lane, U3 |
| `rage-source-vehicles.md` | R-06–R-13, R-49, R-50; vehicle lane, U3/U4 |
| `rage-source-water.md` | R-14–R-21; water lane, U3 |
| `rage-lighting-model.md` | R-39; ambient-bundle consumption map |
| `rage-megashader-helpers.md` | R-28–R-32; helper library, U3 |
| `rage-parity-matrix.md` | R-38, R-52; keep vs port vs not-compare decisions |
| `rage-peds-vfx.md` | R-33, R-34; ped/VFX lane, U3 |
| `rage-renderer-integration.md` | R-35, R-36; frame-stage order and light list |
| `rage-shadow-model.md` | Shadow prerequisites and do-nots; merges into CE-41–CE-43, R-47 |
| `rage-sky-atmosphere.md` | R-22–R-27, R-51; sky lane, U3/U4 |
| `rage-vegetation-terrain.md` | R-37; tree/grass/terrain references merged into CE-46 |
