# Baseline parity - PostFX chain, water and effects

Date: 2026-12-23 · Lane: read-only (this report is the only write)
Project: `C:\Dev\shaisse_hub\skygfx_plus`

Goal: before any PostFX/water overhaul, record which techniques are verified
clones of the real game and which are replacements/additions.

## Sources and method

- **Vanilla truth**: `E:\SDKs\gta-reversed\source\game_sa\PostEffects.cpp`,
  `WaterLevel.cpp` (file:line below), with the exe addresses the reversed source
  itself annotates (`// 0x7046E0` etc. from its `InjectHooks`). These are GTA SA
  v1.0 US addresses.
- **Hook/site addresses in our build**: `src/core/main.cpp:702-716`,
  `src/core/main_hooks.cpp:549-552`.
- **Ours**: `src/render/postfx.cpp`, `postfx_temporal.cpp`, `waterPipe.cpp`,
  `water_profile.cpp`, `water_upload.cpp`, `water_resources.cpp`,
  `water_body.cpp`, `src/core/main_scene.cpp`, `src/core/main_config.cpp`.
- **Prior repo reports** (cited, not re-derived): `docs/reports/fusionfix-postfx-asm.md`,
  `docs/reports/fusionfix-water-asm.md`, `docs/reports/atom-07-postfx.md`,
  `docs/reports/deep-audit-postfx-passes.md`, `docs/reports/radiosity-port-map.md`.
- **Not available**: the vanilla `CPostEffects::Radiosity` (0x702080) body is not
  reversed (`PostEffects.cpp:889-891` is `plugin::Call`), most water render
  functions are `plugin::Call` (`WaterLevel.cpp:49-50, 642, 647, 660, 766, 798, 803`),
  and no PS2/PSP/Xbox binaries are in the repo. Those rows are marked **[INF]**.

Legend - verdict: **EXACT** = same exe function/identical constants ·
**EQUIVALENT** = reimplemented, same technique and visible result [INF where the
vanilla body is unreversed] · **DIFFERS** = both exist but the output is not the
same · **MISSING** = no counterpart in vanilla (new feature), or named per row.
**[INF]** = inference not proven by source.

---

## 1. Parity table

