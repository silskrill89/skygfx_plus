# AGENTS.md — skygfx_plus_expIV

> **What this file is.** Developer notes for SkyGFX Plus: architecture, build rules, shader
> register layout and conventions. **Everything needed to build, run and understand the project is
> in this repository** — C++ source, HLSL shaders, `build/skygfx.vcxproj` and the plain-Markdown
> pages under `docs/`.
>
> Sections marked **maintainer-local** (the *Knowledge System* below, and the LSAI / session-reuse
> notes in *Token Efficiency Rules*) describe optional tooling on the maintainer's own machine.
> **That tooling is gitignored, is NOT part of this repository, and is NOT required** to build,
> run, read or contribute to SkyGFX Plus — no SQL database, no SQLite index, no Obsidian vault,
> no MCP server and no agent harness. See the note at the top of *Knowledge System*.

## Project

GTA San Andreas graphics mod (ASI plugin). Replaces building/vehicle rendering pipelines with PBR shaders. DLL loaded via ASI loader. Hooks into RW 3.6 D3D9 pipeline baked into the game exe.

## Build

```bash
python tools/fast_build.py              # Smart incremental (default)
python tools/fast_build.py --fastest    # Skip detection, always build+deploy
python tools/fast_build.py --rebuild    # Clean full rebuild + deploy
python tools/fast_build.py --shaders    # Only compile HLSL → CSO
python tools/fast_build.py --launch     # Build + launch game
```

