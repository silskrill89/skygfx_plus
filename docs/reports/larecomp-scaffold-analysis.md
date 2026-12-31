# LARecomp scaffold analysis — what to borrow, what to build, what to leave

Status: research-only report. Lane: `doc-writer`. Write scope: this file only; no source, INI, build or resource edits.
Snapshot: 2026-12-25 UTC. Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
Method: shallow clone of `https://github.com/mzzvxm/LARecomp` (3,270 files, 151 MB) and its wiki into `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\larecomp-study` / `larecomp-wiki` (never copied into this repo); no MCLA game copy (`default.xex`, `xarchive_*.rpf`) was present, so everything on-disk in MCLA is marked **[UNVERIFIED]** / **[INF]**.
Companion: `docs/plans/mcla-sa-definitive-edition-plan.md` (the plan). Per the plan's own precedence rule, **this file wins on LARecomp facts**; §0 records where the plan's §4 snapshot was wrong. The plan wins on skygfx_plus integration and compatibility constraints.

Evidence labels: **[LAR]** LARecomp path:line (read in the temp clone; paraphrased, short quotes only) · **[WIKI]** LARecomp wiki page · **[V]** read in the live skygfx_plus tree · **[D]** prior report/plan cited by path · **[WEB]** public web page (cited URL) · **[INF]** inference · **[OPEN]** decision/runtime verification pending · **[UNVERIFIED]** not verified in a running game or against a real MCLA archive.

---

## 0. Corrections to the plan's §4 snapshot (LARecomp facts)

The plan (§4) was written before this companion landed and folded the dispatch brief's file list at face value. Three of those rows do **not** mean what the names suggest:

| Plan §4 row | What the source actually is | Corrected reading |
|---|---|---|
| `src/game_marker.cpp/.h` — read as "Marker subsystem as a first-class module; our markers/checkpoints split follows it" | **The launcher's "a game is running" marker**: a named mutex `Local\LARecomp.Game.<key>` on Windows, a shared `flock` lock file on Linux/macOS, keyed by FNV-1a of the program path; created by `larecomp::marker::Create()` so the launcher can test one object instead of scanning processes (**[LAR]** `src/game_marker.h:1-40`, `src/game_marker.cpp:1-173`). | Nothing to do with world markers, race start markers or beacons. **Do not mirror this module name** in `src/race/race_markers.*`; the race marker concepts, where they exist, are in the game's own structures (§3). |
| `src/mc_engine/hooks/hud_units.cpp` — read as a HUD module to mirror | It is in **`src/mc_engine/gameplay/hud_units.cpp/.h`**, not `hooks/`, and it is **the speedometer unit conversion only**: patches the HUD movie's ActionScript constant `2.237` (m/s→mph) to `3.6` (km/h) and its static `mph` glyphs in `hud.xsf` guest memory (**[LAR]** `src/mc_engine/gameplay/hud_units.h:1-32`, `src/mc_engine/gameplay/hud_units.cpp:1-60`). | MCLA's race HUD (position, lap, timer) is **Scaleform movies owned by the game**, not this hook. Our `race_hud.cpp` is still needed; cite the *units* idea, not a HUD framework. |
| `src/mcla_rage_types.h` — read as "big-endian RAGE structs" that would carry race structs | Contains big-endian helpers plus **`mcAmbientDensityTuning`, `mcDofObject`, `grmCitySector`, `mcCity`, `grcTexture`, `pgTextureDictionary`** only — ambient traffic density, DoF, city sector/streaming singleton, texture descriptors; several offsets are explicitly **UNVERIFIED documentation-only** (**[LAR]** `src/mcla_rage_types.h:1-302`; structs at `:111,140,154,164,191,219`). | There are **no race, checkpoint, racer or vehicle structs** here. Race offsets live in prose comments in individual hook files (§3), and on-disk formats live in the RAGE resource code, not in this header. |

Also: `map_warp.cpp/.h` is under `src/mc_engine/gameplay/`, not `hooks/`. It is a **debug/mod warp** (F9 / console / `warps.txt`) for map mods, not a race restart or checkpoint-respawn path (**[LAR]** `src/mc_engine/gameplay/map_warp.h:1-16`, `.cpp:1-40`). And `race_line.cpp` is the **AI drivers' driving-line optimiser**, not a visual "racing line" HUD feature (**[LAR]** `src/mc_engine/hooks/race_line_native.h:1-28`).

Nothing else in the plan's §4 is contradicted: GPL-3.0-only + additional terms, no shipped assets, BYO `default.xex` + `xarchive_*.rpf`, and the module decomposition as *inspiration* all hold (§1, §2).

---

## 1. What LARecomp is / isn't

### 1.1 Shape

- **Static recompilation** of Midnight Club: Los Angeles Complete Edition (Xbox 360) on the **ReXGlue SDK** (pinned fork `LAR-RXSDK`, branch `LARecomp`); the XEX's own code runs natively as host code, not emulated (**[WIKI]** `Home.md:3`, `Working-on-the-Code.md:3-25`, README `#building`).
- **`generated/` is not in the repo.** `rexglue codegen larecomp_manifest.toml` reads the user's `default.xex` + `larecomp_config.toml` and writes recompiled C++ into `generated/`, compiled alongside hand-written `src/` (**[WIKI]** `Working-on-the-Code.md:7-17`; **[LAR]** `larecomp_manifest.toml:1-10`). Do not edit `generated/`; hooks survive regen because they live in config + `src/mc_engine/hooks/` (**[WIKI]** `Working-on-the-Code.md:168-177`).
- **`larecomp_config.toml`** is 29,237 lines: `[vector_math]` choices, ~thousands of `[functions]` address→name hints, and **520 `[[midasm_hook]]` entries** (grep count in the clone). `[functions]` gives names such as `RaceGrid_SetPosition`, `RaceGrid_GetPosition`, `RaceDescription_GetStartBeaconPosition` (**[LAR]** `larecomp_config.toml:24949-24954`).
- **Renderer:** own native renderer **Plume** (Direct3D 12, Vulkan, Metal) plus the SDK's HLSL path; CMake option `LARECOMP_GPU` (**[LAR]** README `#what's-in-it` + build options; `LICENSES/`, `NOTICE:9-19`).
- **Platforms:** Windows (x86-64), Linux (x86-64 AppImage), macOS Apple silicon (macOS 26+) (**[LAR]** README `#install`:19-24). Compiler is Clang only; MSVC will not build it (**[LAR]** README `#building`).
- **Online:** community server browser, rooms up to 31 players, races up to 16 (**[LAR]** README `#what's-in-it`; `src/mc_engine/online/`, `src/mc_engine/online/net_race.cpp`).
- **Save data:** `mc4.sav` (254,032 bytes verbatim profile; see §3.7) plus `mc4_owned_cars.bin` sidecar when the owned-car cap is raised (**[LAR]** `src/mc_engine/hooks/owned_cars.cpp:1-40`).
- **It is not** a game-asset distribution, not an SA mod, not a runtime that can be dropped into `gta_sa.exe`, and not a format converter. Different binary (PowerPC/Xenon → x86-64), different engine (RAGE vs RenderWare 3.6), different renderer API level (D3D12/Vulkan vs D3D9 SM3.0).

### 1.2 Hook mechanism

Two mechanisms, both documented in **[WIKI]** `Working-on-the-Code.md:34-84`:

1. **`[[midasm_hook]]`** in `larecomp_config.toml`: address, C++ symbol name, optional `registers` list, `after_instruction`, `jump_address_on_true`, `return_on_true`, `return`. The hook is a plain C++ function taking only the named registers by reference (`PPCRegister&`, floats arrive in `.f64`); returning `bool` drives the jump/return options. Example in the clone: checkpoint-fade stores hooked at `0x82264EE4`, `0x8226685C`, `0x82266D6C` with `registers = ["f13"]` (**[LAR]** `larecomp_config.toml:28220-28233`); time-of-day at `0x822F1DB0` (**[LAR]** `larecomp_config.toml:26795-26798`).
2. **Whole-function replacement with `REX_FUNC`:** defining the recompiled symbol in `src/` replaces it; the original stays callable as `__imp__<name>(ctx, base)`. Example: `checkpoint_sweep.cpp` calls `__imp__rex_sub_822653A8` first, then may re-test a stretched segment (**[LAR]** `src/mc_engine/hooks/checkpoint_sweep.cpp:131-176`); `race_line.cpp` replaces `rex_sub_8216C7E0`, `...CBC0`, `...CDD0`, `...E408`, `...F900` (**[LAR]** `src/mc_engine/hooks/race_line.cpp:600-715`).

Host code reaches guest memory through `src/larecomp_guest.h` helpers (`Membase()`, `AddressSpace()`, `Call<R>()`); guest memory is **big-endian** (**[WIKI]** `Working-on-the-Code.md:86-100`; **[LAR]** `src/mcla_rage_types.h:17-46`).

### 1.3 Settings system

`REX_SETTING(...)` members of owners in `src/settings/generated/*.h` and `src/settings/larecomp_app_settings.h` (ordinary source despite the folder name); read with `larecomp::settings::<name>.Get()`. Every new setting must also be in `settings_meta.inc` + `manifest.json` and pass `tools/check_settings_exposure.py` (it must surface as a pause-menu row, a launcher row, an exception, or `rex::kDebugOnly`) (**[WIKI]** `Working-on-the-Code.md:102-124`). Flat `larecomp.toml` keys remain aliases of `larecomp.<name>`, e.g. `disable_rubberbanding`, `mcla_fix_checkpoint_fade`, `race_line_max_hz`, `rubberband_*_scale`, `ai_difficulty` (**[LAR]** `src/settings/generated/settings_patches.h:59,85`, `settings_performance.h:165`, `settings_difficulty.h:1-50`; **[LAR]** `src/settings/generated/settings_meta.inc:93,274,1055`; **[WIKI]** `Settings-Reference.md:158-164,333,355,375-379`). The lesson for us is structural, not code: generated setting metadata + exposure check + menu row per player-facing knob — which skygfx_plus already does by hand in `Config`, `main_config.cpp` and the menu registry.

