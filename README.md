# SkyGFX Plus

**A graphics overhaul for GTA San Andreas (v1.0 US).** An ASI plugin that replaces the game's
RenderWare 3.6 / Direct3D 9 building and vehicle pipelines with PBR shaders, while keeping the
classic PS2 / Xbox / Mobile / GTA IV look pipelines that SkyGFX is known for.

It runs on the original 32-bit game executable — no engine replacement, no game files modified —
and is loaded through any ASI loader.

![Screenshot](screenshots/01.jpg)

---

## Status: EXPERIMENTAL

**This branch is experimental and unfinished. Expect visual bugs and crashes.**

The authoritative, continuously updated defect list is
[`docs/reports/EXPERIMENTAL-KNOWN-ISSUES.md`](docs/reports/EXPERIMENTAL-KNOWN-ISSUES.md) —
read it before reporting a bug. Current known-open issues include a vehicle outlining-overlay
artefact, vehicle door livery/texture streaking, washed-out dawn sky colour, and inconsistent
distant vegetation. There is **no packaged release zip** yet; build from source.

---

## Branch map

| Branch | What it is | State |
|---|---|---|
| [`experimental`](https://github.com/silskrill89/skygfx_plus/tree/experimental) | **Active development.** Full PBR remaster, docs tree, tooling. | Experimental — this branch |
| [`very-experimental`](https://github.com/silskrill89/skygfx_plus/tree/very-experimental) | The expIV research lineage this project grew out of. Development has **moved to `experimental`**. | Finished / archived |
| [`master`](https://github.com/silskrill89/skygfx_plus/tree/master) | Legacy 3-commit import of the earlier SkyGFX Plus snapshot. **Not** the current code and **not** a stable release. | Legacy snapshot |

> There is currently **no branch that is a stable release**. If you want the newest code, use
> `experimental`. See "Project status" below.

---

## Install

1. Install an ASI loader for GTA San Andreas v1.0 US.
2. Build (or obtain) `skygfx.asi` and copy it into your GTA SA directory.
3. Copy your `skygfx.ini` into the same directory and edit it to taste.

Configuration reference: [`docs/INI Configuration.md`](docs/INI%20Configuration.md) ·
Full key map: [`docs/ini_map.md`](docs/ini_map.md)

A minimal `skygfx.ini`:

```ini
; Enable SMAA anti-aliasing
smaaEnable=1
smaaPreset=3

; Enable screen-space ambient occlusion
ssaoEnable=1

; Select the vehicle rendering pipeline (Neo = modern PBR)
vehiclePipe=Neo
```

---

## Features

- **Building PBR pipeline** — GGX/Smith specular, Schlick Fresnel, metallic energy conservation,
  clearcoat, noise detail maps, env/sky reflection, dual-pass road decals.
- **Vehicle PBR pipeline** — 10 pipe styles, carcols env mask, chrome family, screen-space
  environment capture, per-vehicle BRDF / light-tint parameters.
- **Classic look pipelines** — PS2, Xbox, Mobile and GTA IV looks, selectable per pipe from the
  in-game menu or `skygfx.ini` (`pipeline`, `buildingPipe`, `vehiclePipe`, `colorFilter`).
- **Post-processing** — SMAA / FXAA, SSAO, colour correction and grading, filmic tonemapping,
  motion blur, subsurface scattering, radiosity.
- **Shadow system** — style resolver (auto / legacy / modern / MCLA / IV / V).
- **Water, sky, weather and timecycle** rebuilt from scratch.
- **Render-state integrity** — park-and-set doctrine across the RW / D3D9 / device cache layers.

---

## Building from source

**Requirements:** Windows · Visual Studio 2019/2022 (v140+ toolset) · DirectX SDK (June 2010) ·
Python 3 · a legal copy of GTA San Andreas v1.0 US.

```bash
python tools/fast_build.py              # incremental build + deploy (default)
python tools/fast_build.py --rebuild    # clean full rebuild
python tools/fast_build.py --shaders    # compile HLSL -> CSO only
```

The project file of record is **`build/skygfx.vcxproj`** (hand-maintained — do **not** run
premake, `premake5.lua` is a historical artefact). You can also build directly:

```bash
msbuild build/skygfx.vcxproj /p:Configuration=Release /p:Platform=Win32
```

Shaders are HLSL compiled with FXC to Shader Model 3.0 (`ps_3_0` / `vs_3_0`) and embedded into
the DLL through `resources/resource.rc`. Sources live in `shaders/`; compiled CSOs in
`resources/cso/`.

Detailed build documentation: [`docs/Build System.md`](docs/Build%20System.md) ·
Developer notes, pipeline map and shader register layout: [`AGENTS.md`](AGENTS.md) ·
Third-party dependency notes: [`DEPENDENCIES.md`](DEPENDENCIES.md)

> The build tooling currently targets Windows. Some helper scripts under `tools/` contain
> maintainer-local absolute paths — `tools/fast_build.py` and the `.vcxproj` are the supported
> path; the rest are being made portable.

---

## Documentation

Everything is plain Markdown in this repository. **No database, no SQL suite, no Rust toolchain
and no Obsidian install is required to read it** — every page is committed as a file.

- **[`docs/INDEX.md`](docs/INDEX.md)** — the documentation router. Start here: it indexes every
  report in `docs/` by topic (coverage audits, shader/register maps, crash forensics, fix logs).
- **`docs/`** — hand-written reference pages (building/vehicle pipelines, post FX, colour
  grading, RenderWare notes, PS2/Xbox reference material) plus `docs/reports/` (dated
  investigation and fix reports).
- **Reference library (generated).** The project documentation is also organised as a generated
  library — *page → chapter → book → wing* — rendered to static Markdown under `docs/library/`
  with an index in `docs/library/01-THE-LIBRARY.md` and a generation policy in
  `docs/GENERATED.md`. Those generated pages are plain committed files, so they read fine on
  GitHub with nothing installed. *The library wing is being landed on this branch by the
  documentation work in progress; until it appears here, `docs/INDEX.md` is the complete and
  sufficient entry point.*
- **[`AGENTS.md`](AGENTS.md)** — architecture, build rules, shader register layout and
  conventions for anyone (human or agent) changing the code.

Repository layout:

| Path | Contents |
|---|---|
| `src/` | C++ source (core, render, rw, entities, race, world, extras) |
| `shaders/` | HLSL vertex/pixel shaders + shared includes |
| `resources/` | Compiled shader objects (`cso/`) and resource definitions |
| `build/` | Visual Studio solution / project — source of truth |
| `tools/` | Python 3 build, shader and analysis tooling |
| `docs/` | All documentation (plain Markdown) |
| `external/` | Vendored third-party headers (DirectX SDK, injector, ini parser) |
| `asset_packs/`, `race_packs/` | Optional world / race data packs |
| `test-build/` | Build and compile smoke tests |
| `screenshots/` | Screenshots used by this README |
| `installer/`, `installer.py` | Optional Python/Qt installer for a bundled mod package |

---

## Project status

SkyGFX Plus is under active development and **has not reached a stable release**. The
`experimental` branch is where all current work happens; older branches are kept for reference
only (see the branch map above). Development moved here from `very-experimental`, which is now
finished.

Bug reports and logs are welcome — please check
[`docs/reports/EXPERIMENTAL-KNOWN-ISSUES.md`](docs/reports/EXPERIMENTAL-KNOWN-ISSUES.md) first and
include `skygfx_dbg.log`.

---

## Credits

SkyGFX Plus builds on **[SkyGFX](https://github.com/aap/skygfx) by aap**, and on the GTA modding
community's reverse-engineering work. Rendering techniques and reference material from SMAA, FXAA,
CryEngine/Crysis, O3DE/Atom, Unreal Engine, RenderWare (Criterion), Dear ImGui, stb, and DirectX.

See [`CREDITS.md`](CREDITS.md) for third-party attributions (note: that file documents the
optional bundled *GTA San Andreas Stories 1987* installer component kept in `installer/`, a
separate tool from the graphics mod itself).

---

## License

**This repository does not currently contain a license file.** In the absence of an explicit
licence, default copyright applies — all rights reserved by the respective authors.

SkyGFX Plus is a derivative of SkyGFX by aap; third-party components keep their own licences, as
recorded in [`CREDITS.md`](CREDITS.md), in [`DEPENDENCIES.md`](DEPENDENCIES.md), and in the
licence files shipped inside `external/`. Rights holders who believe any part of this repository
infringes their copyright are asked to open an issue and it will be addressed promptly.

GTA San Andreas is a trademark of Rockstar Games / Take-Two Interactive. This project is a
fan-made modification and is not affiliated with, endorsed by, or sponsored by Rockstar Games or
Take-Two Interactive. You must own a legal copy of the game to use it.
