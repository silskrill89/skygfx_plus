# Deep-Audit DA8 - Build system & build docs consistency

Project: `C:\Dev\shaisse_hub\skygfx_plus` (branch expIV-work, HEAD 24d911a)
Lane: DA8, read-only on code. Every claim below was checked in this tree.
Lane window: 2026-12-20 20:13-20:28 UTC (start = parent spawn record
timestamp in the parent transcript; end = `date -u` at report write).

## 0. Sources read

Entirely: `premake5.lua` (89 L), `tools/fast_build.py` (986 L),
`Directory.Build.props` (5 L), `Directory.Build.targets` (6 L),
`build/skygfx.vcxproj` (335 L), `build/skygfx.vcxproj.filters` (132 L),
`resources/resource.h` (142 L), `resources/Resource.rc` (139 L),
`docs/00 - Index.md` (112 L), `docs/MASTER-TODO.md` (200 L).

Supporting (skim / head): `docs/Build System.md`, `docs/reports/deep-audit-master-plan.md`,
`tools/build.bat`, `tools/compile_shaders.bat`, `shaders/shaders.bat`,
`tools/fix_build.py` (head), `tools/gen_compile_commands.py` (head),
`premake5.cmd`, `premake_log.txt`, `build/skygfx.vcxproj.user`, `AGENTS.md`.

## 1. Measured counts (this tree, 2026-12-20)

| Metric | Value |
|---|---|
| vcxproj `ClCompile` items | 165 entries / 164 unique - **1 duplicate** (`src/render/transparency.cpp`) |
| ... by origin | 115 Bullet TUs, 6 ImGui TUs, 44 src entries (43 unique) |
| `src/**/*.cpp` on disk | 59 - **16 not built** (2 deliberately commented out, 14 silently absent) |
| `.vcxproj.filters` `ClCompile` | 18 - 3 reference files not in the project, 28 src TUs have no filter entry |
| `Resource.rc` RCDATA entries | 90 - 0 referenced CSO missing on disk |
| `resource.h` IDs | 91 defines - **0 numeric collisions**, 0 name duplicates, 1 defined but never embedded (`IDR_CLOUDSSKYPS` 255) |
| CSO files on disk | 100 - 90 embedded, 10 orphans |
| Embedded CSOs never compiled | 5 frozen prebuilts (GTAIVVehicle_vs/ps, GTAIVBuilding_ps, SMAA, customBuildingVS) |
| CSO git tracking | 76 tracked; **35 of the 90 embedded CSOs untracked**; 11 tracked CSOs deleted in the working tree |
| fast_build shader jobs | 97 jobs / 95 unique targets - **2 target names written by two jobs** (`neoVehiclePass1VS.cso`, `neoVehiclePass2VS.cso`) |
| `backups/` | 50 files / 49 MB (never pruned) |
| `build/obj` | 174 objs / 28 MB |
| Doc claims checked against the tree | 19 contradicted (table in §6) |

## 2. Top 10 issues, ranked