### 1.4 Mod loader (summary; detail in §8)

Scans `<exe>/modloader/<mod>/` (also `mods/`, `models/`), converts `.obj`/`.glb`/`.gltf` meshes into RAGE drawable resources (rewriting a shipped resource as template), copies `files/<path>` byte-for-byte, packs everything into a synthetic **`xarchive_mods.rpf`** appended to the game's archive list; shipped archives are never modified (**[LAR]** `src/mc_engine/modloader/modloader.h:1-24`, `rpf3.h:1-26`, `rsc5.h:1-28`; **[WIKI]** `Mod-Loader.md:7-20`). Bundled data files such as `warps.txt`, `glows.bin`, `lights.bin`, `breakables.bin` sit directly in the mod folder and are read by the game process (**[WIKI]** `Map-Mods.md:1-35`). `warps.txt` is the direct precedent for a plain-text, mod-folder data file (`name x y z [heading]`), which our race data files can imitate in spirit.

### 1.5 What a "race" is in the source tree

There are **no race definitions, routes, or event tables in the LARecomp repo** — those are game data in the user's `xarchive_*.rpf` and the game's compiled script. What the repo contains is the *runtime plumbing around* races:

| File (**[LAR]**) | What it really is | What it reveals about MCLA's race runtime |
|---|---|---|
| `src/mc_engine/hooks/race_line.cpp` (715 L), `race_line_native.h` (501 L), `race_line_cap.h`, `race_line_twin.h` | Rate cap + native/twin versions of the AI driving-line job (`UpdateRaceLine`, pool `[RAGE] Race Line Task`, 2 threads) | Every AI vehicle's brain has a planner (+300) with a 64-control-point ring and a sample array; the planner optimises the line by trial moves scored on a speed/time model; job queued per frame per AI, joined next frame. Not a visual route line. |
| `src/mc_engine/hooks/checkpoint_sweep.cpp` (203 L), `checkpoint_sweep_tracker.h` (147 L) | Workaround for script polling above 30 FPS: stretches the swept segment used by checkpoint/line-trigger tests | The race is driven by a **RAGE script thread** asking "did racer cross checkpoint X since I last looked" via geometric segment tests; checkpoints are **gate lines** or **circles with a height band**; the racer carries its previous-update position at +400; the race script loops the same checkpoint over the player and every opponent. |
| `src/mc_engine/hooks/checkpoint_effect_fade.cpp` (94 L), `effect_fade.h` | Fixes particle fade of a closed checkpoint at non-30 FPS | `mcCheckpoint` object (368 B), per-slot state machine (open/opening/closing/closed), two particle effects (`checkpoint_indicator`/`checkpoint_ctf_generic`, `light_column`), fade multiplier from engine `dt`. |
| `src/mc_engine/hooks/rubberband.cpp` (527 L) | Off switch, forced difficulty, per-field scales, dump of `mcRubberBandMgr` | **11 `mcRubberBandTuning` entries** (140 B stride) loaded from `$/tune/career/RubberBandTune00..10` and rescaled in code; fields are throttle/speed/distance bands ahead and behind, shortcut and nitro gates; a career **level** advances on wins/losses and is stored in the save. |
| `src/mc_engine/gameplay/map_warp.cpp/.h` | Debug/mod warp (`warps.txt`, F9, console) | Player manager / racer teleport native, racer+288 matrix, city sector AABB table; not a race feature. |
| `src/mc_engine/gameplay/hud_units.cpp/.h` | Speedometer mph→km/h patch | HUD is a Scaleform movie (`hud.xsf`); race HUD values are movie variables. |
| `src/mc_engine/hooks/owned_cars.cpp` (1,237 L), `owned_cars.h`, `owned_cars_sites.inc`, `owned_cars_ui.cpp` | Raises the 30-owned-car cap | Player profile `LocalOptions` layout, `mc4.sav` 254,032 B, garage showroom lists, purchase checks. |
| `src/discord_rpc/discord_hooks.cpp:117-200,300-420` | Discord presence reading the live race | Best compact map of the live `mcRace` object and series/tournament standings (offsets, name key format, subtype values). |
| `src/mc_engine/gameplay/garage_fixes.cpp/.h`, `carbon_parts`, `garage_part_unlock`, `borrowed_part_slots` | Garage/tune defects and carbon-parts feature | Tune files are text (`Parts.gtun`, `exterior.gtun` sections with entries) — editable data, not opaque binary. |
| `src/mc_engine/gameplay/time_of_day.cpp/.h`, `real_weather`, `tire_camber`, `wheel_slip` | Gameplay/atmosphere/vehicle feel hooks | Time-of-day preset points, weather indices; not race logic. |
| `src/mc_engine/modloader/` | Mod loader (mesh/texture/raw-file overrides) | Archive/resource formats (§8). |
| `src/mc_engine/menus/`, `src/mc_engine/ui/` | Scaleform/GFx menu hooking, pause menu, string table | Menus are SWF/GFx movies; tree edits menu rows by patching SWF vars, not native widgets. |

**Conclusion:** LARecomp is a *reference architecture and a dictionary of MCLA runtime facts*, not a portable race implementation. Its race logic is thin glue over MCLA's scripted race system; the actual event definitions are data, not code.

---

## 2. Licence and reuse boundary

**Licence text.** GPL-3.0-only, plus `LICENSE-ADDITIONAL-TERMS.md` under GPLv3 §7 (**[LAR]** `LICENSE`, `LICENSE-ADDITIONAL-TERMS.md:1-38`, README `#license`:197-203, `NOTICE:1-6`):

1. **Attribution (§7(b)):** preserve copyright/author notices in source files and `NOTICE`; preserve the LARecomp credit in the game's About/credits and launcher About.
2. **Name/logo (§7(e)):** no trademark rights; modified versions must use their own name and branding (name may be used to credit).
3. **Additional permission (§7):** combining/linking with (a) recompiled game code generated on a user's own machine from their own copy, and (b) proprietary vendor SDKs (DLSS/Streamline), is permitted; those parts keep their own terms.
4. README states the consequence plainly: *if you use code from LARecomp, your whole project has to be released under the same license, with its source published and LARecomp credited* (**[LAR]** README:201). `thirdparty/` and `LICENSES/` remain under their own licences (LAR-RXSDK BSD-3, Plume/MIT, SPIRV-Cross Apache-2.0, etc., **[LAR]** `NOTICE:9-19`).

**Implication for skygfx_plus.** skygfx_plus has no licence header on its sources (checked: no `LICENSE*` at repo root; `AGENTS.md`, `premake5.lua` carry no licence text) and is an ASI modding an original *game file* (`gta_sa.exe`), not that file's code. Copying **any** LARecomp source, header, generated table, tool script, launcher code, or `LICENSE-ADDITIONAL-TERMS.md`-covered file into skygfx_plus would make the combined work a GPL-3.0-only derivative with the additional terms: whole project released as GPL-3.0-only, full source published, LARecomp credited in the game's credits, and the product rebranded. That is a one-way relicensing decision that only the operator can make (**[OPEN]** — plan D1). Until that decision changes, the default is **clean-room**: no code, no tables, no tools copied.

**What is safe without the decision (and why):**

- **Clean-room reimplementation of observed behaviour.** Read public docs (README, wiki, source-free explanations) and public-format documentation, write original code in our own architecture. Ideas, rules, game mechanics and interfaces are not copyrightable; a literal code copy is. Keep the evidence trail: derive behaviour into prose first (this report, §3), then write code from the prose without the LARecomp tree open.
- **Format facts.** Container/layout descriptions (RPF3 header, RSC5 magic/type/flag wording, sector AABB) are factual file-format knowledge. The `rpf3.h`/`rsc5.h` comments themselves are LARecomp's prose, so cite the *public* CodeX project (`Foxxyyy/CodeX.Games.MCLA`, a research project with files `RPF3/Rpf3File.cs`, `RSC5/Rsc5*.cs`, etc.) and generic RAGE modding knowledge instead of copying those comments. Note: CodeX has **no `LICENSE` file** in its repo tree (GitHub tree listing, 44 entries) — treat its C# code as all-rights-reserved by default; read it for format facts, do not copy code into our tools either.
- **Hook architecture concepts.** midasm-hook vs whole-function replacement, setting metadata, data-file-in-mod-folder, override archive mounted last: concepts we already implement differently (Win32 detours / `InterceptCall` in `src/core/main_hooks.cpp`, INI `Config`, `skygfx.ini`).
- **Public format documentation:** CodeX RPF3/RSC5 (`https://github.com/Foxxyyy/CodeX.Games.MCLA`), general RPF/xarchive and IMG/DFF/TXD knowledge, libmspack-style LZX knowledge, the LARecomp wiki for behavioural descriptions.

**What is not safe:**

- Copying any LARecomp `.cpp/.h/.inc/.toml/.py` content, including "just the struct" or "just the hook table" or the rubberband field table; copying `larecomp_config.toml` addresses+names as a block.
- Copying ReXGlue SDK or LAR-RXSDK code into the ASI (wrong platform/ABI anyway; BSD-3 requires notice if taken, but it does not belong in a Win32 D3D9 mod).
- Shipping MCLA game assets, extracted data, saves (`mc4.sav`), `hud.xsf`, textures, models, audio, or XEX bytes — regardless of licence, that is Rockstar/Take-Two copyrighted game content; LARecomp itself ships none (**[LAR]** README:30-33, `NOTICE:38-41`).
- Committing anything an importer derived from a user's MCLA copy into the repo, release zip, or installer.

---

## 3. MCLA race anatomy (what the hooks/types/comments reveal)

All offsets are **guest big-endian runtime offsets**, cited from LARecomp prose comments; they are MCLA-Xbox360-specific and are for understanding, not for use in SA.

### 3.1 Live race object, modes and naming — **[LAR]** `src/discord_rpc/discord_hooks.cpp:117-200,300-420`

