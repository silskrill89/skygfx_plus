# Dedupe: dead/legacy RW code removal — `defaultFuncs.cpp`, `main_internal.h`, `diagnostics.h`

**Fix type:** dedupe | **Date:** 2026-12-26 (UTC) | **Lane:** subagent (write scope: `src/rw/defaultFuncs.cpp`, `src/rw/normmap_stubs.cpp`, `src/core/main_internal.h`, `src/core/diagnostics.h`, this report only)

## Summary

| File | Action | Result |
|---|---|---|
| `src/rw/defaultFuncs.cpp` | Emptied (tombstone comment) | 593 → 20 lines; 7 dead functions + 1 static helper removed |
| `src/core/diagnostics.h` | Removed stale `diag_removeVEH` decl + `DIAGNOSTICS_DISABLED` stub macro | replaced by a NOTE comment pointing at the Q48 decision |
| `src/core/main_internal.h` | Removed **42 duplicate declarations** (exact-text matches already declared in headers this file includes) | 113 → 71 decls; 0 remaining duplicates, 0 stale |
| `src/rw/normmap_stubs.cpp` | **No change** — all 47 symbols are live ABI forwarders for `rpnormmap.lib` | verified with `dumpbin /symbols` (see below) |

No live behavior touched: no hooks, config paths, legacyFaithful code, or receipts were modified. All edits are declaration/comment removals plus one dead-code file emptied.

## 1. `src/rw/defaultFuncs.cpp` — removed symbols

Every symbol was verified with whole-repo grep (`\bname\b`, comments excluded):

| Symbol | Kind | Evidence |
|---|---|---|
| `D3D9RenderNotLit` | function | callers: only the two callbacks in this file (`defaultFuncs.cpp:109,564`); decl `skygfx.h:1545` |
| `D3D9RenderPreLit` | function | callers: only this file (`:113,:579`); decl `skygfx.h:1546`; comment-only mention `corona_draw.cpp:86` |
| `CCustomBuildingDNPipeline__CustomPipeRenderCB` (unsuffixed) | function | only use: `defaultFuncs.cpp:404` (inside `CreateCustomObjPipe` below). Live pipeline uses `..._PS2/_Xbox/_Sphere/_PBR/_Switch` (buildingPipe.cpp) |
| `reinstance` | static helper | only caller: `CCustomBuildingDNPipeline__CreateCustomObjPipe` in same file |
| `DNInstance_default` | function | 0 callers in `src/`; decl `skygfx.h:1547`; live path uses `DNInstance_PS2` |
| `CCustomBuildingDNPipeline__CreateCustomObjPipe` (unsuffixed) | function | 0 callers; hooks target `..._PS2` (`buildingPipe.cpp:5294-5295` → `0x5D7100/0x5D7D90`) |
| `CCustomCarEnvMapPipeline__CustomPipeRenderCB` (unsuffixed) | function | 0 callers; decl `skygfx.h:1548`; live path uses `..._exe/_PS2/_Specular/_Xbox/_leeds/_mobile/_EnvPBR/_Env/_Switch` (vehiclePipe.cpp) |

Matches prior audit rows (`docs/reports/dead-source-inventory.md:260-262`, `deep-audit-extras-rw.md:324-327`: "no callers anywhere in `src/`").

### Remaining references to removed symbols

| Reference | Location | Status |
|---|---|---|
| `D3D9RenderNotLit` / `D3D9RenderPreLit` / `DNInstance_default` / `CCustomCarEnvMapPipeline__CustomPipeRenderCB` decls | `src/skygfx.h:1545-1548` | **out of write scope** — harmless: declarations with no users do not affect codegen or link |
| `dword_C02C20`, `gCarEnvMapLight`, `D3D9SetRenderMaterialProperties`, `D3D9RestoreSurfaceProperties` | defined `gta.cpp:69,15,153,152` | now unreferenced except WRAPPER/export surface; live in `gta.cpp` (out of scope) — reported, not touched |
| Comment mentions | `corona_draw.cpp:86`, `buildingPipe.cpp:1491`, various docs | comments only |
| Build system | `build/skygfx.vcxproj:218` (`ClCompile ..\src\rw\defaultFuncs.cpp`) | kept compiling the (now empty) file — **no vcxproj edit needed/allowed** |

## 2. `src/core/main_internal.h` — 42 duplicate declarations removed

Method: parsed every declaration in the file, normalized (whitespace/`extern`), intersected against every header `main_internal.h` itself includes (`skygfx.h`, `main_exports.h`, `diagnostics.h`, …). Removed only **exact-text matches** that survive in an included header (include-guard `#ifndef MAIN_EXPORTS_H` and `skygfx.h` regions verified unconditional). A symbol was also re-checked to have ≥1 definition-bearing cpp reference after the edit.

Removed (each still declared in the header shown):

