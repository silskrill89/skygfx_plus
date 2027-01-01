# Implemented Features

> **Status note (2026-12-31):** this list pre-dates the source-coverage sweep. Three groups below
> are **not** live in the current tree — flagged inline: SMAA preset/predication keys (dead),
> SSS/skin/hair/vegetation enhancement keys (parsed + menu rows, **0 consumers** — see
> `docs/reports/spec-match-audit.md` §3.2 I6), and the `fix_build.py` build entry (superseded by
> `tools/fast_build.py`). Preset count is **17** (`skygfx.h:290` `NUM_PRESETS`), not 16.
> Canonical state: `docs/reports/source-coverage-map.md`.

## Rendering
- **PBR Vehicle Shader** — GGX/Smith/Schlick, metallic energy conservation, clearcoat reflections, IBL
- **Vehicle Glass** — Schlick Fresnel, per-vehicle tint, sun lighting
- **Vehicle Rubber** — Tire-specific material
- **Car Paint Reflections** — Sphere env mapping, noise breakup
- **Environment Mapping** — PS2/PC/Xbox/Mobile/Neo/Leeds modes
- **Normal Buffer** — Stereo disparity faux normals (half-screen)
- **Cloud Shadow FBM** — Ground vehicle cloud shadows
- **Wind Animation** — Building wind shaders (inherited from junior)
- **Stochastic Texturing** — Grain-free detail maps (inherited from junior)
- **Adaptive Tonemap** — Hable filmic with timecycle-driven exposure, toe, and grade

## Vehicle System
- **All 11 Vehicle Pipes** — PS2 through Modern PBR, backwards compatible
- **Per-Vehicle Classification** — Paint, glass, tire, headlight/taillight detection
- **Glass Tint System** — Taxi/cop/gang/lowrider/casual tint profiles
- **Wheel Extender** — Extended wheel system with LOD management
- **Vehicle Registry** — Model ID mapping and shader assignment

## Building Pipeline
- **4 Building Pipes** — PS2, Xbox/PC, GTAIV, PBR (timecycle ambient, no hardcoded floor)
- **Wind Animation** — Building wind shaders (PS2 + Xbox)
- **Stochastic Building Shaders** — Grain-free detail for buildings
- **Sphere Map Buildings** — Sphere-mapped environment mapping

## Anti-Aliasing
- **SMAA** — `smaaEnable` only; quality is an internal constant (`smaaPreset` is **not parsed** — `skygfx.h:455` padding)
- ~~**SMAA Predication** — Depth-based edge detection~~ **stale**: `smaaPredication` is not parsed (`skygfx.h:456` padding)

## Ambient Occlusion
- **SSAO** — Hemisphere-oriented with normal buffer
- **SSAO Quality** — Configurable radius, power, kernel, samples

## Post-Processing
- **Motion Blur** — Burnout Paradise-style speed blur
- **Height Fog** — Crytek exponential height fog with depth-based world reconstruction (Phase F)
- **God Rays** — Screen-space radial blur toward sun (Phase F)
- **SSS Post-Process** — Screen-space skin translucency blur *(key `sssPostProcessThreshold` is retired — no consumer)*
- ~~**Skin Enhancement**~~ — **keys inert**: `skinWrapFactor`, `skinSpecularPower/Strength`, `sssSkinIntensity` have 0 consumers
- ~~**Hair Enhancement**~~ — **keys inert**: `hairAnisotropicPower/Strength`, `hairSSSStrength` have 0 consumers
- ~~**Vegetation Enhancement**~~ — **keys inert**: `vegetationAmbientBoost`, `vegetationSSSStrength`, `sssVegIntensity` have 0 consumers
- **Pipe Chain** — 4-pass post-processing chain
- **Color Filters** — PS2, PC, Mobile, III, VC, VCS, GTAIV (8 filters)
- **GTA IV Filmic Tonemapping** — Hable curve, luminance-only
- **Adaptive Tonemap** — Hable/Uncharted2 with scene-adaptive exposure, toe, and grading
- **Grain Filter** — Film grain
- **Infrared / Night Vision** — Special vision modes
- **VCS Trails** — Light trail effects
- **III Trails** — GTA III trail effects
- **Color Grading** — Mobile-style grading
- **Contrast Adjustment** — Screen contrast control