| Fact | Detail |
|---|---|
| Live race pointer | `*0x8286EBF8` (`mcRace*`, 0 outside a race; poisoned with `0xFFFFFFF8` between races, which race-over handlers test for) — `:147,158,337` |
| Race index | `race+8` → index into the active city's race table — `:128,340` |
| Racer count | `race+3088` — `:129` |
| Race type enum | `race+3100` (Circuit / Ordered / TimeTrial / …), localised via string pointer table `0x827E930C` — `:130,154,345` |
| Race subtype | `race+3104`: `3` = series, `4` = tournament — `:131,319,341` |
| Race name | `city = mcConfig::LookupCity()` (sub_8238EC00); `city+36` = `char*[]` of localisation keys, one per race index; key example `game/Race/Downtown/Ordered/dt_ordered_mb_03`; resolved through the game's string table (`*0x8286D7FC`, map at `+16`) — `:133-135` |
| State names (Discord RPC mapping) | `Racing_Tournament`, `Racing_Wager`, `Racing_TimeTrial`, plus a race-kind enum naming Street, Mission, Series, Tournament, Wager, TimeTrial — **[LAR]** `discord_hooks.cpp:65-67`, `discord_rpc.h:56` |
| Districts | Downtown, South Central, etc. from `Racer_GetCurrentDistrict` (sub_822ADEC0) — `discord_hooks.cpp:409-441`, `discord_rpc.cpp` |

**Reading:** a race is a table row in a per-city race list, with a type and a subtype that says whether it belongs to a series/tournament. The localisation key path even encodes `city / Race / District / Type / id` — a useful naming grammar for our own race ids (`ls/downtown/sprint/ls_downtown_01`).

### 3.2 AI race line (the routing brain) — **[LAR]** `src/mc_engine/hooks/race_line.cpp:1-45,120-200,600-715`; `race_line_native.h:1-35`; `race_line_cap.h:1-49`; `race_line_twin.h:1-60`

- Per AI vehicle, the **brain** (`sub_822BE670`) owns a **planner** at `+300`; once per frame, while the control points are not all laid out, `sub_8216C7E0` queues a job into the pool **`[RAGE] Race Line Task`** (two threads); the job body is `sub_82171078`; the next frame the brain joins it (`sub_821C4458`, handle at brain+304) before touching the planner.
- Planner layout: the **path** at `planner+25440`; ring counters at `path+1028/+1032/+1040`, number of laid-out control points at `path+5344`; **64-control-point ring**; samples (at most **66**, **56 bytes** each) at `path+1328`, count `+5024`, first `+5028`, accumulated time `+5032`. **[INF from comment]** these numbers describe a spline with ~66 sample stations.
- The job improves the line: up to **100 trial moves** of one control point sideways, keep the move if the predicted whole-path time drops. Predicted time chain: `8216F900` (samples from control points) → `8216DD38` → `8216E408` (headings, curvature, speed limits) → `8216CBC0` (backward braking pass) → `8216CDD0` (forward pass: engine, drag, grip; total time at +5032).
- **Why this matters for our design (clean-room):** MCLA's AI racing is not scripted waypoints — it is a **control-point spline with a per-sample speed profile derived from curvature, grip and braking limits**, optimised online for lap time. Our `race_ai`/`race_route` can use the same *concept* (route spline → sampled curvature → per-node target speed with backward braking limit → throttle/steer controller) without any code.
- Frame-rate lesson: the job ran once per console 30 FPS frame; LARecomp caps it at 30 game-time Hz (`race_line_max_hz`) because it cost ~20 % of race CPU at 143 FPS. If our AI planner is expensive, compute the speed profile on route load or on a fixed cadence, not every frame.

### 3.3 Checkpoints — **[LAR]** `src/mc_engine/hooks/checkpoint_sweep.cpp:1-70,88-203`; `checkpoint_sweep_tracker.h:1-70`; `checkpoint_effect_fade.cpp:1-40,55-94`

- **Object:** `mcCheckpoint`, **368 bytes**, created `sub_82266208`, updated `sub_822664F8`; owns two particle effect instances at `+336` (`checkpoint_indicator` or `checkpoint_ctf_generic`) and `+340` (`light_column`).
- **Geometry:** the test `sub_822653A8(checkpoint, end, start)` treats a checkpoint as either a **gate line** (flag at `+330`) or a **circle with a height band**: radius `+168`, heights `+180`/`+184`, swept against the segment `start→end`. Flag at `+329` used by the slot update.
- **Per-slot state:** at `+200 + 4*slot`: `3` closed, `0` open, `2` opening (0.5 s), `1` closing (0.25 s); `CheckpointManager_ActivateSingleCheckpoint` (`sub_82263820`) sets 2; `..._Deactivate...` (`sub_82263898`) sets 1. (A single checkpoint object can own multiple slots.)
- **Tracker behaviour:** `CheckpointManager_HasHitCheckpoint` (`sub_82263930→sub_822633F0`) tests end = car position **+2 m along velocity**, start = racer `+400` (previous update position); `CheckpointManager_GetWhichHitCheckpoint` (`sub_822638F0→sub_82263600→sub_82263338`) loops over open checkpoints with end = car position, start = racer+400; script line triggers use `mcTriggerLine::Check` (`sub_826881A8`).
- **Race field scale observed in one traced race (AB011/mk2/mk3 traces cited in comments):** **25 gates and 8 cars** offline (up to 12 online); gates **46–161 m wide**, circles **radius 22–49 m**; race script looks every ~33 ms game time at 30 FPS; fastest car ~100 m/s. These are one trace's values, not a spec.
- **Fade:** a closed checkpoint's smoke uses effect instance `+464 = dt*1.0` (clock), **`+468 = dt*25.0`** (strength multiplier), `+432` = live strength scaling particle colour alpha; at 30 FPS that is 25/30 per update → ~0.5 s dissipation; at 60/144 FPS it shrinks per update because dt got smaller (the bug LARecomp fixes with a per-second decay).
- **Script context used:** current script thread at `0x828DA3BC`, program counter at thread `+16` (`checkpoint_sweep.cpp:88-89,138-140`).

**Reading for SA:** our checkpoint should be a **volume with two shapes** (ring/circle with vertical band, and gate line with width/height), an explicit open/opening/closing/closed state with timers, and swept-segment testing between frames so high frame rates/teleports cannot skip gates. The two-effect composition (indicator + light column) and half-second close fade are good visual targets. The race script pattern (loop all open checkpoints × all racers, previous position stored on the racer) is the model for our per-tick checkpoint evaluation.

### 3.4 Rubberband and AI difficulty — **[LAR]** `src/mc_engine/hooks/rubberband.cpp:1-165`; `src/settings/generated/settings_difficulty.h:1-60`; `src/settings/generated/settings_patches.h:59`

- `mcRubberBandMgr` allocated 1,876 bytes (`sub_827440E8`) at `0x8290AC0C`; `RubberBandMgr_LoadTuning` (`sub_82743A10`) fills **11 entries** (`mcRubberBandTuning`, stride **140 B**) at `mgr+76` from **`$/tune/career/RubberBandTune00..10`**, then rescales some in code (`+48 *= 2`, `+56 *= 2.5`, `+64 *= 2` in Complete Edition).
- **Fields per entry** (`rubberband.cpp:26-70`): `MaxThrottle, MinSpeed, MinDist, MaxDist, MinThrottle, BehindMinDist, BehindMaxDist, BehindMaxThrottle, OutsideTrafficBubbleThresholdSpeed, OutsideTrafficBubbleThrottlePenalty, DistBehindBeforeTakingShortcuts, UseNitroMinDistFromStart, UseNitroMinDistFromFinish, UseNitroMinDistBehindPlayer, UnlimitedNitroMinDistBehindPlayer, HomeStretchBehindMaxThrottle, HomeStretchDistance, PlayerCloseMaxThrottle, PlayerCloseDistance`, plus 8-float arrays `AheadDistOffsets` (+76) and `BehindDistOffsets` (+108). Two halves: **Catch-up (AI behind)** and **Hold-back (AI ahead = `MinThrottle` leash)**; shortcuts and nitro gates beyond distance thresholds.
- `disable_rubberbanding` removes the whole system *including the hold-back leash*, making races harder not fairer; the player-facing knobs scale groups: catch-up, hold-back, distance scale, shortcut scale, nitro-start distance, nitro-finish, nitro-behind (**[LAR]** `rubberband.cpp:1-20,118-160`; **[WIKI]** `Settings-Reference.md:158-164,333`).
- **Progression:** win adds points to `mgr+64`; 18 points raise base level `mgr+56` up to a tier ceiling (launch: 5,6,8,10 / Complete Edition: 4,7,8,10); loss lowers to floor (0,2,4,5 / 0,1,4,5); level is stored in `mc4.sav`. `ai_difficulty` percent (0..100) maps 1:1 to the 11 tune levels (**[LAR]** `settings_difficulty.h:14-50`).

**Reading:** the rubberband is a **tunable, two-sided contract**: throttle ceilings/floors as a function of gap distance ahead/behind, plus "when may the AI use nitro/shortcuts" distance gates, plus end-of-race home-stretch behaviour and a "player close" anti-bump throttle. Our `race_rubberband` as "bounded AI target-speed scaling" (plan §5.5) is a fair simplification; if we want the feel, model *hold-back* separately (never only catch-up), and keep the difficulty level in our progress file.

### 3.5 Map / warp / city sectors — **[LAR]** `src/mc_engine/gameplay/map_warp.cpp:1-40,69-82,199-210,245`; `src/mcla_rage_types.h:154-186,234`