### 1. `premake5.lua` is a decoy - regenerating it destroys the only working build (CRITICAL)
`build/skygfx.vcxproj` is the real, hand-maintained project (git: last committed 2026-10-02, modified in the working tree), while `premake5.lua` was last committed 2026-09-07. `premake5.exe` and `premake5.cmd` are tracked at the repo root and `location "build"` (`premake5.lua:3`) makes a run overwrite `build/skygfx.vcxproj`. A regenerated project would differ materially:
- libs: only `d3dx9` (`premake5.lua:72`) vs `d3d9.lib;d3dx9.lib;winmm.lib;rpnormmap.lib;dbghelp.lib;...` (`build/skygfx.vcxproj:82`).
- includes: no `external/d3d9`, no `plugin_sa`, no `normalmap_byDK`, no RWSDK37 d3d9, no Windows Kits `um` (`premake5.lua:28-45` vs `build/skygfx.vcxproj:63`).
- output: `targetdir "bin/%{cfg.buildcfg}"` (`premake5.lua:63`) vs `OutDir` = game dir plus a post-build copy+delete (`build/skygfx.vcxproj:46,92`).
- defines: `_CRT_USE_MM_LOADU_SI64=0` exists only in premake (`premake5.lua:68`).
- shader prebuild loops (`premake5.lua:55,57`) compile every `ps/vs` HLSL with `/E main` into `%%~nf.cso`, clobbering the frozen GTAIV prebuilts (`Resource.rc:15-18`) and colliding across subdirectories; the vcxproj instead has the prebuild disabled (`build/skygfx.vcxproj:88-90`).
- `os.getenv("RWSDK36")` (`premake5.lua:45`) is unset on this machine.
- `premake5.cmd` invokes the **vs2015** generator, while `premake_log.txt` records the last run as vs2022.

### 2. A fresh clone cannot be built with MSBuild alone (CRITICAL)
35 of the 90 embedded CSOs are untracked (`.gitignore` has `*.cso`), e.g. `BuildingPBRPS.cso`, `PipeChain*.cso`, `FXAA3.cso`, `Water_IV.cso`. The only producer is `tools/fast_build.py`; the vcxproj prebuild is `rem Shaders precompiled manually` (`build/skygfx.vcxproj:88-90`), so `rc.exe` fails on missing RCDATA inputs. Conversely 76 CSO binaries are tracked but 11 are deleted in the working tree (`GTAIV_ps20.cso`, `SSAO_ps20*.cso`) - the tracked set is inverted against the used set. `build/` and `*.vcxproj.filters` are gitignored yet tracked.

### 3. `build()` reports success when MSBuild fails (HIGH)
`tools/fast_build.py:678` runs MSBuild but `result.returncode` is never checked. Success is decided by the existence of `asi/dll/alt_dll` (`:700-709`) - the previous build's ASI is normally still there, so a failed link prints `Output: ...skygfx.asi` and returns True; `deploy()` then short-circuits (`:736-739`) and `commit_hash()` records the fingerprint as built (`:969`). Errors are only scanned in stdout (`:684-689`).

### 4. Two shader jobs write the same CSO - nondeterministic embedded shader (HIGH)
`neoVehiclePass1VS.cso` / `neoVehiclePass2VS.cso` are produced both by the single-entry rule from `shaders/vs/neoVehiclePass{1,2}VS.hlsl` (`tools/fast_build.py:411-440`) and by the multi-entry rows `main_neoPass1/2` from `vehiclePipeVS.hlsl` (`:450-451`). `Pool.imap_unordered` (`:537`) means completion order decides the winner. `docs/MASTER-TODO.md:107` assumes the multi-entry pass "runs later and overwrites them" - that is not guaranteed. The hash cache key is `path:entry` (`:361`), so both jobs can be "up to date" while the file on disk came from the other source.

### 5. The vcxproj compiles `transparency.cpp` twice (HIGH)
`build/skygfx.vcxproj:166` and `:184`, both introduced by the uncommitted working-tree edit. Two `cl.exe` runs write the same `obj` path - a write race under `/m`, wasted work otherwise. `IgnoreWarnCompileDuplicatedFilename` (`:15`) suppresses the only diagnostic.

