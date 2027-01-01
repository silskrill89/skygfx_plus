# Deep-audit DA7 — Shader tree (all HLSL under `shaders/`)

> **⚠️ Dated snapshot (2026-12-20) — superseded claims, re-verified 2026-12-31 (render/shader lane):**
> - §5 "Operator > 0 tries `TonemapLUT`, which has no source/CSO in this tree" — **false now**:
>   `shaders/ps/TonemapLUT.hlsl` (417 lines) exists, is embedded as `IDR_TONEMAPLUT 269`
>   (`Resource.rc:161`), listed in `shader_variants.cpp:151`, loaded `postfx_newfx.cpp:104`
>   (c5-c9 contract documented `postfx_newfx.cpp:171-175`).
> - §6 counts "91 sources / 100 CSOs / 90 RCDATA / 10 unembedded" → now **108 sources
>   (98 `.hlsl` + 10 `.hlsli`) / 117 CSOs / 104 RCDATA / 13 unembedded** — the13 unembedded and
>   4 dead `IDR_*` are re-verified item-by-item in `dead-shader-resources.md` (2026-12-31).
> - §6C: `Water_Parallax [main_gta5]` **is built** (`fast_build.py` multi_entry → `Water_GTA5.cso`,
>   `IDR_WATER_GTA5`); §6D: `buildingPipePS.hlsl [main_terrainSplat]` **is built and consumed**
>   (`IDR_TERRAINSPLATPS` `Resource.rc:123` → `bld_variants.cpp:272 buildingPipe_terrainSplatPS`),
>   so "root files never compiled" is now only `stochasticBuildingPS.hlsl` + `unifiedPipe.hlsl`.
> - Line cites into `pipelinecommon.cpp:858-877` (slot table) and `:1148-1170` (`pipeUploadPBR`)
>   predate the pipeline split: they now live at `pipeline_shaders.cpp:295-303` and
>   `pipelinecommon.cpp:60-66`. `vehiclePipe.cpp` / `postfx*.cpp` cites have drifted (edits
>   12-27 → 12-31) — re-grep before relying on any line below.
> Full cross-doc findings: `docs/reports/spec-docs-correlation.md` §Render/shader half.

Date: 2026-12-20 · Lane: DA7 · Mode: read-only audit (no shader changed; only this report written)

Files read in full: every `.hlsl` / `.hlsli` under `shaders/` (91 sources, ~13.4k lines) plus the
`.cso`/`.bat` inventory, `resources/resource.rc`, `resources/resource.h`, `tools/fast_build.py`
(shader list + multi-entry table) and the C++ upload sites each finding connects to
(`pipelinecommon.cpp`, `vehiclePipe.cpp`, `buildingPipe.cpp`, `waterPipe.cpp`, `forwardplus.cpp`,
`postfx.cpp`, `main.cpp`, `mirrorPass.cpp`).

Method: every claim is tied to file:line evidence from the working tree. Liveness is stated per
finding (LIVE / LOADED-NOT-BOUND / NOT-EMBEDDED), determined by grepping the `src/` bind sites,
not assumed.

Snapshot caveat: several shader files were modified on disk *during* this audit (mtimes after the
first read: `VehiclePBR_Modern.hlsl` 20:23, `Water_Parallax.hlsl` 20:15, `vehiclePipe.cpp` 20:31).
All line numbers below were re-verified at 20:36-20:44 UTC against that snapshot; a few findings
were already fixed by the concurrent edits and are marked as such or dropped.

---

## 1. Top 10 issues, ranked

Ranking = correctness/NaN-black first, then slot budget, then register-map mismatches, then
visual wrongness / cost. Tags: **[C]** correctness · **[X]** creation/corruption risk ·
**[S]** slot budget · **[R]** register map · **[V]** visual · **[P]** perf.

### #1 [S][X] Six LIVE pixel shaders exceed ps_3_0's guaranteed 512 instruction slots