- Map mods declare `warps.txt` with `name x y z [heading]`; on load, the game teleports the player's car via `Racer_Teleport` chain (`sub_822A9930`): builds matrix from heading, optionally probes the physics level (`sub_82574418`) 10 m up / 30 m down to snap to ground and align to hit normal; writes racer `+288` matrix, `+432` velocity, `+448` angular velocity, `+464` snap flag; racer `+48` = car entity, `*(entity+28)+16` = live matrix (right/up/back/position).
- City: `mcCity` singleton at `0x827E0DC8`, `+20` sector array, `+26` sector count (u16) in the map_warp comment; `mcla_rage_types.h` models `mcCity` as `sector_count +0x0C`, `sectors_arr_ptr +0x14`, sectors `grmCitySector` 304 B with AABB min `+0xD0`, max `+0xE0`, name ptr `+0xF0` (**documentation-only, UNVERIFIED** asserts in that header). The two descriptions differ in field offsets (u16 count at +26 vs +0x0C) — likely different owner objects/levels; treat `mcla_rage_types.h` city struct as unverified until placed against the binary.
- **Reading:** this is MCLA's "map mod / teleport" primitive and confirms city streaming is a **sector grid of 304-byte records with world AABBs** — relevant to world-expansion extraction (§8): sectors are the natural unit to list and convert.

### 3.6 HUD — **[LAR]** `src/mc_engine/gameplay/hud_units.cpp:1-60`; **[LAR]** `larecomp_config.toml:25356-25360,26501-26512`; **[WIKI]** `Settings-Reference.md:351,375`

- MCLA's HUD is a Scaleform/GFx movie (`resources/ui/hud/hud.xsf`) with ActionScript variables (`d_Speedvalue`, `GearValue`, `countdownUpdate`). Race HUD pieces named in the docs: **position, lap, time** (`hud_width` description, **[WIKI]** `Settings-Reference.md:351`).
- Race/time-trial/CTF **clock** is a host update (`sub_82256220`) adding `(int)(dt*1000)` to whole milliseconds at `[obj+0xEA4]` (fraction dropped → slow at high FPS; LARecomp carries fractions). Race **countdown** is driven by `countdownUpdate` fed every step (`0x822124DC`); `race.tour` tour waits on mode timer `0x827D7510` > 9.3 s after a race load (**[LAR]** `checkpoint_effect_fade.cpp:59`).
- **Reading:** our HUD contents should mirror MCLA's minimal set: **timer (ms precision carried across frames), position, lap, speed with unit toggle, checkpoint counter, countdown**. No mod branding (plan §2).

### 3.7 Owned cars, garage, profile, save — **[LAR]** `src/mc_engine/hooks/owned_cars.cpp:1-40,94-103`; `owned_cars.h:1-60`; `src/mc_engine/gameplay/garage_fixes.cpp:1-35`

- Player profile `LocalOptions` at `0x8288E920`: owned car count `+1340`, current slot `+1344`, **30 `CarConfig`s of 8,176 bytes at `+1360`**, parts table at `+246640`, **damage 30×24 B at `+253108`**, plates/flags `u8[30]` at `+137972` in a related object; profile serialises verbatim into **`mc4.sav` (254,032 bytes)** checked by size and version. Seven sites hard-cap 30 (`cmpwi 30`), and serially the cap can be raised only by relocating arrays and writing a sidecar `mc4_owned_cars.bin` keyed by save hash (because the save size is fixed).
- Garage data is **text tune files**: `Parts.gtun` = named sections, entry count, 4 lines per entry (key, brand, price, model variant); `exterior.gtun` = sections of `id name`; `tune/garage/` referenced throughout `garage_fixes.cpp`; vehicle tune `tune/vehicle/vehicleNNNN.lst`; menus driven by statechart `<include>` lists (`showroom.cpp`).
- **Reading:** MCLA's career state is: owned cars list + per-car damage + current selection + rubberband career level (+ tournament/series state), all in a fixed-layout save. For SA, we do **not** need MCLA's car model; the equivalent is SA's own owned-car/garage/cash state. Concept only: a pink-slip race needs the player's car list and a way to hand over a car (plan D9/P3).

### 3.8 Series / tournaments / clubs — **[LAR]** `src/discord_rpc/discord_hooks.cpp:136-146,365-405`; `src/mc_engine/online/tournament.cpp`; `larecomp_config.toml:26123-26130`

- Standings are not on the race object; the game writes them into Scaleform results movies: `Series_RESULTS` (`nCurrentRace`, `nRacesToWin`, `nRacerWins_0`) via `sub_826CAD48`; `Tournament_RESULTS` (`nCurrentRaceIndex` 0-based, `nTotalRaces`, `nRacerPoints_0`) via `sub_826CAF18`; player rank via `sub_826CA6D8` comparing `nRacerPoints_0`. Subtype `3`=series, `4`=tournament.
- **Reading:** "series" = first-to-N race wins; "tournament" = points over N races. Our `race_series.cpp` can adopt exactly that: series as wins target, tournament as points table (e.g. 1st 10, 2nd 7, 3rd 5, ...), and a club ladder as data (plan §5.1, §5.7).

### 3.9 `mcla_rage_types.h` notable structs and offsets — **[LAR]** `src/mcla_rage_types.h`

| Symbol | Offsets / size | Verification in source | Relevance to us |
|---|---|---|---|
| `Vector3BE`, `Vector4BE`, `AABB_BE` (:49-87) | 12 B / 16 B / 2×16 B; `GetX/Y/Z/W`, `Set` swap bytes | helpers | big-endian read/write pattern only |
| `mcAmbientDensityTuning` (:111-138) | `spawn_max +0x08`, `unspawn_max +0x10`, `cull_max +0x14`, `ped_density +0x5C`, `parked_factor +0x98` | **VERIFIED** against constructor `sub_826F5B18`; static_asserts (:257-261); comment documents a prior padding bug that silently disabled a setting | nothing for SA; example of why offset asserts need semantic verification |
| `mcDofObject` (:140-150) | `coc_vector +0xF0` (float4 uploaded as shader constant) | **VERIFIED** in `sub_8260EBB8` (:270-282) | SA has its own DoF; unrelated |
| `grmCitySector` (:154-162) | 304 B; `aabb_min +0xD0`, `aabb_max +0xE0`, `name_ptr +0xF0` | **UNVERIFIED documentation-only** (:285-289) | **useful format hint for map extraction**: sector = 304 B record with AABB + ASCII name |
| `mcCity` (:164-186) | `map_bounds_ptr +0x04`, `sector_count +0x0C`, `sectors_arr_ptr +0x14` | **UNVERIFIED** (:291-294) | city singleton at `0x827E0DC8` (also used by `map_warp.cpp:75`) |
| `grcTexture` (:191-217) | `name_ptr +0x18`, `d3d_base_ptr +0x1C`, `width +0x20`, `height +0x22`, `stride +0x24`, `texture_type +0x26` (0=2D,1=Cube,3=Volume), `mip_levels +0x27`, colour exp/ofs `+0x28..+0x3C` | **UNVERIFIED** (:297-302); format enum `grcTextureFormat`: L8=2, DXT1=82, DXT3=83, DXT5=84, CTX1=113, A8R8G8B8=134 (:177-185) | texture extraction facts: BC1/BC2/BC3 + Xbox 360 CTX1 normals + uncompressed |
| `pgTextureDictionary` (:219-231) | `hashes_arr_ptr +0x0C`, `hashes_count +0x10`, `textures_arr_ptr +0x14`, `textures_count +0x18` | **UNVERIFIED** | dictionary hashed by JenkHash |
| Constants (:234-237) | `kCityManagerGlobalPtr 0x827E0DC8`, base/active LOD distances `0x827E0DE0`, `0x827E0E50`, speed scale `0x827E0DEC` | — | world-expansion curiosity: MCLA has dynamic LOD distance scaling by speed |

Note the header's own warning: *"What these asserts do not prove: that an offset is the right field in the guest. Verification status is per struct — never treat an assert as evidence of semantic correctness."* Cite that discipline in our own code reviews.

### 3.10 Anatomy summary — what we re-author (clean-room)

1. **Events** are data rows (per-city list, type + subtype, localisation key, class/tier implied by career tuning).
2. **Routes** are control-point splines with an online-improved speed profile; checkpoints are ordered geometric volumes (circle+height band or gate line) polled by a race loop.
3. **Opponents** are AI vehicles with planners + two-sided rubberband tuning per difficulty level.
4. **Progression** is series wins / tournament points / career level, plus an owned-car garage with fixed-save constraints.
5. **HUD** is minimal: timer, position, lap, speed with unit choice, countdown.

---

## 4. Data extraction feasibility from a user's own MCLA copy

**What LARecomp proves is on disk.** The game folder needs `default.xex` and `xarchive_*.rpf` files (README "Where the game looks for its files"); the mod loader template archive is `xarchive_cache.rpf` (**[WIKI]** `Mod-Loader.md:11`). LARecomp's own comments name these archive paths:

| Archive path (quoted from LARecomp) | Source | What it likely is |
|---|---|---|
| `$/tune/career/RubberBandTune00..10` | `rubberband.cpp:30`; `settings_difficulty.h:72` | career AI tuning text/binary entries, 11 levels (**[LAR]**) |
| `tune/ambients/density_tuning.xml` | grep hit in `src/` (path quoted in LARecomp comments) | XML ambient traffic density tuning |
| `tune/vehicle/vehicle0003.lst` | **[WIKI]** `Mod-Loader.md` raw-file example | per-vehicle list/tune |
| `tune/garage/*` (`Parts.gtun`, `exterior.gtun`, `tune/ui/userinterface.sc.xml`) | `garage_fixes.cpp:1-35`; `time_of_day.cpp:28` | text tune files (garage parts, UI TOD presets) |
| `resources/city/sc/city.xct`, `lod_0.xtd`, `common.xtd`, `lights.xlm`, `lod.xmd` | grep hits in `src/` | city sector/model/texture/dictionary/light resources |
| `resources/vehicle/configs/*.xcc`, `resources/vehicle/*.xct`, `resources/vehicle/*.xdr` | grep hits | car configs, textures, drawables |
| `resources/character/<name>/<name>.xrsc`, `resources/rims/` | `modloader.h`, `rsc5.h` | characters, wheels |
| `resources/ui/hud/hud.xsf`, `resources/ui/garage/garage.xsf` | `hud_units.h:9-30`; `garage_fixes`/showroom | Scaleform UI movies |
| `resources/ui/.../streamables.xlist` | grep hit | streaming list |

