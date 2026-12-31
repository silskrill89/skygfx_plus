# Game Mode DLL Architecture (SkyGFX+ host, SA remaster core)

Status: docs-only design. Lane: `MODE-DLL` (doc-writer). Write scope: this file only; no source, INI, build, resource, or runtime edit.
Snapshot: 2026-12-25 UTC. Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`).

Inputs read (evidence anchors):
- `docs/plans/mcla-sa-definitive-edition-plan.md` §8 (architecture, `:296-384`), §9–§10 (phase/manifest context, `:385-448`), §11 (single-writer locks, `:449-471`), §15 (lock addendum, `:532-538`) [V].
- `docs/reports/interop-contracts.md` §0–§4 (state/ownership doctrine, `:25-49`, `:340-419`) [V].
- `docs/reports/rusty-mcla-scaffold-analysis.md` — **ABSENT** in `docs/reports/` at read time (2026-12-25); no Rusty-MCLA facts inferred beyond the user directive [V: absence].
- P1 RAGE reference top-level dirs listed read-only (proprietary Rockstar/Take-Two, study/reimplement only, never copy code): `BuildEmAll.bat`, `DeepClean.bat`, `Directory.Build.props`, `extra/`, `game/`, `objects/`, `projgen/`, `projgen.config`, `rage/`, `setenv.bat`, `tools/` under `C:\Users\aaaaaaaaa\Downloads\P1\gta5\src\dev_ng\` [V: ls].

## 0. User directive (verbatim, @3769@, binding)

> "there is existing project where we did this with burnout takedown basically make all the other games modes as dlls so they basically host the functions of the systems and can cross talk between games and when present with skygfx in san andreas they give gta v functionality where applies, we using rage source code as scaffold to reimplement everything from that project and takedown into the format we outlined we are remastering the game systems at a time and expanding it whilst preserving the original story 100%."

## 1. Doctrine

| Rule | Meaning |
|---|---|
| Core host | `skygfx.asi` = SA remaster core (render hooks, state authority, settings/menu, asset/race/world loaders). It owns the RW 3.6/D3D9 hook boundary and the contracts in `docs/reports/interop-contracts.md` (`:25-49`, L1/L2/L3 + single-writer). |
| Mode modules | `modes\` (game dir) holds optional per-game mode DLLs (e.g. `mode_gtav.dll`, `mode_gtaiv.dll`, `mode_mcla.dll`, `mode_takedown.dll`). Each hosts *system providers* (weather/sky model, traffic, vehicle physics/features, UI/menu skin, postfx stack, race/world content, audio). |
| Cross-talk | Modes talk only through the host bus (services + events + typed provider queries). No direct mode-to-mode symbol imports; host mediates capability queries and arbitration. |
| Additive presence | When present alongside skygfx in SA, a mode provides its game's functionality where it applies. Absent mode = current/default SA/skygfx behaviour (fail-closed fallback). |
| Story 100% preserved | No SCM/mission conflicts, no mission relocation/blocking, additive-only hooks with restore, `legacyFaithful=1` forces mode effects off (same gate pattern as `main_config.cpp:967-1035` cited by mcla plan `:362`). |
| SA/RW boundary | RW 3.6 is baked into `gta_sa.exe` (WRAPPER/EAXJMP) — modes never replace RW; they register providers/hooks through host services only (`AGENTS.md` Gotchas). |

## 2. ABI / contract proposal (C boundary)

**No C++ across DLL boundary.** POD/C structs, C-linkage functions, fixed-width integers, explicit sizes/versions. No exceptions/RTTI/`std::string`/`new` crossing the boundary.

```c
// illustrative, not shipped code
typedef struct ModeApiHeader {
  uint32_t abi_magic;        // 'SGMD'
  uint16_t abi_version;      // breaking = bump; minor in flags
  uint16_t header_size;      // caller checks >= expected
  uint32_t mode_id;          // 'GTAV','GIV ','MCLA','TKDN',...
  uint32_t mode_version;
  uint32_t capability_mask;  // bitmask (see table)
  uint32_t provider_count;
  const ModeProviderDesc* providers; // name, kind, priority, vtable ptr
} ModeApiHeader;

