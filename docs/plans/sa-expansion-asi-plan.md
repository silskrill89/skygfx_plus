# `sa_expansion.asi` — third ASI: MCLA Definitive Edition port host (map + tuning + wheels + skygfx interop)

Status: docs-only plan. Lane: doc-writer. Write scope: this file only. No source, INI, build, resource or runtime edits; no builds.
Snapshot: 2026-12-25 UTC. Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`). Sibling source read read-only: `E:\dev(dave)\projects\sa_tuning_overhaul`.
Inputs read [V]: `docs/plans/mcla-sa-definitive-edition-plan.md` (§8 `:296-358`, §9–§10, §11, §14 D3 `:518`), `docs/plans/game-mode-dll-architecture.md` (§2 ABI `:27-73`, §4 `:86-109`), `docs/reports/interop-contracts.md` (§0 `:25-49`, §1.2 `:97-117`), `docs/reports/larecomp-scaffold-analysis.md`, `docs/reports/rusty-mcla-scaffold-analysis.md`, `docs/reports/takedown-scaffold-analysis.md`, `docs/reports/mcla-iso-compat.md`, `docs/reports/world-W01..W12*.md`, `docs/reports/race-R*.md` (listed, cited by id), `src/race/race_hooks.h`, `src/world/world_zones.h`, `src/world/world_assets.h`, `src/core/main_hooks.cpp:452-473`, `tools/fast_build.py:1-26,787-830`; tuning tree `E:\dev(dave)\projects\sa_tuning_overhaul`: `SKYGFX_CAPABILITIES.md`, `CHANGELOG.md`, `docs/PLAN-outline.md`, `src/core/hookmgr.h`, `src/core/config.h`, `src/core/main.cpp:150-300`, `src/hooks/registry.cpp:104-238`, `src/wheels/carrier.h`, `src/engine/*.h`, `src/persist/tlv.h`, `src/pns/walkin.h`, `sa_tuning.ini`.
Evidence labels: **[V]** read in tree; **[D]** cited plan/report; **[INF]** judgement; **[OPEN]** decision/pending.

## 0. Directive

> create a third ASI named `sa_expansion.asi` that hosts all the definitive-edition MCLA porting work: expands San Andreas, integrates the MCLA map by expanding SA's world and placing existing assets around to avoid empty holes; reuses MCLA to improve SA assets; and talks with skygfx.asi (shader extensions / extra texture support) and the wheels-extender ASI so all three build together or independently and unlock each other's features.

Clarification (binding): the MCLA port **is** the `sa_tuning_overhaul` project (San Andreas Definitive Edition community version: `sa_tuning.asi`; `src/core`, `data/tuning.dat`, `engine/`, `hooks/`, `wheels/` carrier, tuning/shop/garage/PnS, `material_restore`/`alpha_guard`/upgrade hooks, `tools/`, `SKYGFX_CAPABILITIES.md`). `sa_expansion.asi` **hosts/wraps/coordinates** it together with the expanded world port. It is **not** a fourth ASI to run in parallel to `sa_tuning.asi`; X4 retires the standalone tuning ASI (see §6).

## 1. Doctrine — three binaries, independent, mutually unlocking

| Binary | Role | Owns | Standalone (no peers) |
|---|---|---|---|
| `skygfx.asi` | Render/state **host** | RW 3.6/D3D9 state layers (`statecontract.h:16-19`, L3 writer `pipeline_state.cpp:349`), PBR pipes, PostFX, menu/config, `legacyFaithful` | Current behaviour unchanged. |
| `sa_expansion.asi` | **Content/systems host** (this plan) | MCLA map/zone streaming + LOD/fill, race module, tuning/wheels/engine-amendment module, `[Expansion]` receipts, its own INI | Runs with vanilla SA rendering + authored data; no skygfx needed. |
| `wheels_extender.asi` (external / legacy) | Wheel provider | Wheel selection/render sites | Works alone; **only one wheel-site owner** (§9). |

Rules:
1. **No hard dependency either way.** Each ASI boots alone; peer absence = fail-closed default (expansion: vanilla TXD path, no shader variant, own uniforms; skygfx: today's build with zero expansion symbols).
2. **No C++ across the DLL boundary** (same doctrine as `game-mode-dll-architecture.md:27-31`): POD, C linkage, `abi_magic` + `abi_version` + `header_size` checked before any call.
3. **Service requests only through the bus** (§4); never raw address/pointer sharing, never per-frame heap.
4. **`legacyFaithful=1` is a host gate**: skygfx forces expansion dispatch to inert (the tuning plan already has `sa_tuning.ini` read-only + `[General] Enabled` master; expansion adds a second gate that follows skygfx).
5. **Single-writer per hook site.** Every hook request names a VA + expected prologue bytes (`src/core/main_hooks.cpp:313-330` `VerifySiteBytes` pattern; tuning `src/core/hookmgr.h:10-17,55-72` AnchorInfo). Foreign or drifted site = refuse + receipt.

Capability matrix ("unlock each other"):

| Pair present | Unlocked |
|---|---|
| expansion alone | MCLA zones/IDE/IPL/fill, races, tuning hooks, wheel carrier, `[Expansion]` receipts |
| expansion + skygfx | texture-by-name slots (`SAX_CAP_TEX_SLOT`), PBR material slots for expanded assets (`SAX_CAP_MAT_SLOT`), env/IBL for glass/metal district props (`SAX_CAP_IBL`), state txns around own draws (`SAX_CAP_STATE_TXN`), hook-site verify (`SAX_CAP_HOOK_VERIFY`) |
| expansion + skygfx (4) | shader *variant* registration — only via an explicit combofile/CSO hook owned by skygfx (`SAX_CAP_SHADER_VARIANT`); none in v1 |
| expansion + wheels_extender | wheel catalog of new MCLA/TUNE.IMG rim models (catalog comes from expansion; render selection owned once, §9) |
| skygfx + wheels_extender | unchanged, as today |
| all three | district props with PBR + IBL, tuned vehicles with custom rims, full `[Expansion]` ledger |

## 2. Repository layout (decision: top-level `sa_expansion/`, not `src/expansion/`)

`src/` is `skygfx.vcxproj`'s compile root and every `src/` addition re-opens the skygfx build lock (`mcla §11`, `main_hooks.cpp`). A top-level folder keeps the two targets physically independent and independently buildable:

```
shared/expansion_api.h            # single C ABI header (X0-X1 only writer)
sa_expansion/
  build/sa_expansion.vcxproj      # Win32 Release/Debug, static CRT /MT
  include/                        # owned headers
  src/expansion/                  # host core (this plan)
    link.cpp/.h                   # peer rendezvous + bus table (X1)
    broker.cpp/.h                 # hook broker: AnchorInfo verify, foreign-claim, undo log (X4)
    config.cpp/.h                 # sa_expansion.ini (read-only) + skygfx key bridge
    hooks_expansion.cpp/.h        # own install entry, one call from DllMain-delayed
    idledger.cpp/.h               # model-ID ledger (shared with W07 band)
  src/race/                       # moved from skygfx `src/race/*` at X5 (file names kept)
  src/world/                      # moved from skygfx `src/world/*` at X5 + new stream/lod/fill
  vendor/sa_tuning/               # pinned copy of `sa_tuning_overhaul` (X3): src, data, tools
  data/expansion.ini              # deployed template (never overwritten)
tools/fast_build.py               # + `--target {skygfx,expansion,all}` (X2)
tools/expansion/                  # validate_zones.py, id_ledger.py, package_expansion.py
```

`vendor/sa_tuning/` is a copy pinned by commit + SHA-256 manifest, not a git submodule (avoids a second remote for every contributor). Upstream stays buildable untouched until X8; edit authority transfers at X3 (`CHANGELOG.md:10-11` notes it currently has no built ASI).

## 3. Build integration — independent or combined

`tools/fast_build.py` today builds one project (shaders + MSBuild + deploy to `E:\games\gtasa_skygfx_plus\skygfx.asi`, `:55,728,787-830`). Add a `--target` switch (X2, single-writer):

| Command | Effect |
|---|---|
| `python tools/fast_build.py` / `--fastest` | unchanged: skygfx only |
| `--target expansion` | configures shader-free `sa_expansion.vcxproj` (MSBuild), deploys `sa_expansion.asi` + `sa_expansion.ini` template; **never requires skygfx** |
| `--target all` | skygfx (with shaders) then expansion; each keeps its own backup (`backups/<name>_<ts>.asi`) and never overwrites an existing INI |
| `--target tuning` | legacy `vendor/sa_tuning` standalone ASI only (compat/testing, not shipped after X8) |
| `--target wheels` | no-op / status line: wheels extender is external (`WORKFLOW_PLAN.md:351`: the in-tree `wheels_extender.cpp` was deleted, commit 18f5303); is reported present/absent, never built |
| `--rebuild --target all` | clean both projects, then deploy |

Rules: expansion has **no shader lane** (no FXC, no `resources/*.cso`; `AGENTS.md` Shader Pipeline stays skygfx-only). Failure of one target in `--target all` is non-fatal to the other and reported per target (exit 1 only if *no* target built). Both output to `<project>/build/Release` and `<sa_expansion>/build/Release`; deploy order in `--target all` is skygfx → expansion. CI-neutral: `--no-deploy` for each.

## 4. Shared C ABI + interop bus (`shared/expansion_api.h`)

Sketch (POD, C linkage, x86; single-writer X0/X1):

```c
#define SAX_ABI_MAGIC 0x53414558u /* 'SAEX' */   #define SAX_ABI_VERSION 1u
/* capability bits (extensible; unknown bits ignored) */
#define SAX_CAP_TEX_SLOT      0x0001  /* bind expansion texture by name into a freed sampler */
#define SAX_CAP_MAT_SLOT      0x0002  /* PBR material params via skygfx material table */
#define SAX_CAP_IBL           0x0004  /* env cube / IBL access for expansion materials */
#define SAX_CAP_SHADER_VARIANT 0x0008 /* register a named variant (CSO supplied by skygfx) */
#define SAX_CAP_STATE_TXN     0x0010  /* state save/restore around expansion draws */
#define SAX_CAP_HOOK_VERIFY   0x0020  /* byte-verify a site before expansion patches it */
#define SAX_CAP_WORLD_STREAM  0x0040  /* zone request/unrequest through skygfx stream hooks */
#define SAX_CAP_WHEEL         0x0080  /* wheel-site arbitration */
#define SAX_CAP_RACE          0x0100  /* race module served to host peers */

