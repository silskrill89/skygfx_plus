# Wheels / SA Tuning Overhaul (MCLA "Definitive Edition" community port) — merge plan

Status: docs-only, read-only survey + merge design. This lane wrote this file only
(`docs/reports/wheels-extender-merge-plan.md`); no source, INI, build or resource edits,
no builds run.
Snapshot: 2026-12-25T20:08Z. Repo tree: `C:\Dev\shaisse_hub\skygfx_plus` (`24d911a`).
Evidence labels: **[V]** read in this lane; **[D]** cited from a report/doc; **[OPEN]** decision or runtime proof pending.

## 0. TL;DR

- **Canonical source to merge: `E:\dev(dave)\projects\sa_tuning_overhaul`** (ASI name
  `sa_tuning.asi`). It is not a wheel side-project: it is the community "MCLA / Definitive
  Edition" tuning port — wheels carrier architecture + tuning/shop/garage + handling +
  upgrade bounds + material/alpha/damage engine amendments + persistence + PnS economy,
  on one hook manager with HK-01..HK-13 and lane-D rows D8/D9/D11/D14. Its wheel layer is
  the most advanced of every candidate surveyed and is the primary thing the user asked
  for. [V] (see §1, §2)
- The other candidates are **predecessors** of the same idea:
  - `wheels_extender_asi` (gta_bridge_launcher) and
    `skygfx_plus_expIV/archive/wheels_extender` (and `broken_build/src/wheels_extender.cpp`)
    are the **disabled** wheel-DFF extender line (hooks intentionally not installed;
    mid-frame `RpAtomicSetGeometry` crash documented). Superseded. [V] (§1.2, §1.3)
  - `releases/Wheels_extender` is a July build snapshot of the older line. Superseded. [V] (§1.4)
  - This repo's own `src/extras/wheels.cpp/.h` is a 96-line metadata loader (filename →
    `WheelClass` heuristic), not a runtime system. It overlaps in intent only. [V] (§4)
- **Merging means three build targets in this repo**: `skygfx.asi` (unchanged, stays
  independent), `sa_tuning.asi` (imported module, can build alone or with skygfx), and
  `sa_expansion.asi` (currently not present in either tree — treated as an external peer
  with the same interop contract; [OPEN] §12 Q1). Shared interop goes through a small
  versioned C-ABI header resolved at runtime by module name/export — no link-time coupling
  between the ASIs. [D/INF] (§7)
- **One hard blocker must be fixed in M2**: sa_tuning's lane-D hook **D8 = 0x7323C0**
  (`RenderWheelAtomicCB`) is the *same* address skygfx installs with `InjectHook` at
  `src/render/vehiclePipe.cpp:4841`. Both are unconditional single-hook bodies; they will
  stomp each other. [V] (§4.1)

---

## 1. Candidate survey