Evidence: the hand-maintained table in `pipelinecommon.cpp:871-874`
("known-large ps_3_0: VehiclePBR_Modern 996, BuildingPBRPS 742, Water_V 568,
Rubber_Vehicle_Modern 558, Water_IV 550, Water_Parallax 543 (next: SMAA_BlendWeight 454,
CarPaint_Reflections 446)"). The code itself notes at `:858-861` that "several ps_3_0 shaders
need more than the 512 instruction slots every ps_3_0 device guarantees" and warns at `:875-877`
when `MaxPixelShader30InstructionSlots < 996`.

Impact: on a 512-slot device `CreatePixelShader` fails, `makePS` leaves the handle NULL, and the
feature silently disappears (PBR vehicles, PBR buildings, water). `VehiclePBR_Modern main()` is
~2x the guaranteed cap. This is by far the largest single risk in the shader tree.

Fix: compile static variants instead of one union shader.
- Water: the tier is a uniform (`qualityParams.x`, `Water_Parallax.hlsl:152`), yet every tier's
  code is merged into one CSO. `fast_build.py` already supports multi-entry
  (`tools/fast_build.py:443-471`); add `main_v_t2`, `main_v_t3` etc. with `#define WATER_TIER`
  so tier 0/1 CSOs drop the depth/scene/foam branches entirely.
- Vehicle: `main()` carries 64 constant registers of cluster lights (`c48-c111`,
  `VehiclePBR_Modern.hlsl:69-70`) whose dynamic index the file itself says compiles to a
  32-way compare/select cascade (`:238`), on top of two GGX lobes per light and a 6-light
  loop. Either shrink the arrays to `FP_LIGHTS_PER_TILE` (forwardplus.cpp caps a tile at 4 and
  the resolver uses 2) or move light data to a float texture sampled at s6.
- Building: `main_building` at 742 could split the env block (`:939` onward) into its own pass.

### #2 [C] Unguarded half-vector `normalize()` in the live vehicle PBR pixel shader

Evidence: `VehiclePBR_Modern.hlsl:143` defines `HalfVec` as `normalize(V + L)` with no length
guard; it is called at `:603` (sun lobe) and `:617` (6-light lobe). `V == -L` (back-lit surface
exactly opposite the eye) makes the argument zero-length → NaN → black pixel in SM3.0. The same
file already has `HalfVecSafe` (`:144-148`) and uses it for cluster lights
(`ClusterDiffuse`, `:338`).

Fix: replace both call sites with `HalfVecSafe`. Connect: no C++ change; the vectors come from
`vehiclePBRVS` (`ViewDir` TEXCOORD3, `directDir` c12) which are already normalized/guarded.

### #3 [P] `CloudsPS` sprite entry pays the full procedural field even when nothing is configured; `drive` is dead

Evidence: `CloudsPS.hlsl:246` computes `float drive = CloudKnobDrive();` and never reads it again
(grep: single occurrence). Every pixel still runs `CloudMask` → `NoiseFbm3` (3 s9 taps) +
Worley tap (`:203-204`), `NoiseDither` (1 tap, `:275`), `NoiseLegacyGrain` (ALU hash) and, when
`c52.w` carries no resolution signal, the `NoiseTileLive()` probe (`:300`, `Noise.hlsl:221-239`).
At `drive == 0` all of that algebraically cancels to the vanilla MODULATE result
(`densityK == 0 → fieldCov == 1`, `grainErosion == 0 → grainCov == 1`, `:279-301`), so the work
has no visual effect. This pass is bound for every cloud sprite when `cloudNoiseFix` is on
(`main.cpp:2727`).

Fix: wrap the field block in a uniform branch (`if(drive > 0.0)`) - the branch is on constants,
so no gradient hazard and no divergence - or stop binding the shader when the knobs are zero.
`CloudTileOK` (`:171-179`) already shows the uniform-branch pattern used elsewhere in the file.

### #4 [C][V] `SSAO_Temporal` double-remaps its kernel hash, biasing the whole hemisphere

Evidence: `KernelHash` (`SSAO_Temporal.hlsl:145-148`) already returns `NoiseHash3(...) * 2 - 1`
in `[-1,1]`; the kernel then remaps it a second time at `:205-211`
(`tapHash.x * 2 - 1`, `tapHash.y * 2 - 1`, `abs(tapHash.z) * 2 - 0.5`), pushing x/y to `[-3,1]`
(mean -1) instead of `[-1,1]`. `SSAO.hlsl:192-197` does the same step correctly (uses the hash
directly). Result: all 16 taps are biased to one side of the hemisphere, so AO is systematically
skewed.

Fix: use `tapHash` directly, mirroring `SSAO.hlsl`. No C++ change (kernel hash is ALU-only,
`Noise.hlsl`).

### #5 [C] Legacy car-FX vertex entries leave TEXCOORD0 unwritten for `fxSwitch` values other than 1/2

Evidence: `vehiclePipeVS.hlsl:159-186` (`main_ps2CarFx`) and `:209-239` (`main_specCarFx`) write
`OUT.Texcoord0` only inside `if(fxSwitch == 1.0)` / `else if(fxSwitch == 2.0)`. Their pixel
shaders sample the env map with that interpolator (`main_ps2EnvSpecFx` → `tex2D(envMapTex,
IN.texcoord1.xy)`, `main_specCarFx` → `tex2D(envMapTex, IN.texcoord1.xy)`). Any other
`fxParams.x` value leaves TEXCOORD0 undefined at the PS.

Fix: initialize `OUT.Texcoord0 = IN.Texcoord0;` (or 0) before the branches. Connect:
`fxParams_ps2`/`fxParams_spec` are uploaded from `vehiclePipe.cpp` (`REG_fxParams`, c30).

### #6 [R] Register-map drift: PS constants uploaded every frame that no bound shader declares

Evidence (each verified by grep - the register is written in C++ but not declared in the shader):
- Water PS **c7** uploaded at `waterPipe.cpp:1772`; `Water_Parallax.hlsl` declares c0-c6 and
  c8-c22 only.
- Glass PS **c0** uploaded at `vehiclePipe.cpp:3418`; `Glass_Vehicle.hlsl` declares c1, c12,
  c22, c23, c25-c28 only.
- Vehicle PBR PS **c4** (`cloudShadow`, `vehiclePipe.cpp:3636`, `:3919`) and **c29**
  (`screenP`, `:3942`, `:3946`); `VehiclePBR_Modern.hlsl` declares neither (its own comment
  `:78-86` documents the retirement).
- `SMAA_Temporal.hlsl` declares `histParams` at c3 and reads only `.z`/`.w` (`:122`, `:136`,
  `:143`); c3.x/y (near/far) are uploaded every frame (`postfx.cpp:9011`) and never read
  (`projInfo` c4 is used instead).

Impact: no corruption (distinct registers), but the upload side and shader side disagree, which
is exactly how a future register reuse becomes a silent bug. Fix: delete the dead uploads (or
declare+use them). The same "one register, different layout per entry" pattern is worth flagging:
c22/c23 mean `{glossiness,specular,specTint,metal}` in `main()`, `{roughness,F0,...}` in
`main_rubber`, `{tint,opacity}/{light params}` in Glass, and the building BRDF in
`main_building` - all documented in `pipeUploadPBR` (`pipelinecommon.cpp:1148-1170`), safe only
because every entry is uploaded per draw.

### #7 [C] `main_building` reads c22.z/.w into `clearcoat`/`subsurface` and never uses them

Evidence: `VehiclePBR_Modern.hlsl:832-833` (`float clearcoat = pbrParams.z; float subsurface =
pbrParams.w;`) - neither local is read afterwards (grep: no other occurrence in `main_building`,
which spans `:822-1015`). The C++ still packs them through `pipeUploadPBR`
(`buildingPipe.cpp:2668`, layout documented at `pipelinecommon.cpp:1160-1161`).

Impact: none today, but the building BRDF contract claims clearcoat/subsurface support that the
shader does not implement - a config knob that silently does nothing. Fix: either implement
clearcoat (a second GGX lobe, as in `main()` `:608`) or drop the fields from the upload and the
comments. Same class: `specularTint` uses only `.r` (`:835`, `:884`).

### #8 [C][V] Embedded shaders that are never bound still carry real defects

All LOADED-NOT-BOUND or NOT-EMBEDDED (verified by grep for bind sites in `src/`); listed because
they are audit debt that will become live the moment someone binds them:

- `SSAO_VertexDepth.hlsl` (IDR_SSAO_VERTEXDEPTH loaded at `pipelinecommon.cpp:1020`, no bind
  site): (a) kernel noise is re-seeded from a loop-index-only UV, `:89`
  `rand = tex2D(noiseTex, float2(k * 0.1, 0.0))` - after tap 0 every pixel gets the same
  direction (the bug `SSAO.hlsl:189-191` documents as fixed); (b) `:80-83` double-remaps the
  already `[-1,1]` noise; (c) `:108` `rangeCheck = smoothstep(0.0, radius, diff)` is inverted
  versus `SSAO.hlsl:220` (`smoothstep(radius, 0.0, ...)`) - far samples occlude, near ones don't.
- `CarPaint_Reflections.hlsl` (loaded `pipelinecommon.cpp:1052`, no bind site): `:121`/`:129`
  convert specular POWER to roughness as `1/power` and feed it to `D_GGX` (which squares it) -
  a sub-pixel specular spike that aliases; `:168` `min(finalColor, 0.94)` hard-clamps an HDR
  output that the tonemapper is supposed to roll off.
- `VehiclePaint_GTAIV.hlsl` (loaded `:1043`, no bind site): `:97-98` `atan2(reflVec.x,
  reflVec.z)` / `asin(reflVec.y)` with no domain guard (asin of |y| > 1 by FP error, atan2(0,0)
  → NaN → black); `:131` multiplies the specular by `specIntensity` again after
  `CalculateSpecular` already did (`:75-79`) → intensity².
- `normMapBuildingPS.hlsl` (embedded IDR_NORMMAPBUILDINGPS, **never even loaded**): `:44-53`
  lights the 7 directional lights with `N` = normalized TEXCOORD instead of the decoded
  normal `normal` (the duplicate `buildingPipePS.hlsl:132` passes `normal`). The terrain
  consumer of the same `.cso` family is unreachable: `terrainSplatPS` is never assigned
  (`buildingPipe.cpp:29`, checked at `:1115`, no loader).
- `SkinSSS.hlsl` (IDR_SKINPBR: `makePS` commented out at `pipelinecommon.cpp:1057`): re-defines
  `D_GGX`/`F_Schlick` (`:32-51`) instead of including `PBR_Common.hlsl`.

### #9 [P] `SSAO.hlsl` kernel: 16x sincos + `continue` inside the sampling loop

Evidence: `SSAO.hlsl:177-232`: per tap `cos(tapAngle)`/`sin(tapAngle)` (`:184-185`, 16 sincos per
pixel at full resolution), plus `continue` at `:202` and `:215` around the `tex2D` at `:211`.
Non-uniform flow around an implicit-gradient fetch is the pattern `SSAO_Temporal.hlsl:227-242`
documents as forcing a full unroll (1363 slots in its history); the slot table does *not* list
SSAO, so it is currently below 446 and not a creation risk - this is cost, not failure.

Fix: use the branchless mask form from `SSAO_Temporal.hlsl:234-255`; build the per-tap rotation
without sincos (e.g. rotate by a hash-derived 2D rotation matrix, or precompute 16 rotation
constants once on the CPU and upload them as c3-c6).

### #10 [P] Fetch-heavy post passes: MotionBlur 24 chromatic taps, SSS_Blur 36 fetches, SMAA search

Evidence:
- `MotionBlur_Burnout.hlsl:168-193`: 8 iterations x 3 chromatic samples (`:180-182`) = 24 scene
  fetches per pixel on top of jitter and depth. The RGB separation is 1.0/0.98/0.96 of the same
  offset - three fetches for a 2-4% channel shift.
- `SSS_Blur.hlsl:131-145`: 9 weights x 2 directions x (1 colour + 1 depth) = 36 fetches; the
  comment at `:128-130` acknowledges depth could ride `colorTex.a`.
- `SMAA_BlendWeight.hlsl:25` defines `SMAA_MAX_SEARCH_STEPS int(passParams.y)` - a
  register-driven loop bound where `SMAA.hlsli:364-366` documents it as a compile-time constant;
  this defeats constant-folding of the search end-points (`offset[2]`, `:32`) and keeps the
  search loops fully dynamic (the CSO measured 454 slots, `pipelinecommon.cpp:874`).

Fix: one chromatic tap + per-channel offset only at the outermost radius; pack depth into the
SSS colour target; keep SMAA search steps as a literal.

---

## 2. Full register-upload cross-check (shader ↔ C++)

Verified pairs (shader register = C++ writer):
- Vehicle PBR: c1 `fxParams` = `vehiclePipe.cpp:3784`; c3 `iblParams` = `:3888`; c20
  `iblAmbient` = `:3983`; c24 `ambientColor` = `:3967`; c25-c27 view basis = `:4023`; c28
  `skyParams` = `:4036`; c43 `vehAlphaParams` = `:4119`; c44 `chromeParams` = `:3193`; c45
  `clusterParams` + c48-c111 lights = `forwardplus.cpp:496-503`; c46 `layerCfg` =
  `vehiclePipe.cpp:3612`/`:3895`; c22/c23 = `pipeUploadPBR`.
- Building PBR: c47 `bldEnv` = `buildingPipe.cpp:2717`; c24 = `:2422`; c20 = `:2426`;
  c48+ = `:2480`; c22/c23 = `:2668`.
- Water: c0-c6, c8-c22 = `waterPipe.cpp:1741-1893` (c7 is the dead one, #6).

Overloaded registers (same number, different meaning per entry - safe only because of per-draw
uploads): c1 (`main` fxParams / Glass tanFov / `main_mobileVehicle` env weight), c22/c23
(vehicle, rubber, glass, building), c30 in `vehiclePipeVS` (`world` matrix for main_vehiclePBR,
`fxParams` for main_mobileVehicle at `:354`), c32 (`texmat` vs `envmat` in different entries).

Latent collision (no current shader hits it): `Noise.hlsl:48-52` claims s9 and c49-c52, while
`VehiclePBR_Modern.hlsl:69-70` claims c48-c111 for cluster lights. A shader that ever includes
both would have the last uploader silently overwrite the other. Documenting the range ownership
in a header would prevent that.

---

## 3. Efficiency wins (verified, not speculative)

1. `CloudsPS` drive==0 cost (#3) - the largest pure waste: ~6 s9 fetches + fBm/Worley/hash ALU
   per sprite pixel with no visual effect.
2. `Water_Parallax.hlsl:930`: `LayerAmpRestore(uv2)` (2 ddx/ddy + lengths) is computed before
   the `if(tier >= 1)` at `:936` even though the second layer fetch (`:937`) is skipped at
   tier 0. Move it inside the branch.
3. `VehiclePBR_Modern.hlsl:69-70`: 64 constant registers reserved for 32 lights while the
   resolver uses at most 2 - 29% of the ps_3_0 constant budget.
4. `main_rubber` black-light skip: already added by a concurrent edit
   (`VehiclePBR_Modern.hlsl:1061`) - no longer an issue (it was missing in the snapshot I first
   read).
5. `MotionBlur_Burnout` 24 chromatic fetches (#10).
6. `SSS_Blur` 36 fetches (#10).
7. `PipeChain.hlsl:79-113` (`pass_mid_a`): 4 normal + 7 depth + 5 scene fetches; the depth row
   is already shared with the edge test (good), but `dU`/`dD` are fetched only for the edge and
   not reused by the vertical half (it re-fetches depth? no - `pass_mid_b` reuses only the
   intermediate colour, which is correct).
8. `SSAO_BilateralBlur.hlsl`: good example - 18 fetches, one exp, quartic falloff
   (`:24-40`, `:104-112`); keep as the template for other blurs.
9. `SSAO_Upsample.hlsl`: good example - one bilinear fetch replaces the 4-tap loop
   (`:5-14`, `:70-90`).
10. `GodRays.hlsl:100-160`: the decay-chain grouping is documented and measured; keep.

Unroll traps found: `SSAO.hlsl` (#9), `SSAO_Temporal.hlsl` (masked, OK), `SSAO_VertexDepth.hlsl`
(dynamic noise fetch per tap), `SMAA.hlsli` search loops (#10), `GodRays` `[loop]` (intentional),
`blurPS.hlsl:20-25` `[unroll]` 5 taps (fine), `LuminanceReduce.hlsl:44-55` `[unroll]` 16 taps on
an 8x8 target (fine).

---

## 4. Duplication map (same math, multiple homes)

Single-include candidates, by exact function name:

| Math | Copies (file: function) |
|---|---|
| Stochastic jitter | `simpleDetailStochasticPS.hlsl:6-14`, `stochasticBuildingPS.hlsl:8-17`, `xbox/xboxBuildingStochasticPS.hlsl:4-11` — `hash2D2D_stoch` + `tex2DStochastic`, byte-identical |
| Luma | `VehiclePBR_Modern.hlsl:92` (`Luma`, Rec.601), `ColorFilter_CrossMix.hlsl` (`Luma`, Rec.709), `HairEnhance.hlsl`, `SkinEnhance.hlsl`, `SMAA_EdgeCombined.hlsl`, `SMAA_EdgeMotionDepth.hlsl`, `SMAA_Temporal.hlsl` — 7 independent definitions; `CommonMath.hlsl` has the canonical `LumaRec709`/`LumaSMPTE` but is included by nobody |
| BRDF core | `PBR_Common.hlsl:15-49` (`F_Schlick`, `D_GGX`, `V_SmithCorrelated`) vs `SkinSSS.hlsl:32-51` (`D_GGX`, `G_SchlickGGX`, `G_Smith`, `F_Schlick`) |
| View-position reconstruction | `SSAO.hlsl:48-61`, `SSAO_Temporal.hlsl:50-61`, `SSAO_VertexDepth.hlsl:28-36`, `SSAO.hlsli:11-18`, `colorSpace.hlsl:116-123` (`ReconstructViewPos`), `HeightFog.hlsl:43-53` (inline), `PipeChain.hlsl:186-187` (inline) |
| Depth→UV inverse | `SSAO.hlsl:69-75`, `SSAO_Temporal.hlsl:66-72` (`ProjectToUV`) |
| Normal from depth | `SSAO.hlsl:121-147` (fallback), `SSAO_Temporal.hlsl:91-122`, `NormalBuffer.hlsl:68-80` |
| Linear depth | `Water_Parallax.hlsl:180`, `NormalBuffer.hlsl:24-31`, `SSS_Blur.hlsl:39-44`, `SSAO_Upsample.hlsl:46-49`, `TemporalCommon.hlsli:96-109`, `CommonMath.hlsl:113-123` |
| Sphere-env projection | `PBR_Common.hlsl:57-65` (`SphereEnvMapUV`), `VehiclePBR_Modern.hlsl:174-183` (`EnvReflUV`), `Glass_Vehicle.hlsl:59-95` (`SampleVehicleReflection`), `envCarPS.hlsl:63-66` (inline), `VehiclePBR_Modern.hlsl:751-753` (inline, mobile entry) |
| Sin hash | `PBR_Common.hlsl:93` (`NoiseHashSin2`), `colorSpace.hlsl:224-227` (`HashNoiseSin2`), `CommonMath.hlsl:86-89` (`HashSin2Legacy`) — same formula, three names, all documented as intentional frozen copies |
| Value-noise lattice | `Noise.hlsl:90-107` (`NoiseLatticeBilinear`/`NoiseValueNoise`), `WindHash.hlsl:35-45` (`WindValueNoise`), `DynamicSky.hlsl:32-57` (`hash11`/`hash21`/`noise3d`), `PBR_Common.hlsl:95-115` (`NoiseCloudWorks3D`) |
| Normalize/divide guards | `CommonMath.hlsl:19-42` (unused) vs `VehiclePBR_Modern.hlsl:138-142` (`SafeNormalize` local) |

Root-level consolidations that exist only as dead sources (the live CSOs are compiled from the
`ps/` copies): `buildingPipePS.hlsl` (5 entries duplicated by `simplePS`, `simpleDetailPS`,
`simpleFogPS`, `xbox/xboxBuildingPS`, `normMapBuildingPS`), `stochasticBuildingPS.hlsl`
(duplicated by the two stochastic `ps/` files), `unifiedPipe.hlsl` (the only consumer of
`colorSpace.hlsl`).

---

## 5. Toggleability: what cannot be bypassed to vanilla

- **`TonemapPass`**: no enable flag. It runs in the Modern colour-filter path unless the
  identity-grade bypass is set (`postfx.cpp:2418`, `:2434`, `:2455`), and only its parameters
  can go neutral (`TonemapPass.hlsl:46-51`, c5-c8). Operator > 0 tries `TonemapLUT`, which has
  no source/CSO in this tree (`postfx.cpp:2796-2803`), so it falls back to this shader.
- **`DynamicSky` (IBL capture)**: bound every frame in `RenderIBL`
  (`postfx.cpp:7089`, `:7241`) with no enable gate found by grep.
- **Within their pipeline** (only bypassable by switching the whole pipeline, not by a shader
  toggle): `VehiclePBR_Modern main()` (layer bitmask c46 can zero layers but never restores
  vanilla vehicle rendering), `main_building` (PBR building pipeline), `Glass_Vehicle` (every
  glass/light mesh when the PS exists - `vehiclePipe.cpp:3357`).
- Bypassable (gate exists): water (`waterParallaxEnable`), SSAO (`ssaoEnable`), SMAA
  (`smaaEnable`), FXAA (`fxaaEnable`), PipeChain (`pipeChainEnable`), normal buffer
  (`normalBufferEnable`), depth prepass (`depthPrepassEnable`), mirror
  (`mirrorDistortionFix`), clouds (`cloudNoiseFix`), tree alpha (Console profile only),
  GodRays/HeightFog/MotionBlur (own config keys), auto-exposure
  (`tonemapAutoExposure`).

---

## 6. Dead shaders / entries / files to prune

Counts: **91** shader sources; **100** CSOs in `resources/cso`; **90** RCDATA entries in
`resource.rc`; **10** CSOs compiled but never embedded; **8** CSOs committed inside `shaders/`;
**8** embedded PS resources with no consumer; **3** headers with no includer; **3** root shader
files never compiled.

A. Compiled but NOT embedded (dead at runtime; CSO exists in `resources/cso`):
`HairEnhance`, `SkinEnhance`, `IBL_SkyCloud`, `GTA_SA_ModernColor`, `iiiTrailsPS`,
`vectorMotionBlur`, `mobileBuildingVS`, `pedPBRVS`, `ps2BuildingSSSVS`, `postfxVS`.
(`iiiTrailsPS` is worse than dead: `postfx.cpp:5232` passes the never-loaded NULL handle to
`ColourFilter_Generic`.)

B. Embedded but never consumed:
`normMapBuildingPS`, `normMapVehiclePS`, `Rubber_Vehicle` (legacy: only used as a boolean gate
at `vehiclePipe.cpp:3335`), `SMAA` (loaded `pipelinecommon.cpp:1013`, no bind site),
`SkinSSS` (`makePS` commented out `:1057`), `CarPaint_Reflections`, `VehiclePaint_GTAIV`,
`SSAO_VertexDepth`.

C. Entries never compiled (single-entry rule compiles only `/E main`):
`CloudsPS.hlsl main_cloudsSky` (IDR_CLOUDSSKYPS 255 is reserved but has no CSO),
`Water_Parallax.hlsl main` alias (`:1791`) and the `main_gta5`/`WaterGTA5` entry that appeared
during this audit (`:1788`, mtime 20:41) - `fast_build.py:461-463` builds only
`main_xbox`/`main_iv`/`main_v`.

D. Whole files never compiled and never embedded: `shaders/buildingPipePS.hlsl`,
`shaders/stochasticBuildingPS.hlsl`, `shaders/unifiedPipe.hlsl`. In `buildingPipePS.hlsl`,
`main_terrainSplat` is additionally unreachable because `terrainSplatPS` is never assigned
(`buildingPipe.cpp:29`).

E. Headers with no includer: `include/CommonMath.hlsl` (self-documented `:9-10`),
`ps/SSAO.hlsli`, `include/colorSpace.hlsl` (only consumer is the dead `unifiedPipe.hlsl`).

F. Binaries with no source (cannot be rebuilt): `SMAA.cso` (only `SMAA.hlsli` exists),
`customBuildingVS.cso`, `GTAIVVehicle_vs/ps.cso`, `GTAIVBuilding_ps.cso` (documented frozen at
`resource.rc:12-14`), and `GTAIVForwardPlus_vs/ps.cso` (no source, not embedded).

G. Build artifacts committed in the source tree (`shaders/`): `GTAIVBuilding_ps.cso`,
`GTAIVVehicle_ps.cso`, `GTAIVForwardPlus_ps.cso`, `normMapBuildingPS.cso`,
`normMapVehiclePS.cso`, `GTAIVBuilding_vs.cso`, `GTAIVVehicle_vs.cso`,
`GTAIVForwardPlus_vs.cso`. Also stale build scripts: `shaders/shaders.bat` (compiles every
`.hlsl` at `/E main`, would overwrite multi-entry CSOs) and `ps/compile_smaa.bat` (hardcoded
`E:\dev(dave)\skygfx_plus_expIV` path).

H. Empty directories: `shaders/ps/pc/.gitkeep`, `shaders/vs/pc/.gitkeep`.

---

Fix type: audit | Duration: 20:14:20-20:44:02 UTC | Files: docs/reports/deep-audit-shaders.md