**Container facts (safe to state as format facts):**
- **RPF3** (`rpf3.h:1-26`): 20-byte little-endian header (`'RPF3'` magic, TOC size, entry count, 0, `0xFFFFFFFF`), TOC at offset 2048 (AES-256 ECB decrypted; entries 16 B + name heap), file entry `{hash, size, (offset/2048)<<11 | resourceType, flag}`, directory entry `{hash, 0, 0x80000000|firstChild, childCount}`; children sorted by hash; flag bit31 = resource, bit30 = LZX compressed, remaining bits encode virtual/physical segment sizes. Name lookup is via RAGE hash (`RageHash`), not stored names except root `/`.
- **RSC5** (`rsc5.h:1-28`): `'RSC5'` magic, resource type (6 = drawable, 3 = bounds; 63 = wheel/vehicle body), flag (segment sizes + compressed/resource bits), `0x0FF512EF` XCompress marker, compressed length, LZX stream. Decompressed = virtual segment then physical segment; internal pointers are absolute (`0x5xxxxxxx` virtual, `0x6xxxxxxx` physical). Meshes are rewritten over a shipped template resource (swap geometry of the largest model, keep shader group/skeleton/bone palettes/bounds/LOD wiring).
- The loader's LZX/native code exists (`src/mc_engine/hooks/lzx_native.cpp`, `lzx_stream.h`, `modloader/lzx_encode.cpp`, `xcompress.cpp`, `aes256.cpp`, `rpf3.cpp`, `rsc5.cpp`) — proof these formats are fully decoded by LARecomp, and a measure of how much work a clean-room reader is.

**Where the race/event/map/checkpoint data lives:** **[UNVERIFIED] / [INF]**. MCLA is script-driven: the race loop is RAGE script code (`scrThread` at `0x828DA3BC`, race script looks, `CheckpointManager_*` natives), race names come from per-city tables, and tune lives under `$/tune/...`. I could not inspect an `xarchive_*.rpf` (no copy). Likely places:
1. **Compiled script resources** inside the archive (or in the XEX) — the race script defines checkpoint order and references checkpoint objects; routes may be either in the script, in per-race data resources, or in city-sector records. *Not verified.*
2. **City sector resources** (`city.xct`/`city.xcs` and per-sector `.xct`; sectors carry AABBs and likely placements/entities) — the most likely home of start beacons, route nodes, district boundaries. *Not verified.*
3. **Career/tune tables** (`$/tune/career/...`) for class/difficulty/rubberband/rewards. *Only RubberBandTune path is verified by LARecomp comment.*
4. **Localisation tables** (`game/Race/<District>/<Type>/<id>`) — names and types of every race, easiest to enumerate via strings once a file extractor works.

**Difficulty assessment for a user-run extraction tool:**

| What | Where (likely) | Difficulty | Notes |
|---|---|---|---|
| Archive listing/extraction | `xarchive_*.rpf` + `xarchive_cache.rpf` | Medium | RPF3 TOC crypto, hash-keyed names, LZX decompression; public RPF3 docs + CodeX; need user's files |
| Localisation names/types | string tables / decoded resources | Low–Medium | plain strings once exposed; gives race inventory |
| Tune text files (`Parts.gtun` etc.) | `tune/...` | Low | plain text (proven by `garage_fixes.cpp`) |
| Vehicle/city texture conversion | `.xtd/.xtl`, `Rsc5Texture` | Medium | DDS/BC formats, CTX1, swizzle |
| City sector geometry decode | `.xct`/`.xcs`, `Rsc5City` | High | absolute segment pointers, Xenos geometry, road material (`Rsc5RoadMaterial.cs`) |
| Race route/checkpoint definitions | scripts/data — unknown | High / unscoped | needs a real copy + reverse engineering effort; cannot be budgeted before inspection |
| Vehicles as usable SA cars | `rsc5` drawables + parts | Very high | RAGE drawable vs RW DFF; out of scope for near-term |

**Public docs to lean on (not code copies):** `https://github.com/Foxxyyy/CodeX.Games.MCLA` — research project listing readers for `RPF3/` (crypto, file, manager) and `RSC5/` (bounds, city, data, drawable, flash, model resource, road material, texture) plus `Files/` entry codecs `DdsFile.cs, DrawableFile.cs, XapbFile.cs, XapkFile.cs, XccFile.cs, XcsFile.cs, XctFile.cs, XmdFile.cs, XrscFile.cs, XsfFile.cs, XshpFile.cs, XtdFile.cs, XtlFile.cs, XwtFile.cs, ScoFile.cs` (GitHub tree listing, 44 entries total). It needs the CodeX engine to run and has no licence file; treat as **format-plus-behaviour reference only**. LARecomp itself credits CodeX/RSC5 for its struct layouts (**[LAR]** `mcla_rage_types.h:1-2`).

**Feasibility verdict:** event/route *semantics* are not extractable with reasonable effort until someone has a real MCLA copy and time to reverse the script/data; **names/types, tune tables, and archive/map structure are realistically extractable** with a clean-room tool; **full geometry/texture conversion is a separate, larger project** (§8). Therefore the plan's commitment (authored SA routes native; optional user-run importer as P5 research) is the right shape.

---

## 5. Mapping to skygfx_plus

### 5.1 Integration seams (verified in tree or cited by the plan)

| Seam | Evidence | Note for race/world work |
|---|---|---|
| Hook install point | `src/core/main_hooks.cpp:153-186` `installDeferredHooks()` (called from `InjectDelayedPatches` and `InitialiseGame_hook`, `:202-205,:431`), each subsystem adds one `*_InstallHooks()` + `dbglog(... done)` line | Add one `Race_InstallHooks();` after the existing scene/env/mirror/shadow installs; single-writer lock |
| Hook/verify idiom | `InterceptCall`, `VerifySiteBytes`, `Nop` used at `src/core/main_hooks.cpp:416-455`; report `docs/reports/mission-marker-yellow-analysis.md` notes markers are default-pipeline atomics (no `C3dMarkers` reference in tree) | Byte-verify, fail closed; marker rendering can piggyback default callback or own draw |
| Existing HUD hook precedent | `src/core/radar_hooks.cpp:1-20,133-192` (radar mask hook via trampoline, throttled receipt `[UISkin] radar square mode=`) | Pattern for HUD-only hooks and receipts; radar visibility gate already exists |
| Config struct append | `src/skygfx.h:1034-1037` (append-only comment + `legacyFaithful`), `Config` is a big struct | Append race keys at end; never reorder |
| Config parse/save | `src/core/main_config.cpp` read `ui_preset` `:2415`, new-INI `:2761-2762`, ADD_IF_MISSING `:2837`, save `:3552`, `legacyFaithful` overrides `:903-964` (per plan §8.2); normalizer `:107-149` | Follow the same five touch points; `legacyFaithful` must force race off (`raceEnable=0`, `raceUnlockMode` inert) |
| Registry | `menu_core.cpp:36-38` `kKeyDefaults` (`{"ui_preset", 0.0f}`), `GetSettingRows()` in `menu_settings.cpp:80`, row macros around `:87-117`; dispatch-verified **362 rows / 317 keys** after `ui_preset`; 29 sections, 8 native categories, 7 ImGui tabs (plan §8.3) | Adding a `Race` section + 8 rows goes 362→370 rows / 317→325 keys, 29→30 sections — per plan §8.3; `menu_native.cpp` serial |
| Bridge | `src/core/menu_native_bridge.cpp` row lookup by key (`BridgeRowNeedsRestart`, `Count`/at `:38,:51,:689`), `NativeBridge_RowSyncChoice` dispatch, `dbglog("[NativeMenu] sync ...")` `:263`; `menu_core.h` row kinds/gates (RK_BOOL/INT/FLOAT/ENUM/RK_MASK/…) and gate bits | New rows should reuse row kinds + gates (e.g. gate rows on `raceEnable`), and register defaults in `kKeyDefaults` |
| Receipts | `dbglog`/`dbglog_throttle` in `src/skygfx.h` and `src/core/*.cpp`; one-shot `dbglog_first` idiom documented in `docs/reports/native-menu-v2-rows.md:16,52` | `[Race]` tag family; no per-frame lines |
| Build | `docs/Build System.md:8-35`: `build/skygfx.vcxproj` and `.filters` are hand-maintained source of truth; `premake5.lua` is a decoy — do not run; shaders via `tools/fast_build.py --shaders` (`multi_entry`), 96 CSOs current (`docs/reports/native-menu-v2-rows.md:20`) | New `src/race/*.cpp/.h` require hand edits to vcxproj + filters; no new shaders needed (if ever: SM3.0 CSO only) |
| Platform constraints | Win32 32-bit, 2 GB VA (`AGENTS.md`, plan §8.4); D3D9 SM3.0; RW 3.6 SDK baked into exe (**[AGENTS.md]** Gotchas); physics: only Bullet in `src/extras/ragdoll_death.cpp:7-16` (ragdoll capsules/world), no general vehicle or race physics; SA AI/paths are opaque mission-script driving tasks | Race module must be static tables + own simple AI, not an engine replacement; world expansion must respect IMG/streaming/VA (§8) |
| `legacyFaithful` | `src/skygfx.h:1034-1037`; plan §8.2 `applyLegacyFaithfulOverrides`; `docs/reports/rockstar-parity-gap-scorecard.md:66` | Vanilla path must never run race logic/markers |

### 5.2 Where this report adjusts the plan

- Plan §4 rows for `game_marker`, `hud_units`, `mcla_rage_types` corrected by §0 above.
- Plan §8.1 TU list stays as a *responsibility* list; only note that `race_markers` is not modelled on a LARecomp module (there is none) and `race_route`'s "race line" concept should copy MCLA's *speed-profile* idea (§3.2) rather than the name.
- Plan §5.5 rubberband: add the *hold-back* half (§3.4) as an explicit design requirement; catch-up-only rubberband feels worse.
- Plan §5.3 checkpoints: add the two-shape volume (circle+height band, gate line) and the 4-state slot (open/opening/closing/closed) with timers (§3.3).
- Plan §5.6/§3 series/tournament: series = first-to-N wins, tournament = points over N races (§3.8).
- Plan §7 import: §4 above rates extractability; §8 below rates asset conversion.

