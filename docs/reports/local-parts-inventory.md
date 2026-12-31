# Local parts inventory — MCLA-SA Definitive Edition reuse map

Status: docs-only inventory (read-only scan; single new file written). No source, INI, build, resource or asset edits; no builds run.
Snapshot: 2026-12-25 20:35 UTC; refreshed 20:45 UTC (added §2.7 lane map, §3b hooks/schemas/ABIs, hardening pass note, R14 header state). Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`).
Purpose: for the *Definitive San Andreas Edition* outline (`docs/plans/mcla-sa-definitive-edition-plan.md`, `docs/plans/sa-expansion-asi-plan.md`, `docs/plans/next-lanes.md`), record **what already exists on the drive**, where, in what state, and what it takes to use it instead of rebuilding.

Evidence labels: **[V]** verified this lane (path/size/line read); **[D]** cited plan/report; **[INF]** judgment; **[OPEN]** unverified/pending.

Layer legend for "use":
- **reuse** — take as-is / drop into a target (path or binary).
- **port** — exists but needs adaptation/merge/verification before it is usable.
- **reference** — read-only knowledge (RAGE, other engines, do not copy).

---

## 1. Inventory tables

### 1.1 `sa_expansion.asi` host — host itself is absent; inputs exist

| part | path | what it does | proven | use | licence |
|---|---|---|---|---|---|
| `sa_expansion` tree | *(no `sa_expansion/` or `shared/` directory exists in the repo)* | host ASI per plan §2 | **[V]** absent | port (new code) | own work |
| Host design | `docs/plans/sa-expansion-asi-plan.md` (1..~290 lines) | C ABI `SaxHostApi`, capability bits, repo layout, build `--target`, X0–X8 lanes | **[V]** doc | reuse (spec) | own work |
| Race/world modules already landed | `src/race/*` (24 `.cpp/.h` pairs), `src/world/world_assets.*`, `world_zones.*` | R01–R13, R17, R18, R20, R28, W01–W10 code | **[V]** source | reuse (move at X5) | own work |
| Hook-layer precedent | `docs/plans/game-mode-dll-architecture.md` | C ABI + DLL-boundary doctrine invoked by expansion plan §4 | **[V]** doc | reuse | own work |

### 1.2 Tuning / wheels / engine amendments — canonical source **`sa_tuning_overhaul`**

| part | path | what it does | proven | use | licence |
|---|---|---|---|---|---|
| Whole module (ASI `sa_tuning.asi`) | `E:\dev(dave)\projects\sa_tuning_overhaul` (1.6M `data/`, 944K `src/`, 2.0M `docs/`, 4.7M `external/`, 11M `build/`, ~125 src files) | MCLA/DE community tuning port: wheels carrier + tuning/shop/garage/PnS + handling/upgrade/alpha/damage engine amendments + persistence | **[V]** source+build logs; **[D]** `docs/reports/wheels-extender-merge-plan.md` §1.1 | reuse at X4 (vendor under `sa_expansion/vendor/sa_tuning/`) | no LICENSE in tree; operator's own (`sa-expansion` plan §6 → X3 licence line `[OPEN]`) |
| Wheel carrier | `src/wheels/carrier.cpp` 66,792 B, `carrier.h` 21,489 B; hard rules at `carrier.h:1-24` | three-layer MODEL/CATALOG/INSTANCE wheel architecture, one carrier RpAtomic per wheel dummy, never mutate in render callback | **[V]** source | reuse | own + vendor notes in `external/README.md` (RW 3.7 headers, plugin-sdk zlib, injector zlib, linb INI zlib, nlohmann MIT) |
| Hook registry HK-01..13 | `src/hooks/registry.cpp:104-238` (addresses `0x44C800, 0x49AD50, 0x49BF70, 0x6E3290, 0x6DFA20, 0x6D3510, 0x6DF930, 0x6D3300, 0x6E3400, 0x447E40, 0x563220, 0x6D6A40, 0x4C8500, 0x580BD0`) | every tuning/garage/shop hook with address ledger | **[V]** | reuse | own |
| Hook manager | `src/core/hookmgr.{h,cpp}` (`hookmgr.h:111-197`: `kMaxHooks=128`, P0–P3, undo log) | priority, double-hook guard, undo | **[V]** | reuse | own |
| Engine amendments | `src/engine/{upgrade_slots,wheel_scale_shadow,vehicle_detail,wheel_render,upgrade_bounds,material_restore,handling_instance,alpha_guard,damage_slots}.{cpp,h}` | lane-D amendments | **[V]** | reuse | own |
| Persistence TLV | `src/persist/tlv.{cpp,h}` (`tlv.h:1-16` — wire magic `TUN1`, marker `A5 5A C3 3C` in GARAGES `_pad1`, v1 frozen, v2 migration) | versioned save extension codec | **[V]** | reuse | own |
| Shop / PnS / pop | `src/shop/page_tree.*`, `src/pns/walkin.*`, `src/pop/*` | shop pages, PnS walk-in, vehicle population | **[V]** source presence | reuse (open items tracked in `CHANGELOG.md`) | own |
| Data | `data/tuning.dat` (JSON `SATUNING` v1), `data/tuning/{colours,kits,handling,liveries,prices,slots,wheels}.json`, `data/era/era-overrides.csv`, `sa_tuning.ini` | tuning/wheel/kit/price tables + INI | **[V]** | reuse | split: authored vs derived (see `PROVENANCE.md` needed) |
| Tools | `tools/{build,doctor,package,validate_tuning,assemble_tuning,era_audit,inspect_pe}.py` | build/validate/assemble TUNE data | **[V]** | reuse (`assemble_tuning.py`/`validate_tuning.py` stay user-run) | own |
| Capability brief (to skygfx) | `E:\dev(dave)\projects\sa_tuning_overhaul\SKYGFX_CAPABILITIES.md` (20,067 B) | interop note written 2026-12-23 | **[V]** | reuse (read first) | own |
| Docs plan/impl | `docs/plan/01-wheel-lod-staging.md`, `02-wheel-architecture.md`, `03-wheel-tire-data.md`, `EXECUTION-ORDER-120.md`, `lane-E-wheels.md` (43,959 B), `lane-K-wheels-deep.md` (46,398 B); 46 `docs/impl/*.md` incl. `V-06-wheel-lod-conversion.md`, `V-06b`, `V-07`, `V-07b-wheels-schema.md`, `D-02-wheel-scale-shadow.md` | design + acceptance matrix | **[V]** | reuse | own |
| Wheel LOD docs (older line) | `E:\dev(dave)\skygfx_plus_expIV\docs\wheel_lod_system.md` (status: **Planned / Not Yet Implemented**), `wheel_naming_convention.md`, `wheel_texture_atlas.md` | LOD0/1/2 distance plan, naming convention (planned) | **[V]** | reference | own |
| Wheels extender (superseded) | `E:\dev(dave)\projects\gta_bridge_launcher\wheels_extender_asi\src\{dllmain,wheels_extender}.cpp` (350 lines) + `bin\wheels_extender.asi` 155,648 B; `INTEGRATION_PLAN.md` 13,953 B | standalone ASI; hooks disabled by design (mid-frame `RpAtomicSetGeometry` crash) | **[D]** `wheels-extender-merge-plan.md` §1.2 | reference (superseded) | own |
| Wheels extender (archived, older) | `E:\dev(dave)\skygfx_plus_expIV\archive\wheels_extender\wheels_extender.cpp` 12,165 B (`WheelsExtender_Install()` empty) | same line | **[D]** same §1.3 | obsolete | own |
| Current skygfx wheels | `src/extras/wheels.cpp/.h` (96-line metadata loader) | filename → `WheelClass` heuristic | **[D]** same §4 | existing (unchanged) | own |

### 1.3 Race/world subsystems in the live tree

| part | path | what it does | proven | use | licence |
|---|---|---|---|---|---|
| Race core | `src/race/race_{data,state,core,checkpoints,markers,route,hud,modes,opponents,ai,gate,progress,hooks}.cpp/.h` + `race_internal.h` | R01–R13, R17, R18 (entries), R20-gate, R28 data | **[V]** files on disk | reuse (R14–R16/R19/R21–R22 remain open) | own |
| Race AI (R13) | `src/race/race_ai.cpp` 21,507 B, `race_ai.h` 5,308 B | 64-control-point spline, per-agent curvature/braking speed profile, bounded, no engine writes | **[V]** source + `race-R13-ai.md` (built to 3,207,168 B ASI) | reuse — **R14/R15 consume this** | own |
| Race data packs | `race_packs/base/races/*.race` (27), `routes/*.route` (27), `classes.ini`, `series.ini`, `README.md` | authored SA-coordinate events/routes (R28) | **[V]** count | reuse | own |
| World modules | `src/world/world_assets.cpp` 46,594 B, `world_zones.cpp` 38,932 B (+ `.h`) | asset manifest + zone/anchor store (W07–W10) | **[V]** | reuse | own |
| Asset packs | `asset_packs/base/{pack.ini,raceprops/,world/*}` + `asset_packs/beta/{pack.ini,provenance.md,v1-candidates.md}` | M0–M2 data, W07 authored extensions, beta research | **[V]** | reuse | own |
| Lister / texture tool / race import | `tools/asset/list_xarchive.py` 41,595 B; `tools/asset/convert_texture.py` 43,670 B; `tools/race/import_xarchive.py` 66,294 B; `tools/asset/beta_provenance.md` 9,210 B | RPF3/XISO probe, DDS/W13TDL container, MCLA tune/localisation/scaffold import | **[V]** + `world-W08-archive-lister.md`, `world-W13-texture-tool.md`, `race-R26-import-tool.md` | reuse | own, clean-room |
| World/race reports | `docs/reports/race-R01..R28`, `world-W01..W13` (26 files), `expanded-map-markers-missions-plan.md`, `mcla-iso-compat.md` | lane evidence | **[V]** | reference | own |

### 1.4 External research trees / drives

| part | path | what it does | proven | use | licence |
|---|---|---|---|---|---|
| MCLA ISO | `K:\C22167221459861C74BD18B65940C9DB.iso` — 6,570,151,936 B, mtime 2026-12-25 19:41Z | Xbox 360 XISO (magic at `0x10000`), full size now, not locked | **[V]** probe + `mcla-iso-compat.md` §1 | port (needs XISO/ISO-fs parser) | user's own disc image; never commit bytes |
| `rusty-mcla` | `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\rusty-mcla\mcla-rs\crates\` | `formats/src/{iso,rpf3,rsc,xex,avm1,strtbl,hash,crypto,dds}.rs` + `rage/`; `savedecode/src/{career,container,convert,options,stfs,...}`; `game/src/` (career.rs, checkpoints.rs, citymap.rs, ai.rs, carparts_ref…); `tools/{mc4save,career_reference}` | **[V]** listing; **[D]** `rusty-mcla-scaffold-analysis.md` | reference only (GPL) | **GPL-3.0** (`LICENSE` 35,823 B) — pattern-only, never copy |
| MCLA recomp | `https://github.com/mzzvxm/LARecomp` (reported) | MCLA rules dictionary | **[D]** `larecomp-scaffold-analysis.md` | reference | GPL-3.0 + additional terms (no copy) |
| Burnout 3 converters | `E:\dev(dave)\projects\takedown_decomp\tools\` | `bo3_to_dff.py`, `bo3_to_txds.py`, `bo3_to_col.py`, `bo3_to_ideipl.py`, `bo3_to_max.py`, `bo3_to_ase.py`, `bo3_model_extract.py`, `bo3_txd_extract.py`, `bo3_shared_tex.py`, `bo3_mat_probe*.py`, `cleo_assemble.py`, `gen_burnout_cleo.py`, `max_writer.py`, `max_ole.py` | **[V]** 25 files; docs `BURNOUT3_FORMATS.md`, `CLEO_DEPLOYMENT_RULE.md` | reference for mesh→DFF/TXD/COL pipeline (different engine fork; proven usable on SA) | own tooling (derived from reverse engineering public format facts) |
| Burnout outputs | `out\race_manifest\` (40 chunk dirs), `modloader_out\Burnout_GlobalLeague\cleo_src\BurnoutLeague.raw.txt` | race manifests by track; SB4 CLEO race league generator | **[V]** | reference (precedent for marker+race data from a manifest) | own |
| NFS ProStreet RE | `E:\dev(dave)\projects\pro_street_fixed` (39,777 function docs, `re/prostreet_src` 1,384 code files, `re/ps_x360` 155 MiB, `re/engine` 1.32 GiB, packages 345 MiB) | PS3/PC NFS ProStreet reverse engineering corpus | **[V]** `docs/CORPUS_INVENTORY.md` | reference only — second oracle for race/AI behaviour ideas | other title's code — never copy |
| Silesia O3DE world | `E:\dev(dave)\projects\racing_silesia_ting` (7.4 GB, `o3de/`, `gaea/`, `tools/` 40+ scripts, `data/`) | terrain/world-building pipeline (2356 cells, 97,062 houses), O3DE | **[V]** `ISSUES_REPORT.md` | reference for large world buildup (not MCLA format) | own |
| CryEngine O3DE layer | `E:\dev(dave)\projects\cryengine_compatibility_layer_for_o3de` | O3DE gem: read/write/bake CE1–CE5 (format bridge) | **[V]** `AGENTS.md` | reference (format-bridge pattern) | own |
| BP recomp | `E:\dev(dave)\projects\burnout_PR_recomp` (4 KB + two dirs) | BP decomp workflow scratch | **[V]** | low value | — |
| GTA V RAGE source | `C:\Users\aaaaaaaaa\Downloads\P1\gta5\src\dev_ng` (game/, rage/, objects/, extra/, tools/) | RAGE reference | **[V]** | reference only, **never copy** | Rockstar proprietary |
| SkyGFX docs vault | `E:\dev(dave)\SKYGFXPLUS_DOCS\` | `Wheels.md` (19,600 B), `SkyGFX-Plus/Weather Timecycle.md`, `GTA San Andreas Data Files.md` (53,011 B), `GTA Unified Engine/Multi-IMG Streaming Architecture.md`, `SCM Scripting Overview.md`, `Hook Architecture.md` | **[V]** | reference | own |
| Game install (live) | `E:\games\gtasa_skygfx_plus` (`models/` 893 MB / 41 entries, `data/`, 24 INIs, `skygfx.asi` 3,193,344 B @19:17Z per next-lanes state) | deployed game dir | **[V]** | reuse (deploy target) | game |
| Game install (copy) | `L:\games\gtasa_skygfx+` (`modloader.asi`, `CLEO.asi`, `VSAConfig.ini`, `data/handling.cfg`, `models/`) | second install with modloader | **[V]** | reference | game |
| Tools | `K:\tools\{gtexture\G-Texture.exe, sannybuilder\sanny.exe, sparkiv\SparkIV.exe}` | TXD/IMG/FXT editors + SCM script compiler | **[V]** | reuse as user-run tools (never redistribute) | third-party |
| Map scratch | `K:\mc_pipeline` (`remake_status.json`, `port_status.json`, `heightmap_out`, `layer_rebuild_out`) | CryEngine/Miscreated map remodeling pipeline (timecyc XML → TimeOfDay, vegetation 1.18M) — **not MCLA** | **[V]** | low (time-of-day XML precedent only) | own |
| Landmass / art | `K:\mod_Data_temp` (Full_landmass FBX/C4D/MAX), `K:\art` (photos, `map_temapltes.psd`, `nfs_sp/`) | art references, 3D landmasses | **[V]** | unrelated to MCLA DE; optional map art input | own |

---

## 2. Coverage map against the outline / plan

Source of truth: `docs/plans/mcla-sa-definitive-edition-plan.md` §5–§10 and `docs/plans/sa-expansion-asi-plan.md` §0–§17. Status column: **have (in-tree)** = implemented and build-verified; **have (other drive)** = exists but not merged; **absent** = no code/data on drive.

### 2.1 Host and world/markers/missions

| outline unit | state | evidence | source on drive |
|---|---|---|---|
| `sa_expansion.asi` host (`shared/expansion_api.h`, link, broker, config, idledger) | **absent** | **[V]** no `sa_expansion/` or `shared/` dir | design only: `sa-expansion-asi-plan.md` §2–§4 |
| Race/world modules to move into host (X5) | **have (in-tree)** | **[V]** `src/race/*`, `src/world/*` | move per plan §2 |
| Expanded map / zone store / anchors (W07–W10) | **have (in-tree, inert)** | **[V]** `world_zones.cpp` 38,932 B, `route_anchors.ini`; `expanded-map-markers-missions-plan.md` §1 | reuse |
| Markers/missions link (W07 anchors → race entries, reach test) | **absent (design landed)** | **[D]** `expanded-map-markers-missions-plan.md` §1 "what is missing" | new `race_anchors.*` (design exists) |
| Side-story entry wiring R21 | **absent** | **[V]** no `race_anchors`; `race_gate.cpp` exists but wiring not present | new |
| Same-world "all games next to each other" (M4) | **absent (report only)** | **[V]** `docs/plans/community-scaffold-2026-12-25.md`, `docs/reports/dx9-connector-scaffold.md` | report-only |

### 2.2 Wheels / tuning merge (the most complete "have")

| outline unit | state | evidence (exact) | integration action |
|---|---|---|---|
| Carrier architecture | **have (other drive)** | `sa_tuning_overhaul/src/wheels/carrier.cpp` 66,792 B, `carrier.h:1-24` | vendor at X4, retire standalone `sa_tuning.asi` |
| `tuning.dat` + fragment JSONs | **have (other drive)** | `data/tuning.dat`, `data/tuning/{slots,wheels,kits,prices,handling,liveries,colours}.json`; `tools/assemble_tuning.py` | ship as user data; model-ID ledger band |
| HK-01..13 (shop/garage hooks) | **have (other drive)** | `src/hooks/registry.cpp:104-238` (14 VAs) | broker claims; must not collide with skygfx: `SKYGFX_CAPABILITIES.md:155-181` |
| Engine amendments | **have (other drive)** | `src/engine/{upgrade_slots,upgrade_bounds,wheel_scale_shadow,wheel_render,vehicle_detail,material_restore,handling_instance,alpha_guard,damage_slots}.*` | vendor at X4 |
| Persistence TLV | **have (other drive)** | `src/persist/tlv.h:1-16` (`TUN1`, marker `A5 5A C3 3C`) | vendor; A1–A17 open items tracked (`CHANGELOG.md:59-102`) |
| `TUNE.IMG` | **absent** | **[V]** no `TUNE.IMG` in `E:\games\gtasa_skygfx_plus\models`; **[D]** `CHANGELOG.md` 0.1.0: "TUNE.IMG is absent"; plan `02-wheel-architecture.md:29` (`CStreaming::InitImageList` 0x4083C0) | new data + ID band (plan §7.3) |
| Wheel LOD docs | **have (other drive, doc-only)** | `docs/plan/01-wheel-lod-staging.md`, `V-06-wheel-lod-conversion.md`, `V-06b-wheel-stage-plans.md`, `V-07b-wheels-schema.md`; older `skygfx_plus_expIV/docs/wheel_lod_system.md` (Planned) | reuse docs; `WheelLodRecord` not yet in source (grep 0) |
| D8 collision `0x7323C0` (RenderWheelAtomicCB) | **OPEN blocker** | **[D]** `wheels-extender-merge-plan.md` §0/§4.1 (tuning D8 vs `src/render/vehiclePipe.cpp:4841`) | single-owner arbitration at X4/X7 |
| `sa_expansion` data pack (`Data.ImgPath`) | **have (other drive)** | `sa_tuning_overhaul/sa_tuning.ini:28` | reuse |

### 2.3 Racing subsystem — remaining lanes

| lane | state | evidence |
|---|---|---|
| R13 AI | **have (in-tree)** | `src/race/race_ai.{cpp,h}`; `race-R13-ai.md` (built green) |
| R14 rubberband | **partial (header landed 20:43Z)** | **[V]** `src/race/race_rubberband.h` 4,190 B (`RACE_RB_API_VERSION 1`, 11 profiles, scale 0.85..1.25, static POD state, skip/fault/change receipt rings); **no** `race_rubberband.cpp`, no `docs/reports/race-R14-*` |
| R15 ranking/results | **absent** | **[V]** no report/file; `race_core.cpp` 3,999 B only |
| R16 wave check | **absent** | no report |
| R18 series logic | **have (in-tree)** | `race_packs/base/series.ini`, `race-R18-series-entries.md`; **but** no `race_series.cpp` (absent) |
| R19 rewards | **absent** | no `race_rewards.*`; no report |
| R20 LS unlock gate | **have (in-tree)** | `src/race/race_gate.cpp` 8,502 B; `race-R20-gate.md`; gate header notes `CStats::RegisterMissionPassed` 0x558EA0 unverified, fail-closed |
| R21 story wiring | **absent** | no report |
| R22 wave check | **absent** | no report |
| R26 import tool | **have (in-tree)** | `tools/race/import_xarchive.py` 66,294 B; `race-R26-import-tool.md` |
| R27 remap tool | **absent** | **[V]** no `tools/race/remap_routes.py`, no `remap_table.ini` |
| R28 route packs | **have (in-tree)** | 27 `.race` + 27 `.route` files |
| W13 tools | **partial (texture only)** | `tools/asset/convert_texture.py` 43,670 B, `world-W13-texture-tool.md`, `world-W13-asset-legal.md`; **no** `convert_mesh.py` / `ipl_ide_gen.py` (by design per W13) |

### 2.4 MCLA asset extraction (ISO/RPF3, rusty-mcla formats)

| item | state | evidence |
|---|---|---|
| ISO present | **have (drive)** | `K:\C22167221459861C74BD18B65940C9DB.iso`, 6,570,151,936 B, probe readable (`mcla-iso-compat.md` §1) |
| XISO/ISO-filesystem parser | **absent** | **[V]** `list_xarchive.py --probe` returns `xiso` only; `[iso_unsupported]` exit 3 (`mcla-iso-compat.md` §1.1) |
| RPF3 TOC / LZX / AES | **have (in-tree tool; UNVERIFIED against real archive)** | `tools/asset/list_xarchive.py`, `tools/race/import_xarchive.py`; plan §7.2; rusty-mcla `formats/src/rpf3.rs` (reference only) |
| RSC5 / drawables / `.xtd/.xtl` / `.xct/.xcs` | **reference only** | `rusty-mcla/.../formats/src/{rsc.rs, rage/}`; `larecomp-scaffold-analysis.md` §8 |
| Texture dictionary → DDS | **partial** (own `W13TDL01` container only) | `convert_texture.py` (no RAGE .xtd/.xtl) |
| Mesh → RW DFF | **absent** | no `convert_mesh.py`; Burnout `bo3_to_dff.py` is a different Criterion-RW fork reference only |
| MCLA map districts | **absent (high risk)** | `mcla-sa-definitive-edition-plan.md` §7.3/§7.5 M3–M4 report-only |

### 2.5 UI / look / timecyc / water references

| item | state | evidence |
|---|---|---|
| V-wave menu (remaster look) | **have (in-tree, static)** | `next-lanes.md:3-10` (V1–V12), `native-menu-v12-closeout.md` |
| Race HUD/UI polish W12 | **have (doc)** | `docs/reports/world-W12-ui-polish.md` |
| Timecyc/weather reference | **have (doc)** | `SKYGFXPLUS_DOCS/SkyGFX-Plus/Weather Timecycle.md`, `GTA San Andreas Data Files.md` (53,011 B); `docs/plans/water-refs.md` |
| Water references | **have (doc + shader)** | `docs/plans/water-refs.md`; `docs/plans/remaster-movement-mantra.md`; in-tree water/PostFX modules (R01–R20 scorecard) |
| Scorecard | **have (doc)** | `docs/reports/rockstar-parity-gap-scorecard.md:104-120` (cross-title matrix) |

### 2.6 Docs / parallels

| item | state | evidence |
|---|---|---|
| P1 RAGE system references | **have (read-only)** | `dev_ng/game`, `dev_ng/rage`, `dev_ng/objects`; no-copy rule |
| DX9 connector | **have (doc)** | `docs/reports/dx9-connector-scaffold.md`; `docs/plans/dx9-sm30-limits.md` |
| Community scaffold | **have (doc)** | `docs/plans/community-scaffold-2026-12-25.md` |
| Parallel world-build reference | **have (other drive)** | `racing_silesia_ting` (O3DE), `cryengine_compatibility_layer_for_o3de` |

### 2.7 Consolidated lane map (existing part → remaining lane)

Re-read 2026-12-25 20:43Z (`git log -3`: `24d911a`; deployed `skygfx.asi` 3,207,168 B @20:19Z).

| lane | existing part on drive | source path | state |
|---|---|---|---|
| R14 rubberband | `race_rubberband.h` only (no `.cpp`) | `src/race/race_rubberband.h:1-30` | header landed 20:43Z; impl open |
| R15 ranking/results | `race_ai.cpp` (21,507 B), `race_state.*`, `race_progress.*` | `src/race/` | base exists, R15 absent |
| R16 wave check | R11 wave-check report as template | `docs/reports/race-R11-wave-check.md` | absent |
| R17 progress | `race_progress.{cpp,h}` | `src/race/` | have (in-tree) |
| R18 series | `series.ini`, `race-R18-series-entries.md`; no `race_series.cpp` | `race_packs/base/series.ini` | entries only |
| R19 rewards | none; SA cash/garage hook unverified | plan §5.6 | absent |
| R20 gate | `race_gate.{cpp,h}` 8,502 B (`0x558EA0` unverified, fail-closed) | `src/race/race_gate.cpp` | have |
| R21 story wiring | `world_zones.h:153,157`, `route_anchors.ini:74+` | `src/world/`, `asset_packs/base/world/` | store have, wiring absent |
| R22 wave check | — | — | absent |
| R23/R24 menu section | `menu-R23-race-world-section.md`; V-wave closeout | `docs/reports/menu-R23-race-world-section.md`, `native-menu-v12-closeout.md` | section spec have, wiring open |
| R25 count audit | V-wave counts in `next-lanes.md:3-10`; 374/333 target in plan §10 | plan | doc audit open |
| R26 import tool | `import_xarchive.py` 66,294 B, `cmd_scaffold` | `tools/race/import_xarchive.py:1227` | have |
| R27 remap tool | none | — | absent |
| R28 route packs | 27 `.race` + 27 `.route` | `race_packs/base/{races,routes}/` | have |
| R29 soak | R16/R29 checklist in plan §10 | — | absent |
| R30 closeout | `MASTER-TODO.md:355-367` fold-in pattern | `docs/` | absent |
| W12 UI polish | `world-W12-ui-polish.md` | `docs/reports/` | have (doc) |
| W13 tools | `convert_texture.py` 43,670 B; `world-W13-asset-legal.md`; no `convert_mesh.py`/`ipl_ide_gen.py` | `tools/asset/` | partial |
| W14 horizon | `dx9-connector-scaffold.md`, `community-scaffold-2026-12-25.md` | `docs/reports/`, `docs/plans/` | report-only inputs |
| MD mode-DLL | `game-mode-dll-architecture.md` (`SGMD` ABI header, `modes\` dir, capability mask, host bus) | `docs/plans/game-mode-dll-architecture.md:1-40` | doc-only, no `modes/` dir |
| sa_expansion host | plan only (`shared/expansion_api.h`, link/broker/config/idledger) | `sa-expansion-asi-plan.md` §2–§4 | absent |
| wheels merge | `sa_tuning_overhaul` carrier/hooks/engine/persist; `0x7323C0` D8 blocker | `sa_tuning_overhaul/src/**`, `wheels-extender-merge-plan.md` §4.1 | have (other drive) |
| tools | `sa_tuning_overhaul/tools/*` (7), `tools/asset/*`, `tools/race/*`, `K:\tools\{G-Texture,sanny,SparkIV}` | `tools/` | have |

---

## 3. Top 15 "gap = already solved on drive by X"

1. **Wheels carrier architecture** — solved: `E:\dev(dave)\projects\sa_tuning_overhaul\src\wheels\carrier.h:1-24` (three-layer MODEL/CATALOG/INSTANCE; "never mutate in render callback", built to fix the `RpAtomicSetGeometry` crash class). Action this week: X4 vendor copy + `HookManager` reuse; arbitration for `0x7323C0` per `wheels-extender-merge-plan.md` §4.1.
2. **HK-01..13 hook ledger** — solved: `sa_tuning_overhaul\src\hooks\registry.cpp:104-238` (14 distinct VAs, none colliding with skygfx per `SKYGFX_CAPABILITIES.md:155-181`). Action: feed the broker claim table (X4) instead of re-deriving addresses.
3. **Persistence TLV (GARAGES extension)** — solved: `sa_tuning_overhaul\src\persist\tlv.h:1-16` (`TUN1`, marker `A5 5A C3 3C`, v1 frozen). Action: keep, route `race/progress.dat` to the same codec family (plan §6).
4. **Engine amendments (upgrade bounds, material restore, alpha guard, damage slots, handling instance)** — solved: `sa_tuning_overhaul\src\engine\*.{cpp,h}` (9 modules). Action: X4 vendor; these are the "amend what SA already has" part of addendum 2.
5. **Tuning data pipeline** — solved: `sa_tuning_overhaul\data\tuning.dat` + `data\tuning\{slots,wheels,kits,prices,handling,liveries,colours}.json` + `tools\assemble_tuning.py`, `validate_tuning.py`. Action: pin as `vendor/sa_tuning/data`; freeze the model-ID band from `slots.json` (`sa-expansion-asi-plan.md` §7.3).
6. **R14/R15 base objects** — solved in part: `src\race\race_ai.cpp` (21,507 B) exposes `RaceAi_GetState`, `RaceAi_GetAgent`, `RaceAi_StepAgent` (`race-R13-ai.md` §1) — ready to be consumed by rubberband (R14) and ranking (R15). Action: wire in a new `race_rubberband.cpp` on top of `RaceAiAgent.speedMps/targetSpeedMps` (fields listed in `race-R13-ai.md` §1).
7. **Race data grammar + validator** — solved: `src\race\race_data.cpp` (38,400 B) and `tools\race\import_xarchive.py:1227` `cmd_scaffold` emit syntactically valid `.race/.route` for that grammar. Action: R27 remap can build on `import_xarchive.py` scaffold output instead of a new parser.
8. **MCLA race/district inventory source** — solved on the drive: `K:\C2216...iso` (6.57 GB, readable) + `tools\asset\list_xarchive.py` probe already identifies `xiso` (`mcla-iso-compat.md` §1.1). Action: first new lane = XISO directory parser (see §4), then `localisation` scan for `game/Race/...` keys.
9. **Format knowledge for MCLA files** — solved read-only: `rusty-mcla\mcla-rs\crates\formats\src\{iso,rpf3,rsc,xex,avm1,strtbl}.rs` + `savedecode\src\{career,container,convert}.rs` + `game\src\{career,checkpoints,citymap,ai}.rs`. Action: **pattern-only** (GPL boundary) — write our own clean-room readers; cite the reports, never copy.
10. **Mesh→DFF/TXD/COL pipeline pattern** — solved (different title, same RW use): `takedown_decomp\tools\bo3_to_dff.py`, `bo3_to_txds.py`, `bo3_to_col.py`, `bo3_to_ideipl.py`, `bo3_model_extract.py`, `bo3_txd_extract.py`; outputs in `out\race_manifest\` (40 track manifests). Action: use as the shape reference for `convert_mesh.py` / `ipl_ide_gen.py` (W13 mesh rung) — do **not** expect B3 binaries to be reusable.
11. **Race/CLEO precedent for gated race entry from a manifest** — solved: `takedown_decomp\tools\gen_burnout_cleo.py` (SB4, marker + blip + race menu), `modloader_out\Burnout_GlobalLeague\cleo_src\BurnoutLeague.raw.txt`. Action: cross-check our R07 own-draw marker/trigger design and the "enter marker → race menu" data flow.
12. **World zone/anchor/inert store** — solved: `src\world\world_zones.cpp` (38,932 B) with `WorldZones_FindAnchorAt`/`FindZoneAt` (`world_zones.h:153,157`) and `expanded-map-markers-missions-plan.md` §1; `asset_packs\base\world\route_anchors.ini:74+` (5 zones / 10 anchors). Action: R21 wiring = `race_anchors.*` adapter described in that plan (no new store).
13. **Beta/asset provenance sheets** — solved: `tools\asset\beta_provenance.md` (9,210 B) + `asset_packs\beta\{provenance.md,v1-candidates.md}`; `docs\reports\world-W02-beta-research.md`. Action: fill per-item provenance for M1/M2 (already the template).
14. **Texture container path** — solved: `tools\asset\convert_texture.py` (43,670 B, 1073 lines, `W13TDL01` pack/unpack, DDS validation/sanitise) + `world-W13-texture-tool.md`. Action: wire into asset-pack loading (by-name override) and add RAGE `.xtd` decode only if the lister proves texture names.
15. **Menu/UI look for the race+world section** — solved: `docs\reports\menu-R23-race-world-section.md`, `world-W12-ui-polish.md`, V-wave closeout (`next-lanes.md:3-10`) and the V/U-wave pattern docs (`ui-look-preset-plan.md:397-405` for the 6-byte hook verify). Action: R23/R24 reuses the landed section rather than restyling; R21 entry markers follow the V-wave look.

---

## 3b. Exact reusable hooks / schemas / ABIs (verbatim from source)

**Hook ledger (sa_tuning `src/hooks/registry.cpp:104-238`, HookDesc = id, target, va, aux, kind, priority, retN, wrapper, owner, item, recon, sig, mask, flags):**

| id | target | VA | kind / calling conv | aux |
|---|---|---|---|---|
| HK-01 | `CGarage::Update` type-dispatch slot | `0x44C800` | DataPatch (dword, currently `0x44C564`) | P0 |
| HK-02 | `CShopping::GetPrice` / `CShopping::Buy` | `0x49AD50` / `0x49BF70` | EntryJump, `__cdecl`, int32 return | P1 |
| HK-03 | `CVehicle::AddVehicleUpgrade` | `0x6E3290` | EntryJump `__fastcall(self,edx,modelId)`, ret 4 | P0 |
| HK-04 | `CVehicle::AddUpgrade` | (row 04, ret 8) | EntryJump | P0 |
| … | remaining rows 05–13 incl. D8 `0x7323C0`, D9/D11/D14 | `0x7323C0` | EntryJump sig `56 8B 74 24 08 56 E8 F5` | collision with skygfx `vehiclePipe.cpp:4841` |

**ABIs / wire formats:**
- `mode_api` — `ModeApiHeader { u32 abi_magic='SGMD'; u16 abi_version; u16 header_size; u32 mode_id ('GTAV','GIV ','MCLA','TKDN'); u32 mode_version; u32 capability_mask; u32 provider_count; }` — `game-mode-dll-architecture.md:31-40`; C-linkage POD only, no C++ across DLL boundary.
- `sa_expansion` C ABI `SaxHostApi` + capability bits — `sa-expansion-asi-plan.md` §2 (spec only).
- TLV `TUN1` wire magic bytes `T U N 1`, marker `A5 5A C3 3C` in `_pad1` (offset `0x3F`) of first four `CStoredCar` records in GARAGES; v1 frozen, v2 migration target; little-endian packed with `static_assert` sizes — `tlv.h:1-16`.
- Rubberband API v1: `RACE_RB_API_VERSION 1`, `RACE_RB_PROFILE_COUNT 11`, `RACE_RB_SCALE_MIN 0.85`, `RACE_RB_SCALE_MAX 1.25`, `RACE_RB_MAX_OPPONENTS 7`, skip reasons `none/no_config/disabled/no_opponents/fault`, fault sites `update/reset`, `RaceRubberbandProfile{speedFactor, accelFactor, brakeFactor, strength}`, `RaceRubberbandState{generation, active, profileIndex, difficulty, skipMask, faultMask, … receipts, updates, strengthCfg, lastGap, lastSpeedScale, lastAccelScale, lastOk}` — `race_rubberband.h:15-75`.
- Wheel carrier: 3 layers MODEL/CATALOG/INSTANCE; hard rules 1–6 (`carrier.h:1-24`); `ms_wheelFrameIDs[4]` (`0x8A7770`) expected `{5,7,2,4}`; `m_fWheelSizeFront/Rear` `+0x40/+0x44`, `m_fWheelScale` `+0x458` read-only.
- Carrier node map (eCarWheel → Car/Bike): FL→CAR_WHEEL_LF 5 / BIKE_WHEEL_FRONT 4; RL→7/5; FR→2; RR→4; LM 6 / RM 3.
- Tuning chain values: `TUNE.IMG` absent in `E:\games\gtasa_skygfx_plus\models`; `sa_tuning.ini:28` `Data.ImgPath`.

**Hardening / leak / refcount / fault-cleanup pass note:** No new code was written in this lane. Existing evidence shows the reuse candidates already follow the house hardening rules — `race_rubberband.h` static POD state with bounded receipt rings (skip 16 / fault 8 / change 128), NaN/Inf reject, SEH-safe; carrier "no live mutation in render callback", every bind has one unbind on all paths, never destroy vanilla atomics, `rpATOMICRENDER` restored bit-exactly; TLV "no game calls, no allocation, no logging, no mutable globals". Open hardening items remain the media-layer audits (`docs/reports/leak-audit-*.md`, `hardening-*.md`) and the R12 vehicle-spawn refcount item flagged in plan §14 (orphans, CTD on save/load; cap 7–15 opponents, cleanup on abort/death/save-load/quit, soak in R16/R29). No code/builds were run in this pass.

---

## 4. Genuinely absent (not on drive) — needs new code / asset work

| gap | evidence | licensing constraint |
|---|---|---|
| `sa_expansion/` host tree (`shared/expansion_api.h`, `link`, `broker`, `config`, `idledger`) | **[V]** no `sa_expansion/`, `shared/` dirs; plan exists | own code |
| `race_rubberband.cpp` (R14) — header landed 20:43Z | **[V]** `src/race/race_rubberband.h` 4,190 B present, impl absent | own code; model from `larecomp-scaffold-analysis.md` §3.4 prose only (no GPL table) |
| `race_series.cpp/.h` implementation (R18 entries exist; no logic file) | **[V]** absent; `series.ini` exists | own |
| `race_rewards.cpp/.h` (R19) and cash/car hook byte-verify | **[V]** absent; plan §5.6 `[OPEN]` | own; SA cash/garage hook address must be byte-verified; no fake UI rewards |
| R15 ranking/results, R16 wave check, R21 wiring, R22 check, R27 remap tool, W14 horizon | **[V]** absent/not written | own |
| `tools/race/remap_routes.py` + `remap_table.ini` (R27) | **[V]** absent | own |
| `tools/asset/convert_mesh.py` + `ipl_ide_gen.py` (W13 mesh rung) | **[V]** absent by design | own; one-prop rung-2 gate first |
| XISO / ISO-9660 filesystem parser to reach the embedded RPF3/xarchive | **[V]** `list_xarchive.py` `[iso_unsupported]` exit 3 | clean-room (pattern from `rusty-mcla/formats/src/iso.rs` = GPL: do not copy; write from public XISO/ISO9660 facts) |
| Real MCLA archive bytes: tune text, localisation `game/Race/...` keys, city sectors, `.xtd/.xtl`, drawables | lister has not been run on a real RPF3 yet (`world-W08-archive-lister.md`) | BYO user copy only; never commit; user-run tools |
| RAGE `.xtd/.xtl` decode, CTX1/swizzle, RSC5, drawable parsing | **[V]** absent in `convert_texture.py` ("does not do") | clean-room |
| `TUNE.IMG` (wheel/kit model archive) | **[V]** absent from game dir; `CHANGELOG.md` 0.1.0 | authored model data + ID band; authoring required |
| `WheelLodRecord` engine-boundary LOD lock | **[V]** grep 0 in `sa_tuning_overhaul/src`; design in `01-wheel-lod-staging.md:75` | own code |
| MCLA map district conversion (M3/M4) | **[D]** report-only, XL risk (`larecomp-scaffold-analysis.md` §8(3)) | user-owned conversion only, never shipped |
| Audio (MCLA audio not exposed) | `larecomp-scaffold-analysis.md` §8 | out of scope |
| Beta-SA binary assets | `world-W02-beta-research.md`/`v1-candidates.md` list candidates only | public documentation / user-owned disc only; no binaries in repo |
| 32-bit VA measurement for loaded zones | plan §7.5 gate; not measured | own probe |

**Licence boundaries (do not cross):** LARecomp (GPL-3.0 + additional terms, whole-project consequence) and rusty-mcla (GPL-3.0) are **read-for-facts only** — re-derive behaviour into prose first, write original code; no LARecomp `.cpp/.h/.toml/.py` or rubberband field table; no CodeX C# code (no licence file → all rights reserved); `dev_ng` (Rockstar GTA V), pro_street_src (NFS), Burnout binaries, MCLA ISO bytes, MCLA assets and game audio are never committed or redistributed; `sa_tuning_overhaul` has no `LICENSE` file — set the vendor licence line at X3 and keep `external/README.md` provenance/hashes; all converted/tuned data stays user-local (BYO).

---

## 5. Suggested next 10 parallel lanes (write scopes + dependencies)

| # | lane | write scope (new files unless noted) | depends on | why it is not rebuilding |
|---|---|---|---|---|
| 1 | **X0/X1 ABI + host scaffold** | `shared/expansion_api.h`, `sa_expansion/build/sa_expansion.vcxproj`, `sa_expansion/src/expansion/{link,config}.{h,cpp}` | none (spec: `sa-expansion-asi-plan.md` §2–§4) | header/table design already drafted in plan |
| 2 | **X4 vendor + merge sa_tuning** | `sa_expansion/vendor/sa_tuning/**` (pinned copy), `sa_expansion/PROVENANCE.md`; broker claim file `sa_expansion/src/expansion/broker.{h,cpp}` | #1, X3 licence line | carrier/hooks/TLV/engine all exist (§3 items 1–5) |
| 3 | **X4 wheel-site arbitration** | `sa_expansion/src/expansion/wheels_owner.cpp` (claim `0x7323C0`), `docs/reports/x4-wheel-owner.md` | #2 | blocker already diagnosed (`wheels-extender-merge-plan.md` §4.1) |
| 4 | **R14 rubberband** | `src/race/race_rubberband.{h,cpp}` | R13 (`race_ai.h` agent fields) | consume `RaceAi_GetAgent()`; model = plan §5.5 two-sided, no code from GPL |
| 5 | **R15 + R16 ranking/results + wave check** | `src/race/race_core.cpp` (serial), `docs/reports/race-R15-results.md`, `race-R16-wave-check.md` | #4, R13 | use `RaceAi` + `race_state`; wave check is report-only |
| 6 | **R19 rewards + R21 story-gate wiring** | `src/race/race_rewards.{h,cpp}`, `race_gate.cpp` wiring (serial with R18/R20), `race_anchors.{h,cpp}` | R17, R18, R20 | R17/R20 files exist; anchor plan in `expanded-map-markers-missions-plan.md` §1 |
| 7 | **R27 remap tool + W13 mesh rung** | `tools/race/remap_routes.py`, `race_packs/base/remap_table.ini`, `tools/asset/convert_mesh.py` (only after rung-2 gate) | R26, W13 texture, W08 | `import_xarchive.py scaffold` already emits valid `.race/.route`; `takedown_decomp` gives the DFF/COL/IDE pattern |
| 8 | **ISO/XISO directory parser** | `tools/asset/xiso_probe.py` (new, clean-room) + report `docs/reports/world-W08b-xiso.md` | #7 or standalone | ISO is on drive and readable; `list_xarchive.py` only lacks the filesystem layer |
| 9 | **MCLA localisation → race/district inventory** | report `docs/reports/mcla-inventory-*.md` (text only; no bytes in repo) | #8, R26 | `import_xarchive.py localisation` already implemented; only needs a real listing |
| 10 | **R23/R24 race-world menu + W12 polish check** | `src/core/menu_settings.cpp`, `menu_sections.cpp` (serial), `docs/reports/world-W12-ui-polish.md` | R03, #6, V-wave state | menu section report and look tokens already landed |

Dependency notes: #1 → #2 → #3 serial (single-writer); #4 → #5 → #6 serial on `src/race`; #7 and #8 touch disjoint `tools/` paths; #9 depends on #8; #10 must not touch `menu_native.cpp` until R24. Nothing above requires a build in this lane.

---

Fix type: docs | Duration: 2026-12-25 20:35-20:45 UTC | Files: docs/reports/local-parts-inventory.md
