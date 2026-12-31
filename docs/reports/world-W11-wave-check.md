# World W11 — P2 wave check (zones / race core / world_assets wire / series data)

**Lane:** W11 (P2, plan `docs/plans/mcla-sa-definitive-edition-plan.md` §9 P2, §12 acceptance; folded with R11 static checks).
**Write scope:** `docs/reports/world-W11-wave-check.md` only — read-only otherwise; no code, data, INI, build or asset edits.
**Snapshot (UTC):** 2026-12-25T19:15:38Z → 2026-12-25T19:15:58Z. Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
**Inputs audited (read-only):** `docs/reports/world-W10-zones.md`, `race-R04-core-hooks.md`, `world-W09-wave-check.md`, `race-R18-series-entries.md`, `race-R02b-world-assets-wire.md`; `src/core/main_hooks.cpp`, `src/world/world_zones.*`, `src/world/world_assets.*`, `src/race/race_core.*`, `race_state.*`, `race_hooks.*`, `src/skygfx.h`/`src/core/main_config.cpp` (gates), `build/skygfx.vcxproj`/`.filters`, `build/obj/Release/*.obj`, deployed ASI, `asset_packs/base/world/route_anchors.ini`, `race_packs/base/*`, `skygfx_dbg.log`, game-dir `skygfx.ini`.

## 1. Verdict

**PASS (static) with 3 conditions** — all four P2 lanes are build-wired, compiled, linked into the deployed ASI, installed in the documented order with fail-closed gates, and their data consumers match the shipped packs. No FAIL in wiring, install order, receipts-in-code, data consistency or hardening.