typedef struct HostServices {
  uint32_t abi_version; uint32_t size;
  void (*log_receipt)(const char* tag, const char* fmt, ...); // throttled by host
  int  (*config_get_int)(const char* key, int def);
  int  (*config_get_float)(const char* key, float def, float* out);
  void*(*resolve_addr)(uint32_t sa_addr, const uint8_t* expect, uint32_t expect_len); // byte-verify
  int  (*hook_install)(const HookRequest*, HookHandle*); // host owns install/rollback
  int  (*state_save)(StateSlot*, uint32_t mask);
  int  (*state_restore)(const StateSlot*); // SEH-fenced
  int  (*register_provider)(const ModeProviderDesc*);
  const void* (*query_provider)(uint32_t kind, uint32_t min_abi); // arbitration result
  int  (*seh_call)(void (*fn)(void*), void* ctx); // SEH-safe call helper
} HostServices;
```

| Contract point | Rule |
|---|---|
| Versioning | `abi_magic` + `abi_version` + `header_size` + per-provider `vtable_size` checked before any call. Mismatch => fail-closed skip. |
| Capability bitmask | Bits per system: `WEATHER_SKY`, `CLOUDS`, `POSTFX`, `VEHICLE_PHYS`, `VEHICLE_FEAT`, `TRAFFIC`, `UI_SKIN`, `RACE`, `WORLD_CONTENT`, `AUDIO`, `CAMERA`, `PED_TASK` (extensible; unknown bits ignored by older host). |
| Provider descriptor | `{kind, name, priority, abi, init, shutdown, tick, on_event, vtable}`. Host copies descriptor; DLL owns no host pointers after shutdown. |
| Lifecycle | `Mode_GetApi(host)->init(host)` on load; `tick(dt)` from host frame hook (budgeted); `shutdown()` on unload/exit/reset. All callbacks SEH-fenced by host wrapper. |
| Hook-point registration | Modes request hook points by named site/capability; host performs byte-verify install (interop doctrine `:55-56`), owns rollback, emits `[Mode]` receipt. Modes never raw-patch addresses. |
| State save/restore | Uses host `state_save/state_restore` / `StateTxn`-style discipline (interop `:53-96`); no direct D3D9 state writes except through host-owned path. |
| Deterministic load order | Lexicographic filename + explicit `loadOrder` in manifest; tie => core default. Load map logged once. |
| Arbitration | For one provider kind, highest `priority` wins; conflict logged `[Mode] arbitrate kind=... winner=... losers=...`. Core fallback provider always exists. |
| Fail-closed loading | Missing/corrupt/ABI mismatch/wrong arch/init exception => receipt + skip, game continues. No modal crash. |
| Receipts | `[Mode] load name=%s abi=%u caps=0x%X ok=%d reason=%s`, `[Mode] provider reg kind=%s pri=%d`, `[Mode] skip ...`, `[Mode] unload ...` (one-shot/throttled). |
| Hot-reload (dev) | Dev-only: disable mode, quiesce ticks, `shutdown`, `FreeLibrary`, copy-swap, reload. Off by default; never during hook install/render callback; blocked in release builds/config. |
| legacyFaithful | Host forces mode provider dispatch to core defaults when `legacyFaithful=1`; modes may stay loaded but must be inert (config gate). |
| Security/search | Load only from `<game>\modes\` (or explicit allowlisted path); no CWD/DLL search-path abuse; reject unsigned? [OPEN]; 32-bit (x86) only. |

## 3. Roster + initial scope

| Mode DLL | Intended providers (where applies) | Initial scope | Status |
|---|---|---|---|
| `mode_gtav.dll` | sky/weather, volumetric clouds, postfx grading, vehicle handling/features (traction/ABS-lite feel), camera feel, traffic flavour, phone/UI skin hooks | **P2+ candidate (limited):** weather/sky + postfx profile provider first; vehicle features only via verified hook points. No V physics engine port. | Placeholder / selective candidate |
| `mode_gtaiv.dll` | atmosphere/grade, timecyc feel, ped/task flavour, shadows/contact, vehicle deformation-feel hooks | **P3+ placeholder:** atmosphere/grade provider only after measurement; no RAGE task/physics embed. | Placeholder |
| `mode_mcla.dll` | districts, races, checkpoint/rubberband AI, vehicle classes, HUD race layer, world content packs | **First functional candidate (content/system split):** wraps mcla plan `src/race/*` + `src/world/*` (mcla `:296-384`) as provider(s) once in-core MVP proven. | First candidate (post in-core MVP) |
| `mode_takedown.dll` | track conversion, racing/boost systems, crash/aftertouch-feel events | **Placeholder/R&D:** only after race/world provider contract stable; requires own clean-room reimplementation. | Placeholder |

What stays in-core for now (skygfx.asi): RW/D3D9 hook install, state contract (`interop-contracts.md`), render pipelines, postfx core, menu/settings, config/INI, asset override loader baseline (`world_assets` P1), race MVP (`src/race/*`) until stable, save/progress, receipt/log infrastructure.

## 4. Migration path (from current in-ASI modules)

| Current area [V] | P0-P2 | P3+ extraction trigger | Target |
|---|---|---|---|
| `src/render/*`, `src/core/*` hooks/state/menu/config | Stay in-core | Never extract (host authority) | `skygfx.asi` |
| `src/race/*` (`race_data/state/core/checkpoints/markers/render/route/hud/modes/hooks` per mcla `:300-319`) | Stay in-core (mcla P0-P2) | After R11/P2 wave green + stable provider interface | `mode_mcla.dll` (race provider) or in-core with provider shim |
| `src/race/*` P3 (opponents/ai/rubberband/series/rewards/progress/gate) | In-core P3 | After R22/P3 gate+cleanup green | `mode_mcla.dll` |
| `src/world/*` (`world_assets/zones/stream/hooks/render`, mcla `:323-333`) | Stay in-core (mcla P1-P2) | After W11 green + zone contract stable | `mode_mcla.dll` world-content provider (or shared world provider) |
| UI/menu rows (mcla `:365-384`) | Stay in-core (R23/R24 single-writer) | Never move menu registry; modes register rows via host API later [OPEN] | `skygfx.asi` |
| GTAV/IV/Takedown features | Not present | Only as new provider DLLs behind host ABI | `modes\mode_*.dll` |

Single-writer/lock preservation (do not silently reassign): existing mcla locks remain authoritative (`mcla §11 :449-471`, including `main_hooks.cpp` W10->R04->R20 serial, `menu_*` R23->R24, `skygfx.h`+`main_config.cpp` R03, vcxproj R02). Mode-DLL work adds only addendum lanes below; it does not take those locks.

**Addendum lanes (MD1..MDn, docs/impl later; no mcla lane reassigned):**

| Lane | Scope | Locks/files (new) | Depends |
|---|---|---|---|
| MD1 | ABI header/spec doc + `ModeApiHeader`/`HostServices` C header draft (docs-first) | `docs/plans/game-mode-dll-architecture.md` (this), future `include/skygfx_mode_api.h` (new, single-writer) | this plan |
| MD2 | Host loader (`modes\` scan, verify, receipts, fail-closed) | `src/core/mode_host.*` (new), `src/core/main_hooks.cpp` (lock, one install/call) | MD1 |
| MD3 | Host services table + provider registry/arbitration + legacyFaithful gate | `src/core/mode_host.cpp` / `mode_registry.*` (new) | MD2 |
| MD4 | Minimal sample `mode_null.dll` + load/skip receipt test | `modes_src/null/*` or `tools/mode_samples/*` (new, isolated) | MD2 |
| MD5 | MCLA provider shim (in-core provider boundary, no DLL move yet) | `src/race/race_provider_shim.*` (new) + `main_hooks.cpp` lock handoff | mcla R11/W11 green, MD3 |
| MD6 | `mode_mcla.dll` extraction (optional, post-P3) | new vcxproj/module; moves only after R22 green | MD5, mcla P3 green |
| MD7 | GTAV sky/postfx provider spike (clean-room) | new DLL project + docs/report | MD3, D1 clean-room |

## 5. RAGE-source scaffold map (remaster one system at a time)

Evidence rule: top-level P1 dir exists = [P1 path]. Subsystem mapping inside `game/`/`rage/` is [INF] unless a specific subpath was inspected (not inspected in this lane). SA owner files are from this tree [V].

| System (remaster order) | SA current owner [V] | RAGE reference dir(s) [P1 path / INF] | Module/DLL owner | Story-preservation rule | Acceptance receipt |
|---|---:|---|---|---|---|
| 1. Render/state baseline | `src/render/pipeline_state.cpp`, `statecontract.cpp`, `postfx.cpp` (interop `:38-50`) | `rage/` (graphics/device), `game/` render subsystems [P1 path; INF subdirs] | in-core | No mission/render-side effects; `legacyFaithful` baseline | `[Pipeline] pipeApplyWorldBaseline` (`pipeline_state.cpp:1370`) |
| 2. Sky/weather/timecycle | `src/features/skygfx.cpp` (timecycle/weather hooks) + render sky paths | `game/` timecycle/weather; `rage/` graphics/weather [P1 path; INF] | in-core now -> `mode_gtav.dll` provider | Weather changes visual only; mission scripts still drive SA weather | `[Sky]`/weather receipt (existing); mode receipt when extracted |
| 3. PostFX/colour grading | `src/render/postfx.cpp`, `ColourFilter` (interop `:45`) | `game/` visualeffects/postfx; `rage/` graphics/postfx [P1 path; INF] | in-core (GTAV profile provider later) | No gameplay/camera logic; off under legacyFaithful | `[PostFX]` init/pass receipts [V path exists] |
| 4. Camera | SA game camera + `src/features/cam*` (if present) / hook points | `game/` camera; `rage/` camera [P1 path; INF] | in-core; mode provider optional | Mission/cutscene cameras untouched unless explicitly opted | `[Cam]` hook verify/skip receipt |
| 5. Vehicle systems/features | `src/render/vehiclePipe.cpp`, `vehicle_glass.cpp`, `src/features/vehicle*` | `game/` vehicle; `rage/` physics/vehicle [P1 path; INF] | in-core render; feature provider `mode_gtav.dll` | No handling.dat/global physics rewrite; additive only | `[Veh]`/`[TaxiGlass]` (`vehicle_glass.cpp:494`) |
| 6. Streaming/world/content | `src/world/world_assets/zones/stream/hooks` (mcla `:323-333`) | `game/` streaming/map; `rage/` streaming [P1 path; INF] | in-core now -> `mode_mcla.dll` world provider | No mission relocation; zone load/unload fail-closed | `[World] pack load` / `[World] zone load/unload` (mcla `:423,446`) |
| 7. Minimap/HUD/frontend | `src/core/menu_*`, `src/render/hud*`, race HUD planned (`race_hud.cpp`, mcla `:309`) | `game/` frontend (`CSettingsMenu`/PauseMenu [INF name]), minimap/HUD [P1 path; INF] | in-core; UI skin provider later | No mod branding; no pause/map break; SA HUD grammar | `[NativeMenu] sections=` (mcla `:438`) / `[Race]` HUD receipts |
| 8. Ped/task/AI flavour | SA-native; no `src/ped/*` owner today [V: absent] | `game/` ped/task/ai; `rage/` ai/task [P1 path; INF] | `mode_gtaiv.dll` / future (placeholder) | No mission task graph replacement; additive ambient only | `[Ped]` provider inert/skip by default |
| 9. Physics | SA-native handling/physics; no replacement module [V] | `rage/` physics; `game/` physics/vehicle [P1 path; INF] | placeholder provider only | Never globally replace SA physics; per-vehicle opt-in | `[Phys]` disabled-by-default receipt |
| 10. Audio | SA-native; no audio module in tree [V] | `game/` audio; `rage/` audio [P1 path; INF] | placeholder provider | No mission audio/stream replacement | `[Audio]` provider inert receipt |
| 11. Race systems | `src/race/*` (mcla `:300-319`) | MCLA/LARecomp concepts only (clean-room per mcla §4 `:66-83`); no RAGE race code assumed | in-core then `mode_mcla.dll` | Side-story only, unlock-gated, no main-story block (mcla §6) | `[Race] start/finish/checkpoint/gate` (mcla `:415,433`) |

## 6. Risks / open decisions

| Risk / decision | Impact | Mitigation / status |
|---|---|---|
| ABI stability (x86, struct layout, calling conv) | High | C-only, version+size+magic, `__stdcall`/`__cdecl` fixed per function, append-only structs, vtable-size checks. [OPEN] |
| Hook ownership conflicts (two modes / mode vs core) | High | Host-only hook installer, byte-verify, named hook points, arbitration, one owner per site, rollback on fail. [OPEN] |
| DLL search order / sideloading | Med-High | Load only from `modes\`, absolute paths, no `LoadLibrary` on bare names, optional hash allowlist. [OPEN] |
| Modloader coexistence (ASI loader, SilentPatch, etc.) | Med | Fail-closed, no loader patching, install-order receipts, coexistence matrix in soak. [OPEN] |
| 32-bit VA limits (2 GB) | High | No per-frame heap, static tables, on-demand zone load/unload (mcla `:294`), VA delta receipts for world/mode loads. |
| Hot-reload safety | Med | Dev-only, quiesced, no render-thread unload, disabled by default. [OPEN] |
| Testing/soak | High | Per-mode golden receipts, absent/corrupt/ABI-mismatch tests, long-run leak/orphan audit, `tasklist` clean, no new dumps. |
| GPL/clean-room boundary (Rusty-MCLA/LARecomp) | High | `rusty-mcla-scaffold-analysis.md` absent; no code copied. LARecomp clean-room rule remains (mcla D1 `:516`, `:66-83`). Rusty-MCLA/LARecomp-derived findings usable only as behaviour facts with provenance; no GPL code into this repo. [OPEN operator] |
| RAGE source is proprietary (Take-Two/R*) | Critical | P1 path used only as local reference for reimplementation; never copy code/assets/names into shipped binaries/docs beyond neutral system names; clean-room implementation notes only. |
| Cross-mode data races | Med | Host bus single-threaded dispatch contract; no mode background writes into render state; host-owned locks for shared registries. [OPEN] |

## 7. Phased implementation MD0..MD5

| Phase | Deliverable | Validation / receipts | Files / locks | Memory/leak hardening |
|---|---|---|---|---|
| MD0 (docs) | This architecture + ABI sketch + lane map | Doc review; cites resolve to read files; no code | `docs/plans/game-mode-dll-architecture.md` only | N/A (docs) |
| MD1 (spec) | C header draft `skygfx_mode_api.h` (POD, versioned, C linkage) | Header compiles in C/C++ test TU; static_assert sizes/offsets | new `include/skygfx_mode_api.h` (single-writer) | Fixed-width types; no pointers to host-owned mutable strings |
| MD2 (host loader) | `modes\` discovery, ABI verify, load/skip/unload, receipts | `--fastest`; absent/corrupt/wrong-abi DLL => skip + game runs | `src/core/mode_host.*` (new), `main_hooks.cpp` lock (one call) | No leaked `HMODULE`; unload on fail; bounded path strings |
| MD3 (registry/bus) | Provider registry, arbitration, event/tick dispatch, legacyFaithful force-off | Receipt: register/arbitrate/tick-skip; legacyFaithful disables providers | `src/core/mode_registry.*` (new), `mode_host.cpp` | Fixed provider table cap; no per-frame alloc; SEH around callbacks |
| MD4 (sample) | `mode_null.dll` + integration test harness | Loads, receives tick, unloads clean; crash-in-init skipped | isolated sample project; no core lock except MD2 call | Proof that host survives bad DLL; no orphan handle |
| MD5 (MCLA shim) | In-core race/world exposed as provider behind host API (no DLL move) | Existing `[Race]`/`[World]` receipts unchanged; provider path logged | `src/race/race_provider_shim.*` (new); respects mcla §11 locks | No duplicate ownership; same static tables; no second alloc path |

MD6/MD7 follow only after MD5+mcla P3 green (see MD table in §4).

## 8. How to use with skygfx today

1. Install `skygfx.asi` as today (game dir). No `modes\` folder required.
2. Current behaviour is unchanged: all features are in-core; missing mode DLLs mean "use SA/skygfx defaults".
3. When mode DLLs exist (future): place only trusted `mode_*.dll` files in `<game>\modes\`; check `skygfx_dbg.log` for `[Mode] load ... ok=1/0 reason=...`.
4. Rollback: delete the mode DLL or set its config gate off; set `legacyFaithful=1` to force mode effects off while keeping core stable.
5. Dev hot-reload (future, dev builds only): disable mode in config, wait for quiesce receipt, replace DLL, re-enable; never replace while game is rendering/loading.

## 9. Evidence / limits

- Source-backed: interop-contracts doctrine/receipts (`docs/reports/interop-contracts.md :25-49, :340-419`), mcla plan architecture/locks/phases (`docs/plans/mcla-sa-definitive-edition-plan.md :296-538`), P1 top-level dir listing (this lane).
- Not verified: no runtime test, no build, no ABI prototype compiled, no RAGE subdirectory inspection beyond top-level names, no Rusty-MCLA report present.
- Inferred [INF]: RAGE subsystem-to-subdir mapping inside `game/`/`rage/`; provider granularity; hot-reload feasibility details.

---
Fix type: docs | Duration: 2026-12-25T18:48:00Z-2026-12-25T18:53:06Z | Files: docs/plans/game-mode-dll-architecture.md