---

## 6. Ranked reuse list

| # | Item | Class | Why |
|---|---|---|---|
| 1 | Race mode taxonomy + subtype split (sprint/circuit/ordered/time trial/wager; series vs tournament; per-city event table with district/type/id naming key) | **CONCEPT-REUSE** | Public behaviour + data-shape fact; reproduces MCLA's event grammar without any code |
| 2 | Control-point spline + curvature-derived per-sample speed profile + braking pass (AI "race line") | **CONCEPT-REUSE** (clean-room algorithm) | Gameplay idea; implementation must be our own; gives believable AI on SA roads |
| 3 | Checkpoint volume shapes + 4-state slot timers + swept-segment test + previous-position-per-racer loop | **CONCEPT-REUSE** | Geometry/tuning facts and robust anti-tunnelling idea; code written by us |
| 4 | Two-sided rubberband model (throttle/speed/distance bands ahead/behind, shortcut + nitro distance gates, home-stretch, difficulty level table with 11 steps) | **CONCEPT-REUSE** | Design vocabulary and default field list from behaviour; values re-authored for SA |
| 5 | Series/tournament standings model (wins-to-target vs points-over-N-races) | **CONCEPT-REUSE** | Tiny ruleset, observed from movie variables |
| 6 | HUD content set + timer carry (ms precision across frames) + countdown feed | **CONCEPT-REUSE** | Observed movie variables; avoids our timer drift at high FPS |
| 7 | Garage/tune text-file shape (`Parts.gtun`-style section/count/entries) and `warps.txt`-style mod-folder data files | **CONCEPT-REUSE** | Shows a data-file mod pattern and editable tune; our `race/*.json` is our own format |
| 8 | Big-endian guest access helpers + offset static-assert discipline (verify semantics in binary, not just padding) | **CONCEPT-REUSE** | Reusable engineering practice; code trivially ours |
| 9 | RPF3 container layout, RSC5 container layout, resource types (drawable 6/bounds 3/wheel-body 63), texture formats (DXT1/3/5, CTX1, A8R8G8B8, L8), city sector 304 B record with AABB+name | **FORMAT-DOC** | Public file-format facts also documented in CodeX; use for a clean-room reader; do not copy LARecomp code/comments |
| 10 | MCLA script/race runtime addresses (`0x8286EBF8` race, `0x8290AC0C` rubberband mgr, etc.) | **FORMAT-DOC** (Xbox 360 reference only) | Useful only to a user-side importer reading a running copy; irrelevant to SA (different binary) |
| 11 | Mod loader design (override archive mounted last, per-file fallback, loose raw files, templates for resource rewrite) | **CONCEPT-REUSE** | Pattern for a local asset override layer; our ASI lacks one (§8) |
| 12 | Any LARecomp source, headers, `.inc` tables, tools, `larecomp_config.toml` blocks, wiki prose copies | **NOT-REUSABLE** | GPL-3.0-only + additional terms → whole project relicensed, credited, renamed unless operator accepts (D1 open) |
| 13 | ReXGlue SDK / LAR-RXSDK / Plume renderer code | **NOT-REUSABLE** | Wrong platform/architecture; pulls in a runtime the ASI cannot host |
| 14 | MCLA assets, extracted geometry/textures/audio/UI movies, saves, XEX bytes | **NOT-REUSABLE** | Publisher-owned game content; never redistributed; local user-owned use only (§8(d)) |

---

## 7. Candidate open race-definition format for SA

The plan (§8.1/§9 R01) proposes text formats `race/*.race`, `routes/*.route`, `classes.ini`, `series.ini`. Below is a **JSON alternative** (`race_packs/base/races/<id>.json`, one file per event, route inline) that is easier to diff/review and still trivially parsed by a bounded stdlib-free parser; the plan's loader can accept either (or this as the canonical form with `.route`/`classes.ini` unchanged). Schema (proposed):

| Field | Type | Meaning |
|---|---|---|
| `formatVersion` | int | 1 |
| `id` | string | unique, `area/district/mode/slug` (mirrors MCLA key grammar, §3.1) |
| `name` | string | display name (drawn copy, neutral — no mod/third-party names) |
| `mode` | enum | `sprint`, `circuit`, `timeTrial`, `pointToPoint`, `wager` |
| `class` | enum | `D`,`C`,`B`,`A`,`S` (filter over SA handling via `classes.ini`) |
| `area` | enum | `ls`,`sf`,`lv`,`countryside`,`desert`,`airport`,`stadium`,`offroad` |
| `laps` | int | 1..5 (`circuit` only; else 1) |
| `grid` | object | `slots` 2..16, `spawnRadiusM`, `order` (`player-first`/`random`) |
| `checkpoints[]` | array | `{ index, kind: "ring"\|"gate"\|"finish", pos:[x,y,z], radiusM, heightM:[lo,hi], headingDeg?, widthM?, speedHintKmh? }` — 2..64 entries |
| `route` | optional object | `{ controlPoints: [[x,y,z],...] (2..64), sampleCount <= 66 }` for AI planner/route hint; if absent, checkpoints are the route |
| `opponents` | object | `{ count: 0..15, classSameAsEvent: bool, skill: 0..100 }` |
| `rubberband` | object | `{ catchUp: 0..1, holdBack: 0..1, distanceScale: 0..2, shortcuts: bool, nitroGates: bool }` (dimensionless knobs mapped to our model; cf. §3.4) |
| `rules` | object | `{ countdownSec: 3, traffic: bool, wrongWayWarn: bool, respawnKey: bool, timeOfDay: "game"\|0..24, weather: "game"\|0..3 }` |
| `rewards` | object | `{ cash: int, carModel?: "sa model name", seriesPoints: int }` |
| `unlock` | object | `{ requires: "none"\|"ls_done"\|"tier:<n>", alwaysInDev: bool }` |

Concrete example (Los Santos downtown sprint, 12 checkpoints; coordinates are **illustrative placeholders near real LS landmarks — [INF], must be re-captured in-game**; SA world is metres, Z up):

```json
{
  "formatVersion": 1,
  "id": "ls/downtown/sprint/ls_downtown_01",
  "name": "Downtown Dash",
  "mode": "sprint",
  "class": "C",
  "area": "ls",
  "laps": 1,
  "grid": { "slots": 8, "spawnRadiusM": 12, "order": "player-first" },
  "checkpoints": [
    { "index": 0,  "kind": "ring",   "pos": [2495.0, -1665.0, 13.5], "radiusM": 18, "heightM": [-2, 8] },
    { "index": 1,  "kind": "gate",   "pos": [2483.0, -1590.0, 13.4], "widthM": 14, "headingDeg": 90,  "heightM": [-1, 7] },
    { "index": 2,  "kind": "ring",   "pos": [2410.0, -1520.0, 12.0], "radiusM": 20, "heightM": [-2, 8] },
    { "index": 3,  "kind": "gate",   "pos": [2320.0, -1490.0, 12.5], "widthM": 16, "headingDeg": 100, "heightM": [-1, 7] },
    { "index": 4,  "kind": "ring",   "pos": [2240.0, -1560.0, 13.0], "radiusM": 20, "heightM": [-2, 8] },
    { "index": 5,  "kind": "gate",   "pos": [2185.0, -1640.0, 13.2], "widthM": 16, "headingDeg": 160, "heightM": [-1, 7] },
    { "index": 6,  "kind": "ring",   "pos": [2140.0, -1720.0, 13.5], "radiusM": 22, "heightM": [-2, 9] },
    { "index": 7,  "kind": "gate",   "pos": [2220.0, -1785.0, 13.6], "widthM": 16, "headingDeg": 250, "heightM": [-1, 7] },
    { "index": 8,  "kind": "ring",   "pos": [2330.0, -1800.0, 14.0], "radiusM": 20, "heightM": [-2, 8] },
    { "index": 9,  "kind": "gate",   "pos": [2420.0, -1770.0, 13.8], "widthM": 16, "headingDeg": 320, "heightM": [-1, 7] },
    { "index": 10, "kind": "ring",   "pos": [2480.0, -1735.0, 13.6], "radiusM": 18, "heightM": [-2, 8] },
    { "index": 11, "kind": "finish", "pos": [2505.0, -1700.0, 13.5], "widthM": 16, "headingDeg": 60,  "heightM": [-1, 7] }
  ],
  "route": {
    "controlPoints": [
      [2495.0, -1665.0, 13.5], [2483.0, -1590.0, 13.4], [2410.0, -1520.0, 12.0],
      [2320.0, -1490.0, 12.5], [2240.0, -1560.0, 13.0], [2185.0, -1640.0, 13.2],
      [2140.0, -1720.0, 13.5], [2220.0, -1785.0, 13.6], [2330.0, -1800.0, 14.0],
      [2420.0, -1770.0, 13.8], [2480.0, -1735.0, 13.6], [2505.0, -1700.0, 13.5]
    ],
    "sampleCount": 64
  },
  "opponents": { "count": 7, "classSameAsEvent": true, "skill": 55 },
  "rubberband": { "catchUp": 0.6, "holdBack": 0.5, "distanceScale": 1.0, "shortcuts": false, "nitroGates": false },
  "rules": { "countdownSec": 3, "traffic": false, "wrongWayWarn": true, "respawnKey": true, "timeOfDay": "game", "weather": "game" },
  "rewards": { "cash": 5000, "seriesPoints": 10 },
  "unlock": { "requires": "ls_done", "alwaysInDev": true }
}
```

Notes: fields chosen map 1:1 onto plan TU responsibilities (`race_data` parse, `race_checkpoints` shapes, `race_route` control points, `race_ai` speed profile, `race_rubberband` knobs, `race_series` points, `race_gate` unlock). Parse bounds: 64 checkpoints, 64 control points, 16 grid slots, bounded strings. Missing/invalid file → event skipped, one `[Race] data skip id=... reason=...` receipt.