| Technique | Vanilla truth (addr or file:line) | Ours (file:line) | Verdict | If DIFFERS: what differs and the risk |
|---|---|---|---|---|
| **Front-buffer copy** (camera raster -> `pRasterFrontBuffer`) | `CPostEffects::Render` 0x7046E0: `RwCameraEndUpdate` / `RwRasterPushContext` / `RwRasterRenderFast` / `Pop` / `RsCameraBeginUpdate` (`PostEffects.cpp:913-916`); buffer created in `SetupBackBufferVertex` 0x7043D0 (`:90-141`) via `RasterCreatePostEffects` 0x700C90 (`:357-359`) | `UpdateFrontBuffer` `postfx.cpp:1478-1546`, blit `:1452-1475` (same call sequence) | **EQUIVALENT** | Ours adds a screen-size mismatch guard (`:1498-1505`), per-window coalescing (`:1509-1517`) and an SEH fence (`:1463-1474`). Risk: coalescing changes *how many* copies run per frame; every pass in the chain depends on the "front buffer is current" invariant, so a missed `UFB_MarkCameraDirty` shows a stale frame [INF from `:1421-1445`]. |
| **Colour filter draw (PC/NONE)** | `CPostEffects::ColourFilter` 0x703650 (`PostEffects.cpp:858-886`): two `RwIm2DRenderIndexedPrimitive` passes over the front buffer, SRCALPHA/ONE, pass1 then pass2 | `cfPassVanillaPC` `postfx.cpp:5926-5929` -> `CPostEffects::ColourFilter` wrapper `:543` (EAXJMP 0x703650) | **EXACT** | - (the draw is the exe's own function). |
| **Colour-filter input colours** | `Render` 0x7046E0: `CTimeCycle::GetPostFxColors`, vision override, `gfLaRiotsLightMult`, player-light `colorMultFactor` (`PostEffects.cpp:924-951`) | Same rgb1/rgb2 arrive at the hook; then modified: PS2->PC conversion `postfx.cpp:6169-6281` (alpha/2 at `:6204-6205`; SoftCompress + x0.5 + alpha doubling at `:6209-6271`), `rgb1Mult/rgb2Mult` `:6274-6280` | **DIFFERS** | Vanilla passes the timecyc colours untouched. Ours rescales them before the *same* filter runs: with `usePCTimecyc=0` (default, `main_config.cpp:1460`) the PC filter gets PS2-gamma-compressed, half-brightness RGB; with `usePCTimecyc=1`/PBR only alpha is halved. Risk: colour-filter strength/tint cannot be compared with the vanilla screenshot baseline; any parity test must set `usePCTimecyc=1`, `rgb1Mult=rgb2Mult=1` first. |
| **Colour filter - PS2 variant** | none in this exe (only 0x703650 exists); PS2 console build not in repo | `ColourFilter_PS2` `postfx.cpp:3453`, dispatched `:5931-5934` | **DIFFERS** (no PC counterpart) | Port of the PS2 screen filter. Risk: no source of truth in the repo, so "parity" is unprovable here; it is also fed the converted colours above. |
| **Colour filter - Mobile variant** | none in this exe | `ColourFilter_Mobile` `postfx.cpp:3364`, dispatched `:5936-5940` | **DIFFERS** (no PC counterpart) | Same as above; also gated by `UG_mod` (`:5938`). |
| **Colour filter - III / VC / VCS variants** | none in this exe (they are GTA III/VC/VCS techniques) | `cfPassIII` `:5942-5945`, `cfPassVC` `:5947-5950`; table `:5980-5990` | **DIFFERS** (cross-game ports) | III/VC trails shaders, not SA techniques. Risk: these are the only paths where `ColourFilter_Generic` (`:2714-2755`) owns the blend block manually; the comment at `:2727-2734` records a past leak (ONE/ZERO inherited from the grading pass). |
| **Colour filter - GTAIV** | none (no such filter in SA) | `cfPassGTAIV` `:5960-5978` - bypasses the filter entirely (`:5967-5972`) | **MISSING** (no filter) | Named "GTAIV" but applies nothing at shipped defaults. Risk: `ivMode` naming suggests an IV look that is not there (`fusionfix-postfx-asm.md:268` reaches the same conclusion for the IV filter). |
| **Colour filter - Modern + tonemap** | none: SA is an LDR game; the only postfx is the additive two-pass filter (`PostEffects.cpp:858-886`) | `cfPassModern` `:5952-5958` -> `ColourFilter_Modern` `:2758` (grading + `TonemapPass`); forced for PBR (`:6372-6373`, `main_config.cpp:957, 1445-1453`) | **MISSING** in vanilla (new) | Not a clone: adds grading matrix, Hable/RAGE tonemap, sRGB encode. Risk: **this is the default path** (see §3), so every baseline capture by default is already one full tonemap away from vanilla. |
| **YCbCr colour-space filter** | game global `m_bYCbCrFilter` exists; no reversed body in `PostEffects.cpp` (not among the reversed functions) | `DrawFinalEffects` block `postfx.cpp:6574-6620+`, matrices `:6511-6523`; default off (`main_config.cpp:1528`) | **EQUIVALENT [INF]** | Same RGB<->YCbCr round trip with luma/Cb/Cr scale+offset, reimplemented with fixed-function matrices. Risk: unverifiable arithmetic vs the exe; off by default so low risk. |
| **Radiosity - classic (PS2 look)** | `CPostEffects::Radiosity` 0x702080, called from `Render` `:955` and `:1004-1017`; body not reversed (`PostEffects.cpp:889-891`) | `RadiosityBody` `postfx.cpp:2435`, classic branch `:2501-2694` (downsample ping-pong, `D=2D-limit`, additive composite `:2649-2667`) | **EQUIVALENT [INF]** | Same documented PS2 technique (downsample passes then `2*blurred - limit`, then additive `intensity`). Risk: our composite uses `intensity/4` as vertex alpha (`:2661-2664`) and a single additive pass (`:2665-2666`) where the original loops render passes; the UV correction (`m_RadiosityFilterUCorrection`, `:2583-2586`, `:2352-2372`) is the only evidence of the original sampling grid [INF]. |
| **Radiosity - shader path (default mode)** | 0x702080 (fixed-function) | `Radiosity_shader` `postfx.cpp:2173-2426` (`blurPS` V+H, `radiosityPS` bright-pass composite `:2315-2380`), selected when `config->radiosity==1` (`:2496-2498`), which is the INI default (`main_config.cpp:1474-1479`) | **DIFFERS** | Replaces the fixed-function combine with programmable bright-pass (`limit/255`, `intensity/255*weight` `:2346-2349`) + 10-tap blur + optional AO gate (`:2275-2298`) + iteration falloff (`:2248-2251`). Risk: numeric look cannot match the classic path (different clamp/threshold math), and it silently reads the SSAO buffer when `radiosityAO=1`, coupling it to the depth pipeline. |
| **Radiosity - VCS trails** | none (PSP/VCS feature; not in SA) | `Radiosity_VCS` `:1731`, `Radiosity_VCS_init` `:1621`, `Blur_VCS` `:1908`, dispatched `:2474-2479` | **MISSING** in vanilla (new) | Adds a 256x128*x trails buffer and REVSUBTRACT/blur/accumulate passes. Risk: it replaces the whole radiosity stage when `vcsTrails=1` and forces `COLORFILTER_VCS` blur coupling (`:2476-2477`); the `radiosity-port-map.md:26-31` map documents the buffer/quad slots it owns. |
| **Darkness filter** | `CPostEffects::DarknessFilter` 0x702F00 (`PostEffects.cpp:850-855`), call site `:953-955` | Hooked at 0x704D48 (`main.cpp:705`) -> `DarknessFilter_fix` `postfx.cpp:2707-2711` = game's `DarknessFilter` (`:530` EAXJMP 0x702F00) + `UpdateFrontBuffer()` | **EQUIVALENT** | Adds a front-buffer sync after the vanilla quad. Risk: the extra copy happens even when nothing later reads it (perf only); the vanilla radiosity that follows the darkness filter (`PostEffects.cpp:955`) is now our radiosity (rows above). |
| **Grain** | `CPostEffects::Grain` 0x7037C0 (`PostEffects.cpp:800-842`): 256x256 raster (`:16, :65-72`), reseeded each call, UV 1.5x (`:822`), blend DESTCOLOR/SRCALPHA | Hooked at 4 call sites (0x704F59/0x704EE8/0x705078/0x705091, `main.cpp:709-716`) -> `Grain_PS2` `postfx.cpp:3684-3736`; `grainFilter` default = PC (`main_config.cpp:1434-1459`) so it calls vanilla `Grain` (`:3688-3691`) | **EXACT** (default) | The PS2 variant (`grainFilter=0`, `:3694-3735`) generates a 64x64-texel R3000-style field (`:3698-3704`) and uses DESTCOLOR/SRCALPHA (`:3723-3724`) - **DIFFERS** from the 256x256 vanilla texture. Risk: `grainEnable=0` (`main_config.cpp:1588` default 1) would suppress even the vanilla grain (`:3686-3687`). |
| **Film grain (extra pass)** | vanilla `Grain` above is the only grain | `DrawFilmGrain` `postfx.cpp:5542-5575` (procedural hash shader), gated `grainIntensity>0` (`:5549`), default 0 (`main_config.cpp:2082`) | **MISSING** in vanilla (new) | Runs *in addition to* the vanilla grain when enabled. Risk: double grain unless the legacy path is disabled. |
| **Night vision** | `CPostEffects::NightVision` 0x7011C0 (`PostEffects.cpp:554-576`), call `:988-992` | Hooked 0x704EDA (`main.cpp:711`) -> `NightVision_PS2` `postfx.cpp:3641-3670`; `nightVision` default PC -> vanilla (`:3644`) | **EXACT** (default) | PS2 variant only if `nightVision=PS2`. |
| **Infrared vision** | `CPostEffects::InfraredVision` 0x703F80 (`PostEffects.cpp:613-655`), call `:997-1000` | Hooked 0x704F4B (`main.cpp:708`) -> `InfraredVision_PS2` `postfx.cpp:3603-3639`; default PC -> vanilla (`:3606`) | **EXACT** (default) | - |
| **Radial fog** | `CPostEffects::Fog` 0x704150 (`PostEffects.cpp:711-758`), call `:920-922` | Not hooked; vanilla runs unchanged | **EXACT** (untouched) | - |
| **Heat haze** | `HeatHazeFX` 0x701780 (`PostEffects.cpp:544-546`), init 0x701450 (`:474-541`), call `:1038-1050` | Not hooked; vanilla runs unchanged | **EXACT** (untouched) | - |
| **CCTV** | `CPostEffects::CCTV` 0x702F40 (`PostEffects.cpp:761-797`), call `:1077-1079` | Not hooked; vanilla runs unchanged | **EXACT** (untouched) | - |
| **SpeedFX** | `CPostEffects::SpeedFX` 0x7030A0 (`PostEffects.cpp:845-847`), call `:958-984` | Not hooked; vanilla runs unchanged | **EXACT** (untouched) | - |
| **Underwater ripple** | `UnderWaterRipple` 0x7039C0 (`PostEffects.cpp:412-465`), call `:1052-1075` | Not hooked; vanilla runs unchanged | **EXACT** (untouched) | - |
| **Motion blur** | none in SA (SpeedFX is a different radial streak, `PostEffects.cpp:845`) | `DrawMotionBlur` `postfx_temporal.cpp:605` (camera velocity + velocity-buffer reprojection), called `postfx.cpp:6467`; preset-seeded (`main_config.cpp:1557`), fresh INI writes 0 (`main_config.cpp:2225`) | **MISSING** in vanilla (new) | Not a clone of SpeedFX. Risk: it reads `g_ssaoDepthTex` (`postfx_temporal.cpp:607`) which is building-only quarter depth when the prepass is on (`deep-audit-postfx-passes.md` #2). |
| **Height fog** | none: SA has only the radial cloud-quad fog (`PostEffects.cpp:711-758`) and timecycle distance fog | `DrawHeightFog` `postfx.cpp:10803-11050`, gated `heightFogEnable` (`:10807`), default off (`main_config.cpp:1675`) | **MISSING** in vanilla (new) | Exponential height fog from INTZ depth (`:10921`), timecycle horizon colour (`:10864-10867`). Risk: stacks on the game's own distance fog (comment `:10840-10841`); needs `g_ssaoDepthTex` (`:10828`). |
| **God rays / sun shafts** | none in SA postfx (sun glare is `CCoronas`, a separate system) | `DrawGodRays` `postfx.cpp:11051`, `DrawSunShafts` `:5255`; defaults off (`main_config.cpp:1685, 2074`) | **MISSING** in vanilla (new) | Screen-space radial blur from projected sun. Risk: uses raw `_RwD3D9D3D9ViewTransform`/`ProjTransform` (`:11080-11093`) - no camera-scope, so a sub-render camera would misplace the sun [INF]. |
| **SSAO** | none in SA | `DrawSSAO_Overhaul` `postfx.cpp:7766`, dispatched `:6116-6121`; default from preset, fresh INI leaves it unset -> off (`main_config.cpp:2216`) | **MISSING** in vanilla (new) | Quarter-res SSAO + temporal + bilateral. Risk: its depth alias is the hub of 5 consumers (`deep-audit-postfx-passes.md` #2, §2). |
| **SMAA** | none in SA | `DrawSMAA` `postfx.cpp:9968`, called from `DrawFinalEffects` `:6546`; default off (`main_config.cpp:2224`) | **MISSING** in vanilla (new) | 3-pass SMAA + temporal resolve. Risk: documented correctness issues - previous-frame depth is current-frame depth, building-only depth source (`deep-audit-postfx-passes.md` #1, #2). |
| **FXAA3** | none in SA | `DrawFXAA3` `postfx.cpp:5580-5620`, slot `:6560-6565`; default off (`main_config.cpp:2081`) | **MISSING** in vanilla (new) | Console-lite FXAA3. Risk: low (mutually exclusive with SMAA, `:5585-5592`). |
| **Bloom** | none in SA | `DrawBloom` `postfx.cpp:5405`; default off (`main_config.cpp:2066`) | **MISSING** in vanilla (new) | Multi-mip pyramid. Risk: own RTs (`:4916-4975`) must be released on device reset. |
| **Depth of field** | none in SA | `DrawDOF` `postfx.cpp:5322-5393`; default off (`main_config.cpp:2053`) | **MISSING** in vanilla (new) | CoC + bokeh + tent + combine. Risk: unsigned window CoC (`atom-07-postfx.md:275`). |
| **Chromatic aberration** | none in SA | `DrawChromaticAberration` `postfx.cpp:5507`; default 0 (`main_config.cpp:2085`) | **MISSING** in vanilla (new) | Low risk (off by default). |
| **Normal buffer** | none in SA | `DrawNormalBufferToTexture` `postfx.cpp:8827`; gated `normalBufferEnable` (`:6095-6098`) | **MISSING** in vanilla (new) | Feeds SSAO/pipe chain; another depth-sized RT to keep alive across Reset. |
| **Water surface rendering** | `CWaterLevel::RenderWater` 0x6EF650 (`WaterLevel.cpp:801-804`); flush sites 0x6E8790/0x6E8EF1/0x6E91E4/0x6E9963 intercepted (`main_hooks.cpp:549-552`; which reversed function each site belongs to is [INF] - the function is not in `WaterLevel.cpp`); two layers per poly (`WaterLevel.cpp:283-286, 483-486`), layer tex shift/size (`:214-220`), textures waterclear256/seabd32/waterwake (`:151-166`) | Hook `main_scene.cpp:1255-1300` -> `waterPipe_setRenderState` `waterPipe.cpp:321-516`, `WaterSetDrawState` `water_upload.cpp:215`, styles `waterPipe.cpp:56-92`, profiles `water_profile.cpp:14-106` | **DIFFERS** | Geometry and vertex stream stay vanilla (the same `TempVertexBuffer` is drawn, `main_scene.cpp:1292-1294`), but shading is a full replacement: our VS/PS, static scrolling detail normals, timecycle colours, optional scene/depth-copy refraction (`waterPipe.cpp:376-440`). Vanilla's two-layer water textures are not sampled - our own procedural detail/foam textures are (`water_resources.cpp:319, 425`). Risk: default is ON (`waterParallaxEnable` default 1, `main_config.cpp:1786`; `waterQuality=3`, `:1819`), so the default water is never the vanilla look; a vanilla-parity baseline requires `waterParallaxEnable=0`. |
| **Water wave field** | `CalculateWavesOnlyForCoordinate` 0x6E6EF0 (`WaterLevel.cpp:664-723`): 3 sine waves (5000/3500/3000 ms), normal derivatives, `colorMult = max(glare,0)*0.65+0.27` (`:721`), `glare` (`:722`) | `Water_VS` Gerstner (`water_upload.cpp:307-323`; height default 0, `main_config.cpp:1825`), detail-map scrolling normals (`water_profile.cpp` rows) | **DIFFERS** | Our normal field is a static mip-mapped detail texture, not the game's wave sum; the game's `colorMult/glare` modulation is not reproduced as such. Risk: the 3-wave normal animation on the surface is lost (gameplay buoyancy still uses the vanilla function - untouched). `fusionfix-water-asm.md:344-347` ranks the same "animated normal field" gap for the RAGE port. |
| **Water colour / alpha** | `GetWaterColorForRendering` (`WaterLevel.cpp:223-231`): `real *= 0.577`, `alpha = WaterLayerAlpha[layer]`; per-layer tex info `:214-220` | Timecycle colour in `water_upload.cpp:390-423`: `tc.water*0.65+0.27` (`:401-403`), shallow lift (`:407-409`), alpha from `tc.waterA` (`:413-414`), luma floors (`:426-431`). Vertex colours (incl. vanilla 0.577/layer alpha) still arrive via COLOR0 (`Water_VS.hlsl:68, 176`) | **DIFFERS** | Two colour paths coexist: the vanilla vertex colour (with 0.577 and per-layer alpha) and our timecycle uniform colour (without 0.577). Risk: the `0.65+0.27` quirk our comment attributes to `0x6E716B` is also exactly the wave `colorMult` in `WaterLevel.cpp:721` - the attribution may be conflating two stages [INF]; a baseline must pin `waterUseTimecycle` and document which colour path the PS actually weights. |
| **Water textures** | waterclear256, seabd32, waterwake from particle.txd (`WaterLevel.cpp:151-166`, shutdown `:182-190`) | Procedural detail normal `EnsureDetailNormalTex` `water_resources.cpp:319`, foam `:425`; scene/depth copies `:222, :205` | **DIFFERS** | None of the three vanilla rasters are read by our PS [INF from the binds in `water_upload.cpp` stages mask `waterPipe.cpp:455-458`]. Risk: the vanilla layer textures are the SA water identity; losing them makes A/B against vanilla impossible without disabling the pipe. |
| **Water fog volumes** | `SetUpWaterFog` 0x6EA9F0 (`WaterLevel.cpp:615-638`), `RenderWaterFog` 0x6E7760 (`:657-661`) | Not hooked | **EXACT** (untouched) | - |
| **Water styles / quality tiers** | one style, no tiers (all `WaterLevel.cpp`) | `waterStyle` Xbox/IV/V/GTA5 (`waterPipe.cpp:56-92`, `water_profile.cpp:61-106`), `waterQuality` 0-3 (`waterPipe.cpp:353-358`); defaults Xbox/3 (`main_config.cpp:1812-1819`) | **MISSING** in vanilla (new) | Style selects shader entry + preset; quality gates copies. Risk: profiles are pinned by static_asserts (`water_profile.cpp:118-270`) against literals - any overhaul of the literals must update both sides or the build fails (that is the intended tripwire). |
| **Water body classification** | none in SA | `WbClassifyFlush` `water_body.cpp:452-474`, `waterBodyClassify` gate `waterPipe.cpp:477` | **MISSING** in vanilla (new) | Rewrites the Im3D normal channel with body codes before the draw (`water_body.cpp:469-471`). Risk: it mutates the game's vertex buffer; the comment at `waterPipe.cpp:460-467` documents that this must only happen on a flush that our shader will consume. |

Counts: **EXACT 10** (colour-filter draw, grain, night vision, infrared, radial fog,
heat haze, CCTV, SpeedFX, underwater ripple, water fog) · **EQUIVALENT 4** (front
buffer, darkness filter, radiosity classic [INF], YCbCr [INF]) · **DIFFERS 9**
(colour-filter inputs, 3 platform filter variants, radiosity shader, water
surface/waves/colour/textures) · **MISSING 16** (new effects with no vanilla
counterpart, plus the GTAIV filter which applies nothing).

---

## 2. Five techniques most at risk in an overhaul

1. **Radiosity** - three reimplemented paths (`postfx.cpp:2173`, `:2435`,
   `:1731`), the default mode is the shader one (`main_config.cpp:1474-1479`),
   the vanilla body is unreversed (`PostEffects.cpp:889-891`), and the AO gate
   couples it to the SSAO depth alias (`postfx.cpp:2275-2298`). There is no way
   to prove parity numerically today [INF].
2. **Water surface** - the default path fully replaces vanilla shading
   (`waterParallaxEnable` default 1, `main_config.cpp:1786`), hooked into the
   game's own flush (`main_hooks.cpp:549-552`), with 4 styles x 4 tiers and a
   profile table pinned by static_asserts (`water_profile.cpp:118-270`). Vanilla
   layers/textures/waves are not reproduced (rows above).
3. **Colour-filter input colours** - the PC filter is exact, but the colours
   handed to it are converted (`postfx.cpp:6169-6281`) before the exe function
   runs, so a baseline can differ from vanilla even with `colorFilter=PC`.
4. **Modern filter + tonemap + auto-exposure** - it is the default (PBR
   pipeline default, `main_config.cpp:920`, forced MODERN `:957, 1445-1453`),
   has no vanilla counterpart (`PostEffects.cpp:858-886` is the only postfx),
   and its exposure history is fed by `LuminanceAdapt` (`postfx.cpp:1258-1408`).
5. **SMAA temporal / depth plumbing** - off by default (`main_config.cpp:2224`)
   but the documented defects are structural: current-frame depth used as
   previous-frame history and a building-only quarter-res depth source
   (`deep-audit-postfx-passes.md` #1 and #2, `postfx_temporal.cpp:151-255`,
   `postfx.cpp:8937-8957`).

## 3. Is the default path a faithful clone?

**No, not as shipped.** With no INI, `pipeline` defaults to PBR
(`main_config.cpp:920`), which forces `colorFilter=MODERN`
(`main_config.cpp:957, 1445-1453`; `postfx.cpp:6372-6373`), so the default
colour-filter slot runs our grading + tonemap (`postfx.cpp:2758`, `:5952-5958`),
not the vanilla two-pass additive filter. Water defaults to our custom pipe with
`waterParallaxEnable=1` (`main_config.cpp:1786, 1812-1819`), not the vanilla
water renderer.

What *is* faithful by default:

- The exe's own postfx functions still run (through our call-site wrappers, which
  dispatch back to them at shipped defaults): Fog, HeatHazeFX, CCTV, SpeedFX,
  UnderWaterRipple, NightVision/InfraredVision and Grain (the last three because
  `nightVision`/`infraredVision`/`grainFilter` default to PC,
  `main_config.cpp:1434-1459`), plus water fog.
- The front-buffer copy is the vanilla primitive (`postfx.cpp:1452-1475` vs
  `PostEffects.cpp:913-916`).
- With `colorFilter=PC` or `None`, the colour-filter draw itself is the exe
  function (`postfx.cpp:5926-5929`).

To get a faithful baseline for any overhaul, a capture config needs at minimum
`pipeline=PS2` (or any non-PBR pipeline) + `colorFilter=PC` + `usePCTimecyc=1` +
`rgb1Mult=rgb2Mult=1` + `waterParallaxEnable=0` + `radiosity=PS2` + the extra
effects off. That exact combination is the parity harness the current tree
lacks.
