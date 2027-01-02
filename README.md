# SkyGFX Plus — expIV (`very-experimental`)

> ## 📦 Development has moved to [`experimental`](https://github.com/silskrill89/skygfx_plus/tree/experimental)
>
> **This branch is finished and archived.** It is the expIV research lineage that SkyGFX Plus grew
> out of. No further development happens here — the current code, the current documentation and
> all ongoing fixes live on **`experimental`**. This branch is kept because it is the record of
> how the project got here, and because people still download from it.
>
> 👉 **[Go to the `experimental` branch](https://github.com/silskrill89/skygfx_plus/tree/experimental)** ·
> [Known issues on `experimental`](https://github.com/silskrill89/skygfx_plus/blob/experimental/docs/reports/EXPERIMENTAL-KNOWN-ISSUES.md)

A GTA San Andreas graphics overhaul ASI plugin. It is a fork of the Zeneric skygfx (which itself
descends from [aap's skygfx](https://github.com/aap/skygfx)) with extensive changes: the game's
RenderWare 3.6 / Direct3D 9 building and vehicle pipelines are replaced with PBR shaders, the
water and sky are rebuilt from scratch, and a native softbody ragdoll stack sits under it all —
all inside a single `skygfx.asi` running on the original 32-bit exe, SM3.0 shaders included.

> Branch: `very-experimental` — **finished / archived.** Nothing here should be assumed finished or
> crash-free; if you want the maintained version, use `experimental`.

![Screenshot](screenshots/gta_sa_wgLt4OWyWa.png)

---

## Branch map

| Branch | What it is | State |
|---|---|---|
| [`experimental`](https://github.com/silskrill89/skygfx_plus/tree/experimental) | **Active development.** Full PBR remaster, docs tree, tooling. | Experimental |
| [`very-experimental`](https://github.com/silskrill89/skygfx_plus/tree/very-experimental) | **This branch** — the expIV research lineage. | Finished / archived |
| [`master`](https://github.com/silskrill89/skygfx_plus/tree/master) | Legacy 3-commit import of an earlier SkyGFX Plus snapshot. | Legacy snapshot |

There is currently **no branch that is a stable release**.

---

## Features (as of this archived snapshot)

**Render pipelines**
- PBR pipelines for buildings and vehicles (GGX/Smith specular, Schlick Fresnel, metallic energy
  conservation, clearcoat, per-vehicle BRDF/light-tint parameters).
- PS2, Xbox, Mobile and GTA IV look pipelines alongside the modern ones — the style that made
  skygfx famous, kept alive and fixed.
- Per-pipe selection from the in-game menu and `skygfx.ini` (`pipeline`, `buildingPipe`,
  `vehiclePipe`, `colorFilter`).

**Render-state integrity**
- 3-layer park-and-set doctrine across the RW/D3D9/device cache layers.
- Scene-start repair (`pipeRepairSceneStartSync`), bind elision and pipe-chain gating.

**World, sky, water, post-processing** — rebuilt from scratch: sky and cloud coverage, tone
mapping, glass and reflections (env-map sky capture, IBL in glass), softbody ragdoll stack.

See [`RELEASE_NOTES.md`](RELEASE_NOTES.md) for what landed in this lineage, and
[`docs/FEATURE_LIST.md`](docs/FEATURE_LIST.md) for the feature inventory.

---

## Installation

1. Install an **ASI loader** (e.g. Ultimate ASI Loader) into your GTA SA directory;
   [SilentPatch](http://www.silent.org.pl) is strongly recommended alongside.
2. Drop **`skygfx.asi`** into the game directory.
3. Drop **`skygfx.ini`** and optionally **`sky_physics.ini`** next to it
   (see [`skygfx.default.ini`](skygfx.default.ini) for all defaults).
4. Launch. INI values are live-read at start; the in-game menu edits everything without restarts.

---

## Building from source

Prerequisites:
- Visual Studio 2022 (MSBuild)
- DirectX SDK (June 2010) — FXC at `Utilities/bin/x86/fxc.exe` compiles the SM3.0 shaders
- premake5 — only if you need to regenerate the solution (the project is committed)
- Python 3

```bash
python tools/fast_build.py              # smart incremental build + deploy
python tools/fast_build.py --fastest    # skip change detection, always build+deploy
python tools/fast_build.py --rebuild    # clean full rebuild + deploy
python tools/fast_build.py --shaders    # only recompile HLSL -> .cso
python tools/fast_build.py --launch     # build + deploy + start the game
```

- All HLSL entry points are compiled via FXC (e.g. `VehiclePBR_Modern.hlsl` builds 7), the `.cso`
  files are embedded through `resources/Resource.rc`, MSBuild runs, and
  `build/Release/skygfx.dll` is deployed as `skygfx.asi`.
- The project file of record is **`build/skygfx.vcxproj`**.
- Developer notes, architecture and shader register layout: [`AGENTS.md`](AGENTS.md).
- Build log: `premake_log.txt`; verify passes: `--check-shaders`, `--verify-embed`.

---

## Documentation

Everything is plain Markdown committed in this repository. **No database, no SQL suite and no
Rust toolchain is required to read it.**

- **[`docs/00 - Index.md`](docs/00%20-%20Index.md)** — the documentation map of content for this
  lineage. Start here.
- **`docs/`** — reference pages for the render pipelines (building, vehicle, water, post FX,
  colour grading, glass), RenderWare notes, and feature/fix logs.
- **[`AGENTS.md`](AGENTS.md)** — architecture, build rules and conventions.
- **[`DEPENDENCIES.md`](DEPENDENCIES.md)** and **[`CREDITS.md`](CREDITS.md)** — third-party notes
  and attributions.
- Current, maintained documentation is on `experimental`, starting at
  [`docs/INDEX.md`](https://github.com/silskrill89/skygfx_plus/blob/experimental/docs/INDEX.md).

Repository layout:

| Path | Contents |
|---|---|
| `src/` | C++ source (core, render, rw, and the rest) |
| `shaders/` | HLSL vertex/pixel shaders + shared includes |
| `resources/` | Compiled shader objects (`cso/`) and resource definitions |
| `build/` | Visual Studio solution / project |
| `tools/` | Python 3 build, shader and analysis tooling |
| `docs/` | All documentation (plain Markdown) |
| `assets/` | Runtime assets (helper textures) |
| `third_party/` | Vendored third-party code |
| `external/` | Vendored third-party headers |
| `skygfx.default.ini` | Full default configuration |
| `installer/` | Optional Python/Qt installer for a bundled mod package |
| `research/`, `screenshots/` | Research notes and screenshots |

---

## Credits

SkyGFX Plus builds on **[SkyGFX](https://github.com/aap/skygfx) by aap**, and on the GTA modding
community's reverse-engineering work. See [`CREDITS.md`](CREDITS.md) for third-party attributions
(note: that file documents the optional bundled *GTA San Andreas Stories 1987* installer
component kept in `installer/`, a separate tool from the graphics mod itself).

---

## License

**This repository does not currently contain a license file.** In the absence of an explicit
licence, default copyright applies — all rights reserved by the respective authors.

SkyGFX Plus is a derivative of SkyGFX by aap; third-party components keep their own licences, as
recorded in [`CREDITS.md`](CREDITS.md), in [`DEPENDENCIES.md`](DEPENDENCIES.md), and in the
licence files shipped inside `external/` and `third_party/`. Rights holders who believe any part of
this repository infringes their copyright are asked to open an issue and it will be addressed
promptly.

GTA San Andreas is a trademark of Rockstar Games / Take-Two Interactive. This project is a
fan-made modification and is not affiliated with, endorsed by, or sponsored by Rockstar Games or
Take-Two Interactive. You must own a legal copy of the game to use it.