## Sun / Corona Controls
- **Sun Corona Intensity** — PS2→PC D3D9 modulate fix (sunCoronaIntensity, default 0.4)
- **Sun Core Intensity** — PS2→PC D3D9 modulate fix (sunCoreIntensity, default 0.6)
- **Corona Z-Test Toggle** — PS2 vs PC depth testing (coronaZtest)
- **Vehicle Sun Glare** — Per-surface specular glare (sunGlare toggle)

## Weather / Timecycle
- **GTA V-style Sky** — Dynamic sky rendering
- **Weather Expansion** — Sun, moon, clouds, lighting overhaul
- **Weather Timecycle** — Configurable time-of-day lighting

## Water
- **Parallax Water** — Parallax-mapped water surface
- **Neo Water Drops** — Rain drop effects
- **Neo Blood Drops** — Blood drop effects

## Quality System
- **Quality Presets** — LOW/MED/HIGH/ULTRA with sensible defaults
- **Game Presets** — 17 pre-configured game presets (`NUM_PRESETS`, incl. Vanilla + Vanilla+QoL)
- **Config Profiles** — INI cycling via named config slots written as `skygfxN.ini` (`debugmenu_ui.cpp:2165`)

## Build
- **fast_build.py** — Auto-detect SDK, compile shaders, MSBuild, deploy (`fix_build.py` is the superseded predecessor)
- **Guard against multiple CreateShaders calls**
- **Bundled shader support** — Multiple entry points per HLSL

## Infrastructure
- **Debug Menu** — Dear ImGui-based debug overlay
- **Debug Logging** — File-based logging
- **Performance Timers** — QueryPerformanceCounter profiling
- **Crash Handler** — Exception handling with diagnostics
- **SAMP Compatibility** — Multiplayer fix
- **Shared Memory Bridge** — IPC bridge for external tools

## Recent (2026-12-31 wave; several items unbuilt/runtime-unverified)

- **Shadow Map mode (M5)** — `shadowMode=3` implemented as single-cascade sun shadow map (R32F+D24S8, 4-tap Poisson PCF, building+vehicle casters) + `shadowStyle` resolver (`auto/legacy/modern/mcla/gtaiv/gtav`); see `docs/reports/shadow-system-mcla-rage.md`.
- **Distance fog vanilla match** — hybrid vanilla-linear/Koschmieder height-fog curve; see `docs/reports/fog-vanilla-match.md` (builds on `distance-fog.md`).
- **Smog restore** — see `docs/reports/smog-restore.md`.
- **Yellow/drab foliage fix** — hue-preserving luma PostGrade (per-channel contrast no longer crushes olive B); see `docs/reports/yellow-foliage-drab.md`, `saturation-parity.md`.
- **Vehicle presets/styles** — vehicle style resolver/presets (MCLA/GTAIV/GTAV/modern); see `docs/reports/vehicle-presets-mcla.md`, `vehicle-unification.md`.
- **Menu parity + GTA V-style overlay** — missing key rows surfaced + full-screen settings overlay; see `docs/reports/menu-parity-gtav.md`.
- **INI slimming** — fix-key purge (QOL/FEATURE kept, dead/fix keys baked/retired); see `docs/reports/ini-slimming.md`.
- **Corona/shield refactor** — analysis + tidy; see `docs/reports/corona-shield-refactor.md`.

## See Also
- [[Future Features]] — What's deferred
- [[Backwards Compatibility]] — All INI settings verified
- [[Roadmap to Ultimate Mod]] — Development roadmap