---

## 8. Asset pipeline feasibility (bring-your-own)

**Legal rule (binding, repeated from §2(d)).** All imported assets stay **local to the user's own copies** of the games. Nothing extracted from MCLA (or from SA beyond the user's own install) is ever committed to this repo, shipped in the ASI/installer, bundled in a release pack, or uploaded to the mod browser. The repo may contain only original code, own-authored data, and tools that read user-owned files locally and write only to a local output folder. The user must own both games. No Rockstar/Take-Two asset, logo, audio, UI movie, or extracted mesh may be redistributed.

### (1) What MCLA asset formats are exposed — and by whom

| Asset kind | Format / resource | Exposed by | Extraction hardness |
|---|---|---|---|
| Container | `xarchive_*.rpf` (RPF3; AES-256 TOC, hash-keyed names, LZX-compressed entries) | LARecomp `rpf3.h:1-26`, `modloader/rpf3.cpp`, `aes256.cpp`, `xcompress.cpp`, `lzx_native.cpp`; CodeX `RPF3/Rpf3File.cs`, `Rpf3Crypto.cs`, `Rpf3FileManager.cs` | Medium: formats are known and documented; crypto/decompress is mechanical; needs user's files and a legal clean-room implementation |
| Resource wrapper | `.xrsc` = RSC5 container: magic/type/flag, XCompress marker, LZX; decompressed virtual+physical segments with absolute pointers (`0x5...`/`0x6...`) | LARecomp `rsc5.h:1-28`, `rsc5.cpp`, `rsc5_placement.h`; CodeX `Files/XrscFile.cs`, `RSC5/Rsc5*.cs` | Medium–High: pointer relocations and segment layout must be handled |
| City / map geometry | City sector resources (`.xct`/`.xcs`; `grmCitySector` 304 B AABB+name; `Rsc5City.cs`, `Rsc5Bounds.cs`, `Rsc5RoadMaterial.cs`); road/material data; city LODs (`lod.xmd`, `lod_0.xtd`) | LARecomp comments + `mcla_rage_types.h:154-186` (unverified offsets); CodeX `XcsFile.cs`, `XctFile.cs`, `XmdFile.cs`, `Rsc5City.cs` | High: streaming sectors, RAGE mesh containers, road graph; no public MCLA→RW converter |
| Drawables (cars, characters, props, wheels) | RAGE drawable resource (`type 6` character wrapper; `type 63` wheel/vehicle body at virtual start; LODs, skeleton, bone palettes, shader group) | LARecomp `rsc5.h:15-28` (documents both layouts and template-rewrite approach); CodeX `Files/DrawableFile.cs`, `RSC5/Rsc5Drawable.cs`, `Rsc5ModelResource.cs` | High: skeleton/skinning, LOD wiring, shaders are Xenos-specific; modloader only *rewrites a shipped resource*, it does not author from scratch |
| Textures | Texture dictionary (`.xtd`/`.xtl`), `grcTexture` descriptor (name, width/height/stride, type 2D/cube/volume, mips, colour exp/ofs); formats L8, DXT1/3/5, CTX1 (Xbox 360 normals), A8R8G8B8 | LARecomp `mcla_rage_types.h:171-231`; CodeX `XtdFile.cs`, `XtlFile.cs`, `Rsc5Texture.cs`, `DdsFile.cs` | Medium: DDS is easy; CTX1/swizzle/tiling is the hard part |
| UI | Scaleform GFx movies `.xsf` (`hud.xsf`, `garage.xsf`), texture dictionaries, `streamables.xlist` | LARecomp `hud_units.h:9-30` (documents ActionScript and glyph records by offset); CodeX `XsfFile.cs`, `Rsc5Flash.cs` | Medium–High: editing SWF/GFx bytecode; LARecomp prefers patching RAM over repacking |
| Tune/config data | Text: `Parts.gtun`, `exterior.gtun`, `*.xml` (`userinterface.sc.xml`, `density_tuning.xml`), `*.lst`, `RubberBandTune00..10` (likely text) | LARecomp `garage_fixes.cpp:1-35`, `rubberband.cpp:30`, `time_of_day.cpp:28` | **Low**: plain text once extracted; best first target for the importer |
| Audio | Not exposed in the CodeX tree; CodeX has `XapbFile.cs`, `XapkFile.cs`, `XwtFile.cs` whose exact roles are **[UNVERIFIED]**; LARecomp `audio_mixer.cpp`, `mp3custom/` handle playback | CodeX tree listing; LARecomp `src/mc_engine/hooks/audio_mixer.cpp`, `src/mc_engine/mp3custom/` | High / out of scope: not needed for SA world expansion; do not pursue |
| Race props / breakables / glows | Mod loader supplies `breakables.bin`/`glows.bin`/`lights.bin` for *new* ground; game-side owners exist (`online/race_props.cpp`) | **[WIKI]** `Map-Mods.md`; `larecomp_config.toml:28021-28024` | Low for our own authored binaries; MCLA prop extraction = drawable path |

**What a local extraction tool would need:** (a) run on the user's Windows/any machine, Python 3 stdlib (plus optional Pillow for textures), input = user's MCLA Complete Edition folder (`xarchive_*.rpf`, `xarchive_cache.rpf`, optionally `default.xex` for names); (b) clean-room implementations of: RPF3 TOC decrypt + entry walk + LZX inflate, RSC5 segment decompress + pointer relocation, type parsers for the handful of types it needs first (text tune files, localisation strings, texture dictionaries, sector headers/AABBs), writers to a neutral intermediate (`*.txt`/`*.json` + `*.dds`/`*.glb`); (c) hard guardrails: writes only under an output dir (default next to the tool, never the repo), manifest with hashes, no network, clear log of what was skipped; (d) never touches the game's files. **No such public MCLA extractor exists as a maintained drop-in**; CodeX is a research viewer/editor inside a larger engine, and LARecomp is a recompiler, not an asset exporter. Budget: M (tune/text + listing) → L (textures) → XL (geometry).

### (2) SA-side asset formats and how to amend/override existing SA assets locally

- **Formats:** RenderWare 3.6 **DFF** (geometry/clump) + **TXD** (texture dictionary), **IMG** archive (`models/gta3.img` and friends), **IDE** (object definitions) + **IPL** (instances/placements), COL collision files; SA streaming cuts the map into sectors from IPL entries. These are the SA analogues of RAGE drawables/textures/sectors — replacing one means matching geometry, material, collision and streaming, not just mesh.
- **What skygfx_plus already does (the only supported override path in-tree):** texture lookups via `texdb.txt` material table (`models/texdb.txt`; parsers in `src/extras/texdb*.cpp`) for PBR material assignment, wheel naming/atlas (`src/extras/wheels.cpp`, `wheel_naming_convention.md`), custom shaders. There is **no** general DFF/TXD/IMG modloader in this ASI; `tools/` has no IMG/TXD builder (checked listing). So local asset amends today are: (i) textures via our material/shader path where supported, (ii) files the user replaces with standard community tools (SA ModLoader, IMG editors), (iii) future own override layer.
- **Proposed local override layer (own code, optional):** a `skygfx_assets/<pak>/` folder read by the ASI at init (never the repo's own data), e.g. `textures/<name>.dds` applied at texture bind by name, `ipl/<area>.ipl` appended? — **[OPEN]**: only after a streaming spike; start with texture-by-name and wheel/prop model replacement if the D3D9/RW 3.6 path allows. Do not include third-party modloader code; instead document the user-side standard route and keep our override layer small and reversible via config off.
- **Beta / cut San Andreas content publicly documented as restorable:** the community catalogs this extensively — TCRF's GTA:SA pages list unused mission-related content (cut missions, audio, subtitles, unused radio icons/textures), GTA Wiki's "Beta Content in GTA San Andreas" subpages list beta/changed vehicles, and Grand Theft Wiki's "Content Changes in GTA San Andreas" lists cut content generally ([WEB] `https://tcrf.net/Grand_Theft_Auto:_San_Andreas`, `.../Unused_Mission-Related_Content`, `.../Unused_Textures`; `https://gta.fandom.com/wiki/Beta_Content_in_GTA_San_Andreas/Vehicles`; `https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas`). **Confidence:** high that these are documented catalogs; **medium/low** per-item on whether the asset is still restorable from a retail 1.0 US copy (many "cut" items remain as unused files in `gta3.img`/TXD/audio archives; whole cut missions need SCM/script work and cut map areas are mostly absent as usable geometry). Restoring any item requires verifying against the user's own copy with tools; **we have not verified a single item in this lane** — mark all restorations [OPEN] until checked. The safest near-term wins are unused textures/models already inside retail archives (rename/re-enable locally) and unused text/audio presented through own UI; mission restoration is a separate modding project.

### (3) Conversion difficulty: MCLA RAGE geometry → RW DFF

| Dimension | Problem | Severity |
|---|---|---|
| Coordinate system/scale | RAGE Z-up metres vs RW 3.6 Z-up metres with different axis handedness/origin/streamed world extents; MCLA sectors on a grid with AABBs; SA map sits at its own coordinates | Medium: transform code, but routes/landmarks must be re-anchored onto SA roads |
| Geometry container | RAGE drawable (segmented buffers, LOD hierarchy, skeleton, bone palettes, shader group, vertex formats with Xenos swizzles) vs RW DFF (atomic/hierarchy, RGBA/normal/UV streams, material split, prelit) | High: vertex format conversion, material splitting, LOD trimming, normals/tangents |
| Collision | RAGE bounds resource (type 3) / fragments vs SA COL (boxes/cones/spheres/mesh) | High: no converter known; fallback is simple collision proxy authored separately |
| Textures | BC1/BC3 mostly convertible; CTX1 normal maps and Xbox 360 swizzling/tiling need decode; texture dictionaries and UV tiling/sampler state differ | Medium–High for CTX1, Medium otherwise |
| Lighting/shaders | MCLA Xenos shader groups + prelit/timecycle; SA RW 3.6 materials + our PBR pipeline (we can slot textures into our PBR path where material semantics match) | Medium (art direction), High (faithful material reuse) |
| Streaming + memory | 32-bit process, 2 GB VA; SA's IMG/streaming is size- and sector-based; adding districts means new IMG entries + IPL/IDE + COL, more resident data and texture memory alongside 96-CSO ASI | **High**: a full district is likely infeasible in-process; a handful of static landmarks is plausible |
| Legal | Converting assets produces derivative works of Rockstar content | Only local, user-owned, never shipped |

**Recommendation ladder — do the top rungs first; treat the bottom rung as report-only:**

0. **Race/event data + format docs (now, no assets):** authored SA races; user-run extraction tool for MCLA *text/texture/sector listings* where the user owns the copy. Zero legal/VA risk, directly serves world expansion research (district names, sector AABBs, road material/road network inventory).
1. **Texture-level overrides (local only):** cherry-picked MCLA textures (signage, garage/UI textures, asphalt/road decals) converted to DDS and applied through our own texture override path **or** the user's standard SA texture modding — lowest risk, visible remaster value.
2. **Cherry-picked MCLA props/landmarks as static DFF (local only):** a single building/garage/landmark converted to DFF+TXD+simple COL and placed via custom IPL/IMG the user installs; proves the conversion pipeline and a tasteful "LA in SA" mash-up without touching the map globally. **Needs a geometry spike (XL)**; [UNVERIFIED] whether acceptable quality is reachable.
3. **Blended map hosting both modes / full MCLA district import:** RAGE sectors → RW world, streaming, collision, lighting, plus the "all games play next to each other" ambition. Not feasible inside `gta_sa.exe`'s 32-bit RW 3.6 process on current evidence; only a standalone multi-game shell/launcher (each game its own process, shared data/progress conventions) or a future 64-bit host could host that. **Report-only** until the operator picks that direction.

### (4) What "all games play next to each other" can and cannot mean here

- **Inside the SA ASI process:** SA render/asset/VA constraints make hosting another full game's runtime impossible; the realistic form is *SA world with MCLA-derived content and rules* (rungs 0–2) plus optional import tooling.
- **Long-term horizon:** a thin **launcher/host shell** that starts each game's own executable as its own side-by-side mode (SA with skygfx_plus; MCLA via LARecomp — only if the operator accepts its GPL terms for that separate component — or via the user's own MCLA install), exchanging only own-authored save/progress/race-definition data. This is separate software, separate process, no code merging; keep it out of this ASI and out of the near-term plan. Mark all of this **[INF]/[OPEN]**.