| # | Path | Size / files | Build system | Output ASI | Language | State |
|---|---|---|---|---|---|---|
| A | `E:\dev(dave)\projects\sa_tuning_overhaul` | 1.6M `data/`, 944K `src/`, 2.0M `docs/`, 4.7M `external/`, 11M `build/`; ~125 source files; `wheel_scale_shadow.obj` 29,400 B + `upgrade_remove.obj` 14,381 B + `vehicle_identity.cod` 52,977 B are stale build junk in the root | MSBuild `build\sa_tuning.vcxproj` driven by `tools\build.py` (adapted from `skygfx_plus_expIV/tools/fast_build.py`); `tools\package.py` reproducible zip; `tools\doctor.py`, `validate_tuning.py`, `assemble_tuning.py` | `sa_tuning.asi` (`build.py:56` `ASI_NAME = "sa_tuning.asi"`, `vcxproj:62` `TargetName sa_tuning`, `.dll` then renamed) | C++17, Win32, `/arch` 32-bit; stdlib + `external/` vendored headers | **Canonical / current** (2026-12-23 tree, CHANGELOG 0.1.0) |
| B | `E:\dev(dave)\projects\gta_bridge_launcher\wheels_extender_asi` | 13,953 B `INTEGRATION_PLAN.md`, `src/` 3 files (10,633 + 893 + 677 B), prebuilt `bin\wheels_extender.asi` 155,648 B | `premake5.lua` + `build_asi.bat` (premake from `III.VC.SA.LimitAdjuster`, VS2022 MSBuild) | `wheels_extender.asi` | C++ (no STL except `<string>`) | Obsolete. Hooks disabled, DFF loading `#if defined(WHEELS_EXTENDER_LOAD_DFF)` never defined (so the pool is never allocated), `bypass=1` default |
| C | `E:\dev(dave)\skygfx_plus_expIV\archive\wheels_extender` | 12,165 B `.cpp` + 493 B `.h` | none (archive; included skygfx's `skygfx.h` + `ini_parser.hpp`) | none (was compiled into skygfx) | C++ | Obsolete. `WheelsExtender_Install()` is an empty function — the `InterceptCall(..., 0x7323C0)` line is commented out |
| D | `E:\dev(dave)\broken_build\src\wheels_extender.cpp` | 11,653 B | none | none | C++ | Obsolete; earlier revision of C (diff = comment text only) |
| E | `E:\dev(dave)\releases\Wheels_extender` | 12,437 B cpp, `build.py`/`build.bat`/`premake5.lua`, empty `models/wheels/`, empty `build/` | plain `cl.exe` script + premake5 | `Wheels_extender.asi` | C++17 | Obsolete, July 1 snapshot, no `dllmain`, no hooks |
| F | `E:\dev(dave)\projects\sa_tuning_overhaul\src\wheels\carrier.cpp/.h` | 66,792 + 21,489 B | (part of A's vcxproj) | — | C++ | **Included in A** |
| G | `E:\dev(dave)\projects\sa_tuning_overhaul\src\engine\wheel_*.{h,cpp}` + `wheel_render.h` | wheel_render 12,293 + 10,561 B; wheel_scale_shadow 17,907 + 6,908 B | (same) | — | C++ | **Included in A** |
| H | Docs | `E:\dev(dave)\SKYGFXPLUS_DOCS\Wheels.md` (19,600 B); A's `docs/plan/0[1-3]-wheel-*.md`, `docs/plan/lane-E-wheels.md` (43,959 B), `docs/plan/lane-K-wheels-deep.md` (46,398 B), `docs/impl/V-06*`, `V-07*`, `D-02-wheel-scale-shadow.md` | — | — | — | Reference (A supersedes) |
| I | `E:\dev(dave)\projects\sa_tuning_overhaul\wheel_scale_shadow.obj` | 29,400 B | — | — | compiled object | junk, not a source artefact (same for the other `.obj`/`.cod`/`.pdb`/`nul` files in the root) |

### 1.1 Why A is canonical [V]

- Only candidate that builds and ships a working end-to-end plugin design: `docs/decisions/plugin-layout.md`
  (D-A9-1, accepted 2026-12-23) fixes layout = **one ASI + `tuning.dat` + `MODELS/TUNE.IMG`**,
  config `sa_tuning.ini`, log `sa_tuning_dbg.log`; per §1 rules: "one ASI owns every hook; features
  self-register; there is no cross-ASI ABI to invent".
- Only candidate that has a hook registry with **address + signature + priority + double-hook guard
  + undo log** (`src/core/hookmgr.h`, `src/hooks/registry.h`), which is what makes a merge
  possible at all — the older extender lines use raw `InjectHook`/`InterceptCall` with no ledger.
- Only candidate with a **wheel architecture** (`src/wheels/carrier.h` header comment, §"Hard rules"):
  one carrier `RpAtomic` per wheel dummy, one shared multi-stage wheel model per `wheel_sets`
  entry, stage atomics with `rpATOMICRENDER` toggling, no live mutation in a render callback,
  never destroying vanilla atomics, every bind has one unbind.
- Only candidate with tests (`src/pns/pns_tests.cpp` 30,032 B, `economy_tests.cpp` 10,134 B,
  `WheelCarrierSelfTest()` declared `carrier.h:543`).
- Only candidate with provenance/licence table (`external/README.md`: RW 3.7 headers, DK22Pac
  plugin-sdk (zlib), thelink2012/injector (zlib), linb INI parser (zlib), nlohmann/json 3.11.3
  (MIT), CPatch — local; manifests/hashes recorded).
- `SKYGFX_CAPABILITIES.md` in that tree is an **interop brief written to/for skygfx_plus** (dated
  2026-12-23): its closing line reads "Prepared by doc-writer lane for the skygfx_plus <->
  sa_tuning_overhaul interop exchange", i.e. the exchange has started but no contract has been
  signed.

### 1.2 What A actually contains (module inventory) [V]

| Area | Files | Notes |
|---|---|---|
| core | `src/core/{main,config,hookmgr,thunk,version,plugin,sdk_smoke}.{cpp,h}` | ASI entry, self-location, log `sa_tuning_dbg.log`, SEH detach, INI parser + `Profile=` overlay, hook manager, signature-anchor version guard, thunk resolver |
| wheels | `src/wheels/carrier.{h,cpp}` (66,792 B); `src/engine/wheel_render.{h,cpp}`; `src/engine/wheel_scale_shadow.{h,cpp}` | carrier bind/unbind, stage selection, per-wheel scale in an ASI-side shadow (never writes `CVehicle::m_fWheelScale` +0x458, `wheel_scale_shadow.h` header comment) |
| engine amendments | `alpha_guard`, `damage_slots`, `handling_instance`, `material_restore`, `mod_apply`, `upgrade_bounds`, `upgrade_slots`, `vehicle_detail` | ~300 KB of `src/engine/` |
| hooks | `registry.cpp` (28,219 B) HK-01..HK-13 + D8/D9/D11/D14; `garage_dispatch`, `load_restore`, `menu_input`, `shopping`, `spawn`, `upgrade_add`, `upgrade_remove`, `vehicle_identity` | all through `HookManager` (priority P0..P3, `MayInstall`, `TestSignature`) |
| data | `src/data/prices`, `validate` (82,996 B), `vmt_slots`; `data/tuning.dat` 3,361,563 B (`SATUNING` format v1) | |
| persist | `checksum`, `current_car`, `migration`, `reapply`, `record_iter`, `tlv` | save hardening |
| pns (shop/economy pop) | `bribe`, `door_state`, `economy_tests`, `edge_cases`, `pns_config`, `pns_tests`, `price_ladder`, `repair`, `shared_widgets`, `walkin` | |
| pop / shop / debug | `ped_cycles`, `vehicle_demand`, `page_tree`, `perf_counters` | |
| external (vendored, never packaged) | `ini_parser.hpp` 12,818; `injector`, `nlohmann`, `patch`, `plugin_sa`, `rw` | `external/README.md` provenance + sha256 |
| tools | `build.py`, `doctor.py`, `package.py`, `assemble_tuning.py`, `validate_tuning.py`, `p1_manifest.py`, `inspect_pe.py`, `era_audit.py`, `perf_report.py`, `installer/` | |
| docs | `CHANGELOG.md`, `RELEASE.md`, `docs/plan/*`, `docs/impl/*`, `docs/recon/*`, `SKYGFX_CAPABILITIES.md`, `docs/decisions/plugin-layout.md`, `docs/impl/hook-ownership.md` | |
| tests | `src/pns/pns_tests.cpp`, `src/pns/economy_tests.cpp`, `WheelCarrierSelfTest` | in-tree unit suites; `docs/impl/Q-06-test-harness.md` is design-only (`tests/matrix/` does not exist yet) |

### 1.3 How the old extender line works (and why we do not port it) [V]

- `archive/wheels_extender/wheels_extender.cpp`: INI `[WheelExtender] enabled/bypass/wheelsDir/maxWheels/debugLogging/weights0..7`,
  8 wheel classes (`WHEEL_CLASS_*`), hash-based selection (`SelectWheelClass` — deterministic on model id),
  loads `models/wheels/*.dff` through `RwStreamOpen`/`RpClumpStreamRead`/`RpClumpForAllAtomics`.
- It then had **no** working assignment: `WheelsExtender_RenderWheelCB` confirms the 10 line "DEAD
  CODE" block (comment at the `RpAtomicSetGeometry` call site) and `WheelsExtender_Install()` is
  empty because mid-frame geometry swap corrupts the D3D9 stream/instanced data. The standalone
  `wheels_extender_asi` copy is the same file with the RW calls stubbed behind
  `#if defined(WHEELS_EXTENDER_LOAD_DFF)` and `bypass=1` default.

---

## 2. Recommended canonical + merge shape

| Decision | Choice | Reason |
|---|---|---|
| Source of truth for the wheel/tuning system | `sa_tuning_overhaul` (candidate A), full tree | only complete implementation; only one with hook ledger and tests |
| Old extender line (`wheels_extender*`) | **do not import as code**. Harvest only: `wheels_extender.ini` key names + the 8 class names as a naming reference. | hooks disabled, no working swap, superseded by the carrier design |
| This repo's `src/extras/wheels.cpp` | keep for now as a legacy metadata reader (it is the only consumer of `wheels_meta.json`, called from `src/render/vehicle_env.cpp:283-284`); mark deprecated and retire in M3 once the catalog replaces it | 96-line loader, harmless, zero callers besides that one |
| Merge layout | **three sibling modules in this repo, three ASI outputs**: `skygfx.asi` unchanged; `sa_tuning.asi` imported; `sa_expansion.asi` peer (external for now) | keeps `skygfx.asi` independent (the repo's deploy target and user's current baseline) |
| Link coupling | none between ASIs — runtime C-ABI lookup (`GetModuleHandleA("skygfx.asi")` → `GetProcAddress`) | ASI loader has no cross-plugin ABI (same argument as `plugin-layout.md` §1) |
| Primary risk to clear first | the `0x7323C0` double hook (§4.1) | address collision = silent UI/wheel regression |

---

## 3. Repo side — the wheel surfaces already here (as-is state) [V]

| Surface | Location | Size | What it does |
|---|---|---|---|
| wheel metadata loader | `src/extras/wheels.h`, `src/extras/wheels.cpp` | 1,094 / 3,659 B (96 lines) | reads `models\wheels\wheels_meta.json`; `enum WheelClass` = SPORT, MUSCLE, SUV, SEDAN, BIKE, TRUCK, LOWRIDER, TUNER (`wheels.h:7-16`); `struct WheelEntry {index, filename[32], vehicle[64], frameName[64], wheelClass, RpAtomic*, loaded}` |
| caller | `src/render/vehicle_env.cpp:283-284` | 44,036 B | `Wheels_Init(gameDir)` — only reference to `wheels.h` |
| vehicle groups | `src/extras/vehicles.cpp:403-406` `GetVehicleGroup(modelID)` | — | returns `VGROUP_STANDARD` for unknown id; `VGROUP_*` enum is what the old extender's `SelectWheelClass` assumed |
| model index bridge | `src/extras/veh_shaders.cpp:679` `VehShaders_GetModelIndex(void*)` | 38,749 B | atomic → model index; the old extender called this from its render CB |
| wheel render hook | `src/render/vehiclePipe.cpp:4796-4809` `CVisibilityPlugins__RenderWheelAtomicCB`; installed at `:4841` `InjectHook(0x7323C0, …, PATCH_JUMP)` | 229,461 B | sets `renderingWheel` flag (used to suppress the spec path on every vehicle mesh, `vehiclePipe.cpp:230`, `:397`, `:1212`, `:4199-4204`) and calls `AtomicDefaultRenderCallBack`; has a `__try/__finally` guard restoring the nested value |
| wheel receipts | `vehiclePipe.cpp:2087-2156` `vehWheelSpecReceipt` → `[WheelSpec]` | — | bounded receipt: path/tex/wheel/hasAlpha |
| wheel material path | `src/render/vehicle_specular.cpp` (27,814 B) + the rubber branch `vehiclePipe.cpp:3358-3364` (tire rough/refl/TR/TG, `c22`/`c23` via `pipeUploadPBR`) | — | the shader-side material contract the tuning wheel layer must respect |
| tool | `tools/wheel_extractor.cpp` | — | wheel DFF metadata extractor producing the JSON the loader reads |
| build | hand-maintained `build/skygfx.vcxproj` driven by `tools/fast_build.py` (42,214 B); `premake5.lua` is a corrected **decoy** (`premake5.lua:1-36`) | — | one project, one output `skygfx.asi`; `GAME_DIR = E:\games\gtasa_skygfx_plus`; `build()` hard-codes `BUILD_DIR / 'skygfx.vcxproj'` (`fast_build.py:715-720`); `deploy()` hard-codes `skygfx.asi` (`:787+`) |

---

## 4. Overlap and conflicts

### 4.1 Hook address collisions (the real risk)

| Address | sa_tuning owner | skygfx_plus today | Verdict |
|---|---|---|---|
| `0x7323C0` `RenderWheelAtomicCB` | **D8** `registry.cpp` (D8 row; `HookKind::EntryJump`, P1, signature `56 8B 74 24 08 56 E8 F5`) | `InjectHook(0x7323C0, CVisibilityPlugins__RenderWheelAtomicCB)` at `vehiclePipe.cpp:4841` (unconditional, in `hookVehiclePipe`) | **COLLISION — must be resolved in M2** |
| `0x733240` `RenderVehicleHiDetailCB` | D9 (P2) | not hooked (0 hits in `src/`) | clear |
| `0x7331E0` `RenderVehicleReallyLowDetailCB` | D11 (P1) | not hooked | clear |
| `0x6AA290` `UpdateWheelMatrix` | D14 (P1, `RetPending`, SEH prologue note) | not hooked | clear, but `RetPending` = unverified epilogue before install |
| HK-01 `0x44C800` (data), HK-02 `0x49AD50`/`0x49BF70`, HK-03 `0x6E3290`, HK-04 `0x6DFA20`, HK-05 `0x6D3510`, HK-06 `0x6DF930`, HK-07 `0x6D3300`/`0x6D3638`, HK-08 `0x6E3400`, HK-09 `0x447E40`, HK-10 `0x563220`, HK-11 `0x6D6A40`, HK-12 `0x4C8500`, HK-13 `0x580BD0` | sa_tuning | 0 hits each | clear |
| skygfx's own sites `0x704D1E`, `0x53EBE9`, `0x5D7100`, `0x5D9FE9`, `0x53EABF`, `0x5D5B10`, … | — | `src/core/main.cpp`, `main_hooks.cpp`, `vehiclePipe.cpp` | sa_tuning must not add hooks there (it does not) |

`0x7323C0` is the *only* address both mods touch. Everything else in the two ledgers is disjoint
(grep of all 14 sa_tuning VAs against `skygfx_plus/src`: 0 hits except `0x7323C0` = 1).
Fix options, in preference order:
1. **skygfx exports its wheel callback** and sa_tuning chains: the owner of `0x7323C0` is skygfx
   (it is the renderer), sa_tuning only registers a pre/post callback (`sat_hook_register("wheel.render", cb)`).
2. sa_tuning's ledger learns an "already hooked — chain instead of refuse" path for addresses
   listed in the contract (see §7 `skygfx.acquire_entry`).
3. Disable one: sa_tuning `[Hooks] AllowP2Hooks=0` then gate D8 behind a documented INI key.
   (Bad: D8 is how wheel stage switching gets drawn.)

### 4.2 Non-address overlaps

| Surface | sa_tuning use | skygfx_plus owner | Rule |
|---|---|---|---|
| `renderingWheel` / wheel spec path | setting the flag is what sa_tuning's wheel render would need | skygfx (`vehiclePipe.cpp:230`) | skygfx keeps owning it; expose a setter or let skygfx's own callback compute it from the frame's stage. No second writer. |
| Per-wheel scale `CVehicle::m_fWheelScale` (+0x458) | sa_tuning keeps it in an ASI shadow (`wheel_scale_shadow.h`) and **never** writes the engine field | n/a | keep; skygfx should read the scale via contract, not via shadow table |
| Wheel textures (`wheels.txd`, `wheel_*` names) | carrier stages are new geometry with new materials | skygfx texture/state layer (`g_iblTex` raw `IDirect3DTexture9*`, `pipeUploadPBR` c22/c23, `statecontract`) | new wheel textures must be registered through the skygfx texture service so the modern pipe can bind them (§7) |
| `models\wheels\*` DFF directory | `TUNE.IMG` stages carry wheels now | this repo's `wheels.cpp` reads `models\wheels\wheels_meta.json` | two data models coexist in M2; catalog wins in M3 |
| INI files | `sa_tuning.ini` (+ `sa_tuning_<profile>.ini`) | `skygfx.ini` (+ `skygfxN.ini`) | separate files, separate parsers, no key sharing |

---

## 5. Target directory / module layout

```
skygfx_plus/
  build/
    skygfx.vcxproj                 (unchanged)
    sa_tuning.vcxproj              (new, imported — TargetName sa_tuning, .dll -> sa_tuning.asi)
    sa_tuning.sln                  (optional convenience, not used by fast_build)
  src/
    (skygfx sources unchanged)
    extras/wheels.{h,cpp}          (deprecated in M3, kept until then)
  mods/
    sa_tuning/                     (imported tree, structure preserved as in the source project)
      src/core ... src/engine ... src/wheels ... src/pns ... src/shop ... src/persist ... src/hooks ...
      external/                    (vendored headers — never packaged)
      resources/                   (VersionInfo.rc, VersionInfo.h, resource.h)
      data/tuning.dat
      tools/build.py, doctor.py, package.py, ...
      docs/
  src/interop/                     (NEW shared header, compiled by skygfx only — header-only)
    sat_interop.h                  see §7
  tools/
    fast_build.py                  (extended: --target skygfx|tuning|all)
    wheel_extractor.cpp            (unchanged)
  docs/reports/wheels-extender-merge-plan.md   (this file)
```

Rationale: keep the imported tree's internal paths intact (`#include "../engine/..."` chains in
its own `main.cpp:17-37` resolve relative to `src/`, so the module root must stay flat like A's
`src/`). Renaming `sa_tuning_overhaul` to `mods/sa_tuning` costs nothing at compile time as long
as `vcxproj` `..\` path fix-ups are done (the vcxproj uses `..\src\...` relative to `build/`,
`sa_tuning.vcxproj:77,137-206`).

Alternative rejected: copy sa_tuning's `src/` directly under this repo's `src/` (name collisions on
`src/core/main.cpp`, `src/extras`, `src/rw`). No.

---

## 6. Build integration (independent + together)

### 6.1 Facts on the ground [V]

- This repo: `tools/fast_build.py` → `build/skygfx.vcxproj` → output goes **straight to**
  `E:\games\gtasa_skygfx_plus\skygfx.asi` (post-build copy), plus a backup to `backups/skygfx_<ts>.asi`.
  `premake5.lua` is a decoy and must stay untouched (`premake5.lua:1-36`).
- sa_tuning: `tools/build.py` (A) → `build/sa_tuning.vcxproj` → `build/bin/Release/sa_tuning.dll`
  → copied to `E:\games\gtasa_skygfx_plus\sa_tuning.asi` with `--deploy`; `--fast` uses a source
  fingerprint, `--rebuild`, `--clean`, `--launch`, `--game DIR`.
- The two projects have **independent include sets** (skygfx: `external`, `src`, `E:/SDKs/imgui-master`,
  `E:/SDKs/plugin-sdk-master`, `RWSDK36` env; sa_tuning: `..\src`, `..\external\plugin_sa`,
  `..\external\rw`, `DirectX SDK`). Do not unify them; do not move headers between trees except
  the one new `src/interop/sat_interop.h`.

### 6.2 Concrete changes (for M1/M5 lanes, not this lane)

1. Copy the tree to `mods/sa_tuning/`, move `build/sa_tuning.vcxproj` to `build/sa_tuning.vcxproj`
   with include paths rewritten (`..\mods\sa_tuning\src`, etc.).
2. `tools/fast_build.py`: add `--target {skygfx,sa_tuning,all}` (default stays `skygfx`),
   `--deploy` copies `skygfx.asi` **and** `sa_tuning.asi` + `sa_tuning.ini` + `tuning.dat`
   when `--target all`; each target keeps its own `build()/deploy()` call and its own backup name.
   Shaders are still skygfx-only (`--shaders/--check-shaders` unchanged).
3. `mods/sa_tuning/tools/build.py`: keep as the module-local driver (same interface), or have it
   delegate to `fast_build.py --target sa_tuning`. Either way it must resolve paths from its own
   `tools/` dir (it already does: `PROJECT_DIR = TOOLS_DIR.parent`).
4. `sa_expansion.asi`: same shape — a third project, same `--target expansion` stub until it lands.
5. No shared `.lib`, no shared `.pch`, no shared `main()`. Build order is irrelevant; runtime
   order is the contract (§7.4).

Expected artefacts: `skygfx.asi` (3.07 MB baseline, `mcla-sa-definitive-edition-plan.md` header
statement), `sa_tuning.asi` (size unknown — the CHANGELOG says "the current tree has no built
ASI"), `sa_expansion.asi` (absent).

---

## 7. Interop contract (shared header + host services)

Design: **one versioned, header-only C header** `src/interop/sat_interop.h` owned by skygfx
(the host). Every ASI exports a single discovery entry point:

```c
// in sat_interop.h - POD only, no STL, no C++ types in the ABI
#define SAT_INTEROP_ABI 1

typedef struct SatHost {
    uint32_t abi;                 // SAT_INTEROP_ABI
    uint32_t host_version;        // e.g. skygfx 4.2.0
    // --- shader / texture / material / state services (skygfx-owned) ---
    void* (*acquire_texture)(const char* txd, const char* name, int* outW, int* outH); // s0..s4 slot safe
    void  (*release_texture)(void* handle);
    int   (*register_wheel_texture)(const char* txd, const char* name);   // skygfx shader family for extra wheel tex
    int   (*material_override)(const void* atomic, const void* desc);     // per-atomic material override
    void  (*state_push)(uint32_t profile);                                // statecontract profile
    void  (*state_pop)(void);
    int   (*hook_exchange)(uint32_t va, void* detour, void** original);   // see §4.1 option 2
    // --- wheel queries skygfx needs from the carrier layer (sa_tuning-owned) ---
    // (carried by the module half of the table, see below)
} SatHost;

// each module exports this, returning its own table + a fill function
typedef struct SatModule {
    uint32_t abi;
    const char* name;             // "skygfx" | "sa_tuning" | "sa_expansion"
    uint32_t version;
    int  (*init)(const SatHost* host);
    void (*shutdown)(void);
    void* (*query)(const char* service, void** out); // named services
} SatModule;

#define SAT_EXPORT extern "C" __declspec(dllexport)
```

Named services required on day one (keep the table small):

| Service key | Provider | Consumer | Payload |
|---|---|---|---|
| `wheel.render_entries` | skygfx | sa_tuning | `int (*get_callback)(void**)` — lets sa_tuning chain D8 instead of installing its own `0x7323C0` hook (§4.1 option 1) |
| `wheel.scale` | sa_tuning | skygfx | `float (*per_wheel_scale)(CVehicle*, uint8_t wheelIndex)` — skygfx reads it in the wheel draw, never touches the shadow table |
| `wheel.stage` | sa_tuning | skygfx | `int (*current_stage)(CVehicle*, uint8_t nodeId)` — skygfx can pick `renderingWheel` behaviour per stage |
| `wheel.texture_extra` | skygfx | sa_tuning | register/atlas wheel extra texture names so the modern pipe binds them (the `wheels.txd` path) |
| `tuning.price` | sa_tuning | sa_expansion | `int (*get_price)(int upgradeId)` — so expansion content prices respect the PnS invariant `paint + bribe == RESPRAY_COST` |
| `tuning.upgrade_available` | sa_tuning | sa_expansion | `bool (*is_available)(int modelId, int slot)` — expansion-added upgrades |
| `expansion.vehicle_available` | sa_expansion | sa_tuning | `bool (*is_vehicle_available)(int modelId)` — sa_tuning's `spawn`/`vehicle_demand`/`vehicle_identity` should not hand out expansion-only cars unless unlocked |

Lifecycle rules (teardown / hook order):

1. `DllMain` of each module only records its HMODULE and returns (sa_tuning already does this
   pattern — `src/core/main.cpp:1-7` says hooks belong in `Initialize()`, not `DllMain`).
2. The **first** module to initialise enumerates `GetModuleHandleA("skygfx.asi" | "sa_tuning.asi" | "sa_expansion.asi")`
   and calls the exported `SatModule` entry (`SatModule_Query`). Modules register by name in a
   tiny in-process registry keyed on the module name; whichever initialises last resolves the
   services it needs (both directions are supported by `query`).
3. **Hook ownership order**: skygfx installs its hooks in `hookVehiclePipe` (`vehiclePipe.cpp:4823+`)
   and `main_hooks.cpp`; sa_tuning installs through `HookManager::Commit` (reverse-order undo).
   With `hook_exchange`, sa_tuning never raw-patches an address that skygfx already owns.
4. **Teardown**: `shutdown()` of a module removes only its own hooks and restores only its own
   state. The `hook_exchange` chain entry must unlink itself from the host's chain; no module
   unloads another.
5. Failure mode is always "missing service = that feature off, vanilla path kept" — this mirrors
   sa_tuning's own rule (`carrier.h` WheelCarrierServices: "Every function may be null").
6. `sa_expansion.asi` is the same contract with `name="sa_expansion"`; until it exists the
   registry simply returns null and every feature falls back.

What this buys: **wheel geometry/texture/material/state/override requests** go through the
host (skygfx), not through memory. "Unlocking stuff" = the expansion hooks ask sa_tuning's
`tuning.upgrade_available` / `expansion.vehicle_available`, and racing unlocks are just
`tuning.flag_get/set` rows in `tuning.dat` (schema already has `SATUNING` v1; add a `flags`
array in a new schema version in M3).

---

## 8. Config keys

| File | Key | Default | Meaning |
|---|---|---|---|
| `sa_tuning.ini` `[General]` | `Enabled` | 1 | master switch (hooks stay installed) |
| `sa_tuning.ini` `[Wheels]` (new, M2) | `Enabled=1`, `CarrierMode=mod|stock`, `MaxStage=4`, `DataVersion=...` | — | carrier layer only; mirrors what `WheelCarrierMode` in `carrier.h` already models (`kWheelCarrierMod`, `kWheelCarrierStock`) |
| `sa_tuning.ini` `[Hooks]` | `AllowP2Hooks=0` | 0 | already exists; must stay 0 until D9/D14 are verified |
| `sa_tuning.ini` `[Interop]` (new, M3) | `SkyGfx=1`, `Expansion=1`, `StrictAbi=1` | 1/1/1 | allow the runtime lookup; `StrictAbi=1` refuses a mismatched ABI version |
| `skygfx.ini` `[SkyGfx]` (new, M3) | `wheelInterop=1` | 1 | kill switch for the skygfx side of the contract (no key if the host is not built with the header) |
| `skygfx.ini` `legacyFaithful` | — | 0 | sa_tuning's wheel/tuning features must also be off when legacyFaithful=1 (it is a skygfx gate; the routing is: skygfx's `wheelInterop=0` when legacyFaithful) |

Config ownership is strict: `skygfx.ini` keys are owned by skygfx's INI parser
(`main_config.cpp`), `sa_tuning.ini` by sa_tuning's (`src/core/config.cpp`). Neither writes the
other's file.

---

## 9. Receipts (verifiable log lines)

| Receipt | Source | Proof |
|---|---|---|
| `[hook] HK-xx <name> va=0x… body=0x… kind=…` | sa_tuning `registry.h` `LogHookStatus` | a hook was registered + installed with a signature check |
| `[hook] D8 RenderWheelAtomicCB ... skipped (owned by skygfx)` | new (M2) | the collision was resolved by chaining, not by double-patching |
| `[WheelCarrier] ...` counters (`LogWheelCarrierCounters()`, `carrier.h:532-534`) | sa_tuning | bind/unbind balance, failed binds |
| `[WheelSpec] frame=.. draw=.. path=.. wheel=.. tex='..' WxH d3dFmt=..` | skygfx `vehiclePipe.cpp:2152` | each wheel atomic drawn after the merge still has its texture/format |
| `[Interop] abi=1 skygfx=4.2.0 tuning=0.1.0 expansion=absent` | new (M3) | the contract handshake ran and what was found |
| `[Interop] service wheel.scale refuse (no provider)` | new | fail-closed path |
| `[LoadTime] phase=… ms=…` | skygfx `main.cpp:437-461` | no startup regression from the extra module |
| `sa_tuning_dbg.log` (append-only) | sa_tuning `src/core/main.cpp:56-71` | the module's own log; `skygfx_dbg.log` remains skygfx's |

---

## 10. Hardening / leak pass (checklist for the code lanes)

1. Hook addresses: re-verify each sa_tuning VA against the current `gta_sa.exe` with its own
   `MatchesSignature` (registry rows carry the first 8 bytes + masks; authoritative bytes already
   present in `registry.cpp`). `0x7323C0` handled by §4.1, not by signature.
2. Never write `CVehicle::m_fWheelScale` (+0x458) or `m_anUpgrades[15]` past element 14
   (compile-time `static_assert` in `wheel_scale_shadow.h` already proves the boundary).
3. No allocation / no draw in a render callback (`carrier.h` hard rules 1-6).
4. Fixed-capacity tables: `WheelCarrier` tables, `WheelsExtender`'s `int candidates[512]` array
   in the old line is gone — verify the new catalog path has the same bound (`Wheels_SelectForVehicle`
   in the old file writes up to `g_wheelCount` entries into a 512 stack array; carrier code does not).
5. String safety: `snprintf` everywhere, bounded `strncpy` + explicit NUL. Old line's
   `snprintf(search, MAX_PATH, "%s*.dff", wheelsDir)` is fine; the `MAX_PATH - strlen(path) - 1`
   pattern is already NUL-terminated.
6. Texture lifetimes: skygfx owns the D3D9 textures; `release_texture` must be paired; the
   `g_iblTex` raw pointer is skygfx's (`interop-contracts.md` §0).
7. State restore: skygfx's `statecontract` owns L1/L2/L3; any sa_tuning draw must go through the
   `state_push`/`state_pop` profile, never raw `SetRenderState`.
8. Memory leak: `mods/sa_tuning/external/*` is headers-only; `data/tuning.dat` 3.36 MB is read
   once; keep sa_tuning's own SEH-wrapped detach and undo log (`HookManager::RestoreAll`).
9. Portability of the tree: do not copy the root junk (`wheel_scale_shadow.obj`, `upgrade_remove.obj`,
   `vehicle_identity.cod`, `vc140.pdb`, `nul`, `hello.obj`, `checksum.obj`, `build_run.log`).
10. Deploy hygiene: `fast_build.py --target all` must never replace the backups of the other ASI.

---

## 11. Phased lanes

| Phase | Scope | Exit gate |
|---|---|---|
| **M0 survey** | this document | this file committed; canonical picked; collision list (§4.1) accepted |
| **M1 module import** | copy A to `mods/sa_tuning`, rewrite `sa_tuning.vcxproj` include paths, add the third row to `fast_build.py` (`--target`), rename build output, exclude the root junk | `python tools/fast_build.py --target skygfx` and `--target sa_tuning` both build; `sa_tuning.asi` deploys next to `skygfx.asi`; no behaviour change |
| **M2 hooks / gating** | resolve `0x7323C0` (§4.1 option 1 or 2); verify D9/D11/D14 signatures; `[Wheels]` INI section; `[Hooks] AllowP2Hooks` unchanged; `legacyFaithful` propagation (`wheelInterop` off) | game starts, wheel hook count 1, `[hook] D8 ... skipped (owned by skygfx)` in log; wheels draw normally |
| **M3 skygfx interop** | `src/interop/sat_interop.h`; `skygfx.acquire`/`interop` exports; wheel scale/stage/texture services; retire `src/extras/wheels.cpp` metadata path when the catalog takes over; `sa_expansion.asi` contract stub | `[Interop] abi=1 ...` receipt; `[WheelSpec]` still emitted for every wheel draw; `wheelInterop=0` restores pre-merge rendering |
| **M4 tests** | wheel carrier self-test, `pns_tests`/`economy_tests` run in CI; matrix rows for `0x7323C0` ownership, wheel draw count, save round-trip; add `tests/matrix/matrix.csv` per `Q-06-test-harness.md` | GREEN rows with artifacts in `docs/reports/` |
| **M5 release** | packaging (`tools/package.py`), installer, `sa_tuning.ini` + `tuning.dat` shipping, CHANGELOG, `SKYGFX_CAPABILITIES.md` reconciliation, final hardening pass (§10) | reproducible zip, deploy verified in `E:\games\gtasa_skygfx_plus`, both ASIs loadable in either order |

Dependency: M2 depends on M1; M3 depends on M2 (needs the chain); M4 tests M2/M3; M5 last.
`sa_expansion.asi` joins in M3 as a contract peer only — its own code is out of scope here.

---

## 12. Risks / open questions

1. **`sa_expansion.asi` is not in this repo or in A** — searched `C:/Dev` and `E:/dev(dave)` for
   `*expansion*` (0 hits), `grep -rn sa_expansion` in this tree (0 hits). Need its path/name from
   the orchestrator before M3. [OPEN]
2. **`0x7323C0` ownership** — must be a single decision (skygfx owner vs chaining); see §4.1.
   [OPEN, blocking M2]
3. **`RetPending` on D14 `0x6AA290`** (registry row: `HookFlags::RetPending`): the epilogue is
   unverified; do not install until confirmed. [OPEN]
4. **sa_tuning has no built ASI** (CHANGELOG §0.1.0 "the current tree has no built ASI"; `TUNE.IMG`
   absent) — M1's build gate will be the first time the tree is compiled from this repo. Expect
   include-path drift (the vcxproj references `..\external\plugin_sa\...` and `DirectX SDK`). [INF]
5. **`data/tuning.dat` 3.36 MB** format `SATUNING` v1, `"model archive MODELS/TUNE.IMG"` is
   per `plugin-layout.md` (one IMG, slot 2 expected). `ms_files` has only 8 slots, 6 used on the
   reference install (same doc §1); adding TUNE.IMG is planned but not yet on disk. [OPEN]
6. **Hook overlap in the opposite direction** — skygfx does not coordinate through `HookManager`;
   the `SKYGFX_CAPABILITIES.md` table (§4) is the list sa_tuning must stay off. Verified disjoint
   today (grep in §4.1), but a re-check must be part of M2 and any new skygfx hook. [OPEN]
7. **Duplicate wheel concepts**: `src/extras/wheels.cpp` (metadata) vs `carrier.*` (runtime).
   Decide retirement in M3; until then the JSON `models/wheels` directory is still read at
   `vehicle_env.cpp:283`. [OPEN]
8. License boundary: sa_tuning is the user's own code; `external/` is vendored and never packaged
   (`external/README.md`); LARecomp (GPL) is NOT in this merge; if `sa_expansion` pulls LARecomp
   rules, the answer stays "re-authored rules, no code copied" (same as `mcla-sa-definitive-edition-plan.md` §7).

---

## 13. Evidence index (files read this lane)

- `E:\dev(dave)\projects\sa_tuning_overhaul\CHANGELOG.md`, `SKYGFX_CAPABILITIES.md` (full),
  `docs/decisions/plugin-layout.md`, `external/README.md`, `sa_tuning.ini`, `src/core/main.cpp`,
  `src/wheels/carrier.h`, `src/engine/wheel_scale_shadow.h`, `src/engine/wheel_render.h` (partial),
  `src/hooks/registry.h`, `src/hooks/registry.cpp` (rows D8/D9/D11/D14 + HK-01..HK-13),
  `build/sa_tuning.vcxproj`, `tools/build.py`, `tools/package.py`, `docs/impl/Q-06-test-harness.md`
- `E:\dev(dave)\projects\gta_bridge_launcher\wheels_extender_asi\{INTEGRATION_PLAN.md, premake5.lua, build_asi.bat, src\*}`
- `E:\dev(dave)\skygfx_plus_expIV\archive\wheels_extender\*`, `E:\dev(dave)\broken_build\src\wheels_extender.cpp`
- `E:\dev(dave)\releases\Wheels_extender\{premake5.lua, build.py, build.bat, src\Wheels_extender.cpp}`
- `C:\Dev\shaisse_hub\skygfx_plus\src\render\vehiclePipe.cpp` (`:230, :2087-2156, :3358-3364, :4199-4204, :4796-4841`),
  `src\render\vehicle_env.cpp:283-284`, `src\extras\vehicles.cpp:403-406`, `src\extras\veh_shaders.cpp:679`,
  `src\extras\wheels.h/.cpp`, `tools\fast_build.py`, `premake5.lua` (decoy),
  `docs\reports\interop-contracts.md` (head), `docs\plans\mcla-sa-definitive-edition-plan.md` (head)

Fix type: docs | Duration: 2026-12-25T20:08Z–2026-12-25T20:15Z | Files: docs/reports/wheels-extender-merge-plan.md