### 6. Toolset/SDK pins disagree across three files (HIGH - reproducibility)
- `build/skygfx.vcxproj:18` `WindowsTargetPlatformVersion 10.0.19041.0`
- `Directory.Build.targets:3-4` `WindowsSdkDir` + `WindowsSDKVersion 10.0.26100.0\`
- `premake5.lua:66` `systemversion "10.0.26100.0"`
- `build/skygfx.vcxproj:63` hardcodes `...\Windows Kits\10\Include\10.0.26100.0\um` again, and lists the DirectX SDK Include before the Windows SDK `um`, so `d3d9.h` comes from the 2010 DX SDK.
- `build/skygfx.vcxproj:331` sets `WindowsSdkDir` a second time.
- `PlatformToolset v143` (`:26,32`) with no minor pin resolves to whatever VS2022 build is installed.
- `UseEnv=true` (`:19`) plus fast_build's vcvars environment cached for one hour (`tools/fast_build.py:225-260`) makes INCLUDE/LIB depend on the shell and the cache age.

### 7. The source list is hand-maintained and has drifted (MEDIUM-HIGH)
59 `.cpp` under `src/`, 43 unique compiled. 2 are commented out on purpose (`SMAA.cpp`, `normalmap_plugin.cpp`); 14 are silently absent: `test.cpp`, `HLSL_hook.cpp`, `menu_inject.cpp`, `custom_mode.cpp`, `mobile.cpp`, `pc_patched_mode.cpp`, `ps2_mode.cpp`, `xbox_mode.cpp`, `PC_GrassRenderer.cpp`, `PC_PlantsMgr.cpp`, `PC_PlantsMgr_overlay.cpp`, `particles_gpu.cpp`, `temporal.cpp`, `skygfx_bridge.cpp`. Several define APIs that are declared in headers and never called (`PS2Mode_ApplyDefaults`, `XboxMode_ApplyDefaults`, `MobileMode_ApplyDefaults`, `Temporal_BeginFrame`, `Bridge_Init`, `build_skygfx_screen`) - half-ported modules with no INI toggle. The filters file is older than the project: 3 of its 18 entries are not in the vcxproj (`HLSL_hook.cpp`, `SMAA.cpp`, `test.cpp`) and 28 TUs have no filter entry. `premake5.lua:15-20` globs `src/*.*`, i.e. it would compile all 16.

### 8. Build outputs live in the game directory (MEDIUM - hygiene + speed)
`OutDir` is `E:\games\gtasa_skygfx_plus\` for Release and Debug (`build/skygfx.vcxproj:46,53`); `ImportLibrary` and `MapFile` go there too (`:84-86`); the post-build copies DLL to ASI and deletes the DLL (`:92`). Consequences: a Debug build overwrites the live ASI; `skygfx.lib` (Dec 18) and `skygfx.map` (1.7 MB) accumulate; deleting the DLL makes the MSBuild Link target always out of date, so every build fully relinks (with `LinkIncremental=false`, `:45`).

### 9. `--fast` change detection misses build inputs (MEDIUM)
The fingerprint covers only `src/**/*.cpp|h|hpp` (`tools/fast_build.py:123-136`) and shaders (`:138-162`). Not covered: `resources/Resource.rc`, `resources/resource.h`, `build/skygfx.vcxproj`, `Directory.Build.*`, `third_party/bullet`, `external/imgui`. It is mtime+size based, so touching a file forces a rebuild while a content change that preserves mtime+size is missed. `check_changes()` runs twice per build (`:926`, `:946`).

### 10. Legacy build entry points are broken or dangerous (MEDIUM)
`tools/build.bat:7` and `tools/compile_shaders.bat:7` hardcode `cd /d E:\dev(dave)\skygfx_plus_expIV` (does not exist here); `build.bat`'s default branch calls `fix_build.py`, whose `PROJECT_DIR` is the same foreign path (`tools/fix_build.py:38`). `shaders/shaders.bat:1-2` uses CWD-relative paths and `/E main` for everything, clobbering frozen prebuilts. The docs point at `fix_build.py` (`docs/Build System.md:6,16,41`, `docs/00 - Index.md:14`).

### Below the top 10 (recorded, not ranked)
- `--shaders` and `--watch` ignore compile failure and exit 0 (`tools/fast_build.py:899-902`, `:905-911`).
- `--fast` validates all 97 shader entries and then compiles 90 - double FXC work (`:942-956`).
- `--check-shaders` validates 2 duplicate targets and 10 CSOs that are never embedded (`:582`).
- `deploy()` backs up the ASI on every deploy and never prunes: 50 files / 49 MB (`:748-752`).
- `deploy()` unlink list contains a suspicious `'.dl_l'` suffix (`:755`).
- INI deploy is dead: it only copies `bin/Release/skygfx.ini` (`:764-771`), which this vcxproj never produces.
- `build/skygfx.vcxproj.user` is tracked and points at `C:\Users\aap\games\gtasa` (`:4-5`, `:9-10`).
- `resources/VersionInfo.rc`/`.h` are UTF-16LE; `resources/Resource.aps` is a tracked binary.
- `external/microsoft.dxsdk.d3dx.9.29.952.8` is vendored but referenced by nothing (and its LICENSE.txt is deleted in the working tree).
- `resource.h` ranges are comment-enforced only: 240 sits in the "200-210" block (`:61`), 258 inside the "120-139" block (`:25`), 277 after the "260-264" block (`:142`) - no compile-time collision guard.

## 3. Best fix and what must change together

**Recommendation: declare `build/skygfx.vcxproj` the single source of truth, remove the premake path, and fix the project's own defects in the same change.**

Must change together:
1. Archive/delete `premake5.lua`, `premake5.exe`, `premake5.cmd`, `premake_log.txt` (the exe in the root is a loaded gun, and `premake5.cmd` calls the vs2015 generator while the last logged run is vs2022).
2. Update `tools/gen_compile_commands.py:13` ("Run premake5 first").
3. Update `docs/Build System.md` and `docs/00 - Index.md:14` to point at `tools/fast_build.py`.
4. Delete the duplicate TU (`build/skygfx.vcxproj:184`) and add a cheap guard so it cannot return (a duplicate-`ClCompile` check in fast_build or a pre-build assert).
5. Pin the SDK once: set `WindowsTargetPlatformVersion` to `10.0.26100.0` (`:18`), drop the `WindowsSdkDir`/`WindowsSDKVersion` overrides in `Directory.Build.targets` (or keep them there and remove `:63`'s hardcoded `um` path and `:331`), and keep the DirectX SDK include ordering explicit and commented.
6. Move `OutDir`/`ImportLibrary`/`MapFile` to `build/Release` (or `bin/Release`) and stop deleting `$(TargetPath)` in the post-build; copy to the game dir instead, restoring incremental linking.

If premake must remain: port every vcxproj setting into `premake5.lua` (libs, includes, OutDir, post-build, no shader prebuild) and prove the regenerated project builds the same binary; that is a much larger change and needs a shader/resource byte comparison.

## 4. Efficiency wins

1. Restore incremental link - stop deleting `$(TargetPath)` (`build/skygfx.vcxproj:92`); today every build relinks a 2.3 MB DLL from 164 TUs.
2. Remove the duplicate `transparency.cpp` compile (1 TU + race).
3. Bullet is 115 of 164 TUs - build it as a static lib once instead of recompiling inside the main project with the project's flags.
4. `--fast`: do not run `validate_shaders_parallel()` immediately before `compile_shaders_parallel()` (97 + 90 FXC runs); validation adds nothing the compile does not report.
5. Trim shader jobs to embedded CSOs (currently 10 non-embedded + 2 duplicate targets are still validated).
6. Drop the second `check_changes()` (`tools/fast_build.py:946`); reuse `shd_changed` from `:926`.
7. Release: `/FS` is pointless without a PDB (`build/skygfx.vcxproj:70`); `GenerateMapFile` costs link time (`:86`).
8. Use the x64 toolset (`vcvarsall amd64_x86`, `PreferredToolArchitecture=x64`) for MSBuild and cl.
9. Prune `backups/` (49 MB) and stop backing up on every deploy.
10. `--rebuild` cleans twice: `rmtree` of obj dirs and `/t:Clean;Rebuild` (`tools/fast_build.py:662-671`).
11. `kill_game_process()` runs `tasklist` twice per invocation (`:648`, `:723`).
12. Shader hash-cache keys are absolute paths (`:361`), so the cache is cold after moving the repo.

## 5. Legacy-path guarantee - build flags that can change runtime behaviour

| Flag / setting | Where | Why it matters | Verdict |
|---|---|---|---|
| `/Zc:threadSafeInit-` | `build/skygfx.vcxproj:70,104`; `premake5.lua:70` | Disables thread-safe local statics (no guard variables). Dropping it changes init guards/ordering in hook code. | Keep |
| Static CRT `/MT` (`MultiThreaded`, `MultiThreadedDebug`) | `build/skygfx.vcxproj:69,103`; premake `StaticRuntime:77,86` | Heap/CRT identity across the ASI boundary; `/MD` changes allocation ownership and crash behaviour. | Keep |
| `_CRT_USE_MM_LOADU_SI64=0` | `premake5.lua:68` **only** | Changes CRT intrinsic selection for unaligned 64-bit loads. Absent from the vcxproj - the clearest case where regenerating from premake changes codegen. | Reconcile |
| `EnableEnhancedInstructionSet=StreamingSIMDExtensions2` | `Directory.Build.props:3` | Global `/arch:SSE2` for every TU; raising it (AVX) would crash the ASI on non-AVX CPUs. It is the VS x86 default, so this is a pin, not a change. | Keep explicit |
| `CharacterSet MultiByte` | `build/skygfx.vcxproj:25`; premake `MBCS:65` | Selects A vs W entry points and string macros. | Keep |
| `ImageHasSafeExceptionHandlers=false` | `build/skygfx.vcxproj:81,114` | Required to link `rpnormmap.lib` (`tools/fix_build.py` note 2). Link-time, not runtime. | Keep |
| `NDEBUG` / `DEBUG` | `build/skygfx.vcxproj:62,99`; `premake5.lua:75,84` | Assert and `dbglog` paths. | Keep |
| `Optimization Full`, `FunctionLevelLinking`, `StringPooling`, COMDAT folding / `OptimizeReferences` | `build/skygfx.vcxproj:64-68,79-80` | Inlining and layout; changing them invalidates crash-address comparisons between builds. | Keep stable |
| Include ordering (DirectX SDK Include before Windows Kits `um`) | `build/skygfx.vcxproj:63` | Decides whether `d3d9.h`/`d3dx9.h` come from the 2010 DX SDK or the Win10 SDK; must stay matched to the DX SDK lib dir (`:83`). | Keep, comment |
| `UseEnv=true` + cached vcvars env | `build/skygfx.vcxproj:19`; `tools/fast_build.py:225-260` | Silently pulls INCLUDE/LIB from the shell; a different shell or a stale cache changes what is compiled. | Prefer `false` |
| `LinkIncremental=false` + post-build delete | `build/skygfx.vcxproj:45,92` | Binary layout churn between builds, so crash addresses differ build to build. | Change for speed, note the trade-off |

## 6. Toggleability and doc drift

Build-mode toggles (all in fast_build's `known` set, `tools/fast_build.py:839-843`):
default = always build; `--fast` = change detection; `--fastest` = no detection;
`--rebuild`/`--clean`; `--shaders`; `--deploy`; `--check-shaders`; `--check`;
`--watch`; `--force`; `--reset-env`; `--open`; `--no-deploy`; `--launch`.
Gaps: `--force` is undocumented in the docstring; `--shaders`/`--watch` do not
propagate failures; there is no `#ifdef` feature matrix - the 16 unbuilt TUs are
toggled by editing the vcxproj, not by an INI key.