typedef struct SaxHostApi {              /* exported BY skygfx.asi */
  uint32_t abi_version, size, caps;
  void (*log)(const char* tag, const char* fmt, ...);
  int  (*config_get_int)(const char* key, int def);   /* reads [SkyGfx] keys incl. legacyFaithful */
  int  (*legacy_faithful)(void);
  int  (*verify_site)(uint32_t va, const uint8_t* expect, uint32_t len); /* SEH, no write */
  int  (*hook_claim)(uint32_t va, const char* owner); /* registry: one owner per site */
  int  (*state_save)(void* slot, uint32_t mask);  int (*state_restore)(const void* slot);
  int  (*material_register)(const char* texName, const float params[8], uint32_t matSlot);
  int  (*texture_bind)(const char* name, void* d3dTex, uint32_t sampler);
  void*(*ibl_cube)(void);
} SaxHostApi;
```

Symmetric (`SaExpansion_GetApi`) exports expansion caps for skygfx and peers: `expand_zone_list`, `expand_material_slots`, `expand_race_api`, `expand_wheel_api`.

| Contract point | Rule |
|---|---|
| Rendezvous | ASI loader is alphabetical → `sa_expansion.asi` loads **before** `skygfx.asi`. No work in `DllMain`: each side discovers the peer lazily, once, in a bounded retry loop (max 30 frames or first deferred-init task), `GetModuleHandleA("skygfx.asi")` + `GetProcAddress("SkyGfx_GetExpansionApi")` / `GetProcAddress("SaExpansion_GetApi")`; SkyGFX runs the same probe inside `installDeferredHooks()` (`src/core/main_hooks.cpp:175`). Both records DWORD-decorated names (`GetProcAddress((HMODULE)1, ...)` only if needed); no CWD search. |
| Init order | skygfx config → (`installDeferredHooks` sets host `legacyFaithful`) → expansion `Config_Load` (reads `[Expansion]` + bridged `[SkyGfx]` keys) → expansion hook install (broker, own sites) → tuning module install (`src/core/main.cpp:150-290` order preserved) → zone/race registration → deferred world streaming hooks at first scene load. Expansion never calls a service before `attach ok=1`; skygfx never calls an expansion function before its probe. |
| Negotiation | `abi_version` equality, `header_size >= expected`, magic; unknown caps ignored. Mismatch → `[Expansion] attach peer=skygfx ok=0 reason=abi`. |
| Fail-closed | Any peer fault (`seh_call` wrapper) is caught at the boundary; the service is marked dead for the session; feature falls back to standalone default. |
| Per-ASI init | Every module's install is idempotent, SEH-fenced, receipt-emitting, no per-frame work; `Shutdown()` must call `UninstallAll()` (fixes `CHANGELOG.md:85-86`). |
| `legacyFaithful` | `host.legacy_faithful()` → expansion `Enable` effective 0, `[Expansion] legacy_faithful=1`; same effect if skygfx absent and `[Expansion] LegacyFaithful=1`. |
| Hook arbitration | `hook_claim(va, owner)` is the additions to `HookManager::Add` (`hookmgr.h:124-130`): refuse if any peer or skygfx owns the VA; expansion's `AnchorInfo.expectedBytes` gets filled from `host.verify_site` (fixes `CHANGELOG.md:87-88` "co-load detection off"). |

## 5. `src/race/*` + `src/world/*`: wrap first, move second

Current home: compiled into `skygfx.vcxproj`; installed from `src/core/main_hooks.cpp:457` (`WorldZones_LoadFromConfig`), `:464` (`WorldAssets_LoadFromConfig`), `:471` (`Race_InstallHooks`); public headers `src/world/world_zones.h` (bounds, ID band `19900-19999`, `:13-47`), `world_assets.h:13-24`, `race/race_hooks.h:9-26`.

| Artifact | Where it lives | When |
|---|---|---|
| `race_data/state/core/checkpoints/markers/route/hud/modes/progress/gate/hooks`, `world_assets/world_zones/world_stream/world_hooks` | **Stays compiled in skygfx until X5**; wrapped by a C shim (`SaExpansion` gets pointers from skygfx host export `expand_race_api`/`expand_world_api`, X2) | X2–X4 |
| Same TUs | **Moved** to `sa_expansion/src/race` + `sa_expansion/src/world`; deleted from `skygfx.vcxproj`; `main_hooks.cpp:457,464,471` calls removed; the 16 keys (`mcla §8.2 :339`) stay in `skygfx.ini` and are read by expansion through `HostApi.config_get_int` (single writer unchanged: skygfx menu) | X5 |
| Plan D3 "standalone module" (`mcla :518`) | **Preserved in spirit**: standalone module = no `main.scm` edit, data-driven; the module now lives in its own ASI rather than skygfx — recommended lock confirmed by this plan | X5 |
| Menu/UI rows (`Race & World`, `mcla §8.3`) | **Stay in skygfx** (menu registry is a host authority, `game-mode-dll-architecture.md:94`); expansion exposes `race_status()`/`world_status()` for row state | never moves |
| `race_packs/`, `asset_packs/`, `race_zones/` data | Stay loose in the **game dir**; expansion reads `raceDataDir`/`worldDataDir` from bridged keys | X5 |
| Tuning hooks/data (`sa_tuning`) | Already tuned to `sa_tuning.ini` / `tuning.dat`; become expansion `[Tuning]`/`[Wheels]`/`[PnS]` sections (§6) | X4 |

Reject the alternative "keep everything in skygfx" (defeats the third-ASI requirement and makes expansion's map unusable without the render host). **Single-writer hand-off**: X2 adds a tiny skygfx export surface (`src/*`, new file `src/core/expansion_export.cpp`, single-writer X2); X5 is its own lane that takes the `skygfx.vcxproj` + `main_hooks.cpp` + `skygfx.h`/`main_config.cpp` locks (serial with the W10/R04/R20 queue).

## 6. Incorporating `sa_tuning_overhaul` (the MCLA tuning/wheels/engine module)

License/provenance: the project has **no LICENSE file** [V: tree has CREDITS.md, no LICENSE]; it is the operator's own tree (`E:\dev(dave)\projects\sa_tuning_overhaul`). Vendor it under `sa_expansion/vendor/sa_tuning/` with a `PROVENANCE.md` (source path, date, SHA-256 manifest) and an explicit licence line chosen at X3 (`[OPEN]` O-5).

| tuning module (source) | Role after X4 | Host lane |
|---|---|---|
| `src/core/{main,hookmgr,thunk,config,version,plugin}` (`hookmgr.h:111-197`: `kMaxHooks=128`, priorities P0–P3, undo log, `AnchorInfo`) | Boot order (`main.cpp:150-290`) preserved; `HookManager` becomes expansion's hook layer behind the broker | X4 |
| `src/hooks/registry.cpp:104-238` HK-01..13 (+ `HK-02` owns 0x49AD50 + 0x49BF70) | Address ledger; must not collide with skygfx table (`SKYGFX_CAPABILITIES.md:155-181`). Every HK VA is distinct (`0x44C800, 0x49AD50, 0x49BF70, 0x6E3290, 0x6DFA20, 0x6D3510, 0x6DF930, 0x6D3300, 0x6E3400, 0x447E40, 0x563220, 0x6D6A40, 0x4C8500, 0x580BD0`) — no overlap with the skygfx table [V] | X4 |
| `src/engine/{upgrade_slots,wheel_scale_shadow,vehicle_detail,wheel_render,upgrade_bounds,material_restore,handling_instance,alpha_guard,damage_slots}` | D-lane amendments inside expansion; `wheel_render.h:1-12` documents the `wheels_extender` crash lesson (`RpAtomicSetGeometry` inside `RenderWheelAtomicCB` 0x7323C0) — keep the callback pure-draw; `material_restore.h:5-22` overflow chain into `ms_upgradeWheels`; `alpha_guard.h:10-33` 20-entry alpha list | X4 |
| `src/wheels/carrier.{h,cpp}` (2004 LOC) — 3-layer MODEL/CATALOG/INSTANCE carrier (`carrier.h:1-22`) | Canonical wheel carrier; also the wheels-extender peer's provider (§9) | X4/X7 |
| `src/persist/*` (`tlv.h:1-16`, wire magic TUN1, marker `A5 5A C3 3C`), `src/pns/*` (`walkin.h:1-22`), `src/shop/*`, `src/pop/*` | Keep as vendor modules; PnS/TLV open items stay tracked here | X4+ |
| `data/tuning.dat` (JSON `SATUNING` v1, fragments + `tools/assemble_tuning.py`), `data/tuning/*.json`, `MODELS\TUNE.IMG` via `Data.ImgPath` (`sa_tuning.ini:28`) | Data stays in game dir; ID ledger (§7.3) assigns a frozen range; `docs/plan/02-wheel-architecture.md:29` registers TUNE.IMG in `CStreaming::InitImageList` (0x4083C0) | X4 |
| `tools/{build,doctor,package,validate_tuning,assemble_tuning}.py` | Absorbed: `build.py` logic folded into `tools/fast_build.py --target tuning`; `validate_tuning.py`/`assemble_tuning.py` stay user-run; `package.py` → `tools/expansion/package_expansion.py` | X2/X3 |

**Migration of the hook manager + undo log.** `HookManager::Add` already refuses duplicate hooks and has `UninstallAll()` in reverse order (`hookmgr.h:124-135`). X4 wraps it: (a) `expectedBytes` populated from `HostApi.verify_site` (or the local anchor table when skygfx absent) — closes `CHANGELOG.md:87-88`; (b) `hook_claim` before write; (c) `Shutdown()` → `UninstallAll()` — closes `CHANGELOG.md:85-86`; (d) `SetAnchorLookup` stays the single prologue source. The existing `ACTIVE`/`chained` logic (`hookmgr.cpp`) is kept verbatim.

**Open items carried into X4/X8** (from `CHANGELOG.md:59-102`): `WheelLodRecord` + engine-boundary LOD lock (`docs/plan/01-wheel-lod-staging.md:75`), `TUNE.IMG` registration + frozen id ledger (`docs/plan/EXECUTION-ORDER-120.md:65`), persistence TLV A1–A17, PnS walk-in H-T3..T19, `upgrade_bounds` (D3) install, D6/D7 refusal policy, release gate signing. None is silently dropped; each gets an X8 owner.

**Co-load rule**: if `sa_tuning.asi` is present in the same game dir as `sa_expansion.asi`, expansion claims HK-01..13 first (expansion boots earlier alphabetically); `sa_tuning.asi` then sees `hook_claim` conflict and must refuse all its hooks with a `[Expansion] peer=sa_tuning conflict=abandon` receipt. Safer alternative recommended: X8 packaging ships no `sa_tuning.asi` at all (one binary + `sa_expansion.ini` + `tuning.dat` + optional `TUNE.IMG`).

## 7. MCLA world expansion architecture

### 7.1 Units
| Unit (new, `sa_expansion/src/world/`) | Responsibility |
|---|---|
| `zone_registry.*` | Reads `race_zones/<district>/zone.ini` (+ `objects.ide`/`objects.ipl` text); bounds as `world_zones.h:30-47` (8 packs/16 zones/512 zone objects → lift to 16/32/2048 with static tables only). |
| `zone_fill.*` | **Hole-fill tables** (`fill_<zone>.ini`): for every authored hole seam, rows of `{existing SA model id, pos, rot, lod-distance}` drawn from SA's own library + authored original overrides (no MCLA binary needed) so grafted districts never expose empty skirts. Deterministic order; validated by `tools/expansion/validate_zones.py`. |
| `zone_stream.*` | Request/`unrequest` model archive membership and IPL injection through SA's `CStreaming`/`CIplStore` path, only behind `SAX_CAP_WORLD_STREAM` or own verified sites; on-demand at race/mission entry, unload on exit; VA guard (`≥ 256 MiB` free guard, receipt logs delta). |
| `world_lod.*` | 3 tiers: zone LOD shells (SA `lod` GUID, IDE column), mid props, full props; distance table per zone; fade policy matched to SA's own. |
| `mcla_assets.*` | Reads **only** text manifests produced by the user-run tools; maps an asset name → a game-dir file; never embeds bytes (`mcla §7.4`, `mcla-iso-compat.md:121-124`). |
| `zone_hooks.*` | Install/verify entry for the stream/lod sites; fail-closed when data absent. |

### 7.2 Pipeline (tool side, user-run only; reuses W07/W10/W13/R26/R27)
```
user RPF/xarchive (W08 lister) -> R26 tune/localisation -> R27 remap (anchor/scale/rot)
   -> W13 convert_texture/Mesh (report-gated; one-prop rung-2 gate first)
   -> tools/expansion/build_zone.py -> race_zones/<district>/{zone.ini,objects.ide,objects.ipl,fill.ini}
   -> validate_zones.py (syntax, id band, collision stubs, seam coverage) -> copy to game dir
```
Nothing is committed to the repo; tests use synthetic fixtures (`mcla-iso-compat.md:121-124`). W07's authored district extensions + anchors (`WORLD_ZONE_ID_BAND 19900-19999`) are zone inputs unchanged.

### 7.3 Model-ID ledger (`idledger.cpp`, single writer X4)
Bands: SA own; `19900-19999` = W07 authored zone objects; **`19100-19899` = TUNE.IMG wheel/kit ids** (frozen at X4 from `tools/expansion/id_ledger.py` output against `data/tuning/slots.json`); `19000-19099` reserved. Runtime assertion: expansion refuses to load if a TUNE.IMG entry collides with an authored zone ID; receipt `[Expansion] id clash ...` (fail-closed).

### 7.4 Honest scope
Rung M3 (one cherry-picked district rendered through RW DFF) is still gated on `mcla-iso-compat.md:136-141` (ISO parser + AES TOC key decision, both OPEN). Expansion ships the **mechanism** (registry/fill/LOD/stream + ID ledger), dataships authored W07 extensions + SA-library fills; converted districts are data the user drops in.

## 8. skygfx interop — texture, material, IBL, shader

- **Extra textures/samplers**: skygfx consumes s0–s4 (`AGENTS.md` Texture Registers); s5–s7 free. Expansion asks `HostApi.texture_bind(name, tex, sampler)`; skygfx owns the bind (indices chosen by `skygfx.h` owner, X6). Without host: expansion binds through SA's own TXD/streaming only.
- **Material slots**: expansion calls `HostApi.material_register(texName, params[8], slot)`; skygfx's material table (`src/extras/texdb*` per `mcla §7.4 :268`) gains the row. **c22/c23 remain skygfx-only** via `pipeUploadPBR` (`interop-contracts.md:97-117`) — expansion never issues `SetPixelShaderConstant(22|23)`.
- **Env/IBL**: `HostApi.ibl_cube()` returns `g_iblTex` raw `IDirect3DTexture9*` (`AGENTS.md` Gotchas) for expansion-built district props; no refcount ownership crosses the boundary.
- **State discipline**: any expansion own-draw wraps itself in `state_save/state_restore` (L1–L3; `interop-contracts.md:29-42`); expansion never writes L3 directly.
- **Shader variants**: v1 = none. If ever needed, skygfx compiles (FXC SM3.0) and exposes a named variant via an explicit registration; expansion never loads CSO itself.
- **What skygfx must export** (X2, new `src/core/expansion_export.cpp` + declaration in `skygfx.h`): `SkyGfx_GetExpansionApi`, host table, `SkyGfx_VerifyHookSite`. `installDeferredHooks()` gains one probe call (lock shared with the existing W10/R04/R20 queue).

## 9. Wheels interop — one owner per site

Sites: `CVisibilityPlugins::RenderWheelAtomicCB` **0x7323C0** (`wheel_render.h:1-20`), `CAutomobile::UpdateWheelMatrix` **0x6AA290** (open verification, `wheel_render.h:15-17`), plus `SetUpgradesAfterLoad 0x6E3400` / `AddVehicleUpgrade 0x6E3290` already in HK-03/08.
Rule: expansion's broker claims 0x7323C0 at boot (catalog = its own carrier, `carrier.h:1-22`); `wheels_extender.asi` must be a **provider** queried through `SAX_CAP_WHEEL` (`expand_wheel_api`: catalog count, get entry, current selection) or it simply isn't loaded. If a foreign ASI already patched the prologue, expansion refuses (`reason=foreign_owner`), wheels fall back to vanilla SA rendering; the tuned wheel size still applies through the existing read-only shadow (`wheel_scale_shadow.h:1-22`), never through a stolen callback. New rim models require `TUNE.IMG` in the ID ledger (§7.3) + `WHEEL_SELECT` cap.

## 10. Config / INI ownership

| File | Owner | Notes |
|---|---|---|
| `skygfx.ini` (`[SkyGfx]`, 16 race/world keys from `mcla §8.2 :339` + everything today) | skygfx menu/config | Still single-writer; expansion reads values through `HostApi.config_get_int`; `legacyFaithful` gates all |
| `sa_expansion.ini` (`[Expansion] Enable, LegacyFaithful; [Tuning] Enabled, StatScale; [Handling] Enabled, ApplyToTraffic; [Upgrades] Enabled, VisualUpgradesAffectPerformance; [Wheels] Enabled, LOD; [PnS] Enabled; [Map] Enable, ZoneEnable, FillEnable; [Load] legacy keys`) | expansion | **read-only** (mirrors tuning `config.h:1-7`); template copied by deploy only if absent; add `ADD_IF_MISSING` inside expansion's own reader (not skygfx) |
| `sa_tuning.ini` (old `sa_tuning.ini:9-53` sections) | expansion (import, read-only) | X4: if `sa_expansion.ini` absent and `sa_tuning.ini` present, read it and log `[Expansion] config import src=sa_tuning.ini ok=1`; never rewritten |
| `tuning.dat` (JSON; `Data.TuningDat`) | expansion `[Data]` | versioned, validated by `tools/validate_tuning.py` at build/ship time |

Key rule: **no key written by two writers.** skygfx keeps `legacyFaithful` and its INI write path; expansion never writes `skygfx.ini`. Menu rows for expansion features stay in skygfx's menu (R23-R25 owner), calling back via the bus.

## 11. Receipts — `[Expansion]` family (one-shot, change-only, throttled)

```
[Expansion] init version=%s abi=%u caps=0x%X ok=%d reason=%s
[Expansion] attach peer=skygfx ok=%d abi=%u caps=0x%X reason=%s
[Expansion] attach peer=wheels ok=%d reason=%s
[Expansion] config load path=%s ok=%d keys=%d import=%s
[Expansion] hook name=%s va=0x%08X ok=%d reason=%s       (one line per hook; reason: foreign_owner|drift|p3|anchor_missing)
[Expansion] id clash id=%d owner=%s ok=0
[Expansion] zone load id=%s objs=%d lod=%d fills=%d va_delta=%d ok=%d
[Expansion] zone unload id=%s
[Expansion] race data load races=%d routes=%d ok=%d      (existing [Race] lines stay as-is when module runs)
[Expansion] tune carrier bind veh=%u wheel=%d stages=%d model=%s
[Expansion] fault where=%s                                (failure-only, SEH boundary)
[Expansion] legacy_faithful=1                             (forces everything off)
```

## 12. Hardening, release, rollback

- **Hardening (every X-lane):** SEH on every hook body and file read; null guards on `CVehicle`/`RpAtomic`/`RwFrame`; SEH-fenced `RenderWheelAtomicCB`; bounded tables (no per-frame heap, `Carrier` fixed caps); no D3D9 writes outside `state_save/restore`; no writes inside draw; `malloc` only at init; 32-bit VA budget with `zone_stream` guard; idempotent install; single uninstall path `UninstallAll()` (SEH) from a delayed-detach thread (never inside `DllMain` lock).
- **Release (X8):** package `skygfx.asi` + `skygfx.ini` + `sa_expansion.asi` + `sa_expansion.ini` + `tuning.dat` + optional `MODELS\TUNE.IMG`; `wheels_extender.asi` optional external; `release.json` with SHA-256 of each; install = copy to game root; uninstall = delete the files (`CHANGELOG.md:110-111` convention).
- **Rollback ladder:** (1) `sa_expansion.ini [Expansion] Enable=0` → hooks not installed, zero work; (2) remove `sa_expansion.asi` → skygfx standalone, base SA; (3) `skygfx.ini [SkyGfx] legacyFaithful=1` → host forces expansion inert + all expansion features off; (4) delete zone/pack folders → registry sees absent → base SA; (5) rebuild from the pinned `vendor/sa_tuning` commit (`git checkout`). No hot unload in v1 (tuning's documented limitation).

## 13. Phased lanes X0–X8 (bind to the mcla plan's P0–P6; X2–X4 may run parallel to W/R lanes)

| ID | Scope | Files (write lock) | Deps | Validation |
|---|---|---|---|---|
| **X0** | This plan + `shared/expansion_api.h` spec (ABI v1, caps, peer matrix, string table of the 16 bridged keys) | this file, `shared/expansion_api.h` (doc-then-header) | — | review; header compiles in a C test TU; static_assert sizes |
| **X1** | skygfx export surface: `SkyGfx_GetExpansionApi`, host table, `SkyGfx_VerifyHookSite`, `installDeferredHooks` probe, `legacyFaithful` forwarding | `src/core/expansion_export.*` (new), `src/skygfx.h`, `src/core/main_hooks.cpp` (serial via existing queue) | X0 | `--fastest`; skygfx alone still boots (no `[Expansion] attach`); no behaviour change with expansion absent |
| **X2** | `sa_expansion/` scaffold + `sa_expansion.vcxproj` + `tools/fast_build.py --target` + deploy + linkage (`link.cpp`) + `sa_expansion.ini` template | `sa_expansion/**`, `tools/fast_build.py`, `shared/expansion_api.h` | X0, X1 | `--target expansion` and `--target all` green; ASI stat; `[Expansion] init`/`attach absent`; absent-peer boot |
| **X3** | Vendor `sa_tuning_overhaul`: SHA manifest, provenance, compile as static object set inside `sa_expansion`; fold `tools/build.py` logic | `sa_expansion/vendor/sa_tuning/**`, `sa_expansion/build/sa_expansion.vcxproj` | X2 | module compiles inside expansion; `--target tuning` still works; no LARecomp/CodeX code |
| **X4** | Tuning binding: broker over `HookManager` (verify, claim, undo → `UninstallAll` in `Shutdown`), HK-01..13 installed, `tuning.dat` load, ID ledger, TUNE.IMG, co-load refusal of `sa_tuning.asi`, `wheels` carrier enabled | `sa_expansion/src/expansion/{broker,idledger,config}.*`, `vendor/sa_tuning/src/**` | X3, X1 (verify) | `[Expansion] hook ... ok=1` ×14; no skygfx address overlap; absent data boot; `[Expansion] id clash` negative test |
| **X5** | Move `src/race/*` + `src/world/*` from skygfx to `sa_expansion/src/...`; remove `main_hooks.cpp:457,464,471` calls; keys bridged; delete the skygfx shim | `sa_expansion/src/race/**`, `sa_expansion/src/world/**`, `src/core/main_hooks.cpp`, `build/skygfx.vcxproj(.filters)` | X2, X4 | `--target all`; `[Race]`/`[World]` receipts unchanged in `skygfx_dbg.log`; skygfx-only build still green (module simply absent) |
| **X6** | World expansion: `zone_registry`, `zone_fill`, `zone_stream`, `world_lod`, `mcla_assets`, `zone_hooks`, `validate_zones.py`; W07/W10 data wired; reuse W13/R26/R27 output formats | `sa_expansion/src/world/{zone_registry,zone_fill,zone_stream,world_lod,mcla_assets,zone_hooks}.*`, `tools/expansion/validate_zones.py` | X5, W07/W10/W13/R26/R27 data | `[Expansion] zone load/unload`; VA delta logged; absent-zone boot; fill table accepted by validator |
| **X7** | skygfx visual interop (`texture_bind`, `material_register`, `ibl_cube`, samplers s5–s7) + wheels peer capabilities (`SAX_CAP_WHEEL`, foreign-owner refusal at 0x7323C0) | `sa_expansion/src/expansion/link.cpp`, `src/core/expansion_export.cpp` (skygfx callbacks) | X4, X6, X1 | `[Expansion] attach ok=1 caps=0x...`; wheel owner receipts; render-state audit (`state_txn`); absent skygfx → standalone fallback |
| **X8** | Hardening, negative/soak matrix, packaging, release + rollback drill, close carried open items (`WheelLodRecord`, TLV, PnS, TUNE.IMG, upgrade_bounds) | `tools/expansion/package_expansion.py`, docs, `vendor/sa_tuning/**` | X1–X7 | 3-ASI matrix (4 combos × on/off) boots; zero `[Expansion] fault`; clean `tasklist`; ASI stats recorded |

## 14. Single-writer locks

| File(s) | Owner |
|---|---|
| `shared/expansion_api.h` | X0 → X1 only; bump `SAX_ABI_VERSION` for breaking changes |
| `sa_expansion/**` | X2 scaffold, then X3 (vendor), X4 (expansion core), X5 (race/world), X6 (new world TUs) — disjoint paths, serial hand-off on `link.*`/`broker.*` |
| `sa_expansion/vendor/sa_tuning/**` | X3 only until X4 hand-off; upstream copy frozen by SHA |
| `tools/fast_build.py` | X2 (add `--target`); subsequent targets added by owner only |
| `src/core/main_hooks.cpp` | X1 probe, then X5 removal (queued behind W10/R04/R20 in `mcla §11`) |
| `src/skygfx.h`, `src/core/main_config.cpp`, `build/skygfx.vcxproj(.filters)` | X1/X5 only; existing R02/R03 locks stay authoritative |
| `src/core/menu_*` | untouched by X-lanes; expansion exposes status only |
| `race_zones/`, `asset_packs/`, `tuning.dat`, `MODELS\TUNE.IMG` | user-local data under expansion/game dir; repo contains templates only |

## 15. Dependency graph

```
X0 ──► X1 ──► X2 ──► X3 ──► X4 ──┬──► X5 ──► X6 ─┐
                │                 │               ├──► X7 ──► X8
                └─(shim/keys)─────┴───────────────┘
External inputs: W07/W10 (zone data) ─► X6   W13/R26/R27 (tools) ─► X6
                 mcla mcla-plan P0..P6 (W/R lanes) feed X5, X6
(wheels_extender.asi external: detected, never built; X7 rules only)
```

## 16. Open decisions

| # | Decision | Recommendation | Status |
|---|---|---|---|
| O-1 | `sa_expansion/` top-level vs `src/expansion/` | **Top-level `sa_expansion/`** (independent target, no skygfx lock) | recommend lock |
| O-2 | Vendor copy vs submodule | **Pinned copy** (`vendor/sa_tuning/`, SHA manifest) — one repo, buildable without upstream | recommend lock |
| O-3 | Move `src/race` + `src/world` at X5 vs keep in skygfx | **Move at X5**; wrap 1:1 in X2–X4; plan D3 standalone confirmed | recommend lock |
| O-4 | Tuning ASI co-load policy | **Retire `sa_tuning.asi`** in shipments; expansion claims HK sites first; release does not ship two hooking ASIs | recommend lock (X8) |
| O-5 | Licence line for the vendored tuning tree | Operator supplies (tree has no LICENSE today); defaults to "same as skygfx_plus" | OPEN |
| O-6 | Model-ID bands | **19100–19899 TUNE.IMG, 19900–19999 W07 zones**, 19000–19099 reserved | recommend lock (X4) |
| O-7 | Sampler indices for expansion | **s5–s7** via skygfx `texture_bind`, skygfx owns allocation | recommend lock (X7) |
| O-8 | Wheels extender relationship | **Provider-only or absent**; expansion owns 0x7323C0 | OPEN (operator; depends on which extender build exists) |
| O-9 | Shader variants in v1 | **None**; only via skygfx CSO build if ever | recommend lock |
| O-10 | Where `legacyFaithful` lives when skygfx absent | `[Expansion] LegacyFaithful=0` fallback; follows skygfx when attached | recommend lock |
| O-11 | District import go/no-go (M3) | unchanged: gated on `mcla-iso-compat.md:136-141`; expansion ships mechanism + authored data | OPEN (W08) |
| O-12 | `wheels` LOD/carrier: keep 3-layer carrier as canonical vs wheels-extender | **keep carrier** (proven design, `carrier.h:1-22`); extender becomes a peer | recommend lock |

## 17. Acceptance (program level)

1. `--target expansion` builds and deploys `sa_expansion.asi` with no skygfx present; `--target all` builds both; existing `--fastest` unchanged.
2. Each binary boots alone and in every combination; `[Expansion] attach` receipts record `ok=1/0` truthfully; missing peer never crashes, never removes a base-SA feature.
3. `legacyFaithful=1` forces expansion effects off (hooks not installed, receipts zero) while skygfx stays stable.
4. HK-01..13 are installed with verified prologues + undo log + `UninstallAll()`; the skygfx address table shows zero overlap; a foreign-patched site is refused with a receipt.
5. `tuning.dat` loads; ID ledger has no clash; `TUNE.IMG` absence is WARN and never a failure.
6. Zones load/unload with fill tables and LOD, VA delta logged, absent zone data → base SA.
7. No binary game assets in the repo; `tools/` stay user-run; no LARecomp/CodeX code; provenance manifest for the vendored tree.
8. Docs/config counts, receipts and O-1..O-12 reconciled in X8; every lane report cites `file:line` and states runtime status.

---
Fix type: docs | Duration: 2026-12-25T19:58:00Z-2026-12-25T20:06:30Z | Files: docs/plans/sa-expansion-asi-plan.md