- → `main_exports.h`: `disableClouds`, `disableGamma`, `fixPcCarLight`, `transparentLockon`, `fixShadows`, `privateHooks`, `forceWindShader`, `fixingSAMP`, `myDefaultCallback`, `CTagManager__RenderTagForPC`, `CTagManager__SetupAtomic_orig`, `CTagManager__SetupAtomic`, `CTagManager__RenderTag`, `setTextureAndColor`, `fixSeed`, `saveIntensity`, `rxD3D9DefaultRenderCallback_Hook`, `CPlantMgr_Initialise`, `ps2srand`, `doglare`, `renderMoonMask`, `CSkidmarks__Render_orig`, `CSkidmarks__Render`, `PipelinePluginAttach`, `myPluginAttach`, `CWaterLevel__RenderAndEmptyRenderBuffer`, `CWaterLevel__RenderAndEmptyRenderBuffer_hook`, `afterStreamIni`, `explicitBuildingPipe_tmp` (29)
- → `skygfx.h`: `explicitBuildingPipe`, `iCanHasNeoDrops`, `iCanHasbuildingPipe`, `iCanHasvehiclePipe`, `iCanHasSunGlare`, `UG_mod`, `numConfigs`, `currentConfig`, `gRenderingSpheremap`, `pipeDeviceStateSet`, `findInis`, `readIni`, `installMenu` (13)

### Checks requested by the orchestrator

- **`texdbOffset` extern (line 39): NOT stale — kept.** `src/core/main_misc.cpp:163` uses it and includes only `main_internal.h` (no `texdb_internal.h`, which is included only by `texdb*.cpp`). Removing this extern would break the build.
- **ragdoll / Bullet leftovers: none present.** Whole-`src/` grep for `ragdoll|Bullet` → 0 matches (Bullet is vendored in `third_party/bullet/` via `premake5.lua:67`, but no `src/` TU references it; touching that is outside this lane's scope).
- **Full sweep:** all 101 original declarations were re-verified: 0 with no cpp reference, 0 with declarations but no definition (link would fail otherwise). The 42 removed were the only provable redundancy.

## 3. `src/core/diagnostics.h` — stale `diag_removeVEH`

- Removed the declaration (old lines 67-68) and the `DIAGNOSTICS_DISABLED` stub macro (old line 25).
- Evidence: definition was removed earlier (`diagnostics.cpp:1312`: "Q48 decision: no diag_removeVEH. The VEH is installed once at load"); whole-repo grep found **no call sites** (only decls + that comment).
- Replaced with a NOTE comment so the intent stays documented. `diag_installVEH` untouched (live: `main.cpp:563`).

## 4. `src/rw/normmap_stubs.cpp` — kept in full (no removals)

- Every one of the 40 functions + 7 `selectany` globals was checked against the **actual linked library**: `dumpbin /symbols` on `E:\SDKs\Renderware 3.7 SDK (For Windows) Full\RWSDK37\Graphics\rwsdk\lib\d3d9\release\rpnormmap.lib` (the only `rpnormmap.lib` reachable from the vcxproj `AdditionalLibraryDirectories`; the `normalmap_byDK_1.01\sources` dir contains no `.lib`).
- Result: **all 47 stub symbols appear as external `UNDEF` references of `rpnormmap.lib`** — each is a load-bearing ABI forwarder; removing any would break the link (`LNK2019`).
- Note: the working tree already contained **pre-existing uncommitted modifications** to this file from an earlier lane (return-type corrections `int→void`, `bool→int`, pointer-width `RwEngineInstance`/`_RwD3DDevice`); they were preserved untouched.

## 5. Duplicate copy-paste helper check (in-scope files)

- `clamp(float, float)` — single definition (`main.cpp:94`), used (`main_lights.cpp:42-48`): kept.
- `normmap_stubs.cpp` forwarders vs `gta.cpp` WRAPPERs: no symbol overlap (any overlap would be a `LNK2005` today; build links clean).
- No duplicated format/clamp helpers found inside the four in-scope files.

## 6. Validation

| Check | Result |
|---|---|
| `tasklist \| grep gta_sa` (pre-build) | game running initially (PID 12768), **exited before build** → no ASI file lock |
| `python tools/fast_build.py --fastest` | **attempt 1/5 → EXIT=0** (no retries needed) |
| Shaders | 11 compiled, 85 up-to-date, **0 failed** (15 known no-IDR skips, pre-existing) |
| MSBuild Release\|Win32 | OK, 70.62 s incremental |
| ASI | `E:\games\gtasa_skygfx_plus\skygfx.asi` — **2,715,136 bytes**, mtime **2026-12-26 00:39:59 UTC** (baseline 00:30:13; same byte count = section alignment, content rebuilt) |
| `build/obj/Release/defaultFuncs.obj` | rebuilt 00:39:56, **1,713 bytes** (tombstone only) |
| `dumpbin /symbols skygfx.asi \| grep DNInstance_default\|D3D9RenderNotLit\|CCustomCarEnvMapPipeline__CustomPipeRenderCB` | **0 matches** — dead code confirmed gone from the binary |
| Post-edit re-scan of `main_internal.h` | 71 decls remain; 0 exact-duplicates; 0 decls without a cpp reference |

**Skips:** none. Nothing outside the four in-scope files + this report was edited.

## 7. Hardening

- Removal-only pass: no code paths, allocations, or render-state changes introduced → no new leak/guard surface.
- `defaultFuncs.cpp` reduced to comments (no executable code).
- Pre-existing dirty working-tree state (`normmap_stubs.cpp`, `diagnostics.h` hunks from earlier lanes; `main_internal.h` untracked) was preserved, not reverted.
