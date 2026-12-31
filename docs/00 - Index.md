# SkyGFX Plus — Map of Content

> **GTA San Andreas Enhanced Edition** — A modern rendering overhaul built on [[Project Lineage|aap's skygfx]].
> Hybrid deferred→forward pipeline moving toward forward+. All code in one ASI, all features toggleable via INI.

---

## Start Here
- [[MASTER-TODO]] — Single index of open work: active programs, open regressions, audit FIX items, backlog

## Architecture
- [[Project Paths]] — All SDK/game/script paths in one place
- [[Project Lineage]] — aap → junior → skygfx_plus evolution, feature parity matrix, key decisions
- [[Build System]] — fix_build.py, MSVC/SDK setup, shader compilation
- [[INI Configuration]] — All 100+ config fields, quality presets, INI blocks, unified pipeline keys
- [[Debug Tools]] — Hotkeys, profiling, crash handler
- [[Feature Hook Pattern]] — How to add new features (template)
- [[Backwards Compatibility]] — Compatibility matrix, verified INI keys across all three codebases
- [[Three-Codebase Comparison]] — Complete aap / junior / skygfx_plus side-by-side reference
- [[Roadmap to Ultimate Mod]] — Six-phase development plan

## Rendering Pipeline
- [[Vehicle Pipeline]] — All 11 vehicle pipe modes (PS2 through Modern PBR)
- [[VehiclePBR Modern]] — Unified PBR vehicle shader (GGX/Smith/Schlick)
- [[Building Pipeline]] — PS2, PC/Xbox, GTAIV, PBR building pipes
- [[PostFX Pipeline]] — SSAO, SMAA, motion blur, color filters, SSS
- [[Weather Timecycle]] — Sky, sun, moon, clouds, lighting, GTA V-style expansion
- [[Water Rendering]] — Gerstner waves, PBR water, sky reflection, parallax
- [[Unified Pipeline]] — Forward+ approach with 4-pass pipeline
- [[Night and Infrared Vision]] — Special vision modes
- [[Radiosity]] — Fixed-function and shader-based radiosity
- [[GTA IV Mode]] — GTA IV filmic tonemapping, vignette, bloom

## Shaders
- [[Shader Architecture]] — Directory layout, compilation, loading, entry point catalog
- [[PBR Common]] — Shared GGX/Smith/Schlick functions include
- [[Glass Shader]] — Vehicle glass with Fresnel, tint system
- [[Color Grading]] — Three-point grading system
- [[Lens Effects]] — Distortion, chromatic aberration, grain
- [[BRDF Reference]] — Disney BSDF, Callisto, O3DE reference
- [[RW SDK Reference]] — RenderWare 3.7 function signatures, structs

## Systems
- [[Vehicle Classification]] — Per-vehicle paint, glass, tire detection
- [[Neo Vehicle Pipe]] — Neo pipe implementation
- [[Leeds Vehicle Pipes]] — Leeds/VCS engine pipes
- [[wheel_texture_atlas]] — Texture atlas system for vehicle wheels
- [[wheel_naming_convention]] — Wheel mesh naming standards
- [[wheel_lod_system]] — Wheel LOD management

## Status
- [[Implemented Features]] — What's done across all three codebases
- [[Future Features]] — What's deferred and what fits in SM3.0
- [[SkyGFX_Living_Systems_Database]] — Living systems reference

## Reference
- [[Credits]] — Contributors and academic references
- [[File Inventory]] — Every source/shader/resource file in skygfx_plus
- [[SDK Dependencies]] — SDK dependencies and versions
- [[RW SDK Integration Strategy]] — Full RW 3.7 .lib inventory, skin/MatFX/normmap APIs, integration plan

---

## Engine & Platform Knowledge
- [[GTA SA Design Document]] — Reconstructed GTA:SA engine design doc built from GTASource, gta-reversed and Plugin-SDK sources
- [[GTA SA Key Addresses]] — Key memory addresses for GTA SA 1.0 US (Hoodlum)
- [[GTASource Rendering Analysis]] — Walkthrough of Rockstar's GTASource rendering code (pipes, PS2 platform, model info)
- [[PS2 Rendering Pipeline]] — PS2 Emotion Engine / GS / VU1 rendering path in GTA San Andreas
- [[PS2 DMA and VU1 System]] — DMA channels and VU1 usage extracted from GTASource
- [[PS2 GS Register Reference]] — GS registers used by GTA SA, extracted from ScreenFX.cpp, dither.cpp and ps2all.cpp
- [[PS2 Screen Effects]] — PS2 screen filters and post-processing from Rockstar's ScreenFX.cpp
- [[PS2 to PC Porting Techniques]] — Porting PS2 rendering behavior onto the PC/D3D9 pipeline
- [[PS2 Xbox Feature Emulation Guide]] — Every PS2/Xbox rendering feature that differs from PC, with emulation approaches
- [[Xbox NV2A Rendering Architecture]] — Xbox NV2A vertex shaders, register combiners and RenderWare path
- [[PCSX2 Reverse Engineering Guide]] — PCSX2 debugger, GS dumps and VU traces for extracting PS2 rendering state
- [[RenderWare Plugin Patterns]] — RenderWare plugin patterns from re3/reVC, applied to SA normal mapping
- [[ReVC Shader System Reference]] — ReVC/librw shader system: D3D9 HLSL compiled to CSO, plus the OpenGL backend

## Rendering & Shader Deep-Dives
- [[Forward Plus Rendering]] — Forward+ (tiled forward) lighting for GTA IV-style buildings and vehicles in SM3.0
- [[Normal Mapping]] — RpNormMap plugin integration for player normal maps, with planned building/vehicle hooks
- [[Timecycle Fix]] — The three PC timecyc.dat bugs and the console-file fix
- [[SkyGFX Source Code Reference]] — Older architecture walkthrough of the skygfx DLL, hooks and pipeline layout
- [[RW_SDK_REFERENCE]] — Long-form RenderWare 3.7 SDK reference: local SDK paths, key structures, complete .lib inventory

## Guides & Operations
- [[DEBUG_PROTOCOL]] — How to diagnose a crash, visual corruption or perf complaint; log line classification
- [[DXVK Compatibility]] — DXVK installation via the bridge proxy, recommended settings, known issues
- [[Performance Tuning]] — Per-feature GPU cost and tuning guidance for SSAO, SMAA, Forward+, SSS and pipes
- [[test-plan]] — Systematic manual test plan: toggle each effect on/off, verify, range-check

## Forensics & Fix Logs
- [[Crash Analysis - normmap_stubs and config shift]] — Dual crash 0x4C9FB5 / 0x40890A during CGame::Initialise: normmap_stubs symbol conflicts and config struct shift
- [[FIXLOG_PBR_NullFrame_Deref]] — NULL frame / NULL light dereference in custom PBR pipelines: symptom, root cause, fix

## Roadmaps & Programs
- [[Crysis 1 Feature Parity Roadmap]] — Long-term Crysis 1 parity matrix and phased plan; MASTER-TODO maps the 15 goals into backlog-100 §I as C1-C15

## Subdirectories
- `plans/` (17) — execution programs, merge matrices and lane plans; current states are tracked in [[MASTER-TODO]]
- `obsidian/` (33) and `obsidian-vault/` (45) — Obsidian exports of the same knowledge base (flat notes vs vault layout)
- `reports/screenshots/` (3) — screenshot-based reports
- `research/youtube/` (1) — ingested YouTube transcript on radiance cascades
- `superpowers/plans/` (2) and `compose/plans/` (1) — completed implementation plans, annotated 2026-12-20 with retroactive checkboxes

---

## Stale - needs owner update

Flagged only; content was not changed. Each entry has a status claim that contradicts [[MASTER-TODO]] or the current tree/build.

Checked 2026-12-20 (L67): all five entries previously listed here were resolved in their owner docs by appending a dated status note - `plans/imgui-full-recovery.md` (Wave 0 DONE per §1), `plans/visual-corruption-20-lane.md` (§1 `historical`), `plans/effects-menu-overhaul.md` (superseded by the ImGui program), `Future Features.md` (normal map code is in the build, `build/skygfx.vcxproj:396-397`, `main.cpp:2632`), `SkyGFX_Living_Systems_Database.md` (W2 PostFX passes DONE). Nothing stale remains in this section.
