# Build System

#build #toolchain

## Overview
`tools/fast_build.py` is the build entry point (AGENTS.md §Build): incremental MSBuild + parallel
FXC (`multi_entry` table) + deploy to the game dir.

`tools/fix_build.py` is the older superseded builder (581 lines; its docstring is a bug-fix
checklist whose path notes — `src/normalmap.cpp`, `src/config.cpp`, `src/normmap_stubs.cpp` — predate
the `src/rw/` + `src/core/` split). Use it only for `--fastest`-equivalent full rebuilds if at all;
`tools/build.bat` and `tools/compile_shaders.bat` are wrappers that `cd` to
`E:\dev(dave)\skygfx_plus_expIV` and therefore **fail on this tree** (`C:\Dev\shaisse_hub\skygfx_plus`).

## premake5.lua is a decoy — do not run premake

`premake5.lua` / `premake5.cmd` / `premake5.exe` are **historical artifacts**. The real project is hand-maintained:

| File | Status |
|------|--------|
| `build/skygfx.vcxproj` | **Hand-maintained, source of truth** |
| `build/skygfx.sln` | Hand-maintained |
| `build/skygfx.vcxproj.filters` | Hand-maintained |
| `build/skygfx.vcxproj.user` | Hand-maintained |
| `premake5.lua` | Decoy — generates a wrong project |
| `premake5.cmd` | Runs `premake5 vs2015` — **never run** |

Why generated output is wrong:

- **Toolset**: premake generates VS2015/v140; the real project is `v143` (VS2022), `WindowsTargetPlatformVersion` 10.0.19041.0.
- **OutDir**: real project writes to `E:\games\gtasa_skygfx_plus\` and post-build copies to `skygfx.asi`; premake would use `bin/<config>`.
- **Include dirs**: real project adds plugin-sdk, normalmap_byDK, GTASource RE headers, `third_party/bullet`, imgui, etc.
- **Shaders**: premake uses `for /r ... /E main` loops, which cannot express the per-file entry points in `tools/fast_build.py`'s `multi_entry` list (`VehiclePBR_Modern.hlsl` has 7 entry points).
- **File list**: the vcxproj is the source of truth for what is compiled or excluded.

`location "build"` is intentionally left as-is: moving it elsewhere would not make premake safe. The prebuild/postbuild commands use paths relative to the project file (`../resources/cso`, `../shaders/...`), so relocating the project breaks them unless every path is rewritten, and a second generated project could still be built by mistake. Premake is simply not part of the pipeline.

### If premake was accidentally run

```bash
git status -- build/
git diff -- build/skygfx.vcxproj        # inspect what premake changed
git checkout -- build/skygfx.vcxproj build/skygfx.sln \
                 build/skygfx.vcxproj.filters build/skygfx.vcxproj.user
```

After restoring, verify the hand-tuned properties are back:

1. `PlatformToolset` = `v143`, `WindowsTargetPlatformVersion` = `10.0.19041.0`
2. `OutDir` = `E:\games\gtasa_skygfx_plus\` (both configs)
3. `AdditionalIncludeDirectories` still contain plugin-sdk / normalmap_byDK / GTASource / bullet paths
4. Post-build still copies `$(TargetPath)` → `$(OutDir)skygfx.asi`
5. Shader compilation happens in `tools/fast_build.py`, not in MSBuild `/E` loops

Then rebuild with `python tools/fast_build.py`.

## Requirements
- **MSVC** v143 / VS2022 (`PlatformToolset` v143 — the v140+ note below is stale)
- **Windows SDK** 10.0.19041.0
- **fxc.exe** (DirectX SDK June 2010, x86)
- **Python 3** (for `fast_build.py`)

## Build Command
```
python tools/fast_build.py            # smart incremental (default)
python tools/fast_build.py --fastest  # always build + deploy
python tools/fast_build.py --shaders  # HLSL -> CSO only
```
(`python tools/fix_build.py` is the legacy builder — see Overview.)

## What It Does
1. Detects the toolchain / vcvarsall.bat
2. Compiles HLSL → CSO via fxc (SM3.0 `ps_3_0`/`vs_3_0`, per-file `/E` entries from the
   `multi_entry` table in `tools/fast_build.py`)
3. Runs MSBuild on `build/skygfx.vcxproj`
4. Deploys `skygfx.asi` to `E:\games\gtasa_skygfx_plus\`

## Shader Compilation
Each HLSL file compiles to one CSO per entry point at SM3.0:
```
fxc /E main_specCarFx /T ps_3_0 /Fo cso/specCarFxPS.cso ps/VehiclePBR_Modern.hlsl
```
(The `/T ps_2_0` example that used to be here is stale — every entry compiles as `ps_3_0`/`vs_3_0`,
see AGENTS.md §Shader Pipeline.)

## Deployment
Copies both `skygfx.asi` and `skygfx.ini` to:
```
E:\games\gtasa_skygfx_plus\
```

## Troubleshooting
- **"d3d9helper.h not found"** — Already fixed, uses `<d3d9types.h>`
- **SDK paths wrong** — `fast_build.py` / `fix_build.py` auto-detect from vcvarsall.bat
- **CSO not found** — Check Resource.rc entries match IDR defines

## See Also
- [[Shader Architecture]] — How shaders fit into the build
- [[File Inventory]] — All build-related files
