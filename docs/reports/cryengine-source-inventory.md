# CryEngine Source Inventory

Read-only CE1-lane audit of every CryEngine source tree on disk (2026-12-20).

## TL;DR

- **7 CryEngine artifacts found**: 6 directories + 1 zip. Only **4 are real source trees**; 1 is a config fragment, 1 is a mod SDK, 2 directories + 1 zip are the **same CE5-era engine snapshot** duplicated.
- **No CE 3.8.x source tree exists on this machine.** The only "Crysis" material is a CryEngine-**2** mod SDK (game code + CryCommon headers) and a folder of 12 `.cfg` files. No Crysis/CE2 renderer or shader source anywhere.
- **Authoritative picks**: CE1 rendering → `FarCry-CE1`; CE5 improvements → `CRYENGINE-5` (has git provenance; the other two copies are byte-identical duplicates); Crysis-1-era → **none / partial**, only `Crysis-CE2-ModSDK` for API structs.
- **"100% Crysis 1 coverage" is not achievable from the current trees** (~0% of the renderer). Details in the verdict section.

> **Naming/version conflict to flag:** the brief labels "Crysis-1-era rendering" as *CE 3.8.x*. Crysis 1 (2007) shipped on **CryEngine 2**, not CE 3.8 (CE 3.8 is the Crysis 3 / CryEngine 3 generation, 2013). Nothing on disk is CE 3.8. The directory `E:/SDKs/CRYENGINE-1` is *also* misleadingly named: its contents are a subset of the CE5-era engine, **not** CryEngine 1.

## Per-tree table

| # | Path | Engine / version | Size (files) | Key dirs | Quality |
|---|------|------------------|--------------|----------|---------|
| 1 | `E:/SDKs/FarCry-CE1` | **CryEngine 1** (Far Cry, 2004). Repo `OpenFarCry1/Far-Cry-1-CryEngine1`, `main` @ `38da528` (2024-06-01) | 52 MB (4,160) | `Cry3DEngine`, `CryCommon`, `CrySystem`, `CryPhysics`, `CryNetwork`, `RenderDll/{Common,XRenderD3D8,XRenderD3D9,XRenderNULL}`, `Editor`, `ResourceCompiler*`, `FARCRY` | **High** – complete CE1 engine + renderer source (D3D8/D3D9/NULL). Shader *system* code present (`RenderDll/Common/Shaders`), but no `.fx` shader scripts or game assets. |
| 2 | `E:/SDKs/Crysis` | Crysis 1 (CE2) – **game config only** | 40 KB (12) | `Game/Config/CVarGroups/sys_spec_*.cfg` | **None for source** – 12 config files, zero code/shaders. |
| 3 | `E:/SDKs/Crysis-CE2-ModSDK` | **CryEngine 2** Crysis 1 Mod SDK. Repo `ccomrade/c1-mod-sdk`, `main` @ `af3cb7a` (2025-01-21) | 7.8 MB (630) | `Code/CryEngine/CryCommon` (headers), `Code/CryEngine/CryAction`, `Code/Mod` (game DLL), `Docs` | **Low–medium for engine work** – CryCommon headers + game/mod code only. **No renderer, no shaders, no Cry3DEngine.** Good for CE2 API/struct signatures. |
| 4 | `E:/SDKs/CRYENGINE-1` | **CE5-era engine source (2016)**, *not* CE1. Repo `AFCStudio/CRYENGINE-1`, `release` @ `63418e7` (2016-05-24) | 49 MB (4,266) | `Code/CryEngine/{CryCommon,CrySystem,Cry3DEngine,RenderDll/XRenderD3D9,CryAction,…}` | **Medium** – engine + renderer code, but a **truncated subset**: no `Engine/Shaders`, no `Code/Libs`, no `Tools`, no `Sandbox`, no `GameSDK`. Shares byte-identical files with tree #5. |
| 5 | `E:/SDKs/CRYENGINE-5` | **CE5-era engine source (2016 fork; README updated 2023)**. Repo `MergHQ/CRYENGINE`, `release` @ `8b63f61` | 250 MB (9,822; 9,793 non-git) | `Code/CryEngine`, `Code/{CryExtensions,CryManaged,GameSDK,GameZero,GameMono,Launcher,Libs,Sandbox,Tools}`, `Engine/{Shaders(156),EngineAssets,Config,Fonts}`, `Editor`, `Tools`, `GameSDK`, `GameZero` | **High** – full CE5 source distribution (source-only; no SDKs or retail game assets). Canonical copy because it carries git provenance. |
| 6 | `E:/dev(dave)/releases/GTASource/CRYENGINE-release` | Same CE5-era snapshot as #5 | 170 MB (9,793) | identical to #5 | **Duplicate** – byte-identical file set to #5 minus `.git` (diff of recursive file lists: only `.git/*` entries differ). No provenance of its own. |
| 7 | `C:/Users/aaaaaaaaa/Downloads/CRYENGINE-release.zip` | Same CE5-era snapshot as #5/#6 (zip comment commit `8b63f61`, dated 2023-05-10) | 93.3 MB compressed / 339.5 MB, 10,621 entries | `CRYENGINE-release/{Code,Engine,Editor,Tools,GameSDK,…}` | **Duplicate archive** – not extracted. Same commit `8b63f61` as #5 HEAD. |

