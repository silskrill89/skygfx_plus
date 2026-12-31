# World W03 — world-expansion / remaster feasibility spike

Status: report-only spike. Lane: `doc-writer` (W03). Write scope: this file only; no source/INI/build/resource edits.
Snapshot: 2026-12-25T18:41:38Z (start) / 2026-12-25T18:42:56Z (end). Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`).
Read-first inputs: `docs/plans/mcla-sa-definitive-edition-plan.md` (§7/§8/§9 P0/§11/§15) [V], `docs/reports/larecomp-scaffold-analysis.md` (§0/§8/§9.3) [V].
Labels: **[V]** read in this tree (file:line) · **[D]** plan/report cited by path · **[INF]** SA/common-RE inference, not proven in this tree · **[OPEN]** needs RE/runtime proof.

## 0. Lane objective + budget

- **Objective:** map SA world-streaming/placement touchpoints already owned by this tree, evaluate M0–M4 asset-override / zone / blended-map feasibility, and give a go/no-go + risk/gate order for world expansion first (addendum 3).
- **Budget:** read-only inspection + one report; no code, no binary assets, no hook installs. Evidence is bounded to tree grep/read + the two read-first docs.

## 1. SA world-data model (how it streams) — mapped to what this tree actually touches

### 1.1 SA data model (inference, not hooked here) [INF]

SA's retail world is data-driven: `data/gta.dat` enumerates IDE/IPL/IMG/COL references; IDE defines item definitions (model id ↔ name ↔ TXD ↔ draw dist/flags); IPL/streamed IPL/binary IPL place instances (model id, interior, pos/rot, LOD); IMG archives store DFF models/TXD dictionaries/COL (and some binary IPLs); TXD dictionaries back model textures; zones are script/data-driven (`.zon`/zone info) and map/radar metadata is separate from entity streaming. This tree does **not** parse gta.dat/IDE/IPL/IMG and has no CFileLoader/CIplStore/CTheZones hooks [V grep: no `CFileLoader|LoadLevel|LoadObjectTypes|CIplStore|CTheZones|CZone` in `src/`].

### 1.2 Existing world/streaming-adjacent receipts in this tree [V]

| Receipt (existing) | What it touches | Evidence (file:line) | Why it matters for world expansion |
|---|---|---|---|
| CGame::Initialise hook point (deferred init) | `installDeferredHooks()` + `neoInit()` + `initTexDB()` run on first `InitialiseGame_hook` entry; re-entry guarded | `src/core/main_hooks.cpp:214-241` (`InitialiseGame_hook`, call #1 gate, `installDeferredHooks(); neoInit(); initTexDB();` then original `CGame::Initialise`) | Safe one-time init point before/around game data systems come up; candidate anchor for asset-pack manifest load / TXD override registration (P1) without per-frame cost. |
| CGame::Initialise call-site timing wrapper | LoadTime pass-through installed at `0x748CFB` | `src/core/main.cpp:463-476` (commented hook boundary), `src/core/main.cpp:621` (`InterceptCall(&InitialiseGame_LoadTimeOrig, InitialiseGame_LoadTime, 0x748CFB)`) | Confirms the init boundary is already intercepted/timed; any new world init must respect hook-chain order (see §6). |
| CStreaming eviction visibility guard | `GetIsOnScreen_Streaming` installed at `CStreaming::DeleteLeastUsedEntityRwObject` site | `src/render/envmap.cpp:427-455` (comment: site `0x409870`; calls `DeleteLeastUsedEntityRwObject 0x409760 <- RemoveLeastUsedModel 0x40CFD0 <- MakeSpaceFor 0x40E120 / DeleteRwObjectsBehindCamera 0x40D7C0`; returns true during `sphereRadius!=0` capture window), `src/render/envmap.cpp:1316` (`InjectHook(0x409870, &CEntity::GetIsOnScreen_Streaming)`) | **Direct existing world-streaming hook receipt.** Proves we already patch a streaming-eviction decision path; risky to stack more streaming logic here. Also shows we understand the MakeSpaceFor/DeleteRwObjectsBehindCamera chain [V comments]. |
| World/entity visibility hooks (renderer/streaming-adjacent) | `CEntity::GetIsOnScreen` on visibility/setup sites | `src/render/envmap.cpp:1310-1316` (`0x536BCE IsVisible`, `0x5540AD/0x554174 SetupMapEntityVisibility`, `0x5543C2/0x554504 SetupEntityVisibility`, `0x55495E ScanSectorList`, `0x409870 DeleteLeastUsedEntityRwObject`) | These are placement/visibility cull touchpoints (not asset loading). Useful for "keep entity visible / don't stream out" experiments, but not for loading new IDE/IPL content. |
| CModelInfo model pointer table access | Resolves `CModelInfo::ms_modelInfoPtrs` from game code immediate and indexes by entity model | `src/render/envmap.cpp:333-353` (`CModelInfo__ms_modelInfoPtrs` from `0x4C5960+3`; bounds comment `0x4E20/20000`; `GetModelInfo()` returns `CModelInfo__ms_modelInfoPtrs[e->m_nModelIndex]`) ; also `src/core/main_ped.cpp:94-110` (same pattern) [V grep] | Read-only world/model metadata access exists. Confirms model-info table is reachable; any future "override by model name/id" would need this + RW object/txd stores (not present). |
| CEntity/CBaseModelInfo layout assumptions | Minimal entity/model/col fields used by envmap/cull | `src/rw/gta.h:3-110` (`GetModelInfo`; `CBaseModelInfo` size assert 0x20, fields include `m_texDict`, `m_flags`, `pColModel`, `pRwObject`; `CEntity::m_nModelIndex` at `:109`, `GetBoundRadius` deref `pColModel->sphere`) | Confirms RW/SA struct assumptions are narrow and hand-rolled; adding world placement/zone structs would expand this fragile surface (risk). |
| TXD name/texture DB init (asset-side receipt) | Reads `models\Mobile_details.txd`, builds texdb; ped TXD names loaded | `src/extras/texdb.cpp:53-120` (`initTexDB` once, loads ped txd names, opens `models\Mobile_details.txd`, hard-kills on missing/invalid — flagged in code), `:138` ("Since CTxdStore doesn't know about the names...") | Existing asset-name/lookup path is texture-detail oriented, not a generic DFF/TXD override loader. Shows there is no generic modloader/override layer; also shows hard-fail precedent to avoid for optional packs. |
| CTxdStore usage (particles) | Finds/gets TXD slot by name for effects | `src/render/particles_gpu.cpp:14-16` (`CTxdStore::FindTxdSlot 0x731850 + CTxdStore::GetTxd 0x408340`) [V grep] | Proves limited TXD-store symbol/address knowledge exists; useful for texture-by-name override spike, but no DFF/IMG/IPL store hooks. |
| Water pipe hook sites (world render touchpoint) | Intercepts `CWaterLevel::RenderAndEmptyRenderBuffer` at 4 call sites, skippable under legacyFaithful | `src/core/main_hooks.cpp:580-605` | Not streaming/placement, but shows the "byte-verify / skip under legacyFaithful / install in main_hooks" discipline to mirror for any world hook. |
| "No world module" state | `src/world/` absent; `main_grass.cpp` absent | `ls src/world/` missing; grep for `src/extras/main_grass.cpp` missing [V command] | W04/W10 TUs are purely planned (per §8.1) — no hidden implementation. |

### 1.3 What we do *not* own today (important negative evidence) [V]

- No hooks/calls for `CStreaming::*` load/request/model lifecycle except the single eviction-site visibility override (`0x409870`) and its comment naming `MakeSpaceFor/DeleteRwObjectsBehindCamera` [V `src/render/envmap.cpp:427-431,1316`].
- No `CIplStore`, `CColStore` streaming management, `CFileLoader::LoadObjectTypes/LoadLevel`, `gta.dat` parsing, IMG/CD-stream handling, or entity creation/placement hooks in `src/` [V grep].
- No `CTheZones`/zone-name/radar-zone data structures or accessors [V grep + `src/rw/gta.h` has no zone types].
- No generic asset override (DFF/TXD/IMG virtualisation). `texdb` is a detail-texture DB with hard-fail on missing TXD [V `src/extras/texdb.cpp:53-120`].

## 2. M0–M4 feasibility ladder (plan §7.5 / §9) — concrete assessment

| Rung | Goal | Minimal hook/data flow | Can do now vs needs RE | `src/world/*` owner (per plan §8.1) | Verdict |
|---|---|---|---|---|---|
| **M0** (P0/P2, data-only on SA map) | Authored race routes/markers on existing SA roads; no new assets | No world-stream hook required. Read-only: reuse existing entity/model visibility knowledge only if needed; race data is files (`race_packs/`). Optional later marker/radar hooks are race-side (`race_markers`) not world-stream. | **Can do now** (data/tooling) once R01 exists. Needs only route authoring + coordinate validation. | none (race TUs) | **GO** (lowest risk). |
| **M1** (P1, original asset overrides) | Texture/prop/sign/marking overrides layered on SA assets (TXD/DDS/material swaps; IDE/IPL text rows) | Init-time manifest load (`world_assets`) at/after `CGame::Initialise` hook window [V `main_hooks.cpp:214-241`]. Texture-by-name path: resolve TXD/texture via existing store patterns (`CTxdStore::FindTxdSlot/GetTxd` evidence [V `particles_gpu.cpp:14-16`]) or RW texture dict scan; replace raster/texture content in memory. IDE/IPL text additions require loader hook or user modloader workflow [OPEN]. | **Partly now:** texture-by-name override prototype is feasible in-tree directionally (CTxdStore/RwTexDictionary evidence) but no loader exists; DFF model replacement / IMG virtualisation **needs RE/hook work**. IDE/IPL authoring can be external data, but getting SA to load new IPL/IDE without modloader is **needs RE** (CFileLoader/CIplStore). | `world_assets.*` owns manifest/presence/override list [D §8.1]. | **GO (scoped)** for texture/name overrides + external modloader-assisted IDE/IPL; **HOLD** for in-ASI generic DFF/IMG loader. |
| **M2** (P1, beta restoration) | Re-enable/re-author documented cut content | Same as M1 plus per-item audit against user's retail archives (not in repo). Some items may be "flip data/restore def" (IDE/IPL/text) vs needing asset conversion. | **Can do now** as research/provenance + data-only restores where assets already exist locally. Binary restoration requiring missing DFF/TXD/COL needs extraction/authoring outside repo and likely M1 loader path. | `world_assets.*` (manifest/provenance awareness) + data packs; no runtime owner beyond M1. | **GO (research/data-only)**; **conditional** on per-item audit (W02). |
| **M3** (P2, MCLA-LA district graft prototype) | One converted district loaded as race-only zone, unloaded at finish | Needs: converted DFF/TXD/COL/IDE/IPL placed in loadable form; on-demand stream/load (request models / load collision / add IPL entities) and unload/cleanup; hook into streaming/load lifecycle. Candidate hook areas (all **[INF]/[OPEN]**, not in tree): CStreaming::RequestModel/LoadAllRequestedModels/RemoveModel, CModelInfo::AddModel, CColStore/CTxdStore load, CIplStore/LoadIpl, CFileLoader object/scene loaders. Existing nearby receipt only: eviction visibility hook at `0x409870` [V]. | **Needs RE + runtime proof.** No in-tree load/placement hooks; 32-bit VA/streaming budget unknown. Plan gate requires W08 go/no-go [D §9.3/§10]. | `world_zones.*` registry/anchors; `world_stream.*` on-demand load/unload+VA guard; `world_hooks.*` byte-verified hook install (called via `main_hooks.cpp` lock) [D §8.1/§11]. | **NO-GO for code now; GO only as gated spike** (W03/W08/W10) with fail-closed unload. |
| **M4** (P6 report-only) | "Blended world" both make sense (SA + MCLA LA districts co-hosted) | Full coordinate/LOD/collision/water/path/zone/radar/map reconciliation; persistent streaming of added world, not race-only. Would multiply M3 hooks + data conversion. | **Needs major RE + tooling + asset pipeline + memory engineering.** Far beyond current tree. | would stress all `world_*` TUs; plan keeps report-only [D §9/§10 W14]. | **NO-GO (report-only horizon).** |

## 3. Zone expansion (`worldZoneEnable`) — what SA stores vs what we know

### 3.1 Known in tree [V]

- **No zone symbols/structures/hooks found.** `rg` for `CTheZones|CZone|CZoneInfo|zone` in `src/` returns only unrelated `CWeather__WindDir`/`CWeather__UnderWaterness` etc. and no zone system [V grep result].
- `src/rw/gta.h` defines `CVector/CEntity/CBaseModelInfo` but no `CZone`, `CTheZones`, map-zone, or radar-zone structs [V `src/rw/gta.h:1-110`].
- Therefore: **known tree addresses/symbols for zones = none.** Zone handling is an open RE surface.

### 3.2 SA zone model (inference) [INF/OPEN]

- SA zones are typically authored as map/zone data (`info.zon` / zone scripts/data) and exposed via a zone manager (commonly named `CTheZones` in SA RE) holding navigation/map/zone boxes/names/types and gang/radar colour metadata. Exact v1.0 US addresses/struct layout are **[OPEN]** (not in this tree).
- A `race_zones/` pack could *data-only* add: display names / district labels / map labels / marker group names in our own race UI layer (no exe layout touch) [INF]. It **cannot** safely modify `CTheZones` internal arrays, radar-colour tables, or zone scripts without verified addresses, bounds, and ownership — all **[OPEN]**.
- Safe v1 path: keep zone names/labels inside our own `zone.ini`/race data and render via own HUD/menu path; do not patch game zone arrays. This aligns with plan's "data-only, no exe layout touch" intent [D §7.5].

## 4. Blended map (M4) spike — data shape, conversion, effort, go/no-go

### 4.1 SA map data shape (general) [INF] / repo state [V]

- SA map regions are composed of: IDE definitions (objects/vehicles/peds, but world objects matter here), IPL placements (binary/streamed) referencing model IDs + world transform + interior/LOD, COL collision, TXD textures, DFF models, DAT (`gta.dat`/ide/ipl lists), and path nodes. `data/maps/*` is the conventional layout on disk; **this repo contains no `data/maps`/`gta.dat` assets or loader** (`data/` only has `exe_hashes.json`) [V].
- Runtime streaming is managed by SA streaming/model/info stores (names inferred); only the eviction visibility hook site is evidenced here [V `envmap.cpp:427-431`].

### 4.2 MCLA-LA district conversion requirements (rung M3/M4) [INF/OPEN, gated by W08]

To convert an MCLA-LA district into SA-loadable form (per [D §8(3)/§7.3]):
1. **Inventory/extract (user-owned):** list RPF resources, locate sectors/props/materials/textures/tunes/localisation (W08 lister spike). [D §10 W08]
2. **Coordinate/scale remap:** MCLA coords/units/handedness/sector AABBs → SA world coords anchored to an SA district (anchor table needed). [OPEN]
3. **Geometry:** RAGE drawable/mesh → RW DFF (or recreated proxy); preserve/material-map UVs; LOD strategy. **Hard** (no RW SDK source in tree; RW 3.6 baked) [D risk].
4. **Textures:** CTX/DXT/etc → TXD/DDS path compatible with SA RW 3.6; texdb/override path currently detail-only [V `texdb.cpp`].
5. **Collision:** RAGE bounds/collision → SA COL; mandatory for driveable districts. [OPEN]
6. **Placement:** generate IDE/IPL (and possibly binary IPL/streaming entries) + register/load without breaking base map. [OPEN]
7. **Streaming/VA:** 32-bit process; added models/textures/entities consume VA/streaming slots; must load on demand and unload. [D §13 risk].

### 4.3 Effort / go-no-go (D11)

- **M0:** S–M (data authoring). **GO.**
- **M1 (textures/IDE-IPL text via existing/user workflow):** M. **GO scoped.**
- **M2:** S–M research + variable per item. **GO research/data-only.**
- **M3 (one district, race-only, on-demand):** L–XL, high uncertainty (conversion + collision + streaming RE). **GO ONLY IF** W08 lister proves target assets exist/are extractable and a one-prop/landmark spike proves RW-convertible; otherwise **NO-GO**.
- **M4 (blended persistent world):** XL / program-level. **NO-GO now (report-only, W14).**

**Verdict (D11 / W03):** **NO-GO for M3/M4 implementation now. GO for M0/M1/M2 groundwork and for W08 read-only lister spike.** M3 remains a gated prototype only after W08 + one-prop conversion proof + VA measurement.

## 5. Risks

| Risk | Why (evidence) | Mitigation |
|---|---|---|
| 32-bit ASI/VA exhaustion | SA is 32-bit; added textures/models/zones raise VA/stream pressure. Existing code already worries about streaming eviction (`DeleteLeastUsedEntityRwObject` hook) [V `envmap.cpp:427-455`]. | Fixed/static tables; on-demand load/unload (plan §8.4); measure VA delta at W10/W11; keep M4 report-only. |
| Streaming regression / pop-out / wrong cull | We already override visibility at `0x409870/Setup*` [V `envmap.cpp:1310-1316`]; more hooks can break eviction/visibility. | No new streaming hooks in P0/P1; W10 byte-verify + fail-closed; reuse existing guard pattern. |
| No generic asset loader in-tree | `texdb` is detail-only and hard-exits on missing TXD [V `texdb.cpp:80-120`]; no DFF/IMG/IDE/IPL loader. | Start M1 as manifest + texture-by-name via own folder/modloader workflow (D13); never hard-fail on missing optional pack. |
| Hook-chain / init-order fragility | Init already chained through `CGame::Initialise` (`0x748CFB`) and deferred hooks [V `main.cpp:621`, `main_hooks.cpp:214-241`]. `main_hooks.cpp` is single-writer locked [D §11]. | One install call per owner; respect §11 lock (`world_hooks` via `main_hooks.cpp` serial). |
| Modloader/SilentPatch coexistence | Existing codebase is hook-heavy and byte-verifies some sites (water/private-hook/NOP block) [V `main_hooks.cpp:560-605` shows verify/NOP discipline]. World/streaming hooks are common conflict points [INF]. | Byte-verify prologues (`VerifySiteBytes` pattern), fail closed, no blind overwrite; document install order. |
| Save/collision/mission regression from map edits | New IPL/IDE entities/collision can break paths, missions, saves [INF]. | M0/M1 use overlays/race-only zones; no base IPL replacement; absent-pack boot test; removable packs. |
| Legal/provenance (Rockstar/MCLA/beta assets) | Plan/companion forbid redistribution and require clean-room/BYO [D §7.4, R §2]. | W01/W02/W13 policy; provenance sheet per item; no binaries in repo; user-run tools only. |
| `legacyFaithful` contract violation | legacyFaithful disables non-legacy behaviour in existing paths (water hook skip example) [V `main_hooks.cpp:580-595`]. | New world keys forced off by legacyFaithful (R03 per D §8.2/§15). |

## 6. Recommended P1/P2 lane order + go/no-go gates

Order (world-first, per addendum 3 / [D §9-§10]):

1. **P0 (parallel, doc/spec):** W01 asset policy/spec + W02 beta research + W03 this spike + R01/R03; R02 build lock only after skeletons named. **Gate G0:** docs merged, no binaries, keys round-trip, `legacyFaithful` forces off. 
2. **P1a (loader/manifest, no streaming hooks):** W04 `world_assets` (manifest + texture-by-name first; fail-soft when absent). **Gate G1a:** absent-pack boot identical; `[World] pack load` receipt; no hard-exit like texdb. 
3. **P1b (content, removable):** W05 original overrides (textures/IDE-IPL text) + W06 beta provenance/restores + W07 SA map extensions as data. **Gate G1b:** removable packs, provenance rows, no collision/stream/save regression. 
4. **P1c (external-data spike, user-owned):** W08 clean-room read-only archive lister (no extracted bytes in repo). **Gate G1c (D11):** can list tune/race localisation/sectors/road materials? one-prop conversion feasible? if no → stop at M0/M1/M2.
5. **P2 (only if G1c=GO):** W10 one race-only zone prototype (`world_zones/stream/hooks`) behind lock/order; W11 audit. **Gate G2:** zone loads/unloads, VA delta logged, fail-closed when absent, no streaming/eviction regression (watch `0x409870` path behaviour), no per-frame heap.
6. **P2 race core can run in parallel on M0 data** (R04+) once R01-R03 land; do not block race core on M3. [D §9]
7. **M4/W14 remains report-only.**

## 7. Go/no-go verdict

- **GO:** M0 data routes; M1 texture/manifest overrides (scoped, fail-soft); M2 research/provenance + data-only restores; W08 read-only lister spike (clean-room, local, no bytes committed).
- **CONDITIONAL GO (gated):** M3 one race-only district prototype — only after W08 inventory + one-prop RW conversion proof + W10 VA/streaming measurement.
- **NO-GO (now):** M4 blended persistent world; any in-ASI generic DFF/IMG/IDE/IPL streaming loader without RE+byte-verify; any Rockstar/MCLA/beta binary redistribution.

## 8. Top 10 file:line evidence

1. `src/core/main_hooks.cpp:214-241` — `InitialiseGame_hook` one-time gate; calls `installDeferredHooks()`, `neoInit()`, `initTexDB()`, then original `CGame::Initialise` (world/asset init anchor).
2. `src/core/main.cpp:463-476` — load-time wrapper boundary around plugin-attach / `CGame::Initialise (0x748CFB)` / `RenderScene (0x53EABF)`.
3. `src/core/main.cpp:621` — `InterceptCall(&InitialiseGame_LoadTimeOrig, InitialiseGame_LoadTime, 0x748CFB)` (init hook-chain site).
4. `src/render/envmap.cpp:427-455` — `GetIsOnScreen_Streaming` comment/documents `CStreaming::DeleteLeastUsedEntityRwObject` chain (`0x409870 <- 0x409760 <- 0x40CFD0 <- 0x40E120/0x40D7C0`) and sphere-capture guard.
5. `src/render/envmap.cpp:1310-1316` — visibility/streaming hook installs (`0x536BCE`, `0x5540AD`, `0x554174`, `0x5543C2`, `0x554504`, `0x55495E`, `0x409870`).
6. `src/render/envmap.cpp:333-353` — `CModelInfo__ms_modelInfoPtrs` resolved from `0x4C5960+3`; 0x4E20-entry bounds note; `GetModelInfo()` indexes by `m_nModelIndex`.
7. `src/rw/gta.h:55-110` — `CBaseModelInfo` layout (size `0x20`, `m_texDict`, `pColModel`, `pRwObject`) and `CEntity::m_nModelIndex`/bound access (narrow, manual SA/RW assumptions).
8. `src/extras/texdb.cpp:53-120` — `initTexDB()` one-time guard, ped TXD names, opens `models\Mobile_details.txd`, hard-exits on missing/invalid TXD (no optional-pack fail-soft).
9. `src/render/particles_gpu.cpp:14-16` — `CTxdStore::FindTxdSlot 0x731850` + `CTxdStore::GetTxd 0x408340` evidence (limited TXD-store address knowledge).
10. `src/core/main_hooks.cpp:580-605` — water pipe `RenderAndEmptyRenderBuffer` 4-site intercept with `legacyFaithful` skip (byte/behaviour guard pattern to mirror for world hooks).

## 9. Three hardest unknowns

1. **M3 runtime load/placement mechanism on SA v1.0 US:** which byte-verified function chain can safely request/load/add a new model/COL/IPL entity set on demand and unload it without corrupting `CStreaming`/modelinfo/refcounts? (No CIplStore/CFileLoader/CStreaming load hooks in tree; only eviction-site visibility hook known [V].)
2. **Asset conversion fidelity to RW 3.6 / SA pipeline:** can an MCLA prop/district be converted to SA-acceptable DFF/TXD/COL + IDE/IPL with correct collisions, LODs, UVs/materials and no 32-bit VA blow-up? (No RW SDK/tooling in tree; D14 open.)
3. **Zone/radar/name integration without exe-layout patching:** can "district names/map labels/race zones" be delivered purely as own-data/HUD overlays, or does any desired behaviour require `CTheZones`/radar-table mutation (addresses unknown in tree)? (D13/D11 adjacent; CTheZones absent [V].)

## 10. Notes / constraints carried forward

- Follow lock discipline: `src/core/main_hooks.cpp` serial (W10 then R04 then R20) and no menu/config writes from world lanes [D §11].
- `legacyFaithful=1` must force new world keys off [D §8.2/§15]. Optional packs must fail soft (unlike current `texdb` hard-exit pattern).
- No Rockstar/MCLA/beta binaries in repo; clean-room tools only (D1/D6/D12) [D §7.4, R §2].

Fix type: docs | Duration: 2026-12-25T18:41:38Z-2026-12-25T18:42:56Z | Files: docs/reports/world-W03-world-spike.md