Conditions carried forward (all runtime/out-of-scope, none in W11's write scope):
1. **No post-build boot yet.** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` mtime is 17:38:35Z, **before** the R04 ASI (19:14:04Z); the log contains only pre-W10 lines (`InjectDelayedPatches entered`, `[LegacyFaithful] enabled=0`). Zero `[World]`/`[Race]` receipts observed at runtime; expectations are in §4.
2. **Game dir has neither `asset_packs\` nor `race\`** and `skygfx.ini` has none of the new keys (only `legacyFaithful = 0` at `:180`) → every gate defaults off. Enabled-path receipts require copying `asset_packs/base` + `race_packs/base` into the game dir (deploy/data-copy decision remains `[OPEN]`, plan §340).
3. **No detach release** — `WorldZones_Release()`, `WorldAssets_Release()`, `Race_Shutdown()` are not called from `main.cpp` `DLL_PROCESS_DETACH` (`src/core/main.cpp:824`); stores are static `.bss` POD, OS-reclaimed.

## 2. Audit table (item | verdict | evidence)

| # | Item | Verdict | Evidence |
|---|---|---|---|
| 1.1 | vcxproj/filters include `world_assets`, `world_zones`, `race_data`, `race_core/state/hooks` (+headers) | **PASS** | `build/skygfx.vcxproj:186-192` (ClInclude: race_data, race_internal, race_state, race_core, race_hooks, world_assets, world_zones), `:314-319` (ClCompile: race_data, race_state, race_core, race_hooks, world_assets, world_zones); `build/skygfx.vcxproj.filters:33-51,65-80` under `src`; include dirs `..\src\race;..\src\world` in all configs (`:63,75,100,109`). All paths exist in `src/race/`, `src/world/`. |
| 1.2 | Objects exist, newer than sources; ASI bytes/mtime | **PASS** | `build/obj/Release/`: `main_hooks.obj` 221,614 B 19:14:02, `world_zones.obj` 143,866 B 19:14:02 (src 19:09:49), `race_core.obj` 57,386 B 19:14:02, `race_state.obj` 76,760 B 19:14:02, `race_hooks.obj` 50,926 B 19:14:02, `world_assets.obj` 164,131 B 19:08:21 (src 19:02:25), `race_data.obj` 166,480 B 19:06:31 (src 19:06:00). `E:\games\gtasa_skygfx_plus\skygfx.asi` **3,188,736 B**, mtime **2026-12-25 19:14:04Z** (+56,320 B over R02b's 3,128,320 B). |
| 1.3 | `alternatename` stub harmless; real symbol linked; no duplicate symbol | **PASS** | `world_zones.obj` **defines** `?WorldZones_LoadFromConfig@@YAHPBUConfig@@PBD@Z`; `main_hooks.obj` carries an **undefined** reference plus `?WorldZones_LoadFromConfig@@YAHPBUConfig@@PBD@Z=_WzNotLinked_WorldZones_LoadFromConfig` and `_WzNotLinked_WorldZones_LoadFromConfig` (obj symbol scan). `main_hooks.cpp:16-25` = stub + directive; `:457` = single call. Link is green (ASI 19:14:04Z); deployed ASI contains real `[World] zone load pack=%s count=%d ok=%d` and `[World] zone skip pack=%s reason=%s` and **0** occurrences of `not_linked` / `WorldZonesNotLinked` → stub was dead-stripped; alternatename applies only when undefined. No duplicate-definition risk. |
| 2.1 | Install order in `InjectDelayedPatches()` | **PASS** | `src/core/main_hooks.cpp:404-410` `findInis`/`readIni` → `:450` `installDeferredHooks()` → `:457` `WorldZones_LoadFromConfig(config, asipath)` → `:463-464` `if(config != NULL) WorldAssets_LoadFromConfig(config, asipath)` → `:470-471` `if(config != NULL) Race_InstallHooks()` → `:473` `installLCMV2Hooks()`. Includes `:6-8` (`world_zones.h`, `world_assets.h`, `race_hooks.h`). Matches R04 report §2. |
| 2.2 | Config gates default 0; `legacyFaithful` off; clamps; fresh-INI writes | **PASS** | Defaults: `main_config.cpp:1129-1131` (`raceEnable=0`, `worldAssetPackEnable=0`, `worldZoneEnable=0`); parse defaults `:2540`, `:2558-2559`; clamps `:209-210`, `:231-234`; INI writer `:2913-2914`, `:2930-2935`, `:3012`; `legacyFaithful` default 0 `:2500-2502`, writer `:2903-2904`; game-dir `skygfx.ini:180` `legacyFaithful = 0`. Loader-side gates: `world_zones.cpp:1130` (`worldZoneEnable != 0 && legacyFaithful == 0`), `world_assets.cpp:1422` (same for `worldAssetPackEnable`), `race_hooks.cpp:31` and `race_state.cpp:147` (`raceEnable == 0 || legacyFaithful != 0`). |
| 2.3 | Fail-closed on NULL / disabled / absent / fault | **PASS** | `world_zones.cpp:1114-1138` (NULL cfg → disabled receipt + 0; disabled → zero reads before `WorldZones_Load`; path re-validated inside loader), `world_assets.cpp:1407-1443` (NULL/disabled before any path build; `LoadEx` `__try/__except` fail-closed `io_error`), `race_hooks.cpp:24-39` + `race_state.cpp:86-161` (NULL/disabled zero reads; outer `__try/__except` around `RaceData_LoadAll`, fault → `FAILED` + `seh_fault`). |
| 3.1 | `world_assets` call site present; `[World] pack load` reachable; template in ASI | **PASS (code)** | Call `main_hooks.cpp:464`; receipt format `world_assets.cpp:107-115`; ASI contains `[World] pack load pack=%s ver=%s schema=%d files=%d` + `pack skip` / `pack conflict` / `pack warn` templates. Runtime reachable once a boot runs the 19:14Z ASI. |
| 3.2 | `world_zones` receipt `[World] zone load pack=... count=...`; template in ASI | **PASS (code)** | `world_zones.cpp:91-104` formats; ASI contains `[World] zone load pack=%s count=%d ok=%d`, `zone skip pack=%s reason=%s`, `zone skip pack=%s file=%s reason=%s`. Expected with base pack + `worldZoneEnable=1`: `pack=base count=15 ok=1` (5 zones + 10 anchors, §4). |
| 3.3 | `[Race] data load races=...` and hooks-installed receipts; template in ASI | **PASS (code)** | ASI contains `[Race] data load races=%d routes=%d ok=%d bad=%d`, `[Race] data skip file=<root> reason=disabled`, `[Race] hooks installed ok=%d skipped=%d`, `[Race] hook skip site=all reason=disabled`, `[Race] hook skip site=frame_tick reason=unverified`. `race_hooks.cpp:31-55` emits installed/skip receipts; `race_state.cpp:135-162` emits data skip/load path. `[Race] start`/`finish`/`abort`/`state unload` are **absent** from the ASI (0 hits) — dead-stripped, consistent with R04 §5.4 (no caller until R06+). |
| 4.1 | W10 parser vs `asset_packs/base/world` route anchors/zone data | **PASS** | `asset_packs/base/world/route_anchors.ini`: `[zone.*]` 5 blocks (`:9,22,35,48,61`), `[anchor.*]` 10 blocks (`:74…173`), 15 entries total — matches W10 harness result (`pack=base count=15 ok=1`, W10 §6.3) and W09 §3.2. Discovery `<gameDir>\<worldDataDir>\<pack>\world\*.ini` with `worldDataDir="asset_packs"` (default, `main_config.cpp:242`) reads only `<pack>\world\`, and `manifest.ini` sections are ignored by schema (W10 §1). W10 53-check harness reported 0 failures (W10 §6.3). |
| 4.2 | R18 `series.ini` resolves; race/route counts | **PASS (static)** | `race_packs/base/series.ini` has 7 blocks: `ls_club` (`:4`), `sf_club` (`:13`), `airport_club` (`:22`), `stadium_club` (`:31`), `offroad_club` (`:40`), `freeway_club` (`:49`), `four_cities_championship` (`:58`); `race_packs/base/races/*.race` 27, `routes/*.route` 27; `classes.ini` + `series.ini` present. R18 static checker: `unresolved race series refs: []`, `errors: []`, RESULT: PASS (R18 report §Validation). |
| 4.3 | R04 `RaceData_LoadAll` harness 27/27 | **PASS (reported)** | R04 report §5.5: harness against `race_packs\base` via `raceDataDir="race_packs\base"` → `[Race] data load races=27 routes=27 ok=56 bad=0`, all checks pass, fail=0, exit 0. Not re-run by this lane (static audit only). |
| 5.1 | No heap / no COM / no refcount / no per-frame work | **PASS** | All three TUs use static POD `.bss` stores/counters (`world_zones.cpp` `g_worldZones`/`g_wzStage`/`g_wzFileBuf`; `race_state.cpp:22` `g_raceState`; `race_core.cpp:14-15` stats/carry); no `new`/`malloc`; `RaceCore_Tick` (`race_core.cpp:98-122`) no logging/alloc/engine calls and currently has no caller; R04 installs no hooks, touches no RW/D3D/engine pointers or refcounts. |
| 5.2 | SEH fences | **PASS** | `world_zones.cpp` outer `WorldZones_Load` (`__sehtable$?WorldZones_Load` in obj) + `WzReadFileBounded`/`WzDirExistsA`/`WzLoadPackDir`; `race_state.cpp:100-113` outer `__try/__except` around `RaceData_LoadAll`; `world_assets.cpp:1385-1404` `LoadEx` `__try/__except` (`io_error`). SEH tables present in compiled objs. |
| 5.3 | Idempotent install / reload / release | **PASS** | `race_hooks.cpp:24-27,63-72` latch + `Race_Shutdown`; `race_state.cpp:169-177` `Release` idempotent; `world_zones.cpp:1114-1138` resets store per call; `world_assets.cpp:1407-1412` `Release()` first. |
| 5.4 | Disabled path = zero file I/O | **PASS** | `world_zones.cpp:1130-1137` returns before `WorldZones_Load`; `world_assets.cpp:1422-1432` returns before path/idir scan; `race_state.cpp:147-155` returns before `RaceState_LoadData`. All three emit one-shot receipts via `dbglog_first`. |
| 5.5 | No game-memory writes | **PASS** | No hooks installed in R04 (`race_hooks.cpp:46-54`: `ok=0 skipped=1`, `site=frame_tick reason=unverified`); no `WriteProcessMemory`/patch calls in `world_zones.cpp`, `world_assets.cpp`, `race_*.cpp`; only `CreateFileA` read-only opens + `FindFirstFileA` scans in loaders. |
| 5.6 | Detach release | **NOTE (not wired, expected)** | `main.cpp:824-870` `DLL_PROCESS_DETACH` does not call `WorldZones_Release()`/`WorldAssets_Release()`/`Race_Shutdown()`; static `.bss` state is OS-reclaimed; APIs exist for future wiring (W10 §7.3, R04 §1). |
| 6.1 | Remaining P2 lanes R06–R11 | **OPEN (not started)** | No `src/race/race_checkpoints.*`, `race_markers.*`, `race_render.*`, `race_route.*`, `race_hud.*`, `race_modes.*` files; no R06–R11 reports in `docs/reports/`. R11 is folded into this W11 report per plan §375. R04 hand-off: frame-tick hook site must be byte-verified and added in `race_hooks.cpp` by R06+. |
| 6.2 | MCLA ISO status | **NOT EVIDENCED** | No report in `docs/reports/` mentions a `K:\` ISO lock or in-progress state; only `rusty-mcla-scaffold-analysis.md:52` records the BYO disc-image requirement. ISO availability is external and not audited by this lane; W08 lister report exists (read-only metadata). |

## 3. Hardening notes (minor, no FAIL)

- `WorldAssets_LoadFromConfig` disabled path (`world_assets.cpp:1428`) emits `[World] pack load ... reason=absent` — indistinguishable in text from a genuinely missing pack folder. Cosmetic; a `reason=disabled` variant would make boot-log triage clearer (W09 already noted the string).
- `dbglog_first` uses a 64-slot hashed bool table (`skygfx.h:144-155`); the ~12 new `[World]`/`[Race]` one-shot tags collide by hash only rarely and at worst swallow a duplicate line, not a fault.
- `Race_InstallHooks` sets its latch before load (`race_hooks.cpp:27`): a failed load (`FAILED`) is not retried without `Race_Shutdown()`; intentional for boot-once init.

## 4. Receipts expected on the next boot

Game dir currently: no `asset_packs\`, no `race\`, no new INI keys → **default-off boot** should log (once per tag):
```
[RaceWorldCfg] raceEnable=0 unlockMode=... raceDir="race" worldPacks=0 zones=0 beta=... worldDir="asset_packs"
[World] zone skip pack=none reason=disabled
[World] pack load pack=none ver=- schema=0 files=0/0 skipped=0 ok=0 reason=absent
[Race] data skip file=<root> reason=disabled
[Race] hooks installed ok=0 skipped=0
[Race] hook skip site=all reason=disabled
```
(no `[World] zone load`, no `[Race] data load`, zero file opens).

**Enabled boot** (`worldZoneEnable=1`, `worldAssetPackEnable=1`, `raceEnable=1`, packs copied to `E:\games\gtasa_skygfx_plus\asset_packs\base` and `race\`):
```
[World] zone load pack=base count=15 ok=1
[World] zone load pack=beta count=0 ok=0          (if beta pack folder present)
[World] pack load pack=base ver=1.0.0 schema=1 files=0/0 skipped=0 ok=1 reason=ok
[World] pack load pack=beta ver=1.0.0 schema=1 files=0/0 skipped=0 ok=1 reason=ok   (betaRestoreEnable=1, folder present)
[Race] data load races=27 routes=27 ok=56 bad=0    (raceDataDir resolved; harness baseline)
[Race] hooks installed ok=0 skipped=1
[Race] hook skip site=frame_tick reason=unverified
```
Enabled with packs **absent** from the game dir: `[World] zone load pack=none count=0 ok=0` + `[World] zone skip pack=none reason=absent`, `[World] pack load pack=none ... reason=absent`, `[Race] data load races=0 routes=0 ok=0 bad=1` (or `bad_gamedir` skip per R01) — fail-closed, no crash path.

Grep: `grep -aE '^\[(World|Race|RaceWorldCfg)\]' E:/games/gtasa_skygfx_plus/skygfx_dbg.log`.

## 5. Ranked follow-ups

1. **Runtime boot evidence (W11/R11 acceptance).** Boot the game on the 19:14Z ASI with defaults off → confirm the §4 default-off lines and zero new file reads; then copy `asset_packs/base` + `race_packs/base` into the game dir, set `worldZoneEnable=1`/`worldAssetPackEnable=1`/`raceEnable=1` → confirm `count=15`, `pack load ok=1`, `races=27 routes=27`. Current log is stale (17:38Z, pre-ASI).
2. **Detach wiring (`main.cpp` owner).** Add `__try/__except`-fenced `WorldZones_Release()` / `WorldAssets_Release()` / `Race_Shutdown()` in `DLL_PROCESS_DETACH` (`main.cpp:824`) when safe to do so (log may be shutting down; `.bss` reclaim makes this optional).
3. **Pack deploy decision ([OPEN], plan §340).** Choose deploy-step copy vs first-run copy of `asset_packs/base` + `race_packs/base` into the game dir; without it all enabled paths resolve to `absent`.
4. **R06 — checkpoint volumes/laps/splits** (`src/race/race_checkpoints.*`) + byte-verified frame-tick hook in `race_hooks.cpp` (clears `site=frame_tick reason=unverified`, re-enables dead-stripped `RaceCore_*`). Blocker for R08/R09/R10.
5. **R07 entry markers + radar blips** → **R08 route spline/arrows** → **R09 HUD** → **R10 mode dispatch** (ownership graph per plan §375/§419-424); **R11** folds into the next wave check.
6. **Cosmetic receipt fix** (`world_assets.cpp:1428`): emit `reason=disabled` instead of `reason=absent` when gated off, so disabled vs missing-folder boots are distinguishable.
7. **MCLA ISO / lister status**: not evidenced in repo reports; when the `K:\` ISO availability question resolves, refresh the W08 note (current report `world-W08-archive-lister.md` is the only lister artifact; no extraction outputs committed).

## 6. Evidence status summary

| Class | Result |
|---|---|
| Build wiring (vcxproj/filters/TUs/objs/ASI) | **VERIFIED static** — 7 TUs wired, objs fresh, ASI 3,188,736 B 19:14:04Z |
| Install order + alternatename resolution | **VERIFIED static** — `main_hooks.cpp:457/464/471`; obj symbol scan + ASI string scan (`not_linked` absent) |
| Config gates / defaults / legacyFaithful off | **VERIFIED static** — `main_config.cpp:1129-1131,2500-2502,2540,2558-2559`, game INI `:180` |
| Receipt templates in ASI | **VERIFIED static** — `[World] zone load/skip`, `[World] pack load/skip/conflict/warn`, `[Race] data load/skip`, `[Race] hooks installed`, `[Race] hook skip` |
| Data consumers (5 zones / 10 anchors, 7 series, 27 races / 27 routes) | **VERIFIED static** |
| Runtime boot / receipts / soaks | **UNVERIFIED** — log 17:38Z pre-dates ASI; game dir lacks packs; all gates off |
| R06–R11 | **OPEN** — no source/reports yet |
| MCLA ISO status | **NOT EVIDENCED** in repo |

Fix type: docs | Duration: 2026-12-25T19:15:38Z-2026-12-25T19:15:58Z | Files: docs/reports/world-W11-wave-check.md