## Version determination

No tree carries an explicit engine version macro. `Code/CryEngine/CryCommon/CryCore/Project/Version.h` exists in the CE5-era trees but resolves to `CRYENGINE_CONFIG_VERSION_*`, which is not defined anywhere in-tree (values come from build config). Version was therefore inferred from:

- Copyright/headers `(C) 2016 Crytek GmbH`, `waf_branch_spec.py` (`waf-1.7.13`, Qt 5.5 SDK paths) → CE 5.3-era (2016).
- CryCommon layout `CryCommon/CryCore/Project/…` + `CryCommon/CryRenderer/RenderElements/…` → CE 5.x restructuring (CE 3.8 used a flatter `CryCommon`).
- Git remotes/commits and file mtimes for provenance.
- `FarCry-CE1` dir layout (`Cry3DEngine`, `RenderDll/XRenderD3D8`) → CryEngine 1.
- `Crysis-CE2-ModSDK` README explicitly targets *Crysis (2007)* → CryEngine 2.

## Duplicate analysis

Trees **#5, #6 and #7 are the same content** (commit `8b63f61`):
- `diff` of recursive file lists between #5 and #6 returns only `.git/*` entries.
- #7's zip comment is the same commit hash.

Tree **#4** is a strict subset of the same source: shared files (e.g. `CryCommon/CryCore/Project/Version.h`, `CryCommon/CryRenderer/RenderElements/CREPostProcess.h`) are md5-identical to #5.

## Authoritative picks

| Purpose | Pick | Why |
|---------|------|-----|
| **CryEngine 1 rendering reference** | `E:/SDKs/FarCry-CE1` | Only CE1 tree; full renderer (D3D8/D3D9/NULL) + shader system source. |
| **CE5 improvements / modern reference** | `E:/SDKs/CRYENGINE-5` | Full CE5 source with git provenance. Use it, not #6/#7 (identical duplicates). |
| **Crysis-1 (CE2) reference** | `E:/SDKs/Crysis-CE2-ModSDK` (API/structs only) | Only Crysis source on disk; no renderer. `E:/SDKs/Crysis` adds nothing but configs. |
| **Ignore** | `E:/SDKs/CRYENGINE-1`, `E:/dev(dave)/…/CRYENGINE-release`, `CRYENGINE-release.zip` | Subset/duplicates of `CRYENGINE-5`. |

## Coverage verdict — "100% Crysis 1 coverage"

**Not met. Estimated renderer-source coverage: ~0%.**

- Crysis 1 runs on **CryEngine 2**. The only Crysis code present is the Mod SDK (`CryCommon` headers, `CryAction`, `Mod` game DLL) with **no** `Cry3DEngine`, no `RenderDll`, no shader assets.
- `E:/SDKs/Crysis` is 12 `.cfg` files.
- The CE5 trees (`CRYENGINE-5` etc.) are a **different generation** (CE5, 2016) and cannot stand in for CE2 rendering.
- `FarCry-CE1` is CE1 (a predecessor), useful for lineage but not Crysis.

To reach genuine Crysis 1 coverage you would need CryEngine 2 engine/renderer source (not public; only the Mod SDK headers are) **plus** the game's shader assets and build. With the trees on disk, the realistic ceiling is "CE2 header/API parity from the Mod SDK", not 100%.
