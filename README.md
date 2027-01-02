# SkyGFX Plus — legacy snapshot branch

> **⚠️ This branch is a legacy snapshot. It is not the current code and it is not a stable release.**
>
> Active development happens on
> [`experimental`](https://github.com/silskrill89/skygfx_plus/tree/experimental).
> Unless you specifically need this older snapshot, **use `experimental` instead.**

**SkyGFX Plus** is a graphics overhaul for GTA San Andreas (v1.0 US). It is an ASI plugin that
replaces the game's RenderWare 3.6 / Direct3D 9 building and vehicle pipelines with PBR shaders,
while keeping the classic PS2 / Xbox / Mobile / GTA IV look pipelines that SkyGFX is known for.
It runs on the original 32-bit game executable — no engine replacement, no game files modified —
and is loaded through any ASI loader.

![Screenshot](screenshots/01.jpg)

---

## Branch map

| Branch | What it is | State |
|---|---|---|
| [`experimental`](https://github.com/silskrill89/skygfx_plus/tree/experimental) | **Active development.** Full PBR remaster, documentation tree, build tooling. | Experimental |
| [`very-experimental`](https://github.com/silskrill89/skygfx_plus/tree/very-experimental) | The expIV research lineage this project grew out of. Development has **moved to `experimental`**. | Finished / archived |
| [`master`](https://github.com/silskrill89/skygfx_plus/tree/master) | **This branch** — a 3-commit import of an earlier SkyGFX Plus snapshot (June 2026). | Legacy snapshot |

There is currently **no branch that is a stable release**.

This branch carries **no `docs/` tree and no `AGENTS.md`**. All current documentation lives on
`experimental` — start at
[`docs/INDEX.md` on the experimental branch](https://github.com/silskrill89/skygfx_plus/blob/experimental/docs/INDEX.md).

---

## Install

1. Install an ASI loader for GTA San Andreas v1.0 US.
2. Build (or obtain) `skygfx.asi` and copy it into your GTA SA directory.
3. Copy `presets/skygfx.ini` into the same directory as `skygfx.ini`, and optionally copy the
   remaining `presets/*.ini` files next to it for preset switching.
4. Edit `skygfx.ini` to taste.

Shipped configuration files (in [`presets/`](presets/)):

| File | Purpose |
|---|---|
| `skygfx.ini` | Main configuration, all features documented inline |
| `skygfx_preset_balanced.ini` | Balanced — best of all worlds, good performance |
| `skygfx_preset_classic_sa.ini` | Faithful PS2 look, no modern features |
| `skygfx_preset_gtaiv_modern.ini` | GTA IV style, PBR and all modern features |
| `skygfx_preset_gtav.ini` | GTA V style, warm tones, soft reflections |
| `skygfx_gtaiv.ini` | GTA IV colour/pipe tuning |

Minimal `skygfx.ini`:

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

## Features (as of this snapshot)

- **Anti-aliasing** — SMAA (LOW / MEDIUM / HIGH / ULTRA) with configurable threshold and search
  steps, plus FXAA.
- **Ambient occlusion** — SSAO, depth-based, configurable radius / power / sample count, using
  INTZ depth when available.
- **Colour correction** — PS2 colour filter with PC gamma (2.2), cross-mixable colour filters
  (PS2, PC, Mobile, III, VC, VCS, GTAIV), GTA IV filmic tonemapping (Uncharted 2 / Hable curve),
  YCbCr colour correction.
- **Vehicle rendering** — PBR vehicle shader (GGX specular, Fresnel reflection, material
  classification), 4 vehicle colour channels (MAT1–MAT4), chrome / paint / rubber / glass
  separation, PS2 spherical environment mapping, dirt and rust layers, glass support.
- **Post-processing** — motion blur, subsurface scattering, skin / hair / vegetation enhancement.
- **Presets** — see the table above.

---

## Building from source

**Requirements:** Windows · Visual Studio (v140 toolset or newer) · DirectX SDK (June 2010) ·
RenderWare 3.6 SDK headers.

This branch has **no committed Visual Studio project** — it is generated with premake5:

```bash
premake5.cmd          # runs "premake5 vs2015", generates build/
```

then build the generated project:

```bash
msbuild build/skygfx.vcxproj /p:Configuration=Release /p:Platform=Win32
```

Shaders are HLSL compiled with FXC to Shader Model 3.0 (`ps_3_0` / `vs_3_0`) and embedded into
the DLL through `resources/Resource.rc`.

> **Known limitation (this snapshot only):** `premake5.lua` hard-codes the original author's SDK
> locations (`E:/SDKs/imgui-master`, `E:/SDKs/plugin-sdk-master`, `E:/SDKs/Microsoft DirectX SDK
> (June 2010)`). You must edit those paths before the project will generate on your machine. The
> `experimental` branch replaces this with a committed, hand-maintained `build/skygfx.vcxproj`
> plus `python tools/fast_build.py`, and is much easier to build.

---

## Repository layout

| Path | Contents |
|---|---|
| `src/` | C++ source (flat layout — predates the `src/core` + `src/render` split on `experimental`) |
| `shaders/` | HLSL vertex/pixel shaders |
| `resources/` | Compiled shader objects (`cso/`) and resource definitions |
| `presets/` | Shipped `skygfx.ini` + preset configurations |
| `tools/` | Python helper scripts |
| `external/` | Vendored third-party headers (DirectX SDK, injector, ini parser, normalmap) |
| `fonts/` | Fonts used by the optional installer component |
| `data/`, `skygfx_fix/` | Misc. support files |
| `screenshots/` | Screenshots used by this README and the installer UI |
| `premake5.lua` / `.cmd` / `.exe` | Build-system generator for this snapshot |
| `installer.py`, `installer.spec` | Optional Python/Qt installer for a bundled mod package |
| `test-build/` | Build / compile smoke tests |

---

## Credits

SkyGFX Plus builds on **[SkyGFX](https://github.com/aap/skygfx) by aap**, and on the GTA modding
community's reverse-engineering work. Rendering techniques and reference material from SMAA, FXAA,
CryEngine/Crysis, O3DE/Atom, Unreal Engine, RenderWare (Criterion), Dear ImGui, stb, and DirectX.

See [`CREDITS.md`](CREDITS.md) for third-party attributions (note: that file documents the
optional bundled *GTA San Andreas Stories 1987* installer component provided by `installer.py`,
a separate tool from the graphics mod itself).

---

## License

**This repository does not currently contain a license file.** In the absence of an explicit
licence, default copyright applies — all rights reserved by the respective authors.

SkyGFX Plus is a derivative of SkyGFX by aap; third-party components keep their own licences, as
recorded in [`CREDITS.md`](CREDITS.md) and in the licence files shipped inside `external/`.
In particular: SMAA is BSD-licensed, FXAA is the property of NVIDIA Corporation, CryEngine
reference code is the property of Crytek GmbH, and O3DE reference code is Apache 2.0.

Rights holders who believe any part of this repository infringes their copyright are asked to open
an issue and it will be addressed promptly.

GTA San Andreas is a trademark of Rockstar Games / Take-Two Interactive. This project is a
fan-made modification and is not affiliated with, endorsed by, or sponsored by Rockstar Games or
Take-Two Interactive. You must own a legal copy of the game to use it.