---

## 9. Risks, open questions, recommended immediate next steps

### 9.1 Risks

| Risk | L | Mitigation |
|---|---|---|
| GPL contamination from LARecomp (even a struct/table copied) | Medium | Clean-room rule; this report is the prose bridge; review any PR touching LARecomp-derived facts against §2; operator decision D1 |
| Extracting/shipping Rockstar assets | Medium | Local-only rule §8(d); importer writes only to local output; no data in repo/releases; never commit an output fixture derived from real MCLA files (use synthetic fixtures in tests) |
| Treating unverified MCLA offsets (`mcla_rage_types.h` city structs) as truth | Medium | Follow the header's own rule: static asserts prove layout only; mark UNVERIFIED; verify against a real XEX/archive before any importer uses them |
| "Full map import" scope creep (asset conversion + streaming overwhelms the 32-bit process) | High | Ladder §8(3); rung 0–2 only; rung 3 report-only; VA/streaming spike gates |
| Legal ambiguity of user-run conversion tools | Medium | Tools stay in `tools/`, not shipped in ASI; documented user-owned inputs; output outside repo; not legally reviewed — operator review before any public release |
| Race module destabilises render/play (plan §13) | Medium–High | Plan's proof gates remain: byte-verify hooks, fail-closed gate, static tables, rollback `raceEnable=0`, soak before defaults change |
| Importer relies on undocumented/absent data paths (race definitions may live in compiled script) | High | P5 discovers first with a real copy; don't promise event extraction; start with names/tune/sectors |
| Beta/cut SA "restoration" breaks saves/missions or isn't restorable | Medium | Per-item audit against user's 1.0 US copy; standalone/local overrides; no promise of mission restoration |
| Confusing "side-by-side games" with in-process merge | Medium | §8(4): separate processes, shared own-data conventions only |

### 9.2 Open questions

1. **D1 (operator):** clean-room only, or accept GPL-3.0-only + additional terms for the whole skygfx_plus project to reuse LARecomp code? Default recommendation remains clean-room; if accepted, note the rebrand/credit obligations.
2. Does the user own/dump a usable MCLA Complete Edition copy on this machine (path?) to let a future lane inspect `xarchive_*.rpf`? Everything in §4 beyond quoted paths is blocked on this.
3. Which archive holds race/event tables and routes: scripts, `$/tune/...`, or city sectors? Unscoped until inspected.
4. For world expansion first: what exactly does the user want from MCLA visually — districts/landmarks as SA additions, textures, or just names/road layout knowledge? Decides whether rung 1 or 2 is first.
5. SA asset override route: own ASI override folder vs documenting a standard user-run modloader workflow (license + compatibility); no generic DFF/TXD loader exists in-tree today.
6. Beta/cut SA content: which items (per TCRF/GTA Wiki lists) are still in the user's retail archives and worth re-enabling; requires an audit.
7. Memory budget for any new texture/DDS props in the 32-bit process (current ASI ~3.06 MB + game + 96 CSOs); measure before any rung 2 work.
8. `warps.txt`-style `race/` data directory location and whether data follows INI slot selection (`skygfx.N.ini`) or is global.
9. Whether a launcher-style "all games next to each other" shell is in scope at all in the current cycle (recommend: horizon only).

### 9.3 Recommended immediate next steps — **priority: world expansion + remaster now; races as side story later; "all games side by side" as long-term horizon**

The user's latest framing changes ordering, not the architecture. Do **world-expansion + remaster** first; the LARecomp/MCLA material most valuable right now is **map/district/sector/road/landmark structure and the extraction-tool path, plus texture/landmark-quality assets**, not race hook logic (which becomes the side storyline bolted on later; the plan's P0–P4 race work stays valid but runs after or alongside the world track).

1. **Operator confirmations (blocks everything external):** D1 clean-room; whether a real MCLA CE copy (xarchive RPFs) is available for a read-only inspection lane; which world-expansion outcome is wanted (data/names → textures → landmarks).
2. **Clean-room read-only archive lister spike (user's own MCLA copy, local only):** Python tool in `tools/` implementing RPF3 TOC walk + LZX inflate from public format docs (CodeX/LARecomp prose as facts only), printing directory paths/hashes/sizes; **do not** copy LARecomp code; **do not** save extracted game bytes to the repo. First outputs wanted: (a) list of `tune/career` and `tune/...` files, (b) localisation strings with `game/Race/...` keys → race/event/district inventory, (c) city sector resource names and sector count/AABB extents (MCLA district map), (d) road material/road network resource names.
3. **World-expansion design note (docs only):** from the inventory, write the "blended map" options: which MCLA districts/roads/landmarks map onto which SA areas; what an SA-side override would look like for rung 1 (MCLA textures for SA materials/roads/signage via our own texture override or user-side SA tools) and rung 2 (one converted landmark as DFF+TXD+COL with custom IPL/IMG, user-installed). Keep the map data driving the *existing* SA map first (authored/expanded roads & markers), and treat "LA island" as rung 3 report-only.
4. **Remaster track (already running):** continue the visual parity programme (`docs/reports/rockstar-parity-gap-scorecard.md`); add an asset-override seam only if rung 1 is approved (texture-by-name override read from a local folder, config-gated, `legacyFaithful` off).
5. **Beta/cut SA audit (local, tool-assisted):** enumerate TCRF/GTA-Wiki listed cut items; check presence in the user's own retail archives with a local lister/IMG reader; produce a feasibility table (restorable-as-is / needs conversion / not present) before promising anything.
6. **One-asset conversion spike (rung 2 gate):** pick one simple MCLA prop/landmark/texture set and a simple DFF/TXD/COL target; time/effort/quality report; decide go/no-go on rung 2. This is where the MCLA geometry formats (drawable/sector) and textures (CTX1/DXT) get exercised.
7. **Race side story (later, per plan P0–P4):** when world work reaches a stable point, land the data format (§7), loader, checkpoint/marker/HUD basics, then AI/rubberband, series and the LS story gate. Reuse §3 hygiene (Swept-segment checkpoints, two-sided rubberband, timer carry) without any GPL code.
8. **Horizon (separate project, separate processes):** a launcher/companion shell that runs SA (skygfx_plus) and MCLA (user's own install; LARecomp only if its GPL terms are accepted for that standalone component) side by side and shares our own-authored race/progress data. No engine merge inside the ASI.

**Sources (web):** `https://github.com/mzzvxm/LARecomp` (+ wiki pages `Working-on-the-Code`, `Mod-Loader`, `Settings-Reference`, `Map-Mods`), `https://github.com/Foxxyyy/CodeX.Games.MCLA`, `https://tcrf.net/Grand_Theft_Auto:_San_Andreas` (and `/Unused_Mission-Related_Content`, `/Unused_Textures`), `https://gta.fandom.com/wiki/Beta_Content_in_GTA_San_Andreas/Vehicles`, `https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas`.

---

*Lane: doc-writer. Deliverable: `docs/reports/larecomp-scaffold-analysis.md` only. No store/INI/build/runtime edits. LARecomp was studied from a shallow clone in the session temp directory; no LARecomp code or MCLA data was copied into this repo. All game-behaviour claims are cited to LARecomp source/wiki or public web pages; anything requiring a real MCLA copy or a running game is marked UNVERIFIED/OPEN.*

Fix type: docs | Duration: 2026-12-25T18:35:45Z-2026-12-25T18:38:51Z | Files: docs/reports/larecomp-scaffold-analysis.md