| Doc claim | Tree reality |
|---|---|
| `docs/Build System.md:6` "fix_build.py handles everything" | `tools/fix_build.py:38` points at `E:\dev(dave)\skygfx_plus_expIV`; `tools/fast_build.py` is the working entry point |
| `docs/Build System.md:9` "MSVC v140+ (VS2015+)" | v143 / VS2022 (`build/skygfx.vcxproj:26`) |
| `docs/Build System.md:28` fxc example `ps_2_0` | every entry is ps_3_0/vs_3_0 (`tools/fast_build.py:411,443`) |
| `docs/Build System.md:31` "envCarPS.hlsl -> VehiclePBR_Modern.hlsl wrapper" | `shaders/ps/envCarPS.hlsl` has no `#include` at all |
| `docs/Build System.md:41` "auto-detects from vcvarsall" | paths are hardcoded (`tools/fast_build.py:65-67`) |
| `docs/00 - Index.md:14` "fix_build.py" | `tools/fast_build.py` |
| `docs/00 - Index.md:112` cites `build/skygfx.vcxproj:396-397` | the file is 335 lines |
| `docs/MASTER-TODO.md:107` neo VS "multi-entry runs later and overwrites" | unordered Pool completion (`tools/fast_build.py:537`) |
| `docs/MASTER-TODO.md:113` "FXAA3 not yet embedded" | `resources/resource.h:135` + `resources/Resource.rc:129`; `cso/FXAA3.cso` exists |
| `docs/MASTER-TODO.md:120` "six TUs at :165-170, headers :145-150" | `particles_gpu.cpp` is not in the project; `:145-150` hold two headers |
| `docs/MASTER-TODO.md:122` TreeAlpha at `resource.rc:114` | `resources/Resource.rc:126` |
| `docs/MASTER-TODO.md:122` Mirror "no CSO, no RC entry" | `resources/Resource.rc:135` + `cso/Mirror_Composite.cso` (516 B) |
| `docs/MASTER-TODO.md:126` coronaShield not listed | `build/skygfx.vcxproj:165` (and contradicts `:120` of the same doc) |
| `docs/MASTER-TODO.md:136` "55 globbed vs 49 listed sources" | 59 on disk vs 43 unique listed |
| `docs/MASTER-TODO.md:99` item 87 under "NEXT (3)" | marked DONE in the same line |
| `AGENTS.md:21` "Build output `build\Release\skygfx.dll`" | `OutDir` is the game directory (`build/skygfx.vcxproj:46`) |
| `tools/compile_shaders.bat:3` "All 68 shaders" | 97 shader jobs (90 unique embedded targets) |
| `premake5.cmd` invokes vs2015 | `premake_log.txt` records the last run as vs2022 |
| `tools/gen_compile_commands.py:13` "Run premake5 first" | premake must not be run (issue 1) |

Consistent, no drift: `AGENTS.md` FXC/MSBuild paths exist as written; the PBR IDs
in `AGENTS.md` (203/211/238/239/240) match `resources/resource.h`; the
`docs/00 - Index.md` "Stale" section claims nothing stale remains, which the
table above contradicts.

## 7. Placement

- This report: `docs/reports/deep-audit-build-docs.md` (new file, next to
  `docs/reports/deep-audit-master-plan.md`).
- Fix owners: `build/skygfx.vcxproj` + `Directory.Build.*` (build config),
  `tools/fast_build.py` (tooling), `docs/Build System.md` + `docs/00 - Index.md`
  + `docs/MASTER-TODO.md` (docs). No `src/` change is implied by any finding.
- Archive/delete candidates (each needs an owner decision): `premake5.lua`,
  `premake5.exe`, `premake5.cmd`, `premake_log.txt`, `tools/fix_build.py`,
  `tools/build.bat`, `tools/compile_shaders.bat`, `shaders/shaders.bat`,
  `external/microsoft.dxsdk.d3dx.9.29.952.8`.

Fix type: audit | Duration: 20:13-20:28 UTC | Files: docs/reports/deep-audit-build-docs.md