- **FXC**: `C:\Program Files (x86)\Microsoft DirectX SDK (June 2010)\Utilities\bin\x86\fxc.exe`
- **MSBuild**: VS2022 Enterprise at `C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe`
- **Deploy target**: `E:\games\gtasa_skygfx_plus\skygfx.asi`
- **Game dir**: `E:\games\gtasa_skygfx_plus`
- **Build output**: `build\Release\skygfx.dll` → renamed to `skygfx.asi`
- **Build log**: `premake_log.txt`
- **Diag log**: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`

## Shader Pipeline

HLSL → FXC (SM3.0: ps_3_0 / vs_3_0) → `.cso` → embedded in DLL via `Resource.rc`

- **Shader source**: `shaders/ps/`, `shaders/vs/`, `shaders/include/`
- **Compiled CSOs**: `resources/cso/`
- **Resource definitions**: `resources/resource.h`, `resources/resource.rc`
- **Multi-entry compilation**: `VehiclePBR_Modern.hlsl` compiles 7 entry points via `tools/fast_build.py` (multi_entry list): `main`, `main_specCarFx`, `main_mobileVehicle`, `main_building`, `main_rubber`, `main_normMapVehicle`, `main_ps2EnvSpecFx`
- **Include path**: shaders include via relative `../include/` from entry HLSL files
- **Critical include**: `PBR_Common.hlsl` (GGX/Smith/Schlick/Cloud shadow)

## Architecture

### Render Pipeline Mapping

```
PIPELINE_PBR(0)  → buildingPipe=BUILDING_PBR(3), vehiclePipe=CAR_MODERN(10), colorFilter=MODERN(8)
PIPELINE_PS2(1)  → buildingPipe=BUILDING_PS2(0),  vehiclePipe=CAR_PS2(0)
PIPELINE_XBOX(2) → buildingPipe=BUILDING_XBOX(1), vehiclePipe=CAR_XBOX(2)
PIPELINE_MOBILE(3) → vehiclePipe=CAR_MOBILE(4)
PIPELINE_GTAIV(4) → buildingPipe=BUILDING_GTAIV(2), vehiclePipe=CAR_GTAIV(9)
```

### Key Source Files

| File | Purpose |
|------|---------|
| `src/core/main.cpp` | DLL entry, INI config, pipeline switch, hooks |
| `src/render/buildingPipe.cpp` | Building render callbacks (PS2/Xbox/PBR) |
| `src/render/vehiclePipe.cpp` | Vehicle render callbacks (PS2/Xbox/PBR/modern) |
| `src/render/pipelinecommon.cpp` | Shared: matrix math, light uploads, `pipeUploadPBR()` |
| `src/render/pipeline_shaders.cpp` | Shader loader (`CreateShaders`) + shader-handle dispatch |
| `src/render/postfx.cpp` | PostFX chain: SSAO, colour filter, SSS blur, SMAA, radiosity |
| `src/render/shadow_system.cpp` / `.h` | Shadow style resolver (auto/legacy/modern/MCLA/IV/V), composes shadow levers into Config before facade apply |
| `src/render/vehicle_system.cpp` / `.h` | Vehicle style/material resolver (VehParams/VehRoute) for the Env/Modern PBR callback family |
| `src/skygfx.h` | Enums, config struct, all externs, debug macros |
| `src/rw/gta.h` | RW SDK globals (`pDirect`, `pAmbient`, `Scene`, `d3d9device`) |
| `src/rw/gta.cpp` | WRAPPER/EAXJMP declarations for RW SDK functions |

### PBR Shader Register Layout

Verified against `shaders/vs/buildingPBRVS.hlsl`, `shaders/vehiclePipeVS.hlsl` (`main_vehiclePBR` → `vehiclePBRVS.cso`), and `shaders/ps/VehiclePBR_Modern.hlsl` (2026-12-31).

**VS — buildingPBRVS (`shaders/vs/buildingPBRVS.hlsl`):**
- c0-c3: `combined` WVP matrix
- c4: `ambient`
- c5-c11: `directCol[7]`
- c12-c18: `directDir[7]`
- c19: `matCol`
- c20: `surfProps` (x ambient scale, y dynamic-light scale, z prelight scale)
- c24-c27: `worldMat`
- c30: `dayparam`, c31: `nightparam`
- c32-c35: `texmat`
- c36: `eyePos` (camera position)
- c38-c40: `envmat` (object→camera 3x3, used for camera-space normal / env UV basis)

**VS — vehiclePBRVS (`shaders/vehiclePipeVS.hlsl`, entry `main_vehiclePBR`):**
- c0-c3: `combined` WVP matrix
- c4: `ambient`
- c5-c11: `directCol[7]`
- c12-c18: `directDir[7]`
- c19: `matCol`
- c20: `surfProps` (x ambient, z diffuse, w prelit flag)
- c21: `fxParams` (x fresnel, w shininess)
- c28: `vehLitFallback` (x = `vehPrelightFallback`)
- c30-c33: `world` matrix
- c34: `eyePos`
- (no c24-c27 world, no c29, no c30-c31 day/night, no c32-c35 texmat, no c36 eye — those building-only slots are not declared here)

**PS (VehiclePBR_Modern.hlsl, all 7 entries, ps_3_0):**
- c1: `fxParams` (.y envPow/env-lerp, .w carcols shininess; .x/.z unread)
- c3: `iblParams`
- c5: `directCol` + c6-c11 `lightCol[6]`
- c12: `directDir` + c13-c18 `lightDir[6]`
- c19: `matCol`
- c20: `iblAmbient` (x sky-hemisphere ambient weight; y vehEnvFallback, z WetRoads, w vehEnvMask — y/z/w read by vehicle main path)
- c22: `pbrParams {glossiness, specularF0, specTint, metallicness}` — **MUST use `pipeUploadPBR()`** — NEVER upload manually
- c23: `paintNoise` (x wheel, y noiseScale, z edgeBlend) — **MUST use `pipeUploadPBR()`**
- c24: `ambientColor` (xyz ambient rgb, w normalBuf enable) — used by BOTH vehicle `main()` AND building `main_building()`
- c25-c27: `viewRight/viewUp/viewFwd` (view basis)
- c28: `skyParams` (xyz skyTop, w skyReflect strength)
- c43: `vehAlphaParams` (w = force-opaque-alpha override; main() only)
- c44: `chromeParams` (x chromeClearcoat, y envSpecularityMult, z vehEnvStrengthMode, w vehEnvGlint)
- c45: `clusterParams` (tileSize, gridW, gridH, lightCount)
- c46: `layerCfg` (x vehPBRLayers bitmask, y iblTex bound, z env cube bound)
- c47: `bldEnv` (x enable, y material env-map weight, z sky reflect strength; building PBR env)
- c48-c79: `clusterLightPos[32]`, c80-c111: `clusterLightCol[32]`
- c112: `edgeParams` (x edge-smooth strength, building main_building)

*Deleted/retired (do not re-add):* c0 `surfProps`, c2 `eyePos`, c4 `cloudShadow`, c29 `screenSize`, s4 normal buffer — no PS entry reads them (`VehiclePBR_Modern.hlsl:54-111,104-107`).

### Texture Registers

- s0: diffuse texture
- s1: environment/reflection map
- s2: mask texture
- s3: IBL cubemap (set as `g_iblTex` raw D3D9 pointer)
- s4: screen-space normal buffer (optional)

### Resource IDs (PBR)

| ID | Name | Value |
|----|------|-------|
| IDR_VEHICLEPBR_MODERN | VehiclePBR_Modern | 203 |
| IDR_VEHICLEPBRVS | vehiclePBRVS | 211 |
| IDR_BUILDINGPBRVS | buildingPBRVS | 238 |
| IDR_BUILDINGPBRPS | buildingPBRPS | 239 |
| IDR_RUBBER_VEHICLE_MODERN | Rubber_Vehicle_Modern | 240 |

## Rules

### Critical Shader Rules
- **c22/c23 upload**: ALWAYS use `pipeUploadPBR()` from `pipelinecommon.cpp`. Order: `{glossiness, specular, ...}`. Manual upload produces flat/dark output.
- **Color filter for PBR**: MUST be `COLORFILTER_MODERN(8)`. Runtime override in `postfx.cpp ColourFilter_switch`.
- **SM3.0 only**: All shaders compile as ps_3_0 / vs_3_0. No SM4/5 features.
- **Division safety**: Guard all `normalize()` calls against zero-length vectors. Guard `D_GGX` denominator. Use `1e-7` epsilon minimum. NaN propagates as black in SM3.0.
- **Debug logging**: Use `dbglog_throttle("tag")` (global 2s interval) for per-frame logs. Use `dbglog()` for init/error logs. Log file: `skygfx_dbg.log`.

### Token Efficiency Rules

> *Maintainer-local agent workflow notes. LSAI, the specialist agents and session reuse below refer to
> tooling on the maintainer's machine and are not part of this repository — they are guidance for
> AI-assisted development, not build or contribution requirements.*

- **AGGRESSIVE COMPRESSION**: This project hits context limits extremely fast. Compress early, compress often. Every 5-8 tool calls, evaluate whether older ranges are stale and compress them. Do NOT wait for the max context warning. When the user asks to compress, do it IMMEDIATELY — compress the widest stale range possible in one pass.
- **LSAI First**: Use LSAI for all symbol lookup (saves 90%+ tokens). Never grep/glob for symbol search. Use lsai_source instead of Read for method bodies. Use lsai_outline instead of reading entire files.
- **Specialist Routing**: Single-file mechanical fix → @fixer (1/2 cost). Symbol lookup → @explorer (2x faster, 1/2 cost). External research → @librarian (2x faster, 1/2 cost). Architecture decisions → @oracle (5x better decisions).
- **Parallel Execution**: Independent tasks → Parallel background specialists. Dependent tasks → Sequential with dependency tracking. Write conflicts → Never parallelize overlapping writes.
- **Session Reuse**: Reuse available sessions when context fits. Fresh sessions when too much unrelated context. Track session IDs for background tasks.
- **Minimal Context**: Reference paths/lines instead of pasting files. Brief delegation notices instead of verbose explanations. Concise status updates instead of narrating work.

### Safety Rules
- **Null Pointer Guards**: Always check RwFrame/RwCamera/RwRaster pointers before use. Check return values of RwV3dNormalize.
- **Division Safety**: Guard all 1.0f/x operations with epsilon checks. Use max(x, 1e-7f) pattern.
- **Buffer Safety**: Use strncpy/strncat instead of strcpy/strcat. Use snprintf instead of sprintf.
- **Memory Safety**: Prefer stack allocation over heap. If heap required, ensure matching delete/free.
- **Render State**: Save and restore all D3D9 render states modified in callbacks.

## Hooks

Key game function hooks (addresses are for GTA SA v1.0 US):
- `0x704D1E` → `ColourFilter_switch` (PostFX chain)
- `0x53EBE9` → `DrawFinalEffects`
- `0x5D7100` → Building pipe creation
- `0x5D9FE9` → Vehicle pipe creation

## Gotchas

- RW 3.6 SDK is baked into the game exe — WRAPPER/EAXJMP calls real RW functions at hardcoded addresses. Do NOT replace with RW 3.7 API calls.
- Render state is persistent/shared across all pipelines. PostFX must restore states it modifies.
- `pRasterFrontBuffer` may be 2048x2048 while camera is 1920x1080 — UpdateFrontBuffer handles this via RwRasterRenderFast.
- `g_iblTex` is a raw `IDirect3DTexture9*`, not an `RwTexture*` — set via `dev->SetTexture(3, g_iblTex)`.

## Knowledge System

> **⚠️ Maintainer-local — not part of this repository, and not required.**
> Everything in this section describes optional knowledge-management tooling that lives on the
> maintainer's own machine. **None of it is shipped in this repository**: `.sadie/`,
> `.opencode/`, `.serena/`, `.harness-memory/`, `memory-bank/`, `.lsai/` and `.mimocode/` are all
> listed in `.gitignore` and contain **zero tracked files**; the Obsidian vaults live outside the
> repo entirely. The paths below (`.sadie/sadie.py`, `E:/dev(dave)/...`,
> `~/.config/mimocode/mimocode.jsonc`) will not exist in a fresh clone.
>
> **You do not need any of this to build, run, read or contribute to SkyGFX Plus.** There is no
> required SQL/SQLite database, no Obsidian install and no MCP server. All project documentation is
> plain Markdown committed under `docs/` — start at [`docs/INDEX.md`](docs/INDEX.md). This section
> is retained only as a record of how the maintainer's local tooling is wired up.

Unified CLI for managing project knowledge, research, and documentation.

### Quick Commands

```bash
python tools/skytool.py help                    # Show all commands
python tools/skytool.py status                  # System health overview
python tools/skytool.py sync                    # Full sync: ingest + xref + graph
python tools/skytool.py ingest --force          # Sync wiki/research → Obsidian
python tools/skytool.py xref --query GGX        # Find GGX in all sources
python tools/skytool.py graph --query PBR       # Concept dependency tree
python tools/skytool.py gaps --query "SSR"      # Gap analysis
python tools/skytool.py mem                     # Compact reference (<500 tokens)
python tools/skytool.py dream                   # Dream consolidation context
python tools/skytool.py moon                    # Moon phase status
python tools/skytool.py yt --search "PBR"       # YouTube transcript search
python tools/skytool.py research <url>          # Ingest URL to research docs
```

### Components

1. **Ingestion Pipeline** — Syncs GTAMods wiki (130 articles), research docs, science pillars → Obsidian vault
2. **Cross-Reference System** — 43 concepts, 369 files, 1996 cross-links
3. **Knowledge Graph** — 44 concepts, 9 implementations, 16 concept chains
4. **Gap Detector** — 12 features tracked, 6 implemented, 50% coverage
5. **Memory System** — 15 logarithmic tiers + lunar phase dual-track

### Data Sources

| Source | Location | Count |
|--------|----------|-------|
| GTAMods Wiki | `H:/wikis/gtamods/rendering/` | 130 articles |
| Obsidian Vault (SkyGFX) | `E:/dev(dave)/SKYGFXPLUS_DOCS/` | 195 docs |
| Obsidian Vault (RE) | `E:/dev(dave)/GTA SA Reverse Engineering Documentation/` | 128 docs |
| Science Pillars | `memory-bank/.cache/science-pillars/` | 3 docs |
| Research | `docs/research/youtube/` | 6 transcripts |

### Memory Layers (7 total)

| # | Layer | Location | Purpose |
|---|-------|----------|---------|
| 1 | Conversation | Current session | Working context |
| 2 | Memory Bank | `.opencode/memory-bank/*.md` | Structured project state (6 files) |
| 3 | Serena | `.serena/memories/*.md` | Curated knowledge notes (6 files) |
| 4 | Sadie | `.sadie/sadie.db` | Queryable SQLite index of ALL layers (371 items) |
| 5 | Harness-memory | `.harness-memory/memory.sqlite` | Dream-consolidated memories |
| 6 | Obsidian RE Vault | `GTA SA Reverse Engineering Documentation` | RW/SA reference library (128 notes) |
| 7 | Obsidian SkyGFX Docs | `SKYGFXPLUS_DOCS` | SkyGFX-specific documentation (195 notes) |

### Sadie Knowledge Librarian

```bash
python .sadie/sadie.py init                     # Build/rebuild database from all sources
python .sadie/sadie_vault_sync.py               # Sync BOTH Obsidian vaults into sadie.db
python .sadie/sadie.py search "<term>"          # Search items by title/content/tags
python .sadie/sadie.py query "<sql>"            # Run SQL query
python .sadie/sadie.py stats                    # Show database statistics
python .sadie/sadie.py locations                # List file locations
python .sadie/sadie.py gotchas                  # Show critical items
python tools/memory-startup.py                  # Bootstrap all 5 file-based layers
python tools/memory-startup.py --check          # Check freshness of all layers
```

### MCP Servers (Obsidian)

Two Obsidian vault MCP servers configured in `~/.config/mimocode/mimocode.jsonc`:
- `obsidian-re-vault` — GTA SA Reverse Engineering Documentation vault
- `obsidian-skygfx-docs` — SKYGFXPLUS_DOCS vault

Both use `obsidian-mcp-server.exe` via Obsidian Local REST API plugin.

## Subsystem map (appended 2026-12-31 — documentation sweep)

`src/` = **281 files** (170 `.cpp` + 111 `.h`, ~161k LOC). Full inventory, hook list, receipt
catalog and INI key map: `docs/reports/source-coverage-map.md` · `docs/reports/hook-inventory.md`
· `docs/reports/receipt-catalog.md` · `docs/ini_map.md` · router: `docs/INDEX.md`.

| Subsystem | Purpose | Key files |
|---|---|---|
| `src/core/` (33.6k LOC) | DLL entry, hook install, THE INI parser, two menus, presets, weather, guards, diagnostics, crash handler | `main.cpp`, `main_hooks.cpp`, `main_config.cpp` (4115), `menu_settings/native/presets`, `diagnostics.cpp`, `crashhandler.cpp`, `main_guards.cpp` |
| `src/render/` (98.9k LOC) | All render pipelines + postfx + shadows + shields | `buildingPipe.cpp`, `vehiclePipe.cpp`, `postfx*.cpp` (43 TUs), `shadowContract.cpp`, `shadows.cpp`, `sunShadow.cpp`, `pipeline_*.cpp`, `forwardplus*`, `coronaShield.cpp`, `spriteFlushShield.cpp`, `envmap.cpp`, `waterPipe.cpp` |
| `src/race/` (11.5k LOC) | Racing feature R01–R28 (core/state/checkpoints/markers/HUD/AI/rewards) | `race_core.cpp`, `race_state.cpp`, `race_gate.cpp`, 16 cpp total — every header cites its `race-R*` report |
| `src/world/` (3.1k LOC) | MCLA world asset packs + zone registry (W01–W13) | `world_assets.cpp`, `world_zones.cpp` |
| `src/entities/` | Ped render/ambient/contract/texture span + PlantSurfPropMgr | `chars_render.cpp`, `chars_ambient.cpp`, `chars_contract.cpp`, `chars_texture.cpp` |
| `src/extras/` (4.3k LOC) | Vehicle registry, veh_shaders bridge, wheels DFF, texdb | `vehicles.cpp`, `texdb*.cpp`, `wheels*` |
| `src/rw/` (4.5k LOC) | RW 3.6 wrappers baked into the exe (WRAPPER/EAXJMP), normalmap plugin, pipe plugins | `gta.cpp`, `normalmap.cpp`, `pipeplg.cpp`, `MemoryMgr.h` (hook primitives) |

Gotchas tied to subsystems (details in `docs/reports/source-coverage-map.md` §5/§7):
- Dead embedded shaders: `IDR_CLOUDSSKYPS`, `IDR_CUSTOMBUILDINGVS`, `IDR_NORMMAPBUILDINGPS`,
  `IDR_NORMMAPVEHICLEPS` are never referenced in `src/`; `IDR_SKINPBR` loader line is commented
  out. 13 `.cso` files are never embedded — see `docs/reports/dead-shader-resources.md`.
- `modeManager.h` is an inert BACKPORT-TODO stub (all `ModeManager_*` are no-ops);
  `gta5_mode.cpp` is a stub too.
- `IDR_GRASSPS`/`IDR_NEOVEHICLEONEVS` are loaded via raw `FindResource`, not `ownPS`/`ownVS`.
- `docs/File Inventory.md` is stale (67-file era) — superseded by source-coverage-map.md.
