# Build System

#build #toolchain

## Overview
`fix_build.py` handles everything: SDK path detection, shader compilation, MSBuild, and deployment.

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
- **MSVC** v140+ (Visual Studio 2015+)
- **Windows SDK** (10.0+)
- **fxc.exe** (DirectX SDK or Windows SDK)
- **Python 3** (for fix_build.py)

## Build Command
```
python tools/fix_build.py
```

## What It Does
1. Detects MSVC, Windows SDK, vcvarsall.bat
2. Compiles all HLSL → CSO via fxc (with correct `/E` entry points)
3. Runs MSBuild on `build/skygfx.vcxproj`
4. Deploys ASI + INI to game directory

## Shader Compilation
Each HLSL file compiles to one CSO per entry point:
```
fxc /E main_envCar /T ps_2_0 /Fo cso/envCarPS.cso ps/envCarPS.hlsl
```

Wrapper HLSL files `#include` the merged source, so `envCarPS.hlsl` → `VehiclePBR_Modern.hlsl` → compiled with `/E main_envCar`.

## Deployment
Copies both `skygfx.asi` and `skygfx.ini` to:
```
E:\games\gtasa_skygfx_plus\
```

## Troubleshooting
- **"d3d9helper.h not found"** — Already fixed, uses `<d3d9types.h>`
- **SDK paths wrong** — fix_build.py auto-detects from vcvarsall.bat
- **CSO not found** — Check Resource.rc entries match IDR defines

## See Also
- [[Shader Architecture]] — How shaders fit into the build
- [[File Inventory]] — All build-related files
